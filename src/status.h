#pragma once
// What the receiver tells the app, through shared.h. The radio may close the app; the
// receiver goes on.
namespace check {
enum : unsigned { Magic=0x36504353 };
enum Step { StepStart=1, StepWait, StepPhone, StepJoined, StepLive, StepDone, StepStopping };
enum Problem : unsigned { OtherReceiver=6, CleanupPending=7 };
enum : unsigned { StaleMap=13 };
struct Status {
    unsigned magic,run,ms,step,
        problem,            // 1 no sockets, 2 no random numbers, 3 no door, 4 no Bonjour, 5 shared memory, 6 other receiver, 7 waiting for resource release
        wall,               // the firewall: 1 all rules in force, otherwise the error
        shown,              // our receiver in Bonjour: 1 yes, otherwise the error
        phone,asked,        // the phone was found; its HTTP answer to our call
        joined,             // connections to our door
        paired,verified,    // 1 good, 2 refused
        chip,               // signatures given to the phone; 0x10000 + error
        session,offers,     // the phone set up a session; 1 it knows a second screen, 2 not
        live,events,
        main,mainWidth,mainHeight,map,mapWidth,mapHeight,
        broken,             // pictures that could not be opened
        audio,ended,exported,
        now,                // a session is on
        decoded,decoder,    // pictures of the map; 0x10000 | code: its decoder is given up
        soundKind,sounded,  // what the phone plays (shared.h), packets of it
        saving,             // files are being copied to the stick
        drawn,display;      // pictures on the driver display; its error
};
}
namespace check {
static void path(wchar_t *out,const wchar_t *base,const wchar_t *file) { wsprintfW(out,L"%sdata\\%s",base,file); }
static bool readFile(const wchar_t *base,const wchar_t *file,void *to,unsigned size) {
    wchar_t name[320];
    path(name,base,file);
    HANDLE f=CreateFileW(name,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,0);
    if(f==INVALID_HANDLE_VALUE) return false;
    DWORD n=0;
    const bool ok=ReadFile(f,to,size,&n,0) && n==size;
    CloseHandle(f);
    return ok;
}
static void writeFile(const wchar_t *base,const wchar_t *file,const void *from,unsigned size) {
    wchar_t name[320];
    path(name,base,file);
    HANDLE f=CreateFileW(name,GENERIC_WRITE,FILE_SHARE_READ,0,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,0);
    if(f==INVALID_HANDLE_VALUE) return;
    DWORD n=0;
    WriteFile(f,from,size,&n,0);
    CloseHandle(f);
}
}
