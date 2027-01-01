// src/boot.h against a pretended disk. With a manifest as an argument: that one, as the build makes it.
#include <ihu/ihu.h>
#include "../src/boot.h"
#include "../src/service.h"
#include <algorithm>
static std::map<std::wstring,std::string> disk; static std::wstring name_[8]; static size_t place[8]; static bool locked,full_;
void ihu_log(const wchar_t*,...) {} void Sleep(DWORD) {} static unsigned clock_=5000; DWORD GetTickCount() { return clock_; } DWORD GetLastError() { return 126; }
HANDLE LoadLibraryW(const wchar_t*) { return (HANDLE)1; }
static DWORD seek_(HANDLE h,LONG d,LONG*,DWORD how) { assert(!how); return (DWORD)(place[(size_t)h]=(size_t)d); }
static int made,looped; static bool qt=true;
static void *q_make(void *p,int &c,char **v,int f) { assert(p && f==0x050100 && c==7 && !strcmp(v[0],"\\q\\app\\R.exe") && !strcmp(v[1],"0x00000005") && !strcmp(v[2],"0x000000eb") && !strcmp(v[3],"") && !strcmp(v[5],"a b") && !strcmp(v[6],"0:3") && !v[7] && !service::state); ++made; return p; } static int q_loop() { assert(made==1 && service::state==1); return ++looped; }
void *GetProcAddressW(HANDLE,const wchar_t *n) { const std::wstring s=n; if(s.find(L"QCoreApplication")!=s.npos) return !qt ? 0 : s.find(L"??0") ? (void*)q_loop : (void*)q_make; assert(s==L"SetFilePointer"); return (void*)seek_; }
HANDLE CreateFileW(const wchar_t *n,DWORD access,DWORD,void*,DWORD how,DWORD,HANDLE) {
    if(access==GENERIC_WRITE && locked) return INVALID_HANDLE_VALUE;
    if(how==CREATE_ALWAYS) disk[n]=""; else if(!disk.count(n)) return INVALID_HANDLE_VALUE;
    for(size_t i=1;i<8;i++) if(name_[i].empty()) { name_[i]=n; place[i]=0; return (HANDLE)i; }
    assert(!"files are left open"); return 0;
}
BOOL CloseHandle(HANDLE h) { assert(!name_[(size_t)h].empty()); name_[(size_t)h].clear(); return 1; }
BOOL ReadFile(HANDLE h,void *to,DWORD n,DWORD *got,void*) { auto &f=disk[name_[(size_t)h]]; *got=(DWORD)f.copy((char*)to,n,place[(size_t)h]); return 1; }
BOOL WriteFile(HANDLE h,const void *p,DWORD n,DWORD *put,void*) { if(full_) return 0; auto &f=disk[name_[(size_t)h]]; f.resize(std::max(f.size(),place[(size_t)h]+n)); f.replace(place[(size_t)h],n,(const char*)p,n); place[(size_t)h]+=n; *put=n; return 1; }
BOOL FlushFileBuffers(HANDLE) { return 1; } DWORD GetFileSize(HANDLE h,DWORD*) { return (DWORD)disk[name_[(size_t)h]].size(); }
BOOL DeleteFileW(const wchar_t *n) { return (BOOL)disk.erase(n); }
static int stick_; HANDLE FindFirstFileW(const wchar_t *n,WIN32_FIND_DATAW *e) { const std::wstring s=n; if(s==L"\\UH*") { if(!stick_) return INVALID_HANDLE_VALUE; wcscpy(e->cFileName,L"UHx"); e->dwFileAttributes=FILE_ATTRIBUTE_DIRECTORY; return (HANDLE)8; } if(s==L"\\UH1\\SensusBridge-off*") return stick_==2 ? (HANDLE)9 : INVALID_HANDLE_VALUE; if(s==L"\\UH1\\SensusCarPlay-off*") return stick_==3 ? (HANDLE)9 : INVALID_HANDLE_VALUE; return disk.count(n) ? (HANDLE)9 : INVALID_HANDLE_VALUE; }
BOOL FindNextFileW(HANDLE,WIN32_FIND_DATAW *e) { if(!wcscmp(e->cFileName,L"UH1")) return 0; wcscpy(e->cFileName,L"UH1"); return 1; } BOOL FindClose(HANDLE) { return 1; }
int wsprintfW(wchar_t *to,const wchar_t *f,...) { std::wstring s(f); for(size_t i=0;(i=s.find(L"%s",i))!=s.npos;i+=3) s.replace(i,2,L"%ls"); va_list v; va_start(v,f); const int n=vswprintf(to,340,s.c_str(),v); va_end(v); return n; }
static std::string wide(const char *s) { std::string o; for(;*s;s++) { o+=*s; o+='\0'; } return o; }
int main(int c,char **v) {
    const wchar_t *base=L"\\q\\",*app=L"\\q\\app\\",*M=L"\\q\\app\\ManifestFile.ini",*S=L"\\q\\data\\autostart",*T=L"\\q\\data\\autostart-try";
    std::string asleep="\xff\xfe"+wide("[Common]\nPackageID = 0x000000EB\n;erviceProcessName1 = \"SensusBridgeReceiver.exe\"\n\n[Framework]\n");
    if(c>1) { FILE *f=fopen(v[1],"rb"); assert(f); char b[32768]; asleep.assign(b,fread(b,1,sizeof b,f)); fclose(f); assert(asleep.size()<32768); }
    std::string awake=asleep; const size_t at=asleep.find(wide(";erviceProcessName1")); assert(at!=asleep.npos && asleep.find(wide("[Common]"))<at && asleep.find(wide("[ApplicationName"))>at); awake[at]='S';
    // The switch: one letter, there and back
    disk[M]=asleep; assert(!boot::wanted(base)); assert(boot::set(base,app,true) && boot::wanted(base) && disk[M]==awake); assert(boot::set(base,app,true) && disk[M]==awake);
    disk[T]="1"; assert(boot::set(base,app,false) && !boot::wanted(base) && disk[M]==asleep && !disk.count(T)); assert(boot::manifest(app,false) && disk[M]==asleep);
    // It cannot be written: what is shown is what there is
    disk[S]="1"; disk[M]=awake; locked=true; assert(!boot::set(base,app,false) && boot::wanted(base) && disk[M]==awake); locked=false; disk[M]=asleep; disk.erase(S); full_=true; assert(!boot::set(base,app,true)); full_=false; disk.erase(S);
    // Another manifest: not on, and nothing in it is changed; off is always possible
    disk[M]="\xff\xfe"+wide("[Common]\nServiceProcessName1 = \"Other.exe\"\n"); const std::string other=disk[M]; assert(!boot::set(base,app,true) && !boot::wanted(base) && disk[M]==other); assert(boot::set(base,app,false)); disk.erase(M); assert(!boot::set(base,app,true) && !boot::wanted(base));
    // The service. sign: the window is there
    const wchar_t *P=L"\\q\\data\\autostart-ok"; auto run=[&](unsigned ms,bool sign,bool failed=false) { for(unsigned i=0;i<ms;i+=1000) { clock_+=1000; static unsigned last; if(sign) last=clock_-20; boot::watch(base,app,last,failed); } };
    auto start=[&] { clock_+=100000; return boot::begin(base,app); };
    disk[M]=asleep; assert(!start() && disk[M]==asleep && !disk.count(T));                                    // not wanted
    // The worst case: the app's window never opens. The next start is without the service, and in the app the second time the switch is off
    assert(boot::set(base,app,true) && disk[M]==awake); assert(start() && disk[M]==asleep && disk[T].size()==1); run(200000,false); assert(disk[M]==asleep && disk[T].size()==1 && !disk.count(P));
    assert(boot::opened(base,app,false)==1 && disk[M]==awake); assert(start() && disk[M]==asleep && disk[T].size()==2); run(5000,false); assert(boot::opened(base,app,false)==2 && disk[M]==asleep && !boot::wanted(base) && !disk.count(T));
    // The same without the app: the third start ends it
    disk[S]="1"; disk[T]="11"; disk[M]=awake; assert(!start() && disk[M]==asleep && !boot::wanted(base));
    // A window that was there before the service shows nothing; one that opens next to it does
    assert(boot::set(base,app,true) && start()); run(60000,true); assert(disk[M]==asleep && !disk.count(P) && disk[T].size()==1); run(4000,false); run(2000,true); assert(disk[M]==awake && disk.count(P)); run(2000,true); assert(!disk.count(T));
    // From then on the line stays, also if nobody opens the app; a crash is counted, and two of them end it
    assert(boot::opened(base,app,false)==1); for(int i=0;i<4;i++) { assert(start() && disk[M]==awake && disk[T].size()==1); run(40000,false); assert(disk[M]==awake && !disk.count(T)); }
    // Asked for, and it does not come: asleep until it is seen again. Asked for and there: nothing
    run(3000,true,true); assert(disk[M]==awake); run(3000,false,true); assert(disk[M]==asleep && !disk.count(P) && boot::wanted(base)); assert(start()); run(4000,false); run(1000,true); assert(disk[M]==awake && disk.count(P)); run(40000,true); assert(!disk.count(T));
    assert(start() && start() && disk[T].size()==2 && !start() && !boot::wanted(base) && disk[M]==asleep && !disk.count(P));
    // Nothing can be written: nothing is started
    disk[S]="1"; disk[M]=awake; full_=true; assert(!start()); full_=false; boot::set(base,app,false); assert(disk[M]==asleep);
    // An update brings a manifest with the line asleep
    assert(boot::set(base,app,true)); disk[M]=asleep; assert(boot::opened(base,app,true)==1 && disk[M]==awake); boot::set(base,app,false); disk[M]=awake; assert(!boot::opened(base,app,false) && disk[M]==asleep);
    // The stick
    assert(!boot::stick()); stick_=1; assert(!boot::stick()); stick_=3; assert(!boot::stick()); stick_=2; assert(boot::stick());
    // The command line, and Qt
    service::arguments(L"\\q\\app\\R.exe",L"0x00000005 0x000000eb \"\" \"\"  \"a b\" 0:3"); assert(service::byRadio()); service::run(); assert(looped==1 && service::state==1); service::state=0; qt=false; service::run(); assert(service::state==2);
    service::arguments(L"\\q\\app\\R.exe",L""); assert(!service::byRadio() && service::argc==1); service::arguments(L"x",0); assert(!service::byRadio()); service::arguments(L"x",L"by-app"); assert(!service::byRadio());
    assert(!boot::update()); disk[L"\\HDD3\\homebrew\\Store\\qta\\0x000000EA.zip"]=""; assert(!boot::update());
    disk[L"\\HDD3\\homebrew\\Store\\qta\\0x000000EB.zip"]=""; assert(boot::update());
    for(auto &n:name_) assert(n.empty());
    puts("OK");
}
