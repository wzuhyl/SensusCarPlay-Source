// src/route.h against a pretended radio, which changes its source when it is asked in the right words.
#include <ihu/ihu.h>
namespace quiet { static volatile unsigned source; static volatile int wanted; }
namespace session { static volatile unsigned played; }
namespace shared { struct Area { unsigned routed,asked,regain,routeKnown; }; static Area *area=new Area(); static bool audioIdle=true; static bool audioQuiescent() { return audioIdle; } }
#include "../src/route.h"
static unsigned clock_=1000; static std::string said; static std::vector<std::string> sent; static bool there=true,agrees=true; static int joined; static void (*tick)();
DWORD GetTickCount() { return clock_; } void Sleep(DWORD ms) { clock_+=ms; if(tick) tick(); } DWORD GetLastError() { return 0; } HANDLE LoadLibraryW(const wchar_t*) { return (HANDLE)1; }
void ihu_log(const wchar_t *f,...) { wchar_t b[300]; std::wstring s(f); for(size_t i;(i=s.find(L"%s"))!=s.npos;) s.replace(i,2,L"%ls"); va_list v; va_start(v,f); vswprintf(b,300,s.c_str(),v); va_end(v); for(wchar_t *p=b;*p;p++) said+=(char)*p; said+='\n'; }
int wsprintfW(wchar_t *to,const wchar_t *f,...) { va_list v; va_start(v,f); const int n=vswprintf(to,32,f,v); va_end(v); return n; }
static void *f_make(void *b) { return b; } static int f_connect(void *b,const wchar_t *n) { assert(b==route::box && std::wstring(n)==L"RN_Communication_2"); if(there) ++joined; return there; } static int f_leave(void*) { --joined; return 1; }
static unsigned number_; static int f_send(void*,const unsigned char *m,unsigned n,unsigned short p) { assert(n==17 && !p && joined==1); const unsigned char want[]={0x40,9,0x24,0,0}; assert(!memcmp(m,want,5)); const unsigned char what[]={9,2,1,0,1}; assert(!memcmp(m+7,what,5) && !m[13] && !m[14] && !m[15] && !m[16] && (unsigned)(m[5]|m[6]<<8)==number_++); char b[8]; snprintf(b,8,"%x",m[12]); sent.push_back(b); if(agrees) quiet::source=0x10000|(m[12]==0x5d ? 0x100 : 0x200)|m[12]; return 0; }
static bool has=true;
void *GetProcAddressW(HANDLE,const wchar_t *n) { const std::wstring s=n; if(!has) return 0; if(!s.find(L"??0NProcMsgF")) return (void*)f_make; if(!s.find(L"?Connect@")) return (void*)f_connect; if(!s.find(L"?SendMsg@")) return (void*)f_send; assert(!s.find(L"?Disconnect@")); return (void*)f_leave; }
static std::vector<std::pair<unsigned,void(*)()>> plan; static unsigned from,done;
static void go(std::vector<std::pair<unsigned,void(*)()>> p) { plan=p; from=clock_; done=0; route::over=0; sent.clear(); tick=[] { while(done<plan.size() && clock_-from>=plan[done].first) plan[done++].second(); }; route::run(0); tick=0; assert(done==plan.size() && !joined); }
static std::string all() { std::string s; for(auto &x:sent) s+=x+" "; return s; }
int main() {
    using V=std::vector<std::string>; const auto play=[] { ++session::played; }; const auto stop=[] { route::over=1; };
    has=false; assert(route::run(0)==1); has=true;
    // Not known what plays: nothing is asked for
    go({{100,play},{5000,stop}}); assert(sent.empty() && !shared::area->routed);
    // Cold start: the phone plays before the radio has said what plays. The play must stay pending, and CarPlay is
    // asked for as soon as the source is known (issue 31).
    quiet::wanted=1; go({{100,play},{1000,[] { quiet::source=0x10211; }},{2500,[] { assert(quiet::source==0x1015d && shared::area->asked); route::over=1; }}});
    assert(all()=="5d 11 " && quiet::source==0x10211 && !shared::area->routed);
    // Music begins: CarPlay; again: nothing new. At the end what was before
    quiet::source=0x10211; quiet::wanted=1; go({{200,[] { assert(shared::area->routed); ++session::played; }},{1000,play},{2000,[] { assert(quiet::source==0x1015d && shared::area->asked); route::over=1; }}}); assert(all()=="5d 11 " && quiet::source==0x10211 && !shared::area->routed);
    // The driver chooses the radio, then plays again; the phone is unplugged, and the radio is as before
    go({{100,play},{1000,[] { quiet::source=0x10212; }},{3000,play},{5000,[] { quiet::wanted=0; }},{9000,stop}}); assert(all()=="5d 5d 12 " && quiet::source==0x10212);
    // A failed return must keep the saved source until the car confirms it.
    quiet::wanted=1; quiet::source=0x10211;
    go({{100,play},{1000,[] { assert(quiet::source==0x1015d); agrees=false; }}, {1500,stop},
        {3000,[] { assert(route::before==0x11 && quiet::source==0x1015d); agrees=true; }}});
    assert(sent.size()>=3 && sent.front()=="5d" && sent.back()=="11" && quiet::source==0x10211 && !route::before);
    go({{100,play},{1000,[] { shared::audioIdle=false; }},{1500,stop},
        {4000,[] { assert(sent.size()==1 && route::before==0x11 && quiet::source==0x1015d); shared::audioIdle=true; }}});
    assert(all()=="5d 11 " && quiet::source==0x10211);
    // The driver has chosen something else: it stays
    quiet::wanted=1; go({{100,play},{1000,[] { quiet::source=0x10213; }},{2000,stop}}); assert(all()=="5d " && quiet::source==0x10213);
    // The radio does not agree, or nobody listens: after two times it is left alone
// The radio gave the sound to our own window: asked back, and what played before the phone is still what comes after it
    quiet::source=0x10211; go({{100,play},{1000,[] { quiet::source=0x10292; ++shared::area->regain; }},{2000,[] { assert(quiet::source==0x1015d); ++shared::area->regain; }},{3000,[] { quiet::wanted=0; }},{7000,stop}}); assert(all()=="5d 5d 11 "); quiet::wanted=1; quiet::source=0x10213;
    agrees=false; go({{100,play},{6000,play},{12000,[] { assert(!shared::area->routed); ++session::played; }},{18000,stop}}); assert(all()=="5d 5d " && quiet::source==0x10213);
    there=false; go({{100,play},{6000,play},{12000,play},{18000,stop}}); assert(sent.empty()); puts(said.c_str()); puts("OK");
}
