// src/decoder.h against a pretended decoder: pictures in, pictures out, a slow screen, another size, a pause.
#include <ihu/ihu.h>
#include "../src/decoder.h"
#include "../src/eglimage.h"
#include "../src/shared.h"
#include "../src/animation.h"
#include <deque>
using namespace hw;
DWORD GetTickCount() { static const auto z=std::chrono::steady_clock::now(); return 1000+(DWORD)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-z).count(); }
void Sleep(DWORD ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
void ihu_log(const wchar_t *f,...) { va_list v; va_start(v,f); vwprintf(f,v); va_end(v); wprintf(L"\n"); }
static std::mutex m; static U st=1; static std::deque<Buffer*> in,out; static int buffers,opened,closed; static U ww,hh; static std::atomic<bool> alive{true};
static U o_command(Component *c,U k,U p,void*) { assert(k==0); { std::lock_guard<std::mutex> l(m); if(p<3 && st==3) { while(!in.empty()) { auto b=in.front(); in.pop_front(); callbacks.input(c,0,b); } while(!out.empty()) { auto b=out.front(); out.pop_front(); callbacks.output(c,0,b); } } st=p; } std::thread([=]{ Sleep(15); callbacks.notify(c,0,0,0,p,0); }).detach(); return 0; }
static U o_get(Component*,U k,void *v) { U *p=(U*)v; if(k==0x01000004) { p[2]=2; p[3]=0; } else if(k==0x02000001) { const U i=p[2]; p[4]=i?4:3; p[6]=i?((ww+31)&~31u)*((hh+31)&~31u)*3/2:5000; if(i) { p[14]=(ww+31)&~31u; p[15]=(hh+31)&~31u; p[20]=0x15; } } return 0; }
static U o_set(Component*,U k,void *v) { U *p=(U*)v; if(k==0x02000001 && !p[2]) { ww=p[12]; hh=p[13]; } return 0; }
static U o_alloc(Component*,Buffer **b,U port,void*,U n) { *b=new Buffer(); (*b)->data=new Byte[n]; (*b)->capacity=n; (*b)->inPort=port; ++buffers; return 0; }
static U o_free(Component*,U,Buffer *b) { delete[] b->data; delete b; --buffers; return 0; }
static U o_submit(Component*,Buffer *b) { std::lock_guard<std::mutex> l(m); in.push_back(b); return 0; }
static U o_receive(Component*,Buffer *b) { std::lock_guard<std::mutex> l(m); assert(!b->length); out.push_back(b); return 0; }
static Component comp; static std::vector<Byte> whole;
// A unit is: number, size/8 of the picture, then its number again and again. The picture is of its number.
static void engine() { while(alive) { Buffer *i=0,*o=0; { std::lock_guard<std::mutex> l(m); if(st==3 && !in.empty() && !out.empty()) { i=in.front(); in.pop_front(); } } if(!i) { Sleep(1); continue; }
    whole.insert(whole.end(),i->data,i->data+i->length); const bool end=i->flags&0x10; const U t=i->timeLo; callbacks.input(&comp,0,i); if(!end) continue;
    for(Byte b:whole) assert(b==whole[0]); const Byte n=whole[0]; whole.clear(); Sleep(3);
    { std::lock_guard<std::mutex> l(m); if(out.empty()) continue; o=out.front(); out.pop_front(); } const U s=(ww+31)&~31u,r=(hh+31)&~31u; memset(o->data,0xEE,o->capacity); for(U y=0;y<hh;y++) memset(o->data+s*y,n,ww); for(U y=0;y<hh/2;y++) memset(o->data+s*(r+y),n^0x80,ww); o->length=o->capacity; o->timeLo=t; callbacks.output(&comp,0,o); } }
static U o_init() { return 0; } static U o_open(Component **c,const char *n,void*,void*) { assert(!strcmp(n,"OMX.RENESAS.VIDEO.DECODER.H264")); comp.command=o_command; comp.get=o_get; comp.set=o_set; comp.alloc=o_alloc; comp.release=o_free; comp.submit=o_submit; comp.receive=o_receive; *c=&comp; ++opened; std::lock_guard<std::mutex> l(m); st=1; whole.clear(); return 0; } static U o_close(Component*) { ++closed; return 0; }
HANDLE LoadLibraryW(const wchar_t*) { return (HANDLE)1; }
void *GetProcAddressW(HANDLE,const wchar_t *n) { std::wstring s=n; return s==L"OMX_GetHandle"?(void*)o_open:s==L"OMX_FreeHandle"?(void*)o_close:(void*)o_init; }
// ---- first import, with a pretended ROM and data folder
static bool rgx,sgx,pixmap,flushed,openMark,failFlush;
static unsigned opens,marked,lookupError=2;
DWORD GetLastError() { return lookupError; }
int wsprintfW(wchar_t *out,const wchar_t *fmt,...) {
    va_list ap; va_start(ap,fmt);
    auto base=va_arg(ap,const wchar_t*),name=va_arg(ap,const wchar_t*);
    va_end(ap);
    return swprintf(out,320,L"%lsdata\\%ls",base,name);
}
DWORD GetFileAttributesW(const wchar_t *path) {
    const std::wstring s=path;
    if(s==L"\\Windows\\DDI_RGX.dll") return rgx ? 0 : INVALID_FILE_ATTRIBUTES;
    if(s==L"\\Windows\\DDI_SGX.dll") return sgx ? 0 : INVALID_FILE_ATTRIBUTES;
    assert(false); return INVALID_FILE_ATTRIBUTES;
}
HANDLE FindFirstFileW(const wchar_t *path,WIN32_FIND_DATAW *f) {
    assert(!wcscmp(path,L"\\Windows\\wsegl_usermem.dll")); *f={};
    return pixmap ? (HANDLE)1 : INVALID_HANDLE_VALUE;
}
BOOL FindClose(HANDLE) { return 1; }
HANDLE CreateFileW(const wchar_t *path,DWORD access,DWORD share,void*,DWORD how,DWORD,HANDLE) {
    assert(!wcscmp(path,L"\\q\\data\\eglimage-try") && access==(GENERIC_READ|GENERIC_WRITE) && !share && how==OPEN_ALWAYS);
    if(openMark) return INVALID_HANDLE_VALUE;
    ++opens; openMark=true; flushed=false; return (HANDLE)1;
}
DWORD GetFileSize(HANDLE,DWORD*) { assert(openMark); return marked; }
BOOL WriteFile(HANDLE,const void*,DWORD n,DWORD *put,void*) { assert(openMark && n>marked && n<=2); *put=marked=n; return 1; }
BOOL FlushFileBuffers(HANDLE) { assert(openMark); return flushed=!failFlush; }
BOOL CloseHandle(HANDLE) { assert(openMark); openMark=false; return 1; }
BOOL DeleteFileW(const wchar_t *path) { assert(!wcscmp(path,native::marker) && marked && !openMark); marked=0; return 1; }
static void trials() {
    auto begin=[] {
        // A new process loses its handles and globals. Only the marker survives.
        openMark=false; native::trial=native::New; native::interrupted=0; motion.copyOnly.put(0);
        native::begin(L"\\q\\");
        return native::startTrial();
    };
    pixmap=true; assert(!begin());             // unknown
    sgx=true; assert(!begin());
    rgx=true; assert(!begin());                // ambiguous
    sgx=false; pixmap=false; assert(!begin() && !opens);
    pixmap=true; lookupError=5; assert(!begin()); lookupError=2; // unreadable SGX entry
    motion.copyOnly.put(0); native::begin(L"\\q\\");
    openMark=true; assert(!native::startTrial() && openMark); // another process won
    failFlush=true; assert(!begin() && !marked && !openMark);
    failFlush=false; assert(begin() && marked==1 && flushed && openMark);
    assert(native::startTrial() && marked==1);
    assert(begin() && marked==2 && flushed && openMark); // one interruption, retry
    native::images[0].handle=(void*)1; native::images[0].checks=2;
    native::images[1].handle=(void*)2; native::images[1].checks=1;
    assert(!native::verified());
    native::images[1].checks=2; assert(native::verified());
    native::images[0]=native::images[1]={};
    native::finishTrial(); assert(!marked && !openMark);
    const unsigned before=opens;
    native::clear(); // hide and reopen after verification
    assert(native::startTrial() && native::trial==native::Trying && opens==before+1 && marked==2);
    native::finishTrial(); assert(!marked && !openMark);
    // A later buffer in the same retrying process still carries the previous interruption.
    assert(native::startTrial() && marked==2);
    assert(!begin() && motion.copyOnly.get() && marked==2);
    marked=0; // clear data
    assert(begin() && marked==1); // new app, fresh count
    assert(begin() && marked==2);
    assert(!begin() && motion.copyOnly.get() && !openMark);
    native::clear(); assert(marked==2 && !begin() && marked==2);
    marked=0; // clear data
    assert(begin() && begin()); // clean stop during the retry
    native::clear(); assert(!marked && !openMark);
    assert(native::startTrial() && marked==2);
    native::clear(); assert(!marked && !openMark);
}
// ---- the source
struct Unit { std::vector<Byte> d; U w,h; }; static std::deque<Unit> q; static std::mutex qm; static std::atomic<bool> stop{false},present{true}; static std::atomic<int> wants;
static std::atomic<U> sourceEpoch{1};
static U s_epoch() { return sourceEpoch.load(); }
static bool s_over() { return stop; } static bool s_pause() { return !motion.takes.get(); } static void s_want() { ++wants; }
static std::atomic<int> snapshot{-1};
static U layout(Byte n) { return n<100 ? 5 : 10; }
static const Byte *s_peek(U &n,U &w,U &h,bool) { std::lock_guard<std::mutex> l(qm); if(q.empty()) return 0; motion.inputTag=layout(q.front().d[0]); n=(U)q.front().d.size(); w=q.front().w; h=q.front().h; return q.front().d.data(); }
static void s_pop() { std::lock_guard<std::mutex> l(qm); q.pop_front(); }
static void put(Byte n,U size,U w=0,U h=0) { std::lock_guard<std::mutex> l(qm); q.push_back({std::vector<Byte>(size,n),w,h}); }
static std::atomic<int> shown{-1},uploaded{-1},count; static std::atomic<U> shownW,delay{1};
static std::atomic<bool> hold{false},reading{false};
static void screen() {
    while(alive) {
        if(!motion.takes.get() || !motion.claim(Motion::Fresh,Motion::Drawing)) { Sleep(1); continue; }
        const U w=motion.vw,h=motion.vh;
        const auto f=motion.frame;
        const Byte n=f.y ? f.y[0] : motion.pixels[0];
        assert(motion.outputTag==layout(n));
        if(!f.y && !motion.copyOnly.get()) snapshot=n;
        reading=true;
        while(hold) Sleep(1);
        Sleep(delay);
        if(f.y) {
            assert(f.pitch==((w+31)&~31u) && f.uv==f.y+f.pitch*((h+31)&~31u));
            motion.pack(); // the very same frame is needed if the import fails
        }
        for(U i=0;i<w*h*3/2;i++) assert(motion.pixels[i]==(i<w*h?n:(Byte)(n^0x80)));
        reading=false;
        motion.ready.put(f.y ? Motion::Retained : Motion::Empty);
        if(present) { shownW=w; ++count; shown=n; }
        uploaded=n;
    }
}
static void until(int n) { for(int i=0;i<4000 && shown!=n;i++) Sleep(1); assert(shown==n); }
static void transitions() {
    using namespace shared;
    static Area memory;
    area=&memory;
    shared::clear();
    projection::Queue queue; queue.attach(area);
    alignas(4) Byte packet[8]={0,0,0,1,0x65},out[8]; U n=0;
    configuration(Whole); U full=tag();
    configuration(Whole); assert(tag()==full);
    assert(shared::put(packet,5));
    configuration(Tile); U tile=tag();
    assert(shared::put(packet,5));
    configuration(Whole); U back=tag();
    assert(shared::put(packet,5));
    assert(full!=back && (full&3)==Whole && (tile&3)==Tile);
    queue.poll(10); queue.poll(20);
    for(U expected:{full,tile,back}) {
        assert(queue.next(out,n)==projection::Queue::Ready && queue.tag==expected && n==5);
    }
    queue.attach(area); assert(!queue.tag);
    const U previousEpoch=shared::epoch();
    shared::clear(); assert(shared::epoch()==previousEpoch+1);
    configuration(Whole); assert(tag()!=back);
    queue.attach(area); queue.poll(30); queue.poll(40);
    assert(queue.next(out,n)==projection::Queue::Wait);
    area=nullptr;
    for(U t=0;t<=250;t++) {
        auto a=fit({10,112,748,397},Whole,t), b=fit({10,112,748,856},Tile,t);
        assert(a.x>=10 && a.y>=112 && a.x+a.w<=758 && a.y+a.h<=509);
        assert(b.x>=10 && b.y>=112 && b.x+b.w<=758 && b.y+b.h<=968);
        assert(abs(a.w*(int)MainHeight-a.h*(int)MainWidth)<1600 && abs(b.w*(int)TileHeight-b.h*(int)Canvas)<1600);
    }
    Animation a={};
    a.step(Whole,full,full,true,0,10);
    assert(a.upload && !a.hold);
    a.step(Whole,full,full,true,20,140);
    assert(!a.upload && a.again && a.progress==130);
    a.step(Tile,full,full,true,0,300); // radio moves first
    assert(a.hold && !a.upload && a.tag[a.old]==full);
    a.step(Tile,tile,full,true,0,350); // VideoConfig ahead of the decoder
    assert(a.hold && !a.upload);
    a.step(Tile,tile,tile,true,0,400);
    assert(a.blend && a.again && a.upload && a.tag[a.old]==full);
    a.step(Tile,tile,0,false,0,500); // finish on a still picture
    assert(!a.hold && !a.blend && !a.again);
    a.step(Tile,back,back,true,0,600); // phone moves first
    assert(a.hold && a.tag[a.old]==tile);
    a.step(Whole,back,0,false,0,650);
    assert(!a.hold && a.blend && a.tag[a.old]==tile);
    a.step(Tile,back,0,false,0,700); // rapid reversal and no matching frame
    assert(a.hold && !a.blend);
    a.step(Tile,back,0,false,0,2200);
    assert(!a.hold && !a.again);
}
static void slowMapRestart() {
    source={s_over,s_pause,s_peek,s_pop,s_want,nullptr,s_epoch};
    motion.takes.put(1);
    std::thread e(engine),d([]{ run(0); });
    put(11,5000,640,480);
    for(unsigned i=0;i<2000 && !motion.ready.get();i++) Sleep(1);
    assert(motion.claim(Motion::Fresh,Motion::Drawing));
    const U old=motion.epoch;
    ++sourceEpoch; put(22,5000,960,720);
    // The plane can take longer than the former 200 ms timeout. Both the
    // packed pixels and their dimensions belong to it until it releases them.
    Sleep(450);
    assert(motion.ready.get()==Motion::Drawing && motion.epoch==old && motion.vw==640 && motion.vh==480);
    assert(motion.pixels[0]==11 && motion.pixels[640*480]==(11^0x80));
    motion.ready.put(Motion::Empty);
    for(unsigned i=0;i<2000 && !motion.ready.get();i++) Sleep(1);
    assert(motion.claim(Motion::Fresh,Motion::Drawing) && motion.epoch==sourceEpoch && motion.vw==960 && motion.vh==720);
    assert(motion.pixels[0]==22 && motion.pixels[960*720]==(22^0x80));
    ++sourceEpoch; put(33,5000,800,600); Sleep(100);
    stop=true; d.join();                                  // stopping never waits for an abandoned packed frame
    assert(motion.ready.get()==Motion::Drawing && motion.pixels[0]==22 && motion.vw==960);
    motion.ready.put(Motion::Empty);
    alive=false; e.join();
    assert(!buffers && opened==closed); puts("slow instrument frame release: OK");
}
int main(int argc,char **argv) {
    if(argc==2 && !strcmp(argv[1],"map-frame")) { slowMapRestart(); return 0; }
    transitions();
    trials();
    // Check both byte orders, ambiguous pixels and a bad sample in the UV plane.
    motion.vw=748; motion.vh=856;
    alignas(16) static Byte data[16+768*864*3/2];
    memset(data,0xEE,sizeof data);
    Buffer b={}; b.data=data; b.capacity=sizeof data; b.offset=16; b.length=b.capacity-b.offset;
    assert(motion.publish(&b,768,864,true));
    assert(motion.frame.y==data+16 && motion.frame.uv==data+16+768*864);
    Byte sample[32*8*4]; memset(sample,0xEE,sizeof sample);
    assert(native::compare(motion.frame,748,856,sample)==0);
    data[16+768*(856/8)+4*((748/4)/64)]=23; sample[0]=23;
    assert(native::compare(motion.frame,748,856,sample)==1);
    sample[0]=0xEE; sample[2]=23;
    assert(native::compare(motion.frame,748,856,sample)==2);
    sample[600]=44;
    assert(native::compare(motion.frame,748,856,sample)==-1);
    motion.drain();
    b.length=768*(864+856/2); b.capacity=b.length+b.offset;
    assert(motion.publish(&b,768,864,true) && !motion.frame.y); // no padding for a full pixmap
    motion.drain();
    --b.length;
    assert(!motion.publish(&b,768,864,true) && !motion.ready.get());
    source={s_over,s_pause,s_peek,s_pop,s_want,native::clear,s_epoch}; motion.takes.put(1);
    std::thread e(engine),s(screen),d([]{ run(0); });
    put(9,40); for(int i=0;i<200 && !wants;i++) Sleep(1); Sleep(30); assert(wants && !opened);            // no beginning: left out, a whole picture asked for
    put(1,12000,64,48); for(Byte i=2;i<=40;i++) put(i,(U)i*301); until(40); assert(opened==1 && shownW==64);
    delay=60; const int before=count; for(Byte i=41;i<=80;i++) put(i,900); until(80); assert(count-before<20 && motion.skipped.get()>10); delay=1;   // a slow screen still ends on the last
    put(90,5000,800,shared::MainHeight); put(91,5001); until(91); assert(opened==2 && closed==1 && shownW==800);          // another size
    // Both visible moves keep the same decoder, even while the two rectangles disagree.
    auto move=[](unsigned place,unsigned confirmed) {
        const auto video=shared::mainVideo(place,confirmed);
        motion.takes.put(video.decode);
        present=video.show;
        return video.show;
    };
    for(unsigned target:{shared::Tile,shared::Whole}) {
        assert(!move(target,target==shared::Tile ? shared::Whole : shared::Tile));
        assert(motion.takes.get());
        const Byte frame=100+target;
        const int before=count;
        put(frame,5001,800,shared::MainHeight);
        for(int i=0;i<1000 && uploaded!=frame;i++) Sleep(1);
        assert(uploaded==frame && count==before);
        assert(move(target,target));
        put(frame+10,5001); until(frame+10);
        assert(opened==2 && closed==1);
    }
    assert(snapshot==91); // last imported whole frame was saved before returning it to OMX
    // A phone can change both the layout and coded dimensions. Cache the old imported
    // frame before the decoder is reopened at the new size.
    put(96,5001,748,shared::MainHeight); until(96);
    assert(snapshot==111 && opened==3 && closed==2 && shownW==748 && !motion.handoff.get());
    assert(!shared::mainVideo(shared::Tile,shared::Hidden).decode);
    assert(!shared::mainVideo(shared::Tile,shared::Unknown).decode);
    assert(shared::mainVideo(shared::Whole,shared::Unknown).show);
    // A redraw can borrow the last picture again. Pausing must wait for a draw to finish.
    assert(motion.claim(Motion::Retained,Motion::Drawing));
    motion.ready.put(Motion::Retained);
    hold=true; put(97,5001);
    for(int i=0;i<1000 && !reading;i++) Sleep(1);
    assert(reading && motion.frame.y);
    assert(!move(shared::Hidden,shared::Tile)); Sleep(250); assert(motion.ready.get()==Motion::Drawing && closed==2);
    motion.copyOnly.put(1); hold=false; Sleep(120); assert(closed==3 && !buffers);
    assert(move(shared::Whole,shared::Whole)); put(92,30); put(93,77,800,shared::MainHeight); until(93); assert(opened==4 && !motion.frame.y);
    fault.put(5); Sleep(400); put(94,77,800,shared::MainHeight); until(94); assert(opened==5 && !ended.get());              // it goes on after an error
    // A new main stream can have the same coded size. It still needs its own decoder state.
    ++sourceEpoch;
    put(98,77,800,shared::MainHeight); until(98);
    assert(opened==6 && closed==5 && !ended.get() && motion.epoch==sourceEpoch);
    put(95,77,2000,856); Sleep(100); fault.put(5); Sleep(600);
    stop=true; d.join(); alive=false; e.join(); s.join(); assert(!buffers && opened==closed); puts("OK");
}
