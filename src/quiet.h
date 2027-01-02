#pragma once
#include "fault.h"
// While the phone is with us, the radio's own CarPlay waits for it in vain and after 20 seconds
// puts "Apple CarPlay connection error" on the screen. That program, DiPO.exe, has a switch that
// makes it pass over such news, and uses it itself when it begins anew: one byte of its data.
// Here it is on for as long as a phone is with us, and off again afterwards. Only in the very
// program that was looked at: its code is compared first, with the sum of Sensus-CarPlay-Core by
// nis057489, which also shows that its data can be written. In memory only, never in a file.
namespace quiet {
enum : unsigned { Code=0x1e000, Bytes=0x1a000, Sum=0x4971fd1f, Switch=0xd03f9, Audio=0xd03a4, Face=0xd087c };     // it is always loaded at 0x10000
static BOOL (*readOf)(HANDLE,const void*,void*,DWORD,DWORD*);
static BOOL (*writeOf)(HANDLE,void*,const void*,DWORD,DWORD*);
static HANDLE (*openOf)(DWORD,BOOL,DWORD);
static HANDLE (*snapshot)(DWORD,DWORD); static BOOL (*done)(HANDLE),(*first)(HANDLE,void*),(*next)(HANDLE,void*);
static HANDLE program;
static DWORD programId;
static unsigned available;
static volatile int wanted,over,on;                       // on: we have set it, and it is to be cleared
static bool never;                                        // another program, or it cannot be written
static unsigned lookAt,again;
static bool look(unsigned char &v) { DWORD got=0; return program && readOf(program,(const void*)(size_t)Switch,&v,1,&got) && got==1; }
static bool put(unsigned char v) { DWORD n=0; return program && writeOf(program,(void*)(size_t)Switch,&v,1,&n) && n==1; }
// The radio tells that program which source plays. It notes whose it is (1 CarPlay, 2 another) and its number (0x5d is
// CarPlay). Only read here: this is how we hear that the driver has chosen another source. 0: not known.
static volatile unsigned source;
static void listen() {
    DWORD got=0; unsigned at=0,whose=0,number=0;
    if(!program || !readOf(program,(const void*)(size_t)Audio,&at,4,&got) || got!=4 || at<0x10000 || at&3) return;
    if(!readOf(program,(const void*)(size_t)(at+0x44),&whose,4,&got) || got!=4 || !readOf(program,(const void*)(size_t)(at+0x4c),&number,4,&got) || got!=4) return;
    const unsigned now=0x10000|(whose&255)<<8|(number&255);
    if(now==source) return;
    source=now;
    ihu_log(L"[quiet] the car's source: %x, whose %u",number&255,whose);
}
// The driver's list of sources has "Apple CarPlay" only while that program answers the HMI that there is something to
// show of a phone: a number of 3 (a call), 4 (music) or 5 (the phone's name). With the phone at ours it stays 0, no
// phone. Here it is 5 for as long as the phone is with us, and 0 again afterwards. While that program has a session of
// its own (own), or the number is none that we know, it is left alone.
enum : unsigned { Named=5, Label=0x34, Own=0xc, Often=50 };
static volatile int shown,named;                          // shown: the phone is with us; named: the number is ours
static volatile unsigned turn;                            // goes up with each change: tiles.h then has the HMI ask anew
static volatile unsigned titles,connection;               // metadata notifications and the current CarPlay session
static volatile bool silent;                              // song display is off
static void (*also)();
static bool (*restoreAlso)();
static void (*crashAlso)();
static DWORD labelAt;
static unsigned renamed;
// Read failures can be transient. Only forget a value we changed if the
// original DiPO process has actually disappeared (or replaced the value).
static bool stillThere() {
    if(!program || !programId) return false;
    HANDLE h=snapshot(0x40000002,0);
    if(!h || h==INVALID_HANDLE_VALUE) return true;
    programs::Process p{};
    p.size=sizeof p;
    bool found=false;
    if(!first(h,&p)) { done(h); return true; }
    do {
        if(p.id==programId && programs::same(p.exe,L"DiPO.exe")) { found=true; break; }
        p.size=sizeof p;
    } while(next(h,&p));
    done(h);
    return found;
}
static bool face(HANDLE h,DWORD &at,unsigned &number,unsigned char &own) {
    DWORD got=0; at=0;
    return h && readOf(h,(const void*)(size_t)Face,&at,4,&got) && got==4 && at>=0x10000 && at<0x40000000 && !(at&3) &&
        readOf(h,(const void*)(size_t)(at+Label),&number,4,&got) && got==4 && readOf(h,(const void*)(size_t)(at+Own),&own,1,&got) && got==1;
}
static bool face(DWORD &at,unsigned &number,unsigned char &own) { return face(program,at,number,own); }
static bool write(DWORD at,unsigned number) { DWORD n=0; return writeOf(program,(void*)(size_t)(at+Label),&number,4,&n) && n==4; }
static bool labelReleased(DWORD original) {
    DWORD at; unsigned number; unsigned char own;
    return face(at,number,own) && (at!=original || own || number!=Named);
}
static void label() {
    DWORD at; unsigned number; unsigned char own;
    if(!face(at,number,own)) {
        DWORD pointer=0,got=0;
        if(named && ((!stillThere()) ||
           (readOf(program,(const void*)(size_t)Face,&pointer,4,&got) && got==4 && pointer!=labelAt))) named=0;
        return;
    }
    if(named && at!=labelAt) named=0;                    // the current face has its own label
    if(shown && !never) {
        if(own || number>6) { named=0; return; }
        if(number==Named) return;
        if(renamed>=Often) { named=0; return; }           // it does not want to: no quarrel
        labelAt=at; named=1;                              // first: a crash clears it as well
        const bool good=write(at,Named);
        if(!good && labelReleased(at)) named=0;
        if(!renamed || !good) ihu_log(L"[quiet] a phone for the list of sources, it was %u: %u (1 is good)",number,(unsigned)good);
        renamed=good ? renamed+1 : (unsigned)Often;
        if(good) turn=turn+1;
    } else {
        if(named) {
            const bool good=own || number!=Named || (write(at,0) && labelReleased(at));
            if(!good) return;
            ihu_log(L"[quiet] no phone for the list of sources any more, set %u times",renamed);
            named=0; turn=turn+1;
        }
        renamed=0;
    }
}
static void drop() { if(HANDLE h=__atomic_exchange_n(&program,(HANDLE)0,__ATOMIC_ACQ_REL)) CloseHandle(h); programId=0; }
static bool lookUp() {
    HANDLE core=LoadLibraryW(L"coredll.dll"),tool=LoadLibraryW(L"toolhelp.dll");
    const struct { void *to; HANDLE from; const wchar_t *name; } all[]={{&readOf,core,L"ReadProcessMemory"},{&writeOf,core,L"WriteProcessMemory"},{&openOf,core,L"OpenProcess"},
        {&snapshot,tool,L"CreateToolhelp32Snapshot"},{&done,tool,L"CloseToolhelp32Snapshot"},{&first,tool,L"Process32First"},{&next,tool,L"Process32Next"}};
    for(auto &a:all) { void *p=a.from ? (void*)GetProcAddressW(a.from,a.name) : 0; if(!p) { ihu_log(L"[quiet] missing %s",a.name); return false; } memcpy(a.to,&p,sizeof p); }
    return true;
}
static bool find() {
    static programs::Process p; static unsigned part[1024];
    DWORD id=0,got=0; unsigned sum=0x811c9dc5;
    HANDLE h=snapshot(0x40000002,0);
    if(!h || h==INVALID_HANDLE_VALUE) return false;
    p.size=sizeof p;
    if(first(h,&p)) do { if(programs::same(p.exe,L"DiPO.exe")) id=p.id; p.size=sizeof p; } while(!id && next(h,&p));
    done(h);
    if(!id) return false;
    HANDLE found=openOf(0,0,id);
    if(!found) found=openOf(0x1f0fff,0,id);
    if(!found) { ihu_log(L"[quiet] the radio's CarPlay cannot be opened, error %u",GetLastError()); return false; }
    for(unsigned at=Code;at<Code+Bytes;at+=sizeof part) {
        if(!readOf(found,(const void*)(size_t)at,part,sizeof part,&got) || got!=sizeof part) { ihu_log(L"[quiet] the radio's CarPlay cannot be read, error %u",GetLastError()); CloseHandle(found); return false; }
        for(unsigned v:part) sum=(sum^v)*0x01000193u;
    }
    if(sum==Sum) { programId=id; __atomic_store_n(&program,found,__ATOMIC_RELEASE); return true; }
    ihu_log(L"[quiet] the radio's CarPlay is another one, %x: it is left alone",sum);
    never=true; CloseHandle(found);
    return false;
}
static bool off() {
    unsigned char v=0;
    if(!on) return true;
    if(!look(v)) { if(stillThere()) return false; }
    else if(v==1 && (!put(0) || !look(v) || v==1)) return false;
    on=0;
    ihu_log(L"[quiet] the radio's CarPlay reports errors again, set anew %u times",again);
    return true;
}
static void step() {
    unsigned char v=0;
    if(!wanted || never) { off(); return; }
    if(!program) {
        const unsigned t=GetTickCount();
        if(lookAt && (int)(t-lookAt)<2000) return;
        lookAt=t|1;
        if(!find()) return;
    }
    if(!look(v)) {
        if(!stillThere()) { ihu_log(L"[quiet] the radio's CarPlay has ended"); on=named=0; source=0; drop(); }
        return;
    }
    if(v>1) { ihu_log(L"[quiet] not the switch as we know it: %u",v); never=true; return; }
    if(v==1) return;                                      // ours, or its own for a moment: seen again soon
    const bool before=on;
    on=1;                                                 // first: a crash clears it as well
    if(!put(1) || !look(v) || v!=1) { ihu_log(L"[quiet] the radio does not let us, error %u",GetLastError()); never=true; off(); return; }
    if(before) ++again; else { again=0; ihu_log(L"[quiet] the radio's CarPlay passes over its errors now"); }
}
static LONG onCrash(void **p) {
    if(!fault::fatal(p) || __atomic_exchange_n(&over,1,__ATOMIC_ACQ_REL)) return 0;
    HANDLE h=__atomic_load_n(&program,__ATOMIC_ACQUIRE);
    if(!h || !readOf || !writeOf) return 0;
    DWORD n=0,at=0; unsigned char v=0,own=0;
    unsigned number=0;
    if(on && readOf(h,(const void*)(size_t)Switch,&v,1,&n) && n==1 && v==1 &&
       h==__atomic_load_n(&program,__ATOMIC_ACQUIRE)) {
        v=0; writeOf(h,(void*)(size_t)Switch,&v,1,&n);
    }
    // Never clear a newly opened DiPO session or a label that HMI has already replaced.
    if(named && face(h,at,number,own) && at==labelAt && number==Named && !own &&
       h==__atomic_load_n(&program,__ATOMIC_ACQUIRE)) {
        number=0; writeOf(h,(void*)(size_t)(at+Label),&number,4,&n);
    }
    if(crashAlso) crashAlso();
    return 0;
}
// A run that was killed has left it on. The radio's own use of it lasts a moment only.
static void repair() {
    unsigned char v=0,own; DWORD at; unsigned number;
    if(!find()) return;
    // It says 5 by itself only with a session of its own
    if(face(at,number,own) && number==Named && !own) {
        labelAt=at; named=1;
        if(write(at,0) && labelReleased(at)) named=0;
        ihu_log(L"[quiet] a phone left by the last run, cleared: %u",(unsigned)!named);
    }
    if(!look(v) || v!=1) return;
    for(int i=0;i<10 && !__atomic_load_n(&over,__ATOMIC_ACQUIRE);i++) { Sleep(100); if(!look(v) || v!=1) return; }
    if(!__atomic_load_n(&over,__ATOMIC_ACQUIRE)) {
        on=1;
        ihu_log(L"[quiet] left on by the last run, cleared: %u",(unsigned)off());
    }
}
static DWORD run(void*) {
    if(!lookUp()) return 1;
    __atomic_store_n(&available,1u,__ATOMIC_RELEASE);
    auto handler=(void*(*)(DWORD,LONG(*)(void**)))GetProcAddressW(LoadLibraryW(L"coredll.dll"),L"AddVectoredExceptionHandler");
    if(handler) handler(1,onCrash);
    repair();
    while(!__atomic_load_n(&over,__ATOMIC_ACQUIRE)) { step(); label(); if(!never) { listen(); if(also) also(); } else if(restoreAlso) restoreAlso(); Sleep(200); }
    shown=wanted=0;
    for(unsigned i=0;;i++) {
        label(); const bool released=off();
        const bool titleReleased=!restoreAlso || restoreAlso();
        if(released && !named && titleReleased) break;
        if(i==10) ihu_log(L"[quiet] waiting for the radio's CarPlay settings to be restored");
        Sleep(i<10 ? 100 : 500);
    }
    drop();
    __atomic_store_n(&available,0u,__ATOMIC_RELEASE);
    return 0;
}
}
