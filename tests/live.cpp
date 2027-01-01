// src/live.h against a pretended radio and sticks that are missing, refuse, are full or are pulled out.
#include <ihu/ihu.h>
#include "../src/live.h"
#include <algorithm>
static std::map<std::wstring,std::string> disk; struct File { std::wstring name; size_t at; }; static std::map<size_t,File> open_; static size_t handles;
static std::vector<std::wstring> sticks; static std::wstring closed; static size_t room=1u<<30,listAt; static int said,tries;
void ihu_log(const wchar_t*,...) { ++said; } static unsigned clock_; void Sleep(DWORD ms) { clock_+=ms; } DWORD GetTickCount() { return clock_; }
static bool in(const std::wstring &s) { if(s.compare(0,3,L"\\UH")) return true; for(auto &n:sticks) if(!s.compare(1,n.size()+1,n+L"\\")) return true; return false; }
HANDLE CreateFileW(const wchar_t *n,DWORD,DWORD,void*,DWORD how,DWORD,HANDLE) { const std::wstring s=n; if(s.find(L".tmp")!=s.npos) ++tries; if(!in(s) || (closed.size() && s.find(closed)!=s.npos)) return INVALID_HANDLE_VALUE; if(how==CREATE_ALWAYS) disk[s]=""; else if(!disk.count(s)) return INVALID_HANDLE_VALUE; open_[++handles]={s,0}; return (HANDLE)handles; }
BOOL CloseHandle(HANDLE h) { open_.erase((size_t)h); return 1; }
BOOL ReadFile(HANDLE h,void *to,DWORD n,DWORD *got,void*) { auto &f=open_[(size_t)h]; *got=(DWORD)disk[f.name].copy((char*)to,n,f.at); f.at+=*got; return 1; }
BOOL WriteFile(HANDLE h,const void *p,DWORD n,DWORD *put,void*) { auto &f=open_[(size_t)h]; *put=0; if(!in(f.name) || f.at+n>room) return 0; auto &d=disk[f.name]; d.resize(std::max(d.size(),f.at+n)); d.replace(f.at,n,(const char*)p,n); f.at+=n; *put=n; return 1; }
BOOL FlushFileBuffers(HANDLE h) { return in(open_[(size_t)h].name); } DWORD GetFileSize(HANDLE h,DWORD*) { return (DWORD)disk[open_[(size_t)h].name].size(); } DWORD SetFilePointer(HANDLE h,LONG d,LONG*,DWORD) { return (DWORD)(open_[(size_t)h].at=(size_t)d); }
BOOL DeleteFileW(const wchar_t *n) { return (BOOL)disk.erase(n); } BOOL CreateDirectoryW(const wchar_t*,void*) { return 1; }
BOOL FindNextFileW(HANDLE,WIN32_FIND_DATAW *e) { if(listAt>=sticks.size()) return 0; e->dwFileAttributes=FILE_ATTRIBUTE_DIRECTORY; wcscpy(e->cFileName,sticks[listAt++].c_str()); return 1; } HANDLE FindFirstFileW(const wchar_t*,WIN32_FIND_DATAW *e) { listAt=0; return FindNextFileW(0,e) ? (HANDLE)1 : INVALID_HANDLE_VALUE; } BOOL FindClose(HANDLE) { return 1; }
int wsprintfW(wchar_t *to,const wchar_t *f,...) { std::wstring s(f); for(size_t i=0;(i=s.find(L"%s",i))!=s.npos;i+=3) s.replace(i,2,L"%ls"); va_list v; va_start(v,f); const int n=vswprintf(to,160,s.c_str(),v); va_end(v); return n; }
// The thread is only noted; the test does its rounds
HANDLE CreateThread(void*,DWORD,DWORD(*)(void*),void*,DWORD,DWORD*) { return (HANDLE)9; } DWORD WaitForSingleObject(HANDLE,DWORD) { return live::run(0); }
int main() {
    const std::wstring A=L"\\q\\data\\a.txt",B=L"\\q\\data\\b.txt",O=L"\\UH1\\SensusBridge\\"; const wchar_t *names[]={L"a.txt",L"b.txt",L"none.txt"};
    disk[A]="first\r\n"; disk[B]=std::string(20000,'b');
    live::begin(L"\\q\\",names,3,1000); assert(clock_>=1000 && clock_<1100);           // a stick that does not answer holds the start up no longer
    live::pass(); assert(!said && !live::folder[0] && disk.size()==2);                 // no stick
    sticks={L"UH0",L"UHx",L"UH1"}; closed=L"UH0"; live::pass();                        // the phone, and then the stick
    assert(said==1 && disk[O+L"a.txt"]==disk[A] && disk[O+L"b.txt"]==disk[B] && disk.size()==4 && tries==2);
    disk[A]+="second\r\n"; live::pass(); assert(disk[O+L"a.txt"]==disk[A] && tries==2);
    disk[O+L"a.txt"]=disk[A]; disk[A]+="third\r\n"; live::pass(); assert(disk[O+L"a.txt"]==disk[A]);     // saved by hand in between
    disk[A]="new\r\n"; live::pass(); assert(disk[O+L"a.txt"]=="new\r\n");              // begun anew
    sticks={L"UH0"}; disk[A]+="lost\r\n"; live::pass(); assert(!live::folder[0]); live::pass(); assert(tries==2);       // pulled out; the phone is not asked each time
    disk.erase(O+L"a.txt"); disk.erase(O+L"b.txt"); sticks={L"UH1"}; live::pass(); assert(disk[O+L"a.txt"]==disk[A] && disk[O+L"b.txt"]==disk[B] && said==1);        // another one: all of it
    room=20000; disk[B]+="more"; live::pass(); assert(!live::folder[0]); room=1u<<30; live::pass(); assert(disk[O+L"b.txt"]==disk[B]);     // full, then not
    disk[A]+="last"; live::finish(); assert(disk[O+L"a.txt"]==disk[A] && live::first && !live::thread); live::finish();
    assert(open_.empty()); puts("OK");
}
