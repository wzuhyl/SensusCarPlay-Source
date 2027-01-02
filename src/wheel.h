#pragma once
// While CarPlay is the radio's source, the car's buttons for next, previous and play do not come to the app as keys:
// the radio hands them to its own CarPlay, DiPO.exe. Its programs call each other through a shared memory; what
// DiPO.exe is asked is read along here, as hotspot.h does with the hotspot's page. Nothing is written into it.
// The way was found by looking at how these programs behave; the code is our own.
//   the memory, behind its size: +0 room, +4 written, +8 read, +c state, +10 the function's number (its lower half), then its values
//   2: a button: 0 next, 1 previous, 2 play or pause, 5 the assistant; then 0 down, 1 held, 2 up
//   0: what is on the screen: 3 the radio's own CarPlay, 6 something else, 0 the camera, 1 telematics, 4 nothing, 5 a message
//   17: CarPlay was chosen in the list on the driver display.   13: its icon was touched
// Afterwards a function without an answer leaves its question there with nothing "written"; an answer is always "written".
// A question is there for less than a millisecond, and the next one may follow at once: so it is looked for often, before
// anything else, and one look has to do. Still an end or a beginning may be missed: each alone is a press as well.
#include "reopen.h"
namespace wheel {
enum : unsigned { Screen=0, Own=3, Key=2, Icon=13, Chosen=17, LetGo=10, Nothing=~0u };
struct Call { unsigned function,kind,press; };
static HANDLE (*create)(HANDLE,void*,DWORD,DWORD,DWORD,const wchar_t*); static void *(*map)(HANDLE,DWORD,DWORD,DWORD,DWORD);
static const volatile unsigned *list,*queue;
static int at=-1;
static volatile unsigned over;
static unsigned lookAt,held,heldAt[3],told,asks,screens,askedLast=Nothing;
static Call last={Nothing,0,0};
static bool siriDown,siriSent; static unsigned siriAt;            // assistant button: long press wakes Siri on the phone
enum : int { Before=150 };                                // ahead of the ordinary threads (251)
enum : unsigned { Tap=600, PlayHold=10000 };                // a long Play/Pause hold must not toggle again at release
enum : unsigned { SiriHold=800, SiriLong=15000 };          // ms held before the phone is told, and a press that never ends
// The upper half of a question names the program that is asked. An answer has none, and may look like a button else.
static Call read() { const unsigned f=queue[4]; return {f>>16 ? f&0xffff : 0xffffu,queue[5],queue[6]}; }
static bool same(const Call &a,const Call &b) { return a.function==b.function && a.kind==b.kind && a.press==b.press; }
// Only a memory that is there already
static const volatile unsigned *memory(const wchar_t *name) {
    SetLastError(0);
    HANDLE h=create(INVALID_HANDLE_VALUE,0,4,0,0x100,name);
    if(!h) return 0;
    const volatile unsigned *p=GetLastError()==183 ? (const volatile unsigned*)map(h,4,0,0,0) : 0;
    if(!p) { CloseHandle(h); return 0; }
    return p+1;
}
// Which of the queues is DiPO.exe's? Should it have begun anew, the last one counts.
static void find() {
    const unsigned t=GetTickCount();
    if(lookAt && (int)(t-lookAt)<3000) return;
    lookAt=t|1;
    if(!list && !(list=memory(L"UI_FUNCDB_SHAREDINFO_MEMORY"))) return;
    int found=-1;
    for(int i=0,n=(int)list[0x80/4];i<n && i<40;i++) {
        const volatile WORD *w=(const volatile WORD*)list+(0x88+128*i)/2;
        if(w[0]=='D' && w[1]=='I' && w[2]=='P' && w[3]=='O' && !w[4]) found=i;
    }
    if(found<0 || found==at) return;
    wchar_t name[48];
    wsprintfW(name,L"UI_FUNCDB_QUEUE_FUNCTION_%02d",found);
    const volatile unsigned *q=memory(name);
    if(!q || q[0]<0x200) return;
    queue=q; at=found;
    last=read();                         // what was asked before we came is not for us
    held=0; siriDown=siriSent=false;
    ihu_log(L"[wheel] what the radio tells its own CarPlay can be read along, number %d",found);
}
static void siriSend(unsigned v) {
    shared::assist(v);
    ihu_log(L"[wheel] assistant %s: requestSiri %u",v==1 ? L"down" : L"up",v==1 ? 2 : 3);
}
static void siriButton(unsigned press,unsigned t) {
    if(press>2) return;
    if(press==0) {
        if(siriDown && !siriSent) return; // the beginning was said again
        if(siriSent) siriSend(2);         // the end of the last press was missed
        siriDown=true; siriSent=false; siriAt=t;
    } else if(press==1) {
        if(!siriDown) siriDown=true;      // the beginning was missed
        if(!siriSent) { siriSent=true; siriSend(1); }
        siriAt=t;
    } else {
        if(siriSent) siriSend(2);
        siriDown=siriSent=false;
    }
}
static void button(unsigned kind,unsigned press) {
    if(told++<100) ihu_log(L"[wheel] button %u, %s",kind,press==0 ? L"down" : press==1 ? L"held" : L"up");
    if(press>2) return;
    const unsigned t=GetTickCount();
    if(kind==5) { siriButton(press,t); return; }
    // 3 play or pause, 4 next, 5 previous, as shared::press has them
    const unsigned key=kind==0 ? 4 : kind==1 ? 5 : kind==2 ? 3 : 0;
    if(!key) return;
    // The end of the press that was told already? While it is held that is said again and again.
    const unsigned bit=1u<<kind;
    const bool same=(held&bit) && t-heldAt[kind]<(kind==2 ? PlayHold : Tap);
    if(press==1) { if(held&bit) heldAt[kind]=t; return; }
    const bool now=press==0 || !same;
    if(press==2) held&=~bit; else held|=bit;
    heldAt[kind]=t;
    if(now) shared::press(key);
}
static void step() {
    if(!queue) return;
    const unsigned tick=GetTickCount();
    if(siriDown && !siriSent && tick-siriAt>=SiriHold) { siriSent=true; siriSend(1); }
    if(siriSent && tick-siriAt>SiriLong) { siriSend(2); siriDown=siriSent=false; }
    unsigned written=queue[1];
    // A button's question that is just being written: its values follow at once
    for(int i=0;i<500 && queue[3]!=4 && (written==4 || written==8) && (queue[4]&0xffff)==Key;i++) written=queue[1];
    const Call c=read();
    // For the report: what the HMI wants to know of CarPlay
    if((queue[3]==1 || queue[3]==2) && written && c.function!=askedLast && c.function<64 && asks<80) { ++asks; askedLast=c.function; ihu_log(L"[wheel] the radio asks its own CarPlay, function %u: %x %x",c.function,c.kind,c.press); }
    // The car's Bluetooth has let go of the phone (release.h)
    if((queue[3]==1 || queue[3]==2) && written && c.function==LetGo && shared::area->letting) { ihu_log(L"[wheel] the car's Bluetooth has let go after %u ms",GetTickCount()-shared::area->letting); shared::area->letting=0; }
    // While it is asked a button has all its three words; afterwards nothing is written.
    const bool asked=written==12 && c.function==Key,after=written==0;
    if(written && !asked) last.function=Nothing;          // something else was asked in between
    if(!asked && !after) return;
    Call now=c;
    if(c.function==Screen) now.press=0;
    else if(c.function!=Key) now.kind=now.press=0;             // the rest is left from others
    if(same(now,last)) return;
    // It has to stay so for a moment: for an instant it is also so when the next question begins.
    for(int i=0;i<200;i++) if(queue[1]!=written || !same(read(),c)) return;
    last=now;
    if(c.function==Key) button(c.kind,c.press);
    else if(c.function==Screen) {
        if(screens++<60) ihu_log(L"[wheel] on the radio's screen: %u (3 is its own CarPlay)",c.kind);
        reopen::door=c.kind==Own ? GetTickCount()|1 : 0;
    } else if(c.function==Chosen || c.function==Icon) {
        ihu_log(L"[wheel] CarPlay was chosen, way %u",c.function);
        if(c.function==Icon) reopen::door=GetTickCount()|1;
        if(c.function==Chosen) reopen::chosen=GetTickCount()|1;
        if(c.function==Chosen) shared::press(1);          // play, and never a pause
    }
}
static void (*also)(bool here);                           // choice.h: another memory that is read along
static DWORD run(void*) {
    HANDLE c=LoadLibraryW(L"coredll.dll");
    *(void**)&create=(void*)GetProcAddressW(c,L"CreateFileMappingW"); *(void**)&map=(void*)GetProcAddressW(c,L"MapViewOfFile");
    if(!create || !map) return 1;
    auto set=(BOOL(*)(HANDLE,int))GetProcAddressW(c,L"CeSetThreadPriority");
    if(set) set((HANDLE)(size_t)0x41,Before);             // 0x41: this thread. It does next to nothing each time
    while(!over) {
        find();
        if(also) also(quiet::wanted!=0);
        // Without a phone there is nobody to tell; what is asked then is passed over.
        if(quiet::wanted) { step(); Sleep(1); }
        else { if(queue) last=read(); if(last.function!=Key) last.kind=last.press=0; held=0; siriDown=siriSent=false; Sleep(100); }
    }
    return 0;
}
}
