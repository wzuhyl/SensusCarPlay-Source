#pragma once
// The radio's H.264 decoder (Renesas, OpenMAX IL 1.x on Windows CE ARM), for one stream in
// each program: the app decodes the middle screen, the receiver the map. The callbacks only
// leave notes; everything else is done by one thread.
#include "copy.h"
namespace hw {
using U=unsigned;
using Byte=unsigned char;
struct Buffer {
    U size,version; Byte *data; U capacity,length,offset;
    void *reserved[6]; U ticks,pad,timeLo,timeHi,flags,outPort,inPort;
};
struct Component {
    U size,version; void *priv,*app,*getVersion;
    U (*command)(Component*,U,U,void*);
    U (*get)(Component*,U,void*);
    U (*set)(Component*,U,void*);
    void *unused[6];
    U (*alloc)(Component*,Buffer**,U,void*,U);
    U (*release)(Component*,U,Buffer*);
    U (*submit)(Component*,Buffer*);
    U (*receive)(Component*,Buffer*);
};
#if __SIZEOF_POINTER__==4
static_assert(__builtin_offsetof(Component,receive)==68 && __builtin_offsetof(Component,alloc)==56 && __builtin_offsetof(Component,submit)==64,"OMX fill slot");
static_assert(__builtin_offsetof(Buffer,flags)==64 && __builtin_offsetof(Buffer,ticks)==48,"OMX buffer flags");
#endif
struct Counter {
    U value;
    U get() const { return __atomic_load_n(&value,__ATOMIC_ACQUIRE); }
    U take() { return __atomic_exchange_n(&value,0u,__ATOMIC_ACQ_REL); }
    void put(U x) { __atomic_store_n(&value,x,__ATOMIC_RELEASE); }
};
static Counter state,fault,phase;
struct Rect { int x,y,w,h; };
// Exchange one NV12 picture. Only the centre screen may borrow an OMX buffer.
struct Motion {
    enum : U { Width=960,Height=1024 };
    U inputTag,outputTag,epoch;
    U vw,vh;                                              // changed only while nothing is drawn
    Counter active,takes,ready,decoded,drawn,skipped,sent;    // takes: somebody draws
    Counter available[2][32];
    Buffer *slots[2][32];
    alignas(8) Byte pixels[Width*Height*3/2];
    void returned(U port,Buffer *b) { for(U i=0;i<32;i++) if(slots[port][i]==b) { available[port][i].put(1); return; } }
    // ready: the renderer claims a new picture or borrows the last one again.
    enum : U { Empty, Fresh, Drawing, Retained };
    Counter copyOnly,handoff;                             // display can keep its textures during a layout-size restart
    struct Frame { const Byte *y,*uv; U pitch,rows; } frame;
    bool claim(U from,U to) {
        return __atomic_compare_exchange_n(&ready.value,&from,to,false,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE);
    }
    bool drain(bool (*cancel)()=nullptr) {
        while(ready.get() && !claim(Fresh,Empty) && !claim(Retained,Empty)) {
            if(cancel && cancel()) return false;
            Sleep(1);
        }
        return true;
    }
    void pack() {
        for(U i=0;i<vh*3/2;i++) {
            const Byte *row=i<vh ? frame.y+i*frame.pitch : frame.uv+(i-vh)*frame.pitch;
            Byte *dst=pixels+vw*i;
            if(((U)(size_t)row|(U)(size_t)dst|vw)&3) memcpy(dst,row,vw);
            else copyAligned(dst,row,vw);
        }
    }
    bool publish(Buffer *b,U stride,U rows,bool borrow) {
        if(!b->data || stride<vw || rows<vh || stride>4096 || rows>4096 || b->offset>b->capacity || b->length>b->capacity-b->offset || b->length<stride*(rows+vh/2)) return false;
        const Byte *src=b->data+b->offset;
        frame={src,src+stride*rows,stride,rows};
        // Import all padded rows as four-byte texels, or use the usual packed copy.
        if(!borrow || copyOnly.get() || stride>1024 || (stride&3) || rows>1024 || (rows&1) ||
           ((size_t)src&15) || b->capacity-b->offset<stride*rows*3/2) {
            pack();
            frame={};
        }
        ready.put(Fresh);
        return true;
    }
};
static Motion motion;
// Where the pictures come from. peek: the next one or null; w and h when it says its size,
// begin when the decoder is to start with it. want: a picture that needs no other, please.
struct Source { bool (*over)(); bool (*paused)(); const Byte *(*peek)(U &n,U &w,U &h,bool begin); void (*pop)(); void (*want)(); void (*clearImages)()=nullptr; U (*epoch)()=nullptr; };
static Source source;
static bool newStream() { return source.epoch && source.epoch()!=motion.epoch; }
static U event(Component*,void*,U type,U a,U b,void*) {
    if(type==0 && a==0) state.put(b);
    if(type==1) fault.put(a);
    return 0;
}
static U emptied(Component*,void*,Buffer *b) { if(motion.active.get()) motion.returned(0,b); return 0; }
static U filled(Component*,void*,Buffer *b) { if(motion.active.get()) motion.returned(1,b); return 0; }
static struct { decltype(&event) notify; decltype(&emptied) input,output; } callbacks={event,emptied,filled};
static bool waitState(U target) {
    const DWORD start=GetTickCount();
    while(state.get()!=target && GetTickCount()-start<1800) Sleep(10);
    return state.get()==target;
}
static U give(Component *c,Buffer *b) { b->flags=b->length=b->offset=0; return c->receive(c,b); }
// Until the source pauses or the picture changes its size: 0.
static U play(Component *c,U port[][24]) {
    U sent=0,got=0,at=0,first=0;
    // The decoder preserves the input timestamp; take the layout from the same access unit.
    struct Stamp { U time,tag; } stamps[64]={};
    // One picture may be drawn, one held here and one still being decoded.
    const bool borrow=source.clearImages && port[1][4]>=3;
    Buffer *held=0,*lent=0;
    while(!source.over() && !source.paused() && !newStream()) {
        if(fault.get()) return fault.get();
        U err;
        if(!source.clearImages && !motion.takes.get()) motion.claim(Motion::Fresh,Motion::Empty);
        // Only the newest picture is of use when the screen is slower. It is kept until the
        // screen has taken the one before, so a still image always ends on the last one.
        for(U k=0;k<port[1][4];k++) {
            if(!motion.available[1][k].take()) continue;
            Buffer *b=motion.slots[1][k],*back=b;
            if(b->length) {
                ++got;
                motion.decoded.put(motion.decoded.get()+1);
                if(!held) { held=b; continue; }
                motion.skipped.put(motion.skipped.get()+1);
                if((int)(b->timeLo-held->timeLo)>=0) { back=held; held=b; }
            }
            if((err=give(c,back))) return err;
        }
        U tag=0;
        if(held) {
            const Stamp stamp=stamps[held->timeLo&63];
            if(stamp.time==held->timeLo) tag=stamp.tag;
        }
        // A retained picture can be redrawn by Qt until its replacement arrives.
        const bool retained=lent && held && motion.claim(Motion::Retained,Motion::Empty);
        if(lent && (retained || !motion.ready.get())) {
            // Save the last picture of the old layout before OMX reuses its buffer.
            if(retained && (motion.outputTag&3) && motion.outputTag!=tag) {
                motion.pack();
                motion.frame={};
                motion.ready.put(Motion::Fresh);
            }
            if((err=give(c,lent))) return err;
            lent=0;
        }
        if(held && !lent && !motion.ready.get()) {
            motion.outputTag=tag;
            if(!motion.publish(held,port[1][14],port[1][15],borrow)) return 131;
            motion.handoff.put(0);
            if(motion.frame.y) lent=held;
            else if((err=give(c,held))) return err;
            held=0;
        }
        U size=0,w=0,h=0;
        const Byte *unit=source.peek(size,w,h,false);
        if(newStream()) return 0;
        if(unit && !at && w && (w!=motion.vw || h!=motion.vh)) {
            if(source.clearImages && (motion.outputTag&3) && (motion.inputTag&3) && motion.inputTag!=motion.outputTag) {
                // Some phones resize the coded picture too. Give the renderer a chance
                // to keep the old frame before the decoder's buffers are destroyed.
                motion.handoff.put(1);
                for(U i=0;i<30 && !source.paused() && motion.ready.get();i++) {
                    if(lent && motion.claim(Motion::Retained,Motion::Empty)) {
                        motion.pack(); motion.frame={}; motion.ready.put(Motion::Fresh);
                    }
                    Sleep(2);
                }
            }
            return 0;
        }
        for(U k=0;unit && k<port[0][4];k++) {
            if(!motion.available[0][k].take()) continue;
            Buffer *b=motion.slots[0][k];
            if(!b->data || !b->capacity) return 109;
            U n=size-at;
            if(n>b->capacity) n=b->capacity&~3u;
            if((U)(size_t)(unit+at)&3) memcpy(b->data,unit+at,n); else copyAligned(b->data,unit+at,n);
            at+=n;
            b->length=n; b->offset=b->ticks=0; b->timeLo=sent*16667u; b->timeHi=0;
            stamps[b->timeLo&63]={b->timeLo,motion.inputTag};
            b->flags=at<size ? 0 : 0x10;
            if((err=c->submit(c,b))) return err;
            if(at==size) { at=0; unit=0; source.pop(); motion.sent.put(motion.sent.get()+1); if(!sent++) first=GetTickCount(); }
        }
        // A still screen sends nothing, so time alone is no error.
        if(sent>=10 && !got && GetTickCount()-first>4000) return 130;
        Sleep(2);
    }
    return 0;
}
struct Session {
    Component *c;
    U port[2][24], first;
    Buffer *buffers[2][32];
    U decode(U w,U h) {
        phase.put(2);
        U info[4]={16,0,0,0};
        U err=c->get(c,0x01000004,info);
        if(err || info[2]<2) return err ? err : 103;
        first=info[3];
        for(U i=0;i<2;++i) {
            U *p=port[i]; p[0]=96; p[2]=first+i;
            if((err=c->get(c,0x02000001,p))) return err;
            p[12]=w; p[13]=h;
            if(i) { p[14]=(w+31)&~31u; p[15]=(h+31)&~31u; p[20]=0x15; }
            if((err=c->set(c,0x02000001,p))) return err;
        }
        U format[]={28,0,first+1,0,0,0x15,0};
        c->set(c,0x04000001,format);
        U unit[]={16,0,first,0};
        if(!c->get(c,0x7f005000,unit)) { unit[3]=0; c->set(c,0x7f005000,unit); }
        for(auto &p:port) {
            if((err=c->get(c,0x02000001,p))) return err;
            if(!p[4] || p[4]>32 || !p[6] || p[6]>16777216/p[4]) return 104;
        }
        if(port[1][20]!=0x15) return 105;
        phase.put(3);
        if((err=c->command(c,0,2,0))) return err;
        for(U i=0;i<2;i++) for(U k=0;k<port[i][4];k++) {
            err=c->alloc(c,&buffers[i][k],first+i,0,port[i][6]);
            if(err || !buffers[i][k]) return err ? err : 106;
        }
        if(!waitState(2)) return 107;
        if((err=c->command(c,0,3,0))) return err;
        if(!waitState(3)) return 108;
        phase.put(4);
        for(U i=0;i<2;i++) for(U k=0;k<32;k++) {
            motion.slots[i][k]=buffers[i][k];
            motion.available[i][k].put(i==0 && k<port[0][4]);
        }
        motion.active.put(1);
        for(U k=0;k<port[1][4];k++) if((err=c->receive(c,buffers[1][k]))) return err;
        return play(c,port);
    }
    bool close() {
        if(state.get()==3 && (c->command(c,0,2,0) || !waitState(2))) return false;
        if(state.get()==2 && c->command(c,0,1,0)) return false;
        for(U i=0;i<2;i++) for(auto b:buffers[i]) if(b && c->release(c,first+i,b)) return false;
        return waitState(1);
    }
};
static U attempt() {
    static HANDLE lib=LoadLibraryW(L"libomxr_core.dll");
    if(!lib) return 112;
    using Init=U(*)();
    using Open=U(*)(Component**,const char*,void*,void*);
    using Free=U(*)(Component*);
    auto init=(Init)GetProcAddressW(lib,L"OMX_Init");
    auto deinit=(Init)GetProcAddressW(lib,L"OMX_Deinit");
    auto open=(Open)GetProcAddressW(lib,L"OMX_GetHandle");
    auto release=(Free)GetProcAddressW(lib,L"OMX_FreeHandle");
    if(!init || !deinit || !open || !release) return 113;
    Session s={};
    U code=init();
    if(code) return code;
    state.put(1); fault.put(0);
    code=open(&s.c,"OMX.RENESAS.VIDEO.DECODER.H264",0,&callbacks);
    if(!code && s.c) {
        code=s.decode(motion.vw,motion.vh);
        if(source.clearImages) { motion.drain(); source.clearImages(); } // before OMX frees the buffers
        if(!s.close() || release(s.c)) return 114;
    } else if(!code) code=115;
    U end=deinit();
    return code ? code : end;
}
static Counter ended;                                     // 0x10000 | the code: the decoder is given up
// The thread. Starts the decoder at a picture that says its size, and anew after a pause.
static DWORD run(void*) {
    U failures=0,code=0;
    while(!source.over() && failures<3) {
        if(source.paused()) { motion.handoff.put(0); Sleep(20); continue; }
        const U epoch=source.epoch ? source.epoch() : 0;
        U n=0,w=0,h=0;
        const Byte *unit=source.peek(n,w,h,true);
        if(source.epoch && epoch!=source.epoch()) continue;
        if(!unit || !w) { if(unit) source.pop(); source.want(); Sleep(4); continue; }
        if(w<16 || h<16 || w>Motion::Width || h>Motion::Height || (w|h)&1) { ihu_log(L"[decoder] size %u x %u is not for us",w,h); code=139; break; }
        // The packed instrument frame is also borrowed until the plane or GL
        // upload releases it. A slow renderer must not be overwritten by a
        // decoder restart, even when a new stream has a different geometry.
        if(!motion.drain(source.over)) break;
        if(source.over()) break;
        if(source.paused() || (source.epoch && epoch!=source.epoch())) continue;
        motion.vw=w; motion.vh=h; motion.epoch=epoch;
        const U before=motion.decoded.get();
        ihu_log(L"[decoder] starts, %u x %u",w,h);
        code=attempt();
        motion.active.put(0);
        const bool replaced=newStream();
        if(code || replaced) motion.handoff.put(0);
        ihu_log(L"[decoder] ends, code %x, phase %u, in %u out %u, left out %u",code,phase.get(),motion.sent.get(),motion.decoded.get(),motion.skipped.get());
        if(code==114) break;                              // it did not let go: hands off
        if(replaced) { failures=0; continue; }
        if(motion.decoded.get()!=before) failures=0; else if(!source.over() && !source.paused()) ++failures;
        if(code && motion.decoded.get()!=before) { Sleep(300); }
    }
    motion.handoff.put(0);
    if(!source.over()) ended.put(0x10000|(code?code&0xffff:140));
    return code;
}
}
