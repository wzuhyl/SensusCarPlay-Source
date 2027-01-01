#pragma once
// The CarPlay picture on the driver display. On IHU 3.2 GraphicsLib.dll keeps a
// table of planes: number 1 is the 640x480 place where the navigation draws its
// map. The place is wiped and given back when the phone is not heard for three
// seconds, so that an old map never stays in front of the driver.
#include "plane.h"
namespace dim {
using U=unsigned;
using hw::motion; using hw::Motion;
enum : U { W=640, H=480, Quiet=session::MapIdle+session::MapProbeWait+500 };
struct Surface { int w,h,zero; U shown,back,more[11]; };
struct Window { int w,h; U first,second; int spare[8]; };       // EGL keeps its address
static Window window;
static volatile U finished,drawn,code;
enum : U { RepairPending=11, ForeignPlane=12 };
static hw::Counter presented,presentedEpoch;             // only newly presented picture data, even in the shared EGL path
static void newPicture(U epoch) { presentedEpoch.put(epoch); presented.put(presented.get()+1); }

// The phone draws for this very size. Read from photos of a V90: the gauges cover the
// sides, so everything between 88 and 552 is seen, from line 34 to 414, right
// above the thin line over the trip data. The picture goes under the gauges and ends at those lines. What the
// phone writes on it stays a little inside (safeArea in session.h).
enum : U { Top=34, Lines=380 };
static hw::Counter lastAt;                                // when the phone was last heard, with a map open
static U streamEpoch() { return hw::source.epoch ? hw::source.epoch() : 0; }
static U draw() {
    HANDLE g=LoadLibraryW(L"GraphicsLib.dll"),e=LoadLibraryW(L"libEGL.dll"),s=LoadLibraryW(L"libGLESv2.dll");
    if(!g || !e || !s) return 1;
#define DIM_FN(lib,prefix,n,r,...) auto n=(r(*)(__VA_ARGS__))GetProcAddressW(lib,prefix L## #n); if(!n) { ihu_log(L"[dim] missing " L## #n); return 2; }
#define DIM_G(n,r,...) DIM_FN(g,L"NGFX_",n,r,__VA_ARGS__)
#define DIM_E(n,r,...) DIM_FN(e,L"egl",n,r,__VA_ARGS__)
#define DIM_L(n,r,...) DIM_FN(s,L"gl",n,r,__VA_ARGS__)
    DIM_G(GetSurfaceInfo,void,int,U,Surface*)
    DIM_G(Show,void,U)
    DIM_E(GetDisplay,void*,void*)
    DIM_E(Initialize,U,void*,int*,int*)
    DIM_E(GetError,int,void)
    DIM_E(ChooseConfig,U,void*,const int*,void**,int,int*)
    DIM_E(CreateContext,void*,void*,void*,void*,const int*)
    DIM_E(DestroyContext,U,void*,void*)
    DIM_E(CreateWindowSurface,void*,void*,void*,void*,const int*)
    DIM_E(DestroySurface,U,void*,void*)
    DIM_E(MakeCurrent,U,void*,void*,void*,void*)
    DIM_E(SwapInterval,U,void*,int)
    DIM_E(SwapBuffers,U,void*,void*)
    DIM_L(CreateProgram,U,void)
    DIM_L(CreateShader,U,U)
    DIM_L(ShaderSource,void,U,int,const char**,const int*)
    DIM_L(CompileShader,void,U)
    DIM_L(AttachShader,void,U,U)
    DIM_L(BindAttribLocation,void,U,U,const char*)
    DIM_L(LinkProgram,void,U)
    DIM_L(GetProgramiv,void,U,U,int*)
    DIM_L(UseProgram,void,U)
    DIM_L(GetUniformLocation,int,U,const char*)
    DIM_L(Uniform1i,void,int,int)
    DIM_L(ActiveTexture,void,U)
    DIM_L(PixelStorei,void,U,int)
    DIM_L(TexSubImage2D,void,U,int,int,int,int,int,U,U,const void*)
    DIM_L(GenTextures,void,int,U*)
    DIM_L(BindTexture,void,U,U)
    DIM_L(TexParameteri,void,U,U,int)
    DIM_L(TexImage2D,void,U,int,int,int,int,int,U,U,const void*)
    DIM_L(Viewport,void,int,int,int,int)
    DIM_L(VertexAttribPointer,void,U,int,U,unsigned char,int,const void*)
    DIM_L(EnableVertexAttribArray,void,U)
    DIM_L(DrawArrays,void,U,int,int)
    DIM_L(Clear,void,U)
    DIM_L(Enable,void,U)
    DIM_L(Disable,void,U)
    DIM_L(Scissor,void,int,int,int,int)
    DIM_L(Finish,void,void)
    auto glError=(U(*)(void))GetProcAddressW(s,L"glGetError"); if(!glError) return 2;
#undef DIM_L
#undef DIM_E
#undef DIM_G
#undef DIM_FN
    static Surface at;
    at=Surface{};
    GetSurfaceInfo(0,1,&at);
    for(int i=0;i<4;i++) { Surface o={}; GetSurfaceInfo(0,i,&o); ihu_log(L"[dim] surface %d: %d x %d, %x, shown %x, back %x, %x %x %x %x %x %x",i,o.w,o.h,(U)o.zero,o.shown,o.back,o.more[0],o.more[1],o.more[2],o.more[3],o.more[4],o.more[5]); }
    if(at.w!=W || at.h!=H || !at.shown || !at.back || at.shown==at.back || at.shown==~0u || at.back==~0u || ((at.shown|at.back)&15)) return 3;
    void *display=GetDisplay(0);
    if(!display || !Initialize(display,0,0)) return 4;
    const int want[]={0x3020,32,0x3024,8,0x3023,8,0x3022,8,0x3021,8,0x3033,4,0x3040,4,0x3038},two[]={0x3098,2,0x3038};
    void *config=0; int n=0;
    if(!ChooseConfig(display,want,&config,1,&n) || n<1) return 5;
    void *context=CreateContext(display,config,0,two);
    if(!context) return 6;
    window=Window{W,H,at.shown,at.back,{}};
    void *surface=CreateWindowSurface(display,config,&window,0);
    U code=0,frames=0,same=0,last=0;
    if(!surface || !MakeCurrent(display,surface,surface,context)) code=7;
    else {
        SwapInterval(display,1);
        const char *vertex="attribute highp vec2 p; varying highp vec2 v; void main(){v=p*vec2(.5,-.5)+.5;gl_Position=vec4(p,0.,1.);}";
        // The phone sends full range, BT.601.
        const char *parts[]={vertex,
            "precision mediump float; varying highp vec2 v; uniform sampler2D a,b; void main(){float y=texture2D(a,v).r;"
            "vec2 c=texture2D(b,v).ra-.50196; gl_FragColor=vec4(y+1.402*c.y,y-.344*c.x-.714*c.y,y+1.772*c.x,1.);}"};
        U program=CreateProgram(),texture[2]={};
        for(U k=0;k<2;k++) { U part=CreateShader(k?0x8B30:0x8B31); ShaderSource(part,1,parts+k,0); CompileShader(part); AttachShader(program,part); }
        BindAttribLocation(program,0,"p"); LinkProgram(program);
        int linked=0; GetProgramiv(program,0x8B82,&linked);
        if(!linked) code=8;
        else {
            UseProgram(program);
            Uniform1i(GetUniformLocation(program,"a"),0); Uniform1i(GetUniformLocation(program,"b"),1);
            GenTextures(2,texture);
            PixelStorei(0xCF5,1);
            for(U i=0;i<2;i++) {
                ActiveTexture(0x84C0+i); BindTexture(0xDE1,texture[i]);
                for(U k=0;k<4;k++) TexParameteri(0xDE1,0x2800+k,k<2?0x2601:0x812F);
            }
            static const float corners[]={-1,-1,1,-1,-1,1,1,1};
            EnableVertexAttribArray(0); VertexAttribPointer(0,2,0x1406,0,0,corners);
            U width=0,height=0,shownEpoch=streamEpoch();
            bool on=false;
            // The last to flip before the display's beat is seen, so ours is given late, just in
            // time: a frame of the navigation in between has little time left to win.
            U wait=0,most=12,steady=0,beat=GetTickCount(),missed=0,between=0,mine=0;
            motion.takes.put(1);
            while(!code && !finished) {
                const U epoch=streamEpoch();
                bool fresh=motion.claim(Motion::Fresh,Motion::Drawing);
                if(fresh && motion.epoch!=epoch) { motion.ready.put(Motion::Empty); fresh=false; }
                const U now=GetTickCount();
                if(on && (shownEpoch!=epoch || (!fresh && (int)(now-lastAt.get())>(int)Quiet))) {
                    on=false;
                    Disable(0xC11);
                    for(U k=0;k<3 && !code;k++) { Clear(0x4000); if(!SwapBuffers(display,surface)) code=9; }
                    if(fresh) motion.ready.put(Motion::Fresh);    // draw the new stream after clearing the old plane
                    ihu_log(L"[dim] phone not heard, display given back after %u frames",frames);
                    continue;
                }
                // Navi.exe draws its own map into the same two buffers. Until it can be kept from
                // that, ours is drawn with every beat of the display, so that its map lasts one at most.
                if(!fresh && !on) { Sleep(3); continue; }
                GetSurfaceInfo(0,1,&at);
                if(on && at.shown==last) ++same;
                last=at.shown;
                if(fresh) {
                    const U vw=motion.vw,vh=motion.vh;
                    for(U i=0;i<2;i++) {
                        const U format=i?0x190A:0x1909;
                        ActiveTexture(0x84C0+i);
                        if(width!=vw || height!=vh) TexImage2D(0xDE1,0,format,vw>>i,vh>>i,0,format,0x1401,0);
                        TexSubImage2D(0xDE1,0,0,0,vw>>i,vh>>i,format,0x1401,motion.pixels+i*vw*vh);
                    }
                    width=vw; height=vh;
                    shownEpoch=epoch;
                }
                Disable(0xC11); Clear(0x4000);
                Viewport(0,0,W,H);
                Scissor(0,(int)(H-Top-Lines),W,Lines); Enable(0xC11);
                DrawArrays(5,0,4);
                if(frames%60==0) Show(1);       // the navigation switches the plane off when it has no map
                Finish();
                if(on && wait) Sleep(wait);
                GetSurfaceInfo(0,1,&at);
                if(on && mine && at.shown!=mine) ++between;
                const bool ok=SwapBuffers(display,surface);
                GetSurfaceInfo(0,1,&at);
                mine=at.shown;
                const U took=GetTickCount()-beat;
                beat+=took;
                if(on && took>20) { ++missed; steady=0; most=wait>2 ? wait-1 : 1; wait=wait>2 ? wait-2 : 0; }
                else if(++steady>=30) { steady=0; if(wait<most) ++wait; else if(most<12 && frames%600<30) ++most; }
                if(fresh) motion.ready.put(Motion::Empty);
                if(!ok) { code=9; break; }
                if(fresh) newPicture(epoch);
                if(!on) ihu_log(L"[dim] map %u x %u on the driver display, GL error %u",width,height,glError());
                on=true;
                ++frames; drawn=drawn+1;
                // How often it got in between, for the report: it depends on what the display is set to.
                if(frames%1800==0) ihu_log(L"[dim] %u frames, not seen %u, another in between %u, late by %u ms, beats missed %u, buffers %x %x",frames,same,between,wait,missed,at.shown,at.back);
            }
            motion.takes.put(0);
            Disable(0xC11);
            // Transparent again. Never NGFX_Hide: the navigation uses the same switch.
            for(U k=0;k<3 && code!=9;k++) { Clear(0x4000); if(!SwapBuffers(display,surface)) code=10; }
            Finish();
        }
    }
    if(code) ihu_log(L"[dim] EGL error %x",(U)GetError());
    MakeCurrent(display,0,0,0);
    if(surface) DestroySurface(display,surface);
    DestroyContext(display,context);
    ihu_log(L"[dim] frames %u, not seen on the display %u",frames,same);
    return code;
}
// The better way: in memory of our own (plane.h). True: it worked until the end.
static volatile U own;                                    // 1: it works
static bool drawOwn() {
    // As Qt does before it touches the display's library
    HANDLE e=LoadLibraryW(L"libEGL.dll");
    auto display=e ? (void*(*)(void*))GetProcAddressW(e,L"eglGetDisplay") : 0;
    auto start=e ? (U(*)(void*,int*,int*))GetProcAddressW(e,L"eglInitialize") : 0;
    if(display && start) start(display(0),0,0);
    if(!plane::lookUp()) return false;
    motion.takes.put(1);
    bool good=true;
    U shownEpoch=streamEpoch();
    while(good && !finished) {
        const U epoch=streamEpoch();
        if(plane::open_ && shownEpoch!=epoch && !(good=plane::close())) break;
        if(!motion.claim(Motion::Fresh,Motion::Drawing)) {
            if(plane::open_ && (int)(GetTickCount()-lastAt.get())>(int)Quiet) { ihu_log(L"[dim] phone not heard, display given back"); good=plane::close(); }
            else good=plane::stay();
            Sleep(4);
            continue;
        }
        if(motion.epoch!=epoch) { motion.ready.put(Motion::Empty); continue; }
        good=plane::draw(motion.pixels,motion.vw,motion.vh,Top,Lines);
        motion.ready.put(Motion::Empty);
        if(good) { shownEpoch=epoch; ++drawn; own=1; newPicture(epoch); }
    }
    motion.takes.put(0);
    own=good;
    // The driver may keep reading a private pixmap after an unsuccessful
    // restore. Never return from this worker while its addresses are live.
    for(unsigned i=0;!plane::close();i++) {
        if(!i) ihu_log(L"[dim] restoring original driver display; keeping the private buffers alive");
        if(i==20) { code=RepairPending; ihu_log(L"[dim] waiting for the driver to restore its original addresses"); }
        Sleep(i<20 ? 100 : 500);
    }
    if(code==RepairPending) code=0;
    return good;
}
static DWORD run(void*) {
    ihu_log(L"[dim] starts");
    auto set=(BOOL(*)(HANDLE,int))GetProcAddressW(LoadLibraryW(L"coredll.dll"),L"CeSetThreadPriority");
    if(set) set((HANDLE)(size_t)0x41,245);                // 0x41: this thread
    if(plane::recoveryPending) code=RepairPending;
    else if(!drawOwn() && !plane::ours && !finished) {
        if(plane::recoveryPending || plane::foreignPlane || plane::stop) {
            code=plane::recoveryPending ? RepairPending : ForeignPlane;
        } else {
            ihu_log(L"[dim] not in memory of our own: together with the navigation, as before");
            // A beat that is missed belongs to the other map.
            if(set) set((HANDLE)(size_t)0x41,230);
            code=draw();
        }
    }
    ihu_log(L"[dim] end, code %u, frames %u",code,drawn);
    motion.takes.put(0);
    finished=2;
    return code;
}
}
