#pragma once
#include "eglimage.h"
#include "animation.h"
namespace hw {
// Called only by the direct afterRendering connection. Repaint the last
// texture even between decoder callbacks since Qt clears its framebuffer.
static Rect where;                                       // of the picture, from the lower left corner
static Counter broken,tile,across;                       // across: how much of the width is shown (shared.h)
static Counter animate,willAt,redraw,blockTouch;
static volatile int fpsShow,fpsValue;                    // engineering mode: the badge of the shown framerate (main.cpp)
static volatile int paintMs;                              // how long the last frame took to upload and draw, in ms (main.cpp)
static const unsigned char *fpsGlyph(char c) {
    static const unsigned char digits[10][7]={
        {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E},{0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},
        {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F},{0x1F,0x02,0x04,0x02,0x01,0x11,0x0E},
        {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02},{0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E},
        {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E},{0x1F,0x01,0x02,0x04,0x08,0x08,0x08},
        {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E},{0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}};
    static const unsigned char f[7]={0x06,0x08,0x08,0x1C,0x08,0x08,0x08};
    static const unsigned char p[7]={0x00,0x00,0x1E,0x11,0x11,0x1E,0x10};
    static const unsigned char s[7]={0x00,0x00,0x0F,0x10,0x0E,0x01,0x1E};
    if(c>='0' && c<='9') return digits[c-'0'];
    if(c=='f') return f; if(c=='p') return p; if(c=='s') return s;
    return 0;
}
static U paint(bool show) {
    static Animation animation;
    static U program, packedProgram, overlay, tex[2][2];
    // Each layout owns its texture dimensions and valid rows, including across an OMX size change.
    struct Picture { U width,height,rows,tag; bool valid; };
    static Picture pictures[2];
    static U streamEpoch;
    static int uCrop,uBend,uLast,uFade,uLuma,uChroma,uColor;
    static int uPImage,uPMode,uPExtent,uPCrop,uPBend;
    redraw.put(0);
    bool playing=motion.takes.get() && !broken.get() &&
        (motion.active.get() || (animate.get() && motion.handoff.get()));
    const U epoch=shared::epoch();
    if(streamEpoch!=epoch) {
        streamEpoch=epoch;
        pictures[0].valid=pictures[1].valid=false;
        animation={};
        if(shared::area) __atomic_store_n(&shared::area->drawnEpoch,0u,__ATOMIC_RELEASE);
    }
    if(!playing) {
        blockTouch.put(0);
        if(shared::area) {
            __atomic_store_n(&shared::area->drawnTag,0u,__ATOMIC_RELEASE);
            __atomic_store_n(&shared::area->drawnEpoch,0u,__ATOMIC_RELEASE);
        }
    }
    if(!program && (!playing || !motion.ready.get())) return 0;
    static HANDLE lib=LoadLibraryW(L"libGLESv2.dll");
    if(!lib) return 120;
#define SP_WIDE(s) L##s
#define SP_GL(n,r,...) static auto n=(r(*)(__VA_ARGS__))GetProcAddressW(lib,L"gl" SP_WIDE(#n)); if(!n) return 121
    SP_GL(CreateProgram,U);
    SP_GL(DeleteProgram,void,U);
    SP_GL(CreateShader,U,U);
    SP_GL(ShaderSource,void,U,int,const char**,const int*);
    SP_GL(CompileShader,void,U);
    SP_GL(AttachShader,void,U,U);
    SP_GL(DeleteShader,void,U);
    SP_GL(BindAttribLocation,void,U,U,const char*);
    SP_GL(LinkProgram,void,U);
    SP_GL(GetProgramiv,void,U,U,int*);
    SP_GL(UseProgram,void,U);
    SP_GL(GetUniformLocation,int,U,const char*);
    SP_GL(Uniform1i,void,int,int);
    SP_GL(Uniform2fv,void,int,int,const float*);
    SP_GL(Uniform3fv,void,int,int,const float*);
    SP_GL(Uniform4fv,void,int,int,const float*);
    SP_GL(GenTextures,void,int,U*);
    SP_GL(DeleteTextures,void,int,U*);
    SP_GL(ActiveTexture,void,U);
    SP_GL(BindTexture,void,U,U);
    SP_GL(TexParameteri,void,U,U,int);
    SP_GL(TexImage2D,void,U,int,int,int,int,int,U,U,const void*);
    SP_GL(TexSubImage2D,void,U,int,int,int,int,int,U,U,const void*);
    SP_GL(GetIntegerv,void,U,int*);
    SP_GL(Viewport,void,int,int,int,int);
    SP_GL(IsEnabled,Byte,U);
    SP_GL(Enable,void,U);
    SP_GL(Disable,void,U);
    SP_GL(BindBuffer,void,U,U);
    SP_GL(GetVertexAttribiv,void,U,U,int*);
    SP_GL(GetVertexAttribPointerv,void,U,U,void**);
    SP_GL(VertexAttribPointer,void,U,int,U,Byte,int,const void*);
    SP_GL(EnableVertexAttribArray,void,U);
    SP_GL(DisableVertexAttribArray,void,U);
    SP_GL(DrawArrays,void,U,int,int);
    SP_GL(BlendFunc,void,U,U);
    SP_GL(GetError,U);
    SP_GL(PixelStorei,void,U,int);
#undef SP_GL
#undef SP_WIDE
    if(!playing) {
        DeleteTextures(2,tex[0]); DeleteTextures(2,tex[1]); DeleteProgram(program); program=0;
        pictures[0]=pictures[1]={};
        animation={};
        if(packedProgram) { DeleteProgram(packedProgram); packedProgram=0; }
        if(overlay) { DeleteProgram(overlay); overlay=0; }
        return 0;
    }
    const bool init=!program;
    if(init) {
        program=CreateProgram();
        if(!program) return 135;
        const char *src[]={
            "attribute vec2 p; \n#ifdef GL_FRAGMENT_PRECISION_HIGH\nvarying highp vec2 uv,at;\n#else\nvarying mediump vec2 uv,at;\n#endif\nuniform vec2 crop; void main(){gl_Position=vec4(p,0.,1.);at=p;uv=(p*vec2(.5,-.5)+.5)*crop;}",
            // The phone sends full range, BT.601.
            "\n#ifdef GL_FRAGMENT_PRECISION_HIGH\nprecision highp float; varying highp vec2 uv,at;\n#else\nprecision mediump float; varying mediump vec2 uv,at;\n#endif\n"
            "uniform vec2 fade; uniform sampler2D luma,chroma; uniform vec3 bend; uniform vec4 last;"
            // last: the middle of the last point that is shown, of luma and of chroma. What lies behind it must not shine through
            // bend: half the width and height in radii of the corners, and one line of the screen in them; 0, 0, 1: not rounded
            "void main(){float y=texture2D(luma,min(uv,last.xy)).r;"
            "vec2 c=texture2D(chroma,min(uv,last.zw)).ra-.50196;"
            "gl_FragColor=vec4(y+1.402*c.y,y-.344*c.x-.714*c.y,y+1.772*c.x,1.-fade.x);"
            "float d=length(max((abs(at)-1.)*bend.xy+1.,0.));"
            "gl_FragColor.rgb*=bend.x>0.?clamp((1.-d)/bend.z+.5,0.,1.):1.;}"};
        for(U i=0;i<2;i++) {
            U shader=CreateShader(i?0x8B30:0x8B31);
            ShaderSource(shader,1,src+i,0); CompileShader(shader);
            AttachShader(program,shader); DeleteShader(shader);
        }
        BindAttribLocation(program,0,"p"); LinkProgram(program);
        int linked=0; GetProgramiv(program,0x8B82,&linked);
        if(!linked) { DeleteProgram(program); program=0; return 135; }
        uCrop=GetUniformLocation(program,"crop"); uBend=GetUniformLocation(program,"bend"); uLast=GetUniformLocation(program,"last");
        uFade=GetUniformLocation(program,"fade");
        uLuma=GetUniformLocation(program,"luma"); uChroma=GetUniformLocation(program,"chroma");
        if(!motion.copyOnly.get()) {
            const char *packedSrc[]={src[0],native::fragment};
            packedProgram=CreateProgram();
            if(packedProgram) {
                for(U i=0;i<2;i++) {
                    U shader=CreateShader(i?0x8B30:0x8B31);
                    ShaderSource(shader,1,packedSrc+i,0); CompileShader(shader);
                    AttachShader(packedProgram,shader); DeleteShader(shader);
                }
                BindAttribLocation(packedProgram,0,"p"); LinkProgram(packedProgram);
                GetProgramiv(packedProgram,0x8B82,&linked);
                if(!linked) { DeleteProgram(packedProgram); packedProgram=0; }
            }
            if(!packedProgram) native::disable(L"shader");
            else {
                uPImage=GetUniformLocation(packedProgram,"image"); uPMode=GetUniformLocation(packedProgram,"mode");
                uPExtent=GetUniformLocation(packedProgram,"extent"); uPCrop=GetUniformLocation(packedProgram,"crop");
                uPBend=GetUniformLocation(packedProgram,"bend");
            }
        }
        {
            const char *src[]={"attribute vec2 p; void main(){gl_Position=vec4(p,0.,1.);}",
                "precision mediump float; uniform vec4 color; void main(){gl_FragColor=color;}"};
            overlay=CreateProgram();
            for(U i=0;i<2 && overlay;i++) {
                U shader=CreateShader(i?0x8B30:0x8B31);
                ShaderSource(shader,1,src+i,0); CompileShader(shader);
                AttachShader(overlay,shader); DeleteShader(shader);
            }
            if(overlay) { BindAttribLocation(overlay,0,"p"); LinkProgram(overlay); GetProgramiv(overlay,0x8B82,&linked); if(!linked) { DeleteProgram(overlay); overlay=0; } else uColor=GetUniformLocation(overlay,"color"); }
        }
        GenTextures(2,tex[0]); GenTextures(2,tex[1]);
    }
    const bool fresh=motion.claim(Motion::Fresh,Motion::Drawing);
    const bool upload=fresh || motion.claim(Motion::Retained,Motion::Drawing);
    if(upload && motion.epoch!=epoch) { motion.ready.put(Motion::Empty); blockTouch.put(1); return 0; }
    if(!upload && !pictures[0].valid && !pictures[1].valid) return 0;
    const U vw=upload?motion.vw:0,vh=upload?motion.vh:0;
    const U texture=0xDE1, array=0x8892, unit=0x84C0;
    const DWORD paintBegan=GetTickCount();
    int viewport[4],prev,active,bound[2],buffer,align;
    GetIntegerv(0xBA2,viewport); GetIntegerv(0x8B8D,&prev);
    GetIntegerv(0x84E0,&active); GetIntegerv(0x8894,&buffer);
    GetIntegerv(0xCF5,&align); PixelStorei(0xCF5,1);
    // Save both of Qt's texture bindings before either drawing path touches them.
    for(U i=0;i<2;i++) { ActiveTexture(unit+i); GetIntegerv(0x8069,bound+i); }
    U caps[]={0xBE2,0xB71,0xB90,0xC11,0xB44};
    Byte enabled[5];
    for(U i=0;i<5;i++) { enabled[i]=IsEnabled(caps[i]); Disable(caps[i]); }
    int attr[6]; void *ptr=0;
    U keys[]={0x8622,0x8623,0x8624,0x8625,0x886A,0x889F};
    for(U i=0;i<6;i++) GetVertexAttribiv(0,keys[i],attr+i);
    GetVertexAttribPointerv(0,0x8645,&ptr);
    const bool small=tile.get()!=0;
    const U now=GetTickCount(),will=willAt.get(),target=small ? shared::Tile : shared::Whole;
    const U config=shared::tag();
    animation.step(animate.get() ? target : 0,config,fresh ? motion.outputTag : 0,fresh,will,now);
    const U front=animation.front;
    const U frameShape=animation.tag[front]&3;
    const bool willMove=animation.area && will && ((int)(now-will)<0 || now-will<1500);
    blockTouch.put(animation.hold || animation.blend || willMove || (animation.area && frameShape && frameShape!=target));
    redraw.put(animation.again);
    auto span=[&](U width,bool compact) {
        const U wanted=animation.area ? (U)shared::MainWidth : across.get();
        return !compact && width==shared::Canvas && wanted && wanted<width ? wanted : width;
    };
    static const float corners[]={-1,-1,1,-1,-1,1,1,1};
    BindBuffer(array,0); EnableVertexAttribArray(0);
    VertexAttribPointer(0,2,0x1406,0,0,corners);
    const bool draw=show && where.w>0 && where.h>0;
    U shownTag=0; bool drawn=false;
    auto direct=[&]() -> bool {
        const auto &f=motion.frame;
        if(!packedProgram || motion.copyOnly.get()) return false;
        const U pitch=f.pitch;
#define OPTIONAL(n,r,...) static auto n=(r(*)(__VA_ARGS__))GetProcAddressW(lib,L"gl" L## #n); if(!n) { native::disable(L"gl" L## #n); return false; }
        OPTIONAL(Finish,void,void);
        OPTIONAL(GenFramebuffers,void,int,U*);
        OPTIONAL(DeleteFramebuffers,void,int,U*);
        OPTIONAL(BindFramebuffer,void,U,U);
        OPTIONAL(FramebufferTexture2D,void,U,U,U,U,int);
        OPTIONAL(CheckFramebufferStatus,U,U);
        OPTIONAL(ReadPixels,void,int,int,int,int,U,U,void*);
#undef OPTIONAL
        ActiveTexture(unit);
        U name=0;
        GenTextures(1,&name);
        if(!name) { GetError(); native::disable(L"texture"); return false; }
        BindTexture(texture,name);
        for(U k=0;k<4;k++) TexParameteri(texture,0x2800+k,k<2?0x2601:0x812F);
        auto image=native::acquire(lib,f);
        bool ok=!GetError() && image;
        UseProgram(packedProgram);
        float extent[]={(float)vw,(float)vh,(float)(pitch/4),(float)f.rows};
        const int area=uPExtent;
        Uniform1i(uPImage,0);
        // Probe each buffer twice, including after OMX has reused its memory.
        if(ok && fresh && image->checks<2) {
            static Byte sample[32*8*4];
            int old=0; U target=0,fb=0;
            GetIntegerv(0x8CA6,&old);
            GenTextures(1,&target); GenFramebuffers(1,&fb);
            if(target && fb) {
                BindTexture(texture,target);
                TexParameteri(texture,0x2801,0x2600);
                TexImage2D(texture,0,0x1908,32,8,0,0x1908,0x1401,nullptr);
                BindFramebuffer(0x8D40,fb);
                FramebufferTexture2D(0x8D40,0x8CE0,texture,target,0);
                BindTexture(texture,name);
            }
            ok=target && fb && CheckFramebufferStatus(0x8D40)==0x8CD5 && !GetError();
            if(ok) {
                // Compare exact bytes. Linear filtering can blend neighbouring texels.
                TexParameteri(texture,0x2800,0x2600); TexParameteri(texture,0x2801,0x2600);
                const bool dither=IsEnabled(0xBD0);
                if(dither) Disable(0xBD0);
                Uniform4fv(area,1,extent); Uniform1i(uPMode,0);
                Viewport(0,0,32,8); DrawArrays(5,0,4);
                ReadPixels(0,0,32,8,0x1908,0x1401,sample);
                if(dither) Enable(0xBD0);
                TexParameteri(texture,0x2800,0x2601); TexParameteri(texture,0x2801,0x2601);
                const int match=native::compare(f,vw,vh,sample);
                ok=!GetError() && match>=0 && (!match || !native::order || match==native::order);
                if(ok && match) {
                    native::order=match;
                    ++image->checks;
                }
            }
            BindFramebuffer(0x8D40,old);
            DeleteFramebuffers(1,&fb); DeleteTextures(1,&target);
        }
        if(ok && native::order) {
            const U cut=span(vw,small),low=small && vh==shared::MainHeight ? (U)shared::TileHeight : vh;
            const bool round=vw==shared::Canvas || small;
            const float radius=small ? 33.f : 40.f;
            const float bend[]={round ? where.w/2/radius : 0.f,round ? where.h/2/radius : 0.f,1/radius};
            Uniform1i(uPMode,native::order);
            extent[0]=(float)cut; extent[1]=(float)low;
            Uniform2fv(uPCrop,1,extent);
            Uniform4fv(area,1,extent);
            Uniform3fv(uPBend,1,bend);
            if(draw) { Viewport(where.x,where.y,where.w,where.h); DrawArrays(5,0,4); }
        }
        // Never return client memory to OMX while the GPU might still read it.
        Finish();
        DeleteTextures(1,&name);
        if(GetError() || !ok) {
            native::disable(L"import, pixel check or draw");
            native::finishTrial();
            for(int i=0;i<8 && GetError();i++) {}
            return false;
        }
        if(native::trial==native::Trying && draw && native::verified()) {
            native::finishTrial();
            if(motion.copyOnly.get()) return false;
            ihu_log(L"[video] EGLImage verified, stride %u rows %u order %d",pitch,f.rows,native::order);
        }
        return native::order!=0;
    };
    // EGLImages remain the regular path. Ordinary textures can outlive the borrowed
    // buffers while the old and new areas are shown together.
    const bool transition=animation.hold || animation.blend || willMove || motion.handoff.get() ||
        (animation.area && frameShape && frameShape!=target);
    const bool imported=upload && motion.frame.y && !transition && direct();
    static auto mix=(void(*)(U,U,U,U))GetProcAddressW(lib,L"glBlendFuncSeparate");
    int blendFactors[4]; bool changedBlend=false;
    auto beginBlend=[&]() {
        if(!changedBlend) {
            GetIntegerv(0x80C9,blendFactors); GetIntegerv(0x80C8,blendFactors+1);
            GetIntegerv(0x80CB,blendFactors+2); GetIntegerv(0x80CA,blendFactors+3);
            changedBlend=true;
        }
        Enable(0xBE2);
        if(mix) mix(0x302,0x303,0,1); else BlendFunc(0x302,0x303);
    };
    if(imported) {
        pictures[front].valid=false;
        if(draw) { shownTag=motion.outputTag; drawn=true; }
    }
    else {
        UseProgram(program);
        Picture &p=pictures[front];
        if(upload && (animation.upload || !p.valid || p.tag!=motion.outputTag || p.width!=vw || p.height!=vh)) {
            if(motion.frame.y) motion.pack();
            // Keep CN's partial tile upload, based on the frame's layout even if the radio has
            // already moved. A frozen whole frame must keep all of its rows.
            const bool compact=frameShape==shared::Tile || (!frameShape && small && !animation.area);
            const U rows=compact && vh==shared::MainHeight ? (U)shared::TileHeight : vh;
            for(U i=0;i<2;i++) {
                ActiveTexture(unit+i); BindTexture(texture,tex[front][i]);
                U fmt=i?0x190A:0x1909;
                Uniform1i(i?uChroma:uLuma,i);
                if(!p.width) for(U k=0;k<4;k++) TexParameteri(texture,0x2800+k,k<2?0x2601:0x812F);
                if(p.width!=vw || p.height!=vh) TexImage2D(texture,0,fmt,vw>>i,vh>>i,0,fmt,0x1401,0);
                TexSubImage2D(texture,0,0,0,vw>>i,rows>>i,fmt,0x1401,motion.pixels+i*vw*vh);
            }
            p={vw,vh,rows,motion.outputTag,true};
        }
        auto drawPair=[&](U pair,U shape,Rect r,float fade) {
            const Picture &image=pictures[pair];
            for(U i=0;i<2;i++) { ActiveTexture(unit+i); BindTexture(texture,tex[pair][i]); }
            const bool compact=shape==shared::Tile;
            const U w=image.width,h=image.height,cut=span(w,compact);
            const U low=compact && h==shared::MainHeight ? (U)shared::TileHeight : image.rows;
            const float crop[]={(float)cut/w,(float)low/h},last[]={(cut-.5f)/w,(low-.5f)/h,(cut-1.f)/w,(low-1.f)/h};
            const bool round=w==shared::Canvas || compact;
            const float radius=compact ? 33.f : 40.f;
            const float bend[]={round ? r.w/2/radius : 0.f,round ? r.h/2/radius : 0.f,1/radius},alpha[]={fade,0};
            // The IHU uses softfp. Pass pointers so the driver and compiler agree.
            Uniform2fv(uCrop,1,crop); Uniform3fv(uBend,1,bend); Uniform4fv(uLast,1,last); Uniform2fv(uFade,1,alpha);
            Viewport(r.x,r.y,r.w,r.h); DrawArrays(5,0,4);
            shownTag=image.tag; drawn=true;
        };
        if(draw) {
            const U old=animation.old,shape=animation.tag[old]&3;
            const bool oldReady=shape && pictures[old].valid && pictures[old].tag==animation.tag[old];
            const bool held=oldReady && (animation.hold || animation.blend);
            if(held) drawPair(old,shape,fit(where,shape,animation.progress),0);
            if(p.valid && (!animation.hold || !held)) {
                U shape=animation.area ? p.tag&3 : target;
                if(!shape) shape=target;
                if(p.rows<p.height) shape=shared::Tile;
                if(animation.blend && held && mix && shape==target) {
                    beginBlend();
                    drawPair(front,target,where,1.f-(now-animation.fade)/100.f);
                    Disable(0xBE2);
                } else {
                    Rect r=shape!=target || willMove ? fit(where,shape,animation.area ? animation.progress : 250) : where;
                    drawPair(front,shape,r,0);
                }
            }
        }
    }
    // The engineering badge: the framerate actually drawn, in the top right corner of the picture. Semi-transparent
    // black behind, white digits and "fps"; the QML underneath stays visible.
    if(draw && overlay && fpsShow) {
        Viewport(where.x,where.y,where.w,where.h);
        char text[12]; unsigned n=0,v=(unsigned)(fpsValue<0 ? 0 : fpsValue);
        char digits[10]; unsigned dn=0;
        if(!v) digits[dn++]='0'; else while(v) { digits[dn++]=(char)('0'+v%10); v/=10; }
        while(dn) text[n++]=digits[--dn];
        text[n++]=' '; text[n++]='f'; text[n++]='p'; text[n++]='s';
        const int scale=where.w>=700 ? 4 : 3, pad=8;
        const int tw=(int)n*6*scale-scale, th=7*scale;
        const float W=(float)where.w, H=(float)where.h;
        const int bx=(int)where.w-pad-tw-pad, by=(int)where.h-pad-th-pad;
        auto nx=[W](int x) { return -1.f+2.f*x/W; };
        auto ny=[H](int y) { return -1.f+2.f*y/H; };
        UseProgram(overlay);
        float black[]={0.f,0.f,0.f,0.55f};
        Uniform4fv(uColor,1,black);
        float bg[8]={nx(bx),ny(by),nx(bx+tw+2*pad),ny(by),nx(bx),ny(by+th+2*pad),nx(bx+tw+2*pad),ny(by+th+2*pad)};
        VertexAttribPointer(0,2,0x1406,0,0,bg);
        beginBlend();
        DrawArrays(5,0,4);
        static float glyphVerts[6000];
        float *q=glyphVerts; unsigned col=0;
        for(unsigned i=0;i<n;i++) {
            const unsigned char *g=fpsGlyph(text[i]);
            if(g) for(int row=0;row<7;row++) for(int c=0;c<5;c++) if(g[row] & (0x10>>c)) {
                const int x0=bx+pad+(int)col*6*scale+c*scale, y0=by+pad+(6-row)*scale, x1=x0+scale, y1=y0+scale;
                const float ax=nx(x0),ay=ny(y0),bx_=nx(x1),by_=ny(y1);
                q[0]=ax; q[1]=ay; q[2]=bx_; q[3]=ay; q[4]=ax; q[5]=by_;
                q[6]=bx_; q[7]=ay; q[8]=bx_; q[9]=by_; q[10]=ax; q[11]=by_;
                q+=12;
            }
            ++col;
        }
        float white[]={1.f,1.f,1.f,0.9f};
        Uniform4fv(uColor,1,white);
        VertexAttribPointer(0,2,0x1406,0,0,glyphVerts);
        DrawArrays(4,0,(int)((q-glyphVerts)/2));
        Disable(0xBE2);
    }
    if(changedBlend) {
        if(mix) mix(blendFactors[0],blendFactors[1],blendFactors[2],blendFactors[3]);
        else BlendFunc(blendFactors[0],blendFactors[1]);
    }
    U error=GetError();
    BindBuffer(array,attr[5]); VertexAttribPointer(0,attr[1],attr[3],attr[4],attr[2],ptr);
    if(!attr[0]) DisableVertexAttribArray(0);
    BindBuffer(array,buffer);
    for(U i=0;i<5;i++) if(enabled[i]) Enable(caps[i]);
    for(U i=0;i<2;i++) { ActiveTexture(unit+i); BindTexture(texture,bound[i]); }
    ActiveTexture(active); UseProgram(prev); PixelStorei(0xCF5,align);
    Viewport(viewport[0],viewport[1],viewport[2],viewport[3]);
    paintMs=(int)(GetTickCount()-paintBegan);
    if(upload) motion.ready.put(imported ? Motion::Retained : Motion::Empty);
    if(error) return error;
    if(drawn && shared::area && shared::epoch()==epoch) {
        __atomic_store_n(&shared::area->drawnTag,shownTag,__ATOMIC_RELEASE);
        __atomic_store_n(&shared::area->drawnEpoch,epoch,__ATOMIC_RELEASE);
    }
    if(fresh && draw && animation.upload && !animation.hold) motion.drawn.put(motion.drawn.get()+1);
    return 0;
}
}
