#pragma once
#include "appid.h"
// "Start with the car". The file data\autostart says that it is wanted. The radio starts a program of an app by itself, about a
// minute after it was switched on, or before it opens the app, if the app's manifest names it as its service. Ours names the
// receiver, in a line that is a comment as shipped: the switch in the settings brings it to life, by changing its first letter in
// place. The radio does read a manifest changed like that at its next start (seen in the car with 1.0.0).
// In 1.0.0 the receiver did not report to the radio as a service has to (service.h), so the radio never opened the app's window,
// and the switch was out of reach in it. Hence, whatever goes wrong:
//   - The first thing the service does is to put the line to sleep again. It comes back once the app's window was seen to open
//     while the service runs (autostart-ok). So a service that keeps the app from opening does it for one start at most.
//   - After two starts that ended badly, or in which the window was not seen, the switch goes off (autostart-try counts them).
//   - Once it has worked, the line stays; if the window later does not come although it was asked for, it sleeps again.
//   - A file SensusBridge-off on a USB stick turns it off, without the app.
namespace boot {
enum : unsigned { Most=2, Good=30000, Fresh=1500, Gap=2500 };       // starts; ms: after which a start counts as good; how old a sign of the window may be; how long there was none before one counts as opened
// Two threads of the service ask: each call has a place of its own
static const wchar_t *in(const wchar_t *base,const wchar_t *name) { static wchar_t file[8][340]; static unsigned next; wchar_t *f=file[__atomic_fetch_add(&next,1u,__ATOMIC_RELAXED)%8]; wsprintfW(f,L"%sdata\\%s",base,name); return f; }
static bool there(const wchar_t *path,unsigned *size=0) {
    HANDLE h=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,0);
    if(h==INVALID_HANDLE_VALUE) return false;
    if(size) *size=GetFileSize(h,0);
    CloseHandle(h);
    return true;
}
static bool put(const wchar_t *path,unsigned size) {
    HANDLE h=CreateFileW(path,GENERIC_WRITE,0,0,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,0);
    if(h==INVALID_HANDLE_VALUE) return false;
    DWORD n=0;
    const bool ok=WriteFile(h,"1111",size,&n,0) && n==size && FlushFileBuffers(h);
    CloseHandle(h);
    return ok;
}
static bool wanted(const wchar_t *base) { return there(in(base,L"autostart")); }
static bool proven(const wchar_t *base) { return there(in(base,L"autostart-ok")); }
static unsigned bad(const wchar_t *base) { unsigned n=0; return there(in(base,L"autostart-try"),&n) ? n : 0; }
// Where the line's first letter is in the manifest, which is UTF-16; ~0: there is no such line
static unsigned find(const unsigned char *p,unsigned n) {
    static const char line[]="erviceProcessName1 = \"" APP_RECEIVER_EXE "\"";
    for(unsigned at=2;at+sizeof line*2<=n;at+=2) {
        if((p[at]!='S' && p[at]!=';') || p[at+1] || p[at-2]!='\n') continue;
        unsigned i=0;
        while(line[i] && p[at+2+2*i]==(unsigned char)line[i] && !p[at+3+2*i]) ++i;
        if(!line[i]) return at;
    }
    return ~0u;
}
// app: the folder of the programs
static bool manifest(const wchar_t *app,bool on) {
    static unsigned char all[32768];
    static wchar_t path[340];
    auto seek=(DWORD(*)(HANDLE,LONG,LONG*,DWORD))GetProcAddressW(LoadLibraryW(L"coredll.dll"),L"SetFilePointer");
    wsprintfW(path,L"%sManifestFile.ini",app);
    HANDLE h=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,0);
    DWORD n=0;
    const bool read=h!=INVALID_HANDLE_VALUE && ReadFile(h,all,sizeof all,&n,0);
    if(h!=INVALID_HANDLE_VALUE) CloseHandle(h);
    const unsigned at=read ? find(all,n) : ~0u;
    if(at==~0u && read && !on) return true;               // nothing to put to sleep
    if(at==~0u || !seek) { ihu_log(L"[boot] the manifest has no line for the start with the car"); return false; }
    const unsigned char now[2]={(unsigned char)(on ? 'S' : ';'),0};
    if(all[at]==now[0]) return true;
    bool ok=false;
    for(int i=0;i<10 && !ok;i++) {                        // somebody may be reading it
        if(i) Sleep(50);
        h=CreateFileW(path,GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,0);
        if(h==INVALID_HANDLE_VALUE) continue;
        ok=seek(h,(LONG)at,0,0)==at && WriteFile(h,now,2,&n,0) && n==2 && FlushFileBuffers(h);
        CloseHandle(h);
    }
    ihu_log(L"[boot] from its next start on the radio %s the receiver by itself%s",on ? L"starts" : L"does not start",ok ? L"" : L": NO, the manifest could not be changed");
    return ok;
}
static void forget(const wchar_t *base) { DeleteFileW(in(base,L"autostart-try")); DeleteFileW(in(base,L"autostart-ok")); }
// The switch. False: it stays as it was
static bool set(const wchar_t *base,const wchar_t *app,bool on) {
    if(on) {
        forget(base);
        if(!put(in(base,L"autostart"),1)) return false;
        if(manifest(app,true)) return true;
        DeleteFileW(in(base,L"autostart"));
        return false;
    }
    if(!manifest(app,false)) return false;
    forget(base);
    DeleteFileW(in(base,L"autostart"));
    return !wanted(base);
}
// ---- in the app, once its window is open. serving: the service runs now. 0 off, 1 on, 2 it has just gone off by itself
static int opened(const wchar_t *base,const wchar_t *app,bool serving) {
    if(!wanted(base)) { manifest(app,false); return 0; }
    if(!serving && !proven(base) && bad(base)>=Most) { ihu_log(L"[boot] the app did not open in %u starts with the service: it goes off",(unsigned)Most); return set(base,app,false) ? 2 : 1; }
    manifest(app,true);                                   // an update brings a new one, with the line asleep
    return 1;
}
// ---- in the service, started by the radio. False: there is nothing to do
static bool proof,counted,open; static unsigned began,goneAt;
static bool begin(const wchar_t *base,const wchar_t *app) {
    if(!wanted(base)) { manifest(app,false); return false; }
    const unsigned n=bad(base);
    if(n>=Most) { ihu_log(L"[boot] the last %u starts were bad: it goes off",n); set(base,app,false); return false; }
    proof=proven(base);
    if(!proof) manifest(app,false);
    if(!put(in(base,L"autostart-try"),n+1)) { ihu_log(L"[boot] nothing can be noted, so nothing is started"); manifest(app,false); return false; }
    counted=true; began=GetTickCount(); goneAt=0; open=false;
    return true;
}
// About once a second. window: its last sign; failed: it was asked for and did not come
static void watch(const wchar_t *base,const wchar_t *app,unsigned window,bool failed) {
    const unsigned t=GetTickCount();
    const bool sign=window && (int)(t-window)<(int)Fresh;
    if(!sign) { open=false; if(!goneAt) goneAt=t|1; }
    else {
        // One that was open before the service shows nothing: it has to be opened next to it
        if(goneAt && (int)(t-goneAt)>=(int)Gap) open=true;
        goneAt=0;
        if(open && !proof) {
            ihu_log(L"[boot] the app's window opens while the service runs: good");
            if(put(in(base,L"autostart-ok"),1) && manifest(app,true)) proof=true; else open=false;
        }
    }
    if(failed && !sign && proof) { ihu_log(L"[boot] the app's window did not come: the next start goes without"); proof=false; DeleteFileW(in(base,L"autostart-ok")); manifest(app,false); }
    if(counted && proof && (int)(t-began)>=(int)Good) { counted=false; DeleteFileW(in(base,L"autostart-try")); }
}
// A USB stick says no: any file or folder on it whose name begins like this
static bool stick() {
    static WIN32_FIND_DATAW e,f; static wchar_t path[320];
    HANDLE h=FindFirstFileW(L"\\UH*",&e);
    bool no=false;
    if(h==INVALID_HANDLE_VALUE) return false;
    do {
        const wchar_t *s=e.cFileName+2;
        bool good=(e.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) && *s;
        for(;*s;s++) good&=*s>='0' && *s<='9';
        if(!good) continue;
        wsprintfW(path,L"\\%s\\" APP_PREFIX_W L"-off*",e.cFileName);
        HANDLE g=FindFirstFileW(path,&f);
        if(g!=INVALID_HANDLE_VALUE) { no=true; FindClose(g); }
    } while(!no && FindNextFileW(h,&e));
    FindClose(h);
    return no;
}
// Homebrew has put an update of this app where the radio takes it from. It cannot replace programs that run.
static bool update() {
    static WIN32_FIND_DATAW e;
    HANDLE h=FindFirstFileW(L"\\HDD3\\homebrew\\Store\\qta\\" APP_ID_W L".zip",&e);
    if(h==INVALID_HANDLE_VALUE) return false;
    FindClose(h);
    return true;
}
}
