#pragma once
#include "appid.h"
// The report goes to a USB stick while it is written, from the first line on: an app that does not even open cannot be
// asked for it. The file in the radio stays the first one. This thread only reads it and carries over what is new, so
// a stick that is slow, full or pulled out holds up nothing but this thread.
namespace live {
using U=unsigned;
enum { Most=4, Pause=2000 };
static struct { const wchar_t *name; U done; } item[Most];
static U items,refused;                                   // refused: \UH0, \UH1 ... that take no files, one bit each
static const wchar_t *home;                               // our folder in the radio
static wchar_t folder[64];
static volatile U over,first;                             // first: it has looked once
static HANDLE thread;
static bool write(const wchar_t *to) {
    HANDLE h=CreateFileW(to,GENERIC_WRITE,0,0,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,0);
    if(h==INVALID_HANDLE_VALUE) return false;
    constexpr DWORD bytes=sizeof(APP_PREFIX_W)-sizeof(wchar_t);
    DWORD put=0;
    const bool ok=WriteFile(h,APP_PREFIX_W,bytes,&put,0) && put==bytes && FlushFileBuffers(h);
    CloseHandle(h); DeleteFileW(to);
    return ok;
}
static bool find() {
    static WIN32_FIND_DATAW entry; static wchar_t to[160];
    HANDLE h=FindFirstFileW(L"\\UH*",&entry);
    if(h==INVALID_HANDLE_VALUE) { refused=0; return false; }
    U seen=0; bool good=false;
    do {
        const wchar_t *s=entry.cFileName+2; U n=0;
        bool number=(entry.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) && *s;
        for(;*s;s++) { number&=*s>='0' && *s<='9'; n=n*10+(U)(*s-'0'); }
        if(!number || n>31) continue;
        seen|=1u<<n;
        if(good || refused>>n&1) continue;
        wsprintfW(folder,L"\\UH%u\\" APP_PREFIX_W,n);
        CreateDirectoryW(folder,0);
        wsprintfW(to,L"%s\\%s.tmp",folder,item[0].name);  // each program has its own
        good=write(to);
        if(!good) refused|=1u<<n;
    } while(FindNextFileW(h,&entry));
    FindClose(h);
    refused&=seen;
    if(!good) folder[0]=0;
    return good;
}
// What the file has more than the stick. false: the stick does not take it.
static bool carry(U i) {
    static unsigned char block[8192]; static wchar_t from[320],to[160];
    wsprintfW(from,L"%sdata\\%s",home,item[i].name);
    HANDLE in=CreateFileW(from,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,0);
    if(in==INVALID_HANDLE_VALUE) return true;             // there is no such report
    const U size=GetFileSize(in,0);
    if(size<item[i].done) item[i].done=0;                 // begun anew
    bool ok=true;
    if(size!=~0u && size>item[i].done) {
        wsprintfW(to,L"%s\\%s",folder,item[i].name);
        HANDLE out=CreateFileW(to,GENERIC_WRITE,FILE_SHARE_READ,0,item[i].done ? OPEN_EXISTING : CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,0);
        ok=out!=INVALID_HANDLE_VALUE;
        if(ok) {
            SetFilePointer(in,(LONG)item[i].done,0,FILE_BEGIN); SetFilePointer(out,(LONG)item[i].done,0,FILE_BEGIN);
            while(ok && item[i].done<size) {
                DWORD n=0,put=0;
                if(!ReadFile(in,block,sizeof block,&n,0) || !n) break;
                ok=WriteFile(out,block,n,&put,0) && put==n;
                if(ok) item[i].done+=n;
            }
            ok=FlushFileBuffers(out) && ok;
            CloseHandle(out);
        }
    }
    CloseHandle(in);
    return ok;
}
static void pass() {
    static U told;
    if(!folder[0]) {
        if(!find()) return;
        for(U i=0;i<items;i++) item[i].done=0;
        if(!told++) ihu_log(L"[live] this report goes to the USB stick as it is written");
    }
    for(U i=0;i<items;i++) if(!carry(i)) { folder[0]=0; return; }        // pulled out or full: looked for again
}
static DWORD run(void*) {
    for(U n=1;;n++) {
        const bool last=over;
        pass();
        first=1;
        if(last) return 0;
        if(n%30==0) refused=0;                            // it may have been too early for it
        for(int i=0;i<Pause/100 && !over;i++) Sleep(100);
    }
}
// base: our folder, stays there. wait: how long the start may be held up until the first lines are on the stick.
static void begin(const wchar_t *base,const wchar_t *const *names,U count,U wait) {
    home=base; items=0; over=first=0; folder[0]=0;
    for(;items<count && items<Most;items++) { item[items].name=names[items]; item[items].done=0; }
    thread=CreateThread(0,0,run,0,0,0);
    for(U t=GetTickCount();thread && !first && GetTickCount()-t<wait;) Sleep(20);
}
// The last lines, too.
static void finish() {
    if(!thread) return;
    over=1;
    WaitForSingleObject(thread,4000); CloseHandle(thread); thread=0;
}
}
