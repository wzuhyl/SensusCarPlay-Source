// src/voice.h against a pretended car: who has the sound, what is played, the microphone.
#include <ihu/ihu.h>
#define TEST
#include "../src/shared.h"
#include "../src/voice.h"
#include <cmath>
#include <functional>
DWORD GetTickCount() { static const auto z=std::chrono::steady_clock::now(); return 1000+(DWORD)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-z).count(); }
int wsprintfW(wchar_t *to,const wchar_t *f,...) { va_list v; va_start(v,f); const int n=vswprintf(to,40,f,v); va_end(v); return n; }
// In short steps: a computer may sleep a third longer than it is told to, and two seconds of sound became 2.7
void Sleep(DWORD ms) { const auto end=std::chrono::steady_clock::now()+std::chrono::milliseconds(ms); while(std::chrono::steady_clock::now()<end) std::this_thread::sleep_for(std::chrono::microseconds(ms>50 ? 2000 : 500)); }
static std::mutex m; static std::wstring said;
void ihu_log(const wchar_t *f,...) { wchar_t b[300]; std::wstring s(f); for(size_t i;(i=s.find(L"%s"))!=s.npos;) s.replace(i,2,L"%ls"); va_list v; va_start(v,f); vswprintf(b,300,s.c_str(),v); va_end(v); std::lock_guard<std::mutex> l(m); said+=b; said+=L'\n'; wprintf(L"%ls\n",b); }
DWORD GetLastError() { return 0; } BOOL CloseHandle(HANDLE) { return 1; }
HANDLE CreateThread(void*,DWORD,DWORD(*f)(void*),void *a,DWORD,DWORD*) { std::thread(f,a).detach(); return (HANDLE)1; }
using namespace voice; static std::atomic<bool> grant{true},grantInfo{true}; static std::atomic<int> asks,stops,infoAsks,opens[8];
static void tell(int n,int a) { ((void(*)(void*,int))((void*const*)listener[0])[n])(0,a); }
static void *it() { return (void*)1; } static unsigned char o_listen(void*,const void *p) { assert(p==listener); return 1; } static int o_prio(void*) { return 0; }
static std::atomic<bool> stuck{false}; static unsigned char o_release(void*) { if(stuck) { stuck=false; grant=true; } return 1; } static unsigned char o_ask(void*) { ++asks; tell(4,grant); return 1; } static unsigned char o_stop(void*) { ++stops; return 1; } static unsigned char o_info(void*) { ++infoAsks; tell(1,grantInfo); return 1; } static unsigned char o_give(void*) { tell(2,0); return 1; }
static std::atomic<int> micAsks,mic2Asks,micLoud{800}; static std::atomic<bool> wake; static unsigned char o_mic2(void*) { ++mic2Asks; if(wake) micLoud=1200; tell(7,1); return 1; } static unsigned char o_micgive2(void*) { tell(8,0); return 1; }
static unsigned char o_mic(void*) { ++micAsks; tell(10,1); return 1; } static unsigned char o_micgive(void*) { tell(11,0); return 1; } static unsigned char o_dev(void*,int t,DWORD *d) { *d=10+t; return 1; } static unsigned char o_mute(void*,int on) { assert(!on); return 1; }
static std::vector<short> heard,navPlayed,mediaPlayed; static std::atomic<int> queued; static std::mutex hm;
static bool captureNav,captureMedia; static unsigned navDiscarded;
static unsigned rateCode(unsigned rate) { return rate==16000?1:rate==24000?2:rate==44100?3:rate==48000?4:9; }
static HANDLE wh(unsigned d,unsigned rate,unsigned ch) { return (HANDLE)((uintptr_t)(1000+(d<10?d:20+d)*100+rateCode(rate)*10+ch)); }
static unsigned hRate(DWORD tag) { switch((tag/10)%10) { case 1: return 16000; case 2: return 24000; case 3: return 44100; default: return 48000; } } static unsigned hCh(DWORD tag) { return tag%10; }
static unsigned hDev(DWORD tag) { const unsigned x=(tag-1000)/100; return x<20 ? x : x-20; }
static std::atomic<int> named_[4],stall{-1},opened_{-1}; static std::atomic<bool> noRG,noMedia; static int p_open(HANDLE *h,unsigned d,const Format *f,DWORD,DWORD,DWORD) { opened_=(int)d; if(d<4) { if((d==1 && noRG) || (d==0 && noMedia)) return 1; ++named_[d]; bool ok; if(d==0 || d==3) ok=f->channels==2 && f->rate==48000; else if(d==2) ok=f->channels==1 && f->rate==24000; else ok=(f->rate==16000 || f->rate==24000) && f->channels==1 || f->rate==48000 && f->channels==2; if(!ok) return 1; *h=wh(d,f->rate,f->channels); return 0; } assert(f->channels==2 && f->bytes==f->rate*4); ++opens[d-10]; if(f->rate!=48000) return 1; *h=wh(d,f->rate,f->channels); return 0; }
static int p_ok(HANDLE,Header*,unsigned) { return 0; } static int p_ok1(HANDLE) { return 0; }
static std::vector<Header*> line[80],held;
static std::atomic<unsigned> outputWrites[80];
static void player() {
    unsigned next[80]={0};
    for(;;) {
        bool played=false;
        {
            // waveOutReset must not return a header while this fake driver is still reading it.
            std::lock_guard<std::mutex> l(hm);
            const unsigned now=GetTickCount();
            for(unsigned d=0;d<80;d++) if(!line[d].empty() && (int)(now-next[d])>=0) {
                Header *h=line[d][0]; line[d].erase(line[d].begin());
                const unsigned rate=hRate(h->reserved),ch=hCh(h->reserved);
                const unsigned ratio=48000/rate;
                const short *p=(const short*)h->data;
                const size_t frames=h->length/2/ch;
                if(captureNav && d==3) navPlayed.insert(navPlayed.end(),p,p+h->length/2);
                if(captureMedia && d==0) mediaPlayed.insert(mediaPlayed.end(),p,p+h->length/2);
                if(ratio>1) for(size_t i=0;i<frames;i++) for(unsigned k=0;k<ratio;k++) { heard.push_back(p[i*ch]); heard.push_back(ch==2 ? p[i*ch+1] : p[i*ch]); }
                else heard.insert(heard.end(),p,p+h->length/2);
                next[d]=now+(h->length*500)/(rate*ch);
                __atomic_fetch_or(&h->flags,Done,__ATOMIC_RELEASE);
                played=true;
            }
        }
        if(!played) Sleep(1);
    }
}
static int p_write(HANDLE hnd,Header *h,unsigned) {
    std::lock_guard<std::mutex> l(hm);
    h->reserved=(DWORD)(uintptr_t)hnd;
    const unsigned d=hDev(h->reserved);
    ++outputWrites[d];
    if(stall>=0 && d==(unsigned)stall) held.push_back(h); else line[d].push_back(h);
    return 0;
}
static int p_reset(HANDLE hnd) {
    std::lock_guard<std::mutex> l(hm);
    const unsigned d=hDev((DWORD)(uintptr_t)hnd);
    auto reset=[&](Header *h) {
        if(captureNav && d==3) {
            const short *p=(const short*)h->data;
            for(unsigned i=0;i<h->length/2;i++) if(p[i]) ++navDiscarded;
        }
        __atomic_fetch_or(&h->flags,Done,__ATOMIC_RELEASE);
    };
    for(Header *h:line[d]) reset(h);
    line[d].clear();
    for(auto i=held.begin();i!=held.end();) {
        if(hDev((*i)->reserved)==d) { reset(*i); i=held.erase(i); }
        else ++i;
    }
    return 0;
}
static std::string orders; static std::atomic<unsigned> micRate_{16000}; static int r_message(HANDLE h,unsigned what,DWORD v,DWORD) { assert(h==(HANDLE)10); char b[20]; snprintf(b,20,"%x:%u ",what,(unsigned)v); std::lock_guard<std::mutex> l(m); orders+=b; return 0; }
static std::vector<Header*> empty_; static int r_open(HANDLE *h,unsigned d,const Format *f,DWORD,DWORD,DWORD) { assert(d==10 && f->rate==(area->sound[0].call ? 24000 : 16000) && f->channels==1); micRate_=f->rate; *h=(HANDLE)4; return 0; } static int r_add(HANDLE,Header *h,unsigned) { std::lock_guard<std::mutex> l(hm); empty_.push_back(h); return 0; } static int r_reset(HANDLE) { std::lock_guard<std::mutex> l(hm); empty_.clear(); return 0; }
static void recorder() { int at=0; for(;;) { Sleep(20); std::lock_guard<std::mutex> l(hm); if(empty_.empty()) continue; auto h=empty_[0]; empty_.erase(empty_.begin()); for(unsigned i=0;i<h->length/2;i++) ((short*)h->data)[i]=(short)(8000*sin(2*M_PI*400*at++/micRate_)*micLoud/8000); h->recorded=h->length; __atomic_fetch_or(&h->flags,Done,__ATOMIC_RELEASE); } }
HANDLE LoadLibraryW(const wchar_t*) { return (HANDLE)1; }
// The radio's way for a call and the assistant: what was asked for, in words. Its answer is a message.
static std::atomic<bool> radio{false}; static std::atomic<int> refuses,messages,guideRefuses,guideReply{1}; static std::string lentTo,navTo; static std::atomic<bool> refuseLentReturn,refuseNavReturn; static std::atomic<unsigned> lentReturns,navReturns; static unsigned process[64]={0,0x77};
static std::atomic<unsigned> noticeRequestDelay,noticeReturnDelay,noticeRequestsStarted,noticeReturnsStarted;
static int i_status(int who,unsigned char on,unsigned short z,unsigned short kind) {
    char b[20]; snprintf(b,20,"%d:%x ",on,kind);
    if(who==38) { assert(!on && !z && kind==21); std::lock_guard<std::mutex> l(m); navTo+=b; ++navReturns; return refuseNavReturn ? 5 : 0; }
    assert(who==0x23 && !z);
    if(kind==lent::Notice) {
        if(on) { ++noticeRequestsStarted; const unsigned delay=noticeRequestDelay; if(delay) Sleep(delay); }
        else { ++noticeReturnsStarted; const unsigned delay=noticeReturnDelay; if(delay) Sleep(delay); }
    }
    std::lock_guard<std::mutex> l(m); lentTo+=b; if(on && !refuses) ++messages; if(!on) ++lentReturns;
    return on ? refuses.load() : refuseLentReturn ? 5 : 0;
}
// The HMI manager's answer to the request comes as an event: source 21, state 0 (ours) or not. 0 in guideReply: none.
static int i_guide(int who,unsigned char on,unsigned short z,unsigned short kind,unsigned char mute) {
    assert(who==38 && on && !z && kind==21 && !mute);
    { std::lock_guard<std::mutex> l(m); navTo+="1:15 "; }
    if(guideRefuses) return 1;
    const int r=guideReply.load();
    if(r) std::thread([r]{ Sleep(60); navsource::heard(21,r==1 ? 0u : 1u); }).detach();
    return 0;
}
static std::string levels; static int i_statusTo(int who,unsigned char on,unsigned short z,unsigned short kind,unsigned short ms,short db) { assert(kind==0x13); char b[30]; snprintf(b,30,"%d:%d ",ms,db); { std::lock_guard<std::mutex> l(m); levels+=b; } return i_status(who,on,z,kind); }
static void *i_me() { return process; } static void i_make(void*) { assert(0); } static void *i_queue(void *q) { return q; } static int i_create(void*,const wchar_t*,unsigned size,unsigned) { assert(size==0x2000); return 1; }
static int i_receive(void*,unsigned char *to,unsigned,unsigned *got,unsigned ms) { if(messages) { --messages; memset(to,7,60); *got=60; return 0; } Sleep(ms); return 3; }
static unsigned w_count() { return 4; } static int w_about(unsigned i,void *to,unsigned size) { assert(size==84); const wchar_t *n[]={L"Compress Audio Output",L"RG Output",L"Voice Output",L"RG Output2"}; wcscpy((wchar_t*)((char*)to+8),n[i]); return 0; }
static void *ipi(const std::wstring &s) { if(s.find(L"JEGGGF")!=s.npos) return (void*)i_statusTo; const std::pair<const wchar_t*,void*> f[]={{L"GetSoundOutStatusWithMute",(void*)i_guide},{L"GetSoundOutStatus",(void*)i_status},{L"GetInstance@IPI",(void*)i_me},{L"??_FIPI",(void*)i_make},{L"??0NProc",(void*)i_queue},{L"?Create@NProc",(void*)i_create},{L"?ReceiveMsg",(void*)i_receive}}; for(auto &x:f) if(s.find(x.first)!=s.npos) return x.second; return 0; }
void *GetProcAddressW(HANDLE,const wchar_t *n) { const std::wstring s=n; if(s==L"waveOutGetNumDevs") return (void*)w_count; if(s==L"waveInMessage") return (void*)r_message; if(s==L"waveOutGetDevCaps") return (void*)w_about; if(s==L"waveOutReset") return (void*)p_reset; if(s.find(L"IPI")!=s.npos || s.find(L"NProc")!=s.npos) return radio ? ipi(s) : 0; const std::pair<const wchar_t*,void*> f[]={{L"GetInstance",(void*)it},{L"SetOnEvent",(void*)o_listen},{L"RequestAudioOutputE",(void*)o_ask},{L"ReleaseAudioOutputE",(void*)o_release},{L"ReportStopped",(void*)o_stop},{L"RequestAudioOutputI",(void*)o_info},{L"ReleaseAudioOutputI",(void*)o_give},{L"RequestAudioInputI",(void*)o_mic2},{L"ReleaseAudioInputI",(void*)o_micgive2},{L"RequestAudioInputE",(void*)o_mic},{L"ReleaseAudioInputE",(void*)o_micgive},{L"GetWaveDeviceId",(void*)o_dev},{L"RequestSetMute",(void*)o_mute},{L"RequestStartNoise",(void*)o_stop},{L"GetAudioPriority",(void*)o_prio},{L"waveOutOpen",(void*)p_open},{L"waveOutWrite",(void*)p_write},{L"waveInOpen",(void*)r_open},{L"waveInAddBuffer",(void*)r_add},{L"waveInReset",(void*)r_reset},{L"waveInStart",(void*)p_ok1},{L"Reset",(void*)p_ok1},{L"Close",(void*)p_ok1},{L"repare",(void*)p_ok}}; for(auto &x:f) if(s.find(x.first)!=s.npos) return x.second; return 0; }
static void open(int i,unsigned kind,unsigned rate,unsigned channels,unsigned call=0) { area->sound[i].start(rate,channels,kind,call); }
static std::vector<short> micReceived;
static unsigned micReceivedTicket;
static void receiveMic() {
    auto &mic=area->mic;
    const unsigned ticket=mic.ticket();
    if(!shared::Microphone::rate(ticket)) return;
    if(ticket!=micReceivedTicket) { micReceived.clear(); micReceivedTicket=ticket; }
    unsigned at=0,n=mic.readable(ticket,at);
    for(unsigned i=0;i<n;i++) micReceived.push_back(mic.data[(at+i)%shared::Microphone::Size]);
    if(n) mic.consume(at+n);
}
static void feed(int i,unsigned ms,double hz,int loud) {
    Sound &s=area->sound[i];
    const unsigned rate=s.rate,channels=s.channels,part=rate/100;
    for(unsigned t=0;t<ms;t+=10) {
        unsigned in=__atomic_load_n(&s.in,__ATOMIC_RELAXED);
        const unsigned used=in-__atomic_load_n(&s.out,__ATOMIC_ACQUIRE);
        // Match the receiver: drop an entire 10 ms packet when the consumer falls behind.
        if(used<=Sound::Size && part*channels<=Sound::Size-used) {
            for(unsigned k=0;k<part;k++) for(unsigned c=0;c<channels;c++) {
                s.data[in%Sound::Size]=(short)((c?-1:1)*loud*sin(2*M_PI*hz*((t/10)*part+k)/rate));
                ++in;
            }
            __atomic_store_n(&s.in,in,__ATOMIC_RELEASE);
        }
        Sleep(10);
        if(i==0) receiveMic();
    }
}
static std::vector<short> since(size_t from) { std::lock_guard<std::mutex> l(hm); return std::vector<short>(heard.begin()+from,heard.end()); } static size_t mark() { std::lock_guard<std::mutex> l(hm); return heard.size(); }
static double power(const std::vector<short> &v,double hz,int c) { double a=0,b=0; size_t n=v.size()/2; for(size_t i=0;i<n;i++) { a+=v[2*i+c]*cos(2*M_PI*hz*i/48000); b+=v[2*i+c]*sin(2*M_PI*hz*i/48000); } return n?2*sqrt(a*a+b*b)/n:0; }
// Simulate waveOut failures without a radio or background playback threads.
static std::string cleanupCalls;
static int prepareFail,unprepareFail,resetFail,closeFail,prepareCount,unprepareCount;
static int cleanupPrepare(HANDLE,Header*,unsigned) {
    cleanupCalls+='P'; return ++prepareCount==prepareFail ? 1 : 0;
}
static int cleanupUnprepare(HANDLE,Header *h,unsigned) {
    assert(h->flags&Done); cleanupCalls+='U'; return ++unprepareCount==unprepareFail ? 33 : 0;
}
static int cleanupReset(HANDLE) { cleanupCalls+='R'; return resetFail; }
static int cleanupClose(HANDLE) { cleanupCalls+='C'; return closeFail; }
static void cleanupTest() {
    static Header headers[Buffers]; static short samples[Buffers][Frames*2];
    area=new shared::Area();
    wPrepare=cleanupPrepare; wUnprepare=cleanupUnprepare; wReset=cleanupReset; wClose=cleanupClose;
    auto test=[&](int pf,int uf,int rf,int cf,bool attempted,const char *expect,bool ok) {
        prepareFail=pf; unprepareFail=uf; resetFail=rf; closeFail=cf;
        cleanupCalls.clear(); prepareCount=unprepareCount=0;
        outputBlocked=false; area->soundReady=1; area->soundError=0;
        HANDLE out=(HANDLE)1;
        unsigned n=prepareOutput(out,headers,samples,Frames*4);
        assert(n==(pf ? (unsigned)(pf-1) : Buffers));
        assert(closeOutput(out,headers,n,attempted)==ok);
        assert(cleanupCalls==expect);
        assert(outputBlocked==!ok);
        assert(area->soundReady==(ok ? 1u : 0u) && area->soundError==(ok ? 0u : 3u));
        if(!ok) {
            // All three entry points must refuse before trying a new device or overwriting the old buffers.
            const size_t before=cleanupCalls.size();
            assert(!playOn(4) && !playLent() && !notice.play(~0u));
            assert(cleanupCalls.size()==before);
        }
    };
    test(0,0,0,0,true, "PPPPPPRUUUUUUC",true);
    test(1,0,0,0,false,"PC",true);
    test(3,0,0,0,false,"PPPUUC",true);
    test(0,0,1,0,true, "PPPPPPR",false);
    test(0,2,0,0,true, "PPPPPPRUU",false);
    test(0,0,0,33,true,"PPPPPPRUUUUUUC",false);
    test(3,1,0,0,false,"PPPU",false);
    delete area; area=nullptr;
    fwprintf(stdout,L"Audio output cleanup: OK\n"); fflush(stdout);
}
// Media and the plain-Notice worker mix different streams at the same time.
// Each output must contain only its own samples, including when their fills overlap.
static void parallelMixTest() {
    area=new shared::Area();
    navSplit.start(1); assert(navSplit.claim()); level=256; voiceAt=0;
    for(unsigned i=0;i<2;i++) {
        Sound &s=area->sound[i];
        s.turn=1; s.kind=3; s.rate=48000; s.channels=1; s.in=Sound::Size;
        std::fill(s.data,s.data+Sound::Size,(short)(i ? 9000 : 1000));
    }
    std::atomic<unsigned> arrived{0},bad{0};
    auto render=[&](unsigned i) {
        short samples[Frames*2];
        const short expected=i ? 9000 : 1000;
        const unsigned frames=i ? Frames : 240;
        for(unsigned round=0;round<2000;round++) {
            area->sound[i].out=0; plays[i]=Play{};
            arrived.fetch_add(1);
            while(arrived.load()<2*(round+1)) std::this_thread::yield();
            std::fill(samples,samples+Frames*2,(short)-1);
            fill(samples,48000,i ? DirectionsOnly : Both,frames);
            for(unsigned j=0;j<Frames*2;j++) if(samples[j]!=(j<frames*2 ? expected : -1)) ++bad;
        }
    };
    std::thread main(render,0),directions(render,1);
    main.join(); directions.join();
    fwprintf(stderr,L"parallel mixer: %u samples from the wrong output\n",bad.load());
    assert(bad==0);
    navSplit.complete(false);
    delete area; area=nullptr;
}
// A cancellation before the worker claims the stream must win over a late claim. Once claimed,
// releasing the stream must wait for the worker's last trim/cleanup before the mixer can read it.
static void handoffTest() {
    area=new shared::Area();
    Sound &s=area->sound[1];
    s.turn=1; s.kind=3; s.rate=48000; s.channels=1; s.in=6000; s.on=1;
    std::fill(s.data,s.data+Sound::Size,(short)9000);
    short samples[Frames*2];
    navSplit.start(1);
    navSplit.stop();
    assert(!navSplit.claim());
    fill(samples,48000,Both);
    assert(s.out==Frames);
    for(unsigned i=0;i<Frames*2;i++) assert(samples[i]==9000);
    std::atomic<unsigned> start{0},claimed{0};
    constexpr unsigned rounds=300;
    std::thread worker([&] {
        for(unsigned i=1;i<=rounds;i++) {
            while(start.load()!=i) std::this_thread::yield();
            assert(navSplit.claim() && navSplit.turn==i);
            claimed.store(i);
            while(navSplit.running()) std::this_thread::yield();
            assert(navSplit.get()==NavSplit::Stopping);
            keepLead(); // still owns the stream while acknowledging the cancellation
            navSplit.complete(true);
        }
    });
    for(unsigned i=1;i<=rounds;i++) {
        s.out=0; plays[1]=Play{};
        navSplit.start(i);
        start.store(i);
        while(claimed.load()!=i) std::this_thread::yield();
        navSplit.stop();
        assert(!navSplit.split() && !navSplit.claim());
        fill(samples,48000,Both);
        assert(s.out==Frames); // handing off a prompt may not discard unread speech
        for(unsigned k=0;k<Frames*2;k++) assert(samples[k]==9000);
    }
    worker.join();
    // The worker can also return ownership on an output failure while media continues.
    s.out=0; plays[1]=Play{};
    navSplit.start(1); assert(navSplit.claim());
    keepLead();
    navSplit.complete(false);
    assert(!navSplit.split());
    fill(samples,48000,Both);
    assert(s.out==Frames);
    const unsigned failed=navSplit.failedAt;
    assert(!navSplit.retry(failed+NavRetry-1,false,RouteVoice));
    assert(!navSplit.retry(failed+NavRetry,true,RouteVoice));
    assert(navSplit.retry(failed+NavRetry,false,RouteVoice) && navSplit.claim());
    navSplit.complete(false,RouteVoice);
    assert(navSplit.retry(GetTickCount(),false,RouteNav) && navSplit.claim());
    navSplit.complete(true); navSplit.stop();
    delete area; area=nullptr;
    puts("navigation handoff: OK");
}
static void formatTest() {
    area=new shared::Area();
    Sound &s=area->sound[1];
    // Cross the counter wrap with an odd mono boundary and leave old samples in the ring.
    s.in=s.out=~0u-2000;
    s.start(48000,1,3,0);
    for(unsigned i=0;i<5000;i++) s.data[s.in++%Sound::Size]=-12000;
    short samples[Frames*2];
    fill(samples,48000,DirectionsOnly);
    for(short sample:samples) assert(sample==-12000);
    const unsigned boundary=s.in;
    assert(s.out!=boundary);
    s.start(16000,2,3,0);
    for(unsigned i=0;i<3200;i++) {
        s.data[s.in++%Sound::Size]=7000;
        s.data[s.in++%Sound::Size]=-8000;
    }
    // Reading while the receiver is publishing a format must neither play nor discard samples.
    ++s.format;
    const unsigned before=s.out;
    fill(samples,48000,DirectionsOnly);
    keepLead();
    assert(s.out==before && !waiting(1));
    for(short sample:samples) assert(!sample);
    ++s.format;
    fill(samples,48000,DirectionsOnly);
    assert(s.accepted==s.turn && s.out-boundary==318);
    for(unsigned i=0;i<Frames;i++) assert(samples[2*i]==7000 && samples[2*i+1]==-8000);
    // A new silent stream does not make the scanner report the previous stream's speech.
    s.start(16000,1,3,0);
    for(unsigned i=0;i<1600;i++) s.data[s.in++%Sound::Size]=0;
    voiceAt=0;
    scanVoice();
    assert(!voiceNow());
    keepLead();
    assert(s.out==s.first && s.accepted==s.turn);
    ++s.format;                          // receiver killed while changing the format
    s.stop(); Sound::View view;
    assert(s.view(view) && !s.on && !view.channels);
    ++s.format;
    s.start(44100,2,3,0);
    assert(s.view(view) && view.rate==44100 && view.channels==2 && !(s.format&1));
    // The producer cannot deliver the new stream if its predecessor's entire
    // ring is still occupied; an idle consumer must acknowledge its boundary.
    s.in=s.out+Sound::Size; s.start(44100,2,3,0);
    look(); assert(s.out==s.first && s.accepted==s.turn);
    // A finished prompt retains its last frame, and a compatible subsequent
    // stream does not throw away the remaining unread audio.
    s.start(48000,2,3,0); const unsigned first=s.first;
    for(unsigned i=0;i<3;i++) { s.data[s.in++%Sound::Size]=(short)(120+i); s.data[s.in++%Sound::Size]=(short)(220+i); }
    s.stop(); assert(s.resume(48000,2,3,0) && s.first==first);
    s.stop(); fill(samples,48000,DirectionsOnly);
    for(unsigned i=0;i<3;i++) assert(samples[2*i]==120+i && samples[2*i+1]==220+i);
    for(unsigned i=6;i<Frames*2;i++) assert(samples[i]==0);
    assert(s.out==s.in);
    // A phone can leave the stream open after its last frame. Waiting for
    // another packet indefinitely must not keep the radio's Notice active.
    assert(s.resume(48000,2,3,0));
    s.data[s.in++%Sound::Size]=4000; s.data[s.in++%Sound::Size]=-4000;
    fill(samples,48000,DirectionsOnly);
    assert(s.out==s.in-2 && !samples[0] && !samples[1]);
    Sleep(110);
    fill(samples,48000,DirectionsOnly);
    assert(s.on && s.out==s.in && samples[0]==4000 && samples[1]==-4000);
    // Trim leading silence only, including an ended stream with speech at the end.
    s.start(48000,1,3,0); const unsigned lead=s.first;
    for(unsigned i=0;i<10000;i++) s.data[s.in++%Sound::Size]=0;
    for(unsigned i=0;i<3000;i++) s.data[s.in++%Sound::Size]=800;
    s.stop(); assert(keepLead() && s.out==lead+5200);
    delete area; area=nullptr;
    puts("audio stream format and boundary: OK");
}
// The waveIn driver can retain an old header even after a failed reset or
// close. The new microphone stream must never reuse it or send its samples.
static std::string captureCalls;
static Header *captured[MicBuffers];
static unsigned capturePrepared,captureAdded,captureUnprepared;
static int failPrepare,failAdd,failStart,failReset,failUnprepare,failClose;
static bool replaceCapture;
static unsigned nextTicket;
static int captureOpen(HANDLE *h,unsigned,const Format*,DWORD,DWORD,DWORD) { captureCalls+='O'; *h=(HANDLE)4; return 0; }
static int capturePrepare(HANDLE,Header *h,unsigned) {
    captureCalls+='P';
    if(failPrepare && capturePrepared+1==(unsigned)failPrepare) return 1;
    captured[capturePrepared++]=h; return 0;
}
static int captureAdd(HANDLE,Header*,unsigned) { captureCalls+='A'; return ++captureAdded==(unsigned)failAdd ? 1 : 0; }
static int captureStart(HANDLE) {
    captureCalls+='S';
    if(failStart) return 1;
    for(unsigned i=0;i<capturePrepared;i++) {
        auto h=captured[i]; std::fill((short*)h->data,(short*)h->data+h->length/2,(short)1234);
        h->recorded=h->length; h->flags|=Done;
    }
    // The phone has switched streams, but the driver just filled the old buffers.
    nextTicket=replaceCapture ? area->mic.configure(16000) : area->mic.configure();
    return 0;
}
static int captureReset(HANDLE) { captureCalls+='R'; return failReset; }
static int captureUnprepare(HANDLE,Header*,unsigned) { captureCalls+='U'; return ++captureUnprepared==(unsigned)failUnprepare ? 33 : 0; }
static int captureClose(HANDLE) { captureCalls+='C'; return failClose; }
static void microphoneTest() {
    area=new shared::Area();
    deviceId=o_dev; message=nullptr; lent::have=lent::Phone; how=Unasked;
    mic={captureOpen,capturePrepare,captureUnprepare,captureAdd,captureStart,captureReset,captureClose};
    auto reset=[&] {
        captureCalls.clear(); capturePrepared=captureAdded=captureUnprepared=0;
        failPrepare=failAdd=failStart=failReset=failUnprepare=failClose=0;
        micBlocked=false; replaceCapture=false;
        return area->mic.configure(24000,true);
    };
    unsigned ticket=reset(); replaceCapture=true;
    // Seed a nonzero resampler history as well as a retained old driver buffer.
    short old[480]; std::fill(old,old+480,(short)1700);
    put(ticket,old,480,24000);
    assert(hear(ticket) && nextTicket!=ticket);
    unsigned at=0;
    assert(!area->mic.readable(nextTicket,at));
    const short zeros[320]={};
    put(ticket,old,480,24000);                    // delayed callback from the former stream
    put(nextTicket,zeros,320,16000);
    assert(area->mic.readable(nextTicket,at)==320);
    for(unsigned i=0;i<320;i++) assert(area->mic.data[(at+i)%shared::Microphone::Size]==0);
    area->mic.consume(at+320);
    // A publication racing with a new request cannot make the old write visible.
    ticket=area->mic.configure(16000);
    assert(area->mic.writable(ticket,at)>=1); area->mic.data[at%shared::Microphone::Size]=1234;
    const unsigned sameRate=area->mic.configure(16000);
    area->mic.commit(ticket,at+1);
    put(sameRate,zeros,320,16000);
    assert(area->mic.readable(sameRate,at)==320 && area->mic.data[at%shared::Microphone::Size]==0);
    // Bound the PCM ring during half a second of a receiver stall, including
    // counter wrap. The oldest unconsumed data must still be intact.
    ticket=area->mic.configure(44100);
    area->mic.in=area->mic.out=~0u-1000;
    const unsigned first=area->mic.in;
    for(unsigned i=0;i<25;i++) put(ticket,zeros,320,16000);
    assert(area->mic.readable(ticket,at)==shared::Microphone::Size && at==first);
    assert(area->mic.in-first==shared::Microphone::Size);
    area->mic.consume(at+shared::Microphone::Size);
    put(ticket,zeros,320,16000);
    assert(area->mic.readable(ticket,at)>0);
    auto failed=[&](int pf,int af,int sf,int rf,int uf,int cf,const char *expected,bool blocked) {
        const unsigned t=reset(); failPrepare=pf; failAdd=af; failStart=sf; failReset=rf; failUnprepare=uf; failClose=cf;
        assert(!hear(t) && captureCalls==expected && micBlocked==blocked);
        if(blocked) {
            const std::string before=captureCalls;
            assert(!hear(area->mic.configure(16000)) && captureCalls==before);
        }
    };
    failed(1,0,0,0,0,0,"OPC",false);
    failed(3,0,0,0,0,0,"OPAPAPRUUC",false);
    failed(0,2,0,0,0,0,"OPAPARUUC",false);
    failed(0,0,1,0,0,0,"OPAPAPAPAPAPASRUUUUUUC",false);
    failed(0,0,0,5,0,0,"OPAPAPAPAPAPASR",true);
    failed(0,0,0,0,2,0,"OPAPAPAPAPAPASRUU",true);
    failed(0,0,0,0,0,5,"OPAPAPAPAPAPASRUUUUUUC",true);
    delete area; area=nullptr;
    puts("microphone generation, bounded ring and driver cleanup: OK");
}
static void audioLoansTest() {
    static shared::Area memory;
    area=&memory; radio=true; refuseLentReturn=true;
    // Simulate a host process dying with a Notice still borrowed.
    memory.borrowed=lent::Notice;
    assert(lent::ready());
    auto until=[](auto condition) {
        const unsigned start=GetTickCount();
        while(!condition() && GetTickCount()-start<2500) Sleep(5);
        assert(condition());
    };
    until([] { return lentReturns.load()>0; });
    assert(memory.borrowed==lent::Notice && lent::have==lent::Notice && !lent::available());
    assert(!shared::audioQuiescent() && !lent::request(lent::Speech));
    refuseLentReturn=false; until([] { return lent::available(); });
    assert(!memory.borrowed && !lent::have && shared::audioQuiescent() && lentReturns>=2);
    // A live request follows the same rule when its return is refused.
    assert(lent::start(lent::Notice)); refuseLentReturn=true;
    const unsigned previous=lentReturns; lent::stop();
    until([&] { return lentReturns>previous; });
    assert(memory.borrowed==lent::Notice && !lent::available());
    refuseLentReturn=false; until([] { return lent::available(); });

    guideReply=0; assert(navsource::ask());
    refuseNavReturn=true; navsource::give();
    assert(navsource::held==navsource::Returning && memory.guidanceBorrowed==1 && !lent::available());
    assert(!navsource::ask() && !shared::audioQuiescent());
    refuseNavReturn=false; navsource::returnAt=0; navsource::reap();
    assert(!navsource::held && !memory.guidanceBorrowed && lent::available());
    // Recover the guidance loan recorded by a former host as well.
    memory.guidanceBorrowed=1; refuseNavReturn=true; navsource::reap();
    assert(memory.guidanceBorrowed && navsource::held==navsource::Returning);
    refuseNavReturn=false; navsource::returnAt=0; navsource::reap();
    assert(shared::audioQuiescent());
    puts("Notice and Guidance returns retain their loans until accepted: OK");
    fflush(stdout); _Exit(0); // lent's worker is process-lifetime, as in the host
}
static unsigned stopWrites;
static bool explicitStop,refuseNativeReturn;
static unsigned char nativeRelease(void*) { return refuseNativeReturn ? 0 : 1; }
static unsigned char pendingAsk(void*) { return 1; }
static unsigned char refusedAsk(void*) { return 0; }
static int modeMessage(HANDLE,unsigned what,DWORD,DWORD) { return refuseNativeReturn && what==0x65 ? 5 : 0; }
static int stopDuringWrite(HANDLE,Header *header,unsigned) {
    ++stopWrites;
    if(stopWrites==1) {
        if(explicitStop) { area->audio.halt(); area->stop=1; }
        shared::hush(); area->status.now=0;
    }
    header->flags|=Done;
    if(stopWrites>125) ours=0;
    Sleep(10);
    return 0;
}
static void audioStopTest() {
    static shared::Area memory; area=&memory;
    memory.status.magic=check::Magic; memory.status.live=1;
    resources=media=(void*)1; deviceId=o_dev; mute=o_mute; ask=o_ask; stopped=o_stop; give=nativeRelease;
    wOpen=p_open; wPrepare=wUnprepare=p_ok; wWrite=stopDuringWrite; wReset=wClose=p_ok1;
    for(bool stop:{false,true}) {
        explicitStop=stop; stopWrites=0; memory.status.now=1;
        memory.stop=0; assert(memory.audio.resume());
        memory.sound[0].start(48000,2,1,0); ours=1;
        const unsigned before=asks;
        refuseNativeReturn=true;
        { AudioUse use(shared::AudioGate::Media); assert(use.held && playOn(4)); }
        assert(stopWrites==1 && asks==before && memory.nativeBorrowed==Entertainment && !shared::audioQuiescent());
        refuseNativeReturn=false; nativeReturnAt=0; retryNative();
        assert(!ours && shared::audioQuiescent());
    }
    memory.stop=0; memory.audio.halt();
    assert(!memory.audio.enter(shared::AudioGate::Media) && !memory.audio.enter(shared::AudioGate::Capture));
    assert(memory.audio.resume() && memory.audio.enter(shared::AudioGate::Capture));
    memory.audio.halt(); assert(!shared::audioQuiescent() && !memory.audio.resume());
    memory.audio.leave(shared::AudioGate::Capture); assert(shared::audioQuiescent());
    memory.audio.failed(); assert(!shared::audioQuiescent());
    memory.audio.hostGone(); assert(!shared::audioQuiescent());
    memory.audio.newHost(); assert(shared::audioQuiescent() && memory.audio.resume());
    // The microphone's native loan and conversation mode also survive an
    // unsuccessful return, including after all waveform buffers have closed.
    message=modeMessage; assert(converse(10,true,16000)); giveMicInfo=nativeRelease;
    noteNative(MicrophoneInfo); refuseNativeReturn=true;
    assert(!converse(10,false,0) && !retryMicReturn());
    assert(memory.micMode && memory.nativeBorrowed==MicrophoneInfo && !shared::audioQuiescent());
    refuseNativeReturn=false; micReturnAt=0;
    assert(converse(10,false,0) && retryMicReturn() && shared::audioQuiescent());
    memory.status.now=1; memory.sound[0].start(48000,2,1,0);
    ask=pendingAsk; assert(!request(1) && memory.nativeBorrowed==Entertainment);
    ask=refusedAsk; assert(!request(1) && memory.nativeBorrowed==Entertainment);
    returnNative(Entertainment); retryNative(); assert(shared::audioQuiescent());
    puts("fallback output stops on disconnect and explicit stop, native loan and admission gate: OK");
}
static void lentTest(); static void mediaTest(); static void noticeTest(); static void navTest(); static void navTailTest(); static void mediaDirectionsTest();
int main(int n,char **v_) {
    setvbuf(stdout,0,_IONBF,0);
    if(n>1 && !strcmp(v_[1],"cleanup")) { cleanupTest(); return 0; }
    if(n>1 && !strcmp(v_[1],"parallel-mix")) { parallelMixTest(); return 0; }
    if(n>1 && !strcmp(v_[1],"handoff")) { handoffTest(); return 0; }
    if(n>1 && !strcmp(v_[1],"format")) { formatTest(); return 0; }
    if(n>1 && !strcmp(v_[1],"microphone")) { microphoneTest(); return 0; }
    if(n>1 && !strcmp(v_[1],"audio-loans")) { audioLoansTest(); return 0; }
    if(n>1 && !strcmp(v_[1],"audio-stop")) { audioStopTest(); return 0; }
    area=new shared::Area(); std::thread(player).detach(); std::thread(recorder).detach(); begin(); while(!area->soundReady) Sleep(10);
    if(n>1 && !strcmp(v_[1],"media")) mediaTest();
    if(n>1 && !strcmp(v_[1],"notice")) noticeTest();
    if(n>1 && !strcmp(v_[1],"nav")) navTest();
    if(n>1 && !strcmp(v_[1],"nav-tail")) navTailTest();
    if(n>1 && !strcmp(v_[1],"media-directions")) mediaDirectionsTest();
    if(n>1) lentTest();
    // Music at the phone's rate comes out at the car's, unbroken.
    open(0,1,44100,2); feed(0,900,400,10000); size_t a=mark(); feed(0,500,400,10000); auto v=since(a); int jump=0; for(size_t i=2;i<v.size();i++) jump=std::max(jump,abs(v[i]-v[i-2])); wprintf(L"music %.0f, jump %d, gaps %u cuts %u\n",power(v,400,0),jump,area->gaps,area->cuts); assert(ours && opens[4]==2-1 && power(v,400,0)>7000 && jump<1100);
    // Directions over it: the music gets softer.
    open(1,3,16000,1); std::thread d([]{ feed(1,900,1000,9000); }); feed(0,300,400,10000); a=mark(); feed(0,600,400,10000); d.join(); v=since(a); wprintf(L"music %.0f, voice %.0f\n",power(v,400,0),power(v,1000,0)); assert(power(v,1000,0)>4500 && power(v,400,0)<6000); area->sound[1].on=0;
    // The stream of directions is there, but nobody speaks: full music, also when the phone has asked for quiet.
    // Only directions content lowers the music, and the music comes back once they are quiet, although the stream is
    // still open and the phone's quiet window has not ended.
    { auto both=[&](unsigned ms,int loud) { std::thread q([=]{ feed(1,ms,1000,loud); }); feed(0,ms,400,10000); q.join(); }; auto now_=[&](int loud) { both(700,loud); const size_t from=mark(); both(400,loud); return power(since(from),400,0); };
      open(1,3,44100,2); const double plain=now_(20); area->duck=GetTickCount()|1; const double low=now_(20);
      std::thread q([]{ feed(1,900,1000,9000); }); feed(0,300,400,10000); const size_t from=mark(); feed(0,600,400,10000); const double speak=power(since(from),400,0); q.join();
      both(900,20); const size_t let=mark(); both(400,20); const double back=power(since(let),400,0); area->duck=0;
      wprintf(L"nobody speaks %.0f, quiet is asked for %.0f, directions heard %.0f, after them %.0f\n",plain,low,speak,back);
      assert(plain>7000 && low>7000 && speak<4500 && speak>1000 && back>7000); area->sound[1].on=0; feed(0,200,400,10000); }
    // The radio takes the sound: we stop, the phone is told, and nobody takes it back.
    const int before=asks; grant=false; tell(6,0); Sleep(200); assert(area->taken==1 && stops==1); const int now=asks; feed(0,400,400,10000); assert(asks==now); (void)before;
    // Directions over the radio: the second output, given back afterwards.
    area->sound[1].on=1; feed(1,600,1000,9000); assert(infoAsks==1 && opens[3]==1 && !ours); area->sound[1].on=0; Sleep(2200); assert(!infoOurs && said.find(L"output closed")!=said.npos);
    // The phone plays again: asked again.
    grant=true; area->sound[0].on=0; Sleep(100); open(0,1,44100,2); feed(0,300,400,8000); assert(ours && asks>now); area->sound[0].on=0; Sleep(150);
    // Refused although the phone plays: the third way gets it. And a button asks anew after the radio had it.
    grant=false; tell(6,0); Sleep(200); area->sound[0].on=0; Sleep(100); stuck=true; const int refused=asks; open(0,1,44100,2); feed(0,6500,400,8000); assert(ours && !stuck && asks>=refused+3 && said.find(L"given back first: 1, it is ours")!=said.npos);
    grant=false; tell(6,0); Sleep(200); const int rest=asks; feed(0,300,400,8000); assert(asks==rest && !ours); grant=true; again=1; feed(0,400,400,8000); assert(ours); area->sound[0].on=0; Sleep(150);
    auto level=[&](unsigned k) { assert(micReceived.size()>=k); double s=0,c=0; for(unsigned i=0;i<k;i++) { const double x=micReceived[micReceived.size()-k+i]; s+=x*sin(2*M_PI*400*i/24000); c+=x*cos(2*M_PI*400*i/24000); } return 2*sqrt(s*s+c*c)/k; };
    // A conversation: the car is never asked for its microphone, a quiet voice is raised, and lowered while the phone speaks.
    auto talk=[&](int call,int loud) {
        micLoud=loud; open(0,2,24000,1,call); area->mic.configure(24000,call);
        feed(0,1500,500,20); const unsigned got=(unsigned)micReceived.size(); const double ear=level(4800);
        a=mark(); feed(0,900,500,8000); const double quiet=level(4800); auto w=since(a); w.erase(w.begin(),w.begin()+w.size()/2);
        feed(0,1200,500,20); const double again=level(4800);
        wprintf(L"call %d, voice %d: microphone %u samples, %.0f, %.0f while the phone speaks, then %.0f; the answer %.0f\n",call,loud,got,ear,quiet,again,power(w,500,0));
        assert(got>28000 && got<40000 && ear>5500 && ear<11500 && quiet<loud*.6 && again>5500 && power(w,500,0)>6000);
        area->mic.configure(); area->sound[0].on=0; area->sound[0].call=0; Sleep(300); assert(!micAsks && !mic2Asks && !infoOurs);
    };
    const int outs=opens[4]; int info=infoAsks; talk(0,800); assert(opens[4]==outs && infoAsks==info); talk(0,8000);
    // A call, and the car is free: the main output. The car in a call of its own: another output each time.
    assert(orders.empty()); talk(1,1200); assert(orders=="6b:2 75:1 64:0 65:0 75:0 6b:0 " && !area->micMode); assert(infoAsks==info+1 && opens[4]==outs && !area->calls);
    grantInfo=false; const int third=opens[3],first=opens[1]; talk(1,1200); assert(opens[3]==third+1 && area->calls==1); talk(1,1200); assert(opens[1]==first+1 && area->calls==2);
    // The microphone is dead in a call until the second one is asked for; the assistant never asks.
    grantInfo=true; mic2Asks=0; micAsks=0; wake=true; micLoud=5; open(0,2,24000,1,1); area->mic.configure(24000,true); feed(0,3200,500,20); assert(mic2Asks==1 && !micAsks && level(4800)>5500);
    area->mic.configure(); area->sound[0].on=0; area->sound[0].call=0; Sleep(300); assert(!micInfoOurs); wake=false; micLoud=5; open(0,2,24000,1); area->mic.configure(24000); feed(0,2500,500,20); assert(mic2Asks==1 && !micAsks); area->mic.configure(); area->sound[0].on=0; Sleep(200);
    // And music again on the main one
    open(0,1,44100,2); feed(0,900,400,10000); a=mark(); feed(0,500,400,10000); v=since(a); assert(power(v,400,0)>7000 && !area->sound[0].call);
    area->mic.configure(); Sleep(150); fwprintf(stdout,L"OK\n"); fflush(stdout); _Exit(0);
}
// The second half, a run of its own (voice lent): the car's sound comes back, and the radio's own way.
static void lentTest() {
    size_t a; std::vector<short> v; open(0,1,44100,2); feed(0,500,400,8000); assert(ours); area->sound[0].on=0; Sleep(150);
    // The car's sound comes back on its own: the phone hears of it once.
    const unsigned back0=area->returned; grant=false; tell(6,0); Sleep(200); assert(area->returned==back0); tell(6,1); Sleep(200); assert(area->returned==back0+1 && ours);
    // The radio's own way. Over our music the assistant needs nothing; without the car's sound it borrows it, and the radio goes on afterwards.
    radio=true; lent::looked=false; auto said_=[&] { std::lock_guard<std::mutex> l(::m); return lentTo; }; auto end=[&] { area->sound[0].on=0; area->sound[0].call=0; Sleep(700); };
    open(0,2,24000,1); feed(0,600,500,8000); assert(said_().empty()); end(); tell(6,0); Sleep(200); const int asked=asks; const unsigned took=area->taken;
    // RG Output takes the assistant's 24 kHz mono directly, so it opens once (not once for a refused 48 kHz try).
    open(0,2,24000,1); feed(0,900,500,8000); a=mark(); feed(0,500,500,8000); v=since(a); wprintf(L"assistant over the radio %.0f, %d, asked %d\n",power(v,500,0),named_[1].load(),asks-asked); assert(said_()=="1:12 " && power(v,500,0)>6000 && named_[1]>0 && asks==asked && !ours); end(); assert(said_()=="1:12 0:12 " && area->taken==took);
    // A call takes this way always, on the output for voices, and our music comes back to the main one.
    grant=true; open(0,1,44100,2); feed(0,500,400,8000); assert(ours); area->sound[0].on=0; Sleep(150); const int infos=infoAsks; open(0,2,24000,1,1); orders.clear(); area->mic.configure(24000,true); feed(0,900,500,8000); a=mark(); feed(0,500,500,8000); v=since(a); assert(orders=="6b:2 75:1 64:0 " && lent::have==lent::Phone && area->micMode); area->mic.configure(); Sleep(100); assert(orders=="6b:2 75:1 64:0 65:0 75:0 6b:0 ");
    // The fake output now honors sample rates, so the call's 500 Hz tone stays 500 Hz instead of being read at 48 kHz.
    wprintf(L"call %.0f, %d\n",power(v,500,0),named_[2].load()); assert(said_()=="1:12 0:12 1:11 " && power(v,500,0)>6000 && named_[2]==1 && infoAsks==infos); end(); assert(said_()=="1:12 0:12 1:11 0:11 ");
    open(0,1,44100,2); feed(0,900,400,10000); a=mark(); feed(0,500,400,10000); v=since(a); assert(power(v,400,0)>7000); area->sound[0].on=0; Sleep(150);
    // The driver has chosen the radio, and then plays on the phone: refused by the car, our music goes the radio's own way.
    { std::lock_guard<std::mutex> l(::m); lentTo.clear(); } grant=false; tell(6,0); Sleep(200); area->source=0x10203; area->routeKnown=1; open(0,1,44100,2); feed(0,1500,400,10000); a=mark(); feed(0,500,400,10000); v=since(a); wprintf(L"music over the radio %.0f, on %d\n",power(v,400,0),named_[1].load()); assert(said_()=="1:14 " && power(v,400,0)>7000 && !ours);
    // The radio is chosen again: we stop and the phone is told. Played once more it is there at once, without asking.
    const unsigned told=area->taken; area->source=0x10204; feed(0,300,400,10000); assert(area->taken==told+1 && said_()=="1:14 0:14 "); area->sound[0].on=0; Sleep(300); const int before2=asks; open(0,1,44100,2); feed(0,900,400,10000); a=mark(); feed(0,400,400,10000); v=since(a); assert(asks==before2 && power(v,400,0)>7000 && said_()=="1:14 0:14 1:14 "); end(); assert(said_()=="1:14 0:14 1:14 0:14 ");
    // The radio can be asked for CarPlay as its source: under the original-car navigation route, music still goes to the media output rather than the original-car navigation output. Another source before CarPlay is no news, after it it is.
    { voice::selectRoute(voice::RouteNav); grant=true; refused=false; area->routed=1; { std::lock_guard<std::mutex> l(::m); lentTo.clear(); } const int before3=asks; const unsigned told3=area->taken; area->source=0x10211; open(0,1,44100,2); area->asked=GetTickCount()|1; feed(0,1500,400,10000); area->source=0x10201; feed(0,300,400,10000); assert(area->taken==told3 && said_()==""); area->source=0x1015d; feed(0,1500,400,10000); a=mark(); feed(0,400,400,10000); v=since(a); assert(area->taken==told3 && asks==before3 && power(v,400,0)>7000 && said_()==""); area->source=0x10211; feed(0,300,400,10000); assert(area->taken==told3+1 && said_()==""); end();
      // Our window was opened anew, comes to its place, and the radio gives it the sound: asked back, the music goes on. Without a change of place it was the driver, a second later. The radio itself is chosen at once
      area->source=0x1015d; area->opened=GetTickCount()|1; open(0,1,44100,2); feed(0,600,400,10000); const unsigned told4=area->taken,back4=area->regain; area->moved=(GetTickCount()-300)|1; area->source=0x10292; feed(0,300,400,10000); assert(area->regain==back4+1 && area->taken==told4); area->source=0x1015d; feed(0,1500,400,10000); assert(area->regain==back4+1 && area->taken==told4);
      area->moved=1; area->source=0x10292; feed(0,700,400,10000); assert(area->taken==told4); feed(0,900,400,10000); assert(area->taken==told4+1 && area->regain==back4+1); end();
      area->source=0x1015d; open(0,1,44100,2); feed(0,400,400,10000); area->source=0x10211; feed(0,300,400,10000); assert(area->taken==told4+2 && area->regain==back4+1); end();
      // The radio reads its tiles anew and starts itself: asked back, and it does not listen: then it is left the sound
      area->source=0x1015d; area->opened=area->reloaded=GetTickCount()|1; open(0,1,44100,2); feed(0,400,400,10000); area->source=0x10211; feed(0,300,400,10000); assert(area->taken==told4+2 && area->regain==back4+2); feed(0,5000,400,10000); assert(area->taken==told4+3 && area->regain==back4+2); end(); area->opened=area->reloaded=area->moved=0; said_();
      area->routed=0; area->asked=0; grant=false; refused=true; area->source=0x10204; }
    // An output that takes nothing: the other one
    stall=1; const int zero=named_[0]; open(0,1,44100,2); feed(0,2300,400,10000); a=mark(); feed(0,400,400,10000); v=since(a); assert(named_[0]>zero && power(v,400,0)>7000); end(); stall=-1; { std::lock_guard<std::mutex> l(::m); lentTo="1:12 0:12 1:11 0:11 "; }
    // Refused: the way we had before. And one that never ends is given back.
    grant=false; tell(6,0); Sleep(200); refuses=1; const int old=asks; open(0,2,24000,1); feed(0,700,500,8000); assert(asks>old && said_()=="1:12 0:12 1:11 0:11 1:12 "); end(); refuses=0; silent=1000;
    open(0,3,24000,1); feed(0,500,500,8000); Sleep(1700); assert(said_()=="1:12 0:12 1:11 0:11 1:12 1:14 0:14 " && said.find(L"nothing comes from the phone")!=said.npos); area->sound[0].on=0;
    // A call while the car's Bluetooth still has the phone: it waits for the answer, but not for ever
    { silent=20000; auto clear_=[&] { std::lock_guard<std::mutex> l(::m); lentTo.clear(); }; auto call_=[&] { open(0,2,24000,1,1); };
      Sleep(300); clear_(); area->letting=GetTickCount()|1; call_(); feed(0,800,500,8000); assert(said_().find("1:11")==std::string::npos); area->letting=0; feed(0,500,500,8000); assert(said_().find("1:11 ")!=std::string::npos); end();
      clear_(); area->letting=GetTickCount()|1; call_(); feed(0,2000,500,8000); assert(said_().find("1:11")==std::string::npos); feed(0,1200,500,8000); assert(said_().find("1:11 ")!=std::string::npos); end(); area->letting=0; }
    area->mic.configure(); Sleep(150); fwprintf(stdout,L"OK\n"); fflush(stdout); _Exit(0);
}
// The third part, a run of its own (voice media): music on the output for media.
static void mediaTest() {
    radio=true; lent::looked=false; area->routed=1; auto said_=[&] { std::lock_guard<std::mutex> l(::m); return lentTo; };
    // Since 1.0.7 music goes to the output for media once CarPlay is the source; the radio is asked for nothing else
    auto clear_=[&] { std::lock_guard<std::mutex> l(::m); lentTo.clear(); }; auto pause_=[&] { area->sound[0].on=0; Sleep(1300); }; auto loud_=[&] { feed(0,500,400,10000); const size_t from=mark(); feed(0,400,400,10000); return power(since(from),400,0)>7000; };
    voice::selectRoute(voice::RouteMedia); clear_(); area->source=0x10211; int out0=named_[0],out1=named_[1]; const int before7=asks; const unsigned told7=area->taken; open(0,1,44100,2); feed(0,400,400,10000); assert(named_[0]==out0 && named_[1]==out1);
    area->source=0x1015d; assert(loud_() && opened_==0 && said_().empty() && asks==before7 && area->taken==told7);
    // The output stands still while our window is opened anew, longer than a second: it is asked back, and the music goes on there
    { { std::lock_guard<std::mutex> l(hm); held.clear(); } const unsigned back7=area->regain; area->opened=GetTickCount()|1; area->moved=GetTickCount()|1; stall=0; area->source=0x10292; feed(0,600,400,10000); assert(area->regain==back7+1 && area->taken==told7); stall=-1; { std::lock_guard<std::mutex> l(hm); for(Header *h:held) line[hDev(h->reserved)].push_back(h); held.clear(); } area->source=0x1015d; assert(loud_() && opened_==0 && !mediaBad); area->opened=area->moved=0; }
    // The driver chooses the radio, and the output stops at once: the phone is told, and the output is not thought bad
    stall=0; area->source=0x10211; feed(0,300,400,10000); assert(area->taken==told7+1 && !mediaBad && said_().empty()); stall=-1; pause_();
    // CarPlay does not become the source: the old way
    out0=named_[0]; open(0,1,44100,2); feed(0,2300,400,10000); assert(loud_() && opened_==1 && named_[0]==out0 && said_()=="1:14 " && !mediaBad); pause_(); clear_();
    // It is the source, but the output takes nothing: the old way, also for the next one
    area->source=0x1015d; stall=0; open(0,1,44100,2); feed(0,1800,400,10000); assert(loud_() && opened_==1 && mediaBad && said_()=="1:14 "); pause_(); assert(said_()=="1:14 0:14 "); stall=-1; out0=named_[0]; open(0,1,44100,2); assert(loud_() && named_[0]==out0); pause_(); mediaBad=false;
    // Cold start: the phone starts playing while the radio has not yet said that CarPlay is its source. mediaReady
    // waits for the route instead of giving the music to the short-sound output at once (issue 31).
    grant=false; tell(6,0); Sleep(200); clear_();
    out0=named_[0]; const int routeOut=named_[1]; area->source=0x10292; area->routed=0; area->routeKnown=0; area->asked=0; open(0,1,44100,2);
    std::thread r([]{ Sleep(300); area->source=0x1015d; area->routeKnown=1; area->routed=1; });
    feed(0,1200,400,10000); r.join();
    assert(loud_() && opened_==0 && named_[0]>out0 && named_[1]==routeOut && said_().empty() && !mediaBad);
    pause_();
    fwprintf(stdout,L"OK\n"); fflush(stdout); _Exit(0);
}
// The fifth part, a run of its own (voice nav): music on the media output. With the original-car navigation channel
// (RouteNav) the directions go to RG Output2 through the radio's own Notice (plain status, our local gain fade); with
// RouteVoice they go to RG Output with the radio's navigation source 21 asked as the guidance application
// (38) only while a prompt plays and given back afterwards (issue 28). Our music is lowered while they speak, and comes
// back by itself. An output for directions that cannot be opened, or a refused source: the directions stay in our mix.
static void navTest() {
    radio=true; lent::looked=false; voice::selectRoute(voice::RouteNav); grant=true; refuses=0; area->routed=1; area->source=0x1015d; area->asked=0;
    auto said_=[&] { std::lock_guard<std::mutex> l(::m); return lentTo; }; auto clear_=[&] { std::lock_guard<std::mutex> l(::m); lentTo.clear(); };
    const int rg0=named_[1], rg20=named_[3];
    clear_(); { std::lock_guard<std::mutex> l(::m); navTo.clear(); } open(0,1,44100,2); feed(0,1000,400,10000);
    wprintf(L"nav: music on media %d, RG Output %d\n",named_[0].load(),named_[1].load());
    assert(named_[0]>0);
    // Directions over the music on the original-car navigation route: the radio's own Notice on RG Output2, the radio's
    // navigation volume in charge, no navigation source asked of the HMI manager, and the music is softer.
    open(1,3,44100,2); feed(1,250,1000,20); assert(said_().empty() && navTo.empty() && named_[1]==rg0 && named_[3]==rg20);
    std::thread d([]{ feed(1,1400,1000,9000); });
    feed(0,400,400,10000); const size_t a=mark(); feed(0,800,400,10000); auto v=since(a); d.join();
    for(int i=0;i<100 && said_()!="1:13 0:13 ";i++) Sleep(20);
    const double mu=power(v,400,0),dir=power(v,1000,0);
    fwprintf(stderr,L"nav: RouteNav said '%s', RG Output %d, RG Output2 %d, music %.0f, directions %.0f\n",said_().c_str(),named_[1].load(),named_[3].load(),mu,dir);
    assert(said_()=="1:13 0:13 " && navTo.empty() && named_[1]==rg0 && named_[3]>rg20 && dir>3000 && mu>1000 && mu<6000);
    // No directions content any more, although their stream is still open and the phone's quiet window has not ended:
    // the music on the media output comes back by itself.
    { area->duck=GetTickCount()|1; feed(0,900,400,10000); const size_t r=mark(); feed(0,500,400,10000); const double back=power(since(r),400,0); area->duck=0;
      fwprintf(stderr,L"nav: music back while the stream is still open %.0f\n",back); assert(back>7000); }
    // The directions end: the music on the media output is at full strength again.
    area->sound[1].on=0; clear_(); feed(0,900,400,10000); const size_t a2=mark(); feed(0,500,400,10000); v=since(a2);
    fwprintf(stderr,L"nav: after directions music %.0f, said '%s'\n",power(v,400,0),said_().c_str());
    assert(power(v,400,0)>7000 && named_[3]>rg20 && said_().empty());
    // The voice route retains the guidance path on RG Output.
    area->sound[1].on=0; area->sound[0].on=0; Sleep(700); while(lent::have) Sleep(20); refuses=0; voice::selectRoute(voice::RouteVoice); clear_(); const int rg22=named_[3], rg1=named_[1];
    { std::lock_guard<std::mutex> l(::m); navTo.clear(); }
    open(0,1,44100,2); feed(0,700,400,10000); open(1,3,44100,1); feed(1,250,1000,20);
    std::thread d3([]{ feed(1,1400,1000,9000); });
    feed(0,400,400,10000); const size_t c=mark(); feed(0,800,400,10000); auto z=since(c); d3.join();
    for(int i=0;i<100 && navTo!="1:15 0:15 ";i++) Sleep(20);
    fwprintf(stderr,L"nav: voice route music %.0f, directions %.0f, RG Output %d, RG Output2 %d, said '%s'\n",power(z,400,0),power(z,1000,0),named_[1].load(),named_[3].load(),said_().c_str());
    assert(named_[1]>rg1 && named_[3]==rg22 && said_().empty() && navTo=="1:15 0:15 " && power(z,1000,0)>3000 && power(z,400,0)>1000 && power(z,400,0)<6000);
    // The level the music is lowered to follows the setting (voice::duckLow), on RG Output and in the fallback mix alike:
    // 不压低 leaves the music at full strength, 深度 lowers it more; the directions still come through.
    auto duck=[&](int low,bool fallback) {
        area->sound[1].on=0; area->sound[0].on=0; Sleep(700); while(lent::have) Sleep(20);
        noRG=fallback; voice::duckLow=low; clear_();
        open(0,1,44100,2); feed(0,700,400,10000); open(1,3,44100,1); feed(1,250,1000,20);
        std::thread q([]{ feed(1,1400,1000,9000); });
        feed(0,400,400,10000); const size_t p=mark(); feed(0,800,400,10000); auto m=since(p); q.join();
        noRG=false;
        const double music=power(m,400,0),dir=power(m,1000,0);
        fwprintf(stderr,L"nav: duck %d%ls music %.0f, directions %.0f\n",low,fallback ? L" (fallback)" : L"",music,dir);
        return std::make_pair(music,dir);
    };
    const auto full=duck(256,false),fullFb=duck(256,true),deep=duck(45,false),deepFb=duck(45,true),std_=duck(90,false),stdFb=duck(90,true);
    voice::duckLow=90;
    assert(full.first>std_.first*2 && full.first>3000 && full.second>3000);
    assert(fullFb.first>7000 && fullFb.second>3000);
    assert(deep.first>500 && deep.first<std_.first*0.7 && deep.second>3000);
    assert(deepFb.first>700 && deepFb.first<stdFb.first*0.7 && deepFb.second>3000);
    assert(std_.first>1000 && std_.first<6000 && stdFb.first>1000 && stdFb.first<6000);
    // An output for directions that cannot be opened: the directions stay in our mix, the music is lowered for them.
    area->sound[1].on=0; area->sound[0].on=0; Sleep(700); while(lent::have) Sleep(20); clear_(); { std::lock_guard<std::mutex> l(::m); navTo.clear(); } noRG=true;
    open(0,1,44100,2); feed(0,700,400,10000); open(1,3,44100,1); feed(1,250,1000,20);
    const int rgm=named_[1];
    std::thread d4([]{ feed(1,1400,1000,9000); });
    feed(0,400,400,10000); const size_t e0=mark(); feed(0,800,400,10000); auto w=since(e0); d4.join(); noRG=false;
    fwprintf(stderr,L"nav: fallback music %.0f, directions %.0f, RG Output %d, said '%s'\n",power(w,400,0),power(w,1000,0),named_[1].load(),said_().c_str());
    assert(named_[1]==rgm && said_().empty() && navTo.empty() && power(w,1000,0)>3000 && power(w,400,0)>1000 && power(w,400,0)<6000);
    // The radio refuses to give the navigation source to the guidance application: no directions are written to RG
    // Output by us; they fall back into our mix, with the music lowered for them.
    area->sound[1].on=0; area->sound[0].on=0; Sleep(700); while(lent::have) Sleep(20); clear_(); noRG=false; guideRefuses=1;
    open(0,1,44100,2); feed(0,700,400,10000); open(1,3,44100,1); feed(1,250,1000,20);
    const int rgf=named_[1], rg2f=named_[3];
    const unsigned rgWrites=outputWrites[1];
    std::thread d5([]{ feed(1,1400,1000,9000); });
    feed(0,400,400,10000); const size_t f0=mark(); feed(0,800,400,10000); auto y=since(f0); d5.join(); guideRefuses=0;
    // The RG device is opened before the request, but a refused source must never receive a buffer.
    fwprintf(stderr,L"nav: source refused, RG opened %d, RG writes %u, music %.0f, directions %.0f\n",
        named_[1].load()-rgf,outputWrites[1].load()-rgWrites,power(y,400,0),power(y,1000,0));
    assert(named_[1]==rgf+1 && outputWrites[1]==rgWrites && named_[3]==rg2f && said_().empty() && navTo=="1:15 " && power(y,1000,0)>3000 && power(y,400,0)>1000 && power(y,400,0)<6000);
    // The HMI manager's event decides: no event ("no answer"), or an event that says refused, keeps the prompt in our
    // mix and gives the source back; within the cooldown it is not asked again. A permitted event plays on RG Output.
    auto prompt=[&](const wchar_t *what) {
        area->sound[1].on=0; area->sound[0].on=0; Sleep(700); while(lent::have) Sleep(20); clear_(); { std::lock_guard<std::mutex> l(::m); navTo.clear(); }
        open(0,1,44100,2); feed(0,700,400,10000); open(1,3,44100,1); feed(1,250,1000,20);
        std::thread q([]{ feed(1,2200,1000,9000); });
        feed(0,400,400,10000); feed(0,800,400,10000); const size_t p=mark(); feed(0,600,400,10000); auto m=since(p); q.join();
        for(int i=0;i<150 && navTo!="1:15 0:15 ";i++) Sleep(20);
        const double music=power(m,400,0),dir=power(m,1000,0),wrong=power(m,500,0);
        fwprintf(stderr,L"nav: %ls -> navTo '%s', music %.0f, directions %.0f, 500Hz %.0f, said '%s'\n",what,navTo.c_str(),music,dir,wrong,said_().c_str());
        assert(said_().empty() && navTo=="1:15 0:15 " && wrong<500 && music>1000 && music<6000 && dir>3000);
    };
    // No answer in 800 ms: given back, prompt in our mix (music lowered).
    navsource::testReset(); guideReply=0;
    { std::lock_guard<std::mutex> l(::m); said.clear(); }
    prompt(L"no answer");
    assert(said.find(L"[nav] the car's source for directions: no answer in 800 ms; this prompt stays in our sound")!=said.npos && said.find(L"is ours after")==said.npos);
    // Not asked again while the refusal is fresh: no new request to the car, prompt still in our mix.
    { std::lock_guard<std::mutex> l(::m); navTo.clear(); }
    { area->sound[1].on=0; area->sound[0].on=0; Sleep(700); while(lent::have) Sleep(20); open(0,1,44100,2); feed(0,700,400,10000); open(1,3,44100,1); feed(1,250,1000,20);
      std::thread q([]{ feed(1,1800,1000,9000); });
      feed(0,400,400,10000); feed(0,800,400,10000); const size_t p=mark(); feed(0,600,400,10000); auto m=since(p); q.join();
      assert(navTo.empty() && power(m,1000,0)>3000 && said.find(L"not asked again for now")!=said.npos);
      area->sound[1].on=0; area->sound[0].on=0; Sleep(700); while(lent::have) Sleep(20); }
    // An event that says refused: the same, with the source given back.
    navsource::testReset(); guideReply=2;
    { std::lock_guard<std::mutex> l(::m); said.clear(); }
    prompt(L"refused by event");
    assert(said.find(L"[nav] the car: source 21 is refused (1)")!=said.npos && said.find(L"this prompt stays in our sound")!=said.npos && said.find(L"is ours after")==said.npos);
    // Keep exactly the same music stream. Simulate the end of the cooldown
    // without jumping the playback clock or restarting the media output.
    const unsigned musicTurn=area->sound[0].turn,mediaOpens=named_[0],guidanceWrites=outputWrites[1];
    { std::thread q([]{ feed(1,700,1000,20); }); feed(0,700,400,10000); q.join(); }
    assert(navSplit.get()==NavSplit::Fallback);
    guideReply=1;
    __atomic_store_n(&navsource::refused_at,GetTickCount()-navsource::RefusedFor-1,__ATOMIC_RELEASE);
    __atomic_store_n(&navSplit.failedAt,GetTickCount()-NavRetry-1,__ATOMIC_RELEASE);
    { std::lock_guard<std::mutex> l(::m); navTo.clear(); }
    { std::thread q([]{ feed(1,400,1000,20); }); feed(0,400,400,10000); q.join(); }
    assert(navSplit.split());
    { std::thread q([]{ feed(1,1200,1000,9000); }); feed(0,1200,400,10000); q.join(); }
    { std::thread q([]{ feed(1,800,1000,20); }); feed(0,800,400,10000); q.join(); }
    auto released=[&] { std::lock_guard<std::mutex> l(::m); return navTo=="1:15 0:15 "; };
    for(unsigned i=0;i<150 && !released();i++) feed(0,20,400,10000);  // the asynchronous driver can still be draining
    assert(area->sound[0].turn==musicTurn && named_[0]==mediaOpens && outputWrites[1]>guidanceWrites && released());
    // Permitted event: the prompt is played on RG Output, not in our mix.
    navsource::testReset(); guideReply=1;
    { std::lock_guard<std::mutex> l(::m); said.clear(); }
    prompt(L"permitted");
    assert(said.find(L"is ours after")!=said.npos && said.find(L"this prompt stays in our sound")==said.npos);
    navsource::testReset(); guideReply=1;
    fwprintf(stdout,L"OK\n"); fflush(stdout); _Exit(0);
}
// Short, consecutive phrases on the original-car navigation output while CarPlay music
// continues. Verify every PCM sample, including the quiet final frames, at the fake driver.
static void navTailTest() {
    radio=true; lent::looked=false; voice::selectRoute(voice::RouteNav); grant=true;
    area->routed=1; area->source=0x1015d;
    auto until=[](const std::function<bool()> &ready) {
        const unsigned began=GetTickCount();
        while(!ready() && GetTickCount()-began<4000) Sleep(5);
        assert(ready());
    };
    auto history=[] { std::lock_guard<std::mutex> l(m); return lentTo; };
    open(0,1,48000,2);
    std::atomic<bool> running{true};
    std::atomic<int> musicLevel{10000};
    std::thread music([&] { while(running) feed(0,100,400,musicLevel); });
    until([] { return navSplit.split() && outputWrites[0]>10; });
    const int mediaOpens=named_[0]; const unsigned mediaTurn=area->sound[0].turn,mediaWrites=outputWrites[0];
    { std::lock_guard<std::mutex> l(hm); captureNav=true; }
    open(1,3,48000,2);
    feed(1,300,1000,200);
    area->sound[1].stop();
    assert(history().empty() && noticeRequestsStarted==0); // quiet PCM still does not acquire Notice
    noticeRequestDelay=440; noticeReturnDelay=140;
    Sound &s=area->sound[1];
    std::vector<short> expected;
    auto phrase=[&](unsigned frames,short sample,unsigned tailFrames,short tail) {
        unsigned in=__atomic_load_n(&s.in,__ATOMIC_RELAXED);
        const unsigned used=in-__atomic_load_n(&s.out,__ATOMIC_ACQUIRE);
        assert(used+(frames+tailFrames)*2<=Sound::Size);
        for(unsigned i=0;i<(frames+tailFrames)*2;i++) {
            const short v=i<frames*2 ? sample : tail;
            s.data[in++%Sound::Size]=v; expected.push_back(v);
        }
        __atomic_store_n(&s.in,in,__ATOMIC_RELEASE);
        s.stop();
    };
    open(1,3,48000,2);
    phrase(4800,6000,2400,120);
    until([] { return named_[3]>0; }); // the grant arrives after the old 400 ms timeout
    noticeRequestDelay=0;
    Sleep(650); // a silent interval longer than the old timeout, within the new hangover
    assert(history()=="1:13 " && noticeReturnsStarted==0);
    assert(s.resume(48000,2,3,0));
    phrase(3600,-7000,1200,300);
    until([] { return noticeReturnsStarted==1; });
    // Another phrase begins while the first asynchronous audio loan is being returned.
    assert(s.resume(48000,2,3,0));
    phrase(2400,8000,1,-200);
    until([&] { return history()=="1:13 0:13 1:13 0:13 "; });
    until([] { return lent::available(); });
    std::vector<short> actual;
    unsigned discarded;
    {
        std::lock_guard<std::mutex> l(hm);
        for(short v:navPlayed) if(v) actual.push_back(v);
        discarded=navDiscarded;
        captureNav=false;
    }
    fwprintf(stderr,L"nav tail: %zu/%zu samples played, %u nonzero samples reset, %u media writes\n",actual.size(),expected.size(),discarded,outputWrites[0].load()-mediaWrites);
    assert(actual==expected && !discarded);
    assert(__atomic_load_n(&s.out,__ATOMIC_ACQUIRE)==__atomic_load_n(&s.in,__ATOMIC_ACQUIRE));
    assert(named_[0]==mediaOpens && area->sound[0].turn==mediaTurn && outputWrites[0]>mediaWrites+50);
    // A slow native grant must also leave room for follow-up packets. Use
    // silent media PCM to verify the exact directions samples after fallback.
    musicLevel=0; Sleep(500); expected.clear(); actual.clear();
    { std::lock_guard<std::mutex> l(hm); captureMedia=true; }
    noticeRequestDelay=750;
    assert(s.resume(48000,2,3,0));
    phrase(3200,11000,0,0);
    until([] { return noticeRequestsStarted==3; });
    assert(s.resume(48000,2,3,0));
    phrase(23000,5000,1,-300);
    until([] { return navSplit.get()==NavSplit::Fallback; });
    until([&] {
        std::lock_guard<std::mutex> l(hm);
        return (size_t)std::count_if(mediaPlayed.begin(),mediaPlayed.end(),[](short v) { return v!=0; })>=expected.size();
    });
    until([] { return lent::available(); });
    running=false; music.join();
    {
        std::lock_guard<std::mutex> l(hm);
        for(short v:mediaPlayed) if(v) actual.push_back(v);
    }
    fwprintf(stderr,L"nav pressure fallback: %zu/%zu samples played\n",actual.size(),expected.size());
    assert(actual==expected && __atomic_load_n(&s.out,__ATOMIC_ACQUIRE)==__atomic_load_n(&s.in,__ATOMIC_ACQUIRE));
    assert(named_[0]==mediaOpens && area->sound[0].turn==mediaTurn);
    puts("Navigation prompt tail and consecutive loans: OK"); _Exit(0);
}
// The media setting uses the actual media PCM device, even when the fake car
// would grant the separate guidance source. Capture output by device so that
// audible samples on an unintended output cannot make this test pass.
static void mediaDirectionsTest() {
    radio=true; lent::looked=false; voice::selectRoute(voice::RouteMedia); grant=true;
    area->routed=1; area->source=0x1015d;
    auto until=[](const std::function<bool()> &ready) {
        const unsigned began=GetTickCount();
        while(!ready() && GetTickCount()-began<4000) Sleep(5);
        assert(ready());
    };
    auto history=[] { std::lock_guard<std::mutex> l(m); assert(navTo.empty()); return lentTo; };
    auto capture=[](bool separate) {
        std::lock_guard<std::mutex> l(hm);
        mediaPlayed.clear(); navPlayed.clear(); captureMedia=true; captureNav=separate;
    };
    auto mediaMark=[] { std::lock_guard<std::mutex> l(hm); return mediaPlayed.size(); };
    auto mediaSince=[](size_t from) {
        std::lock_guard<std::mutex> l(hm);
        return std::vector<short>(mediaPlayed.begin()+from,mediaPlayed.end());
    };
    auto actual=[](bool separate) {
        std::lock_guard<std::mutex> l(hm);
        std::vector<short> samples;
        if(separate) for(short v:navPlayed) if(v) samples.push_back(v);
        for(short v:mediaPlayed) if(v) samples.push_back(v);
        return samples;
    };
    open(0,1,48000,2);
    std::atomic<bool> running{true}; std::atomic<int> musicLevel{10000};
    std::thread music([&] { while(running) feed(0,100,400,musicLevel); });
    until([] { return outputWrites[0]>12; });
    const int mediaOpens=named_[0],guidanceOpens=named_[1],noticeOpens=named_[3];
    const unsigned musicTurn=area->sound[0].turn;
    assert(navSplit.get()==NavSplit::Mixed);
    capture(false);
    open(1,3,48000,2);
    feed(1,400,1000,9000);
    const size_t spoken=mediaMark(); feed(1,600,1000,9000);
    const auto mixed=mediaSince(spoken);
    Sound &s=area->sound[1]; s.stop();
    const double nav=power(mixed,1000,0),song=power(mixed,400,0);
    fwprintf(stderr,L"media route, device 0: music %.0f, directions %.0f\n",song,nav);
    assert(nav>6500 && song>1500 && song<6000);
    until([&] { return __atomic_load_n(&s.out,__ATOMIC_ACQUIRE)==__atomic_load_n(&s.in,__ATOMIC_ACQUIRE); });
    Sleep(1150); const size_t restored=mediaMark(); Sleep(300);
    assert(power(mediaSince(restored),400,0)>7000);
    assert(history().empty() && named_[1]==guidanceOpens && named_[3]==noticeOpens && named_[0]==mediaOpens);

    // During an in-place switch from Notice back to media, the worker drains
    // what it submitted and the media mixer plays the still-unread samples.
    musicLevel=0; Sleep(500); capture(true);
    voice::selectRoute(voice::RouteNav);
    until([] { return navSplit.split(); });
    std::vector<short> expected;
    auto append=[&](unsigned frames,short sample) {
        unsigned in=__atomic_load_n(&s.in,__ATOMIC_RELAXED);
        const unsigned used=in-__atomic_load_n(&s.out,__ATOMIC_ACQUIRE);
        assert(used+frames*2<=Sound::Size);
        for(unsigned i=0;i<frames*2;i++) s.data[in++%Sound::Size]=sample;
        __atomic_store_n(&s.in,in,__ATOMIC_RELEASE);
        expected.insert(expected.end(),frames*2,sample);
    };
    auto complete=[&](bool separate) {
        until([&] { return actual(separate).size()>=expected.size(); });
        assert(actual(separate)==expected);
        assert(__atomic_load_n(&s.out,__ATOMIC_ACQUIRE)==__atomic_load_n(&s.in,__ATOMIC_ACQUIRE));
    };
    noticeReturnDelay=140;
    open(1,3,48000,2); append(10000,6000);
    until([] { std::lock_guard<std::mutex> l(hm); return std::any_of(navPlayed.begin(),navPlayed.end(),[](short v) { return v!=0; }); });
    voice::selectRoute(voice::RouteMedia);
    append(6000,-7000); append(1,-200); s.stop();
    until([] { return navSplit.get()==NavSplit::Mixed; });
    complete(true);
    until([] { return lent::available(); });
    {
        std::lock_guard<std::mutex> l(hm);
        assert(!navDiscarded && std::any_of(mediaPlayed.begin(),mediaPlayed.end(),[](short v) { return v!=0; }));
    }
    assert(history()=="1:13 0:13 " && named_[0]==mediaOpens && area->sound[0].turn==musicTurn);

    // Pausing music in the middle of a phrase leaves the same media output
    // open until all of the remaining directions have played.
    capture(false); expected.clear();
    open(1,3,48000,2); append(10000,8000);
    until([&] { return !actual(false).empty(); });
    running=false; music.join(); area->sound[0].stop();
    append(5000,-6000); append(1,200); s.stop();
    complete(false);
    assert(named_[0]==mediaOpens && history()=="1:13 0:13 ");
    Sleep(1250);
    const unsigned idleWrites=outputWrites[0]; Sleep(100); assert(outputWrites[0]==idleWrites);

    // CarPlay stays selected after music has stopped. A new prompt may open
    // the media device by itself, with no original-car Notice or guidance loan.
    capture(false); expected.clear();
    open(1,3,48000,2); append(4800,7000); append(1,150); s.stop();
    complete(false);
    assert(named_[0]>mediaOpens && history()=="1:13 0:13 " && named_[1]==guidanceOpens);
    Sleep(1250);

    // If the car cannot open its selected media device, the existing Notice
    // path still plays the prompt rather than losing it.
    capture(true); expected.clear(); noMedia=true;
    open(1,3,48000,2); append(4800,-6000); append(1,180); s.stop();
    complete(true);
    until([] { return lent::available(); });
    assert(history()=="1:13 0:13 1:13 0:13 " && named_[1]==guidanceOpens);
    // Opening is also insufficient if the paused media driver never finishes
    // its first buffer. The silent probe keeps the whole prompt available.
    noMedia=false; stall=0; capture(true); expected.clear();
    open(1,3,48000,2); append(4800,6500); append(1,-180); s.stop();
    complete(true);
    until([] { return lent::available(); }); stall=-1;
    assert(history()=="1:13 0:13 1:13 0:13 1:13 0:13 ");
    puts("Media navigation output, live handoff, music pause and fallback: OK"); _Exit(0);
}
// The fourth part, a run of its own (voice notice): directions while the car plays something else.
static void noticeTest() {
    radio=true; lent::looked=false; size_t a; std::vector<short> v; auto said_=[&] { std::lock_guard<std::mutex> l(::m); return lentTo; };
    // Directions over the radio: its own way for a notice, only while somebody speaks, and again for the next one on the same stream
    { auto clear_=[&] { std::lock_guard<std::mutex> l(::m); lentTo.clear(); }; grant=false; tell(6,0); Sleep(300); clear_(); const int infos2=infoAsks,third=named_[3];
      open(1,3,44100,2); feed(1,600,1000,20); assert(said_().empty()); feed(1,700,1000,9000); a=mark(); feed(1,300,1000,9000); v=since(a); wprintf(L"directions over the radio %.0f, output %d\n",power(v,1000,0),opened_.load()); assert(said_()=="1:13 " && opened_==3 && power(v,1000,0)>4000);
      feed(1,1300,1000,20); assert(said_()=="1:13 0:13 "); feed(1,500,1000,9000); assert(said_()=="1:13 0:13 1:13 "); area->sound[1].on=0; Sleep(1300); assert(said_()=="1:13 0:13 1:13 0:13 " && infoAsks==infos2 && named_[3]>third && !ours);
      // The phone says when it begins and ends: held through a pause
      clear_(); { std::lock_guard<std::mutex> l(::m); assert(levels.empty()); } open(1,3,44100,2); area->duckMs=250; area->duckTo=-14; area->duck=GetTickCount()|1; feed(1,300,1000,9000); feed(1,1200,1000,20); assert(said_()=="1:13 "); area->duck=0; feed(1,1200,1000,20); assert(said_()=="1:13 0:13 "); { std::lock_guard<std::mutex> l(::m); assert(levels.empty()); } area->sound[1].on=0; Sleep(200);
      // The radio refuses, twice: the second output as before, and it is not asked again
      clear_(); refuses=1; grantInfo=true; open(1,3,44100,2); feed(1,900,1000,9000); assert(infoAsks>infos2); area->sound[1].on=0; Sleep(2300); open(1,3,44100,2); feed(1,700,1000,9000); area->sound[1].on=0; Sleep(2300); refuses=0; clear_(); open(1,3,44100,2); feed(1,700,1000,9000); assert(said_().empty() && noticeFails>1); area->sound[1].on=0; Sleep(2300); }
    fwprintf(stdout,L"OK\n"); fflush(stdout); _Exit(0);
}
