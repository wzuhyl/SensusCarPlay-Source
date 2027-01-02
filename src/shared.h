#pragma once
// What the receiver and the app share: the pictures for the middle screen, the finger,
// and how far the receiver is. Both open it by name; it lives while one of them does.
#include "status.h"
#include "appid.h"
#include "queue.h"
#include "media_keys.h"
namespace shared {
// Sound on its way: one side puts, the other takes. Each new stream starts at a sample boundary.
struct Sound {
    enum : unsigned { Size=1u<<16 };
    unsigned turn,on,kind,call,rate,channels,in,out,first,format,accepted;    // kind: 1 music, 2 speech, 3 other
    short data[Size];
    // Only the receiver publishes formats. An odd version means its fields are being changed.
    void start(unsigned frequency,unsigned count,unsigned type,unsigned phoneCall) {
        // A receiver killed during start may have left the version odd. Never
        // expose a half-published format, even on its replacement's first stream.
        const unsigned writing=__atomic_load_n(&format,__ATOMIC_RELAXED)|1u;
        __atomic_exchange_n(&format,writing,__ATOMIC_ACQ_REL);
        __atomic_store_n(&first,__atomic_load_n(&in,__ATOMIC_ACQUIRE),__ATOMIC_RELAXED);
        __atomic_store_n(&rate,frequency,__ATOMIC_RELAXED);
        __atomic_store_n(&channels,count,__ATOMIC_RELAXED);
        __atomic_store_n(&kind,type,__ATOMIC_RELAXED);
        __atomic_store_n(&call,phoneCall,__ATOMIC_RELAXED);
        __atomic_store_n(&on,1u,__ATOMIC_RELAXED);
        __atomic_add_fetch(&turn,1u,__ATOMIC_RELEASE);
        __atomic_store_n(&format,writing+1,__ATOMIC_RELEASE);
    }
    void stop() {
        __atomic_store_n(&on,0u,__ATOMIC_RELEASE);
        const unsigned interrupted=__atomic_load_n(&format,__ATOMIC_ACQUIRE);
        if(!(interrupted&1)) return;
        // Discard fields that a previous, terminated receiver did not finish.
        __atomic_store_n(&first,__atomic_load_n(&in,__ATOMIC_ACQUIRE),__ATOMIC_RELAXED);
        __atomic_store_n(&rate,0u,__ATOMIC_RELAXED);
        __atomic_store_n(&channels,0u,__ATOMIC_RELAXED);
        __atomic_store_n(&kind,0u,__ATOMIC_RELAXED);
        __atomic_store_n(&call,0u,__ATOMIC_RELAXED);
        __atomic_add_fetch(&turn,1u,__ATOMIC_RELEASE);
        __atomic_store_n(&format,interrupted+1,__ATOMIC_RELEASE);
    }
    struct View {
        unsigned version,turn,first,rate,channels,kind,call;
    };
    bool still(const View &v) const { return __atomic_load_n(&format,__ATOMIC_ACQUIRE)==v.version; }
    bool view(View &v) const {
        v.version=__atomic_load_n(&format,__ATOMIC_ACQUIRE);
        if(v.version&1) return false;
        v.turn=__atomic_load_n(&turn,__ATOMIC_RELAXED);
        v.first=__atomic_load_n(&first,__ATOMIC_RELAXED);
        v.rate=__atomic_load_n(&rate,__ATOMIC_RELAXED);
        v.channels=__atomic_load_n(&channels,__ATOMIC_RELAXED);
        v.kind=__atomic_load_n(&kind,__ATOMIC_RELAXED);
        v.call=__atomic_load_n(&call,__ATOMIC_RELAXED);
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        return still(v);
    }
    // Consecutive direction streams in the same authenticated session may have
    // identical PCM layouts. Keep their unread samples and interpolation phase
    // intact instead of publishing a new boundary that discards the last word.
    bool resume(unsigned frequency,unsigned count,unsigned type,unsigned phoneCall) {
        View v;
        if(!view(v) || !v.turn || v.rate!=frequency || v.channels!=count || v.kind!=type || v.call!=phoneCall) return false;
        __atomic_store_n(&on,1u,__ATOMIC_RELEASE);
        return true;
    }
    unsigned startAt(const View &v,unsigned from) const {
        return __atomic_load_n(&accepted,__ATOMIC_ACQUIRE)!=v.turn && v.first-from<=Size ? v.first : from;
    }
    // Only the consumer moves out or acknowledges a stream's boundary.
    void accept(const View &v,unsigned at) {
        __atomic_store_n(&out,at,__ATOMIC_RELEASE);
        __atomic_store_n(&accepted,v.turn,__ATOMIC_RELEASE);
    }
};
// The receiver publishes a new microphone ticket on every SETUP/TEARDOWN. The
// capture thread acknowledges it before publishing samples; the receiver never
// reads a ring position from a different ticket. Each side owns its own cursor.
struct Microphone {
    enum : unsigned { Size=1u<<14, RateMask=7, CallBit=8, FormatMask=15 };
    unsigned request,published,accepted,first,in,out;
    short data[Size];
    static unsigned rate(unsigned ticket) {
        static const unsigned rates[]={0,8000,16000,24000,32000,44100,48000,0};
        return rates[ticket&RateMask];
    }
    static bool call(unsigned ticket) { return (ticket&CallBit)!=0; }
    unsigned ticket() const { return __atomic_load_n(&request,__ATOMIC_ACQUIRE); }
    bool active(unsigned t) const { return rate(t) && ticket()==t; }
    unsigned configure(unsigned frequency=0,bool phoneCall=false) {
        unsigned config=0;
        for(unsigned i=1;i<=6;i++) if(rate(i)==frequency) { config=i|(phoneCall ? CallBit : 0u); break; }
        const unsigned next=((ticket()&~FormatMask)+FormatMask+1)|config;
        __atomic_store_n(&request,next,__ATOMIC_RELEASE);
        return next;
    }
    // UI/capture side. Use the new stream's boundary until the receiver has
    // accepted it. A new ticket cannot expose old samples even if a reset raced
    // with this thread while it was copying an old driver buffer.
    unsigned writable(unsigned t,unsigned &at) {
        if(!active(t)) return 0;
        at=__atomic_load_n(&in,__ATOMIC_RELAXED);
        if(__atomic_load_n(&published,__ATOMIC_ACQUIRE)!=t) {
            __atomic_store_n(&first,at,__ATOMIC_RELAXED);
            __atomic_store_n(&published,t,__ATOMIC_RELEASE);
        }
        const unsigned read=__atomic_load_n(&accepted,__ATOMIC_ACQUIRE)==t ?
            __atomic_load_n(&out,__ATOMIC_ACQUIRE) : __atomic_load_n(&first,__ATOMIC_RELAXED);
        const unsigned used=at-read;
        return used<=Size ? Size-used : 0;
    }
    void commit(unsigned t,unsigned at) {
        if(active(t)) __atomic_store_n(&in,at,__ATOMIC_RELEASE);
    }
    // Receiver side. Never move the consumer cursor from the capture thread.
    unsigned readable(unsigned t,unsigned &at) {
        if(!active(t) || __atomic_load_n(&published,__ATOMIC_ACQUIRE)!=t) return 0;
        if(__atomic_load_n(&accepted,__ATOMIC_RELAXED)!=t) {
            consume(__atomic_load_n(&first,__ATOMIC_RELAXED));
            __atomic_store_n(&accepted,t,__ATOMIC_RELEASE);
        }
        at=__atomic_load_n(&out,__ATOMIC_RELAXED);
        const unsigned end=__atomic_load_n(&in,__ATOMIC_ACQUIRE);
        if(end-at>Size) { consume(end); return 0; }
        return end-at;
    }
    void consume(unsigned at) { __atomic_store_n(&out,at,__ATOMIC_RELEASE); }
};
// A stop closes admission atomically before the receiver waits for the host's
// active WaveOut and WaveIn operations. A failed driver cleanup remains a
// barrier until the old host process has ended and a new one takes its lock.
struct AudioGate {
    enum : unsigned { Stop=1, Media=2, Capture=4, Failed=8 };
    unsigned state;
    unsigned get() const { return __atomic_load_n(&state,__ATOMIC_ACQUIRE); }
    bool enter(unsigned bit) {
        unsigned old=get();
        for(;;) {
            if(old&(Stop|Failed|bit)) return false;
            if(__atomic_compare_exchange_n(&state,&old,old|bit,false,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE)) return true;
        }
    }
    void leave(unsigned bit) { __atomic_fetch_and(&state,~bit,__ATOMIC_RELEASE); }
    void halt() { __atomic_fetch_or(&state,Stop,__ATOMIC_ACQ_REL); }
    void failed() { __atomic_fetch_or(&state,Failed,__ATOMIC_RELEASE); }
    bool stopped() const { return (get()&Stop)!=0; }
    bool busy() const { return (get()&~Stop)!=0; }
    bool resume() {
        unsigned old=get();
        return !(old&~Stop) && __atomic_compare_exchange_n(&state,&old,0u,false,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE);
    }
    // Only the holder of the newly acquired host audio mutex may discard the
    // old process's waveform ownership. HMI loans are tracked separately.
    void newHost() { __atomic_fetch_and(&state,(unsigned)Stop,__ATOMIC_ACQ_REL); }
    void hostGone() { __atomic_fetch_and(&state,(unsigned)(Stop|Failed),__ATOMIC_ACQ_REL); }
};
// App -> receiver: the place granted by the radio. Receiver -> app: the phone's confirmed area.
// Hidden in 'confirmed' means the regular, full-only session. Unknown keeps full
// video available, but we cannot yet tell which rectangle would get a touch.
// The open tile is 748 x 576. The radio takes the touches in its upper 179 lines, and that cannot be changed: our title
// bar covers only the upper 72 of them, as the radio's own tile titles do, and the picture fills the 504 lines from there.
// The phone has one scale for all its layouts: the smallest needs 240 points of height, and 504 lines are 252 of them, so
// it keeps the whole screen's own scale (its log, logi68: 397 lines had made it 1.65); the safe area of the tile is the whole
// view area, or the phone would leave the upper lines black and draw everything finer. TileTop: the lines at the top of
// that picture where the touches still go to the radio, counted from the banner (179). Canvas: the picture's width, line for line.
enum : unsigned { Hidden=0, Whole=1, Tile=2, Unknown=3, Canvas=748, TileTop=107, TileHeight=504, MainWidth=748, MainHeight=856 };
enum : unsigned { Light=1, Dark=2 };
// Keep decoding during a visible resize, but present only the agreed rectangle.
struct MainVideo { bool decode,show; };
static inline MainVideo mainVideo(unsigned place,unsigned confirmed) {
    if(place==Whole) return {true,confirmed!=Tile};
    if(place==Tile) return {confirmed==Whole || confirmed==Tile,confirmed==Tile};
    return {false,false};
}
// A cached tile can outlive a recovered full-only layout. Until a whole picture
// has actually been drawn, its coordinates must not receive whole-screen touches.
static inline bool touchLayout(unsigned place,unsigned confirmed,unsigned config,unsigned drawn) {
    const unsigned shape=config&3,frame=drawn&3;
    return (!frame || frame==place) &&
        (!confirmed || (confirmed==place && (!shape || (shape==place && drawn==config))));
}
struct Area {
    unsigned queue[6]; unsigned char ring[projection::Queue::Capacity];      // as queue.h reads it
    unsigned stop,wantMain,fingers,finger[64];           // fingers: how many were put; x | y<<10 | down<<20 | id<<23 (id: which of the two)
    unsigned keys,key[8];                                // reserved old key queue: keep Area35 and its audio recovery fields at their existing offsets
    check::Status status;
    Sound sound[2];                                      // the main one, and directions
    unsigned duck;                                       // since when the phone wants its music softer for a voice, 0: it does not (session.h)
    unsigned duckMs; int duckTo;                         // how fast, and to how many decibels, 1: not said
    unsigned soundReady,soundError,source,taken,returned,gaps,cuts;      // source: what the car plays, as its own CarPlay is told (quiet.h). taken: how often another source took the car's sound away; returned: how often it came back on its own
    unsigned routed,asked;                               // route.h: the radio can be asked for CarPlay as its source; when it was, 0 never
    unsigned routeKnown;                                 // route.h: the radio's present source is known (0: not read yet); routed can be 0 after a refusal
    unsigned window;                                     // the last sign of the app's window: the radio may close it (reopen.h)
    unsigned seen;                                       // it is on the screen
    unsigned wantFull;                                   // goes up when the window shall come on the whole screen (reopen.h)
    unsigned letting;                                    // since when the car's Bluetooth is letting go of the phone, 0: it has, or nobody asked (release.h, wheel.h)
    unsigned serving;                                    // the last sign of the receiver that the radio has started (boot.h)
    unsigned opened,reloaded,regain;                     // when the window was opened anew after a choice, when the radio was told to read its tiles anew (reopen.h), 0 never; how often the source is to be asked back (voice.h)
    unsigned moved;                                      // when the window last came to a place on the screen (main.cpp)
    unsigned calls;                                      // that went to another output (voice.h)
    struct { unsigned stop,step,error,beat,done,hotspot,devices,knocks,tries,way,far; } blue; // CarPlay without a cable (bluetooth.h, hotspot.h)
    // on: the app wants it without a cable. The rest is what the phone is told of the receiver; known: it is there
    struct { unsigned on,known,port; char id[40],mac[18]; unsigned char number[6]; } air;
    unsigned across;                                     // how much of the width of its picture the phone uses, 0: not said (session.h)
    unsigned place,confirmed,expand;                     // expand: the phone asks the app for the whole screen
    unsigned micMode;                                     // the microphone is set up for a call (voice.h); to be undone
    unsigned borrowed;                                    // for which kind of sound the radio holds its own back (lent.h); to be given back
    Microphone mic;
    unsigned assistant; unsigned char assistantKey[16]; // the assistant button (wheel.h): 1 down, 2 up; session.h sends requestSiri
    unsigned wentHome;                                   // goes up when the car's icon is touched on the phone's screen: show the app's page again (session.h, main.cpp)
    unsigned mapAsk;                                     // goes up when the dashboard settings change: ask the driver display again (main.cpp, session.h)
    // the driver display settings live in cluster.h; the old turn-card/ETA flags are migrated on read
    unsigned device,music; wchar_t deviceName[40],musicTitle[64];   // the phone's name and the song it plays; device/music go up with each change
    unsigned theme;                                      // app -> receiver: 0 before startup, 1 light, 2 dark
    unsigned viewingAt,drawnTag,drawnEpoch;              // app -> receiver: live projection heartbeat and last rendered layout/stream
    unsigned viewChanging;                               // receiver -> app: input must wait for the agreed geometry and picture
    unsigned mainEpoch;                                  // receiver -> app: changes whenever the main video queue is replaced
    AudioGate audio;
    unsigned guidanceBorrowed,nativeBorrowed;             // HMI source 21 and QtVictoriaIF output requests still to be returned
};
static Area *area;
#ifdef TEST
static media_keys::Bus testKeys{};
static media_keys::Bus *keyBus=&testKeys;
#else
static media_keys::Bus *keyBus;
#endif
static media_keys::Bus *mediaBus() { return __atomic_load_n(&keyBus,__ATOMIC_ACQUIRE); }
static unsigned keyTicket() { auto *bus=mediaBus(); return bus ? bus->ticket() : 0; }
static unsigned keyActivity() { auto *bus=mediaBus(); return bus ? bus->activity() : 0; }
static inline bool stopRequested() { return area && __atomic_load_n(&area->stop,__ATOMIC_ACQUIRE); }
static inline void requestStop() {
    if(area) { __atomic_store_n(&area->stop,1u,__ATOMIC_RELEASE); area->audio.halt(); }
}
// Only the launcher of a new run clears the previous run's stop request.
static inline void prepareStart() { __atomic_store_n(&area->stop,0u,__ATOMIC_RELEASE); }
static inline unsigned theme() { return area ? __atomic_load_n(&area->theme,__ATOMIC_ACQUIRE) : 0; }
static inline unsigned epoch() { return area ? __atomic_load_n(&area->mainEpoch,__ATOMIC_ACQUIRE) : 0; }
// The low two bits identify the video layout; the upper bits distinguish rapid round trips.
static inline unsigned tag() { return area ? __atomic_load_n(&area->queue[5],__ATOMIC_ACQUIRE) : 0; }
static inline bool audioQuiescent() {
    return !area->audio.busy() && !__atomic_load_n(&area->borrowed,__ATOMIC_ACQUIRE) &&
        !__atomic_load_n(&area->guidanceBorrowed,__ATOMIC_ACQUIRE) && !__atomic_load_n(&area->nativeBorrowed,__ATOMIC_ACQUIRE) &&
        !__atomic_load_n(&area->micMode,__ATOMIC_ACQUIRE);
}
static inline void configuration(unsigned shape) {
    const unsigned old=tag();
    if(area && (old&3)!=shape) __atomic_store_n(&area->queue[5],((old&~3u)+4)|shape,__ATOMIC_RELEASE);
}
#ifndef TEST
static bool open() {
    if(area && mediaBus()) return true;
    HANDLE lib=LoadLibraryW(L"coredll.dll");
    auto create=lib ? (HANDLE(*)(HANDLE,void*,DWORD,DWORD,DWORD,const wchar_t*))GetProcAddressW(lib,L"CreateFileMappingW") : 0;
    auto map=lib ? (void*(*)(HANDLE,DWORD,DWORD,DWORD,DWORD))GetProcAddressW(lib,L"MapViewOfFile") : 0;
    if(!create || !map) return area!=0;
    if(!area) {
        HANDLE h=create(INVALID_HANDLE_VALUE,0,4,0,sizeof(Area),APP_PREFIX_W L"Area35");
        if(h && h!=INVALID_HANDLE_VALUE) {
            area=(Area*)map(h,6,0,0,sizeof(Area));
            if(!area) { const DWORD error=GetLastError(); CloseHandle(h); SetLastError(error); }
        }
        if(!area) { ihu_log(L"[shared] no memory, error %u",GetLastError()); return false; }
    }
    // A separate mapping keeps the old audio loan notes and resource recovery
    // accessible when the receiver or the app is being updated independently.
    if(!mediaBus()) {
        HANDLE h=create(INVALID_HANDLE_VALUE,0,4,0,sizeof(media_keys::Bus),APP_PREFIX_W L"MediaKeys1");
        if(h && h!=INVALID_HANDLE_VALUE) {
            auto *bus=(media_keys::Bus*)map(h,6,0,0,sizeof(media_keys::Bus));
            if(bus) __atomic_store_n(&keyBus,bus,__ATOMIC_RELEASE);
            else CloseHandle(h);
        }
        if(!mediaBus()) ihu_log(L"[shared] media keys unavailable, error %u",GetLastError());
    }
    return area!=0;
}
#else
static bool open();
#endif
// ---- the receiver's side of the queue
static void clear(bool changing=false) {
    const unsigned previous=tag();
    __atomic_store_n(&area->queue[0],0u,__ATOMIC_RELEASE);
    __atomic_add_fetch(&area->mainEpoch,1u,__ATOMIC_RELEASE);
    unsigned *r=(unsigned*)area->ring;
    for(unsigned i=0;i<sizeof area->ring/4;i++) r[i]=0;    // an old picture would be found again
    for(unsigned i=1;i<5;i++) area->queue[i]=0;
    __atomic_store_n(&area->queue[5],previous ? (previous&~3u)+4 : 0u,__ATOMIC_RELEASE);
    __atomic_store_n(&area->drawnTag,0u,__ATOMIC_RELEASE);
    __atomic_store_n(&area->drawnEpoch,0u,__ATOMIC_RELEASE);
    __atomic_store_n(&area->viewChanging,changing ? 1u : 0u,__ATOMIC_RELEASE);
    __atomic_store_n(&area->queue[0],(unsigned)projection::Queue::Magic,__ATOMIC_RELEASE);
}
// The receiver has gone, or begins: nobody else ends the sound and the microphone of the one before
static void hush() {
    for(Sound &s:area->sound) s.stop();
    area->mic.configure(); __atomic_store_n(&area->duck,0u,__ATOMIC_RELEASE);
}
// data: aligned to four bytes, the parts with their lengths in front
static bool put(const void *data,unsigned n) {
    using Word=unsigned __attribute__((may_alias));
    const unsigned most=projection::Queue::Capacity,words=(n+3)/4;
    if(n<5 || n>most/4) return false;
    unsigned at=area->queue[1]%most;
    auto word=[&](unsigned v) { *(Word*)(area->ring+at)=v; at+=4; if(at==most) at=0; };
    word(8); word(tag()); word(0); word(n);
    const Word *from=(const Word*)data;
    for(unsigned i=0;i<words;i++) word(from[i]);
    __atomic_store_n(&area->queue[1],at,__ATOMIC_RELEASE);
    return true;
}
// ---- the app's side of the finger
static bool press(unsigned v,unsigned ticket) { auto *bus=mediaBus(); return bus && bus->push(media_keys::Wheel,v,GetTickCount(),ticket); }
static bool pressQt(unsigned v,unsigned ticket) { auto *bus=mediaBus(); return bus && bus->push(media_keys::Qt,v,GetTickCount(),ticket); }
static void touch(unsigned v) {
    const unsigned n=area->fingers;
    area->finger[n%64]=v;
    __atomic_store_n(&area->fingers,n+1,__ATOMIC_RELEASE);
}
// the assistant button as it is to be told to the phone: 1 down, 2 up
static void assist(unsigned v) {
    const unsigned n=area->assistant;
    area->assistantKey[n%16]=(unsigned char)v;
    __atomic_store_n(&area->assistant,n+1,__ATOMIC_RELEASE);
}
// The phone's name, and the song it plays: the receiver puts them (session.h), the app reads them (main.cpp). The counter goes up last.
static void setDevice(const wchar_t *s) {
    if(!area) return;
    unsigned i=0; for(;i+1<sizeof area->deviceName/sizeof *area->deviceName && s && s[i];i++) area->deviceName[i]=s[i];
    area->deviceName[i]=0;
    __atomic_store_n(&area->device,__atomic_load_n(&area->device,__ATOMIC_RELAXED)+1,__ATOMIC_RELEASE);
}
static void setMusic(const wchar_t *s) {
    if(!area) return;
    unsigned i=0; for(;i+1<sizeof area->musicTitle/sizeof *area->musicTitle && s && s[i];i++) area->musicTitle[i]=s[i];
    area->musicTitle[i]=0;
    __atomic_store_n(&area->music,__atomic_load_n(&area->music,__ATOMIC_RELAXED)+1,__ATOMIC_RELEASE);
}
}
