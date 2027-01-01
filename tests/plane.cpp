// src/plane.h against a pretended driver display: whose addresses it reads, and when.
#include <ihu/ihu.h>
#include "../src/copy.h"
#include "../src/plane.h"
#include <set>
DWORD GetTickCount() { static const auto z=std::chrono::steady_clock::now(); return 1000+(DWORD)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-z).count(); }
void Sleep(DWORD ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
void ihu_log(const wchar_t *f,...) { wchar_t b[300]; std::wstring s(f); for(size_t i;(i=s.find(L"%s"))!=s.npos;) s.replace(i,2,L"%ls"); va_list v; va_start(v,f); vswprintf(b,300,s.c_str(),v); va_end(v); wprintf(L"%ls\n",b); }
int wsprintfW(wchar_t *o,const wchar_t *f,...) { std::wstring s(f); for(size_t i;(i=s.find(L"%s"))!=s.npos;) s.replace(i,2,L"%ls"); va_list v; va_start(v,f); int n=vswprintf(o,300,s.c_str(),v); va_end(v); return n; }
DWORD GetLastError() { return 5; } BOOL CloseHandle(HANDLE) { return 1; } BOOL FlushFileBuffers(HANDLE) { return 1; }
static std::map<std::wstring,std::string> disk; static std::wstring at; static std::string fails;
HANDLE CreateFileW(const wchar_t *n,DWORD access,DWORD,void*,DWORD how,DWORD,HANDLE) { if(std::wstring(n)==L"DTD1:") return fails=="driver" ? INVALID_HANDLE_VALUE : (HANDLE)7; if(how==CREATE_ALWAYS) { if(fails=="disk") return INVALID_HANDLE_VALUE; disk[n]=""; } else if(!disk.count(n)) return INVALID_HANDLE_VALUE; at=n; return (HANDLE)8; }
BOOL ReadFile(HANDLE,void *p,DWORD n,DWORD *g,void*) { auto &d=disk[at]; *g=n<d.size()?n:(DWORD)d.size(); memcpy(p,d.data(),*g); return 1; } BOOL WriteFile(HANDLE,const void *p,DWORD n,DWORD *g,void*) { disk[at].append((const char*)p,n); *g=n; return 1; } BOOL DeleteFileW(const wchar_t *n) { return (BOOL)disk.erase(n); }
using plane::U; enum : U { A=0x1ac70000,B=0x1ad9c000 }; static U regs[0x300]; static int writes,kind=2,shows; static std::map<U,std::vector<plane::Byte>*> memory; static U newest=0x20000000;
static BOOL control(HANDLE h,DWORD c,void *in,DWORD n,void *out,DWORD,DWORD *got,void*) { assert(h==(HANDLE)7); U *a=(U*)in; if(c==plane::Version) return fails!="version"; if(c==plane::Read) { if(fails=="read") return 0; *(U*)out=regs[a[0]]; *got=4; return 1; } assert(c==plane::Write && n==28 && a[0]==2 && a[1]==0x1b6 && a[4]==0x1b7); if(fails=="write") return 0; for(U v:{a[2],a[5]}) assert(v==A || v==B || memory.count(v)); regs[0x1b6]=a[2]; if(fails!="partial") regs[0x1b7]=a[5]; ++writes; return 1; }
static void make(void*){} static void end(void*){} static int sopen(void *o,int n,int) { assert(n==1); U *b=(U*)o; b[2]=fails=="plane"?3:2; b[8]=A; b[9]=B; return 1; } static void show(void*,int) { ++shows; regs[0x27d]=0x20; } static int width(void*) { return 640; } static int height(void*) { return 480; } static U front(void*) { return B; }
static U back(void *p) { return (U)(size_t)p; } static void *reserve(int w,int h,plane::Surface*) { assert(w==640 && h==480); if(fails=="memory") return 0; newest+=0x200000; memory[newest]=new std::vector<plane::Byte>(plane::Size,0x77); return (void*)(size_t)newest; }
static int release(void *p) { const U a=(U)(size_t)p; assert(regs[0x1b6]!=a && regs[0x1b7]!=a); delete memory[a]; memory.erase(a); return 1; }     // never while the display reads it
static int view(void*,U a,U n,size_t *to) { assert(n==plane::Size); *to=(size_t)memory[a]->data(); return 1; } static int one(void*) { return 1; }
static DWORD query(const void *p,plane::Region *r,DWORD) { r->base=(void*)p; r->size=fails=="view"?100:plane::Size; r->state=0x1000; r->protect=4; return 1; }
static unsigned char kindOf(void*) { return (unsigned char)kind; } static void *same(void *p) { return p; } static LONG (*handler)(void**); static void *add(DWORD,LONG(*f)(void**)) { handler=f; return (void*)f; }
HANDLE LoadLibraryW(const wchar_t*) { return (HANDLE)1; }
void *GetProcAddressW(HANDLE,const wchar_t *n) { const std::pair<const wchar_t*,void*> f[]={{L"0NPrimary",(void*)make},{L"1NPrimary",(void*)end},{L"Open@NPrimary",(void*)sopen},{L"Show@",(void*)show},{L"GetWidth",(void*)width},{L"GetHeight",(void*)height},{L"Displaying",(void*)front},{L"3DRender",(void*)back},{L"CreatePixmap",(void*)reserve},{L"DeletePixmap",(void*)release},{L"0NUGM",(void*)make},{L"1NUGM",(void*)end},{L"Open@NUGM",(void*)view},{L"Close@NUGM",(void*)one},{L"VirtualQuery",(void*)query},{L"DeviceIo",(void*)control},{L"0APS",(void*)same},{L"1APS",(void*)end},{L"GetCombined",(void*)kindOf},{L"AddVectored",(void*)add}}; for(auto &x:f) if(std::wstring(n).find(x.first)!=std::wstring::npos) return x.second; assert(!"a name"); return 0; }
static std::vector<plane::Byte> picture(plane::Byte y,plane::Byte u,plane::Byte v) { std::vector<plane::Byte> p(640*480*3/2,y); for(size_t i=640*480;i<p.size();i+=2) { p[i]=u; p[i+1]=v; } return p; }
static U seen(int x,int y) { assert(regs[0x1b6]==regs[0x1b7]); U v; memcpy(&v,memory[regs[0x1b6]]->data()+(y*640+x)*4,4); return v; }
static bool cars() { return regs[0x1b6]==A && regs[0x1b7]==B; } static void home() { regs[0x1b6]=A; regs[0x1b7]=B; regs[0x27d]=0x20; }
static bool give(plane::Byte y,plane::Byte u=128,plane::Byte v=128) { auto p=picture(y,u,v); return plane::draw(p.data(),640,480,34,380); }
static const std::wstring own=L"\\a\\data\\plane.own",tried=L"\\a\\data\\plane.try";

// Independent reference: integrate the rectangle of one output sample over the
// source grid. This covers the V62 weights as well as the other width ratios.
static plane::Byte box(const plane::Byte *p,U w,U h,U x,U y,U channels,U channel) {
    const U inW=w/channels,inH=h/channels,outW=640/channels,outH=480/channels;
    const U left=x*inW,right=left+inW,top=y*inH,bottom=top+inH;
    U sum=0;
    for(U j=top/outH;j<=(bottom-1)/outH;j++) {
        const U wy=std::min(bottom,(j+1)*outH)-std::max(top,j*outH);
        for(U i=left/outW;i<=(right-1)/outW;i++) {
            const U wx=std::min(right,(i+1)*outW)-std::max(left,i*outW);
            sum+=p[j*w+i*channels+channel]*wx*wy;
        }
    }
    return (plane::Byte)(sum/(inW*inH));
}
static U fullColour(int y,int u,int v) {
    u-=128; v-=128;
    auto clip=[](int n) { return (U)std::max(0,std::min(255,n)); };
    return 0xff000000u|clip(y+1436*v/1024)<<16|clip(y-731*v/1024-352*u/1024)<<8|clip(y+1815*u/1024);
}
template<U Weight>
static void checkAverage() {
    for(U sum=0;sum<=255*Weight;sum++) assert(cluster_scale::fixedAverage<Weight>(sum)==sum/Weight);
}
static void checkScale(U w) {
    const U h=w*3/4;
    std::vector<plane::Byte> input(w*h*3/2),expected(640*480*3/2);
    U seed=w;
    for(auto &v:input) { seed=seed*1664525u+1013904223u; v=(plane::Byte)(seed>>24); }
    plane::Byte row[640];
    for(U y=0;y<480;y++) {
        cluster_scale::row<1>(input.data(),w,y,row);
        for(U x=0;x<640;x++) {
            const auto value=box(input.data(),w,h,x,y,1,0);
            assert(row[x]==value); expected[y*640+x]=value;
        }
    }
    const auto uv=input.data()+w*h;
    for(U y=0;y<240;y++) {
        cluster_scale::row<2>(uv,w,y,row);
        for(U x=0;x<320;x++) for(U c=0;c<2;c++) {
            const auto value=box(uv,w,h,x,y,2,c);
            assert(row[x*2+c]==value); expected[640*480+y*640+x*2+c]=value;
        }
    }
    // Exercise the production buffer switch and verify every visible pixel.
    // In particular the chroma row must be shared correctly by both luma rows.
    assert(plane::draw(input.data(),w,h,34,380));
    for(U y=34;y<414;y++) for(U x=0;x<640;x++) {
        const auto pair=expected.data()+640*480+(y/2)*640+(x&~1u);
        assert(seen(x,y)==fullColour(expected[y*640+x],pair[0],pair[1]));
    }
    assert(!seen(0,33) && !seen(639,414));
}
static void checkOddRows() {
    const U w=960,h=720;
    std::vector<plane::Byte> input(w*h*3/2);
    U seed=7;
    for(auto &v:input) { seed=seed*1664525u+1013904223u; v=(plane::Byte)(seed>>24); }
    const U hidden=plane::next;
    plane::full[hidden]=false;
    plane::paint(hidden,input.data(),35,4,w,h);
    const auto uv=input.data()+w*h;
    for(U y=34;y<=39;y++) for(U x=0;x<640;x++) {
        U actual;
        memcpy(&actual,plane::mem[hidden]+(y*640+x)*4,4);
        const U wanted=y>=35 && y<39 ? fullColour(box(input.data(),w,h,x,y,1,0),box(uv,w,h,x/2,y/2,2,0),box(uv,w,h,x/2,y/2,2,1)) : 0u;
        assert(actual==wanted);
    }
}
int main() {
    checkAverage<9>(); checkAverage<25>(); checkAverage<81>();
    home(); plane::begin(L"\\a\\"); assert(handler && plane::lookUp());
    // Whatever is not as expected: nothing is changed, nothing is kept
    for(const char *w:{"driver","version","plane","memory","view","disk","read"}) { fails=w; assert(!give(10)); assert(plane::close()); assert(cars() && !writes && memory.empty() && !disk.count(own) && (!disk.count(tried))); if(fails=="read") { assert(plane::foreignPlane); plane::foreignPlane=false; } plane::driver=0; }
    fails=""; kind=1; assert(!give(10) && cars() && memory.empty()); kind=2; regs[0x1b6]=B; assert(!give(10) && !writes && plane::foreignPlane); home(); plane::foreignPlane=false;
    // Pictures: grey, red, blue; the lines outside are transparent; never the buffer that is on show
    assert(give(100) && !cars() && disk.count(own) && disk.count(tried) && memory.size()==2); assert(seen(5,200)==0xff646464 && seen(639,413)==0xff646464 && !seen(5,33) && !seen(5,414) && !seen(639,479)); U before=regs[0x1b6];
    assert(give(76,84,255) && regs[0x1b6]!=before); U c=seen(320,34); wprintf(L"red %x\n",c); assert((c>>16&255)>250 && (c>>8&255)<4 && (c&255)<4); assert(!seen(5,33)); assert(give(29,255,107)); c=seen(1,100); wprintf(L"blue %x\n",c); assert((c&255)>250 && (c>>16&255)<4 && (c>>8&255)<4);
    // A 960 x 720 instrument stream is scaled across the entire visible width and height.
    // Check both halves of the source and that the car's masked top/bottom rows stay transparent.
    {
        const U w=960,h=720;
        std::vector<plane::Byte> big(w*h*3/2,128);
        for(U y=0;y<h;y++) for(U x=0;x<w;x++) big[y*w+x]=(plane::Byte)((y<h/2 ? 40 : 80)+(x<w/2 ? 0 : 80));
        assert(plane::draw(big.data(),w,h,34,380));
        assert(seen(0,34)==0xff282828 && seen(639,34)==0xff787878);
        assert(seen(0,413)==0xff505050 && seen(639,413)==0xffa0a0a0);
        assert(!seen(0,33) && !seen(639,414));
    }
    for(U w:{640u,720u,800u,960u,888u,952u,648u,960u}) checkScale(w);
    checkOddRows();
    const DWORD t=GetTickCount(); for(int i=0;i<40;i++) assert(give((plane::Byte)i)); assert(GetTickCount()-t>=39*20 && seen(9,99)==0xff272727 && !disk.count(tried));
    // A map that stands still: the navigation hides the plane, the car sets its addresses again
    regs[0x27d]=0; Sleep(520); assert(plane::stay() && shows==1 && regs[0x27d]==0x20 && seen(9,99)==0xff272727); home(); Sleep(520); assert(plane::stay() && !cars() && plane::taken==1 && seen(9,99)==0xff272727);
    // Given back, and once more. A refusal keeps the memory until it works.
    fails="write"; assert(!plane::close() && memory.size()==2 && !cars() && disk.count(own));
    for(const auto &allocation:memory) for(auto byte:*allocation.second) assert(!byte);
    fails="partial"; assert(!plane::close() && regs[0x1b6]==A && plane::isOurs(regs[0x1b7]) && memory.size()==2 && disk.count(own));
    fails=""; assert(plane::close() && cars() && memory.empty() && !disk.count(own)); assert(give(50) && plane::close() && cars());
    fails="partial"; assert(!give(50) && plane::ours && plane::isOurs(regs[0x1b6]) && regs[0x1b7]==B);
    fails=""; assert(plane::close() && cars() && memory.empty());
    // Another program does the same: not touched
    assert(give(50)); regs[0x1b6]=regs[0x1b7]=0x30000000; assert(!give(51)); assert(plane::close() && regs[0x1b6]==0x30000000 && memory.empty() && plane::foreignPlane); home(); plane::foreignPlane=false;
    // The program is killed: the next start puts it right. In a crash the handler does, and nothing of ours follows.
    assert(give(60)); { const U p[2]={plane::phys[0],plane::phys[1]}; disk[L"\\a\\data\\plane.own"]=std::string((const char*)p,8); plane::repair(); assert(cars() && !disk.count(own) && !disk.count(L"\\a\\data\\plane.fix")); }
    assert(give(61) && !cars()); handler(0); assert(cars() && !give(62) && cars() && plane::close() && memory.empty()); plane::stop=0;
    // A previous driver write changed only one register. Both permutations
    // must restore and verify the stock pair before deleting the ownership note.
    const U oldPair[]={0x31000000,0x31200000};
    const auto note=std::string((const char*)oldPair,sizeof oldPair);
    const std::wstring fix=L"\\a\\data\\plane.fix";
    for(unsigned i=0;i<2;i++) {
        home(); disk[own]=note; regs[0x1b6+i]=oldPair[i];
        assert(plane::repair() && cars() && !disk.count(own) && !disk.count(fix));
    }
    disk[own]=note; regs[0x1b6]=oldPair[0]; regs[0x1b7]=0x40000000;
    const int foreignWrites=writes;
    assert(!plane::repair() && writes==foreignWrites && disk[own]==note && !disk.count(fix));
    regs[0x1b7]=oldPair[1]; fails="write"; assert(!plane::repair() && disk[own]==note);
    fails="partial"; assert(!plane::repair() && regs[0x1b6]==A && regs[0x1b7]==oldPair[1] && disk[own]==note);
    fails=""; assert(plane::repair() && cars() && !disk.count(own));
    disk[own]=note; regs[0x1b6]=0x40000000; regs[0x1b7]=0x40200000;
    const int otherWrites=writes;
    assert(plane::repair() && !disk.count(own) && plane::foreignPlane && !give(1) && writes==otherWrites);
    home(); plane::foreignPlane=false;
    // Two repairs that did not come back, and a start that did not
    disk[own]="12345678"; disk[L"\\a\\data\\plane.fix"]="\2"; const int w=writes; assert(!plane::repair() && disk.count(own) && disk.count(fix) && writes==w); disk[tried]="2"; assert(!give(1) && cars() && writes==w); disk.clear();
    // The car was switched off before the map had settled: once more. A second time in a row it is left alone
    disk[tried]="1"; assert(give(1) && disk[tried]=="2"); for(int i=0;i<30;i++) assert(give(1)); assert(!disk.count(tried) && plane::close()); disk.clear();
    // A library throws and catches something: the map stays. An access violation is the end
    { unsigned code=0xe06d7363; void *p[2]={&code,0}; assert(give(1)); handler(p); assert(!cars() && give(2)); code=0x406d1388; handler(p); assert(!cars() && give(2)); code=0xc0000005; handler(p); assert(cars() && !give(3) && plane::close()); plane::stop=0; disk.clear(); }
    assert(give(1) && plane::close());
    auto p=picture(1,1,1); const auto z=std::chrono::steady_clock::now(); assert(give(1)); for(int i=0;i<200;i++) plane::paint(0,p.data(),34,380); wprintf(L"a picture takes %.2f ms here\n",std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-z).count()/200); plane::close(); fflush(stdout); puts("OK");
}
