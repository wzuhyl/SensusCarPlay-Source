#pragma once
// What the driver display shows of the phone's map, as chosen in the settings. The app writes it down, the receiver reads it each time
// a phone asks what we are: so it counts from the next connection on, also for a receiver that has been waiting since the car started.
// The phone draws all of it. The names in the address are those LIVI uses, and maneuverLayout from what luka-dev/mib2q-carplay-rgi and
// harman-f/mhi2_altscreen_carplay have found out. Apple Maps and Google Maps follow the zoom, Waze does not.
// The direction position is sent for the whole view and the directions-only view; the map-only view has no directions to place.
namespace cluster {
enum : unsigned { View=0, Side=1, Eta=2, Size=3, Zoom=4, Song=5, Count=6, Middle=5 };        // Zoom: 0 to 10, Middle is the app's own
enum : unsigned { MapWithDirections=0, MapOnly=1, DirectionsOnly=2 };
enum : unsigned { SongOff=0, SongChange=1, SongAlways=2 };
enum : unsigned { Top=3, HighResolution=3, DefaultSize=HighResolution, PriorFormat='2', Format='3' };
static const unsigned char Most[Count]={DirectionsOnly,Top,1,HighResolution,10,SongAlways},Usual[Count]={MapWithDirections,Top,1,DefaultSize,Middle,SongAlways};
using Settings=unsigned char[Count];
static Settings now={MapWithDirections,Top,1,DefaultSize,Middle,SongAlways};
static unsigned geometryZoom=Middle;
static const wchar_t *home;                               // our folder in the radio; none: the usual
static void file(wchar_t (&w)[340]) { wsprintfW(w,L"%sdata\\map-view",home); }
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
    wchar_t path[340]; file(path);
    HANDLE h=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,0);
    if(h==INVALID_HANDLE_VALUE) return false;
    present=true;
    unsigned char got[Count+3]; DWORD n=0;
    const bool ok=ReadFile(h,got,sizeof got,&n,0) && (n==Song || (n==Count && got[Song]==PriorFormat) ||
        (n==Count+2 && got[Song]==PriorFormat && got[Count+1]==Format));
    CloseHandle(h);
    if(!ok) return false;
    for(unsigned i=0;i<Song;i++) to[i]=got[i]>='A' && got[i]-'A'<=(int)Most[i] ? (unsigned char)(got[i]-'A') : Usual[i];
    if(n==Count+2 && got[Count]>='A' && got[Count]-'A'<=(int)Most[Song]) to[Song]=(unsigned char)(got[Count]-'A');
    // A five-byte file may contain explicit Auto and 640 x 480 choices. Preserve
    // them on upgrade. Only the removed AMap preset needs a view/side migration.
    if(n==Song && got[View]=='D') { to[View]=MapWithDirections; to[Side]=Top; }
    return true;
}
static void read(Settings &settings) {
    memcpy(settings,Usual,Count);
    bool present;
    if(load(settings,present) || present || !home) return;
    // Carry over the settings of 1.0.28: nav-card-off meant map only, eta-off hid the arrival time.
    if(legacy(L"nav-card-off")) settings[View]=MapOnly;
    if(legacy(L"eta-off")) settings[Eta]=0;
}
static void read() { read(now); }
static void activate(const Settings &settings) { if(&settings!=&now) memcpy(now,settings,Count); geometryZoom=now[Zoom]; }
static void describe(Settings &settings) { memcpy(settings,now,Count); settings[Zoom]=(unsigned char)geometryZoom; }
// The instrument scene and geometry belong to the negotiated display. Opening a different
// scene during guidance can replace the native turn/ETA card. Apply these choices on reconnect.
// Live relative zoom is still available to apps that accept it, and the display scale is
// also negotiated from the saved zoom on the next connection.
static bool readActive(bool &reconnect) {
    Settings saved; memcpy(saved,Usual,Count); bool present;
    if(!load(saved,present)) return false;
    reconnect=saved[Size]!=now[Size] || saved[View]!=now[View] || saved[Side]!=now[Side] || saved[Eta]!=now[Eta] || saved[Zoom]!=geometryZoom;
    now[Zoom]=saved[Zoom]; now[Song]=saved[Song];
    return true;
}
// The app's side. False: it could not be written down, so it stays as it was
static bool set(unsigned what,unsigned value) {
    if(!home || what>=Count || value>Most[what]) return false;
    read();
    unsigned char chosen[Count],all[Count+2]; DWORD n=0;
    memcpy(chosen,now,Count);
    chosen[what]=(unsigned char)value;
    for(unsigned i=0;i<Song;i++) all[i]=(unsigned char)('A'+chosen[i]);
    // The first six bytes are the beta1 format, so a test-version rollback
    // still reads the saved display choices. The additional song setting follows.
    all[Song]=PriorFormat; all[Count]=(unsigned char)('A'+chosen[Song]); all[Count+1]=Format;
    wchar_t path[340]; file(path);
    HANDLE h=CreateFileW(path,GENERIC_WRITE,0,0,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL|0x80000000u,0);
    if(h==INVALID_HANDLE_VALUE) return false;
    const bool ok=WriteFile(h,all,sizeof all,&n,0) && n==sizeof all && FlushFileBuffers(h);
    CloseHandle(h);
    if(ok) memcpy(now,chosen,Count);
    return ok;
}
// The phone draws this many points, and we make the 640 x 480 of the display out of them (plane.h): more points, smaller directions and
// more of the map. The millimetres grow with them, or the phone would only draw everything finer.
static unsigned width(const Settings &settings=now) { static const unsigned short w[]={640,720,800,960}; return w[settings[Size]]; }
static unsigned of(unsigned v,const Settings &settings=now) { return (v*width(settings)+320)/640; }
// Larger physical dimensions describe a wider view to the phone at the same pixel
// resolution. This also changes the scale of the native UI; the map app chooses its camera.
static unsigned physical(unsigned mm,const Settings &settings) {
    const unsigned z=settings[Zoom];
    // The far end follows VoCao V84: 210 x 158 mm at 960 x 720. Use
    // five equal far-side steps, keeping the middle and the near side as before.
    if(z<=Middle) return (mm*(55+3*(Middle-z))+27)/55;
    return (mm*(120-4*z)+50)/100;
}
static unsigned physicalWidth(const Settings &settings=now) { return physical(of(110,settings),settings); }
static unsigned physicalHeight(const Settings &settings=now) { return physical(width(settings)==960 ? 124 : of(83,settings),settings); }
struct SafeArea { unsigned x,y,w,h; };
static SafeArea safeArea(const Settings &settings=now) {
    // V84 narrows the card to 296 output pixels. Our DIM draws rows 34..413,
    // so keep its lower edge at 412 rather than extending to 416.
    const unsigned w=of(296,settings),y=of(36,settings);
    return SafeArea{(width(settings)-w)/2,y,w,of(412,settings)-y};
}
static const char *url(const Settings &settings=now) {
    static char all[160];
    static const char *const view[]={"","/map","/instructioncard"},*const side[]={"","&maneuverLayout=leftAligned","&maneuverLayout=rightAligned","&maneuverLayout=topAligned"};
    unsigned n=0;
    const char *const parts[]={"maps:/car/instrumentcluster",view[settings[View]],"?showETA=",
        settings[Eta] ? "yes" : "no",settings[View]==MapOnly ? "" : side[settings[Side]],"&showSpeedLimit=no"};
    for(const char *part:parts) while(*part) all[n++]=*part++;
    all[n]=0;
    return all;
}
// ---- the zoom: the phone only knows steps, says nothing of where it stands, and begins with its own each time. Steps that come too early
// or too fast are lost (CrEaK/mh2p-cluster).
enum : unsigned { First=6000, Pace=600, RefreshPace=1200, Refreshes=3, MaxFailures=3 };
enum : unsigned { Idle=0, Refresh=1, Nearer=2, Further=3 };
static unsigned firstAt,lastStep,lastRefresh,refreshes,zoomAcknowledged=Middle,targetSeen=Middle,failures,pendingStep;
static bool begun,stepAttempted,zoomUnknown;
static void restart() {
    begun=stepAttempted=zoomUnknown=false;
    refreshes=failures=pendingStep=0;
    zoomAcknowledged=targetSeen=geometryZoom;
}
static void zoomStarted(unsigned action) { pendingStep=action; }
// A relative command with no reply may already have changed the scale. Retrying or
// sending an inverse step would compound that uncertainty. Wait for a new scene or stream.
static void zoomTimeout() { pendingStep=0; zoomUnknown=true; }
// Count only steps the phone acknowledges. Its navigation app may still ignore a step.
static void zoomResult(unsigned action,bool accepted) {
    pendingStep=0;
    if(!accepted) { ++failures; return; }
    failures=0;
    if(action==Nearer && zoomAcknowledged<Most[Zoom]) ++zoomAcknowledged;
    if(action==Further && zoomAcknowledged) --zoomAcknowledged;
}
// After the first picture, repeat the compatible layout at most three times, spaced out.
// Live zoom changes use the difference from the last acknowledged step.
static unsigned due(unsigned pictures,unsigned t) {
    if(!pictures) return Idle;
    if(!begun) {
        begun=true;
        firstAt=t;
    }
    if(refreshes<Refreshes && (!refreshes || t-lastRefresh>=RefreshPace)) {
        ++refreshes;
        lastRefresh=t;
        return Refresh;
    }
    if(targetSeen!=now[Zoom]) { targetSeen=now[Zoom]; failures=0; }
    if(pendingStep || zoomUnknown || zoomAcknowledged==targetSeen || failures>=MaxFailures ||
       t-firstAt<First || (stepAttempted && t-lastStep<Pace)) return Idle;
    lastStep=t;
    stepAttempted=true;
    return targetSeen>zoomAcknowledged ? Nearer : Further;
}
}
