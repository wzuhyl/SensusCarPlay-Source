// The session on this computer, for tests/phone.py. A real key plays the chip.
#define HOST
#define TEST
#include <ihu/ihu.h>
#include "../src/session.h"
#include "../src/input.h"
#include <csignal>
#include <cstdlib>
#include <fstream>
#include <iterator>
static std::string dir;
static std::string slurp(const std::string &p) { std::ifstream f(p,std::ios::binary); return std::string(std::istreambuf_iterator<char>(f),{}); }
// The receiver reads its persisted map settings from the same directory as the test phone.
int wsprintfW(wchar_t *out,const wchar_t *format,...) {
    std::wstring f(format);
    for(size_t i;(i=f.find(L"%s"))!=f.npos;) f.replace(i,2,L"%ls");
    va_list a; va_start(a,format); const int n=vswprintf(out,340,f.c_str(),a); va_end(a);
    return n;
}
HANDLE CreateFileW(const wchar_t *path,DWORD,DWORD,void*,DWORD how,DWORD,HANDLE) {
    if(how!=OPEN_EXISTING) return INVALID_HANDLE_VALUE;
    const wchar_t *last=wcsrchr(path,L'\\');
    if(last) path=last+1;
    std::string name;
    for(;*path;path++) name+=(char)*path;
    FILE *f=fopen((dir+"/"+name).c_str(),"rb");
    return f ? (HANDLE)f : INVALID_HANDLE_VALUE;
}
BOOL ReadFile(HANDLE handle,void *to,DWORD n,DWORD *got,void*) { *got=(DWORD)fread(to,1,n,(FILE*)handle); return !ferror((FILE*)handle); }
BOOL CloseHandle(HANDLE handle) { return !fclose((FILE*)handle); }
DWORD GetTickCount() { static const auto zero=std::chrono::steady_clock::now(); return 4294960000u+(DWORD)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-zero).count(); }
void Sleep(DWORD ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
void ihu_log(const wchar_t *f,...) {
    va_list v; va_start(v,f); std::string o;
    for(;*f;f++) { if(*f!='%') { o+=(char)*f; continue; } switch(*++f) { case 's': for(auto s=va_arg(v,const wchar_t*);*s;s++) o+=(char)*s; break; case 'u': o+=std::to_string(va_arg(v,unsigned)); break; case 'd': o+=std::to_string(va_arg(v,int)); break; case 'x': { char b[16]; snprintf(b,16,"%x",va_arg(v,unsigned)); o+=b; break; } default: abort(); } }
    va_end(v); puts(o.c_str()); fflush(stdout);
}
extern "C" int cr_random(void *o,unsigned n) { arc4random_buf(o,n); return 1; }
namespace pairing {
bool load(const char *n,void *to,unsigned k) { const std::string s=slurp(dir+"/"+n); if(s.size()!=k) return false; memcpy(to,s.data(),k); return true; }
void save(const char *n,const void *p,unsigned k) { std::ofstream(dir+"/"+n,std::ios::binary).write((const char*)p,k); }
unsigned certificate(const u8 *&at) { static std::string c; c=slurp(dir+"/cert.p7b"); at=(const u8*)c.data(); return (unsigned)c.size(); }
unsigned sign(const u8 d[20],u8 *to,unsigned room) {
    std::ofstream(dir+"/hash",std::ios::binary).write((const char*)d,20);
    if(system(("openssl pkeyutl -sign -inkey "+dir+"/key.pem -in "+dir+"/hash -out "+dir+"/sig -pkeyopt digest:sha1").c_str())) return 0;
    const std::string s=slurp(dir+"/sig"); if(s.size()>room) return 0; memcpy(to,s.data(),s.size()); return (unsigned)s.size();
}
}
static int layoutFailure() {
    // A phone acknowledges a shrink yet never sends its rectangle or a new picture,
    // then also fails to provide a fresh whole picture. It must not remain touch-locked forever.
    static shared::Area memory;
    static check::Status s;
    assert(shared::touchLayout(shared::Whole,shared::Hidden,0,0));
    assert(!shared::touchLayout(shared::Whole,shared::Hidden,4,6)); // old tile after full-only recovery
    assert(shared::touchLayout(shared::Whole,shared::Hidden,4,5));
    assert(!shared::touchLayout(shared::Whole,shared::Whole,9,5)); // older generation of the right shape
    shared::area=&memory; shared::clear(); session::status=&s;
    int control[2],events[2],video[2];
    assert(!socketpair(AF_UNIX,SOCK_STREAM,0,control) && !socketpair(AF_UNIX,SOCK_STREAM,0,events) &&
           !socketpair(AF_UNIX,SOCK_STREAM,0,video));
    session::owner=&session::lines[0]; session::owner->line=control[0];
    session::events.line=events[0]; session::events.wanted=true;
    session::screen[0].line=video[0]; session::screen[0].wanted=session::screen[0].ready=true; session::screen[0].count=1;
    session::screen[1].line=sock::None; session::screen[1].map=true;
    session::offerTile=true; s.now=1;
    session::resize.reset(shared::Whole);
    session::resize.configuration(shared::Whole); session::mainFrameTag=shared::tag(); session::mainFrameSerial=1;
    memory.place=shared::Tile;
    session::resize.ask(shared::Tile,GetTickCount());
    auto acknowledge=[] {
        session::EventReply r{}; r.code=200; r.id=r.matched=session::resize.seq; r.numbered=true;
        session::resize.reply(r);
    };
    acknowledge();
    assert(session::resize.pending==shared::Tile && memory.confirmed==shared::Whole && memory.viewChanging);
    session::resize.sent=GetTickCount()-session::ReplyMost;
    session::resize.step();
    assert(session::resize.recovering && session::resize.pending==shared::Whole && memory.confirmed==shared::Unknown);
    acknowledge(); // the old full frame is still present, but the recovery requires a new one
    session::resize.sent=GetTickCount()-session::ReplyMost;
    session::resize.step();
    assert(session::events.failure);
    session::checkOwner();
    assert(!session::owner && !s.now && s.ended==1 && !memory.viewChanging);
    ::close(control[1]); ::close(events[1]); ::close(video[1]);
    puts("layout failure recovery: OK");
    return 0;
}
static int videoRecovery() {
    static shared::Area memory;
    static check::Status s;
    shared::area=&memory; shared::clear(); session::status=&s;
    int control[2],events[2],video[2];
    assert(!socketpair(AF_UNIX,SOCK_STREAM,0,control) && !socketpair(AF_UNIX,SOCK_STREAM,0,events) &&
           !socketpair(AF_UNIX,SOCK_STREAM,0,video));
    session::owner=&session::lines[0]; session::owner->line=control[0];
    session::events.line=events[0]; session::events.wanted=true;
    auto &main=session::screen[0];
    main.line=video[0]; main.wanted=main.ready=true; main.count=1; main.pictures=&s.main;
    main.configMask=session::Stream::Configured;         // cached SPS/PPS from its original VideoConfig
    auto &map=session::screen[1];
    map.line=sock::None; map.map=true; map.pictures=&s.map;
    s.now=1; memory.place=shared::Whole;
    session::resize.reset(); // a regular full-screen session
    session::heard=GetTickCount();
    const unsigned epoch=shared::epoch();
    ::close(video[1]); main.read(); session::resize.step();
    assert(main.interruptedAt && main.wanted && main.line==sock::None && memory.viewChanging && shared::epoch()!=epoch);
    session::checkOwner();
    assert(session::owner);
    // A reopened video socket is insufficient until an independently decodable frame arrives.
    assert(!socketpair(AF_UNIX,SOCK_STREAM,0,video));
    main.line=video[0];
    alignas(8) const u8 predicted[]={0,0,0,1,0x41,0,0,0},whole[]={0,0,0,1,0x65,0,0,0};
    main.picture(predicted,5);
    assert(main.interruptedAt && main.lost);
    main.picture(whole,5); session::resize.step();
    assert(!main.interruptedAt && !main.lost && !memory.viewChanging);
    ::close(video[1]); main.read(); session::resize.step();
    main.interruptedAt=GetTickCount()-session::ReplyMost;
    session::heard=GetTickCount(); // clock traffic cannot keep a broken video session alive
    session::checkOwner();
    assert(!session::owner && !s.now && s.ended==1 && !memory.viewChanging);
    ::close(control[1]); ::close(events[1]);
    // Old map data still in the ring is marked with its previous generation.
    map.wanted=true;
    const unsigned old=session::mapEpoch();
    map.picture(whole,5); map.end();
    assert(session::mapEpoch()!=old);
    map.wanted=true; map.picture(whole,5);
    unsigned n,generation;
    assert(session::flow.peek(n,&generation) && n==5 && generation==old);
    session::flow.pop();
    assert(session::flow.peek(n,&generation) && generation==session::mapEpoch());
    session::flow.pop(); assert(!session::flow.peek(n));
    puts("main video and map session recovery: OK");
    return 0;
}
static void resetLines(check::Status &s,shared::Area &memory) {
    using namespace session;
    shared::area=&memory; shared::clear(); status=&s;
    for(auto &d:door) d=sock::None;
    for(auto &l:lines) l.line=sock::None;
    for(auto &v:screen) v.line=sock::None;
    events.line=sock::None; screen[1].map=true;
    screen[0].pictures=&s.main; screen[1].pictures=&s.map;
    screen[0].w=&s.mainWidth; screen[0].h=&s.mainHeight;
    screen[1].w=&s.mapWidth; screen[1].h=&s.mapHeight;
}
static int reviewStreams() {
    using namespace session;
    static shared::Area memory;
    static check::Status s;
    resetLines(s,memory);
    const u8 secret[32]={};
    alignas(8) const u8 key[]={0,0,0,1,0x65,0,0,0};
    auto &main=screen[0]; auto &map=screen[1];
    // Startup must have a bounded deadline even with keepalive/clock traffic.
    // Test no SETUP, SETUP without TCP, and TCP without decoder configuration.
    for(unsigned scenario=0;scenario<3;scenario++) {
        int control[2],event[2],video[2];
        assert(!socketpair(AF_UNIX,SOCK_STREAM,0,control) && !socketpair(AF_UNIX,SOCK_STREAM,0,event));
        owner=&lines[0]; owner->line=control[0]; events.line=event[0]; events.wanted=true;
        s.now=1; memory.place=shared::Whole;
        events.recordAt=GetTickCount()-MainStartMost-1;
        if(scenario) { main.begin(secret,"44"); main.interruptedAt=events.recordAt; }
        if(scenario==2) {
            assert(!socketpair(AF_UNIX,SOCK_STREAM,0,video)); main.line=video[0]; main.count=1;
            main.picture(key,5); assert(!main.ready);         // IDR without SPS/PPS cannot start a decoder
        }
        resize.reset(); resize.step();
        assert(memory.viewChanging && resize.paused());
        heard=GetTickCount(); checkOwner();
        assert(!owner && !s.now && !memory.viewChanging);
        ::close(control[1]); ::close(event[1]); if(scenario==2) ::close(video[1]);
    }
    int control[2],event[2],video[2],instrument[2];
    assert(!socketpair(AF_UNIX,SOCK_STREAM,0,control) && !socketpair(AF_UNIX,SOCK_STREAM,0,event) &&
           !socketpair(AF_UNIX,SOCK_STREAM,0,video) && !socketpair(AF_UNIX,SOCK_STREAM,0,instrument));
    owner=&lines[0]; owner->line=control[0]; owner->c.begin(secret,"Control-Salt","r","w");
    events.line=event[0]; events.wanted=true; events.recordAt=GetTickCount()|1;
    main.line=video[0]; main.count=1; main.wanted=main.ready=true; main.configMask=Stream::Configured;
    s.now=1; memory.place=shared::Whole; resize.reset();
    const unsigned old=shared::epoch(); memory.drawnEpoch=old;
    static plist::Writer command; u8 body[256];
    Node *root=command.dict(),*streams=command.set(root,"streams",command.array());
    command.set(command.add(streams,command.dict()),"type",110u);
    Request teardown{}; teardown.method="TEARDOWN"; teardown.methodSize=8; teardown.path="/1"; teardown.pathSize=2;
    teardown.body=body; teardown.size=command.finish(root,body,sizeof body);
    assert(owner->handle(teardown));
    assert(s.now && !main.ready && !main.wanted && main.line==sock::None && shared::epoch()!=old && !memory.drawnEpoch && memory.viewChanging);
    ::close(video[1]);
    memory.place=shared::Hidden; main.interruptedAt=GetTickCount()-60000; heard=GetTickCount(); checkOwner();
    assert(owner && s.now);                               // a hidden central screen can keep the map session
    memory.place=shared::Whole;
    // Another SETUP creates a new epoch, cannot reuse its old frame or finger,
    // and continues the recovery deadline instead of postponing it indefinitely.
    const unsigned waiting=main.interruptedAt;
    assert(!socketpair(AF_UNIX,SOCK_STREAM,0,video)); main.begin(secret,"45"); main.line=video[0]; main.configMask=Stream::Configured;
    assert(main.interruptedAt==waiting && !main.ready);
    main.picture(key,5); resize.step(); assert(main.ready && !memory.viewChanging);
    // A lost instrument stream invalidates the displayed epoch and starts a
    // fresh, bounded showUI retry even when the previous stream had pictures.
    map.line=instrument[0]; map.wanted=map.ready=true; map.count=7; map.configMask=Stream::Configured;
    mapTries=4; mapAsked=GetTickCount()-60000;
    const unsigned mapOld=mapEpoch(); ::close(instrument[1]); map.read();
    assert(!map.ready && map.mapRetry && mapEpoch()!=mapOld && wantMap);
    heard=GetTickCount(); const unsigned cseq=events.cseq; step(0);
    assert(owner && mapTries==1 && events.cseq>cseq);
    for(unsigned i=0;i<5;i++) { mapAsked=GetTickCount()-6000; heard=GetTickCount(); step(0); }
    assert(owner && mapTries==4);
    assert(!socketpair(AF_UNIX,SOCK_STREAM,0,instrument)); map.line=instrument[0]; map.picture(key,5);
    assert(map.ready && !map.interruptedAt);
    endSession(); lines[0].end(); ::close(control[1]); ::close(event[1]); ::close(video[1]); ::close(instrument[1]);
    puts("main startup, explicit teardown and instrument reconnect: OK"); return 0;
}
static int mapWatchdog() {
    using namespace session;
    static shared::Area memory; static check::Status s;
    resetLines(s,memory);
    int event[2],instrument[2];
    assert(!socketpair(AF_UNIX,SOCK_STREAM,0,event) && !socketpair(AF_UNIX,SOCK_STREAM,0,instrument));
    events.line=event[0]; events.wanted=true; s.now=1;
    auto &map=screen[1];
    const u8 key[]={0,0,0,1,0x65};
    map.line=instrument[0]; map.wanted=true; map.configMask=Stream::Configured;
    map.picture(key,sizeof key); assert(map.ready && map.frameSerial==1);
    const unsigned start=map.frameAt,epoch=mapEpoch(),sent=events.cseq;
    // Main/control activity must never make a silent map look healthy.
    heard=start+MapIdle;
    watchMapTraffic(heard); assert(map.probeAt && events.cseq==sent+1 && map.ready);
    map.activityAt=map.probeAt+MapProbeWait;   // a keepalive alone is insufficient
    watchMapTraffic(map.activityAt);
    assert(mapStalled && !map.ready && map.line==sock::None && map.mapRetry && mapEpoch()!=epoch);
    ::close(instrument[1]);

    // Reopening the socket and obtaining a usable picture completes a probe.
    assert(!socketpair(AF_UNIX,SOCK_STREAM,0,instrument)); map.line=instrument[0];
    map.picture(key,sizeof key); assert(map.ready && map.frameSerial==1);
    const unsigned later=map.frameAt+MapFrameCheck;
    map.activityAt=later; watchMapTraffic(later); assert(map.probeAt);
    map.picture(key,sizeof key); assert(!map.probeAt && map.frameSerial==2);

    // Incoming pictures are insufficient if the decoder stops presenting.
    unsigned e=mapEpoch(),t=GetTickCount();
    watchMapPresentation(e,1,t); assert(!mapStalled);
    map.picture(key,sizeof key); watchMapPresentation(e,1,t+10);
    watchMapPresentation(e,2,t+MapRenderWait+10); assert(map.ready && !mapStalled);
    for(unsigned i=0;i<MapRenderMost;i++) {
        if(i) {
            ::close(instrument[1]); assert(!socketpair(AF_UNIX,SOCK_STREAM,0,instrument));
            map.line=instrument[0]; map.picture(key,sizeof key); assert(map.ready);
        } else map.picture(key,sizeof key);
        e=mapEpoch(); t+=MapRenderWait+100;
        watchMapPresentation(e-1,2,t);
        watchMapPresentation(e-1,2,t+MapRenderWait);
        assert(mapStalled && !map.ready && mapRenderFailures==i+1);
        watchMapPresentation(e-1,2,t+MapRenderWait+1);
    }
    assert(mapSuspended && !map.mapRetry && !map.wanted && mapTries==4);
    endSession(); ::close(instrument[1]); ::close(event[1]);
    assert(!mapSuspended && !mapStalled);
    puts("map watchdog: isolated silence, keepalive, recovery and missing presentation: OK"); return 0;
}
static int reviewReplies() {
    using namespace session;
    static shared::Area memory; static check::Status s; resetLines(s,memory);
    replies.clear(); restartMapZoom();
    zoomSeq=10; cluster::zoomStarted(cluster::Nearer); replies.sent(10); replies.sent(11);
    auto receive=[](const char *text) {
        Request r{}; unsigned n=0;
        assert(parse((const u8*)text,strlen(text),r,n)==1);
        auto reply=takeReply(r); mapReply(reply.matched,reply.code); return reply;
    };
    assert(!receive("RTSP/1.0 200 OK\r\nContent-Length: 0\r\n\r\n").matched);
    assert(zoomSeq==10 && cluster::zoomAcknowledged==cluster::Middle);
    assert(receive("RTSP/1.0 200 OK\r\nCSeq: 10\r\n\r\n").matched==10);
    assert(!zoomSeq && cluster::zoomAcknowledged==cluster::Middle+1);
    assert(!receive("RTSP/1.0 200 OK\r\nCSeq: 10\r\n\r\n").matched);
    zoomSeq=12; zoomAt=GetTickCount()-ReplyMost; cluster::zoomStarted(cluster::Nearer); replies.sent(12);
    assert(!receive("RTSP/1.0 200 OK\r\n\r\n").matched); expireMapReplies(GetTickCount());
    assert(!zoomSeq && cluster::zoomUnknown && cluster::due(10,GetTickCount())!=cluster::Nearer);
    puts("unnumbered event reply isolation: OK"); return 0;
}
static int reviewResolution(const char *work) {
    using namespace session;
    static shared::Area memory; static check::Status s; resetLines(s,memory);
    dir=work; cluster::home=L"";
    auto dimension=[](unsigned n,const char *field) {
        plist::Reader p; assert(p.open(message,n)); const auto displays=p.get(p.root(),"displays");
        for(unsigned i=0;i<p.items(displays);i++) { const auto d=p.item(displays,i); if(p.small(p.get(d,"type"))==111) return p.small(p.get(d,field)); }
        return 0u;
    };
    auto width=[&](unsigned n) { return dimension(n,"widthPixels"); };
    int old[2],next[2]; assert(!socketpair(AF_UNIX,SOCK_STREAM,0,old) && !socketpair(AF_UNIX,SOCK_STREAM,0,next));
    std::ofstream(dir+"/map-view",std::ios::binary).write("ADBDA2",6);
    cluster::read(); cluster::activate(cluster::now); owner=&lines[0]; owner->line=old[0]; s.now=1;
    const unsigned original=owner->describe();
    assert(width(original)==960 && dimension(original,"widthPhysical")==210 && dimension(original,"heightPhysical")==158);
    std::ofstream(dir+"/map-view",std::ios::binary).write("ADBCF2",6); memory.mapAsk++;
    bool reconnect=false; assert(cluster::readActive(reconnect) && reconnect && cluster::width()==960);
    assert(dimension(owner->describe(),"widthPhysical")==210);
    lines[1].line=next[0]; assert(width(lines[1].describe())==800 && cluster::width()==960 && width(owner->describe())==960);
    std::ofstream(dir+"/map-view",std::ios::binary).write("ADBBF2",6); memory.mapAsk++;
    static plist::Writer build; u8 body[256]; Request r{}; r.body=body; r.size=build.finish(build.dict(),body,sizeof body);
    assert(lines[1].session(r) && owner==&lines[1] && cluster::width()==800);
    assert(cluster::readActive(reconnect) && reconnect && cluster::width()==800);
    assert(width(owner->describe())==800);
    lines[1].end(); ::close(old[1]); ::close(next[1]);
    puts("per-control-line instrument geometry: OK"); return 0;
}
int main(int n,char **a) {
    if(n==2 && !strcmp(a[1],"--layout-failure")) return layoutFailure();
    if(n==2 && !strcmp(a[1],"--video-recovery")) return videoRecovery();
    if(n==2 && !strcmp(a[1],"--review-streams")) return reviewStreams();
    if(n==2 && !strcmp(a[1],"--map-watchdog")) return mapWatchdog();
    if(n==2 && !strcmp(a[1],"--review-replies")) return reviewReplies();
    if(n==3 && !strcmp(a[1],"--review-resolution")) return reviewResolution(a[2]);
    static check::Status s; signal(SIGPIPE,SIG_IGN);
    dir=a[1];
    sock::four=getenv("FOUR")!=0;
    if(!pairing::begin() || !session::openDoors()) return 2;
    shared::area=new shared::Area(); shared::clear();
    cluster::home=L"";
    const std::string scenario=getenv("LIVE_TILE") ? getenv("LIVE_TILE") : "";
    const bool tileMode=!scenario.empty(),early=scenario=="early";
    session::begin(s,tileMode);
    shared::area->place=shared::Whole;
    bool moved=false,homeSeen=false,secondMove=false,projecting=true;
    unsigned expansions=0;
    const bool watchMap=getenv("CLUSTER_ZOOM")!=0;
    shared::area->theme=watchMap?shared::Dark:shared::Light;
    bool themeChanged=false;
    std::string mapSettings=watchMap ? slurp(dir+"/map-view") : "";
    printf("port %u\n",session::port[0]); fflush(stdout);
    const unsigned begun=GetTickCount();
    while(GetTickCount()-begun<(unsigned)atoi(a[2])*1000) {
        session::step(20);
        if(s.main && !themeChanged) { shared::area->theme=watchMap?shared::Light:shared::Dark; themeChanged=true; }
        if(watchMap) {
            const std::string settings=slurp(dir+"/map-view");
            if(settings.size()>=cluster::Song && settings.size()<=cluster::Count+2 && settings!=mapSettings) {
                mapSettings=settings;
                __atomic_add_fetch(&shared::area->mapAsk,1u,__ATOMIC_RELEASE);
            }
        }
        if(tileMode && s.map && !moved && cluster::refreshes==cluster::Refreshes) { shared::area->place=shared::Tile; moved=true; }
        if(shared::area->confirmed && s.map) {
            // Grant the first expansion late in the early scenario. Its second expansion is cancelled.
            if(shared::area->expand && (!early || (!expansions && shared::area->confirmed==shared::Whole))) {
                if(early) { assert(session::resize.early==shared::Whole && !session::resize.pending); puts("ACK before HMI"); }
                puts("dock asks for full"); shared::area->expand=0; shared::area->place=shared::Whole;
                ++expansions;
            }
        }
        if(session::carWanted) {
            session::carWanted=0;
            if(tileMode && expansions && !homeSeen) {
                // CN opens its app page at the current size, without requesting a half-screen layout.
                assert(shared::area->place==shared::Whole && !session::resize.early && !session::resize.pending);
                puts("dock asks for Home"); homeSeen=true; projecting=false;
            } else puts("car icon asks for the app");
        }
        if(homeSeen && !secondMove) {
            const std::string path=dir+"/radio-tile";
            if(FILE *f=fopen(path.c_str(),"r")) {
                fclose(f); remove(path.c_str());
                puts("radio moves to tile again"); shared::area->place=shared::Tile; secondMove=projecting=true;
            }
        }
        // Pretend the decoder has drawn the latest frame for a visible granted rectangle.
        // In the render scenario the second shrink's decoded frame never reaches the renderer.
        if(tileMode && s.now && projecting && shared::mainVideo(shared::area->place,shared::area->confirmed).decode) {
            shared::area->viewingAt=GetTickCount()|1;
            if((session::mainFrameTag&3)==shared::area->place && !(scenario=="render" && secondMove)) {
                shared::area->drawnTag=session::mainFrameTag;
                shared::area->drawnEpoch=shared::epoch();
            }
        } else shared::area->viewingAt=shared::area->drawnTag=shared::area->drawnEpoch=0;
        if(s.main && !shared::area->fingers && (shared::keyTicket()&1)) {
            for(unsigned v:{100u|200u<<10|1u<<20,300u|500u<<10|3u<<20,310u|510u<<10|3u<<20,310u|510u<<10,120u|220u<<10|1u<<20,600u|400u<<10|1u<<20|1u<<23}) shared::touch(v);
            shared::area->wantMain=1;
            for(unsigned key:{3u,4u,5u}) {
                assert(shared::press(key,shared::keyTicket()));
                assert(shared::pressQt(key,shared::keyTicket()));
            }
        }
        auto &a=*shared::area; if(shared::Microphone::rate(a.mic.ticket())==44100 && !a.mic.in) { const unsigned ticket=a.mic.ticket(); unsigned at=0; assert(a.mic.writable(ticket,at)>=1000); for(unsigned i=0;i<1000;i++) a.mic.data[(at+i)%shared::Microphone::Size]=(short)i; a.mic.commit(ticket,at+1000); a.taken=1; session::patience=700; }  static unsigned since_; if(a.taken==1 && !a.returned) { if(!since_) since_=GetTickCount(); if(GetTickCount()-since_>300) a.returned=1; } if(a.returned==1 && a.taken==1 && session::sound_==session::Theirs) a.taken=2; if(a.taken==2 && session::sound_==session::Taken) { a.taken=3; shared::press(3,shared::keyTicket()); } if(FILE *f=fopen((dir+"/stop").c_str(),"r")) { fclose(f); break; } }
    session::finish();
    if(session::contact[0].down || session::contact[1].down) { puts("a finger stays down"); return 3; }
    std::ofstream(dir+"/sound",std::ios::binary).write((const char*)shared::area->sound[0].data,7680);
    if(watchMap) {
        const auto &directions=shared::area->sound[1];
        printf("directions retained: turn %u first %u samples %u\n",directions.turn,directions.first,directions.in);
        std::ofstream(dir+"/directions",std::ios::binary).write((const char*)directions.data,960*sizeof(short));
    }
    // What the two decoders would be given
    { std::ofstream o(dir+"/map.h264",std::ios::binary); unsigned n; while(const u8 *p=session::flow.peek(n)) { o.write((const char*)p,n); session::flow.pop(); } }
    { std::ofstream o(dir+"/main.h264",std::ios::binary); static u8 work[projection::LiveInput::Room+projection::Queue::Capacity]; static projection::LiveInput in(work); in.attach(shared::area);
      for(unsigned t=0;t<4000;t+=2) if(in.step(t)) { o.write((const char*)in.data,in.size); in.prepared=false; } printf("main input %d x %d, lost %u\n",in.w,in.h,in.queue.lost); }
    printf("status paired %u verified %u chip %x session %u offers %u live %u events %u main %u %ux%u map %u %ux%u broken %u audio %u ended %u clock %u\n",
        s.paired,s.verified,s.chip,s.session,s.offers,s.live,s.events,s.main,s.mainWidth,s.mainHeight,s.map,s.mapWidth,s.mapHeight,s.broken,s.audio,s.ended,session::clock_.set);
}
