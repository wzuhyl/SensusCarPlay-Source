#pragma once
#include "lent.h"
// The car's loudspeakers and microphone for the phone. After sound.c and mic.c of
// SensusAndroidAutoPlus by aaayd (GPL-3.0): how a program asks the car for its sound, which
// device it gets, and how the streams are mixed. Runs in the app, because the car gives its
// sound to an app only. The samples come from and go to the receiver through shared.h.
namespace voice {
using shared::area; using shared::Sound;
struct Format { WORD tag,channels; DWORD rate,bytes; WORD block,bits,extra; };
struct Header { char *data; DWORD length,recorded,user,flags,loops; Header *next; DWORD reserved; };
enum : unsigned { Done=1, Frames=480, Buffers=6, MicSamples=480, MicBuffers=6 };
static HANDLE core;
template<class F> static bool take(F &f,HANDLE dll,const wchar_t *name) { *(void**)&f=dll ? (void*)GetProcAddressW(dll,name) : 0; if(!f) ihu_log(L"[sound] missing %s",name); return f!=0; }
// ---- whose the sound is
using Member=unsigned char (*)(void*);                    // a bool member function: only the low byte counts
static void *resources,*media;
static Member give,ask,stopped,askInfo,giveInfo,askMic,giveMic,askMicInfo,giveMicInfo;
static unsigned char (*deviceId)(void*,int,DWORD*),(*mute)(void*,int);
static volatile int ours,infoOurs,micOurs,micInfoOurs,back;       // back: the car gave us its sound again on its own
// AbstractQVICIFResourceStatCallBack: a destructor and 13 calls, each with one answer
#define CALL(n,does) static void call##n(void*,int a) { a&=255; does; }
CALL(0,(void)a) CALL(1,infoOurs=a) CALL(2,infoOurs=0) CALL(3,infoOurs=a) CALL(4,ours=a) CALL(5,ours=0)
CALL(6,if(a!=ours) ihu_log(L"[sound] the car: its sound is %s",a ? L"ours" : L"another's"); if(a && !ours) back=1; ours=a)
CALL(7,micInfoOurs=a) CALL(8,micInfoOurs=0) CALL(9,micInfoOurs=a) CALL(10,micOurs=a) CALL(11,micOurs=0) CALL(12,micOurs=a) CALL(13,(void)a)
#undef CALL
static void *const calls[14]={(void*)call0,(void*)call1,(void*)call2,(void*)call3,(void*)call4,(void*)call5,(void*)call6,(void*)call7,(void*)call8,(void*)call9,(void*)call10,(void*)call11,(void*)call12,(void*)call13};
static const void *const listener[1]={calls};
static unsigned char (*hearAgain)(void*,const void*);
static bool findOwner() {
    HANDLE q=LoadLibraryW(L"QtVictoriaIF.dll");
    void *(*stat)(),*(*med)(); unsigned char (*listen)(void*,const void*); int (*priority)(void*);
    bool ok=take(stat,q,L"?GetInstance@QVICIFResourceStat@@SAPAV1@XZ")&take(med,q,L"?GetInstance@QVICIFMedia@@SAPAV1@XZ")
        &take(listen,q,L"?SetOnEventCallback@QVICIFResourceStat@@QAA_NPAVAbstractQVICIFResourceStatCallBack@@@Z")
        &take(ask,q,L"?RequestAudioOutputEntertainment@QVICIFResourceStat@@QBA_NXZ")&take(stopped,q,L"?ReportStoppedOutEntertainment@QVICIFResourceStat@@QBA_NXZ")
        &take(deviceId,q,L"?GetWaveDeviceId@QVICIFMedia@@QBA_NW4QVICIF_SOUND_WAVE_DEVICE_TYPE@1@PAK@Z")&take(mute,q,L"?RequestSetMuteStatus@QVICIFMedia@@QAA_N_N@Z");
    take(give,q,L"?ReleaseAudioOutputEntertainment@QVICIFResourceStat@@QBA_NXZ");
    take(askInfo,q,L"?RequestAudioOutputInfotainment@QVICIFResourceStat@@QBA_NXZ"); take(giveInfo,q,L"?ReleaseAudioOutputInfotainment@QVICIFResourceStat@@QBA_NXZ");
    take(askMic,q,L"?RequestAudioInputEntertainment@QVICIFResourceStat@@QBA_NXZ"); take(giveMic,q,L"?ReleaseAudioInputEntertainment@QVICIFResourceStat@@QBA_NXZ");
    take(askMicInfo,q,L"?RequestAudioInputInfotainment@QVICIFResourceStat@@QBA_NXZ"); take(giveMicInfo,q,L"?ReleaseAudioInputInfotainment@QVICIFResourceStat@@QBA_NXZ");
    take(priority,q,L"?GetAudioPriority@QVICIFResourceStat@@QBA?AW4QVICIF_AUDIO_PRIORITY@QtVictoriaIF_Common@@XZ");
    if(!ok || !(resources=stat()) || !(media=med())) return false;
    hearAgain=listen;
    const int heard=listen(resources,listener)&255;
    ihu_log(L"[sound] audio priority %d (0 is media), the car's answers are heard: %d",priority ? priority(resources) : -1,heard);
    return heard!=0;
}
static DWORD device(int type) { DWORD d=~0u; const int ok=deviceId(media,type,&d)&255; ihu_log(L"[sound] device of type %d: %d %d",type,ok,(int)d); return ok ? d : ~0u; }
static bool wait(volatile int &what,unsigned ms) { for(unsigned i=0;i<ms/25 && !what;i++) Sleep(25); return what!=0; }
static bool stopping() { return area->audio.stopped() || shared::stopRequested(); }
static bool sessionGone() {
    return stopping() || (area->status.magic==check::Magic && area->status.live && !area->status.now &&
        !__atomic_load_n(&area->sound[0].on,__ATOMIC_ACQUIRE) && !__atomic_load_n(&area->sound[1].on,__ATOMIC_ACQUIRE));
}
struct AudioUse {
    const unsigned bit;
    const bool held;
    explicit AudioUse(unsigned what):bit(what),held(area->audio.enter(what)) {}
    ~AudioUse() { if(held) area->audio.leave(bit); }
};

// Native entertainment/infotainment requests are distinct from the IPI Notice
// and Guidance loans. Keep each note until the resource manager accepts its
// return. The sound worker returns output loans, and the capture worker
// returns microphone loans.
enum NativeLoan : unsigned { Entertainment=1, Infotainment=2, MicrophoneMain=4, MicrophoneInfo=8 };
static unsigned nativeReturning,nativeReturnAt;
static void noteNative(unsigned kind) { __atomic_fetch_or(&area->nativeBorrowed,kind,__ATOMIC_RELEASE); }
static void clearNative(unsigned kind) { __atomic_fetch_and(&area->nativeBorrowed,~kind,__ATOMIC_RELEASE); }
static void returnNative(unsigned kinds) { nativeReturning|=__atomic_load_n(&area->nativeBorrowed,__ATOMIC_ACQUIRE)&kinds; }
static void retryNative() {
    if(!nativeReturning || (nativeReturnAt && (int)(GetTickCount()-nativeReturnAt)<0)) return;
    if(nativeReturning&Entertainment) {
        const bool reported=stopped && (stopped(resources)&255);
        const bool good=give ? (give(resources)&255)!=0 : reported;
        ihu_log(L"[sound] entertainment given back: %u",good);
        if(good) { clearNative(Entertainment); nativeReturning&=~Entertainment; ours=back=0; }
    }
    if(nativeReturning&Infotainment) {
        const bool good=giveInfo && (giveInfo(resources)&255);
        ihu_log(L"[sound] infotainment given back: %u",good);
        if(good) { clearNative(Infotainment); nativeReturning&=~Infotainment; infoOurs=0; }
    }
    nativeReturnAt=nativeReturning ? GetTickCount()+500 : 0;
}
// ---- conversations. What the car taught us (0.4.1, 0.5.0): asked for its microphone, it silences
// the music output, and nobody hears the assistant. Opened without asking, both work. In a phone
// call the car gives neither the microphone nor the second output: it holds the same call over
// Bluetooth and, it seems, silences us. Then another of its outputs is tried, each call the next.
static volatile unsigned loudAt;                          // when the phone last said something that can be heard
static unsigned scanned,loudest,turnSeen;
static bool callNew,lendNew,refused,busy,apartFailed;                     // busy: the car is in a call of its own
static bool speaking(int ms) { return loudAt && (int)(GetTickCount()-loudAt)<ms; }
static bool apart() { const Sound &s=area->sound[0]; return busy && s.call && s.on && !apartFailed; }
static bool wanted;                                       // the phone plays, and the car's sound was not taken away
// Is this one for lent.h? A call always, everything else that is not music only when the car's sound is not ours:
// the assistant over our music works without.
// Music too when the radio can be asked for CarPlay as its source (route.h), or once the car has refused us its sound:
// after the driver has chosen the radio it does so until it starts anew.
static bool lendable() { const Sound &s=area->sound[0]; return lendNew && s.on && (s.kind!=1 || ((refused || area->routed) && wanted)) && (s.call || !ours) && lent::ready(); }
// When something was last heard of the directions: their stream begins before the voice and stays after it.
static unsigned voiceAt,voiceScanned,voiceTurn;
enum : int { VoiceEnd=400, PromptTail=900, PreopenMost=500, DuckSilence=2000, DuckMost=20000, VoiceThreshold=400 };
static bool audible(int sample) { return sample>VoiceThreshold || sample<-VoiceThreshold; }
static void noteVoice() { __atomic_store_n(&voiceAt,GetTickCount()|1,__ATOMIC_RELEASE); }
static bool voiceHeard(int ms=VoiceEnd) { const unsigned at=__atomic_load_n(&voiceAt,__ATOMIC_ACQUIRE); return at && (int)(GetTickCount()-at)<ms; }
// The phone wants quiet for a voice. Not for ever: its word that it is over may be lost.
static bool ducked() {
    const unsigned d=__atomic_load_n(&area->duck,__ATOMIC_ACQUIRE),now=GetTickCount(),at=__atomic_load_n(&voiceAt,__ATOMIC_ACQUIRE);
    const int age=(int)(now-d);
    return d && age<DuckMost && (age<DuckSilence || (at && (int)(now-at)<DuckSilence));
}
// Directions are heard now: that alone lowers the music. The phone's word that it wants quiet, and the directions
// stream staying open after the voice, must not keep our music low until navigation ends: without any content in the
// directions stream the music comes back by itself (a prompt is over, not the navigation).
static bool voiceNow() { return voiceHeard(); }
// The independent output needs a longer hangover than the local music duck.
// Over music, a fresh duck request can open Notice ahead of the first sample;
// a stale request must not hold the radio quiet indefinitely.
static bool promptWanted(bool overMedia) {
    if(voiceHeard(PromptTail)) return true;
    if(!__atomic_load_n(&area->sound[1].on,__ATOMIC_ACQUIRE)) return false;
    if(!overMedia) return ducked();
    const unsigned d=__atomic_load_n(&area->duck,__ATOMIC_ACQUIRE);
    return d && (int)(GetTickCount()-d)<PreopenMost;
}
static void scanVoice() {
    Sound &s=area->sound[1];
    Sound::View v;
    if(!s.view(v)) return;
    const unsigned out=s.startAt(v,__atomic_load_n(&s.out,__ATOMIC_ACQUIRE));
    const unsigned in=__atomic_load_n(&s.in,__ATOMIC_ACQUIRE);
    if(in-out>Sound::Size || !s.still(v)) return;
    if(voiceTurn!=v.turn || in-voiceScanned>in-out) {
        voiceTurn=v.turn;
        voiceScanned=out;
    }
    bool heard=false;
    for(;voiceScanned!=in;voiceScanned++) {
        if(audible(s.data[voiceScanned%Sound::Size])) heard=true;
    }
    if(heard && s.still(v)) noteVoice();
}
// Looks at what has come, before it is played
static void scan(const Sound::View &v) {
    Sound &s=area->sound[0];
    const unsigned in=__atomic_load_n(&s.in,__ATOMIC_ACQUIRE);
    if(!s.still(v)) return;
    if(v.kind!=2) { scanned=in; return; }
    if(in-scanned>Sound::Size) scanned=in-Sound::Size;
    for(;scanned!=in;scanned+=v.channels ? v.channels : 1) {
        if((int)(in-scanned)<=0) { scanned=in; break; }
        const int v=s.data[scanned%Sound::Size],a=v<0 ? -v : v;
        if((unsigned)a>loudest) loudest=a;
        if(a>400) { const unsigned t=GetTickCount(); loudAt=t ? t : 1; }
    }
}
// ---- mixing
struct Play { unsigned turn,pos,in,came; bool on,trimmed; };
static Play plays[2];
static int level=256;
// How far the music is lowered while navigation speaks, of 256: 0 不压低, 1 轻微 (-4 dB), 2 标准 (-9 dB, as before),
// 3 深度 (-15 dB). The setting (main.cpp) changes it while the app runs. Both the radio's own output for directions
// and the fallback that mixes them into our sound go through fill(), so the same level applies to both.
static const int duckSteps[4]={256,162,90,45};
static volatile int duckLow=90;
// With a separate directions route, the directions worker owns stream 101 while music plays.
// The guidance source and original-car Notice have the same ownership rules.
// Publish the opportunity to take the stream and its ownership in one atomic word. Stopping either
// cancels an unclaimed opportunity or waits for the worker to finish every buffer and Notice call.
enum : unsigned { NavRetry=30000, NavRetrySoon=1000 };
static struct NavSplit {
    enum : unsigned { Mixed, Available, Working, Stopping, Fallback };
    unsigned state,turn,failedAt;
    int failedRoute;
    unsigned get() const { return __atomic_load_n(&state,__ATOMIC_ACQUIRE); }
    bool split() const { const unsigned s=get(); return s!=Mixed && s!=Fallback; }
    bool running() const { return get()==Working; }
    void start(unsigned t) {
        turn=t;
        __atomic_store_n(&state,Available,__ATOMIC_RELEASE);
    }
    bool change(unsigned from,unsigned to) {
        return __atomic_compare_exchange_n(&state,&from,to,false,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE);
    }
    bool claim() { return change(Available,Working); }
    void complete(bool again,int r=-1,bool transient=false) {
        if(!again) {
            const unsigned now=GetTickCount();
            __atomic_store_n(&failedAt,transient ? now-(NavRetry-NavRetrySoon) : now,__ATOMIC_RELAXED);
            __atomic_store_n(&failedRoute,r,__ATOMIC_RELAXED);
        }
        if(!change(Working,again ? Available : Fallback)) change(Stopping,Mixed);
    }
    // Called by the media mixer, while it owns stream 101. Do not change its
    // consumer in the middle of a prompt or continually retry a refused source.
    bool retry(unsigned now,bool talking,int r) {
        if(get()!=Fallback || talking) return false;
        const int refusedRoute=__atomic_load_n(&failedRoute,__ATOMIC_RELAXED);
        if((refusedRoute<0 || refusedRoute==r) && now-__atomic_load_n(&failedAt,__ATOMIC_RELAXED)<NavRetry) return false;
        return change(Fallback,Available);
    }
    // The media mixer can ask the worker to hand back stream 101 without
    // stopping music while its remaining output buffers are being played.
    void requestMixed() {
        for(;;) {
            const unsigned was=get();
            if(was==Mixed || was==Stopping) return;
            if(change(was,was==Working ? Stopping : Mixed)) return;
        }
    }
    void stop() {
        requestMixed();
        while(get()!=Mixed) Sleep(3);
    }
} navSplit;
enum AudioRoute { RouteNav=0, RouteMedia=1, RouteVoice=2 };
static int route=RouteMedia;                              // selected radio output (qml/main.qml, main.cpp)
static int selectedRoute() { return __atomic_load_n(&route,__ATOMIC_ACQUIRE); }
static void selectRoute(int value) { __atomic_store_n(&route,value,__ATOMIC_RELEASE); }
static unsigned waiting(int i) {
    Sound &s=area->sound[i];
    Sound::View v;
    if(!s.view(v) || !v.channels) return 0;
    const unsigned out=s.startAt(v,__atomic_load_n(&s.out,__ATOMIC_ACQUIRE));
    const unsigned have=__atomic_load_n(&s.in,__ATOMIC_ACQUIRE)-out;
    return have<=Sound::Size && s.still(v) ? have/v.channels : 0;
}
static void drop(int i) {
    Sound &s=area->sound[i]; Sound::View v;
    if(!s.view(v) || (!i && v.turn!=turnSeen)) return;
    const unsigned in=__atomic_load_n(&s.in,__ATOMIC_ACQUIRE);
    if(s.still(v)) { s.accept(v,in); plays[i].on=false; }
}
// Adds a stream to the mix, brought to the output's rate. It starts with 80 ms in hand, and again after a gap.
static bool add(int i,int *mix,unsigned rate,int loud,int endLevel,unsigned frames) {
    Sound &s=area->sound[i]; Play &p=plays[i];
    Sound::View v;
    if(!s.view(v)) return false;
    unsigned out=s.startAt(v,__atomic_load_n(&s.out,__ATOMIC_ACQUIRE));
    const unsigned in=__atomic_load_n(&s.in,__ATOMIC_ACQUIRE);
    if(!s.still(v)) return false;
    if(p.turn!=v.turn) {
        p.turn=v.turn; p.on=p.trimmed=false; p.pos=0;
        p.came=GetTickCount();
        s.accept(v,out);
    }
    const unsigned c=v.channels,from=v.rate;
    if(p.in!=in) { p.in=in; p.came=GetTickCount(); }
    if(!c || c>2 || from<8000 || from>48000 || in-out>Sound::Size) { p.on=false; return false; }
    unsigned have=(in-out)/c;
    // Use the last frame itself for interpolation on a finished prompt. The
    // phone may also leave an idle stream open, so flush its lone look-ahead
    // frame once no more PCM has arrived for the jitter-buffer waiting time.
    const bool flushTail=i==1 && (!__atomic_load_n(&s.on,__ATOMIC_ACQUIRE) || GetTickCount()-p.came>=100);
    if(!have || (have<2 && !flushTail)) { p.on=false; return false; }
    if(!p.on) { if(have<from*8/100 && __atomic_load_n(&s.on,__ATOMIC_ACQUIRE) && GetTickCount()-p.came<100) return false; p.on=true; p.pos=0; }
    // What has piled up in a call while the outputs were asked for would delay all of it.
    if(v.call && !p.pos && !p.trimmed) { p.trimmed=true; if(have>from/5) { const unsigned cut=have-from/10; out+=cut*c; have-=cut; } }
    // The phone's clock runs faster, or something held us up. Speech is never cut.
    if(v.kind==1 && have>from/2) { const unsigned cut=have-from*15/100; out+=cut*c; have-=cut; ++area->cuts; }
    const unsigned step=(from<<16)/rate;
    // Interpolate the gain across the buffer so short fades do not step every 10 ms.
    int gain=loud<<16;
    const int delta=loud==endLevel ? 0 : (endLevel-loud)*65536/(int)frames;
    bool heard=false;
    for(unsigned k=0;k<frames;k++) {
        if(!have || (have<2 && !flushTail)) { p.on=false; if(__atomic_load_n(&s.on,__ATOMIC_ACQUIRE)) __atomic_add_fetch(&area->gaps,1u,__ATOMIC_RELAXED); break; }
        const unsigned at=out,next=have>1 ? at+c : at; const int f=(int)(p.pos>>8);
        const int a=s.data[at%Sound::Size],b=s.data[next%Sound::Size],left=a+((b-a)*f>>8);
        int right=left;
        if(c==2) { const int x=s.data[(at+1)%Sound::Size],y=s.data[(next+1)%Sound::Size]; right=x+((y-x)*f>>8); }
        if(i && (audible(left) || audible(right))) heard=true;
        gain+=delta; loud=(gain+32768)>>16;
        mix[2*k]+=left*loud>>8; mix[2*k+1]+=right*loud>>8;
        p.pos+=step;
        unsigned whole=p.pos>>16;
        p.pos&=0xffff;
        if(whole>have) whole=have;
        out+=whole*c; have-=whole;
    }
    // The receiver cannot overwrite any of the samples read above until this publish.
    __atomic_store_n(&s.out,out,__ATOMIC_RELEASE);
    // A queued prompt may be rendered hundreds of milliseconds after arrival.
    // Keep the duck and the output lifetime tied to its actual consumption too.
    if(heard && s.still(v)) noteVoice();
    return true;
}
enum Streams { Both, MainOnly, DirectionsOnly };
static void fill(short *out,unsigned rate,Streams streams=Both,unsigned frames=Frames) {
    // The media mixer and the exclusive directions consumer have separate work
    // areas. The handoff above serializes the latter even when media plays it.
    // Keep these arrays off the WinCE guard-page-limited thread stack.
    static int mediaMix[Frames*2],directionsMix[Frames*2];
    int *mix=streams==DirectionsOnly ? directionsMix : mediaMix;
    memset(mix,0,frames*2*sizeof(int));
    if(streams!=MainOnly && (streams==DirectionsOnly || !navSplit.split())) add(1,mix,rate,256,256,frames);
    if(streams!=DirectionsOnly) {
        const int low=area->sound[0].kind==1 ? __atomic_load_n(&duckLow,__ATOMIC_RELAXED) : 256;      // music is softer while somebody speaks
        const int first=level;
        if(voiceNow()) level=level>low+16 ? level-16 : low; else level=level<252 ? level+4 : 256;
        add(0,mix,rate,first,level,frames);
    }
    for(unsigned i=0;i<frames*2;i++) out[i]=(short)(mix[i]>32767 ? 32767 : mix[i]<-32768 ? -32768 : mix[i]);
}
// ---- playing
static int (*wOpen)(HANDLE*,unsigned,const Format*,DWORD,DWORD,DWORD),(*wPrepare)(HANDLE,Header*,unsigned),(*wUnprepare)(HANDLE,Header*,unsigned),(*wWrite)(HANDLE,Header*,unsigned),(*wReset)(HANDLE),(*wClose)(HANDLE);
// A failed cleanup can leave the driver holding the static headers and samples.
// Do not reuse them, or open another output, until this app process is restarted.
static bool outputBlocked;
static bool blocked() { return __atomic_load_n(&outputBlocked,__ATOMIC_ACQUIRE); }
static bool outputError(const wchar_t *operation,int error) {
    ihu_log(L"[sound] %s failed: %d; output left alone until the app is restarted",operation,error);
    __atomic_store_n(&outputBlocked,true,__ATOMIC_RELEASE);
    __atomic_store_n(&area->soundReady,0u,__ATOMIC_RELEASE);
    __atomic_store_n(&area->soundError,3u,__ATOMIC_RELEASE);
    area->audio.failed();
    return false;
}
static unsigned prepareOutput(HANDLE out,Header *header,short (*samples)[Frames*2],unsigned length) {
    unsigned n=0;
    for(;n<Buffers;n++) {
        header[n]=Header{}; header[n].data=(char*)samples[n]; header[n].length=length;
        const int e=wPrepare(out,&header[n],sizeof(Header));
        if(e) { ihu_log(L"[sound] buffer: %d",e); break; }
        header[n].flags|=Done;
    }
    return n;
}
// Only unprepare buffers that were prepared, and only after a successful reset
// if playback was attempted. A failed wave call is not proof that memory is free.
static bool closeOutput(HANDLE out,Header *header,unsigned prepared,bool attempted) {
    int e;
    if(attempted && (e=wReset(out))) return outputError(L"waveOutReset",e);
    for(unsigned i=0;i<prepared;i++)
        if((e=wUnprepare(out,&header[i],sizeof(Header)))) return outputError(L"waveOutUnprepareHeader",e);
    if((e=wClose(out))) return outputError(L"waveOutClose",e);
    return true;
}
// Six 480-frame buffers can take 360 ms at the slowest supported output rate.
enum : unsigned { WaveDrainMost=500 };
// Wait for all submitted buffers together. Closing a speaking output with
// waveOutReset alone cuts samples that were accepted by the driver but not played.
static bool drainOutput(Header *header,unsigned prepared) {
    const unsigned began=GetTickCount();
    for(;;) {
        bool done=true;
        for(unsigned i=0;i<prepared;i++) if(!(__atomic_load_n(&header[i].flags,__ATOMIC_ACQUIRE)&Done)) { done=false; break; }
        if(done) return true;
        if(sessionGone() || blocked() || GetTickCount()-began>=WaveDrainMost) return false;
        Sleep(3);
    }
}
static void acceptBoundary(Sound &s,const Sound::View &v) {
    if(__atomic_load_n(&s.accepted,__ATOMIC_ACQUIRE)==v.turn) return;
    const unsigned out=s.startAt(v,__atomic_load_n(&s.out,__ATOMIC_ACQUIRE));
    if(s.still(v)) s.accept(v,out);
}
static void look() {
    Sound &s=area->sound[0];
    Sound::View v;
    if(s.view(v)) {
        if(v.turn!=turnSeen) {
            loudAt=0; loudest=0; scanned=v.first; busy=apartFailed=false; callNew=v.call!=0; lendNew=true;
            __atomic_store_n(&turnSeen,v.turn,__ATOMIC_RELEASE); wanted=true; ihu_log(L"[sound] the phone plays: kind %u, %u Hz, %u channels",v.kind,v.rate,v.channels);
        }
        acceptBoundary(s,v);
        scan(v);
        if(!__atomic_load_n(&s.on,__ATOMIC_ACQUIRE) && wanted && s.still(v)) { wanted=false; if(v.kind==2) ihu_log(L"[talk] over; the loudest from the phone %u",loudest); ihu_log(L"[sound] the phone stops; gaps %u, cuts %u",__atomic_load_n(&area->gaps,__ATOMIC_RELAXED),area->cuts); }
    }
    // In the idle/mixed path we also own directions. Release the old stream's
    // unread samples even if its full ring is preventing the first new packet.
    if(!navSplit.split()) {
        Sound &directions=area->sound[1]; Sound::View next;
        if(directions.view(next)) acceptBoundary(directions,next);
        scanVoice();
    }
}
// Is the car in a call of its own? Then it keeps its second output.
static void check() {
    if(!callNew || lendable()) return;
    callNew=false;
    if(!askInfo || stopping() || (nativeReturning&Infotainment)) return;
    noteNative(Infotainment);
    const int r=askInfo(resources)&255; const bool got=wait(infoOurs,300);
    if(got || r) { returnNative(Infotainment); retryNative(); }
    else { clearNative(Infotainment); infoOurs=0; }
    busy=!got;
    ihu_log(L"[talk] a call; asked for the second output: %d, %s",r,got ? L"it would be ours" : L"refused, the car is busy with a call");
}
// The outputs that are not the main one, each number once
static int another() {
    static const int types[]={3,1,2,5};
    int found[4],n=0; DWORD ids[5]={device(4)};
    for(int t:types) { const DWORD d=device(t); bool is=d!=~0u; for(int i=0;i<=n;i++) is&=ids[i]!=d; if(is) { found[n++]=t; ids[n]=d; } }
    if(!n) return 0;
    const int t=found[area->calls++%n];
    ihu_log(L"[talk] the call goes to output type %d, one of %d",t,n);
    return t;
}
// The outputs by the names the radio's own CarPlay looks for: the voice of a call has one of its own.
static unsigned named(const wchar_t *what) {
    struct Caps { WORD maker,product; DWORD version; wchar_t name[32]; DWORD formats; WORD channels,reserved; DWORD support; };
    static unsigned (*count)(); static int (*about)(unsigned,Caps*,unsigned); static bool told;
    Caps c;
    if(!count && (!take(count,core,L"waveOutGetNumDevs") || !take(about,core,L"waveOutGetDevCaps"))) { count=0; return ~0u; }
    unsigned found=~0u; const unsigned n=count();
    for(unsigned i=0;i<n && i<16;i++) {
        c=Caps{};
        if(about(i,&c,84)) continue;
        c.name[31]=0;
        if(!told) ihu_log(L"[sound] output %u: %s, formats %x, channels %u",i,c.name,c.formats,c.channels);
        unsigned k=0; while(what[k] && c.name[k]==what[k]) k++;
        if(what[k]==c.name[k]) found=i;
    }
    told=true;
    return found;
}
// The stream can send silence for minutes. Keep a little silence before the
// first word, but never discard an unread voiced frame to make room for it.
static bool bufferedDirections(bool trim=false) {
    Sound &s=area->sound[1]; Sound::View v;
    if(!s.view(v) || !v.channels || v.channels>2 || !v.rate) return false;
    unsigned out=s.startAt(v,__atomic_load_n(&s.out,__ATOMIC_ACQUIRE));
    const unsigned have=__atomic_load_n(&s.in,__ATOMIC_ACQUIRE)-out;
    if(have>Sound::Size || !s.still(v)) return false;
    const unsigned frames=have/v.channels;
    unsigned quiet=0;
    for(;quiet<frames;quiet++) {
        const unsigned at=out+quiet*v.channels;
        if(audible(s.data[at%Sound::Size]) || (v.channels==2 && audible(s.data[(at+1)%Sound::Size]))) break;
    }
    if(!s.still(v)) return false;
    const bool heard=quiet<frames;
    if(heard) noteVoice();
    if(trim) {
        const bool ended=!__atomic_load_n(&s.on,__ATOMIC_ACQUIRE);
        // During a handoff the remaining part of a recent phrase can be very
        // quiet. Preserve it even when it no longer crosses the speech threshold.
        const unsigned keep=!heard && voiceHeard(PromptTail) ? frames : ended && !heard ? 0 : v.rate/10;
        if(quiet>keep) out+=(quiet-keep)*v.channels;
        s.accept(v,out);
    }
    return heard;
}
static bool keepLead() { return bufferedDirections(true); }
// Once playback has started, finish even quiet trailing frames of an ended
// stream before returning the output to the car.
static bool promptPending() {
    return bufferedDirections() || (!__atomic_load_n(&area->sound[1].on,__ATOMIC_ACQUIRE) && waiting(1));
}
// While the radio is still deciding, preserve headroom for the following
// packets. Hand the prompt back to the media mixer before the ring fills.
static bool directionsUnderPressure() {
    Sound &s=area->sound[1]; Sound::View v;
    if(!s.view(v)) return false;
    const unsigned out=s.startAt(v,__atomic_load_n(&s.out,__ATOMIC_ACQUIRE));
    return s.still(v) && __atomic_load_n(&s.in,__ATOMIC_ACQUIRE)-out>=Sound::Size*3/4;
}
static unsigned noticeFails;
// The radio's CarPlay speaks on RG Output2 and asks for a plain notice. Feed it from
// its own thread, with its own buffers and clock: neither its reply nor a slow output
// may hold up the media output. Only one of this and the mixer consumes stream 101.
static struct Notice {
    alignas(64) short samples[Buffers][Frames*2];
    Header header[Buffers];
    HANDLE out;
    unsigned device,rate,prepared,written,began,last;
    bool active,attempted,retrySoon;
    // The phone can restart either audio stream many times in one session.
    // A restarted receiver can reuse the same session number.
    unsigned run,session;
    bool allowed() {
        const unsigned r=area->status.run,s=area->status.session;
        if(run!=r || session!=s) {
            if(!close()) return false;
            run=r; session=s; noticeFails=0; retrySoon=false;
        }
        return !blocked() && noticeFails<2;
    }
    bool close(bool drain=false) {
        bool closed=true;
        if(out) {
            if(drain && attempted && !sessionGone() && !drainOutput(header,prepared) && !sessionGone()) {
                ihu_log(L"[voice] timed out waiting for the last output buffers"); closed=false;
            }
            closed=closeOutput(out,header,prepared,attempted) && closed;
            out=0; prepared=0; attempted=false;
        }
        if(active) {
            lent::stop(); active=false;
            ihu_log(L"[voice] over after %u parts",written);
        }
        return closed;
    }
    bool open() {
        if(blocked()) return false;
        static const DWORD tries[]={44100,48000};
        prepared=0;
        for(auto hz:tries) {
            const Format f={1,2,hz,hz*4,4,16,0};
            HANDLE h=0;
            const int e=wOpen(&h,device,&f,0,0,0);
            ihu_log(L"[voice] directions on output %u at %u Hz: %d (0 is good)",device,hz,e);
            if(!e) { out=h; rate=hz; break; }
        }
        if(!out) return false;
        prepared=prepareOutput(out,header,samples,Frames*4);
        attempted=false;
        if(prepared!=Buffers) {
            closeOutput(out,header,prepared,false);
            out=0; prepared=0;
            return false;
        }
        last=GetTickCount();
        return true;
    }
    bool fail() { retrySoon=false; close(); ++noticeFails; return false; }
    bool temporaryFallback() { retrySoon=true; close(); return false; }
    bool play(unsigned mainDevice,bool overMedia=false) {
        if(blocked()) { close(); return false; }
        if(sessionGone()) { close(); return true; }
        if(overMedia && !navSplit.running()) return true;
        scanVoice();
        if(!active) {
            retrySoon=false;
            const bool queued=keepLead();
            if(!queued && !promptWanted(overMedia)) return true;
            if(!lent::ready()) return fail();
            const unsigned waitingSince=GetTickCount();
            while(!lent::available()) {
                if(sessionGone() || (overMedia && !navSplit.running())) return true;
                if(directionsUnderPressure() || GetTickCount()-waitingSince>=250) {
                    ihu_log(L"[voice] the previous audio loan is still returning; this prompt stays buffered for the media output");
                    return temporaryFallback();
                }
                scanVoice(); Sleep(5);
            }
            device=named(L"RG Output2");
            if(device==~0u || (mainDevice!=~0u && device==mainDevice)) return fail();
            if(sessionGone() || (overMedia && !navSplit.running())) return true;
            if(!lent::request(lent::Notice)) return fail();
            began=GetTickCount(); written=0; active=true;
        }
        if(!out) {
            const lent::Reply reply=lent::poll();
            if(reply==lent::Pending && GetTickCount()-lent::asked<500) {
                if(directionsUnderPressure()) { ihu_log(L"[voice] the directions buffer is filling while the radio answers"); return temporaryFallback(); }
                return true;
            }
            if(reply!=lent::Granted || !open()) return fail();
        }
        // End the Notice only after its hangover, with no unread audible audio
        // and all submitted headers played. If another sentence arrives while
        // the driver drains, the existing Notice and output can be reused.
        if(GetTickCount()-began>=PromptTail && !promptWanted(overMedia) && !promptPending()) {
            if(!drainOutput(header,prepared)) { if(sessionGone()) { close(); return true; } return fail(); }
            scanVoice();
            if(!promptWanted(overMedia) && !promptPending()) { if(written) noticeFails=0; return close(); }
        }
        for(unsigned n=0;n<Buffers;n++) {
            const unsigned i=written%Buffers;
            Header &h=header[i];
            volatile DWORD *flags=&h.flags;
            if(!(*flags&Done)) {
                if(GetTickCount()-last>250) { ihu_log(L"[voice] the output has stopped taking anything"); return fail(); }
                break;
            }
            if(sessionGone()) { close(); return true; }
            if(overMedia && !navSplit.running()) return true;
            fill(samples[i],rate,DirectionsOnly);
            if(sessionGone()) { close(); return true; }
            // A normal handoff still submits the buffer just consumed by this owner.
            *flags&=~(DWORD)Done;
            attempted=true;
            const int e=wWrite(out,&h,sizeof(Header));
            if(e) { ihu_log(L"[voice] writing: %d",e); return fail(); }
            ++written; last=GetTickCount();
        }
        return true;
    }
} notice;
// On the car's main output, or on the one for spoken directions over the radio. False: it does not work.
static bool playOn(int type) {
    if(blocked()) return false;
    if(sessionGone()) return true;
    alignas(64) static short samples[Buffers][Frames*2]; static Header header[Buffers];
    static const DWORD tries[]={48000,44100};
    HANDLE out=0; int e=0; unsigned k=0,written=0,asked=GetTickCount(),idle=asked; bool good=true;
    const bool main=type==4,call=apart();
    if(main) noteNative(Entertainment);
    const DWORD d=device(type);
    for(;k<2;k++) { const Format f={1,2,tries[k],tries[k]*4,4,16,0}; e=wOpen(&out,d,&f,0,0,0); ihu_log(L"[sound] output %d at %u Hz: %d (0 is good)",(int)d,tries[k],e); if(!e) break; }
    if(e) return false;
    const unsigned prepared=prepareOutput(out,header,samples,Frames*4);
    if(prepared!=Buffers) { closeOutput(out,header,prepared,false); return false; }
    bool attempted=false;
    if(main) mute(media,0);
    for(unsigned i=0;;i=(i+1)%Buffers) {
        volatile DWORD *flags=&header[i].flags;
        const unsigned t=GetTickCount();
        while(!(*flags&Done) && !sessionGone() && (call ? apart() : main ? ours : infoOurs)) { if(GetTickCount()-t>3000) { ihu_log(L"[sound] the output has stopped taking anything"); good=false; goto done; } Sleep(3); }
        if(sessionGone()) break;
        look(); check();
        if(sessionGone()) break;
        if(call) { if(!apart()) break; }
        else if(main) {
            if(apart() || lendable()) break;
            if(!ours) break;                              // asking now would take it back from whoever has just got it
            if(wanted && GetTickCount()-asked>1000) { ask(resources); asked=GetTickCount(); if(!ours) break; }
        } else {
            if(ours || !infoOurs || wanted) break;
            if(waiting(1)) idle=GetTickCount();
            if(GetTickCount()-idle>1500) break;
        }
        if(sessionGone()) break;
        fill(samples[i],tries[k],Both);
        if(sessionGone()) break;
        *flags&=~(DWORD)Done;
        attempted=true;
        if((e=wWrite(out,&header[i],sizeof(Header)))) { ihu_log(L"[sound] writing: %d",e); good=false; break; }
        ++written;
    }
done:
    if(good && attempted && !sessionGone() && (call ? apart() : main ? ours : infoOurs) && !drainOutput(header,prepared) && !sessionGone()) good=false;
    const bool closed=closeOutput(out,header,prepared,attempted);
    notice.close();
    if(main && sessionGone()) { returnNative(Entertainment); retryNative(); }
    if(!closed) return false;
    ihu_log(L"[sound] output closed after %u ms",written*10);
    return good;
}
// A call, the assistant or a short sound, while the radio holds its own back (lent.h)
static unsigned silent=20000;
// Until the car's Bluetooth has let go of the phone it may keep the output for voices. The answer can be missed: then it is not waited for longer
enum : unsigned { LetGoMost=2500 };
static bool letGo() { const unsigned l=area->letting; return !l || (int)(GetTickCount()-l)>=(int)LetGoMost; }
// The radio gives the sound to an app of the kind that it opens (92), and to the radio when it reads its tiles anew. After a choice of CarPlay
// that is our own window, and nobody has chosen another source (logi39: the music stopped 3 to 9 seconds after the window had come back).
// 1: it is asked back, -1: not known yet, 0: the driver has chosen. at: when the source changed
enum : int { AppSource=0x92, Reopened=30000, Reloaded=3000, Near=1200, Most=3 };
// Signed: a time that is never 0 may lie a millisecond ahead
static int since(unsigned now,unsigned then) { return (int)(now-then); }
static int notChosen(unsigned now,unsigned at) {
    static unsigned of; static int count;
    const unsigned o=area->opened,r=area->reloaded,m=area->moved;
    if(!o || since(now,o)>Reopened) return 0;
    if(o!=of) { of=o; count=0; }
    if(count>=Most) return 0;
    bool ours_=r && since(at,r)>-100 && since(at,r)<Reloaded;
    if(!ours_ && (area->source&255)!=AppSource) return 0;
    if(!ours_ && m) { const int d=since(m,at); ours_=d<Near && d>-Near; }
    if(!ours_) return since(now,at)<Near ? -1 : 0;
    ++count;
    return 1;
}
static void askBack() { ihu_log(L"[lent] the radio has given the sound to source %x by itself: it is asked back",area->source&255); __atomic_store_n(&area->regain,area->regain+1,__ATOMIC_RELEASE); }
// Music on the output for media, as the radio's own CarPlay plays it: DiPOAdapter.dll takes "Compress Audio Output" for music and "RG Output",
// the one for directions, for short sounds only. The radio is asked for nothing but CarPlay as its source (route.h).
// RouteMedia mixes directions into the media output. RouteNav uses the original-car
// Notice and RouteVoice uses the HMI guidance source while music plays there.
// Without the media output, the route also selects the fallback short-sound or voice output.
// mediaBad: the output for media took nothing although CarPlay was the source
enum : unsigned { SourceMost=2000 };
static bool mediaBad;
static bool carPlays() { return (area->source&255)==0x5d; }
static bool mediaReady(unsigned turn) {
    // routed is not known at the first music: the radio's source is read some milliseconds after the phone starts.
    // Wait for CarPlay within SourceMost instead of giving the music to the short-sound output too early.
    if(mediaBad) return false;
    for(const unsigned t=GetTickCount();!carPlays();Sleep(20)) {
        look();
        if(sessionGone() || since(GetTickCount(),t)>(int)SourceMost || turnSeen!=turn || !area->sound[0].on) return false;
        // The source is known and the radio is not ours to ask (the driver chose another one, or it refused): fall back now.
        if(__atomic_load_n(&area->routeKnown,__ATOMIC_ACQUIRE) && !__atomic_load_n(&area->routed,__ATOMIC_ACQUIRE)) return false;
    }
    return true;
}
static bool playLent() {
    if(blocked()) return false;
    if(sessionGone()) return true;
    alignas(64) static short samples[Buffers][Frames*2]; static short mixed[Frames*2]; static Header header[Buffers];
    Sound &s=area->sound[0];
    const unsigned turn=turnSeen,kind=s.call ? lent::Phone : s.kind==2 ? lent::Speech : lent::Other;
    lendNew=false;
    while(s.call && s.on && turnSeen==turn && !letGo() && !sessionGone()) { Sleep(20); look(); }
    if(sessionGone()) return true;
    if(s.kind==1) {
        const unsigned now=GetTickCount(),from=area->source&255;
        if(from && from!=0x5d && area->opened && since(now,area->opened)<Reopened && (from==AppSource || (area->reloaded && since(now,area->reloaded)<2*Reloaded))) askBack();
    }
    const unsigned output=named(L"Compress Audio Output");
    bool media=s.kind==1 && output!=~0u && mediaReady(turn);        // false: the radio has to be asked for its sound
    if(sessionGone() || turnSeen!=turn || (s.kind==1 && !s.on)) return true;      // it is over, or the next one has come, while we waited
    bool lent_=false;
    if(!media) { if(!lent::start(kind)) return false; lent_=true; }
    const unsigned second=media || s.call ? named(L"RG Output") : output,began=GetTickCount();
    const int selected=selectedRoute();
    unsigned d=media ? output : named(s.call || selected==RouteVoice ? L"Voice Output" : L"RG Output"),heard=lent::answers,source=area->source;
    if(d==~0u) d=device(4);
    if(s.kind==1) ihu_log(L"[lent] music goes to the output for %s",media ? L"media" : selected==RouteVoice ? L"the assistant" : L"short sounds");
    bool stuck=false,arrived=(source&255)==0x5d;          // the radio's source is CarPlay
    unsigned changed=0,backAt=0;                          // when it went to another one; when it was asked back
    const Format tries[]={{1,(WORD)s.channels,s.rate,s.rate*s.channels*2,(WORD)(s.channels*2),16,0},{1,2,48000,192000,4,16,0},{1,2,44100,176400,4,16,0}};
    HANDLE out=0; unsigned k=0,written=0; int e=1; bool good=true; unsigned c,rate,in,came,ended;
next:
    for(;k<3;k++) {
        if(sessionGone()) { if(lent_) lent::stop(); return true; }
        e=wOpen(&out,d,&tries[k],0,0,0);
        for(int n=0;e==4 && (s.call || media) && n<10 && turnSeen==turn && s.on && !sessionGone();n++) { Sleep(100); if(sessionGone()) break; e=wOpen(&out,d,&tries[k],0,0,0); look(); }
        ihu_log(L"[lent] output %d at %u Hz, %u channels: %d (0 is good)",(int)d,tries[k].rate,tries[k].channels,e); if(!e) break;
    }
    if(e) {
        if(second!=~0u && d!=second) {
            if(media) {
                navSplit.stop();
                if(!notice.close()) return false;
                media=false; mediaBad=true;
                if(!lent::start(kind)) return false;
                lent_=true;
            }
            d=second; k=0; goto next;
        }
        if(lent_) lent::stop();
        return false;
    }
    if(media) {
        if(!notice.close()) { closeOutput(out,header,0,false); return false; }
        if(selectedRoute()!=RouteMedia) navSplit.start(turn);
    }
    c=tries[k].channels; rate=tries[k].rate;
    const unsigned part=s.call ? rate/100 : (unsigned)Frames; // short ones for a call: nobody likes to be answered late
    stuck=false; written=0;
    const unsigned prepared=prepareOutput(out,header,samples,part*c*2);
    good=prepared==Buffers;
    bool attempted=false;
    callNew=false;                                        // the radio has been asked already
    in=s.in; came=GetTickCount(); ended=0;
    bool lost=false;
    for(unsigned i=0;good;i=(i+1)%Buffers) {
        volatile DWORD *flags=&header[i].flags;
        const unsigned t=GetTickCount();
        // The output for media may stand still while the radio has another source: that is no fault of it, and decided below
        while(!(*flags&Done) && good && !sessionGone() && !(media && !carPlays())) { if(GetTickCount()-t>1000) { ihu_log(L"[lent] the output has stopped taking anything"); good=false; stuck=true; } else Sleep(3); }
        if(!good || sessionGone()) break;
        look();
        if(turnSeen!=turn) break;                         // the next one asks for itself
        const unsigned now=GetTickCount();
        if(in!=s.in) { in=s.in; came=now; }
        const int routeNow=selectedRoute();
        const bool mixDirections=media && routeNow==RouteMedia;
        if(media) {
            if(mixDirections) navSplit.requestMixed();
            else if(s.on) {
                const bool talking=promptWanted(true);
                if(navSplit.get()==NavSplit::Mixed && !talking) navSplit.start(turn);
                else navSplit.retry(now,talking,routeNow);
            }
        }
        // Pausing music must not close its output underneath a mixed prompt.
        // While the independent worker is handing over, only it may inspect PCM.
        const bool playingDirections=mixDirections && (!s.on || now-came>silent) &&
            (navSplit.split() || promptWanted(true) || promptPending());
        if(!s.on) {
            if(!ended) ended=now|1;
            if((waiting(0)<2 || (int)(now-ended)>1000) && !playingDirections) break;
        } else ended=0;
        // The driver has chosen something else, the radio for example. The first second may still be our own doing.
        if(s.kind==1 && area->source!=source) {
            const unsigned asked=__atomic_load_n(&area->asked,__ATOMIC_ACQUIRE);
            if((area->source&255)==0x5d) { source=area->source; arrived=true; changed=backAt=0; ihu_log(L"[lent] the car's source is CarPlay now"); }
            else if(!source || (!arrived && (now-began<1000 || (asked && now-asked<4500)))) source=area->source;
            else if(!changed) changed=now|1;
            if(changed && area->source!=source) { const int n=notChosen(now,changed); if(n>0) { askBack(); source=area->source; backAt=now|1; changed=0; } else if(!n) lost=true; }
        } else changed=0;
        if(backAt && since(now,backAt)>4500 && (area->source&255)!=0x5d) lost=true;
        if(lost) { ihu_log(L"[lent] the car plays another source now"); wanted=false; __atomic_store_n(&area->taken,area->taken+1,__ATOMIC_RELEASE); break; }
        if(heard!=lent::answers) { heard=lent::answers; ihu_log(L"[lent] the radio has something to say"); }
        // The phone sends all the time. Without this the radio would stay quiet when the receiver has gone.
        if(now-came>silent && !playingDirections) { ihu_log(L"[lent] nothing comes from the phone"); wanted=false; break; }
        if(!(*flags&Done)) { Sleep(3); i=(i+Buffers-1)%Buffers; continue; }
        fill(mixed,rate,Both,part);
        for(unsigned n=0;n<part;n++) if(c==2) { samples[i][2*n]=mixed[2*n]; samples[i][2*n+1]=mixed[2*n+1]; } else samples[i][n]=(short)((mixed[2*n]+mixed[2*n+1])/2);
        if(sessionGone()) break;
        *flags&=~(DWORD)Done;
        attempted=true;
        if((e=wWrite(out,&header[i],sizeof(Header)))) { ihu_log(L"[lent] writing: %d",e); good=false; break; }
        ++written;
    }
    // What is still in the buffers is the end of a word.
    if(good && attempted && !sessionGone() && !(media && !carPlays()) && !drainOutput(header,prepared) && !sessionGone()) good=false;
    const bool closed=closeOutput(out,header,prepared,attempted);
    if(media) { navSplit.stop(); notice.close(); }
    if(!closed || blocked()) { if(lent_) lent::stop(); return false; }
    // This output takes nothing: the other one, while the radio still holds back.
    if(stuck && second!=~0u && d!=second && turnSeen==turn && s.on) {
        if(media) { media=false; mediaBad=true; if(!lent::start(kind)) return false; lent_=true; }
        d=second; k=0; out=0; ihu_log(L"[lent] the other output is tried"); goto next;
    }
    if(lent_) lent::stop();
    ihu_log(L"[lent] over after %u parts, the car's sound is %s",written,ours ? L"ours" : L"another's");
    return good;
}
// CarPlay can remain the selected audio source while the music stream is
// paused or absent. Play its directions on that same media device in RouteMedia.
// If the radio is playing another source or the output fails, directions()
// still has the existing short-sound path available.
static bool mediaPromptReady() {
    return selectedRoute()==RouteMedia && carPlays() && !mediaBad && !sessionGone() && !blocked() && !wanted && !ours;
}
static bool playMediaPrompt() {
    if(!mediaPromptReady()) return false;
    if(!keepLead() && !promptWanted(true)) return true;
    const unsigned d=named(L"Compress Audio Output");
    if(d==~0u) return false;
    alignas(64) static short samples[Buffers][Frames*2]; static Header header[Buffers];
    const unsigned rates[]={48000,44100};
    HANDLE out=0; unsigned rate=0;
    for(unsigned hz:rates) {
        const Format f={1,2,hz,hz*4,4,16,0};
        HANDLE h=0;
        const int e=wOpen(&h,d,&f,0,0,0);
        ihu_log(L"[sound] directions on the media output %u at %u Hz: %d (0 is good)",d,hz,e);
        if(!e) { out=h; rate=hz; break; }
    }
    if(!out) return false;
    const unsigned prepared=prepareOutput(out,header,samples,Frames*4);
    bool good=prepared==Buffers,attempted=false,rendered=false;
    // An idle media device can open successfully yet take no buffers. Check
    // that it takes a silent one before consuming any of the first word.
    if(good && mediaPromptReady()) {
        memset(samples[0],0,sizeof samples[0]); header[0].flags&=~(DWORD)Done;
        attempted=true;
        const int e=wWrite(out,&header[0],sizeof(Header));
        if(e) { ihu_log(L"[sound] the media output did not take its first buffer: %d",e); good=false; }
    }
    for(unsigned i=0;good;i=(i+1)%Buffers) {
        volatile DWORD *flags=&header[i].flags;
        const unsigned began=GetTickCount();
        while(!(*flags&Done) && mediaPromptReady()) {
            if(GetTickCount()-began>=250) { ihu_log(L"[sound] the media output stopped taking directions"); good=false; break; }
            Sleep(3);
        }
        if(!good || !mediaPromptReady()) break;
        look();
        if(!mediaPromptReady() || (!promptWanted(true) && !promptPending())) break;
        fill(samples[i],rate,DirectionsOnly);
        if(sessionGone()) break;
        *flags&=~(DWORD)Done;
        attempted=rendered=true;
        const int e=wWrite(out,&header[i],sizeof(Header));
        if(e) { ihu_log(L"[sound] writing directions to media: %d",e); good=false; break; }
    }
    if(good && rendered && !sessionGone() && carPlays() && !drainOutput(header,prepared) && !sessionGone()) good=false;
    return closeOutput(out,header,prepared,attempted) && good;
}
// True: the directions stream is taken care of. Idle trimming preserves any words.
static bool directions() {
    if(navSplit.split()) return true;   // the directions worker owns the stream then
    if(playMediaPrompt() || wanted || ours) return true;
    if(!notice.allowed() || !lent::ready()) return false;
    for(;;) {
        if(!notice.play(~0u)) return false;
        if(!notice.active) break;
        Sleep(3); look();
    }
    return true;
}
// The car's own source for spoken directions, as the radio's Android Auto asks for it (upstream guide.c): source 21
// (guidance) for application 38 (Android Auto), asked through IPILib's HMI manager. The native CarPlay asks under its
// own application id (0x23); doing that here and giving the source back left the radio's CarPlay sound foreign (the
// music stayed silent, issue 28 / 1.0.22). Asking as the other application keeps CarPlay's own media ownership out
// of it.
//
// 1.0.32 asked with GetSoundOutStatusWithMute alone: the call returned 0, the samples went to RG Output, and the car
// never said that the source was ours - the prompt stayed silent and the car's assistant / volume channel stayed in
// view. The HMI manager answers an IPI_ExternalInterface with an IPI_HMIReplyEventReceiver hung on it, as the radio's
// own CarPlay and the old guide (out/old-guide-1.0.22.h) do it. So the end is made here, before lent::library() makes
// its own: the source is asked for, awaited for Most ms (an event "source 21, state 0" means ours), and given back
// afterwards. A refusal or silence keeps the prompt in our mix and saves asking again for RefusedFor ms.
namespace navsource {
enum : unsigned { AppGuidance=38, KindGuidance=21, RefusedFor=NavRetry, Most=800 };
typedef void *(*instance_fn)();
typedef void *(*ctor_int_fn)(void*,int);
typedef void *(*ctor_ints_fn)(void*,int,int);
typedef void (*method_fn)(void*);
typedef void (*attach_fn)(void*,void*);
typedef int (*query_fn)(void*);
typedef int (*with_mute_fn)(long,unsigned char,unsigned short,unsigned short,unsigned char);
typedef int (*status_fn)(long,unsigned char,unsigned short,unsigned short);
static with_mute_fn withMute;
static status_fn status;
static bool looked;
static volatile int held;
enum : int { Holding=1, Returning=2 };
static unsigned returnAt;
static unsigned refused_at;
static volatile int reply_;
static bool cooling() { const unsigned r=__atomic_load_n(&refused_at,__ATOMIC_ACQUIRE); return r && (int)(GetTickCount()-r)<(int)RefusedFor; }
static void heard(unsigned kind,unsigned stat) {
    ihu_log(L"[nav] the car: source %u is %s (%u)",kind,stat ? L"refused" : L"ours",stat);
    if(kind==KindGuidance) __atomic_store_n(&reply_,stat ? 2 : 1,__ATOMIC_RELEASE);
}
static int answer() { return __atomic_load_n(&reply_,__ATOMIC_ACQUIRE); }
static void refused() { __atomic_store_n(&refused_at,GetTickCount()|1u,__ATOMIC_RELEASE); }
#ifdef TEST
static void check() {}
static void start() {}
static void settle(unsigned) {}
static void retry() {}
static bool endpointReady() { return true; }
static void testReset() {
    __atomic_store_n(&refused_at,0u,__ATOMIC_RELEASE);
    __atomic_store_n(&reply_,0,__ATOMIC_RELEASE);
    __atomic_store_n(&held,0,__ATOMIC_RELEASE);
    __atomic_store_n(&area->guidanceBorrowed,0u,__ATOMIC_RELEASE);
    returnAt=0;
}
#else
static unsigned int iface[256], dispatcher[256], receiver[16], receiver_calls[128];
static method_fn loop, event_loop, quit, stop;
static ctor_int_fn event_ctor;
static instance_fn owner;
static query_fn connected;
static void *nav;
static HANDLE rx, dispatch, made;
static volatile int state;                             // 0 not begun, 1 starting, 2 ready, 3 not used, 4 closed
static volatile int hold;                              // the last run ended while the end was being made
static void mark(bool on) {
    const wchar_t *f=boot::in(g_base,L"nav.try");
    if(on) boot::put(f,1); else DeleteFileW(f);
}
static void check() {
    if(!boot::there(boot::in(g_base,L"nav.try"))) return;
    hold=1;
    ihu_log(L"[nav] the last run ended while the car's source for directions was starting: it is left alone this run (choosing an audio channel in the settings tries again)");
}
template<class F> static void take(F &f,HANDLE dll,const wchar_t *name) {
    void *p=dll ? (void*)GetProcAddressW(dll,name) : 0;
    if(!p) ihu_log(L"[nav] missing %s",name);
    memcpy(&f,&p,sizeof p);
}
static HANDLE spawn(const wchar_t *name,DWORD (*fn)(void*),DWORD stack,int priority) {
    HANDLE h=CreateThread(0,stack,fn,0,0,0);
    if(!h) { ihu_log(L"[nav] no thread for %s, error %u",name,GetLastError()); return 0; }
    static BOOL (*setPriority)(HANDLE,int);
    static bool known;
    if(!known) { known=true; take(setPriority,LoadLibraryW(L"coredll.dll"),L"CeSetThreadPriority"); }
    if(setPriority) setPriority(h,priority);
    return h;
}
// The car's answer, on the library's thread: an event with the state at +28 (0: permitted) and the kind at +36.
static void on_sound_out(void *self,const unsigned char *event) {
    (void)self;
    heard((unsigned)event[36]|(unsigned)event[37]<<8,event[28]);
}
static DWORD events(void*) {
    event_ctor(dispatcher,0);
    if(dispatcher[116]) { __atomic_store_n(&state,3,__ATOMIC_RELEASE); SetEvent(made); return 0; }
    SetEvent(made);
    event_loop(dispatcher);
    if(__atomic_load_n(&state,__ATOMIC_ACQUIRE)!=4) __atomic_store_n(&state,3,__ATOMIC_RELEASE);
    return 0;
}
static DWORD receive(void*) {
    loop(iface);
    if(__atomic_load_n(&state,__ATOMIC_ACQUIRE)!=4) __atomic_store_n(&state,3,__ATOMIC_RELEASE);
    return 0;
}
static int begin() {
    HANDLE ipi=LoadLibraryW(L"IPILib.dll"), ne=LoadLibraryW(L"NEventBaseLib.dll");
    if(!ipi || !ne) { ihu_log(L"[nav] the car's library for it is not there"); return 0; }
    ctor_ints_fn ctor; method_fn init, receiver_ctor; attach_fn attach; instance_fn nav_instance; query_fn connect;
    void **receiver_now;
    take(owner,ipi,L"?GetInstance@IPI_ExternalInterface@@KAPAV1@XZ");
    take(ctor,ipi,L"??0IPI_ExternalInterface@@QAA@HH@Z");
    take(init,ipi,L"?Initialize@IPI_ExternalInterface@@UAAXXZ");
    take(receiver_ctor,ipi,L"??0IPI_HMIReplyEventReceiver@@QAA@XZ");
    take(attach,ipi,L"?NotifyEventHandler@IPI_ExternalInterface@@UAAXPAVNEventHandler@@@Z");
    take(loop,ipi,L"?MsgWaitLoop@IPI_ExternalInterface@@MAAXXZ");
    take(quit,ipi,L"?QuitWait@IPI_ExternalInterface@@UAAXXZ");
    take(nav_instance,ipi,L"?GetInstance@IPI_Navi@@CAPAV1@XZ");
    take(connect,ipi,L"?ConnectProc@IPI_Core@@MAA?AW4IPI_RESULT@@XZ");
    take(connected,ipi,L"?IsConnected@IPI_Core@@MAAHXZ");
    take(withMute,ipi,L"?GetSoundOutStatusWithMute@IPI_HMIManager@@SA?AW4IPI_RESULT@@JEGGE@Z");
    take(status,ipi,L"?GetSoundOutStatus@IPI_HMIManager@@SA?AW4IPI_RESULT@@JEGG@Z");
    take(receiver_now,ipi,L"?receiver@IPI_HMIReplyEvent@@0PAVIPI_HMIReplyEventReceiver@@A");
    take(event_ctor,ne,L"??0NEventHandler@@QAA@H@Z");
    take(event_loop,ne,L"?EventWaitLoop@NEventHandler@@QAAXXZ");
    take(stop,ne,L"?Stop@NEventHandler@@QAAXXZ");
    size_t o=(size_t)owner;
    if(!owner || !ctor || !init || !attach || !loop || !quit || !nav_instance || !connect || !connected || !withMute || !status || !receiver_ctor || !receiver_now || !event_ctor || !event_loop || !stop ||
       (size_t)ctor-o!=0x32FE8 || (size_t)init-o!=0x31678 || (size_t)attach-o!=0x316FC || (size_t)loop-o!=0x31AB4 || (size_t)quit-o!=0x31A10 || (size_t)nav_instance-o!=0x62958 ||
       (size_t)connect-o!=0x327F4 || (size_t)connected-o!=0x32854 || (size_t)event_loop-(size_t)event_ctor!=0xED4 || (size_t)event_ctor-(size_t)stop!=0x3B4) {
        ihu_log(L"[nav] the car's library is another than the one that was read (an IHU 3.2's): nothing of it is touched");
        return 0;
    }
    if(owner()) { ihu_log(L"[nav] the program has an end in the car's library already: it is not replaced"); return 0; }
    if(*receiver_now) { ihu_log(L"[nav] somebody in the program hears the HMI manager's answers already: left alone"); return 0; }
    made=CreateEventW(0,1,0,0);
    dispatch=made ? spawn(L"nav events",events,65536,251) : 0;
    if(!dispatch || WaitForSingleObject(made,5000)!=0 || __atomic_load_n(&state,__ATOMIC_ACQUIRE)==3) { ihu_log(L"[nav] the event handler does not start"); return 0; }
    ctor(iface,8192,8192); attach(iface,dispatcher); init(iface);
    if(owner()!=(void*)iface || !iface[33] || iface[32]!=8192) { ihu_log(L"[nav] the end in the car's library is not as it was read: %x %x",iface[32],iface[33]); return 0; }
    if(!(nav=nav_instance())) { ihu_log(L"[nav] no way to the car's programs"); return 0; }
    const int r=connect(nav),is=connected(nav);
    ihu_log(L"[nav] connected to the car's programs: %d, %d",r,is);
    if(is!=1) return 0;
    if(!(rx=spawn(L"nav answers",receive,65536,251))) return 0;
    receiver_ctor(receiver);
    memcpy(receiver_calls,(void*)(size_t)receiver[0],sizeof receiver_calls);
    receiver_calls[2]=(unsigned int)(size_t)on_sound_out;
    receiver[0]=(unsigned int)(size_t)receiver_calls;
    if(*receiver_now!=(void*)receiver) { ihu_log(L"[nav] the HMI manager's answers do not come to us"); return 0; }
    return 1;
}
static DWORD starting(void*) {
    const int ok=begin();
    mark(false);
    if(__atomic_load_n(&state,__ATOMIC_ACQUIRE)==1) __atomic_store_n(&state,ok ? 2 : 3,__ATOMIC_RELEASE);
    ihu_log(L"[nav] the car's own source for directions %s",__atomic_load_n(&state,__ATOMIC_ACQUIRE)==2 ? L"can be asked for" : L"is not used: prompts stay in our sound");
    return 0;
}
static void start() {
    check();
    if(hold) return;
    int none=0;
    if(!__atomic_compare_exchange_n(&state,&none,1,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE)) return;
    mark(true);
    if(!spawn(L"nav start",starting,65536,251)) __atomic_store_n(&state,3,__ATOMIC_RELEASE);
}
static bool starting() { return __atomic_load_n(&state,__ATOMIC_ACQUIRE)==1; }
static void settle(unsigned ms) { for(unsigned i=0;i<ms/25 && starting();i++) Sleep(25); }
static bool endpointReady() {
    if(__atomic_load_n(&state,__ATOMIC_ACQUIRE)!=2) return false;
    return owner && owner()==(void*)iface && nav && connected && connected(nav)==1;
}
// A run that ended while the end was being made is left alone once (hold above); the driver's own choice of an
// audio channel in the settings asks for it again (main.cpp: setRoute -> voice::retryNav).
static void retry() {
    if(!hold) return;
    hold=0;
    mark(false);
    __atomic_store_n(&state,0,__ATOMIC_RELEASE);
    ihu_log(L"[nav] the car's source for directions is tried once more");
    start();
}
#endif
static bool usable() { return withMute && status && endpointReady(); }
static void look() {
    if(looked) return;
    looked=true;
    HANDLE i=LoadLibraryW(L"IPILib.dll");
    void *p=i ? (void*)GetProcAddressW(i,L"?GetSoundOutStatusWithMute@IPI_HMIManager@@SA?AW4IPI_RESULT@@JEGGE@Z") : 0;
    memcpy(&withMute,&p,sizeof p);
    p=i ? (void*)GetProcAddressW(i,L"?GetSoundOutStatus@IPI_HMIManager@@SA?AW4IPI_RESULT@@JEGG@Z") : 0;
    memcpy(&status,&p,sizeof p);
#ifndef TEST
    start();
    settle(4000);
#endif
    ihu_log(L"[nav] the car's source for directions can be asked for: %d",usable() ? 1 : 0);
}
static bool ask() {
    look();
    if(!usable() || stopping()) return false;
    const int state=__atomic_load_n(&held,__ATOMIC_ACQUIRE);
    if(state==Holding) return true;
    if(state==Returning || __atomic_load_n(&area->guidanceBorrowed,__ATOMIC_ACQUIRE) || !lent::available()) return false;
    if(cooling()) { ihu_log(L"[nav] the car has refused the source for directions; it is not asked again for now"); return false; }
    __atomic_store_n(&refused_at,0u,__ATOMIC_RELEASE);
    __atomic_store_n(&reply_,0,__ATOMIC_RELEASE);
    __atomic_store_n(&area->guidanceBorrowed,1u,__ATOMIC_RELEASE);
    const int r=withMute(AppGuidance,1,0,KindGuidance,0);
    ihu_log(L"[nav] asked the car for its source for directions: %d (0 is good)",r);
    if(r) { __atomic_store_n(&area->guidanceBorrowed,0u,__ATOMIC_RELEASE); refused(); return false; }
    __atomic_store_n(&held,Holding,__ATOMIC_RELEASE);
    return true;
}
static bool returnSource() {
    const int r=status ? status(AppGuidance,0,0,KindGuidance) : -1;
    ihu_log(L"[nav] the source for directions is given back: %d (0 is good)",r);
    if(r) { returnAt=GetTickCount()+500; return false; }
    __atomic_store_n(&area->guidanceBorrowed,0u,__ATOMIC_RELEASE);
    __atomic_store_n(&held,0,__ATOMIC_RELEASE);
    returnAt=0;
    return true;
}
static void give() {
    if(__atomic_load_n(&held,__ATOMIC_ACQUIRE)!=Holding) return;
    __atomic_store_n(&held,Returning,__ATOMIC_RELEASE);
    returnSource();
}
// The worker also runs after media stops. A refusal or a previous host process
// dying while it held source 21 must not be reported as a completed release.
static void reap() {
    if(!__atomic_load_n(&held,__ATOMIC_ACQUIRE) && __atomic_load_n(&area->guidanceBorrowed,__ATOMIC_ACQUIRE))
        __atomic_store_n(&held,Returning,__ATOMIC_RELEASE);
    if(__atomic_load_n(&held,__ATOMIC_ACQUIRE)!=Returning || (returnAt && (int)(GetTickCount()-returnAt)<0)) return;
    look();
    returnSource();
}
}
// Directions on the radio's own output for them ("RG Output", the one for short sounds and directions) while our
// music plays on the media output ("Compress Audio Output"): the radio's own navigation source and volume stay in
// charge. The source is asked for only while a prompt is playing and given back afterwards; the media source
// (CarPlay) is never asked for or released here, so the music cannot be left foreign. 16 kHz mono is the format the
// radio's navigation channel is known to play (1.0.22 and upstream). If anything is refused, the directions stay in
// our mix; no Notice and no software gain are used on this output.
static bool playNavOverMedia(unsigned turn) {
    if(blocked() || sessionGone()) return false;
    if(!navSplit.running()) return true;
    alignas(64) static short samples[Buffers][Frames]; static Header header[Buffers]; static int mix[Frames*2];
    const unsigned d=named(L"RG Output");
    if(d==~0u) return false;
    const Format f={1,1,16000,32000,2,16,0};
    HANDLE out=0; int e=1,written=0; const unsigned began=GetTickCount(); bool good=true;
    e=wOpen(&out,d,&f,0,0,0);
    ihu_log(L"[nav] directions on output %u at 16000 Hz, 1 channel: %d (0 is good)",d,e);
    if(e) return false;
    if(!navsource::ask()) { closeOutput(out,header,0,false); ihu_log(L"[nav] the radio's source for directions was not given; they stay in our sound"); return false; }
    struct Hold { ~Hold() { navsource::give(); } } hold;
    // The source is ours only when the HMI manager says so (source 21, state 0). Without that word RG Output stays
    // silent; then the prompt goes back into our mix.
    const unsigned asked=GetTickCount(); int r=0; bool pressure=false;
    while(navSplit.running() && !sessionGone() && !(r=navsource::answer()) && (int)(GetTickCount()-asked)<(int)navsource::Most && __atomic_load_n(&turnSeen,__ATOMIC_ACQUIRE)==turn) {
        scanVoice();
        if(directionsUnderPressure()) { pressure=true; break; }
        Sleep(10);
    }
    if(!navSplit.running() || sessionGone() || __atomic_load_n(&turnSeen,__ATOMIC_ACQUIRE)!=turn || area->sound[0].kind!=1 || !area->sound[0].on) return closeOutput(out,header,0,false);
    if(r!=1) {
        ihu_log(L"[nav] the car's source for directions: %s; this prompt stays in our sound",pressure ? L"directions buffer filling" : r==2 ? L"refused" : L"no answer in 800 ms");
        if(!pressure) navsource::refused();
        closeOutput(out,header,0,false);
        return false;
    }
    ihu_log(L"[nav] the car's source for directions is ours after %u ms: the prompt is played there",(unsigned)(GetTickCount()-asked));
    unsigned prepared=0;
    for(unsigned i=0;i<Buffers;i++) { header[i]=Header{}; header[i].data=(char*)samples[i]; header[i].length=Frames*2; if((e=wPrepare(out,&header[i],sizeof(Header)))) { ihu_log(L"[nav] buffer: %d",e); good=false; break; } header[i].flags|=Done; ++prepared; }
    if(prepared!=Buffers) { closeOutput(out,header,prepared,false); return false; }
    bool attempted=false;
    for(unsigned i=0;good;i=(i+1)%Buffers) {
        volatile DWORD *flags=&header[i].flags;
        const unsigned t=GetTickCount();
        while(!(*flags&Done) && good && navSplit.running() && !sessionGone()) { if(GetTickCount()-t>1000) { ihu_log(L"[nav] the output has stopped taking anything"); good=false; } else Sleep(3); }
        if(!good) break;
        if(!navSplit.running() || sessionGone() || __atomic_load_n(&turnSeen,__ATOMIC_ACQUIRE)!=turn || area->sound[0].kind!=1 || !area->sound[0].on) break;
        scanVoice();
        if(GetTickCount()-began>=PromptTail && !promptWanted(true) && !promptPending()) {
            if(!drainOutput(header,prepared)) { if(!sessionGone()) good=false; break; }
            scanVoice();
            if(!promptWanted(true) && !promptPending()) break;
        }
        memset(mix,0,sizeof mix);
        add(1,mix,16000,256,256,Frames);
        for(unsigned n=0;n<Frames;n++) { const int v=(mix[2*n]+mix[2*n+1])/2; samples[i][n]=(short)(v>32767 ? 32767 : v<-32768 ? -32768 : v); }
        if(sessionGone()) break;
        *flags&=~(DWORD)Done;
        attempted=true;
        if((e=wWrite(out,&header[i],sizeof(Header)))) { ihu_log(L"[nav] writing: %d",e); good=false; break; }
        ++written;
    }
    if(good && attempted && !sessionGone() && !drainOutput(header,prepared) && !sessionGone()) good=false;
    const bool closed=closeOutput(out,header,prepared,attempted);
    if(!closed) return false;
    ihu_log(L"[nav] over after %u parts",written);
    return good;
}
// The directions worker: while our music is on the media output it owns the radio's output for directions.
static DWORD navWorker(void*) {
    while(!core) Sleep(200);
    for(;;) {
        Sleep(20);
        navsource::reap();
        if(stopping()) continue;
        if(!navSplit.claim()) continue;
        const int r=selectedRoute();
        // The setting can change after the mixer published an opportunity to
        // split. Hand it straight back without trimming PCM or requesting sound.
        if(r==RouteMedia) {
            navSplit.requestMixed(); navSplit.complete(true);
            continue;
        }
        bool split=!blocked(),transient=false;
        if(split && navSplit.running()) {
            scanVoice();
            const bool queued=keepLead();
            if((queued || promptWanted(true)) && r==RouteNav) {
                notice.retrySoon=false;
                split=notice.allowed();
                // The Notice owns its buffers until it finishes its own
                // hangover and drain. The incoming-voice timer controls ducking,
                // not the lifetime of the car's navigation output.
                while(split && navSplit.running()) {
                    split=notice.play(~0u,true);
                    if(!split || !notice.active) break;
                    Sleep(5);
                }
                transient=!split && notice.retrySoon;
                if(!notice.close(split)) split=false;
            } else if(queued || promptWanted(true)) {
                split=playNavOverMedia(navSplit.turn);
                if(__atomic_load_n(&area->guidanceBorrowed,__ATOMIC_ACQUIRE)) split=false;
            }
        }
        if(!split) ihu_log(L"[nav] the radio's output for directions is not there; they stay in our sound");
        navSplit.complete(split,r,transient);
    }
}
static volatile int again;                                // the driver has pressed a button for the phone: ask anew
// Asks for the main sound. In the car it was given once and then refused for good, after another source had had it or
// from the start (0.8.1, 0.10.0). So a refused one is asked for in other ways: after telling that we have stopped,
// after giving back what we may still be noted for, and after listening anew.
static bool request(unsigned n) {
    static const wchar_t *const ways[]={L"plainly",L"after a stop",L"given back first",L"listened anew"};
    const unsigned way=(n-1)&3;
    if(sessionGone()) return false;
    if(way==1) stopped(resources);
    if(way==2 && give) {
        const int r=give(resources)&255;
        if(r) clearNative(Entertainment);
        else if(__atomic_load_n(&area->nativeBorrowed,__ATOMIC_ACQUIRE)&Entertainment) { returnNative(Entertainment); return false; }
        ihu_log(L"[sound] given back: %d",r); Sleep(200);
    }
    if(way==3 && hearAgain) { const int r=hearAgain(resources,listener)&255; ihu_log(L"[sound] listening anew: %d",r); }
    if(sessionGone()) return false;
    ours=0; back=0;
    const bool previous=(__atomic_load_n(&area->nativeBorrowed,__ATOMIC_ACQUIRE)&Entertainment)!=0;
    noteNative(Entertainment);
    const int r=ask(resources)&255; const bool got=wait(ours,500);
    // A refusal of this request is not a release of a previously accepted
    // asynchronous request for the same resource.
    if(!r && !got && !previous) clearNative(Entertainment);
    ihu_log(L"[sound] asked the car for its sound, time %u, %s: %d, it is %s",n,ways[way],r,got ? L"ours" : L"another's");
    refused=!got;
    return got;
}
static DWORD run(void*) {
    Sleep(1200);
    core=LoadLibraryW(L"coredll.dll");
    const bool can=(take(wOpen,core,L"waveOutOpen")&take(wClose,core,L"waveOutClose")&take(wPrepare,core,L"waveOutPrepareHeader")&take(wUnprepare,core,L"waveOutUnprepareHeader")&take(wWrite,core,L"waveOutWrite")&take(wReset,core,L"waveOutReset")) && findOwner();
    if(!can) { ihu_log(L"[sound] no way to the car's sound"); area->soundError=1; return 0; }
    area->soundError=0;
    if(area->borrowed) lent::ready();                     // it is given back there
    returnNative(Entertainment|Infotainment); retryNative();
    enum : unsigned { FailedRest=10000 };
    unsigned failed=0,failedAt=0,streams=0,asks=0,askedAt=0,pressed=shared::keyActivity();
    __atomic_store_n(&area->soundReady,1u,__ATOMIC_RELEASE);
    for(;;) {
        Sleep(20);
        const unsigned before=turnSeen;
        look();
        if(before!=turnSeen) asks=0;
        if(sessionGone() || blocked()) {
            wanted=false;
            navSplit.stop(); notice.close(); lent::stop();
            returnNative(Entertainment|Infotainment); retryNative();
            drop(0); drop(1);
            level=256; __atomic_store_n(&voiceAt,0u,__ATOMIC_RELEASE);
            continue;
        }
        retryNative();
        if(nativeReturning) continue;
        AudioUse use(shared::AudioGate::Media);
        if(!use.held || sessionGone()) continue;
        // Taken or given back on its own while something short was played is no news for the phone.
        if(lendable() && playLent()) continue;
        if(blocked()) continue;
        check();
        if(back) { back=0; if(ours) { __atomic_store_n(&area->returned,area->returned+1,__ATOMIC_RELEASE); ihu_log(L"[sound] the car's sound is back"); } }
        const unsigned keyActivity=shared::keyActivity();
        if(pressed!=keyActivity) { pressed=keyActivity; again=1; } // of the app or of the receiver (wheel.h)
        if(again) { again=0; asks=0; failed=0; area->soundError=0; if(!wanted && area->sound[0].on) wanted=true; }
        if(failed>5) {
            if(area->soundError!=2) { area->soundError=2; failedAt=GetTickCount(); streams=turnSeen+area->sound[1].turn; ihu_log(L"[sound] the output does not work, it is left for a while"); }
            if(streams==turnSeen+area->sound[1].turn && (int)(GetTickCount()-failedAt)<(int)FailedRest) { drop(0); drop(1); Sleep(500); continue; }
            failed=0; area->soundError=0; streams=0;
        }
        // Every second until each way was tried, then every 2 and every 5, for a minute: the phone plays, and nobody hears it.
        if(wanted && !ours && asks<16 && (!asks || GetTickCount()-askedAt>(asks<4 ? 1000u : asks<8 ? 2000u : 5000u))) { request(++asks); askedAt=GetTickCount(); }
        if(apart()) {
            const int t=another();
            if(!t || !playOn(t)) apartFailed=true;
        } else if(ours && (wanted || waiting(1))) {
            failed=playOn(4) ? 0 : failed+1;
            if(!ours && !sessionGone()) { clearNative(Entertainment); stopped(resources); if(wanted) { wanted=false; __atomic_store_n(&area->taken,area->taken+1,__ATOMIC_RELEASE); ihu_log(L"[sound] another source has the car's sound"); } }
        } else if(!ours && waiting(1) && (wanted || !directions()) && !blocked() && askInfo) {
            if(sessionGone()) continue;
            noteNative(Infotainment);
            const int r=askInfo(resources)&255; const bool got=wait(infoOurs,300);
            ihu_log(L"[sound] asked for the second output: %d, it is %s",r,got ? L"ours" : L"not ours");
            if(got) { failed=playOn(3) ? 0 : failed+1; }
            else { Sleep(200); drop(1); }
            if(r || got) { returnNative(Infotainment); retryNative(); } else clearNative(Infotainment);
        }
        if(blocked()) continue;
        if(!ours) { if(!wanted) drop(0); }
        if(failed) Sleep(500);
    }
}
// ---- the microphone, for as long as the phone wants it: 16 kHz, in a call at the phone's own rate
// What the radio's own CarPlay (dipoadapter.dll) tells the microphone's driver before a call, and takes back after it: 6b the
// way it is used, 2 a conversation; 75 the band, 1 wide; 64 and 65 begin and end taking the loudspeakers' sound out of it.
static int (*message)(HANDLE,unsigned,DWORD,DWORD);
static bool order(unsigned d,unsigned what,unsigned value) {
    volatile DWORD answer=6;
    const int e=message((HANDLE)(size_t)d,what,value,(DWORD)(size_t)&answer);
    ihu_log(L"[mic] the driver is told %x, %u: %d, it says %u",what,value,e,(unsigned)answer);
    return !e;
}
static bool converse(unsigned d,bool on,unsigned rate) {
    const bool marked=__atomic_load_n(&area->micMode,__ATOMIC_ACQUIRE)!=0;
    if(!message || (!on && !marked)) return !marked;
    bool good;
    if(on) {
        __atomic_store_n(&area->micMode,1u,__ATOMIC_RELEASE);
        good=order(d,0x6b,2); good&=order(d,0x75,rate>8000); good&=order(d,0x64,0);
    } else {
        good=order(d,0x65,0); good&=order(d,0x75,0); good&=order(d,0x6b,0);
        if(good) __atomic_store_n(&area->micMode,0u,__ATOMIC_RELEASE);
    }
    return good;
}
static unsigned captureRate(unsigned ticket) {
    const unsigned rate=shared::Microphone::rate(ticket);
    return shared::Microphone::call(ticket) && (rate==8000 || rate==24000) ? rate : 16000;
}
static bool captureActive(unsigned ticket) { return !stopping() && area->mic.active(ticket); }
static void put(unsigned ticket,const short *p,unsigned n,unsigned inputRate) {
    static unsigned previousTicket,previousRate,pos;
    static int before;
    auto &ring=area->mic;
    if(!captureActive(ticket)) return;
    if(previousTicket!=ticket || previousRate!=inputRate) {
        previousTicket=ticket; previousRate=inputRate; pos=0; before=0;
    }
    unsigned in=0,room=ring.writable(ticket,in);
    const unsigned rate=shared::Microphone::rate(ticket),step=(inputRate<<16)/rate;
    for(unsigned i=0;i<n;i++) {
        for(;pos<65536;pos+=step) if(room) {
            ring.data[in++%shared::Microphone::Size]=(short)(before+((p[i]-before)*(int)(pos>>8)>>8));
            --room;
        }
        pos-=65536; before=p[i];
    }
    // A new request can arrive while the driver buffer is being copied. Its
    // capture starts at a separate boundary and never sees these samples.
    if(captureActive(ticket)) ring.commit(ticket,in);
}
static void silence(unsigned ticket,unsigned ms) {
    static const short none[320]={};
    if(ms>200) ms=200;
    const unsigned rate=captureRate(ticket);
    for(unsigned n=ms*rate/1000;n;) { const unsigned k=n<320 ? n : 320; put(ticket,none,k,rate); n-=k; }
}
// The car's microphone is quiet: a voice reaches 700 to 1200 of 32767, and an assistant takes that
// for silence. Raised up to ten times. While the phone speaks it is lowered instead: nothing here
// takes the loudspeakers' sound out of it.
static int top,gain;
static void raise(short *p,unsigned n) {
    int peak=0;
    for(unsigned i=0;i<n;i++) { const int v=p[i]<0 ? -p[i] : p[i]; if(v>peak) peak=v; }
    if(!speaking(300)) { top=peak>top ? peak : top-top/64; if(top<1000) top=1000; }
    const int want=speaking(300) ? 128 : 10000*256/top<256 ? 256 : 10000*256/top;
    for(unsigned i=0;i<n;i++) {
        if(!(i&15)) gain+=(want-gain)/16+(want>gain ? 1 : want<gain ? -1 : 0);
        const int v=p[i]*gain/256;
        p[i]=(short)(v>32767 ? 32767 : v<-32768 ? -32768 : v);
    }
}
static struct {
    int (*open)(HANDLE*,unsigned,const Format*,DWORD,DWORD,DWORD),(*prepare)(HANDLE,Header*,unsigned),(*unprepare)(HANDLE,Header*,unsigned),(*add)(HANDLE,Header*,unsigned),(*start)(HANDLE),(*reset)(HANDLE),(*close)(HANDLE);
} mic;
// Until the phone has heard enough. False: the microphone does not work. In a phone call it is all
// but dead when nobody asks for it (0.6.0), and once it was alive after the second one had been
// asked for (0.5.0). So a dead one is asked for, first as the second, then as the first.
enum { Unasked, Second, First, Again };
static volatile int how;
static bool micBlocked;                                  // only restart of this process can free a failed driver buffer
static bool inputError(const wchar_t *operation,int code) {
    micBlocked=true;
    area->audio.failed();
    ihu_log(L"[mic] %s: %d, capture disabled until the app restarts",operation,code);
    return false;
}
static bool closeInput(HANDLE in,Header *header,unsigned prepared,bool queued) {
    int e;
    if(queued && (e=mic.reset(in))) return inputError(L"waveInReset",e);
    for(unsigned i=0;i<prepared;i++)
        if((e=mic.unprepare(in,&header[i],sizeof(Header)))) return inputError(L"waveInUnprepareHeader",e);
    if((e=mic.close(in))) return inputError(L"waveInClose",e);
    return true;
}
// Native microphone loans have a separate owner from the output loans.
// A failed return remains pending even after the recording buffers close.
static unsigned micReturnAt;
static bool retryMicReturn() {
    const unsigned held=__atomic_load_n(&area->nativeBorrowed,__ATOMIC_ACQUIRE)&(MicrophoneMain|MicrophoneInfo);
    if(!held) { micReturnAt=0; return true; }
    if(!resources || (micReturnAt && (int)(GetTickCount()-micReturnAt)<0)) return false;
    if((held&MicrophoneMain) && giveMic && (giveMic(resources)&255)) { clearNative(MicrophoneMain); micOurs=0; }
    if((held&MicrophoneInfo) && giveMicInfo && (giveMicInfo(resources)&255)) { clearNative(MicrophoneInfo); micInfoOurs=0; }
    const bool done=!(__atomic_load_n(&area->nativeBorrowed,__ATOMIC_ACQUIRE)&(MicrophoneMain|MicrophoneInfo));
    micReturnAt=done ? 0 : GetTickCount()+500;
    return done;
}
static bool hear(unsigned ticket) {
    alignas(64) static short samples[MicBuffers][MicSamples]; static Header header[MicBuffers];
    if(micBlocked || !captureActive(ticket)) return false;
    const bool call=shared::Microphone::call(ticket);
    const unsigned heardAt=captureRate(ticket);
    const Format f={1,1,heardAt,heardAt*2,2,16,0}; const unsigned size=heardAt/50;
    // In a call the radio is asked first (lent.h); until then the phone gets silence.
    while(call && !letGo() && captureActive(ticket)) { Sleep(20); silence(ticket,20); }
    for(unsigned n=0;call && n<50 && lent::have!=lent::Phone && !(lent::looked && !lent::usable) && captureActive(ticket);n++) { Sleep(20); silence(ticket,20); }
    if(!captureActive(ticket)) return true;
    const int way=how;
    const Member want=way==First ? askMic : way!=Unasked ? askMicInfo : 0;
    const unsigned loan=way==First ? MicrophoneMain : MicrophoneInfo;
    if(want) {
        volatile int &mine=way==First ? micOurs : micInfoOurs;
        noteNative(loan);
        const int r=want(resources)&255; const bool got=wait(mine,300);
        if(!r && !got) clearNative(loan);
        ihu_log(L"[mic] nothing is heard; asked for the %s: %d, it is %s",way==First ? L"first" : L"second",r,got ? L"ours" : L"not ours");
    }
    auto release=[&] { if(want) retryMicReturn(); };
    if(!captureActive(ticket)) { release(); return true; }
    const unsigned d=device(0);
    if(call && !converse(d,true,heardAt)) { converse(d,false,0); release(); return false; }
    HANDLE in=0; int e=mic.open(&in,d,&f,0,0,0);
    if(e && captureActive(ticket)) e=mic.open(&in,~0u,&f,0,0,0);
    ihu_log(L"[mic] opened: %d (0 is good)",e);
    if(e) { converse(d,false,0); release(); return false; }
    const unsigned began=GetTickCount(); bool dead=false;
    unsigned sent=0,last=GetTickCount(); int peak=0,out=0; bool good=true;
    top=1000; gain=2560;
    unsigned prepared=0; bool queued=false;
    for(unsigned i=0;i<MicBuffers && captureActive(ticket);i++) {
        header[i]=Header{}; header[i].data=(char*)samples[i]; header[i].length=size*2;
        if((e=mic.prepare(in,&header[i],sizeof(Header)))) { ihu_log(L"[mic] prepare: %d",e); good=false; break; }
        ++prepared; queued=true;                         // even a failed add may have left a driver reference
        if((e=mic.add(in,&header[i],sizeof(Header)))) { ihu_log(L"[mic] add: %d",e); good=false; break; }
    }
    if(good && prepared==MicBuffers && captureActive(ticket) && (e=mic.start(in))) { ihu_log(L"[mic] start: %d",e); good=false; }
    for(unsigned i=0;good && prepared==MicBuffers && captureActive(ticket);) {
        if(!(__atomic_load_n(&header[i].flags,__ATOMIC_ACQUIRE)&Done)) { if(GetTickCount()-last>3000) { ihu_log(L"[mic] nothing comes"); good=false; break; } Sleep(4); continue; }
        if(!captureActive(ticket)) break;
        last=GetTickCount();
        unsigned n=header[i].recorded/2; if(n>size) n=size;
        for(unsigned k=0;k<n;k+=7) { const int v=samples[i][k]<0 ? -samples[i][k] : samples[i][k]; if(v>peak) peak=v; }
        if(call && way<Again && peak<60 && GetTickCount()-began>1500) { dead=true; break; }
        raise(samples[i],n);
        for(unsigned k=0;k<n;k+=7) { const int v=samples[i][k]<0 ? -samples[i][k] : samples[i][k]; if(v>out) out=v; }
        put(ticket,samples[i],n,heardAt); sent+=n;
        if(!captureActive(ticket)) break;
        __atomic_fetch_and(&header[i].flags,~(DWORD)Done,__ATOMIC_ACQ_REL); header[i].recorded=0;
        if(mic.add(in,&header[i],sizeof(Header))) { good=false; break; }
        i=(i+1)%MicBuffers;
    }
    const bool closed=closeInput(in,header,prepared,queued);
    const bool restored=converse(d,false,0);
    ihu_log(L"[mic] closed after %u samples, the loudest %d, raised %d%s",sent,peak,out,dead ? L", dead" : L"");
    release();
    if(closed && restored && dead && captureActive(ticket)) { how=way+1; if(mute) mute(media,0); }
    return good && closed && restored;
}
static DWORD listen(void*) {
    while(!core) Sleep(200);
    const bool can=take(mic.open,core,L"waveInOpen")&take(mic.close,core,L"waveInClose")&take(mic.prepare,core,L"waveInPrepareHeader")&take(mic.unprepare,core,L"waveInUnprepareHeader")&take(mic.add,core,L"waveInAddBuffer")&take(mic.start,core,L"waveInStart")&take(mic.reset,core,L"waveInReset");
    *(void**)&message=(void*)GetProcAddressW(core,L"waveInMessage");
    if(!message) ihu_log(L"[mic] the driver cannot be told of a call");
    unsigned fed=GetTickCount(),bad=0,heardTicket=0;
    for(;;) {
        Sleep(20);
        const bool returned=retryMicReturn();
        // Return a call mode left by an interrupted host or a refused driver
        // command before allowing another capture to use the microphone.
        if(__atomic_load_n(&area->micMode,__ATOMIC_ACQUIRE) && (!resources || !converse(device(0),false,0))) { Sleep(500); continue; }
        const unsigned t=GetTickCount(),turn=__atomic_load_n(&turnSeen,__ATOMIC_ACQUIRE),ticket=area->mic.ticket();
        if(!returned || stopping() || !shared::Microphone::rate(ticket)) { fed=t; continue; }
        if(heardTicket!=ticket) { heardTicket=ticket; how=Unasked; fed=t; }
        // The phone wants something without a break: silence when the microphone is closed.
        silence(ticket,t-fed); fed=t;
        if(!can || micBlocked || !__atomic_load_n(&area->soundReady,__ATOMIC_ACQUIRE) ||
           turn!=__atomic_load_n(&area->sound[0].turn,__ATOMIC_ACQUIRE) || ticket==bad) continue;
        AudioUse use(shared::AudioGate::Capture);
        if(!use.held || !captureActive(ticket)) continue;
        if(!hear(ticket)) bad=ticket;
        fed=GetTickCount();
    }
}
static void retryNav() { navsource::retry(); }
static void begin() {
    navsource::start();
    navsource::settle(4000);                               // the IPI end is made before lent::library() makes its own
    DWORD (*const work[])(void*)={run,listen,navWorker};
    for(auto f:work) {
        HANDLE h=CreateThread(0,0,f,0,0,0);
        auto set=(BOOL(*)(HANDLE,int))GetProcAddressW(LoadLibraryW(L"coredll.dll"),L"CeSetThreadPriority");
        if(h && set) set(h,235);
        if(h) CloseHandle(h); else ihu_log(L"[sound] no thread, error %u",GetLastError());
    }
}
}
