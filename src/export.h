#pragma once
#include "appid.h"
// Copies the report to the first stick that takes files: a phone in the other socket may
// be in the list as well. 1 done, 2 no stick, 3 failed.
namespace stick {
static bool copy(const wchar_t *from,const wchar_t *to) {
    static unsigned char block[16384];
    HANDLE in=CreateFileW(from,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,0);
    if(in==INVALID_HANDLE_VALUE) return false;
    const DWORD size=GetFileSize(in,0);
    if(size==0 || size==0xFFFFFFFFu) { CloseHandle(in); return false; }   // empty source: leave no empty file on the stick
    HANDLE out=CreateFileW(to,GENERIC_WRITE,0,0,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,0);
    bool ok=out!=INVALID_HANDLE_VALUE;
    DWORD n=0,put=0,done=0;
    while(ok) { if(!ReadFile(in,block,sizeof block,&n,0)) ok=false; else if(!n) break; else { ok=WriteFile(out,block,n,&put,0) && put==n; done+=put; } }
    if(out!=INVALID_HANDLE_VALUE) { ok=FlushFileBuffers(out) && ok && done==size; CloseHandle(out); }
    CloseHandle(in);
    if(!ok) DeleteFileW(to);                             // never leave a 0 byte or half written file
    return ok;
}
static wchar_t folder[300];
// Whether a stick is mounted right now (the same \UH<digits> folders run() writes into).
// AOA 探测本身不需要 U 盘；这里只用来给界面的 U 盘提示和"插上后再点保存"用。
static bool isUhName(const wchar_t *name) {
    const wchar_t *s=name+2;
    if(!(name[0]==L'U' && name[1]==L'H') || !*s) return false;
    for(;*s;s++) if(*s<'0' || *s>'9') return false;
    return true;
}
static unsigned count() {
    WIN32_FIND_DATAW entry;
    HANDLE h=FindFirstFileW(L"\\UH*",&entry);
    if(h==INVALID_HANDLE_VALUE) return 0;
    unsigned n=0;
    do {
        if((entry.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) && isUhName(entry.cFileName)) n++;
    } while(FindNextFileW(h,&entry));
    FindClose(h);
    return n;
}
static bool found() { return count()>0; }
// Each report saved to the stick carries the time it was made in its name: a later run then
// does not write over the report of an earlier one.
static void stampOf(wchar_t *out) {
    WORD t[8]={0};                                       // SYSTEMTIME: year, month, weekday, day, hour, minute, second, ms
    GetLocalTime((void*)t);
    wsprintfW(out,L"%04u%02u%02u-%02u%02u%02u",t[0],t[1],t[3],t[4],t[5],t[6]);
}
static void datedName(const wchar_t *mark,const wchar_t *name,wchar_t *to) {
    const wchar_t *dot=0; for(const wchar_t *p=name;*p;p++) if(*p==L'.') dot=p;
    unsigned n=0; if(dot) { while(name+n<dot) { to[n]=name[n]; n++; } to[n++]=L'_'; for(const wchar_t *m=mark;*m;m++) to[n++]=*m; while(*dot) to[n++]=*dot++; }
    else for(const wchar_t *p=name;*p;p++) to[n++]=*p;
    to[n]=0;
}
static const struct { const wchar_t *name; bool dated; } reportFiles[]={
    {L"odbiornik.txt",true},{L"odbiornik-1.txt",true},{L"odbiornik-2.txt",true},{L"odbiornik-3.txt",true},
    {L"view.log",true},{L"view_prev.log",true},
    {L"bluetooth.txt",true},{L"bluetooth_prev.txt",true},
    {L"aoaprobe.txt",true},{L"aoaprobe_prev.txt",true},
    {L"names.txt",false}};
static bool accepts(const wchar_t *targetRoot) {
    wchar_t proba[330];
    wsprintfW(proba,L"%s\\" APP_PREFIX_W L"-probe.tmp",targetRoot);
    HANDLE out=CreateFileW(proba,GENERIC_WRITE,0,0,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,0);
    constexpr DWORD bytes=sizeof(APP_PREFIX_W)-sizeof(wchar_t);
    DWORD put=0;
    const bool ok=out!=INVALID_HANDLE_VALUE && WriteFile(out,APP_PREFIX_W,bytes,&put,0) && put==bytes && FlushFileBuffers(out);
    if(out!=INVALID_HANDLE_VALUE) { CloseHandle(out); DeleteFileW(proba); }
    return ok;
}
static unsigned saveInto(const wchar_t *subFolder,const wchar_t *base) {
    wchar_t mark[24],from[340],to[400],outName[80];
    stampOf(mark);
    unsigned good=0;
    for(auto &f:reportFiles) {
        wsprintfW(from,L"%sdata\\%s",base,f.name);
        if(f.dated) datedName(mark,f.name,outName); else { unsigned i=0; for(;f.name[i];i++) outName[i]=f.name[i]; outName[i]=0; }
        wsprintfW(to,L"%s\\%s",subFolder,outName);
        if(copy(from,to)) good++;
    }
    ihu_log(L"[stick] %s: %u files saved",subFolder,good);
    return good;
}
// First writable target into global folder (unchanged contract for libraries.h / receiver.cpp).
static unsigned run(const wchar_t *base) {
    folder[0]=0;
    wchar_t dir[64];
    WIN32_FIND_DATAW entry;
    HANDLE h=FindFirstFileW(L"\\UH*",&entry);
    if(h==INVALID_HANDLE_VALUE) return 2;
    do {
        if(!(entry.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) || !isUhName(entry.cFileName)) continue;
        wsprintfW(dir,L"\\%s",entry.cFileName);
        if(!accepts(dir)) continue;
        wsprintfW(folder,L"\\%s\\" APP_PREFIX_W,entry.cFileName);
        CreateDirectoryW(folder,0);
        break;
    } while(FindNextFileW(h,&entry));
    FindClose(h);
    if(!folder[0]) return 2;
    return saveInto(folder,base) ? 1u : 3u;
}
// Writes the report to EVERY writable \\UH<digits> target (U disks and MTP phones alike).
// Never touches global folder, so libraries copy never follows a phone by accident.
// Returns 1 (>=1 target written), 2 (no \\UH target present), 3 (targets present but none accepted files).
static unsigned runAll(const wchar_t *base,unsigned *okTargets) {
    WIN32_FIND_DATAW entry;
    HANDLE h=FindFirstFileW(L"\\UH*",&entry);
    if(h==INVALID_HANDLE_VALUE) { if(okTargets) *okTargets=0; return 2; }
    unsigned targets=0, okCount=0;
    wchar_t dir[64],sub[96];
    do {
        if(!(entry.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) || !isUhName(entry.cFileName)) continue;
        targets++;
        wsprintfW(dir,L"\\%s",entry.cFileName);
        if(!accepts(dir)) { ihu_log(L"[stick] %s not writable",dir); continue; }
        wsprintfW(sub,L"%s\\" APP_PREFIX_W,dir);
        CreateDirectoryW(sub,0);
        if(saveInto(sub,base)) okCount++;
    } while(FindNextFileW(h,&entry));
    FindClose(h);
    if(okTargets) *okTargets=okCount;
    return okCount ? 1u : (targets ? 3u : 2u);
}
}
