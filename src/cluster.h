#pragma once
// What the driver display shows of the phone's map, as chosen in the settings. The app writes it down, the receiver reads it each time
// a phone asks what we are: so it counts from the next connection on, also for a receiver that has been waiting since the car started.
// The phone draws all of it. The names in the address are those LIVI uses, and maneuverLayout from what luka-dev/mib2q-carplay-rgi and
// harman-f/mhi2_altscreen_carplay have found out. Apple Maps and Google Maps follow the zoom, Waze does not.
// The direction position is sent for the whole view and the directions-only view; the map-only view has no directions to place.
namespace cluster {
enum : unsigned { View=0, Side=1, Eta=2, Size=3, Zoom=4, Count=5, Middle=5 };        // Zoom: 0 to 10, Middle is the app's own
enum : unsigned { MapWithDirections=0, MapOnly=1, DirectionsOnly=2, AMap=3 };
static const unsigned char Most[Count]={AMap,3,1,3,10},Usual[Count]={0,0,1,0,Middle};
static unsigned char now[Count]={0,0,1,0,Middle};
static const wchar_t *home;                               // our folder in the radio; none: the usual
static const wchar_t *file() { static wchar_t w[340]; wsprintfW(w,L"%sdata\\map-view",home); return w; }
static bool usual() { for(unsigned i=0;i<Count;i++) if(now[i]!=Usual[i]) return false; return true; }
static bool amap() { return now[View]==AMap; }
static bool legacy(const wchar_t *name) {
    wchar_t w[340]; wsprintfW(w,L"%sdata\\%s",home,name);
    HANDLE h=CreateFileW(w,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,0);
    if(h==INVALID_HANDLE_VALUE) return false;
    CloseHandle(h);
    return true;
}
static bool load(unsigned char (&to)[Count],bool &present) {
    present=false;
    if(!home) return false;
    HANDLE h=CreateFileW(file(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,0);
    if(h==INVALID_HANDLE_VALUE) return false;
    present=true;
    unsigned char got[Count]; DWORD n=0;
    const bool ok=ReadFile(h,got,Count,&n,0) && n==Count;
    CloseHandle(h);
    if(ok) for(unsigned i=0;i<Count;i++) to[i]=got[i]>='A' && got[i]-'A'<=(int)Most[i] ? (unsigned char)(got[i]-'A') : Usual[i];
    return ok;
}
static void read() {
    memcpy(now,Usual,Count);
    bool present;
    if(load(now,present) || present || !home) return;
    // Carry over the settings of 1.0.28: nav-card-off meant map only, eta-off hid the arrival time.
    if(legacy(L"nav-card-off")) now[View]=MapOnly;
    if(legacy(L"eta-off")) now[Eta]=0;
}
// The display geometry was advertised in /info. A mode change can change that geometry,
// and a size change always does, so defer them until a new connection describes the display.
static bool readActive(bool &reconnect) {
    unsigned char saved[Count]; bool present;
    if(!load(saved,present)) return false;
    const bool changedMode=(saved[View]==AMap)!=amap();
    reconnect=changedMode || saved[Size]!=now[Size];
    if(!changedMode) {
        saved[Size]=now[Size];
        memcpy(now,saved,Count);
    }
    return true;
}
// The app's side. False: it could not be written down, so it stays as it was
static bool set(unsigned what,unsigned value) {
    if(!home || what>=Count || value>Most[what]) return false;
    read();
    unsigned char chosen[Count],all[Count]; DWORD n=0;
    memcpy(chosen,now,Count);
    chosen[what]=(unsigned char)value;
    // AMap preset from VoCao WH/V75's documented vehicle tests. It requests the full scene
    // and provides more pixels for the cards. The size, ETA and zoom can still be adjusted.
    if(what==View && value==AMap && !amap()) {
        chosen[Size]=3;
        chosen[Eta]=1;
        chosen[Zoom]=Middle;
    }
    for(unsigned i=0;i<Count;i++) all[i]=(unsigned char)('A'+chosen[i]);
    HANDLE h=CreateFileW(file(),GENERIC_WRITE,0,0,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL|0x80000000u,0);
    if(h==INVALID_HANDLE_VALUE) return false;
    const bool ok=WriteFile(h,all,Count,&n,0) && n==Count && FlushFileBuffers(h);
    CloseHandle(h);
    if(ok) memcpy(now,chosen,Count);
    return ok;
}
// The phone draws this many points, and we make the 640 x 480 of the display out of them (plane.h): more points, smaller directions and
// more of the map. The millimetres grow with them, or the phone would only draw everything finer.
static unsigned width() { static const unsigned short w[]={640,720,800,960}; return w[now[Size]]; }
static unsigned of(unsigned v) { return (v*width()+320)/640; }
static unsigned physicalHeight() { return width()==960 ? 124 : of(83); }
struct SafeArea { unsigned x,y,w,h; };
static SafeArea safeArea() {
    // The narrow rectangle keeps the cards and map focus between the gauge arcs.
    return amap() ? SafeArea{of(168),of(36),of(304),of(373)} : SafeArea{of(88),of(42),of(464),of(370)};
}
static const char *url() {
    static char all[160];
    static const char *const view[]={"","/map","/instructioncard"},*const side[]={"","&maneuverLayout=leftAligned","&maneuverLayout=rightAligned","&maneuverLayout=topAligned"};
    unsigned n=0;
    const char *const parts[]={"maps:/car/instrumentcluster",amap() ? "" : view[now[View]],amap() ? "?showETA=" : "?showCompass=no&showETA=",now[Eta] ? "yes" : "no",amap() ? "&maneuverLayout=topAligned&showSpeedLimit=no" : "&showSpeedLimit=user",amap() || now[View]==MapOnly ? "" : side[now[Side]]};
    for(const char *part:parts) while(*part) all[n++]=*part++;
    all[n]=0;
    return all;
}
// ---- the zoom: the phone only knows steps, says nothing of where it stands, and begins with its own each time. Steps that come too early
// or too fast are lost (CrEaK/mh2p-cluster).
enum : unsigned { First=6000, Pace=600, RefreshPace=1200, MaxFailures=3 };
enum : unsigned { Idle=0, Refresh=1, Nearer=2, Further=3 };
static unsigned firstAt,lastStep,lastRefresh,refreshes,refreshLimit,zoomSent=Middle,targetSeen=Middle,failures;
static bool begun,stepAttempted;
static void restart() {
    begun=stepAttempted=false;
    refreshes=refreshLimit=failures=0;
    zoomSent=targetSeen=Middle;
}
static void sceneChanged(bool newScene,unsigned t) {
    // A deliberate layout request replaces the remaining initial re-assertions.
    refreshes=refreshLimit;
    if(newScene && begun) { firstAt=t; zoomSent=Middle; stepAttempted=false; failures=0; }
}
// The step is only recorded if it was sent. The app that draws the map may still ignore it.
static void zoomResult(unsigned action,bool sent) {
    if(!sent) { ++failures; return; }
    failures=0;
    if(action==Nearer && zoomSent<Most[Zoom]) ++zoomSent;
    if(action==Further && zoomSent) --zoomSent;
}
// After the first picture, repeat the compatible layout at most three times, spaced out.
// Live zoom changes use the difference from the last successfully transmitted step.
static unsigned due(unsigned pictures,unsigned t) {
    if(!pictures) return Idle;
    if(!begun) {
        begun=true;
        firstAt=t;
        refreshLimit=amap() ? 3 : usual() ? 0 : 1;
    }
    if(refreshes<refreshLimit && (!refreshes || t-lastRefresh>=RefreshPace)) {
        ++refreshes;
        lastRefresh=t;
        return Refresh;
    }
    if(targetSeen!=now[Zoom]) { targetSeen=now[Zoom]; failures=0; }
    if(zoomSent==targetSeen || failures>=MaxFailures || t-firstAt<First || (stepAttempted && t-lastStep<Pace)) return Idle;
    lastStep=t;
    stepAttempted=true;
    return targetSeen>zoomSent ? Nearer : Further;
}
}
