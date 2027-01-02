#pragma once
// A CarPlay session as the car's side: the control line (RTSP), the line of events, the
// clock and the two screens. After LIVI (stack.rs and its parts, info.rs, hid.rs, timing.rs,
// livi-screen-stream). The pictures of the main screen go to the app through shared.h, those
// of the map to the decoder of this program. Sound goes to the app the same way, and
// the microphone comes from it.
#include "sock.h"
#include "plist.h"
#include "pairing.h"
#include "shared.h"
#include "copy.h"
#include "flow.h"
#include "icon.h"
#include "cluster.h"
#include "h264.h"
namespace session {
using sock::S; using sock::None; using sock::Address;
using plist::Big; using plist::Ref; using plist::Node;
enum : unsigned { Control=0, Events, Screen, Map, Clock, Alive, Sound, Doors=Sound+6 };
static S door[Doors];
static unsigned port[Doors];
static check::Status *status;
static unsigned heard;                                    // when the phone last said something
static const char MainId[]="4d6f1f5e-5a0c-4c57-9d5b-0c1b7e2a0001",MapId[]="4d6f1f5e-5a0c-4c57-9d5b-0c1b7e2a0002";
// What the phone draws for the driver display is left to the phone (cluster.h: the driver's choices).
static const char ListType[]="application/x-apple-binary-plist";
enum : unsigned { Width=shared::MainWidth, Height=shared::MainHeight };
static bool openDoors() {
    for(unsigned base=appid::ListenFirst;base<appid::ListenEnd;base+=20) {
        unsigned i=0;
        for(;i<Doors;i++) if((door[i]=sock::door(port[i]=base+i,i>=Clock))==None) break;
        if(i==Doors) return true;
        ihu_log(L"[net] door %u: %d",base+i,sock::fault());
        while(i) { sock::close(door[--i]); door[i]=None; }
    }
    return false;
}
static void closeDoors() { for(S &s:door) { sock::close(s); s=None; } }
// ---- the clock: seconds since 1900 and a fraction, moved to the phone's
static struct { Big offset,asked; bool set; S out; Address phone; unsigned last; } clock_;
static Big now() {
    static unsigned last; static Big turns;
    const unsigned t=GetTickCount();
    if(t<last) turns+=1;
    last=t;
    // 2^32 ms are 4294967 s and 296 ms
    const unsigned high=(unsigned)turns,ms=t%1000+high*296;
    return ((Big)(t/1000+high*4294967u+ms/1000)<<32|(Big)(ms%1000*4294967u))+clock_.offset;
}
static void putBig(u8 *p,Big v) { for(int i=0;i<8;i++) p[i]=(u8)(v>>(56-8*i)); }
static Big getBig(const u8 *p) { Big v=0; for(int i=0;i<8;i++) v=v<<8|p[i]; return v; }
static void askTime() {
    u8 p[32]={0x80,210,0,7};
    clock_.last=GetTickCount();
    putBig(p+24,clock_.asked=now());
    sock::sendTo(door[Clock],p,32,clock_.phone);
}
static void onTime() {
    static u8 p[512];
    Address from;
    const int n=sock::receiveFrom(door[Clock],p,sizeof p,from);
    if(n<32 || p[0]!=0x80 || !clock_.phone.b[0] || !sock::same(from,clock_.phone) ||
       memcmp(from.b+2,clock_.phone.b+2,2)) return;
    if(p[1]==210) {
        heard=GetTickCount();
        u8 a[32]={0x80,211,0,7};
        memcpy(a+8,p+24,8);
        putBig(a+16,now()); putBig(a+24,now());
        sock::sendTo(door[Clock],a,32,from);
    } else if(p[1]==211 && clock_.asked && getBig(p+8)==clock_.asked) {
        heard=GetTickCount();
        const long long d=(long long)(getBig(p+16)-clock_.asked)/2+(long long)(getBig(p+24)-now())/2;
        clock_.offset+=(Big)(clock_.set ? d/8 : d);
        if(!clock_.set) ihu_log(L"[clock] set by the phone");
        clock_.set=true; clock_.asked=0;
    }
}
// ---- a screen: 128 bytes of head, then a picture or the settings of the decoder
enum : unsigned { MostPicture=1536*1024, MostSettings=512 };
static projection::Flow<(4u<<20)> flow;                   // the map, on its way to the decoder
static unsigned wantMap,mainFrameTag,mainFrameSerial; // the latest main access unit accepted into the queue
static unsigned mapGeneration;
static unsigned mapEpoch() { return __atomic_load_n(&mapGeneration,__ATOMIC_ACQUIRE); }
alignas(8) static u8 unit[MostSettings+MostPicture];
// The size of the picture out of a sequence parameter set, which comes without a start code.
static bool size(const u8 *s,unsigned n,unsigned &w,unsigned &h) {
    static u8 coded[3+MostSettings]={0,0,1};
    if(n>MostSettings) return false;
    memcpy(coded+3,s,n);
    const auto z=projection::pictureSize(coded,3+n);
    if(!z.w || !z.h) return false;
    w=(unsigned)z.w; h=(unsigned)z.h;
    return true;
}
static void viewConfig(const u8 *header);
struct Stream {
    u8 set[MostSettings]; unsigned setSize,configMask; bool fresh,lost;    // lost: wait for an independently decodable picture
    S line; bool wanted; u8 key[32]; unsigned long long count; unsigned n; u8 buf[128+MostPicture];
    unsigned interruptedAt; bool invalid,ready,rejoining,mapRetry;
    unsigned activityAt,frameAt,frameSerial,probeAt;       // instrument stream only; other traffic cannot refresh it
    unsigned *pictures,*w,*h; bool map;
    enum : unsigned { Configured=projection::NalSps|projection::NalPps };
    void activity() { if(map) activityAt=GetTickCount()|1; }
    void forgetActivity() { activityAt=frameAt=frameSerial=probeAt=0; }
    void interrupt(bool keepLayout) {
        rejoining|=ready;
        if(map) mapRetry|=ready;
        ready=false; lost=true;
        if(!interruptedAt) interruptedAt=GetTickCount()|1;
        if(map) { forgetActivity(); __atomic_add_fetch(&mapGeneration,1u,__ATOMIC_RELEASE); wantMap=1; }
        else {
            const unsigned shape=keepLayout ? shared::tag()&3 : 0;
            shared::clear(true); shared::configuration(shape);
            mainFrameTag=0;
            __atomic_store_n(&shared::area->wantMain,1u,__ATOMIC_RELEASE);
        }
    }
    void end(bool interrupted=false) {
        if(interrupted) interrupt(false);
        if(!interrupted && map && (wanted || line!=None)) __atomic_add_fetch(&mapGeneration,1u,__ATOMIC_RELEASE);
        sock::close(line); line=None; wanted=false; n=0; count=0; setSize=configMask=0;
        fresh=invalid=ready=false;
        forgetActivity();
        if(!interrupted) { lost=rejoining=mapRetry=false; interruptedAt=0; }
        if(!map) mainFrameTag=0;
    }
    void begin(const u8 *shared,const char *id) {
        char salt[64]="DataStream-Salt";
        unsigned k=15;
        for(;*id && k<63;) salt[k++]=*id++;
        salt[k]=0;
        const bool recovering=rejoining||ready,retry=mapRetry||(map&&ready);
        const unsigned waiting=interruptedAt;
        end();
        pairing::derive(key,shared,32,salt,"DataStream-Output-Encryption-Key");
        wanted=lost=true; rejoining=recovering; mapRetry=retry;
        interruptedAt=waiting ? waiting : GetTickCount()|1;
    }
    void settings(const u8 *b,unsigned size_) {
        // avcC, as it is or inside of its box
        for(unsigned at=0;at+4<size_ && at<200;at++) if(!memcmp(b+at,"avcC",4)) { b+=at+4; size_-=at+4; break; }
        if(size_<8 || b[0]!=1) { ihu_log(L"[screen] %s: settings of %u bytes, not H.264",map?L"map":L"main",size_); return; }
        if((b[4]&3)!=3) ihu_log(L"[screen] lengths of %u bytes",(b[4]&3)+1u);
        unsigned at=6,used=0,mask=0,width=0,height=0;
        u8 config[MostSettings];
        for(unsigned which=0,sets=b[5]&31;which<2;which++) {
            for(;sets;sets--) {
                if(at+2>size_) return;
                const unsigned k=b[at]<<8|b[at+1];
                at+=2;
                if(at+k>size_) return;
                if(!k || used+4+k>MostSettings) return;
                if(!which && (b[at]&31)==7 && size(b+at,k,width,height)) mask|=projection::NalSps;
                if(which && (b[at]&31)==8) mask|=projection::NalPps;
                config[used]=config[used+1]=0; config[used+2]=(u8)(k>>8); config[used+3]=(u8)k;
                memcpy(config+used+4,b+at,k); used+=4+k;
                at+=k;
            }
            if(!which) { if(at>=size_) return; sets=b[at++]; }
        }
        if(mask!=Configured) return;
        memcpy(set,config,used); setSize=used; configMask=mask;
        if(w && h) { *w=width; *h=height; }
        ihu_log(L"[screen] %s: H.264 profile %u, %u x %u",map?L"map":L"main",b[1],width,height);
        fresh=true; activity();
    }
    void picture(const u8 *p,unsigned k) {
        if(pictures && !(*pictures)++) ihu_log(L"[screen] %s: the first picture, %u bytes",map?L"map":L"main",k);
        bool whole=false,coded=false;
        unsigned inlineSize=0,inlineMask=0,width=0,height=0;
        u8 config[MostSettings];
        for(unsigned at=0;at<k;) {
            if(k-at<5) return;
            const unsigned part=(unsigned)p[at]<<24|p[at+1]<<16|p[at+2]<<8|p[at+3];
            if(!part || part>k-at-4) return;
            const unsigned type=p[at+4]&31;
            if(type>=1 && type<=5) coded=true;
            if(type==5) whole=true;
            if((type==8 || (type==7 && size(p+at+4,part,width,height))) && inlineSize+4+part<=MostSettings) {
                inlineMask|=1u<<type;
                memcpy(config+inlineSize,p+at,4+part); inlineSize+=4+part;
            }
            at+=4+part;
        }
        // Some phones include SPS/PPS in the video instead of (or as well as)
        // VideoConfig. Keep them even while we wait for an IDR after a break.
        if(inlineMask&projection::NalSps) {
            memcpy(set,config,inlineSize); setSize=inlineSize; configMask=inlineMask;
            if(w && h) { *w=width; *h=height; }
            fresh=true;
        } else if((inlineMask&projection::NalPps) && (configMask&projection::NalSps) &&
                  !(configMask&projection::NalPps) && setSize+inlineSize<=MostSettings) {
            memcpy(set+setSize,config,inlineSize); setSize+=inlineSize; configMask|=projection::NalPps; fresh=true;
        }
        const bool startable=whole && (configMask&Configured)==Configured;
        if(lost && !startable) { if(map) wantMap=1; else shared::area->wantMain=1; return; }
        // Every whole picture brings the settings, so that the decoder can start at each.
        const unsigned front=(whole || fresh) && inlineMask!=Configured ? setSize : 0;
        memcpy(unit,set,front); memcpy(unit+front,p,k);
        if(!map) {
            if(shared::put(unit,front+k)) {
                fresh=lost=false;
                if(coded && (ready || startable)) { ready=true; interruptedAt=0; rejoining=false; mainFrameTag=shared::tag(); ++mainFrameSerial; }
            }
            else { lost=true; shared::area->wantMain=1; ihu_log(L"[screen] main: a picture of %u bytes is left out",k); }
            return;
        }
        if(!projection::startCodes(unit,front+k,front+k)) return;
        lost=!flow.put(unit,front+k,mapEpoch());
        if(lost) wantMap=1;
        else {
            fresh=false;
            if(coded && (ready || startable)) {
                ready=true; interruptedAt=0; rejoining=false;
                activity(); frameAt=activityAt; ++frameSerial; probeAt=0;
            }
        }
    }
    void disconnected() {
        sock::close(line); line=None; n=0; fresh=true;
        interrupt(true);                                 // allow the phone to reopen or SETUP this stream
    }
    void read() {
        const int got=sock::receive(line,buf+n,sizeof buf-n);
        if(got<=0) {
            ihu_log(L"[screen] %s: closed by the phone",map?L"map":L"main");
            disconnected();
            return;
        }
        n+=(unsigned)got;
        unsigned at=0;
        while(n-at>=128) {
            u8 *m=buf+at;
            const unsigned body=m[0]|m[1]<<8|m[2]<<16|(unsigned)m[3]<<24;
            if(body>MostPicture) { ihu_log(L"[screen] %s: a picture of %u bytes",map?L"map":L"main",body); end(true); invalid=true; return; }
            if(n-at<128+body) break;
            if(m[4]==1) { heard=GetTickCount(); if(!map) viewConfig(m); if(body) settings(m+128,body); }
            else if(m[4]==0 && body>=16) {
                u8 nonce[8];
                pairing::counter(nonce,count);
                if(cr_open(key,nonce,m,128,m+128,body-16,m+128+body-16)) { heard=GetTickCount(); activity(); count++; picture(m+128,body-16); }
                else if(!status->broken++) ihu_log(L"[screen] %s: a picture cannot be opened",map?L"map":L"main");
            } else if(m[4]==2 && !body) { heard=GetTickCount(); activity(); }
            at+=128+body;
        }
        memmove(buf,buf+at,n-at); n-=at;
    }
};
static Stream screen[2];
// ---- what the car says about itself
static plist::Writer w;
static u8 message[24576];
static Node *resource(unsigned id) {
    Node *r=w.dict();
    w.set(r,"resourceID",id); w.set(r,"transferType",1u); w.set(r,"transferPriority",100u);
    w.set(r,"takeConstraint",100u); w.set(r,"borrowConstraint",100u); w.set(r,"unborrowConstraint",100u);
    return r;
}
static void state(Node *to,unsigned id) { Node *s=w.add(to,w.dict()); w.set(s,"appStateID",id); if(id==1) w.set(s,"speechMode",w.minusOne()); else w.set(s,"state",w.truth(false)); }
static void format(Node *to,unsigned type,const char *name,unsigned out,unsigned in) {
    Node *f=w.add(to,w.dict());
    w.set(f,"type",type); w.set(f,"audioType",name); w.set(f,"audioOutputFormats",out); if(in) w.set(f,"audioInputFormats",in);
}
static void latency(Node *to,unsigned type,const char *name) {
    Node *l=w.add(to,w.dict());
    w.set(l,"type",type); w.set(l,"inputLatencyMicros",0u); w.set(l,"outputLatencyMicros",0u); if(name) w.set(l,"audioType",name);
}
static Node *area(unsigned x,unsigned y,unsigned wide,unsigned high) {
    Node *a=w.dict();
    w.set(a,"widthPixels",wide); w.set(a,"heightPixels",high); w.set(a,"originXPixels",x); w.set(a,"originYPixels",y);
    return a;
}
static bool offerTile,clusterDark;
static void display(Node *to,bool map,bool dark,const cluster::Settings &settings) {
    Node *d=w.add(to,w.dict());
    const bool multiple=offerTile && !map;
    const unsigned wide=map?cluster::width(settings):Width,high=map?cluster::of(480,settings):Height;
    w.set(d,"uuid",map?MapId:MainId); w.set(d,"type",map?111u:110u); w.set(d,"maxFPS",map ? 30u : 60u);
    w.set(d,"widthPixels",wide); w.set(d,"heightPixels",high);
    w.set(d,"widthPhysical",map?cluster::physicalWidth(settings):129u);
    w.set(d,"heightPhysical",map?cluster::physicalHeight(settings):148u);
    if(map) {
        // Describe a dedicated instrument cluster, as in VoCao WH/V75's AMap field tests.
        w.set(d,"features",0u);
        w.set(d,"uid",MapId); w.set(d,"name","Instrument Cluster");
        w.set(d,"nightMode",w.truth(dark));
        w.add(w.set(d,"properties",w.array()),w.text("Instrument Cluster"));
        w.set(d,"cornerMasks",0u); w.set(d,"limitedUI",0u); w.set(d,"limitedUIElements",w.array());
    } else {
        w.set(d,"features",10u); w.set(d,"primaryInputDevice",1u);
        w.set(d,"cornerMasks",w.truth(false));
    }
    Node *adjacent=w.set(d,"adjacentViewAreas",w.array());
    if(multiple) w.add(adjacent,w.number(1));
    w.set(d,"uiAppearanceMode",dark?1u:0u); w.set(d,"uiAppearanceSetting",0u); w.set(d,"mapAppearanceMode",dark?1u:0u); w.set(d,"mapAppearanceSetting",0u);
    // The driver's display has a narrower safe area for cards and map focus between the gauges.
    Node *areas=w.set(d,"viewAreas",w.array());
    for(unsigned i=0;i<(multiple ? 2u : 1u);i++) {
        const unsigned h=i ? (unsigned)shared::TileHeight : high;
        Node *v=w.add(areas,area(0,0,wide,h));
        // The tile picture fills the 748 x 504 view area, so the phone draws the whole UI and keeps the whole screen's own scale;
        // the radio still takes the touches in the upper TileTop lines, where the picture has no controls anyway.
        const auto bounds=cluster::safeArea(settings);
        Node *safe=w.set(v,"safeArea",map ? area(bounds.x,bounds.y,bounds.w,bounds.h) : area(0,0,wide,h));
        // With true the phone rounds the corners no longer, and not on the whole screen afterwards either (its own log, logi68)
        if(!map) {
            w.set(safe,"drawUIOutsideSafeArea",w.truth(false));
            w.set(v,"viewAreaTransitionControl",w.truth(multiple)); w.set(v,"viewAreaSupportsFocusTransfer",w.truth(false));
        }
    }
    w.set(d,"initialViewArea",0u);
    if(map) w.set(d,"initialURL",cluster::url(settings));
}
#define FINGER(Across) 0x05,0x0d,0x09,0x22,0xa1,0x02,0x09,0x38,0x75,0x08,0x95,0x01,0x81,0x02,0x15,0x00,0x25,0x01,0x09,0x33,0x75,0x01,0x95,0x01,0x81,0x02,0x95,0x07,0x81,0x03, \
    0x05,0x01,0x26,(Across)&255,(Across)>>8,0x09,0x30,0x75,0x10,0x95,0x01,0x81,0x02,0x26,Height&255,Height>>8,0x09,0x31,0x81,0x02,0xc0
static const u8 Touch[]={0x05,0x0d,0x09,0x04,0xa1,0x01,FINGER(Width),FINGER(Width),0xc0};
#undef FINGER
static const u8 Media[]={0x05,0x0c,0x09,0x01,0xa1,0x01,0x15,0x00,0x25,0x06,0x05,0x0c,0x0a,0x00,0x00,0x0a,0xb0,0x00,0x0a,0xb1,0x00,0x0a,0xcd,0x00,0x0a,0xb5,0x00,0x0a,0xb6,0x00,0x0a,0x9e,
    0x02,0x75,0x08,0x95,0x01,0x81,0x00,0xc0};
static void device(Node *to,const char *id,const char *name,const u8 *d,unsigned n) {
    Node *h=w.add(to,w.dict());
    w.set(h,"hidProductID",1u); w.set(h,"hidVendorID",2u); w.set(h,"hidCountryCode",0u); w.set(h,"uuid",id); w.set(h,"name",name);
    w.set(h,"displayUUID",MainId); w.set(h,"hidDescriptor",w.data(d,n));
}
static char macText[18];
static void makeMac() { const char *h="0123456789ABCDEF"; for(int i=0;i<6;i++) { macText[3*i]=h[pairing::me.mac[i]>>4]; macText[3*i+1]=h[pairing::me.mac[i]&15]; macText[3*i+2]=i<5?':':0; } }
static const char Name[]=APP_NAME,Version[]="950.7.1";
static const Big Features=0x6144540380ull;
static unsigned info(const cluster::Settings &settings,bool mapDark) {
    w.clear();
    Node *r=w.dict();
    w.set(r,"sourceVersion",Version); w.set(r,"features",w.number(Features)); w.set(r,"statusFlags",4u);
    w.set(r,"model",Name); w.set(r,"manufacturer",Name); w.set(r,"deviceID",macText);
    w.add(w.set(r,"bluetoothIDs",w.array()),w.text(macText));
    const bool dark=shared::theme()==shared::Dark;
    w.set(r,"name",Name); w.set(r,"nightMode",w.truth(dark)); w.set(r,"rightHandDrive",w.truth(false));
    w.set(r,"keepAliveLowPower",w.truth(true)); w.set(r,"keepAliveSendStatsAsBody",w.truth(false));
    Node *m=w.set(r,"modes",w.dict());
    Node *a=w.set(m,"resources",w.array());
    w.add(a,resource(1)); w.add(a,resource(2));
    a=w.set(m,"initialPermanentEntity",w.array());
    Node *e=w.add(a,w.dict());
    w.set(e,"permanentEntity",2u); w.set(e,"resourceID",1u); w.set(e,"takeConstraint",100u); w.set(e,"borrowConstraint",100u);
    e=w.add(a,w.dict());
    w.set(e,"permanentEntity",1u); w.set(e,"resourceID",2u);
    a=w.set(m,"appStates",w.array());
    state(a,2); state(a,1); state(a,3);
    a=w.set(r,"audioLatencies",w.array());
    const char *names[]={0,"default","media","telephony","speechRecognition","alert"};
    for(const char *n:names) latency(a,100,n);
    latency(a,101,0); latency(a,101,"default");
    // Plain samples only: nothing here unpacks AAC or Opus. A call at 8, 16 or 24 kHz, as the radio's own CarPlay offers it: the voices' output takes no other.
    a=w.set(r,"audioFormats",w.array());
    // Directions (101) at 44.1 kHz only: of several the phone takes the lowest, and spoke at 8 kHz,
    // like a telephone (upstream issue #16). The radio's own CarPlay offers 44.1 and 48 kHz for them.
    const unsigned pcm=0xffc,mono=0x554;
    format(a,100,"compatibility",pcm,mono); format(a,101,"compatibility",0x800,0); format(a,100,"default",pcm,mono); format(a,100,"alert",pcm,0);
    format(a,100,"media",0x800,0); format(a,100,"telephony",0x54,0x54); format(a,100,"speechRecognition",mono,mono); format(a,101,"default",0x800,0);
    a=w.set(r,"extendedFeatures",w.array());
    w.add(a,w.text("vocoderInfo")); w.add(a,w.text("enhancedRequestCarUI"));
    w.add(a,w.text("altScreen")); w.add(a,w.text("viewAreas"));
    a=w.set(r,"displays",w.array());
    display(a,false,dark,settings); display(a,true,mapDark,settings);
    a=w.set(r,"hidDevices",w.array());
    device(a,"2a2a2a2a","Touchscreen",Touch,sizeof Touch); device(a,"2a2a2a2c","Media",Media,sizeof Media);
    // The car's icon among the apps on the phone's screen. A touch on it comes as "requestUI" (home.h)
    w.set(r,"oemIconVisible",w.truth(true)); w.set(r,"oemIconLabel",Name);
    a=w.add(w.set(r,"oemIcons",w.array()),w.dict());
    w.set(a,"imageData",w.data(CarIcon,sizeof CarIcon)); w.set(a,"widthPixels",120u); w.set(a,"heightPixels",120u); w.set(a,"prerendered",w.truth(true));
    return w.finish(r,message,sizeof message);
}
// ---- the lines
static volatile unsigned letGo;                           // the phone has said disableBluetooth
static volatile unsigned carWanted;                       // the car's icon on the phone's screen was touched
struct Request { const char *method,*path; unsigned methodSize,pathSize,cseq,cseqSize,type; const char *cseqText; const u8 *body; unsigned size; };
static bool begins(const char *s,unsigned n,const char *with) { const unsigned k=plist::length(with); return n>=k && !memcmp(s,with,k); }
static bool ends(const char *s,unsigned n,const char *with) { const unsigned k=plist::length(with); return n>=k && !memcmp(s+n-k,with,k); }
static bool sameWord(const char *s,unsigned n,const char *with) {
    if(n!=plist::length(with)) return false;
    for(unsigned i=0;i<n;i++) if((s[i]>='A' && s[i]<='Z' ? s[i]|32 : s[i])!=with[i]) return false;
    return true;
}
// 1: a whole message, taken bytes long; 0: more is to come; -1: this cannot be
static int parse(const u8 *b,unsigned n,Request &r,unsigned &taken) {
    unsigned end=0;
    while(end+4<=n && memcmp(b+end,"\r\n\r\n",4)) end++;
    if(end+4>n) return n>16384 ? -1 : 0;
    memset(&r,0,sizeof r);
    const char *s=(const char*)b;
    unsigned at=0,size=0;
    r.method=s; while(at<end && s[at]!=' ' && s[at]!='\r') at++;
    r.methodSize=at; while(at<end && s[at]==' ') at++;
    r.path=s+at; while(at<end && s[at]!=' ' && s[at]!='\r') at++;
    r.pathSize=(unsigned)(s+at-r.path);
    while(at<end) {
        while(at<end && s[at]!='\n') at++;
        at++;
        if(at>=end) break;
        const unsigned k=at;
        while(at<end && s[at]!=':' && s[at]!='\r') at++;
        if(at>=end || s[at]!=':') continue;
        const unsigned nameSize=at-k;
        at++; while(at<end && s[at]==' ') at++;
        const unsigned v=at;
        while(at<end && s[at]!='\r') at++;
        if(sameWord(s+k,nameSize,"content-length")) { for(unsigned i=v;i<at && s[i]>='0' && s[i]<='9';i++) { size=size*10+(unsigned)(s[i]-'0'); if(size>1u<<20) return -1; } }
        else if(sameWord(s+k,nameSize,"cseq")) { r.cseqText=s+v; r.cseqSize=at-v<16?at-v:16; }
        else if(sameWord(s+k,nameSize,"x-apple-at")) r.type=1;
    }
    if(n-end-4<size) return 0;
    r.body=b+end+4; r.size=size; taken=end+4+size;
    return 1;
}
struct Text {
    char b[400]; unsigned n;
    void add(const char *s,unsigned k) { for(unsigned i=0;i<k && n<sizeof b;i++) b[n++]=s[i]; }
    void add(const char *s) { add(s,plist::length(s)); }
    void add(unsigned v) { char d[10]; unsigned k=0; do d[k++]=(char)('0'+v%10); while(v/=10); while(k) add(d+--k,1); }
};
static u8 packet[sizeof message+400];
static bool send(S to,pairing::Cipher &c,const Text &head,const u8 *body,unsigned n) {
    memcpy(packet,head.b,head.n); memcpy(packet+head.n,body,n);
    return c.on ? c.send(to,packet,head.n+n) : sock::putAll(to,packet,head.n+n);
}
static bool answer(S to,pairing::Cipher &c,const Request &r,unsigned code,const char *type,const u8 *body,unsigned n) {
    static Text t; t.n=0;
    t.add("RTSP/1.0 "); t.add(code); t.add(code==200?" OK":code==400?" Bad Request":code==455?" Method Not Valid in This State":code==470?" Connection Authorization Required":" Internal Server Error"); t.add("\r\n");
    if(type) { t.add("Content-Type: "); t.add(type); t.add("\r\n"); }
    if(r.cseqText) { t.add("CSeq: "); t.add(r.cseqText,r.cseqSize); t.add("\r\n"); }
    t.add("Content-Length: "); t.add(n); t.add("\r\n\r\n");
    return send(to,c,t,body,n);
}
static unsigned mapAsked,mapTries,mapAskSeen,mapReadAt,keyAt[2],zoomSeq,zoomAt;
static void restartMapZoom() { zoomSeq=0; cluster::restart(); }
static struct { S line; pairing::Cipher c; u8 box[32768],plain[65536]; unsigned n,pn,cseq,recordAt; u8 shared[32]; bool wanted; const wchar_t *failure; } events;
static void endEvents() { sock::close(events.line); events.line=None; events.n=events.pn=events.recordAt=0; events.c.on=false; events.wanted=false; events.failure=0; }
static void failEvents(const wchar_t *reason) { endEvents(); events.failure=reason; }
// An iPhone may omit CSeq, or omit a response altogether. An unnumbered reply
// cannot identify which command was executed. Track numbered replies only;
// after the table fills the individual command state machines still check CSeq.
static struct {
    enum { Capacity=256 };
    unsigned ids[Capacity],n;
    bool lost;
    void clear() { n=0; lost=false; }
    void sent(unsigned id) {
        if(lost) return;
        if(n==Capacity) { lost=true; n=0; ihu_log(L"[view] event queue full, need CSeq"); return; }
        ids[n++]=id;
    }
    unsigned take(bool numbered,unsigned id) {
        if(!numbered || !id) return 0;
        if(lost) return id;
        unsigned i=0;
        while(i<n && ids[i]!=id) ++i;
        if(i==n) return 0;
        id=ids[i];
        --n; memmove(ids+i,ids+i+1,(n-i)*sizeof *ids);
        return id;
    }
} replies;
static bool postEvent(Node *r) {
    if(events.line==None || events.failure) return false;
    static Text t; t.n=0;
    const unsigned n=w.finish(r,message,sizeof message);
    t.add("POST /command RTSP/1.0\r\nContent-Type: "); t.add(ListType); t.add("\r\nContent-Length: "); t.add(n); t.add("\r\nCSeq: "); t.add(++events.cseq); t.add("\r\n\r\n");
    if(!n) return false;
    // After a failed encrypted send the record sequence can no longer be reused.
    if(!send(events.line,events.c,t,message,n)) { failEvents(L"the events line cannot send"); return false; }
    replies.sent(events.cseq);
    return true;
}
static bool command(const char *type,Node *params) {
    Node *r=w.dict();
    w.set(r,"type",type); w.set(r,"params",params);
    return postEvent(r);
}
static bool setNightMode(bool dark,const char *id=0) {
    w.clear(); Node *p=w.dict();
    w.set(p,"nightMode",w.truth(dark));
    if(id) w.set(p,"uuid",id);
    return command("setNightMode",p);
}
enum : unsigned { ReplyMost=2500, MainStartMost=8000, ThemeRetry=600, ThemeTries=3 };
enum ThemePart { MainNight, MainAppearance, MapNight, ThemeParts };
static struct ThemeCommand { unsigned mode,seq,at,tries; bool applied; } themes[ThemeParts];
static bool sendTheme(ThemePart part,unsigned mode) {
    const bool dark=mode==shared::Dark;
    if(part==MainNight) return setNightMode(dark);
    if(part==MapNight) return setNightMode(dark,MapId);
    w.clear(); Node *p=w.dict();
    w.set(p,"uuid",MainId); w.set(p,"appearanceMode",dark?1u:0u); w.set(p,"appearanceSetting",0u);
    return command("uiAppearanceUpdate",p);
}
// Absolute appearance commands can be repeated safely when an ACK is missing. Each part
// is retried independently, bounded per requested mode or explicitly re-opened map scene.
static void themeStep(ThemePart part,unsigned mode,bool refresh=false) {
    if(!mode || events.line==None || events.failure) return;
    auto &c=themes[part];
    if(refresh || c.mode!=mode) { c={}; c.mode=mode; }
    const unsigned t=GetTickCount();
    if(c.seq && t-c.at>=ReplyMost) {
        ihu_log(L"[theme] CSeq %u for part %u had no reply",c.seq,(unsigned)part);
        c.seq=0;
    }
    if(c.seq || c.applied || c.tries>=ThemeTries || (c.tries && t-c.at<ThemeRetry)) return;
    c.at=t; ++c.tries;
    if(sendTheme(part,mode)) {
        c.seq=events.cseq;
        ihu_log(L"[theme] %s, part %u requested, CSeq %u try %u",mode==shared::Dark?L"dark":L"light",(unsigned)part,c.seq,c.tries);
    }
}
static void themeReply(unsigned id,unsigned code) {
    if(!id) return;
    for(unsigned i=0;i<ThemeParts;i++) {
        auto &c=themes[i];
        if(c.seq!=id) continue;
        c.seq=0;
        c.applied=code==200;
        if(c.applied && i==MapNight) clusterDark=c.mode==shared::Dark;
        ihu_log(L"[theme] part %u CSeq %u status %u",(unsigned)i,id,code);
        return;
    }
}
// Main appearance follows upstream 1.0.21. Send the driver display's scoped map command
// as in VoCao when it is first requested and when the car's theme changes.
static void updateTheme() {
    const unsigned mode=shared::theme();
    if(!mode || events.failure) return;
    themeStep(MainNight,mode);
    themeStep(MainAppearance,mode);
    if(mapTries || screen[1].wanted || screen[1].count) themeStep(MapNight,mode);
}
static bool wholePicture(const char *id) { w.clear(); Node *p=w.dict(); w.set(p,"uuid",id); return command("forceKeyFrame",p); }

// A still map may legitimately send only its own keepalive, or send nothing
// until asked for a key frame. Check that channel independently of the main
// screen/audio/clock, and only a fresh usable picture completes the probe.
enum : unsigned { MapIdle=2500, MapFrameCheck=5000, MapProbeWait=2500, MapRenderWait=3000, MapRenderMost=3 };
static bool mapStalled,mapSuspended;
static unsigned mapRenderFailures;
static void loseMap(const wchar_t *why) {
    ihu_log(L"[map] %s; invalidating the instrument picture",why);
    mapStalled=true;
    screen[1].disconnected();
}
static void watchMapTraffic(unsigned t) {
    Stream &map=screen[1];
    if(!status->now || !map.ready) return;
    if(map.probeAt) {
        if((int)(t-map.probeAt)>=(int)MapProbeWait) loseMap(L"no fresh instrument picture after a keyframe request");
        return;
    }
    if((int)(t-map.activityAt)<(int)MapIdle && (int)(t-map.frameAt)<(int)MapFrameCheck) return;
    map.probeAt=t|1;
    keyAt[1]=t;
    ihu_log(L"[map] checking the instrument stream for a fresh picture");
    wholePicture(MapId);
}

// Accepted network frames are not proof of an updated map. The receiver also
// checks the instrument renderer's new-picture counter, independent of the
// display flips that may merely re-show the same texture.
static struct MapPresentation {
    unsigned generation,accepted,shown,since;
    bool begun,pending;
    bool stalled(unsigned epoch,unsigned frames,unsigned drawnEpoch,unsigned drawn,unsigned t) {
        if(!begun || generation!=epoch) {
            generation=epoch; accepted=frames; shown=drawn; since=t; begun=true;
            pending=frames && (!drawn || drawnEpoch!=epoch);
        } else if(drawn!=shown && drawnEpoch==epoch) {
            shown=drawn; accepted=frames; pending=false;
        } else if(accepted!=frames) {
            accepted=frames;
            if(!pending) { since=t; pending=true; }
        }
        return pending && t-since>=MapRenderWait;
    }
} mapPresentation;
static void watchMapPresentation(unsigned drawnEpoch,unsigned drawn,unsigned t) {
    Stream &map=screen[1];
    if(!map.ready) { mapPresentation={}; return; }
    const unsigned epoch=mapEpoch();
    if(drawn && drawnEpoch==epoch && (!mapPresentation.begun || mapPresentation.generation!=epoch || mapPresentation.shown!=drawn)) {
        mapStalled=false; mapRenderFailures=0;
    }
    if(mapPresentation.stalled(epoch,map.frameSerial,drawnEpoch,drawn,t)) {
        loseMap(L"the instrument decoder or renderer stopped presenting new frames");
        if(++mapRenderFailures>=MapRenderMost) {
            mapSuspended=true; map.wanted=map.mapRetry=false; mapTries=4; wantMap=0;
            restartMapZoom();
            ihu_log(L"[map] too many failures without a new displayed picture; instrument left to the car until the next setup");
        }
    }
}
static bool hid(const char *id,const u8 *report,unsigned size) {
    w.clear();
    Node *r=w.dict();
    w.set(r,"type","hidSendReport"); w.set(r,"uuid",id); w.set(r,"hidReport",w.data(report,size));
    return postEvent(r);
}
// The fingers, as the two devices in info() describe them: six bytes each, index then tip then x and y.
// One event carries one finger (shared.h): x | y<<10 | down<<20 | id<<23. Both are held, so the phone
// always hears the whole screen, which lets it zoom and turn the map with two of them.
static struct { unsigned x,y; bool down; } contact[2];
static bool twoLogged;
static bool finger(unsigned v) {
    const unsigned id=v>>23&1;
    contact[id].x=v&1023; contact[id].y=v>>10&1023; contact[id].down=(v>>20&1)!=0;
    if(contact[1].down && !twoLogged) { twoLogged=true; ihu_log(L"[events] two fingers go to the phone"); }
    const u8 report[12]={0,(u8)(contact[0].down?1:0),(u8)contact[0].x,(u8)(contact[0].x>>8),(u8)contact[0].y,(u8)(contact[0].y>>8),
        1,(u8)(contact[1].down?1:0),(u8)contact[1].x,(u8)(contact[1].x>>8),(u8)contact[1].y,(u8)(contact[1].y>>8)};
    return hid("2a2a2a2a",report,sizeof report);
}
// Whose the sound is, told in the words of the radio's own CarPlay. When another source gets the car's sound, it is
// borrowed at first: given back soon, the phone goes on by itself. After a while it is taken for good, and then only
// the driver starts the phone again. The numbers: how much it matters, and who may take, borrow and end it (0 nobody
// is told, 100 anybody, 500 only the driver).
enum : unsigned { Take=1, Untake=2, Borrow=3, Unborrow=4 };
static bool change(unsigned type) {
    w.clear();
    Node *p=w.dict(),*o=w.add(w.set(p,"resources",w.array()),w.dict());
    w.set(o,"resourceID",2u); w.set(o,"transferType",type);
    if(type==Take) { w.set(o,"transferPriority",500u); w.set(o,"takeConstraint",500u); w.set(o,"borrowConstraint",100u); }
    if(type==Borrow) { w.set(o,"transferPriority",500u); w.set(o,"unborrowConstraint",500u); }
    return command("changeModes",p);
}
static enum { Theirs, Borrowed, Taken } sound_;           // the phone's, or ours for a while, or ours
static unsigned takenSeen,returnedSeen,fingersDone,borrowedAt,patience=30000;
static unsigned assistantDone;
static media_keys::Deduper keyDeduper;
static unsigned buttonTicket,buttonUpAt,buttonKey,buttonDrops[media_keys::Sources];
static bool buttonDown;
enum : unsigned { ButtonHold=40 };                        // keep HID press and release representable during rapid input
static void resetButtons() {
    if(auto *bus=shared::mediaBus()) bus->deactivate();
    if(buttonTicket) keyDeduper.reset();
    buttonTicket=0; buttonDown=false;
}
static void owner_() {
    const unsigned t=GetTickCount(),taken=__atomic_load_n(&shared::area->taken,__ATOMIC_ACQUIRE),returned=__atomic_load_n(&shared::area->returned,__ATOMIC_ACQUIRE);
    if(taken!=takenSeen) {
        takenSeen=taken;
        if(sound_==Theirs) { borrowedAt=t; ihu_log(L"[events] the sound is borrowed from the phone: %u",change(Borrow)); sound_=Borrowed; }
    }
    if(returned!=returnedSeen) {
        returnedSeen=returned;
        if(sound_==Borrowed) { ihu_log(L"[events] the phone gets its sound back: %u",change(Unborrow)); sound_=Theirs; }
    }
    if(sound_==Borrowed && t-borrowedAt>patience) { ihu_log(L"[events] the sound is taken from the phone: %u",change(Take)); sound_=Taken; }
}
// The phone plays music again: then it has the sound.
static volatile unsigned played;                         // how often music has begun (route.h)
static void music() { ++played; if(sound_!=Theirs) { ihu_log(L"[events] the phone has taken its sound itself"); sound_=Theirs; } }
// A button of the car, as the second device in info() describes it: its number, then none. After another source had
// the car's sound, the phone gets it back first, and then a play that is not a pause.
static void buttons() {
    auto *mapped=shared::mediaBus(); if(!mapped) return;
    media_keys::Bus &bus=*mapped;
    const unsigned ticket=bus.activate();
    if(buttonTicket!=ticket) {
        buttonTicket=ticket; keyDeduper.reset(); buttonDown=false;
        for(unsigned i=0;i<media_keys::Sources;i++) buttonDrops[i]=bus.queues[i].overflows();
    }
    for(unsigned i=0;i<media_keys::Sources;i++) {
        const unsigned dropped=bus.queues[i].overflows();
        if(dropped!=buttonDrops[i]) {
            ihu_log(L"[events] %s media key queue full, %u dropped",i==media_keys::Wheel ? L"FDB" : L"Qt",dropped-buttonDrops[i]);
            buttonDrops[i]=dropped;
        }
    }
    if(buttonDown) {
        if((int)(GetTickCount()-buttonUpAt)<0) return;
        const u8 none=0;
        const bool up=hid("2a2a2a2c",&none,1);
        buttonDown=false;
        ihu_log(L"[events] button %u released: %u",buttonKey,up);
        // Finish the tap before a new media ownership event or the next key.
        return;
    }
    media_keys::Event event; media_keys::Source source;
    while(bus.take(event,source)) {
        if(event.ticket!=ticket || event.key<1 || event.key>6) continue;
        if(!keyDeduper.accept(event,source)) {
            static unsigned duplicates;
            if(duplicates++<60) ihu_log(L"[events] duplicate media key %u from %s",event.key,source==media_keys::Wheel ? L"FDB" : L"Qt");
            continue;
        }
        u8 k=(u8)event.key;
        if(sound_!=Theirs) {
            const unsigned type=sound_==Borrowed ? Unborrow : Untake;
            sound_=Theirs;
            ihu_log(L"[events] a button: the phone gets its sound back, way %u: %u",type,change(type));
            if(k==3) k=1;
        }
        const bool down=hid("2a2a2a2c",&k,1);
        ihu_log(L"[events] button %u for the phone from %s: %u",k,source==media_keys::Wheel ? L"FDB" : L"Qt",down);
        if(down) {
            buttonKey=k; buttonUpAt=GetTickCount()+ButtonHold; buttonDown=true;
        }
        return; // send release on a later step without blocking other CarPlay traffic
    }
}
// The assistant button of the car (wheel.h): a long press wakes Siri on the phone as the CarPlay requestSiri command says.
static void assistant() {
    const unsigned to=__atomic_load_n(&shared::area->assistant,__ATOMIC_ACQUIRE);
    if(to-assistantDone>16) assistantDone=to-16;
    while(assistantDone!=to) {
        const unsigned v=shared::area->assistantKey[assistantDone++%16];
        if(v!=1 && v!=2) continue;
        w.clear();
        Node *p=w.dict();
        w.set(p,"siriAction",v==1 ? 2u : 3u);
        const bool sent=command("requestSiri",p);
        ihu_log(L"[events] requestSiri %u: %u",v==1 ? 2 : 3,sent);
    }
}
static void fingers() {
    const unsigned to=__atomic_load_n(&shared::area->fingers,__ATOMIC_ACQUIRE);
    if(to-fingersDone>64) fingersDone=to-64;
    while(fingersDone!=to) {
        const unsigned v=shared::area->finger[fingersDone++%64];
        // Of a row of moves of the same finger only the last one counts.
        if(fingersDone!=to && (v>>20&3)==3) { const unsigned next=shared::area->finger[fingersDone%64]; if((next>>20&3)==3 && (next>>23&1)==(v>>23&1)) continue; }
        finger(v);
    }
}
static bool updateMapArea() {
    w.clear();
    Node *p=w.dict();
    w.set(p,"uuid",MapId); w.set(p,"viewAreaIndex",0u);
    w.set(p,"animationDurationMillis",0u); w.set(p,"adjacentViewAreas",w.array());
    return command("updateViewArea",p);
}
static void askMap(bool refresh=false) {
    const char *url=cluster::url();
    w.clear();
    Node *p=w.dict();
    w.set(p,"uuid",MapId); w.set(p,"url",url);
    const bool shown=command("showUI",p);
    themeStep(MapNight,shared::theme(),true);
    ihu_log(L"[map] view area requested: %u",updateMapArea());
    const bool key=!refresh && wholePicture(MapId);
    wchar_t address[160]; unsigned n=0;
    for(;url[n] && n+1<sizeof address/sizeof *address;n++) address[n]=(wchar_t)url[n];
    address[n]=0;
    ihu_log(L"[events] asked for the driver display: %u %u",shown,key);
    ihu_log(L"[map] %u x %u, %s, zoom %u",cluster::width(),cluster::of(480),address,(unsigned)cluster::now[cluster::Zoom]);
    if(!refresh) { mapAsked=GetTickCount(); ++mapTries; }
}
// One step. The phone hands it to the app that draws the map, and does not say what became of it
static bool zoomMap(bool out) { w.clear(); Node *p=w.dict(); w.set(p,"uuid",MapId); w.set(p,"zoomDirection",out ? 1u : 0u); return command("changeMapZoomLevel",p); }
static void askZoom(unsigned action) {
    const bool sent=zoomMap(action==cluster::Further);
    if(sent) {
        cluster::zoomStarted(action);
        zoomSeq=events.cseq; zoomAt=GetTickCount();
    } else cluster::zoomResult(action,false);
    ihu_log(L"[map] a step %s requested: %u, CSeq %u, wanted %u",action==cluster::Nearer?L"nearer":L"further away",sent,zoomSeq,(unsigned)cluster::now[cluster::Zoom]);
}
static void mapReply(unsigned id,unsigned code) {
    if(!id) return;
    if(zoomSeq==id) {
        zoomSeq=0;
        cluster::zoomResult(cluster::pendingStep,code==200);
        ihu_log(L"[map] zoom CSeq %u status %u, acknowledged level %u",id,code,cluster::zoomAcknowledged);
    }
}
static void expireMapReplies(unsigned t) {
    if(zoomSeq && t-zoomAt>=ReplyMost) {
        ihu_log(L"[map] zoom CSeq %u had no reply, steps paused until a new scene or stream",zoomSeq);
        zoomSeq=0; cluster::zoomTimeout();
    }
}
// Match only a response that identifies its request. An unnumbered HID ACK must
// never advance a relative zoom step or reject a view request.
struct EventReply {
    unsigned code,id,head,matched;
    bool numbered;
};
static EventReply takeReply(const Request &r) {
    EventReply reply{};
    reply.numbered=r.cseqText!=0;
    for(unsigned i=0;i<r.cseqSize;i++) {
        const unsigned digit=r.cseqText[i]-'0';
        if(digit>9 || reply.id>(0xffffffffu-digit)/10) { reply.id=0; break; }
        reply.id=reply.id*10+digit;
    }
    if(r.pathSize==3) for(unsigned i=0;i<3;i++) {
        const unsigned digit=r.path[i]-'0';
        if(digit>9) { reply.code=0; break; }
        reply.code=reply.code*10+digit;
    }
    reply.head=replies.n ? replies.ids[0] : 0;
    if(reply.code>=200 && reply.code<600) reply.matched=replies.take(reply.numbered,reply.id);
    return reply;
}
// Resizing commits only when the phone's active rectangle and its first picture agree.
// A visible, already-granted rectangle must also have reached the app's renderer.
static struct Resize {
    enum : unsigned { EarlyMost=1500, KeyWait=800 };
    unsigned pending,seq,sent,geometry,early,started,frameStart,watchAt;
    bool acknowledged,keyAsked,recovering,known,watchingLayout,watchKey;
    unsigned confirmed() const { return __atomic_load_n(&shared::area->confirmed,__ATOMIC_ACQUIRE); }
    unsigned place() const { return __atomic_load_n(&shared::area->place,__ATOMIC_ACQUIRE); }
    bool streamReady() const { return events.line!=None && screen[0].wanted && screen[0].line!=None && screen[0].ready; }
    bool visible(unsigned area,unsigned now) const {
        const unsigned at=__atomic_load_n(&shared::area->viewingAt,__ATOMIC_ACQUIRE);
        return place()==area && at && (int)(now-at)<1000;
    }
    bool rendered() const {
        const unsigned tag=shared::tag();
        return __atomic_load_n(&shared::area->drawnEpoch,__ATOMIC_ACQUIRE)==shared::epoch() &&
            (!(tag&3) || __atomic_load_n(&shared::area->drawnTag,__ATOMIC_ACQUIRE)==tag);
    }
    bool evidence(unsigned area,unsigned now) const {
        if(!area || area>shared::Tile) return false;
        const unsigned tag=shared::tag();
        return screen[0].ready && geometry==area && (tag&3)==area && mainFrameTag==tag &&
            (!visible(area,now) || rendered());
    }
    bool paused() const {
        const unsigned area=confirmed(),where=place();
        return (status->now && (!screen[0].ready || (where && visible(where,GetTickCount()) && !rendered()))) ||
            pending || early || area==shared::Unknown ||
            (area && ((where && where!=area) || (known && !evidence(area,GetTickCount()))));
    }
    void publish() const { __atomic_store_n(&shared::area->viewChanging,paused()?1u:0u,__ATOMIC_RELEASE); }
    void reset(unsigned area=shared::Hidden) {
        pending=seq=early=0;
        acknowledged=keyAsked=recovering=watchingLayout=watchKey=false;
        if(!area) { known=false; geometry=0; shared::configuration(0); }
        __atomic_store_n(&shared::area->expand,0u,__ATOMIC_RELEASE);
        __atomic_store_n(&shared::area->confirmed,area,__ATOMIC_RELEASE);
        publish();
    }
    void configuration(unsigned shape) {
        geometry=shape;
        if(shape) known=true;
        shared::configuration(shape);
        publish();
    }
    void request(const plist::Reader &p,Ref params) {
        Big index;
        const unsigned area=confirmed();
        if(!status->now || pending || early || !area || place()!=area ||
           !p.is(p.get(params,"uuid"),MainId) || !p.number(p.get(params,"viewAreaIndex"),index)) return;
        if(index==1 && area==shared::Whole) {
            // CN's Home opens the app's own page in the existing whole-screen layout.
            // It is the radio's own Home/swipe that actually changes the granted rectangle.
            carWanted=1;
            return;
        }
        if(index!=0 || area!=shared::Tile) return;
        __atomic_store_n(&shared::area->expand,1u,__ATOMIC_RELEASE);
        if(streamReady()) { early=shared::Whole; started=GetTickCount(); }
        publish();
    }
    void ask(unsigned area,unsigned now,bool restore=false) {
        // A gesture begun on the old surface cannot continue on the new one.
        for(unsigned i=0;i<2;i++) if(contact[i].down) finger((i<<23)|contact[i].x|(contact[i].y<<10));
        w.clear();
        Node *p=w.dict();
        w.set(p,"uuid",MainId); w.set(p,"viewAreaIndex",area-1);
        w.set(p,"animationDurationMillis",10u);
        w.add(w.set(p,"adjacentViewAreas",w.array()),w.number(2-area));
        if(!command("updateViewArea",p)) {
            reset(shared::Unknown);
            if(!events.failure) failEvents(L"the view request could not be sent");
            return;
        }
        pending=area; seq=events.cseq; sent=now; frameStart=mainFrameSerial;
        acknowledged=keyAsked=watchingLayout=false; recovering=restore;
        ihu_log(L"[view] asked for area %u CSeq %u queue %u",area-1,seq,replies.n);
        publish();
    }
    void recover(unsigned now,const wchar_t *why) {
        if(recovering || !streamReady()) {
            ihu_log(L"[view] %s, reconnecting for a consistent picture",why);
            reset(shared::Unknown);
            failEvents(L"the main video layout could not be restored");
            return;
        }
        ihu_log(L"[view] %s, requesting area 0",why);
        reset(shared::Unknown);
        ask(shared::Whole,now,true);
    }
    void accept() {
        const unsigned area=pending;
        ihu_log(L"[view] area %u confirmed by VideoConfig and picture",area-1);
        if(recovering) {
            // A recovered whole picture is safe for the ordinary full-screen-only path.
            ihu_log(L"[view] full area restored, using full-screen video for this session");
            reset();
            return;
        }
        pending=seq=0; acknowledged=watchingLayout=false;
        __atomic_store_n(&shared::area->confirmed,area,__ATOMIC_RELEASE);
        if(!early) __atomic_store_n(&shared::area->expand,0u,__ATOMIC_RELEASE);
        publish();
    }
    void step() {
        if(events.line==None || !status->now) return;
        const unsigned now=GetTickCount(),where=place();
        if(!screen[0].ready) { publish(); return; }        // startup/stream replacement is bounded by checkOwner()
        if(early && where==early) {
            early=0;
        } else if(early && now-started>=EarlyMost) {
            ihu_log(L"[view] radio did not reach area %u",early-1);
            early=0;
            __atomic_store_n(&shared::area->expand,0u,__ATOMIC_RELEASE);
            if(pending) {
                // The phone may have followed the early request even though the radio did not move.
                if(where && where<=shared::Tile && streamReady()) ask(where,now);
                else recover(now,L"the early move was cancelled");
                return;
            }
        }
        if(pending) {
            const bool ready=evidence(pending,now) && mainFrameSerial!=frameStart;
            const unsigned elapsed=now-sent;
            if(ready) {
                if(!acknowledged) ihu_log(L"[view] CSeq %u no reply, using the confirmed picture",seq);
                accept();
            } else if(elapsed>=ReplyMost) recover(now,acknowledged?L"ACK without the matching picture":L"view request timed out");
            else if(!ready && !keyAsked && elapsed>=KeyWait) {
                keyAsked=true; wholePicture(MainId);
            }
            return;
        }
        const unsigned area=confirmed(),target=early ? early : where;
        if(!area) {
            // The ordinary full-only path has no view-area handshake. It still
            // needs a presented picture of this epoch before it can take touches.
            const bool trouble=visible(shared::Whole,now) && !rendered();
            if(!trouble) watchingLayout=false;
            else if(!watchingLayout) { watchingLayout=true; watchAt=now; watchKey=false; }
            else if(now-watchAt>=ReplyMost) { failEvents(L"the main picture was not rendered"); return; }
            else if(!watchKey && now-watchAt>=KeyWait && streamReady()) { watchKey=true; wholePicture(MainId); }
            publish(); return;
        }
        if(area==shared::Unknown) { publish(); return; }
        if(target && target<=shared::Tile && target!=area && streamReady()) {
            ask(target,now);
            return;
        }
        // After an early ACK, a fast reverse, or a decoder restart, the actual picture can still lag
        // behind the configured rectangle. Bound the wait even if the phone is otherwise talkative.
        const bool trouble=target && target<=shared::Tile &&
            (target!=area || (visible(area,now) && (!rendered() || (known && !evidence(area,now)))));
        if(!trouble) watchingLayout=false;
        else if(!watchingLayout) { watchingLayout=true; watchAt=now; watchKey=false; }
        else if(now-watchAt>=ReplyMost) { recover(now,L"the displayed layout did not settle"); return; }
        else if(!watchKey && now-watchAt>=KeyWait && streamReady()) { watchKey=true; wholePicture(MainId); }
        publish();
    }
    void reply(const EventReply &r) {
        if(!pending) return;
        ihu_log(L"[view] reply status %u CSeq %s value %u expected %u head %u matched %u via %s after %u ms",
            r.code,!r.numbered?L"absent":r.id?L"present":L"invalid",r.id,seq,r.head,r.matched,
            r.matched?L"CSeq":L"none",GetTickCount()-sent);
        if(!r.numbered || r.matched!=seq) return;
        ihu_log(L"[view] area %u accepted: %u",pending-1,r.code==200);
        if(r.code==200) { acknowledged=true; return; }
        const unsigned now=GetTickCount();
        if(early && place()!=early && evidence(confirmed(),now)) {
            early=pending=seq=0; acknowledged=false;
            __atomic_store_n(&shared::area->expand,0u,__ATOMIC_RELEASE);
            publish();
        } else recover(now,L"view request refused");
    }
} resize;
// VideoConfig contains little-endian pairs of floats. The coded picture can
// stay 748 x 856 even while the active rectangle changes. Never infer it from SPS.
static void viewConfig(const u8 *header) {
    if(!offerTile) return;
    struct Rect { float width,height,x,y,w,h; } r;
    memcpy(&r,header+16,8); memcpy((u8*)&r+8,header+32,16);
    const bool valid=r.width>0 && r.width<=4096 && r.height>0 && r.height<=4096 &&
        r.x>=0 && r.y>=0 && r.w>0 && r.h>0 && r.x+r.w<=r.width && r.y+r.h<=r.height;
    static Rect last;
    if(!valid) {
        if(resize.pending) ihu_log(L"[view] VideoConfig invalid rectangle for CSeq %u",resize.seq);
        resize.configuration(0); return;
    }
    if(!screen[0].count || memcmp(&last,&r,sizeof r) || resize.pending) {
        ihu_log(L"[view] VideoConfig canvas %u x %u origin %u,%u area %u x %u pending CSeq %u",
            (unsigned)r.width,(unsigned)r.height,(unsigned)r.x,(unsigned)r.y,(unsigned)r.w,(unsigned)r.h,resize.pending?resize.seq:0);
        last=r;
    }
    unsigned geometry=0;
    shared::area->across=(unsigned)r.w;
    if(r.x==0 && r.y==0 && r.width==shared::Canvas) {
        if(r.w==shared::Canvas && r.h>shared::TileHeight-2.f && r.h<shared::TileHeight+2.f) geometry=shared::Tile;      // a line more or less: the phone made 481 of 480 (logi64)
        if(r.w==shared::MainWidth && r.h==shared::MainHeight) geometry=shared::Whole;
    }
    resize.configuration(geometry);
}
static void onEvents() {
    const int got=sock::receive(events.line,events.box+events.n,sizeof events.box-events.n);
    if(got<=0) { failEvents(L"the events line closed"); return; }
    events.n+=(unsigned)got;
    if(!events.c.open(events.box,events.n,events.plain,events.pn,sizeof events.plain)) { failEvents(L"the events line cannot be opened"); return; }
    Request r; unsigned taken; int e;
    while((e=parse(events.plain,events.pn,r,taken))==1) {
        heard=GetTickCount();
        if(begins(r.method,r.methodSize,"RTSP/") || begins(r.method,r.methodSize,"HTTP/")) {
            const auto reply=takeReply(r);
            if(reply.code<100 || reply.code>=600) { failEvents(L"the events line sent an invalid reply"); return; }
            if(reply.code>=200) {
                resize.reply(reply);
                if(events.failure) return;
                themeReply(reply.matched,reply.code);
                mapReply(reply.matched,reply.code);
                if(reply.code!=200) ihu_log(L"[events] the phone refuses a command: %u",reply.code);
            }
        }
        else if(!answer(events.line,events.c,r,200,0,0,0)) { failEvents(L"the events line cannot answer"); return; }
        memmove(events.plain,events.plain+taken,events.pn-taken); events.pn-=taken;
    }
    if(e<0) failEvents(L"the events line sent an invalid message");
}
static void wide(wchar_t *to,const char *s,unsigned n) { unsigned i=0; for(;i<n && i<39;i++) to[i]=s[i]>32 && s[i]<127 ? (wchar_t)s[i] : L'?'; to[i]=0; }
struct Sounds {
    unsigned type,rate,first,at,seq,micSeq,micStamp,micTicket,count,lost,peak,last,unsent,overrun,late,endingAt; bool going,continuity; u8 key[32],micKey[32]; unsigned long long micCount; Address mic; Big id;
    shared::Sound *to;
    void end(bool keepAudio=false) {
        if(type) ihu_log(L"[sound] stream %u: %u packets, %u lost, %u late, %u dropped (buffer full), the loudest %u, the last one %u ms ago, %u from the microphone, %u not sent",type,count,lost,late,overrun,peak,count ? GetTickCount()-last : 0,(unsigned)micCount,unsent);
        if(this==list && shared::area) shared::area->mic.configure();
        if(type && to && !keepAudio) to->stop();
        endingAt=micTicket=type=0;
    }
    // RTP and the control line are independent. Keep accepting the last
    // direction packets briefly after an individual stream teardown.
    enum : unsigned { TailReceive=120 };
    void endPrompt() {
        if(type==101 && !endingAt) endingAt=GetTickCount()|1;
    }
    void finishPrompt() {
        if(endingAt && (int)(GetTickCount()-endingAt)>=(int)TailReceive) end();
    }
    static Sounds list[2];
    // RTP: 12 bytes of head, the samples, 16 bytes of proof, 8 of counter
    bool packet(u8 *b,unsigned n) {
        if(!type || n<12+24+2) return false;
        const unsigned k=n-36;
        if(!cr_open(key,b+n-8,b+4,8,b+12,k,b+12+k)) { if(!status->broken++) ihu_log(L"[sound] a packet cannot be opened"); return false; }
        // Each PCM packet must contain complete samples and, in stereo, complete pairs.
        if((k&1) || (to->channels==2 && (k&3))) return false;
        const unsigned now=(unsigned)b[2]<<8|b[3],stamp=(unsigned)b[4]<<24|b[5]<<16|b[6]<<8|b[7],size=k/2;
        if(!going) { going=true; first=stamp; at=GetTickCount(); seq=now; ihu_log(L"[sound] the first packet: %u samples",size); }
        const unsigned gap=(now-seq)&0xffff;
        if(gap>=0x8000) { ++late; return true; }                // late, but from this session
        seq=now+1;
        ++status->sounded; ++count; lost+=gap; last=GetTickCount();
        unsigned in=to->in;
        const unsigned used=in-__atomic_load_n(&to->out,__ATOMIC_ACQUIRE),lost=gap<16 ? gap*size : 0;
        if(used>shared::Sound::Size || size+lost>shared::Sound::Size-used) {
            if(!overrun++) ihu_log(L"[sound] stream %u buffer full, %u samples pending",type,used);
            return true;
        }
        for(unsigned i=0;i<lost;i++) to->data[in++%shared::Sound::Size]=0;
        for(unsigned i=0;i<size;i++) { const short v=(short)(b[12+2*i]<<8|b[13+2*i]); const unsigned a=v<0 ? -v : v; if(a>peak) peak=a; to->data[in++%shared::Sound::Size]=v; }
        __atomic_store_n(&to->in,in,__ATOMIC_RELEASE);
        return true;
    }
    void speak(S from) {
        auto &ring=shared::area->mic;
        if(!type || !ring.active(micTicket)) return;
        // 20 ms, or 10 when that would not fit one frame of the cable's network: at 44.1 kHz the
        // packets were cut in two, and the phone heard nothing.
        const unsigned rate=shared::Microphone::rate(micTicket),size=rate>32000 ? rate/100 : rate/50;
        unsigned at=0,have=ring.readable(micTicket,at);
        // After a stalled receiver, discard whole packets outside the latency
        // budget instead of sending an entire stale microphone backlog in one go.
        const unsigned limit=rate/10;                    // about 100 ms of audio
        if(have>limit+size) {
            const unsigned skip=((have-limit)/size)*size;
            at+=skip; have-=skip; micStamp+=skip;
            ring.consume(at);
        }
        while(have>=size && ring.active(micTicket)) {
            static u8 b[12+1920+24];
            memset(b,0,12);
            b[0]=0x80; b[1]=(u8)type; b[2]=(u8)(micSeq>>8); b[3]=(u8)micSeq; b[4]=(u8)(micStamp>>24); b[5]=(u8)(micStamp>>16); b[6]=(u8)(micStamp>>8); b[7]=(u8)micStamp;
            for(unsigned i=0;i<size;i++) { const short v=ring.data[(at+i)%shared::Microphone::Size]; b[12+2*i]=(u8)(v>>8); b[13+2*i]=(u8)v; }
            if(!ring.active(micTicket)) return;
            const unsigned k=2*size;
            pairing::counter(b+12+k+16,micCount);
            cr_seal(micKey,b+12+k+16,b+4,8,b+12,k,b+12+k);
            if(sock::sendTo(from,b,12+k+24,mic)!=(int)(12+k+24) && !unsent++) ihu_log(L"[mic] a packet of %u bytes is not sent, error %d",12+k+24,sock::fault());
            ++micSeq; micStamp+=size; ++micCount;
            at+=size; have-=size; ring.consume(at);
        }
    }
};
Sounds Sounds::list[2];
static Sounds (&sounds)[2]=Sounds::list;
struct Line {
    S line; Address from; pairing::Cipher c; pairing::Setup setup; pairing::Verify verify;
    u8 box[32768],plain[1<<17]; unsigned n,pn,heardAt; bool good;
    cluster::Settings advertised;
    unsigned advertisedAsk;
    bool described,advertisedDark;
    void end();
    unsigned describe();
    bool session(const Request &r);
    bool handle(const Request &r);
    void read();
    bool list(const Request &r,Node *root) { const unsigned k=w.finish(root,message,sizeof message); return k ? answer(line,c,r,200,ListType,message,k) : answer(line,c,r,500,0,0,0); }
};
static Line lines[3];
static Line *owner;
static void datagrams(unsigned i) {
    static u8 junk[2048];
    for(unsigned k=0;k<16;k++) {
        // A control-line handler may already have drained this blocking UDP
        // socket since the outer select(). Recheck before each read.
        unsigned char ready=0;
        if(sock::wait(&door[i],1,&ready,0)<=0 || !ready) break;
        Address a;
        const int got=sock::receiveFrom(door[i],junk,sizeof junk,a);
        if(got>0 && i>=Sound && i<Sound+4 && owner && sock::same(a,owner->from)) {
            ++status->audio;
            if(!((i-Sound)&1) && sounds[(i-Sound)/2].packet(junk,(unsigned)got)) heard=GetTickCount();
        }
    }
}
static void drainSound(unsigned k) {
    const unsigned i=Sound+2*k;
    if(door[i]!=None) datagrams(i);
}
static void endSession() {
    if(owner) ihu_log(L"[session] ends: main %u pictures, map %u",status->main,status->map);
    resetButtons();
    owner=0;
    carWanted=letGo=0;
    screen[0].end(); screen[1].end();
    status->now=0;
    resize.reset();
    shared::setDevice(L""); shared::setMusic(L"");          // the phone that is gone is no longer named
    endEvents();
    for(Sounds &s:sounds) { s.end(); s.continuity=false; }
    if(shared::area) __atomic_store_n(&shared::area->duck,0u,__ATOMIC_RELEASE);
    status->soundKind=0;
    clock_.phone=Address{}; clock_.asked=clock_.offset=0; clock_.set=false;
    mapAsked=mapTries=0; restartMapZoom();
    mapPresentation={}; mapStalled=mapSuspended=false; mapRenderFailures=0;
    fingersDone=shared::area->fingers; assistantDone=shared::area->assistant;
    takenSeen=shared::area->taken; returnedSeen=shared::area->returned; sound_=Theirs;
    contact[0]={}; contact[1]={}; twoLogged=false;        // a finger that was down when the phone went would be down for the next one
}
void Line::end() { if(owner==this) { endSession(); ++status->ended; } sock::close(line); line=None; n=pn=0; c.on=false; good=described=false; verify.open=setup.open=false; }
unsigned Line::describe() {
    if(owner==this) {
        cluster::describe(advertised);
        advertisedAsk=mapAskSeen; advertisedDark=clusterDark; described=true;
        return info(advertised,advertisedDark);
    }
    // The active phone keeps the geometry it was offered, even when another
    // verified control line is about to become the new session owner.
    advertisedAsk=__atomic_load_n(&shared::area->mapAsk,__ATOMIC_ACQUIRE);
    cluster::read(advertised);
    advertisedDark=shared::theme()==shared::Dark;
    described=true;
    return info(advertised,advertisedDark);
}
static void idText(const plist::Reader &p,Ref r,char out[24]) {
    Big v;
    if(!p.number(r,v)) { if(!p.text(r,out,24)) memcpy(out,"undefined",10); return; }
    // By hand: the radio has no 64-bit division of its own.
    char d[20]; unsigned k=0;
    do { unsigned rest=0; Big q=0; for(int i=63;i>=0;i--) { rest=rest<<1|((unsigned)(v>>i)&1); if(rest>=10) { rest-=10; q|=1ull<<i; } } d[k++]=(char)('0'+rest); v=q; } while(v);
    unsigned o=0;
    while(k) out[o++]=d[--k];
    out[o]=0;
}
bool Line::session(const Request &r) {
    static plist::Reader p;
    if(!p.open(r.body,r.size) || !p.dictionary(p.root())) return answer(line,c,r,400,0,0,0);
    const Ref root=p.root(),streams=p.get(root,"streams");
    w.clear();
    Node *out=w.dict();
    if(streams.at) {
        if(owner!=this) return answer(line,c,r,455,0,0,0);
        if(!p.array(streams)) return answer(line,c,r,400,0,0,0);
        Node *all=w.set(out,"streams",w.array());
        for(unsigned i=0;i<p.items(streams) && i<8;i++) {
            const Ref s=p.item(streams,i),connection=p.get(s,"streamConnectionID");
            const unsigned type=p.small(p.get(s,"type"));
            char id[24];
            idText(p,connection,id);
            ihu_log(L"[session] stream %u",type);
            if(type==110 || type==111) {
                const unsigned map=type-110;
                if(map && mapSuspended) { mapSuspended=false; mapRenderFailures=0; mapTries=0; }
                screen[map].begin(verify.shared,id);
                if(map) restartMapZoom();
                else { shared::clear(true); resize.configuration(0); }
                Node *o=w.add(all,w.dict());
                w.set(o,"type",type); w.set(o,"dataPort",port[Screen+map]);
            } else if(type==100 || type==101) {
                const unsigned f=p.small(p.get(s,"audioFormat")),k=type-100;
                Sounds &o=sounds[k];
                static const unsigned rates[]={8000,16000,24000,32000,44100};
                unsigned bit=0;
                for(unsigned i=0;i<10;i++) if(f>>(i+2)&1) bit=i+1;
                shared::Sound &to=shared::area->sound[k];
                char kind[24]={}; wchar_t wk[40];
                p.text(p.get(s,"audioType"),kind,sizeof kind);
                wide(wk,kind,plist::length(kind));
                const bool music=!memcmp(kind,"media",6),speech=!memcmp(kind,"tele",4) || !memcmp(kind,"spee",4);
                const unsigned rate=bit ? rates[(bit-1)/2] : 44100,channels=bit && bit&1 ? 1u : 2u,category=music ? 1u : speech ? 2u : 3u,call=!memcmp(kind,"tele",4);
                if(o.type) drainSound(k);
                const bool reuse=k && o.continuity && to.resume(rate,channels,category,call);
                o.end(reuse);
                o.type=type; o.rate=rate; o.to=&to; o.going=false; o.id=0; o.count=o.lost=o.peak=o.unsent=o.overrun=o.late=0; o.micCount=0; o.continuity=k!=0;
                p.number(connection,o.id);
                char salt[64]="DataStream-Salt"; unsigned at=15;
                for(const char *c=id;*c && at<63;) salt[at++]=*c++;
                salt[at]=0;
                pairing::derive(o.key,verify.shared,32,salt,"DataStream-Output-Encryption-Key");
                if(!reuse) to.start(rate,channels,category,call);
                else ihu_log(L"[sound] continued directions with the same PCM layout");
                if(!k) status->soundKind=to.kind;
                if(!k && music) session::music();
                const unsigned mic=p.small(p.get(s,"dataPort"));
                ihu_log(L"[sound] stream %u, %s, format %x: %u Hz, %u channels, microphone %u",type,wk,f,o.rate,to.channels,!k && mic && !music);
                if(!k && mic && mic<65536 && !music) {
                    pairing::derive(o.micKey,verify.shared,32,salt,"DataStream-Input-Encryption-Key");
                    o.mic=from; sock::setPort(o.mic,mic); o.micSeq=o.micStamp=0; o.micCount=0;
                    o.micTicket=shared::area->mic.configure(o.rate,!memcmp(kind,"tele",4));
                }
                Node *n=w.add(all,w.dict());
                w.set(n,"type",type); w.set(n,"dataPort",port[Sound+2*k]); w.set(n,"controlPort",port[Sound+2*k+1]);
                w.set(n,"streamConnectionID",w.number(o.id));
            } else ihu_log(L"[session] stream %u is not known here",type);
        }
        return list(r,out);
    }
    // Only an authenticated session-level SETUP can transfer ownership. The former
    // control line must be retired before it can issue a delayed stream command.
    if(!described) {
        // A phone may omit /info. For a repeat SETUP on the active line, keep
        // its existing geometry; otherwise read the current saved settings.
        advertisedAsk=__atomic_load_n(&shared::area->mapAsk,__ATOMIC_ACQUIRE);
        if(owner==this) cluster::describe(advertised);
        else cluster::read(advertised);
        advertisedDark=shared::theme()==shared::Dark;
        described=true;
    }
    if(owner && owner!=this) owner->end(); else endSession();
    cluster::activate(advertised);
    restartMapZoom();
    mapAskSeen=advertisedAsk;
    clusterDark=advertisedDark;
    shared::clear();
    owner=this; ++status->session; heard=GetTickCount();
    {
        // The name the phone gives itself (AirPlay SETUP); it is not logged, the phone's log is shared
        wchar_t name[40];
        if(p.wide(p.get(root,"name"),name,sizeof name/sizeof *name) && name[0]) shared::setDevice(name);
    }
    const Ref offered=p.get(root,"features");
    bool second=false;
    for(unsigned i=0;i<p.items(offered) && i<40;i++) {
        char t[40]; wchar_t wt[40];
        if(!p.text(p.item(offered,i),t,sizeof t)) continue;
        wide(wt,t,plist::length(t));
        ihu_log(L"[session] the phone offers %s",wt);
        second|=p.is(p.item(offered,i),"altScreen");
        if(offerTile && p.is(p.item(offered,i),"viewAreas")) resize.reset(shared::Whole);
    }
    status->offers=second?1:2;
    const unsigned time=p.small(p.get(root,"timingPort"));
    if(time && time<65536) { clock_.phone=from; sock::setPort(clock_.phone,time); clock_.set=false; askTime(); }
    memcpy(events.shared,verify.shared,32); events.wanted=true;
    w.set(out,"timingPort",port[Clock]); w.set(out,"eventPort",port[Events]);
    const bool alive=p.truth(p.get(root,"keepAliveLowPower"));
    if(alive) w.set(out,"keepAlivePort",port[Alive]);
    Node *f=w.set(out,"enabledFeatures",w.array());
    w.add(f,w.text("viewAreas")); w.add(f,w.text("altScreen"));
    ihu_log(L"[session] set up: clock %u, keep-alive %u, second screen %u",time!=0,alive,second);
    return list(r,out);
}
bool Line::handle(const Request &r) {
    static u8 out[4096];
    wchar_t method[40],path[40];
    const char *last=r.path; unsigned lastSize=r.pathSize;
    const bool feedback=ends(r.path,r.pathSize,"/feedback");
    // Only the last part of the way: the first may name an address.
    for(unsigned i=0;i<r.pathSize;i++) if(r.path[i]=='/') { last=r.path+i; lastSize=r.pathSize-i; }
    const bool setupRequest=begins(r.method,r.methodSize,"SETUP"),record=begins(r.method,r.methodSize,"RECORD"),teardown=begins(r.method,r.methodSize,"TEARDOWN");
    const bool own=setupRequest || record || teardown;
    const bool isCommand=ends(r.path,r.pathSize,"/command");
    wide(method,r.method,r.methodSize); wide(path,own?"":last,own?0:lastSize);
    if(!feedback && !begins(r.method,r.methodSize,"OPTIONS")) ihu_log(L"[control] %s %s, %u bytes",method,path,r.size);
    const bool pairSetup=ends(r.path,r.pathSize,"/pair-setup"),pairVerify=ends(r.path,r.pathSize,"/pair-verify"),auth=ends(r.path,r.pathSize,"/auth-setup"),about=ends(r.path,r.pathSize,"/info");
    if(!c.on && !pairSetup && !pairVerify && !auth && !about && !begins(r.method,r.methodSize,"OPTIONS")) { ihu_log(L"[control] refused before pairing"); return answer(line,c,r,470,0,0,0); }
    if(setupRequest) return session(r);
    if((record || teardown || feedback || isCommand) && owner!=this) {
        ihu_log(L"[control] a command outside the current session is refused");
        return answer(line,c,r,455,0,0,0);
    }
    if(record) {
        if(!status->now) events.recordAt=GetTickCount()|1;
        status->live=status->now=1;
        resize.publish();
        return answer(line,c,r,200,0,0,0);
    }
    if(teardown) {
        static plist::Reader p;
        const bool read=p.open(r.body,r.size);
        if(r.size && (!read || !p.dictionary(p.root()))) return answer(line,c,r,400,0,0,0);
        const Ref streams=read ? p.get(p.root(),"streams") : Ref{0};
        if(streams.at && !p.array(streams)) return answer(line,c,r,400,0,0,0);
        for(unsigned i=0;i<p.items(streams) && i<8;i++) {
            const unsigned type=p.small(p.get(p.item(streams,i),"type"));
            ihu_log(L"[session] the phone ends stream %u",type);
            if(type==110 || type==111) {
                screen[type-110].end(true);
                if(type==110) resize.configuration(0);
            }
            else if(type==100 || type==101) {
                const unsigned k=type-100; if(sounds[k].type) drainSound(k);
                if(k) sounds[k].endPrompt(); else { sounds[k].end(); status->soundKind=0; }
            }
        }
        if(!streams.at) { endSession(); ++status->ended; }
        return answer(line,c,r,200,0,0,0);
    }
    if(pairSetup) {
        bool done=false;
        const unsigned k=setup.handle(r.body,r.size,out,done);
        if(done) { status->paired=1; ihu_log(L"[pairing] a phone is paired"); }
        else if(k==6 && out[3]==7) { status->paired=2; ihu_log(L"[pairing] refused at step %u",out[2]); }
        return answer(line,c,r,200,"application/pairing+tlv8",out,k);
    }
    if(pairVerify) {
        bool done=false;
        const unsigned k=verify.handle(r.body,r.size,out,done);
        const bool sent=answer(line,c,r,200,"application/pairing+tlv8",out,k);
        if(done) { status->verified=1; ihu_log(L"[pairing] the phone is verified"); if(!c.on) c.begin(verify.shared,"Control-Salt","Control-Write-Encryption-Key","Control-Read-Encryption-Key"); }
        else if(k==6 && out[3]==7) { status->verified=2; ihu_log(L"[pairing] not verified, step %u",out[2]); }
        return sent;
    }
    if(auth) {
        if(r.type) ihu_log(L"[chip] the phone names a kind of proof");
        const unsigned began=GetTickCount(),k=pairing::prove(r.body,r.size,out,sizeof out);
        ihu_log(L"[chip] proof of %u bytes, %u ms",k,GetTickCount()-began);
        if(k) status->chip=(status->chip&0xffff)+1; else status->chip|=0x10000;
        return k ? answer(line,c,r,200,"application/octet-stream",out,k) : answer(line,c,r,500,0,0,0);
    }
    if(about) { const unsigned k=describe(); ihu_log(L"[control] told about the car: %u bytes",k); return k ? answer(line,c,r,200,ListType,message,k) : answer(line,c,r,500,0,0,0); }
    if(feedback) {
        w.clear();
        Node *o=w.dict(),*all=w.set(o,"streams",w.array());
        bool any=false;
        for(const Sounds &s:sounds) if(s.type) {
            any=true;
            Node *e=w.add(all,w.dict());
            w.set(e,"type",s.type); w.set(e,"sampleRate",s.rate);
            if(!s.going) continue;
            // Which sample is heard now: ours are about 150 ms on their way to the loudspeaker.
            const unsigned t=GetTickCount(),went=t-s.at>150 ? t-s.at-150 : 0;
            w.set(e,"streamConnectionID",w.number(s.id)); w.set(e,"timestamp",w.number(session::now())); w.set(e,"timestampRawNs",w.number((Big)t*1000000u));
            w.set(e,"sampleTime",s.first+went/1000*s.rate+went%1000*s.rate/1000);
        }
        return any ? list(r,o) : answer(line,c,r,200,0,0,0);
    }
    if(isCommand) {
        static plist::Reader p;
        char t[40]={}; wchar_t wt[40];
        if(p.open(r.body,r.size)) p.text(p.get(p.root(),"type"),t,sizeof t);
        wide(wt,t,plist::length(t));
        ihu_log(L"[control] the phone says %s",wt);
        if(plist::length(t)==12 && !memcmp(t,"modesChanged",12)) {                  // whose is what now: 1 the phone's, 2 ours
            const Ref all=p.get(p.get(p.root(),"params"),"resources");
            for(unsigned i=0;i<p.items(all) && i<4;i++) { const Ref o=p.item(all,i); ihu_log(L"[control]   of the %s: %u, for good %u",p.small(p.get(o,"resourceID"))==2 ? L"sound" : L"screen",p.small(p.get(o,"entity")),p.small(p.get(o,"permanentEntity"))); }
        }
        // Said at the beginning and at the end of a voice, whose stream stays for two seconds more (voice.h)
        if(plist::length(t)==9 && !memcmp(t,"duckAudio",9)) {
            const Ref o=p.get(p.root(),"params"); const int ms=p.whole(p.get(o,"durationMs"),0),db=p.whole(p.get(o,"volume"),1);
            shared::area->duckMs=ms>0 && ms<10000 ? (unsigned)ms : 0; shared::area->duckTo=db>0 ? 1 : db<-144 ? -144 : db;
            __atomic_store_n(&shared::area->duck,(unsigned)GetTickCount()|1,__ATOMIC_RELEASE);
            ihu_log(L"[control]   by %d dB (1: not said) within %u ms",shared::area->duckTo,shared::area->duckMs);
        }
        if(plist::length(t)==11 && !memcmp(t,"unduckAudio",11)) {
            const int ms=p.whole(p.get(p.get(p.root(),"params"),"durationMs"),0);
            shared::area->duckMs=ms>0 && ms<10000 ? (unsigned)ms : 0;
            __atomic_store_n(&shared::area->duck,0u,__ATOMIC_RELEASE);
        }
        if(p.is(p.get(p.root(),"type"),"requestViewArea")) resize.request(p,p.get(p.root(),"params"));
        if(plist::length(t)==9 && !memcmp(t,"requestUI",9)) {                      // home.h
            char url[16]={}; p.text(p.get(p.get(p.root(),"params"),"url"),url,sizeof url);
            const bool video=begins(url,plist::length(url),"videoplayback");
            ihu_log(L"[control]   for %s",video ? L"a video" : url[0] ? L"an address of the car's" : L"the car's screens");
            if(!video) carWanted=1;
        }
        if(plist::length(t)==16 && !memcmp(t,"disableBluetooth",16)) {               // release.h
            letGo=1;
            char id[40]={}; p.text(p.get(p.get(p.root(),"params"),"deviceID"),id,sizeof id);
            ihu_log(L"[control]   for an address of %u characters, %s",plist::length(id),!memcmp(id,macText,sizeof macText) ? L"the one we gave" : L"another than we gave");
        }
    }
    return answer(line,c,r,200,0,0,0);
}
void Line::read() {
    if(sizeof box==n) { end(); return; }
    const int got=sock::receive(line,box+n,sizeof box-n);
    if(got<=0) { ihu_log(L"[control] closed by the phone"); end(); return; }
    n+=(unsigned)got; heardAt=GetTickCount();
    bool ok=true;
    if(c.on) ok=c.open(box,n,plain,pn,sizeof plain);
    else if(pn+n>sizeof plain) ok=false;
    else { memcpy(plain+pn,box,n); pn+=n; n=0; }
    Request r; unsigned taken; int e=0;
    while(ok && (e=parse(plain,pn,r,taken))==1) {
        if(owner==this && c.on) heard=heardAt;
        ok=handle(r);
        if(line==None) return;
        memmove(plain,plain+taken,pn-taken); pn-=taken;
    }
    if(!ok || e<0) { ihu_log(L"[control] line given up: %s",ok?L"not understood":L"cannot be opened or sent"); end(); }
}
static void begin(check::Status &s,bool tile=false) {
    status=&s;
    resetButtons();
    offerTile=tile; shared::area->across=0;
    resize.reset();
    cluster::read();
    cluster::activate(cluster::now);
    restartMapZoom();
    for(Line &l:lines) l.line=None;
    for(unsigned i=Sound;i<Doors;i++) sock::room(door[i]);
    for(Stream &t:screen) t.line=None;
    events.line=None;
    mapAskSeen=shared::area->mapAsk;
    assistantDone=shared::area->assistant;
    screen[0].pictures=&s.main; screen[0].w=&s.mainWidth; screen[0].h=&s.mainHeight;
    screen[1].pictures=&s.map; screen[1].w=&s.mapWidth; screen[1].h=&s.mapHeight; screen[1].map=true;
    makeMac();
}
static void checkOwner(bool silence=true) {
    if(!owner) return;
    const wchar_t *reason=events.failure;
    const unsigned t=GetTickCount(),limit=shared::area && shared::area->air.on ? 5000 : 2200;
    if(!reason && screen[0].invalid) reason=L"the main video line sent an invalid picture";
    if(!reason && silence) {
        Stream &main=screen[0];
        // A hidden app can keep the driver's map without a central video
        // stream. Give it a fresh startup window when its view is opened again.
        if(status->now && !main.ready && !main.wanted && resize.place()==shared::Hidden) main.interruptedAt=t|1;
        unsigned waiting=main.interruptedAt;
        if(!waiting || (events.recordAt && (int)(events.recordAt-waiting)>0)) waiting=events.recordAt;
        if(status->now && !main.ready && waiting && (main.wanted || resize.place()!=shared::Hidden) &&
           (int)(t-waiting)>=(int)(main.rejoining ? ReplyMost : MainStartMost))
            reason=main.rejoining ? L"the main video line did not recover" : L"the main video did not deliver its first picture";
        else if(t-heard>limit) reason=L"the phone is silent";
        else if(status->now && events.line==None && events.recordAt && (int)(t-events.recordAt)>=5000)
            reason=L"the events line did not open";
    }
    if(reason) { ihu_log(L"[session] %s",reason); owner->end(); }
}
static void step(unsigned ms) {
    enum { Lines=3, Count=Doors+Lines+3 };
    S list[Count]; u8 ready[Count];
    for(unsigned i=0;i<Doors;i++) list[i]=door[i];
    for(unsigned i=0;i<Lines;i++) list[Doors+i]=lines[i].line;
    list[Doors+3]=events.line; list[Doors+4]=screen[0].line; list[Doors+5]=screen[1].line;
    const int n=sock::wait(list,Count,ready,ms);
    if(n<0) { ihu_log(L"[net] waiting: %d",sock::fault()); Sleep(200); }
    const unsigned t=GetTickCount();
    if(clock_.phone.b[0] && t-clock_.last>=1000) askTime();
    const unsigned mapRequest=__atomic_load_n(&shared::area->mapAsk,__ATOMIC_ACQUIRE);
    if(events.line!=None && status->now && mapRequest!=mapAskSeen && t-mapReadAt>=100) {
        mapReadAt=t;
        bool reconnect=false;
        // Read only after the UI has written a setting. A temporarily unavailable file is retried
        // without discarding the live configuration or restarting the zoom.
        if(cluster::readActive(reconnect)) {
            mapAskSeen=mapRequest;
            if(reconnect) ihu_log(L"[map] the new scene or display scale will be used on the next connection");
        }
    }
    if(screen[1].mapRetry) {
        screen[1].mapRetry=false;
        mapTries=mapAsked=0; restartMapZoom();
        ihu_log(L"[map] the instrument video was lost; requesting its scene again");
    }
    if(events.line!=None && status->now && !mapSuspended && screen[0].wanted && !screen[1].ready && mapTries<4 && (!mapTries || (int)(t-mapAsked)>5000)) askMap();
    if(events.line!=None && status->now && !mapSuspended) {
        switch(const unsigned what=cluster::due(screen[1].ready ? (unsigned)screen[1].count : 0,t)) {
            case cluster::Idle: break;
            case cluster::Refresh: askMap(true); break;
            default: askZoom(what); break;
        }
    }
    if(events.line!=None && status->now) {
        if(resize.paused()) {
            // End an old gesture before dropping events for a layout that is still changing.
            for(unsigned i=0;i<2;i++) if(contact[i].down) finger((i<<23)|contact[i].x|(contact[i].y<<10));
            fingersDone=__atomic_load_n(&shared::area->fingers,__ATOMIC_ACQUIRE);
        }
        else fingers();
        buttons(); assistant();
        updateTheme();
        if(!buttonDown) owner_();
        sounds[0].speak(door[Sound]);
        unsigned *want[2]={&shared::area->wantMain,&wantMap};
        for(unsigned i=0;i<2;i++) if(screen[i].line!=None && *want[i] && t-keyAt[i]>1000) { *want[i]=0; keyAt[i]=t; wholePicture(i?MapId:MainId); }
    } else { if(resize.pending || resize.early) resize.reset(shared::Unknown); resetButtons(); fingersDone=shared::area->fingers; assistantDone=shared::area->assistant; takenSeen=shared::area->taken; returnedSeen=shared::area->returned; sound_=Theirs; }
    checkOwner(false); // a failed event write invalidates the encrypted line immediately
    // What is open first: a new line may take the place of an old one.
    for(unsigned i=0;i<Lines;i++) if(ready[Doors+i] && lines[i].line==list[Doors+i]) lines[i].read();
    if(ready[Doors+3] && events.line==list[Doors+3]) onEvents();
    for(unsigned i=0;i<2;i++) if(ready[Doors+4+i] && screen[i].line==list[Doors+4+i]) screen[i].read();
    watchMapTraffic(GetTickCount());
    if(events.line!=None && status->now) expireMapReplies(GetTickCount());
    resize.step(); // read waiting replies and the first picture before acting
    if(ready[Clock]) onTime();
    for(unsigned i=Alive;i<Doors;i++) if(ready[i]) datagrams(i);
    if(sounds[1].endingAt) drainSound(1);
    sounds[1].finishPrompt();
    // Drain ready clock/data packets before deciding that the current phone has gone quiet.
    checkOwner();
    for(Line &l:lines) if(l.line!=None && &l!=owner && GetTickCount()-l.heardAt>30000) { ihu_log(L"[control] an idle line is closed"); l.end(); }
    if(n<=0) return;
    for(unsigned i=Control;i<=Map;i++) {
        if(!ready[i]) continue;
        Address from;
        const S s=sock::accept(door[i],from);
        if(s==None) continue;
        sock::direct(s);
        // Events and video streams must belong to the authenticated phone, as the sound already does.
        if(i!=Control && (!owner || !sock::same(from,owner->from))) { ihu_log(L"[net] a line from another device is refused"); sock::close(s); continue; }
        if(i==Control) {
            Line *l=0;
            for(Line &k:lines) if(k.line==None) l=&k;
            ++status->joined;
            ihu_log(L"[control] the phone joins, %u",status->joined);
            if(l) { l->line=s; l->from=from; l->heardAt=GetTickCount(); } else sock::close(s);
        } else if(i==Events) {
            if(!events.wanted || events.line!=None) { sock::close(s); continue; }
            events.line=s; events.n=events.pn=events.cseq=0; replies.clear();
            for(auto &theme:themes) theme={};
            events.c.begin(events.shared,"Events-Salt","Events-Read-Encryption-Key","Events-Write-Encryption-Key");
            status->events=1;
            ihu_log(L"[events] open");
        } else {
            Stream &t2=screen[i-Screen];
            if(!t2.wanted || t2.line!=None) { sock::close(s); continue; }
            t2.line=s; t2.n=0;
            ihu_log(L"[screen] %s: open",i==Map?L"map":L"main");
        }
    }
}
static void finish() { for(Line &l:lines) if(l.line!=None) l.end(); endSession(); closeDoors(); }
}
