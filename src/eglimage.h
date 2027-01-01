#pragma once
#include "status.h"
// IHU 3.2 native pixmap ABI documented in nis057489's Sensus-CarPlay-Core,
// core/shared.c. Keep OMX allocation and ownership, import only the main picture.
namespace hw { namespace native {
struct Image {
    const Byte *address;
    void *handle;
    U checks;
};
static Image images[32];
static void *display;
static U (*destroy)(void*,void*);
static int order; // 1 RGBA, 2 BGRA
static void disable(const wchar_t *why) {
    if(!motion.copyOnly.get()) ihu_log(L"[video] EGLImage unavailable (%s), copying frames",why);
    motion.copyOnly.put(1);
}
// Homebrew distinguishes SGX and RGX by the display driver in the ROM.
// RGX alone does not identify the pixmap ABI. Record the module build for
// comparison between radios and guard every new set of unverified imports.
static wchar_t marker[320];
static HANDLE markerFile;
static enum { New, Trying } trial;
static unsigned interrupted; // keep the previous run's count across decoder restarts and new buffers
static void begin(const wchar_t *base) {
    check::path(marker,base,L"eglimage-try");
    const DWORD rgx=GetFileAttributesW(L"\\Windows\\DDI_RGX.dll");
    if(rgx==INVALID_FILE_ATTRIBUTES || (rgx&FILE_ATTRIBUTE_DIRECTORY) ||
       GetFileAttributesW(L"\\Windows\\DDI_SGX.dll")!=INVALID_FILE_ATTRIBUTES || GetLastError()!=2 /* file not found */)
        return disable(L"unknown or SGX display driver");
    WIN32_FIND_DATAW file;
    HANDLE h=FindFirstFileW(L"\\Windows\\wsegl_usermem.dll",&file);
    if(h==INVALID_HANDLE_VALUE) return disable(L"no wsegl_usermem");
    FindClose(h);
    if(file.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) return disable(L"invalid wsegl_usermem");
    ihu_log(L"[video] RGX wsegl_usermem.dll bytes %u modified %x:%x",file.nFileSizeLow,file.ftLastWriteTime.hi,file.ftLastWriteTime.lo);
}
static bool startTrial() {
    if(motion.copyOnly.get()) return false;
    if(trial!=New) return true;
    // Keep exclusive access through the probe. Each byte counts one unfinished
    // trial, including the single byte written by earlier builds.
    HANDLE h=CreateFileW(marker,GENERIC_READ|GENERIC_WRITE,0,0,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,0);
    if(h==INVALID_HANDLE_VALUE) { disable(L"cannot open import marker"); return false; }
    const DWORD saved=GetFileSize(h,0);
    const unsigned previous=saved>interrupted ? saved : interrupted;
    if(previous>=2) {
        CloseHandle(h);
        disable(previous==2 ? L"two consecutive imports interrupted" : L"invalid import marker");
        return false;
    }
    if(previous && !interrupted) ihu_log(L"[video] retrying EGLImage after interrupted import");
    interrupted=previous;
    DWORD n=0;
    if(!WriteFile(h,"11",previous+1,&n,0) || n!=previous+1 || !FlushFileBuffers(h)) {
        CloseHandle(h);
        DeleteFileW(marker);
        disable(L"cannot save import marker");
        return false;
    }
    markerFile=h;
    trial=Trying;
    return true;
}
static void finishTrial() {
    if(trial!=Trying) return;
    if(!CloseHandle(markerFile) || !DeleteFileW(marker)) {
        disable(L"cannot clear import marker");
    }
    markerFile=0;
    trial=New;
}
static bool verified() {
    bool any=false;
    for(const auto &i:images) if(i.handle) {
        if(i.checks<2) return false;
        any=true;
    }
    return any;
}
// The decoder calls this only after drain(), with no GL texture still bound to an image.
static void clear() {
    for(auto &i:images) if(i.handle) {
        if(!destroy(display,i.handle)) disable(L"destroy");
        i={};
    }
    display=0; order=0;
    finishTrial(); // clean stop, including an inconclusive probe
}
static Image *acquire(HANDLE gl,const Motion::Frame &f) {
    static HANDLE egl=LoadLibraryW(L"libEGL.dll");
    if(!egl) return nullptr;
    static auto current=(void*(*)())GetProcAddressW(egl,L"eglGetCurrentDisplay");
    static auto find=(void*(*)(const char*))GetProcAddressW(egl,L"eglGetProcAddress");
    if(!current || !find) return nullptr;
    using Create=void*(*)(void*,void*,U,const U*,const int*);
    using Bind=void(*)(U,void*);
    static auto make=(Create)find("eglCreateImageKHR");
    static auto bind=(Bind)GetProcAddressW(gl,L"glEGLImageTargetTexture2DOES");
    if(!bind) bind=(Bind)find("glEGLImageTargetTexture2DOES");
    if(!destroy) destroy=(decltype(destroy))find("eglDestroyImageKHR");
    void *d=current();
    if(!make || !destroy || !bind || !d || (display && display!=d)) return nullptr;
    display=d;
    for(auto &i:images) {
        if(i.handle && i.address!=f.y) continue;
        if(i.checks<2 && !startTrial()) return nullptr;
        if(!i.handle) {
            // Four consecutive NV12 bytes per texel, including the padded luma slice.
            const U pixmap[]={f.pitch/4,f.rows*3/2,2,(U)(size_t)f.y};
            const int preserve[]={0x30D2,1,0x3038};
            i.handle=make(d,nullptr,0x30B0,pixmap,preserve);
            if(!i.handle) return nullptr;
            i.address=f.y;
        }
        bind(0xDE1,i.handle);
        return &i;
    }
    return nullptr;
}
// Check raw samples from both planes, including the order of bytes within a texel.
// Uniform pictures may match both orders. Wait for a more informative frame.
static int compare(const Motion::Frame &f,U w,U h,const Byte *read) {
    bool rgba=true,bgra=true;
    for(U y=0;y<8;y++) {
        const U row=(2*(y%4)+1)*(y<4?h:h/2)/8;
        const Byte *line=(y<4?f.y:f.uv)+row*f.pitch;
        for(U x=0;x<32;x++) {
            const Byte *p=line+4*((2*x+1)*(w/4)/64);
            for(U k=0;k<4;k++,read++) {
                if(*read!=p[k]) rgba=false;
                if(*read!=p[k&1?k:2-k]) bgra=false;
            }
        }
    }
    return rgba && bgra ? 0 : rgba ? 1 : bgra ? 2 : -1;
}
// Linear filtering along Y is done by the sampler. Across X, consecutive
// pixels or chroma pairs may live in different channels of the same texel.
static const char fragment[]=R"GLSL(
precision highp float;
varying highp vec2 uv,at;
uniform sampler2D image;
uniform vec3 bend;
uniform vec4 extent; // visible width and height, packed width, UV start
uniform int mode; // 0 raw probe, 1 RGBA, 2 BGRA
vec4 load4(float x,float y) {
    vec4 v=texture2D(image,vec2((x+.5)/extent.z,y/(extent.w*1.5)));
    return mode==2 ? v.bgra : v;
}
float luminance(float x,float y) {
    vec4 v=load4(floor(x*.25),y);
    float channel=mod(x,4.);
    return channel<2. ? (channel<1. ? v.r : v.g) : (channel<3. ? v.b : v.a);
}
vec2 colour(float x,float y) {
    vec4 v=load4(floor(x*.5),extent.w+y);
    return mod(x,2.)<1. ? v.rg : v.ba;
}
void main() {
    if(mode==0) {
        float r=floor(gl_FragCoord.y);
        float y=floor((mod(r,4.)+.5)*(r<4.?extent.y:extent.y*.5)/4.);
        gl_FragColor=load4(floor(gl_FragCoord.x*floor(extent.x*.25)/32.),(r<4.?0.:extent.w)+y+.5);
        return;
    }
    vec2 p=clamp(uv-.5,vec2(0.),extent.xy-1.);
    vec2 q=clamp(uv*.5-.5,vec2(0.),extent.xy*.5-1.);
    float x=floor(p.x), u=floor(q.x);
    float y=mix(luminance(x,p.y+.5),luminance(min(x+1.,extent.x-1.),p.y+.5),fract(p.x));
    vec2 c=mix(colour(u,q.y+.5),colour(min(u+1.,extent.x*.5-1.),q.y+.5),fract(q.x))-.50196;
    vec3 rgb=vec3(y+1.402*c.y,y-.344*c.x-.714*c.y,y+1.772*c.x);
    float d=length(max((abs(at)-1.)*bend.xy+1.,0.));
    gl_FragColor=vec4(rgb*(bend.x>0.?clamp((1.-d)/bend.z+.5,0.,1.):1.),1.);
}
)GLSL";
} }
