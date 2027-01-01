#pragma once
#include "fault.h"
// The map on the driver display, in memory of its own. After plane.c of SensusAndroidAutoPlus by
// aaayd (GPL-3.0), whose way this is, with its numbers and its precautions.
//
// The radio's navigation draws into the two buffers of that display whenever it likes, so a map
// drawn into the same two flickers. The display reads them from two addresses, which are set when
// the radio starts. Here both are pointed at a buffer of ours. The navigation goes on with its
// own two, unseen, and at the end the two addresses are put back.
//   open:  the display must hold exactly the addresses that the radio's library says, or hands off
//   draw:  the picture into the buffer that is not shown, then both addresses to it
//   close: the car's addresses first, only then our memory is given back
// The addresses stay when a program dies. So data\plane.own says for as long as it lasts that
// they are ours: a crash puts them back at once, or else the next start does.
namespace plane {
using U=unsigned; using Byte=unsigned char;
enum : U { W=640, H=480, Size=W*H*4, Guard=0x5afe0b1d };
enum : U { First=0x1b6, Second=0x1b7, Order=0x27d, Place=0xf0, Ours=0x20 };     // the driver's numbers: two addresses; which planes are shown, four bits each
enum : U { Read=0x8000000c, Write=0x80000008, Version=0x12090003 };
enum : U { TakenMost=10, Rest=20 };                       // Rest: a picture of the display takes 17 ms
struct Object { U body[256],guard[4]; };                  // the radio's largest one is known to have 0xd4 bytes
struct Region { void *base,*first; U firstProtect; size_t size; U state,protect,type; };
struct Surface { int w,h,zero; U shown,back,more[11]; };
static struct {
    void (*make)(void*),(*end)(void*); int (*open)(void*,int,int); void (*show)(void*,int); int (*width)(void*),(*height)(void*);
    U (*front)(void*),(*back)(void*); void *(*reserve)(int,int,Surface*); int (*release)(void*);
    void (*viewMake)(void*),(*viewEnd)(void*); int (*view)(void*,U,U,size_t*); int (*viewClose)(void*);
    DWORD (*query)(const void*,Region*,DWORD); BOOL (*control)(HANDLE,DWORD,void*,DWORD,void*,DWORD,DWORD*,void*);
} f;
static HANDLE driver;
static wchar_t folder[300];
static Object window[2] __attribute__((aligned(64)));
static bool built[2],viewed[2],full[2];
static void *piece[2]; static Byte *mem[2]; static U phys[2],cars[2];
static volatile int ours,changing,stop;                   // the display may be reading our memory; between the last look and the write; nothing more goes on it
static bool open_,marked;
static U next,frames,taken,lastAt,shownAt;

// ---- notes on the disk
static void name(wchar_t *w,const wchar_t *what) { wsprintfW(w,L"%sdata\\%s",folder,what); }
static bool there(const wchar_t *what,void *to=0,U n=0) {
    wchar_t w[340]; DWORD got=0; name(w,what);
    HANDLE h=CreateFileW(w,GENERIC_READ,FILE_SHARE_READ,0,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,0);
    if(h==INVALID_HANDLE_VALUE) return false;
    const bool ok=!n || (ReadFile(h,to,n,&got,0) && got==n);
    CloseHandle(h);
    return ok;
}
static bool keep(const wchar_t *what,const void *from,U n) {
    wchar_t w[340]; DWORD put=0; name(w,what);
    HANDLE h=CreateFileW(w,GENERIC_WRITE,0,0,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL|0x80000000u,0);     // written through
    if(h==INVALID_HANDLE_VALUE) return false;
    bool ok=WriteFile(h,from,n,&put,0) && put==n;
    ok=FlushFileBuffers(h) && ok;
    CloseHandle(h);
    return ok;
}
static void forget(const wchar_t *what) { wchar_t w[340]; name(w,what); DeleteFileW(w); }
// How many starts in a row have ended before the map had settled, as a digit. One may be the car that was switched off
static void mark(bool on,Byte n='1') { if(on==marked) return; marked=on; if(on) keep(L"plane.try",&n,1); else forget(L"plane.try"); }

// ---- the display's registers
static bool get(U number,U &value) { DWORD got=0; return f.control(driver,Read,&number,4,&value,4,&got,0) && got==4; }
static bool both(U first,U second) {                      // in one call, with the driver's own lock around the two
    U a[7]={2,First,first,~0u,Second,second,~0u},none[4]; DWORD got=0;
    return f.control(driver,Write,a,sizeof a,none,sizeof none,&got,0)!=0;
}
static bool lookUp() {
    static int done;
    if(done) return done>0;
    done=-1;
    HANDLE g=LoadLibraryW(L"GraphicsLib.dll"),core=LoadLibraryW(L"coredll.dll");
    if(!g || !core) return false;
    const struct { void *to; HANDLE from; const wchar_t *name; } all[]={
        {&f.make,g,L"??0NPrimarySurface@@QAA@XZ"},{&f.end,g,L"??1NPrimarySurface@@UAA@XZ"},{&f.open,g,L"?Open@NPrimarySurface@@QAAHHH@Z"},{&f.show,g,L"?Show@NPrimarySurface@@QAAXH@Z"},
        {&f.width,g,L"?GetWidth@NSurface@@QAAHXZ"},{&f.height,g,L"?GetHeight@NSurface@@QAAHXZ"},{&f.front,g,L"?GetCurrentDisplayingAddress@NSurface@@QAAKXZ"},{&f.back,g,L"?GetCurrent3DRenderAddress@NSurface@@QAAKXZ"},
        {&f.reserve,g,L"NGFX_CreatePixmapSurface"},{&f.release,g,L"NGFX_DeletePixmapSurface"},{&f.viewMake,g,L"??0NUGMAccess@@QAA@XZ"},{&f.viewEnd,g,L"??1NUGMAccess@@UAA@XZ"},
        {&f.view,g,L"?Open@NUGMAccess@@QAAHKKPAK@Z"},{&f.viewClose,g,L"?Close@NUGMAccess@@QAAHXZ"},{&f.query,core,L"VirtualQuery"},{&f.control,core,L"DeviceIoControl"}};
    for(auto &a:all) { void *p=(void*)GetProcAddressW(a.from,a.name); if(!p) { ihu_log(L"[plane] missing %s",a.name); return false; } memcpy(a.to,&p,sizeof p); }
    done=1;
    return true;
}
static bool openDriver() {
    static wchar_t version[]=L"11.103"; DWORD got=0;
    if(driver) return true;
    HANDLE h=CreateFileW(L"DTD1:",GENERIC_READ|GENERIC_WRITE,0,0,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,0);
    if(h==INVALID_HANDLE_VALUE) { ihu_log(L"[plane] the display's driver cannot be opened, error %u",GetLastError()); return false; }
    if(!f.control(h,Version,version,sizeof version,0,0,&got,0)) { ihu_log(L"[plane] the display's driver is another version than 11.103"); CloseHandle(h); return false; }
    driver=h;
    return true;
}
static void fresh(Object &o) { memset(&o,0,sizeof o); for(U &g:o.guard) g=Guard; }
static bool whole(const Object &o) { for(U g:o.guard) if(g!=Guard) return false; return true; }
static bool apart(U a,U b) { return a && b && !((a|b)&15) && a<=~0u-Size && b<=~0u-Size && (a<b ? b-a : a-b)>=Size; }
// The addresses that the car's own programs draw to, in the order of the two registers
static bool carsOwn(U &a,U &b,bool show) {
    static Object s __attribute__((aligned(64)));
    fresh(s);
    f.make(s.body);
    bool ok=f.open(s.body,1,0)==1 && whole(s) && s.body[2]==2 && f.width(s.body)==(int)W && f.height(s.body)==(int)H;     // word 2: the number of its plane
    if(ok) {
        const U shown=f.front(s.body);
        a=s.body[8]; b=s.body[9];
        ok=apart(a,b) && (shown==a || shown==b);
    } else ihu_log(L"[plane] surface 1 is not as we know it: plane %u",s.body[2]);
    if(ok && show) f.show(s.body,-1);                     // at once, without a flip
    f.end(s.body);
    return ok;
}
static bool isOurs(U a) { return a && (a==phys[0] || a==phys[1]); }
static bool writable(const Byte *p) {
    Region m={};
    if(!p || ((size_t)p&3) || !f.query(p,&m,sizeof m)) return false;
    if(m.state!=0x1000 || (m.protect&0x101) || !(m.protect&0x44)) return false;     // committed; not closed, no guard; read and write
    const size_t at=(size_t)(p-(const Byte*)m.base);
    return at<m.size && Size<=m.size-at;
}

// ---- what is left behind if the program dies
static void crash() {                                     // on any thread
    U a=0,b=0;
    stop=1; __sync_synchronize();
    for(int i=0;i<50 && changing;i++) Sleep(2);           // not for ever: the crash may be in there
    if(!ours || !driver) return;
    const bool known=get(First,a) && get(Second,b);
    if(!known || isOurs(a) || isOurs(b)) both(cars[0],cars[1]);
}
static LONG onCrash(void **p) { if(fault::fatal(p)) crash(); return 0; }       // the search goes on
static void repair() {
    U was[2]={},now[2]={},a=0,b=0; Byte count=0;
    if(!there(L"plane.own")) return;
    there(L"plane.fix",&count,1);
    if(count>=2) { ihu_log(L"[plane] putting the car's map back has ended the program twice: it is left alone. A restart of the radio does it"); forget(L"plane.own"); forget(L"plane.fix"); return; }
    ++count; keep(L"plane.fix",&count,1);
    bool done=!there(L"plane.own",was,sizeof was);        // shorter: it ended before anything was changed
    if(!done && lookUp() && openDriver() && carsOwn(a,b,false) && get(First,now[0]) && get(Second,now[1])) {
        const bool left=(now[0]==was[0] || now[0]==was[1]) && (now[1]==was[0] || now[1]==was[1]) && !(now[0]==a && now[1]==b);
        done=!left || both(a,b);
        ihu_log(L"[plane] the last run ended with its map on the driver display; the car's own is back: %u, by us: %u",done,left);
    }
    if(done) forget(L"plane.own"); else ihu_log(L"[plane] the last run ended with its map on the driver display, and it cannot be looked at");
    forget(L"plane.fix");
}

// ---- open and close. close: false, the display does not take the car's addresses, and all stays
static bool close() {
    if(ours) {
        U a=0,b=0;
        const bool known=get(First,a) && get(Second,b);
        if(!known || isOurs(a) || isOurs(b)) {            // another's addresses are not touched
            if(carsOwn(a,b,false)) { cars[0]=a; cars[1]=b; }
            if(!both(cars[0],cars[1])) { ihu_log(L"[plane] the car's addresses cannot be put back"); return false; }
        }
        Sleep(3*Rest);                                    // the display still reads the old one until its next picture
        forget(L"plane.own");
        ours=0;
    }
    for(int i=1;i>=0;i--) {
        if(viewed[i]) f.viewClose(window[i].body);
        if(built[i]) f.viewEnd(window[i].body);
        if(piece[i]) f.release(piece[i]);
        viewed[i]=built[i]=full[i]=false; piece[i]=0; mem[i]=0; phys[i]=0;
    }
    if(open_) ihu_log(L"[plane] closed after %u frames, taken back %u times",frames,taken);
    open_=false; mark(false);
    return true;
}
static bool refuse(const wchar_t *why,U a,U b) { ihu_log(L"[plane] %s (%x, %x)",why,a,b); close(); return false; }
// 2, or not told: the 12.3-inch driver display, the only one that shows a map
static bool rightDisplay() {
    static U setting[64];                                 // an APS_SystemSetting has 108 bytes
    HANDLE as=LoadLibraryW(L"AppSettingLib.dll");
    auto make=as ? (void*(*)(void*))GetProcAddressW(as,L"??0APS_SystemSetting@@QAA@XZ") : 0;
    auto kind=as ? (unsigned char(*)(void*))GetProcAddressW(as,L"?GetCombinedInstrument@APS_SharedMemoryCarConfigGetter@@QAAEXZ") : 0;
    auto drop=as ? (void(*)(void*))GetProcAddressW(as,L"??1APS_SystemSetting@@UAA@XZ") : 0;
    if(!make || !kind || !drop) return true;
    make(setting);
    int k=kind(setting)&255;
    for(int i=0;!k && i<300 && !stop;i++) { Sleep(10); k=kind(setting)&255; }
    drop(setting);
    ihu_log(L"[plane] the radio says its driver display is of kind %d",k);
    return !k || k==2;
}
static bool open() {
    U a=0,b=0;
    if(open_) return true;
    if(stop || !lookUp()) return false;
    Byte tries='0';
    if(!marked) there(L"plane.try",&tries,1);
    if(tries>='2') { ihu_log(L"[plane] the last two runs ended while this was starting: it is left alone until the data are cleared"); return false; }
    mark(true,(Byte)(tries+1));
    if(!rightDisplay()) return refuse(L"only the 12.3-inch driver display shows a map",0,0);
    if(stop || !openDriver()) { mark(false); return false; }
    if(!carsOwn(cars[0],cars[1],false)) return refuse(L"that is not the driver display's plane as we know it",cars[0],cars[1]);
    // The one check that the numbers of the registers are right
    if(!get(First,a) || !get(Second,b) || a!=cars[0] || b!=cars[1]) return refuse(L"the display reads other addresses than the car's",a,b);
    for(int i=0;i<2;i++) {
        Surface s={}; size_t at=0;
        if(!(piece[i]=f.reserve(W,H,&s))) return refuse(L"no video memory for a buffer",i,0);
        phys[i]=f.back(piece[i]);
        fresh(window[i]);
        f.viewMake(window[i].body); built[i]=true;
        viewed[i]=f.view(window[i].body,phys[i],Size,&at)==1;
        if(!whole(window[i])) return refuse(L"the memory object is larger than expected",i,0);
        if(!viewed[i] || !writable((Byte*)at)) return refuse(L"a buffer is not all there",phys[i],(U)at);
        mem[i]=(Byte*)at; full[i]=false;
    }
    if(!apart(phys[0],phys[1]) || !apart(phys[0],a) || !apart(phys[0],b) || !apart(phys[1],a) || !apart(phys[1],b)) return refuse(L"our memory is not our own",phys[0],phys[1]);
    ihu_log(L"[plane] the car's buffers are %x and %x, ours %x and %x",a,b,phys[0],phys[1]);
    if(!keep(L"plane.own",phys,sizeof phys)) { forget(L"plane.own"); return refuse(L"no note of it can be kept on the disk",0,0); }
    frames=taken=next=0; lastAt=GetTickCount()-Rest;
    return open_=true;
}

// ---- the picture: NV12, full range, BT.601. Only `lines` of it from `top` are seen; around them it is transparent.
// A larger picture (cluster.h) is made smaller on the way: between two lines, then between two points. Its colours, of which there are only
// half as many anyway, between two lines only.
enum : U { Widest=960 };
static void blend(Byte *to,const Byte *a,const Byte *b,U k,U n) {     // four at a time; k of 256 from b
    using Word=U __attribute__((may_alias));
    const U m=0xff00ff;
    for(U i=0;i<n;i+=4) { const U x=*(const Word*)(a+i),y=*(const Word*)(b+i); *(Word*)(to+i)=((x&m)*(256-k)+(y&m)*k)>>8&m | (((x>>8&m)*(256-k)+(y>>8&m)*k)&~m); }
}
static void smaller(const Byte *p,U w,U h,U r,Byte *y,Byte *c) {       // line r of the display
    static U made; static unsigned short at[W],colour[W/2]; static Byte part[W]; static Byte row[Widest] __attribute__((aligned(4)));
    if(made!=w) { made=w; for(U x=0;x<W;x++) { const U s=(2*x+1)*w*128/W-128; at[x]=(unsigned short)(s>>8); part[x]=(Byte)s; } for(U x=0;x<W/2;x++) colour[x]=(unsigned short)((2*x+1)*w/W&~1u); }
    U s=(2*r+1)*h*128/H-128,n=s>>8;
    blend(row,p+n*w,p+(n+1<h ? n+1 : n)*w,s&255,w);
    for(U x=0;x<W;x++) { const U a=row[at[x]],b=row[at[x]+1]; y[x]=(Byte)((a*(256-part[x])+b*part[x])>>8); }
    p+=w*h; h/=2; s=(2*r+1)*h*128/H; s=s>128 ? s-128 : 0; n=s>>8;
    blend(row,p+n*w,p+(n+1<h ? n+1 : n)*w,s&255,w);
    for(U x=0;x<W/2;x++) { c[2*x]=row[colour[x]]; c[2*x+1]=row[colour[x]+1]; }
}
static void paint(U i,const Byte *p,U top,U lines,U w=W,U h=H) {
    static Byte luma[W],chroma[W];
    static U line[W] __attribute__((aligned(64)));        // the display's memory is slow to write in small pieces
    static Byte clip[768]; static int rv[256],gv[256],gu[256],bu[256];
    if(!clip[767]) for(int k=0;k<768;k++) { clip[k]=(Byte)(k<256 ? 0 : k>511 ? 255 : k-256); if(k<256) { const int c=k-128; rv[k]=1436*c/1024; gv[k]=-731*c/1024; gu[k]=-352*c/1024; bu[k]=1815*c/1024; } }
    if(!full[i]) { memset(line,0,sizeof line); for(U r=0;r<H;r++) if(r<top || r>=top+lines) copyAligned(mem[i]+r*W*4,line,sizeof line); full[i]=true; }
    for(U r=top;r<top+lines;r++) {
        const Byte *y=p+r*W,*c=p+(H+r/2)*W;
        if(w!=W) { smaller(p,w,h,r,luma,chroma); y=luma; c=chroma; }
        for(U x=0;x<W;x+=2,c+=2) {
            const int red=rv[c[1]]+256,green=gv[c[1]]+gu[c[0]]+256,blue=bu[c[0]]+256;
            for(U k=0;k<2;k++) { const int l=y[x+k]; line[x+k]=0xff000000u|(U)clip[l+red]<<16|(U)clip[l+green]<<8|clip[l+blue]; }
        }
        copyAligned(mem[i]+r*W*4,line,sizeof line);
    }
}
static bool giveUp(const wchar_t *why,U a,U b) { ihu_log(L"[plane] after %u frames: %s (%x, %x)",frames,why,a,b); return false; }
// Points the display at buffer i. Looks again right before, so that next to nothing can happen in between.
static bool show(U i) {
    U a=0,b=0,order=0;
    if(!get(First,a) || !get(Second,b) || !get(Order,order)) return giveUp(L"the display's driver does not answer",GetLastError(),0);
    if(ours && !(isOurs(a) && isOurs(b))) {
        U now[2]={};
        if(!carsOwn(now[0],now[1],false) || a!=now[0] || b!=now[1]) return giveUp(L"another program has the driver display",a,b);
        if(++taken>TakenMost) return giveUp(L"the car takes the driver display back again and again",a,b);
        cars[0]=a; cars[1]=b;
        ihu_log(L"[plane] the car has set its own addresses again: ours once more");
    }
    if(!ours && (a!=cars[0] || b!=cars[1])) return giveUp(L"the display reads other addresses than the car's",a,b);
    changing=1; __sync_synchronize();
    if(stop) { changing=0; return giveUp(L"the program ends",a,b); }
    ours=1;                                               // before the call: a crash inside it is put right as well
    const bool put=both(phys[i],phys[i]);
    __sync_synchronize(); changing=0;
    if(!put) return giveUp(L"the display does not take our address",phys[i],0);
    shownAt=GetTickCount();
    if((order&Place)!=Ours) {                             // the navigation hides the plane when it has nothing to draw
        if(order&Place) return giveUp(L"another plane has the map's place",order,0);
        if(!carsOwn(a,b,true)) return giveUp(L"the plane cannot be shown",a,b);
    }
    return true;
}
// False: it does not work; close() is next
static bool draw(const Byte *picture,U w,U h,U top,U lines) {
    if(stop || w<W || w>Widest || (w&3) || (h&1) || h*W!=w*H) return giveUp(L"not a picture for this display",w,h);
    if(!open()) return false;
    const U t=GetTickCount();
    if(t-lastAt<Rest) Sleep(Rest-(t-lastAt));             // the other buffer may be on the display still
    static U total,most,gap,cameAt;                       // for the log: how long the painting takes, the longest wait for a picture
    const U began=GetTickCount();
    if(frames && t-cameAt>gap) gap=t-cameAt;
    cameAt=t;
    paint(next,picture,top,lines,w,h);
    const U took=GetTickCount()-began; total+=took; if(took>most) most=took;
    if(!show(next)) return false;
    lastAt=GetTickCount(); next^=1;
    if(!frames++) ihu_log(L"[plane] the first frame is given, after %u ms",lastAt-t);
    if(frames==30) mark(false);
    if(frames%300==0) { ihu_log(L"[plane] %u frames, taken back %u times; 300 painted in %u ms, the slowest %u; the longest without a picture %u ms",frames,taken,total,most,gap); total=most=gap=0; }
    return true;
}
// Between two pictures of a map that stands still
static bool stay() { return !open_ || !frames || GetTickCount()-shownAt<500 || show(next^1); }
static void begin(const wchar_t *base) {
    wsprintfW(folder,L"%s",base);
    auto handler=(void*(*)(DWORD,LONG(*)(void**)))GetProcAddressW(LoadLibraryW(L"coredll.dll"),L"AddVectoredExceptionHandler");
    if(handler) handler(1,onCrash);
    repair();
}
}
