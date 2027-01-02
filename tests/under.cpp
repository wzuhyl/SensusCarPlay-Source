// src/under.h against a pretended DIMManager.exe, the shared memory of the calls, and an HMI that calls and reads its answers.
// The display takes a call by the table as it is at that moment, so whatever would flicker is seen here.
#include <ihu/ihu.h>
#include "../src/programs.h"
#include "../src/boot.h"
#include "../src/quiet.h"
#include "../src/title.h"
#include "../src/tiles.h"
#include "../src/cluster.h"
#include "../src/fault.h"
#include "../src/under.h"
static unsigned clock_=1000; static DWORD error_; static std::function<void()> meanwhile; static void serve();
DWORD GetTickCount() { return clock_; } void Sleep(DWORD ms) { clock_+=ms; serve(); if(meanwhile) meanwhile(); } DWORD GetLastError() { return error_; } void SetLastError(DWORD e) { error_=e; }
static std::string said; static std::wstring words(const wchar_t *f,va_list v) { std::wstring s(f); for(size_t i;(i=s.find(L"%s"))!=s.npos;) s.replace(i,2,L"%ls"); wchar_t b[400]; vswprintf(b,400,s.c_str(),v); return b; }
void ihu_log(const wchar_t *f,...) { va_list v; va_start(v,f); for(wchar_t c:words(f,v)) said+=(char)c; va_end(v); said+='\n'; }
int wsprintfW(wchar_t *o,const wchar_t *f,...) { va_list v; va_start(v,f); const auto s=words(f,v); va_end(v); wcscpy(o,s.c_str()); return (int)s.size(); }
static std::vector<std::wstring> files; static unsigned long filed;
HANDLE CreateFileW(const wchar_t *n,DWORD a,DWORD,void*,DWORD,DWORD,HANDLE) { if(!(a&GENERIC_WRITE)) return INVALID_HANDLE_VALUE; files.push_back(n); return (HANDLE)8; } BOOL ReadFile(HANDLE,void*,DWORD,DWORD*,void*) { return 0; } BOOL WriteFile(HANDLE,const void*,DWORD n,DWORD *g,void*) { filed=*g=n; return 1; }
BOOL FlushFileBuffers(HANDLE) { return 1; } DWORD GetFileSize(HANDLE,DWORD*) { return 0; } BOOL DeleteFileW(const wchar_t*) { return 1; } HANDLE CreateThread(void*,DWORD,DWORD(*)(void*),void*,DWORD,DWORD*) { return 0; } BOOL CloseHandle(HANDLE) { return 1; }
// ---- the memory of the program
static std::map<unsigned,unsigned> mem; static int writes; static bool may=true,failSpare;
static BOOL rd(HANDLE,const void *a,void *to,DWORD n,DWORD *g) { for(unsigned i=0;i<n/4;i++) { auto m=mem.find((unsigned)(size_t)a+i*4); if(m==mem.end()) return 0; ((unsigned*)to)[i]=m->second; } *g=n; return 1; }
static BOOL wr(HANDLE,void *a,const void *p,DWORD n,DWORD *g) { const unsigned at=(unsigned)(size_t)a; assert(n==4 && (at==0xbe878+16 || at==0xbe878+80)); if(!may || (failSpare && at==0xbe878+80 && !*(const unsigned*)p)) return 0; ++writes; mem[at]=*(const unsigned*)p; *g=4; return 1; }
enum : unsigned { Push=0x427489a8, Empty=Push-0x300 };
static unsigned &slot(unsigned i) { return mem[0xbe878+i*4]; }
// Any words with the sum wanted: the last one is worked out (the step can be undone, the factor being odd)
static void code(unsigned from,unsigned to,unsigned want) {
    unsigned s=0x811c9dc5,inverse=1; for(int i=0;i<5;i++) inverse*=2-0x01000193u*inverse;
    for(unsigned a=from;a<to-4;a+=4) { mem[a]=a*7; s=(s^mem[a])*0x01000193u; }
    mem[to-4]=want*inverse^s;
}
static void program_() {
    mem.clear(); for(unsigned i=0;i<20;i++) slot(i)=under::table[i]; slot(20)=slot(21)=0; mem[0xbd670]=Push;
    for(unsigned i=0;i<7;i++) mem[Empty+i*4]=under::emptying[i];
    code(0x17764,0x178a4,0xde8c749f); code(0x34ee4,0x350c4,0x063a2cf1);
}
static HANDLE snap(DWORD,DWORD) { return (HANDLE)5; } static BOOL done_(HANDLE) { return 1; } static bool runs=true;
static BOOL first_(HANDLE,void *p) { auto &e=*(programs::Process*)p; e.id=77; wcscpy((wchar_t*)e.exe,runs ? L"DIMManager.exe" : L"other.exe"); return 1; } static BOOL next_(HANDLE,void*) { return 0; }
static HANDLE open_(DWORD,BOOL,DWORD id) { assert(id==77); return (HANDLE)61; }
// ---- the shared memories, behind their size
static unsigned list[0x2000],calls[1+4+0x4100],*q=calls+1; static bool locked,rung; static int shows; static std::vector<std::string> display;
static HANDLE f_create(HANDLE,void*,DWORD,DWORD,DWORD,const wchar_t *n) { error_=183; if(!wcscmp(n,L"UI_FUNCDB_SHAREDINFO_MEMORY")) return (HANDLE)1; assert(!wcscmp(n,L"UI_FUNCDB_QUEUE_FUNCTION_14")); return (HANDLE)2; }
static void *f_map(HANDLE h,DWORD,DWORD,DWORD,DWORD) { return h==(HANDLE)1 ? list : calls; }
static unsigned char art[200000]; static int artSize; static void *a_make(void *p) { return p; } static unsigned char *a_open(void*,const wchar_t *n) { assert(!wcscmp(n,L"DiPOAppSharedMemoryKey")); return artSize ? art : 0; } static int a_size(const void*) { return artSize; } static int a_begin(void*,unsigned) { return 1; } static void a_end(void*) {}
void *GetProcAddressW(HANDLE,const wchar_t *n) { if(wcsstr(n,L"UI_ProcSharedSyncMemory")) return *n==L'?' && n[1]==L'?' ? (void*)a_make : wcsstr(n,L"?Open") ? (void*)a_open : wcsstr(n,L"?GetSize") ? (void*)a_size : wcsstr(n,L"Start") ? (void*)a_begin : (void*)a_end; return !wcscmp(n,L"CreateFileMappingW") ? (void*)f_create : !wcscmp(n,L"MapViewOfFile") ? (void*)f_map : 0; } HANDLE LoadLibraryW(const wchar_t*) { return (HANDLE)1; }
static void *f_make(void *p) { return p; } static std::vector<std::wstring> bells; static int f_open(void*,const wchar_t *n) { return !wcscmp(n,L"UI_FUNCDB_QUEUE_SYNC_FUNCTION_14"); } static int f_bell(void*,const wchar_t *n,int) { bells.push_back(n); return 1; }
static int f_lock(const void*,unsigned) { assert(!locked); locked=true; return 1; } static void f_unlock(const void*) { locked=false; serve(); } static void f_ring(const void *b) { if(b==tiles::bell) return; assert(locked); rung=true; }
// The place on the display, as TbTArea reads it: kinds, alignment and texts of its lines
static std::string shown; static bool deaf; static int thrown; static std::map<unsigned,std::string> lines;    // by their kind: they stand until a call takes them away
static std::string text(const unsigned *w) { std::string s; for(unsigned i=0;i<w[0];i++) s+=(char)(w[1+i/2]>>(i%2*16)); return s; }
static void area() {
    const unsigned *w=q+5; assert(w[0]==1 && w[4]==1); const unsigned many=w[3]; unsigned at=101; std::string s=many==4 ? "" : "way:";
    for(unsigned i=0;i<16;i++) { if(i<many && (w[5+16+i] || w[at])) s+=text(w+at)+"/"+std::to_string(w[5+32+i])+(w[5+16+i]!=1 ? "*" : "")+" "; at+=1+(w[at]*2+3)/4; }
    if(w[2]!=w[1]) lines.erase(w[2]); lines[w[1]]=s; shown=""; for(auto &l:lines) shown+=l.second; display.push_back(shown); ++shows;
    const unsigned head[3]={w[1],w[2],w[3]}; std::vector<unsigned> rest(w+5,w+at+5);           // the answer
    memcpy(q+4,head,12); memcpy(q+7,rest.data(),rest.size()*4); q[1]=(3+(unsigned)rest.size())*4; q[2]=0;
}
static void serve() {
    if(locked || !rung || q[3]!=1 || deaf) return;
    rung=false; assert(q[2]==0); const unsigned id=q[4]; assert(id>>16==0xe);
    const unsigned to=slot(id&0xffff); if(to==0x17090) { assert(q[1]==4); ++thrown; q[1]=q[2]=0; q[3]=4; return; } if(to==0x17764) area(); else { assert(to==Empty); q[1]=q[2]=0; }
    q[3]=4;
}
// ---- the HMI: it puts its call and reads the answer as it always does
static std::vector<unsigned> message(unsigned what,const std::vector<std::string> &t) {
    std::vector<unsigned> w={1,what,0,(unsigned)t.size(),1}; unsigned a[6][16]={};
    for(unsigned i=0;i<t.size();i++) { a[0][i]=i+1; a[1][i]=t[i]=="" ? 0 : t[i]=="#" ? 0x25 : 1; a[2][i]=3+i; a[3][i]=1; a[5][i]=(unsigned)t[i].size(); }
    for(auto &r:a) w.insert(w.end(),r,r+16);
    for(unsigned i=0;i<16;i++) { const std::string s=i<t.size() ? t[i] : ""; w.push_back((unsigned)s.size()); for(unsigned k=0;k<s.size();k+=2) w.push_back((unsigned)s[k]|(k+1<s.size() ? (unsigned)s[k+1]<<16 : 0)); }
    w.insert(w.end(),{7,8,9,10,1}); return w;
}
static void hmi(unsigned what,const std::vector<std::string> &t) {
    static unsigned before; auto w=message(what,t); w[2]=before; before=what; assert(!locked); q[1]=q[2]=0; q[4]=0xe0004; memcpy(q+5,w.data(),w.size()*4); q[1]=(unsigned)(w.size()+1)*4;
    assert(q[3]==0); q[3]=1; locked=true; rung=true; locked=false; serve(); assert(q[3]==4); q[3]=0;
    // Three numbers, six times 16, 16 texts, five more, from wherever it stands
    unsigned at=4+3+96; for(int i=0;i<16;i++) { assert(q[at]<200); at+=1+(q[at]*2+3)/4; } at+=5; q[2]=(at-4)*4; assert(at-4==w.size()-2);
}
static bool want; static bool on=true; static unsigned events[0x4000]; static int guided; static bool asked() {
    bool b=false; for(unsigned at=0;at<events[1];) { const unsigned *e=events+4+at/4; const unsigned k=1+(e[0]*2+3)/4,n=k+1+(e[k]*2+3)/4; const std::string t=text(e)+" "+text(e+k); assert(!e[n] && !e[n+1]); at+=(n+2)*4; if(t=="Guide ICDTbTInfoUpdated") ++guided; else { assert(t=="DimManager ReLoadingDimDisplay"); b=true; } }
    events[1]=0; return b;
}
static void go(int n) { for(;n>0;n--) { under::step(want,on); Sleep(40); if(locked || q[3]) fprintf(stderr,"queue state %u, size %u, tag %x, shown %s\n%s",q[3],q[1],q[4],shown.c_str(),said.c_str()); assert(!locked && !q[3]); } }
static void play(const wchar_t *t,const wchar_t *a) { if(!++title::count) title::count=2; auto &s=title::song[title::count&1]; wcscpy(s.title,t); wcscpy(s.artist,a); s.picture=false; title::told_=title::count; }
static bool own() { return slot(4)==0x17764 && !slot(20); }
static std::string tail() { return shown.size()>64 ? shown.substr(64) : "short: "+shown; }
int main() {
    quiet::readOf=rd; quiet::writeOf=wr; quiet::openOf=open_; quiet::snapshot=snap; quiet::done=done_; *(void**)&quiet::first=(void*)first_; *(void**)&quiet::next=(void*)next_;
    quiet::available=1;
    tiles::mutexMake=tiles::signalMake=f_make; tiles::mutexOpen=f_open; tiles::signalOpen=f_bell; tiles::lock=f_lock; tiles::unlock=f_unlock; tiles::ring=f_ring; tiles::queue=events; events[0]=tiles::Room;
    program_(); calls[1]=0x10400; list[1+0x20]=20; list[1+0x2888/4+14]=77;
    { const wchar_t *n=L"own bell"; auto *o=(WORD*)((char*)(list+1)+0x1488+14*0x80); for(int i=0;i<=8;i++) o[i]=(WORD)n[i]; }
    // Off: nothing is even looked at. On, but no street yet: nothing is written
    on=false; go(20); assert(!under::program); on=true; want=true; play(L"Song",L"Band"); go(200); assert(under::program && !shows && !writes && bells.size()==2 && bells[0]==L"UI_FUNCDB_SERVER_FUNCWAIT_14" && bells[1]==L"own bell");
    // The HMI writes nothing, as in a parked car: the song comes nevertheless, and stays. At the end the place is empty
    go(60); assert(shown=="way:Song/2 Band/2 " && shows==1 && !own()); go(2400); assert(shows==1 && shown=="way:Song/2 Band/2 ");
    assert(!asked()); want=false; go(4); assert(own() && shown=="/1 /1 " && asked()); { const int n=shows; guided=thrown=0; for(int i=0;i<200;i++) { go(1); assert(!asked()); assert(!guided || thrown==1); } assert(shows==n && thrown==1 && guided==(int)under::Asks); }      // it is told to look again, but writes nothing: some times, then no more
    // The HMI writes all anew when asked: from then on what it wrote is given back, and it need not be asked
    want=true; go(300); assert(shown=="way:Song/2 Band/2 "); want=false; go(4); assert(asked()); go(12); asked(); hmi(0,{"Position","Own","#",""}); assert(shown=="Position/3 Own/4 #/5* "); guided=0; for(int i=0;i<100;i++) { go(1); assert(!asked()); } assert(!guided); want=true; go(5); assert(shown=="way:Song/2 Band/2 "); want=false; go(5); assert(shown=="Position/3 Own/4 #/5* " && !asked()); shows=writes=0;
    // The street, then the song in its place, in the middle, and the road sign is gone
    hmi(0,{"Position","Long Street","#",""}); assert(shown=="Position/3 Long Street/4 #/5* "); want=true; go(5); assert(shown=="way:Song/2 Band/2 " && !own());
    // Streets come and go: not one of them is seen, and nothing is written again
    { const int n=shows; for(int i=0;i<30;i++) { hmi(0,{"Position",std::string((size_t)i,'x')+"y","#",""}); go(i%3); } assert(shows==n); go(10); assert(shows==n && shown=="way:Song/2 Band/2 "); }
    // The next songs, one without an artist, a long one
    play(L"Second",L""); go(5); assert(shown=="way:Second/2 /2 "); { std::wstring l(63,L'z'); play(l.c_str(),L"Odd"); go(5); assert(shown=="way:"+std::string(60,'z')+"/2 Odd/2 "); } want=true; go(3); assert(tail()=="/2 Odd/2 ");
    // Its picture: a JPEG goes into a file, two by turns; anything else gives an empty one
    want=true; cluster::home=L"\\x\\"; art[0]=0xff; art[1]=0xd8; art[2]=0xff; artSize=50000; auto pic=[&](const wchar_t *t){ play(t,L"P"); title::song[title::count&1].picture=true; go(5); };
    pic(L"One"); assert(files.size()==1 && filed>100 && filed<thumb::Room && files[0]==L"\\x\\data\\cover-1" && shown=="way:One/2 P/2 \\x\\data\\cover-1/2* "); art[9]=1; pic(L"Two"); assert(files.size()==2 && shown=="way:Two/2 P/2 \\x\\data\\cover-0/2* "); go(400); assert(files.size()==2);
    { const int n=shows; title::pictures=title::pictures+1; go(20); assert(shows==n && files.size()==2); art[9]=2; title::pictures=title::pictures+1; go(20); assert(shows==n+1 && files.size()==3 && shown=="way:Two/2 P/2 \\x\\data\\cover-1/2* "); }      // the same again; then the right one
    // None, or one that is too large: an empty one of the same size, so that the place does not change
    artSize=0; pic(L"Four"); assert(files.size()==4 && shown=="way:Four/2 P/2 \\x\\data\\cover-0/2* "); play(L"Zz",L"Odd"); go(5); assert(files.size()==4 && shown=="way:Zz/2 Odd/2 \\x\\data\\cover-0/2* "); artSize=0x80000; pic(L"Six"); assert(files.size()==4); artSize=0; cluster::home=0;
    { std::wstring l(63,L'z'); play(l.c_str(),L"Odd"); } want=true; go(5); go(400);
    // Another message of the HMI's: how it trims is taken over, and its texts stay out of the report
    { auto w=message(9,{"Secret","Album","Cover"}); w.resize(w.size()-5); for(int i=0;i<3;i++) w[5+48+i]=2; q[1]=q[2]=0; q[4]=99; memcpy(q+5,w.data(),w.size()*4); q[1]=q[2]=(unsigned)(w.size()+1)*4; q[3]=0; go(4); assert(under::trim==2 && said.find("another message, 3 lines; kinds 1 1 1 0 0, aligned 3 4 5 0 0, trimmed 2 2")!=said.npos); }
    // Directions: at once, all of them, and the way is the HMI's own; then the street again, and the song
    hmi(1,{"300 m","Left","#","a","b","c","d","e","f","g"}); go(2); assert(own() && !shown.find("way:300 m/3 Left/4 #/5* a/6")); hmi(1,{"200 m","Left","#","a","b","c","d","e","f","g"}); assert(!shown.find("way:200 m")); go(20); assert(own() && !shown.find("way:200 m"));
    hmi(0,{"Position","Home","#",""}); go(4); assert(!own() && tail()=="/2 Odd/2 ");
    // Something not known: given back as it came
    { std::vector<std::string> many(16,"q"); auto w=message(1,many); w[3]=16; q[1]=q[2]=0; q[4]=0xe0004; memcpy(q+5,w.data(),w.size()*4); q[1]=4; q[3]=1; rung=true; serve(); q[3]=0; go(40); assert(own() && !shown.find("way:q/3 q/4")); }
    hmi(0,{"Position","Home","#",""}); go(4); assert(!own());
    // The end of the song: the street that came last is there again, also one that came at the last moment
    hmi(0,{"Position","Last","#",""}); want=false; go(3); assert(own() && shown=="Position/3 Last/4 #/5* "); { const int n=shows; go(50); assert(shows==n); }
    want=true; go(3); assert(!own()); { bool once=true; under::step(true,on); hmi(0,{"Position","A","#",""}); go(1); want=false; meanwhile=[&]{ if(once && own() && !q[3] && q[1]==q[2]) once=false; }; go(4); meanwhile=0; assert(own() && shown=="Position/3 A/4 #/5* "); }
    // Lost between listening and putting back
    want=true; go(3); assert(!own()); hmi(0,{"Position","B","#",""}); assert(under::restore() && own()); go(4); want=false; go(4); assert(own() && shown=="Position/3 B/4 #/5* ");
    // The HMI is just putting a call: nobody touches it
    want=true; { const int n=shows; q[4]=0x90001; q[1]=20; q[2]=0; go(5); assert(shows==n && q[4]==0x90001 && q[1]==20); q[2]=20; go(3); assert(tail()=="/2 Odd/2 "); }
    // The display does not answer: the call is taken back, in the end all is as it was, for good
    deaf=true; play(L"Third",L"T"); go(80); assert(own() && under::tired && !q[3]); deaf=false; go(80); assert(own()); under::tired=false; under::drop();
    // Turned aside by a run that was killed: put back; a crash does it itself, a mere C++ one does not
    slot(20)=0x17764; slot(4)=Empty; under::repair(); assert(own() && !under::program); lines[1]="way:old "; asked(); want=false; on=false; go(100); assert(own() && !under::program && shown.find("old")==shown.npos && asked()); on=true; want=true; go(3);
    go(80); hmi(0,{"Position","C","#",""}); go(5); assert(!own() && shown=="way:Third/2 T/2 "); { unsigned c=0xe06d7363; void *r=&c,*p[2]={&r,0}; void *x[2]={&c,0}; under::onCrash(x); assert(!own()); c=0xc0000005; under::onCrash(x); assert(own()); } go(5);
    // The program has begun anew
    hmi(0,{"Position","D","#",""}); go(5); assert(!own()); program_(); lines.clear(); go(1); assert(!under::program && own()); go(100); assert(under::program && own()); hmi(0,{"Position","E","#",""}); go(5); assert(!own());
    on=false; want=false; go(5); assert(own() && !under::program && shown=="Position/3 E/4 #/5* ");
    // If the stock entry was restored but clearing the spare failed, keep the
    // handle and restore the last native lines after the write becomes possible.
    on=true; want=true; go(100); hmi(0,{"Position","Retry","#",""}); go(5); assert(!own());
    failSpare=true; want=false; go(4); assert(slot(4)==under::Entry && slot(20)==under::Entry && under::aside && under::program);
    failSpare=false; go(8); assert(own() && shown=="Position/3 Retry/4 #/5* ");
    on=false; go(5); assert(!under::program);
    slot(20)=under::Entry; under::repair(); assert(own() && !under::program);  // partial diversion left by a crash
    want=false; go(200); asked();
    // Another program, or a table that is not ours, or cannot be written: hands off
    on=true; want=true; const int w=writes;
    for(int k=0;k<5;k++) { program_(); under::never=false; under::findAt=0; if(k==0) mem[0x17770]^=1; if(k==1) slot(7)=1; if(k==2) slot(20)=5; if(k==3) mem[Empty]^=1; if(k==4) slot(4)=Empty; go(100); assert(under::never && !under::program && writes==w); }
    program_(); under::never=false; under::findAt=0; runs=false; go(100); assert(!under::never && !under::program); runs=true; may=false; go(100); hmi(0,{"Position","F","#",""}); go(5); assert(under::never && own());
    for(const char *t:{"Position","Secret","Album","Song","Band","Long","Home"}) assert(said.find(t)==said.npos);
    puts(said.c_str()); puts("OK");
}
