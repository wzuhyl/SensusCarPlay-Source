/* SPDX-License-Identifier: MIT
 * The view program of a tile app on the unit: QtArbiter starts it, it opens a see-through Qt window over the whole
 * screen, answers the HMI, and tells qml/main.qml where to draw. The app itself is that QML file.
 *
 * What the HMI expects was learnt from sls13n's sensus-sdk and sensus-capture and from aaayd's SensusDoom; this code is
 * written anew. No Volvo files and no Qt headers are needed to build it. It is the host of apps/slint-showcase without
 * the drawing. */
#include "qt51.h"
enum { SCREEN_W = 768, SCREEN_H = 1024 };

void operator delete(void *) noexcept {}                 /* Qt objects here live as long as the process */
void operator delete(void *, unsigned int) noexcept {}

static wchar_t g_dir[260], g_base[260];                  /* "\HDD3\Qt\0x000000E7\app\" and the folder above it */
#include "shared.h"
#include "decoder.h"
#include "paint.h"
#include "input.h"
#include "export.h"
#include "live.h"
#include "wipe.h"
#include "boot.h"
#include "cluster.h"
#define ihu_log(text,...) ihu_log(L"%u " text,GetTickCount(),##__VA_ARGS__)
extern "C" int cr_random(void *out,unsigned n) {
    static BOOL (*make)(DWORD,BYTE*);
    if(!make) { HANDLE core=LoadLibraryW(L"coredll.dll"); if(core) *(void**)&make=GetProcAddressW(core,L"CeGenRandom"); }
    return make && make(n,(BYTE*)out);
}
extern "C" void *cl_alloc(unsigned n) { return ihu_alloc(n); }
extern "C" void cl_free(void *p) { ihu_free(p); }
#include "voice.h"
#include "libraries.h"
#include "full.h"
#include "car.h"
#include "night.h"
#include "aoaprobe.h"
#undef ihu_log
static QString text(const wchar_t *s) { return QString::fromWCharArray((const ushort_t *)s, (int)ihu_wcslen(s)); }

// In-memory ring of recent ihu_log lines (SDK callback ihu_log_also receives every line written to view.log).
static wchar_t logBuf[4096];
static unsigned logLen=0;
static volatile unsigned logSeq=0;
static unsigned long logCs[16];                          // CRITICAL_SECTION storage, initialized once in ihu_main()
static void logRingPut(const char *line,unsigned n) {
    if(n>2000) n=2000;
    EnterCriticalSection(logCs);
    unsigned add=0;
    while(add<n && line[add]) add++;
    if(logLen+add>3800) {
        const unsigned drop=logLen+add-3800;
        memmove(logBuf,logBuf+drop,(logLen-drop)*sizeof(wchar_t));
        logLen-=drop;
    }
    for(unsigned i=0;i<add;i++) { const unsigned char c=(unsigned char)line[i]; logBuf[logLen++]=(c<128)?(wchar_t)c:L'?'; }
    logBuf[logLen]=0;
    logSeq++;
    LeaveCriticalSection(logCs);
}

static struct {
  void (*construct)(void *);
  void (*will_done)(const void *, int);
  void (*did_done)(const void *, int);
  void (*full_screen)(const void *);
  void (*describe)(void *, void *name, void *spoken, void *icon, int slider, unsigned, unsigned, unsigned, int);
} ivi;
class SystemUi { public: Layout layout() const; };       /* only to get a method call that returns a struct */
typedef Layout (SystemUi::*LayoutFn)() const;
static LayoutFn ivi_layout;
static void *sysui;

static bool load_ivi()
{
  HANDLE dll = LoadLibraryW(L"IVIExtension.dll");
  if (!dll) { ihu_log(L"[host] IVIExtension.dll: error %u", GetLastError()); return false; }
  void *layout = 0;
  const struct { void **to; const wchar_t *name; } want[] = {
    { (void **)&ivi.construct, L"??0QIVIBuiltInSystemUI@@QAA@XZ" },
    { &layout, L"?getWidgetAttribute@QIVIBuiltInSystemUI@@QBA?AUSystemUI_LayoutInfo@@XZ" },
    { (void **)&ivi.will_done, L"?reportWillSetWidgetStateCompleted@QIVIBuiltInSystemUI@@QBAXW4PausingResult@1@@Z" },
    { (void **)&ivi.did_done, L"?reportDidSetWidgetStateCompleted@QIVIBuiltInSystemUI@@QBAXW4DrawingResult@1@@Z" },
    { (void **)&ivi.full_screen, L"?requestFullScreenView@QIVIBuiltInSystemUI@@QBAXXZ" },
    { (void **)&ivi.describe, L"?registerAppDescriptions@QIVIBuiltInSystemUI@@QAAXVQString@@00W4SliderType@1@III_N@Z" },
  };
  for (unsigned i = 0; i < sizeof want / sizeof *want; i++)
    if (!(*want[i].to = GetProcAddressW(dll, want[i].name))) { ihu_log(L"[host] IVIExtension.dll has no %s", want[i].name); return false; }
  static_assert(sizeof ivi_layout == sizeof layout, "a plain method pointer");
  memcpy(&ivi_layout, &layout, sizeof layout);
  sysui = ihu_alloc(1024);                               /* the real object is far smaller */
  ivi.construct(sysui);
  return true;
}

/* The collapsed tile shows a name and picture that the app gives: a big icon and one title, the song the phone plays
 * when there is one, else the phone's name, else our own. The open tile and the whole screen are cleared: the open
 * tile's one-line title with its small icon is ours (main.qml), and the unit would draw these over the whole screen.
 * The called function takes over the three strings and frees them. */
static void describe(bool collapsed)
{
  wchar_t icon[300], title[80];
  void *s[3];
  wsprintfW(icon, L"%stile.png", g_dir);
  if (collapsed) {
    const wchar_t *music = shared::area ? shared::area->musicTitle : L"";
    const wchar_t *device = shared::area ? shared::area->deviceName : L"";
    wsprintfW(title, L"%s", music[0] ? music : device[0] ? device : L"CarPlay+");
  } else title[0] = 0;
  new (&s[0]) QString(text(title));
  new (&s[1]) QString(text(L""));
  new (&s[2]) QString(text(collapsed ? icon : L""));
  ivi.describe(sysui, &s[0], &s[1], &s[2], 0, 0, 0, 0, 0);
}

// ---- the middle screen's way into the decoder
static hw::Counter watching;                             // the phone is visible, in either layout
alignas(8) static unsigned char work[projection::LiveInput::Room+projection::Queue::Capacity];
static projection::LiveInput input(work);
static bool resumed=true;
static unsigned inputEpoch;
static bool never() { return false; }
static bool mainPaused() { if(hw::motion.takes.get()) return false; resumed=true; return true; }
static void mainWant() { shared::area->wantMain=1; }
static const hw::Byte *mainPeek(hw::U &n,hw::U &w,hw::U &h,bool) {
  const unsigned epoch=shared::epoch();
  if(resumed || epoch!=inputEpoch) { resumed=false; inputEpoch=epoch; input.attach(shared::area); mainWant(); }
  if(!input.step(GetTickCount())) return 0;
  hw::motion.inputTag=input.queue.tag;
  n=input.size;
  if(projection::inspect(input.data,n).mask&projection::NalSps) { w=(unsigned)input.w; h=(unsigned)input.h; }
  return input.data;
}
static void mainPop() { input.prepared=false; }
static void startDecoder() {
  hw::ended.put(0); hw::broken.put(0); resumed=true;
  hw::source={never,mainPaused,mainPeek,mainPop,mainWant,hw::native::clear,shared::epoch};
  HANDLE h=CreateThread(0,0,hw::run,0,0,0);
  if(h) CloseHandle(h); else { ihu_log(L"[host] no thread for the decoder, error %u",GetLastError()); hw::ended.put(0x10000|116); }
}

/* ---- the object that gets Qt's signals ---- */

// Qt 5.1 metadata: last two slots take an int and no arguments respectively.
#define NAMES "TileShell\0onWill\0\0onDid\0onFrame\0onFull\0onProbe\0onDraw"
#define ENTRY(i, at, n) { -1, n, 0, 8 * 16 - i * 16 + at }
static const struct { QByteArrayData d[8]; char s[sizeof NAMES]; } tile_strings = {
  { ENTRY(0,0,9), ENTRY(1,10,6), ENTRY(2,17,0), ENTRY(3,18,5), ENTRY(4,24,7), ENTRY(5,32,6), ENTRY(6,39,7), ENTRY(7,47,6) }, NAMES };
static const unsigned tile_data[] = {
  7,0,0,0,6,14,0,0,0,0,0,0,0,0,
  1,0,44,2,0x0a, 3,0,45,2,0x0a, 4,0,46,2,0x0a, 5,0,47,2,0x0a,
  6,1,48,2,0x0a, 7,0,51,2,0x0a,
  43,43,43,43,43,2,2,43,0 };
static void tile_metacall(QObject *o, QMetaObject::Call c, int id, void **a);
extern const QMetaObject *const object_meta __asm__("__imp_?staticMetaObject@QObject@@2UQMetaObject@@B");
static QMetaObject tile_meta = { 0, &tile_strings, tile_data, tile_metacall, 0, 0 };

enum { COLLAPSED = 2, TILE = 3, FULL = 4 };              /* Layout.state */

/* The video gets its own 8 ms timer so a ready picture is not held back until the next 20 ms HMI poll. */
class VideoTick : public QObject {
public:
  explicit VideoTick(QQuickView *v) : QObject(0), view(v) { startTimer(8, Qt::PreciseTimer); }
  const QMetaObject *metaObject() const override { return &tile_meta; }
  int qt_metacall(QMetaObject::Call, int id, void **) override { return id; }
protected:
  void timerEvent(QTimerEvent *) override {
    if(shared::area && shared::area->status.now && hw::motion.takes.get() && (hw::motion.ready.get()==hw::Motion::Fresh || hw::redraw.get()))
      view->as<QQuickWindow>()->update();
  }
private:
  QQuickView *view;
};

class TileShell : public QObject {
public:
  explicit TileShell(QQuickView *v) : QObject(0), view(v), last(), shown(false), described(0), frames(0), settle(0), blank(0) {}
  const QMetaObject *metaObject() const override { return &tile_meta; }
  int qt_metacall(QMetaObject::Call c, int id, void **a) override
  {
    id = QObject::qt_metacall(c, id, a);
    if (id >= 0 && c == QMetaObject::InvokeMetaMethod) { if (id < 6) tile_metacall(this, c, id, a); id -= 6; }
    return id;
  }

  // The buttons for play, next and previous come as keys, to the app that has the car's sound. After shell.cpp of
  // SensusAndroidAutoPlus by aaayd. At times only the end of a press is told.
  int pressed=0; unsigned keysLogged=0;
  bool eventFilter(QObject *,QEvent *e) override {
    const int type=e->type();
    if(type!=QEvent::KeyPress && type!=QEvent::KeyRelease) return false;
    QKeyEvent *k=reinterpret_cast<QKeyEvent*>(e);
    const int code=k->key(),key=code==0x01000080 || code==0x01000085 || code==0x01000086 ? 3 : code==0x01000083 ? 4 : code==0x01000082 ? 5 : 0;
    if(keysLogged++<200) ihu_log(L"[host] key %x %s",code,type==QEvent::KeyPress ? L"down" : L"up");
    if(!key) return false;
    if(k->isAutoRepeat()) return true;
    const bool now=type==QEvent::KeyPress || pressed!=key;
    pressed=type==QEvent::KeyPress ? key : 0;
    if(now && shared::area && shared::area->status.now) shared::press((unsigned)key);
    return true;
  }

  /* A change of place begins, or only a swipe: agree, and stay visible until it is known how it ends. */
  void onWill() {
    whole.begins(GetTickCount()); described = 0; settle = SETTLE;
    if(shown && dynamic() && !appHome && !settingsOpen) { hw::willAt.put(whole.moveAt|1); view->as<QQuickWindow>()->update(); }
    ivi.will_done(sysui, 1 /* no capture */);
  }
  void endMove() {
    if(hw::willAt.take()) view->as<QQuickWindow>()->update();
    look();
  }
  /* It is done. Answer at once: waiting for a new frame leaves the unit's spinner up. */
  void onDid() { whole.ends(); endMove(); ivi.did_done(sysui, 0 /* drawn */); settle = SETTLE; }
  void onFrame() { if (!frames++) ihu_log(L"[host] first frame"); }
  void askFull() { ihu_log(L"[host] asking for full screen, %u", whole.asked); if (sysui) ivi.full_screen(sysui); }
  void closeSettings() {
    if(!settingsOpen) return;
    settingsOpen=false;
    QObject *root = reinterpret_cast<QObject *>(view->rootObject());
    if (root) root->setProperty("showSettings", QVariant(0));
  }
  bool liveNow() const {
    return shared::area && running==1 && shown && shared::area->status.now && !hw::ended.get() && !hw::broken.get();
  }
  // The driver opened our tile: live -> projection (P), otherwise the app's own page (H) (CPO contract A4).
  void onFull() {
    const DWORD now=GetTickCount();
    leftAlone=false;
    if(liveNow()) {
      if(appHome) { appHome=0; set("appHome",0); }
      closeSettings();
    } else {
      if(!appHome && !settingsOpen) { appHome=1; set("appHome",1); }
    }
    whole.touched(now);
    if(whole.ask(now)) askFull();
  }

  check::Status seen={};
  DWORD readAt=0,changedAt=0;
  int running=0;                                         // 1 checking, 2 done, 3 gone without a word, 4 did not start
  void state(int s) { running=s; set("running",s); }
  void publish() {
    const struct { const char *name; unsigned value; } all[]={
      {"ms",seen.ms},{"step",seen.step},{"problem",seen.problem},{"wall",seen.wall},{"shownToPhone",seen.shown},{"phone",seen.phone},{"asked",seen.asked},
      {"joined",seen.joined},{"paired",seen.paired},{"verified",seen.verified},{"chip",seen.chip},{"session",seen.session},{"offers",seen.offers},{"live",seen.live},
      {"mainPictures",seen.main},{"mainWidth",seen.mainWidth},{"mainHeight",seen.mainHeight},{"mapPictures",seen.map},{"mapWidth",seen.mapWidth},{"mapHeight",seen.mapHeight},
      {"exported",seen.exported},{"now",seen.now},{"mapDecoder",seen.decoder},{"mapDrawn",seen.drawn},{"mapDisplay",seen.display},{"soundKind",seen.soundKind},{"sounded",seen.sounded},{"saving",seen.saving}};
    for(auto &v:all) set(v.name,(int)v.value);
  }
  void readStatus() {
    const DWORD now=GetTickCount();
    if(running>1 || now-readAt<200) return;
    readAt=now;
    const check::Status s=shared::area ? shared::area->status : check::Status{};
    if(s.magic==check::Magic && (s.run!=seen.run || s.ms!=seen.ms || s.step!=seen.step)) {
      const bool first=!seen.magic;
      seen=s; changedAt=now; publish();
      if(s.step==check::StepDone) state(2); else if(running!=1 && !first) state(1);
    }
    if(running==1 && now-changedAt>15000) state(3);
  }
  // The Bluetooth test: 0 none, 1 it works, 2 it is over, 3 gone without a word
  int blue=0; DWORD blueAt=0; unsigned blueBeat=0; bool wiredAfterBlue=false;
  void readBlue() {
    if(!shared::area) return;
    auto &b=shared::area->blue;
    if(blue!=1) { if(blue || !b.beat || b.done) return; blue=1; blueAt=GetTickCount(); }      // one that an earlier window has started
    if(b.beat!=blueBeat) { blueBeat=b.beat; blueAt=GetTickCount(); }
    if(__atomic_load_n(&b.done,__ATOMIC_ACQUIRE)) blue=2; else if(GetTickCount()-blueAt>15000) { blue=3; shared::area->stop=1; }
    if(blue==1 && running>1) b.stop=1;
    set("hotspot",(int)b.hotspot); set("knocks",(int)b.knocks); set("far",(int)b.far);
    set("blueStep",(int)b.step); set("blueError",(int)b.error); set("blue",blue);
    if(blue!=1 && wiredAfterBlue && running!=1) { wiredAfterBlue=false; ihu_log(L"[host] the wireless test is over: connecting by cable"); onProbe(1); }
  }
  unsigned currentArea() const { return shared::area ? __atomic_load_n(&shared::area->confirmed,__ATOMIC_ACQUIRE) : 0; }
  bool dynamic() const {
    const unsigned area=currentArea();
    return shared::area && shared::area->status.now && (area==shared::Whole || area==shared::Tile);
  }
  // The picture for the tile: 504 lines from below the title bar, the same scale as the whole screen (shared.h)
  void position(bool tile) {
    int w=place.w,h=place.h,y=0;
    if(tile) {
      const int high=w*shared::TileHeight/shared::MainWidth,top=banner+place.h-high;
      if(top>=60 && top<=banner && top+high*shared::TileTop/shared::TileHeight+1>=banner) { h=high; y=top-banner; }
      else {
        if(w*shared::TileHeight>h*shared::MainWidth) w=h*shared::MainWidth/shared::TileHeight;
        else h=w*shared::TileHeight/shared::MainWidth;
        y=(place.h-h)/2;
      }
      set("videoWidth",w); set("videoHeight",h); set("videoY",y);
    }
    const int x=(place.w-w)/2;
    hw::where=hw::Rect{place.x+x,SCREEN_H-place.y-y-h,w,h};
    hw::tile.put(tile);
    set("tileVideo",tile);
  }
  void watch() {
    const unsigned confirmed=currentArea();
    const unsigned epoch=shared::epoch();
    const bool newStream=epoch!=videoEpoch;
    videoEpoch=epoch;
    const bool animate=(confirmed==shared::Whole || confirmed==shared::Tile) && (shared::tag()&3);
    const bool tile=last.state==TILE && (animate || confirmed==shared::Tile);
    const bool live=shared::area && running==1 && shown && shared::area->status.now && !hw::ended.get() && !hw::broken.get();
    const auto video=shared::mainVideo((!live || appHome || settingsOpen) ? shared::Hidden : last.state==TILE ? shared::Tile : shared::Whole,confirmed);
    const bool picture=video.show || (animate && video.decode);
    const bool animating=animate && video.decode,animationChanged=animating!=(hw::animate.get()!=0);
    hw::animate.put(animating);
    if(!picture || !animating) hw::blockTouch.put(0);
    if(!picture) hw::willAt.put(0);
    if(shared::area) {
      __atomic_store_n(&shared::area->viewingAt,picture ? GetTickCount()|1 : 0u,__ATOMIC_RELEASE);
      if(!picture) {
        __atomic_store_n(&shared::area->drawnTag,0u,__ATOMIC_RELEASE);
        __atomic_store_n(&shared::area->drawnEpoch,0u,__ATOMIC_RELEASE);
      }
    }
    // The picture is drawn line for line, both in the tile and on the whole screen: a touch stands for its own point
    if(touchWide!=shared::MainWidth) { touchWide=shared::MainWidth; hw::across.put(touchWide); set("touchWide",touchWide); }
    if(shown && (picture && tile)!=(hw::tile.get()!=0)) position(picture && tile);
    hw::motion.takes.put(video.decode);
    if(picture!=(watching.get()!=0)) {
      watching.put(picture);
      set("playing",picture);
      view->as<QQuickWindow>()->update();
      ihu_log(picture ? L"[host] CarPlay on the screen" : L"[host] CarPlay off the screen, %u pictures drawn",hw::motion.drawn.get());
    } else if(video.decode && (newStream || animationChanged || hw::motion.ready.get()==hw::Motion::Fresh || hw::redraw.get())) view->as<QQuickWindow>()->update();
    const int bad=(int)(hw::broken.get() ? hw::broken.get() : hw::ended.get()&0xffff);
    if(bad!=mainError) { mainError=bad; set("mainError",bad); }
  }
  int mainError=0,touchWide=0;
  unsigned videoEpoch=0;
  // The phone's name and the song it plays, for the title bar and the unit's collapsed tile (shared.h)
  unsigned deviceSeen=0,musicSeen=0;
  void readNames() {
    if(!shared::area) return;
    const unsigned d=__atomic_load_n(&shared::area->device,__ATOMIC_ACQUIRE),m=__atomic_load_n(&shared::area->music,__ATOMIC_ACQUIRE);
    bool changed=false;
    if(d!=deviceSeen) { deviceSeen=d; setStr("deviceName",shared::area->deviceName); changed=true; }
    if(m!=musicSeen) { musicSeen=m; setStr("musicTitle",shared::area->musicTitle); changed=true; }
    if(changed && sysui) look();                          // the collapsed tile's title may have changed
  }
  // CarPlay shall be seen: it was chosen on the driver display (reopen.h), or a phone has come
  unsigned fullSeen=0; bool phone=false;
  int appHome=0; unsigned homeSeen=0;                    // the driver touched the car's icon on the phone: show the app's page over CarPlay
  bool settingsOpen=false;                               // QML settings page is open (probe 30/31)
  DWORD pendingConnectAt=0; bool pendingAir=false;       // a connect request waits until the old receiver has ended
  // "Start with the car". The radio opens an app that was in the fourth tile by itself, and it listens then, too. A receiver
  // that works already is seen within a second.
  DWORD autoAt=0;
  void automatic() {
    const DWORD now=GetTickCount();
    if(autoAt && (int)(now-autoAt)>=0) {
      autoAt=0;
      const bool serving=shared::area && shared::area->serving && (int)(now-shared::area->serving)<5000;
      const int how=boot::opened(g_base,g_dir,serving);
      set("autoStart",how==1); set("autoFailed",how==2 ? 2 : 0);
      if(how==1 && !running && blue!=1) { ihu_log(L"[host] start with the car: listening for the phone"); onProbe(1); }
    }
    if(!shared::area) return;
    const bool with=running==1 && shared::area->status.now;
    if(with && !phone) {
      if(dynamic()) { whole.there(); whole.cameAt=0; }
      else whole.came(now);
    }
    const bool appPage=appHome || settingsOpen;
    if(__atomic_exchange_n(&shared::area->expand,0u,__ATOMIC_ACQ_REL) && !appPage && dynamic() && shown && last.state==TILE) onFull();
    phone=with;
    if(running==1) {
      const unsigned home=__atomic_load_n(&shared::area->wentHome,__ATOMIC_ACQUIRE);
      if(home!=homeSeen) {
        const bool newer=home>homeSeen;
        homeSeen=home;
        if(newer) {
          if(!appHome) { appHome=1; set("appHome",1); ihu_log(L"[host] the car's icon was touched: back to the app's page"); }
          leftAlone=false;
          if(shown && last.state==TILE) { whole.touched(now); if(whole.ask(now)) askFull(); }
        }
      }
    } else {
      homeSeen=__atomic_load_n(&shared::area->wentHome,__ATOMIC_ACQUIRE);
    }
    const unsigned asks=shared::area->wantFull;
    if(asks!=fullSeen) {
      const bool newer=asks>fullSeen;
      fullSeen=asks;
      if(newer) {
        ihu_log(L"[host] the phone has come, state %u",last.state);
        if(last.state==TILE && !leftAlone && !appHome && !settingsOpen) whole.touched(now);
      }
    }
  }
  void showCar() { set("carHas",car::s.has ? 1 : 0); set("carKnown",car::s.known ? 1 : 0); set("carAny",car::s.any ? 1 : 0); set("carUnitFuel",car::s.fuelUnit); set("carFuelTenths",car::s.fuelTenths ? 1 : 0); set("carNowTenths",car::s.nowTenths ? 1 : 0); set("carUnitSpeed",car::s.info.unit[1]); set("carUnitDist",car::s.info.unit[2]); set("carAvgFuel",car::s.avgFuel); set("carAvgSpeed",car::s.info.value[1]); set("carFuelNow",car::s.nowFuel); set("carReach",car::s.info.value[3]); set("carOpen",car::s.openMask); set("carTyres",car::s.tyreMask); set("carNight",car::s.night==1 ? 1 : 0); }
  void showLibraries() { set("libraryDone",(int)libraries::done); set("libraryCount",(int)libraries::count); set("libraryKept",(int)libraries::kept); set("libraryCopying",(int)libraries::copying); set("libraries",(int)libraries::state); }
  void showMap() { static const char *const names[]={"mapView","mapSide","mapEta","mapSize","mapZoom"}; for(unsigned i=0;i<cluster::Count;i++) set(names[i],(int)cluster::now[i]); }
  void setStr(const char *name,const wchar_t *v) {
    QObject *root = reinterpret_cast<QObject *>(view->rootObject());
    if (root) root->setProperty(name, QVariant(text(v)));
  }
  void showAoa() { set("aoaState",(int)aoaprobe::state); set("aoaStage",(int)aoaprobe::stage); }
  // Which of the radio's outputs our sound goes to when the radio cannot be asked for CarPlay as its source
  // (voice.h), kept for the next start. RouteNav keeps music on the media output and sends directions to
  // RG Output2 through the radio's own Notice; RouteMedia/RouteVoice keep the 1.0.33 navigation-source path.
  void setRoute(int r) {
    if(r<voice::RouteNav || r>voice::RouteVoice) return;
    const wchar_t *oldFile=boot::in(g_base,L"music-old"),*voiceFile=boot::in(g_base,L"audio-voice");
    bool done=true;
    if(r==voice::RouteNav) { done=boot::put(oldFile,4); DeleteFileW(voiceFile); }
    else if(r==voice::RouteVoice) { DeleteFileW(oldFile); done=boot::put(voiceFile,4); }
    else { DeleteFileW(oldFile); DeleteFileW(voiceFile); }
    voice::route=r;
    voice::retryNav();
    ihu_log(L"[host] CarPlay sound goes to %s%s",r==voice::RouteNav ? L"the original navigation output" : r==voice::RouteVoice ? L"the assistant's output" : L"the media output",done ? L"" : L", it could not be kept");
    set("audioRoute",r);
    set("oldMusic",r==voice::RouteNav ? 1 : 0);
  }
  void askAgain() { if(shared::area) __atomic_store_n(&shared::area->mapAsk,__atomic_load_n(&shared::area->mapAsk,__ATOMIC_RELAXED)+1,__ATOMIC_RELEASE); }
  // Which look the app uses (0 浅色, 1 深色, 2 自适应/跟车灯), kept for the next start. Dark is the default: no file.
  void setTheme(int t) {
    if(t<0 || t>2) return;
    const wchar_t *light=boot::in(g_base,L"theme-light"),*car=boot::in(g_base,L"theme-auto");
    bool done=true;
    if(t==0) { DeleteFileW(car); done=boot::put(light,4); }
    else if(t==2) { DeleteFileW(light); done=boot::put(car,4); }
    else { DeleteFileW(light); DeleteFileW(car); }
    ihu_log(L"[host] theme: %s%s",t==0 ? L"light" : t==2 ? L"auto with the car lights" : L"dark",done ? L"" : L", it could not be kept");
    set("theme",t);
  }
  // How far the music is lowered while navigation speaks (0 不压低, 1 轻微, 2 标准, 3 深度), kept for the next start.
  // No file means 标准 (90/256, about -9 dB), the level the app always used. Applies to directions on the radio's own
  // output (RG Output) and to the fallback that mixes them into our sound alike (voice.h, fill()).
  void setDuck(int d) {
    if(d<0 || d>3) return;
    const wchar_t *none=boot::in(g_base,L"duck-none"),*light=boot::in(g_base,L"duck-light"),*deep=boot::in(g_base,L"duck-deep");
    bool done=true;
    if(d==0) { DeleteFileW(light); DeleteFileW(deep); done=boot::put(none,4); }
    else if(d==1) { DeleteFileW(none); DeleteFileW(deep); done=boot::put(light,4); }
    else if(d==3) { DeleteFileW(none); DeleteFileW(light); done=boot::put(deep,4); }
    else { DeleteFileW(none); DeleteFileW(light); DeleteFileW(deep); }
    voice::duckLow=voice::duckSteps[d];
    ihu_log(L"[host] music lowered for directions to %d of 256%s",(int)voice::duckSteps[d],done ? L"" : L", it could not be kept");
    set("audioDuck",d);
  }
  void startReceiver(bool air) {
    leftAlone=false;
    set("wiped",0); blue=0; set("blue",0); wiredAfterBlue=false;
    wchar_t path[320];
    if(!shared::area) { state(4); return; }
    if((hw::ended.get() && hw::ended.get()!=(0x10000|114)) || hw::broken.get()) { if(hw::ended.get()) startDecoder(); else hw::broken.put(0); }
    shared::area->status=check::Status{};
    memset(&shared::area->blue,0,sizeof shared::area->blue); memset(&shared::area->air,0,sizeof shared::area->air); blueBeat=0;
    shared::area->air.on=air;
    seen=check::Status{};
    fullSeen=shared::area->wantFull; homeSeen=shared::area->wentHome;
    publish();
    wsprintfW(path,L"%sSensusCarPlayReceiver.exe",g_dir);
    static wchar_t word[]=L"by-app";                      // else it could take itself for started by the radio
    if(!ihu_spawn(path,word)) { ihu_log(L"[host] the receiver did not start, error %u",GetLastError()); state(4); return; }
    changedAt=GetTickCount();
    state(1);
    if(!air) return;
    set("blueStep",0); set("blueError",0); set("hotspot",0); set("knocks",0); set("far",0);
    wsprintfW(path,L"%sSensusCarPlayBluetooth.exe",g_dir);
    if(ihu_spawn(path,0)) { blue=1; blueAt=GetTickCount(); }
    else { ihu_log(L"[host] the wireless test did not start, error %u",GetLastError()); blue=3; shared::area->stop=1; }
    set("blue",blue);
  }
  void onProbe(int what) {
    if(what>=0x1000000) {
      const unsigned area=currentArea(),target=last.state==TILE ? shared::Tile : shared::Whole;
      const unsigned tag=shared::tag(),word=(unsigned)what&0xffffff;
      const bool waiting=shared::area && (__atomic_load_n(&shared::area->viewChanging,__ATOMIC_ACQUIRE) ||
          __atomic_load_n(&shared::area->drawnEpoch,__ATOMIC_ACQUIRE)!=shared::epoch() ||
          !shared::touchLayout(target,area,tag,__atomic_load_n(&shared::area->drawnTag,__ATOMIC_ACQUIRE)));
      const bool moving=whole.moving || hw::blockTouch.get() || waiting;
      if(shared::area && watching.get() && area!=shared::Unknown && (!moving || !(word&(1u<<20)))) shared::touch(word);
      return;
    }
    if(libraries::state==libraries::Working) return;
    if(what>=0x100 && what<0x200) {
      // What the driver display shows (cluster.h): 256, 16 for each setting, and what was chosen
      const unsigned k=(what-0x100)>>4,v=what&15;
      const bool kept=cluster::set(k,v);
      ihu_log(L"[host] driver display, setting %u: %u, %s",k,v,kept ? L"kept" : L"NOT kept");
      showMap();
      if(kept) askAgain();
      return;
    }
    if(what==29) {
      const wchar_t *file=boot::in(g_base,L"fps-badge");
      const bool was=boot::there(file);
      const bool done=was ? (DeleteFileW(file)!=0 || !boot::there(file)) : boot::put(file,1);
      const bool on=!was;
      hw::fpsShow=on ? 1 : 0; hw::fpsValue=0;
      ihu_log(L"[host] fps badge: %s%s",on ? L"shown" : L"hidden",done ? L"" : L", it could not be kept");
      set("fpsBadge",on ? 1 : 0);
      return;
    }
    if(what==30 || what==31) { settingsOpen=(what==30); watch(); return; }
    if(what==6) { if(running!=1 && blue!=1) { libraries::start(g_base); showLibraries(); } return; }
    if(what==7 || what==8) {
      const bool done=boot::set(g_base,g_dir,what==7),now=boot::wanted(g_base);
      ihu_log(L"[host] start with the car: %s%s",now ? L"on" : L"off",done ? L"" : L", it could not be changed");
      set("autoStart",now); set("autoFailed",!done); autoAt=0;
      if(what==7 && done && running!=1 && blue!=1) onProbe(1);      // from now on, not only from the next start
      return;
    }
    if(what==11) {
      car::beat();
      const bool done=car::s.has ? car::record() : false;
      ihu_log(L"[car] the normal state of the car is %s",done ? L"kept" : L"not kept");
      showCar(); set("carRecorded",done ? 1 : 2);
      return;
    }
if(what==12) {
    if(running!=1 && blue!=1 && aoaprobe::state!=aoaprobe::Running) { set("exported",0); aoaprobe::start(g_base); showAoa(); }
    else ihu_log(L"[host] AOA probe not started: receiver=%d blue=%d probe=%u",running,blue,aoaprobe::state);
    return;
}
if(what==22) {
    if(running!=1 && blue!=1 && aoaprobe::state!=aoaprobe::Running) { set("exported",0); aoaprobe::start(g_base, 1); showAoa(); }
    else ihu_log(L"[host] AOA probe not started: receiver=%d blue=%d probe=%u",running,blue,aoaprobe::state);
    return;
}
    if(what==9 || what==10) { setRoute(what==10 ? voice::RouteMedia : voice::RouteNav); return; }
    if(what==13 || what==14) {
      // The dashboard's turn card (13) and arrival time (14): the driver chooses whether they are shown
      const unsigned k=what==13 ? cluster::View : cluster::Eta;
      const unsigned v=cluster::now[k] ? 0u : 1u;
      const bool done=cluster::set(k,v);
      ihu_log(L"[host] dashboard %s: %s%s",what==13 ? L"turn card" : L"arrival time",v ? L"shown" : L"hidden",done ? L"" : L", it could not be changed");
      showMap();
      if(done) askAgain();
      return;
    }
    if(what==23 || what==24) {
      // "Live CarPlay tile" (upstream): the phone is offered two view areas. Local branch uses 23/24 (the 1.0.25 UI took 13/14 for the turn card and the arrival time).
      if(running==1 || blue==1) return;
      const wchar_t *file=boot::in(g_base,L"tile-video");
      if(what==23) boot::put(file,1); else DeleteFileW(file);
      set("resizeEnabled",boot::there(file));
      return;
    }
    if(what>=15 && what<=17) { setRoute(what-15); return; }
    if(what>=19 && what<=21) { setTheme(what-19); return; }
    if(what>=25 && what<=28) { setDuck(what-25); return; }
    if(what>=32 && what<=34) {
      if(night::selectMode(g_base,(unsigned)(what-32))) set("carPlayTheme",night::selected);
      else ihu_log(L"[host] could not save the CarPlay theme");
      return;
    }
    if(what==18) {
      if(appHome) { appHome=0; set("appHome",0); }
      closeSettings();
      if(shown && last.state==TILE) { leftAlone=false; const DWORD now=GetTickCount(); whole.touched(now); if(whole.ask(now)) askFull(); }
      return;
    }
    if(what==2) {
      unsigned okN=0;
      const int res=(int)stick::runAll(g_base,&okN);
      ihu_log(L"[host] report export: res=%d targets=%u",res,okN);
      set("exportState",res); set("savedCount",(int)okN);
      set("exported",res==2 ? 0 : res);
      const int sc=(int)stick::count(); set("stickCount",sc); set("stickReady",sc ? 1 : 0);
      return;
    }
    if(what==3) {
      wiredAfterBlue=false; pendingConnectAt=0;
      if(shared::area) { shared::area->stop=1; shared::area->status.now=0; }
      return;
    }
    if(what==5) {
      if(!shared::area) return;
      if(blue==1) { wiredAfterBlue=false; shared::area->blue.stop=1; return; }
    }
    if(what==1 && blue==1) {
      // Use the cable without waiting for the wireless test to end by hand: stop it, connect once it is over.
      wiredAfterBlue=true;
      if(shared::area) { shared::area->blue.stop=1; shared::area->stop=1; }
      ihu_log(L"[host] the wireless test is stopped: connecting by cable once it is over");
      return;
    }
    if(blue==1) return;
    if(what==4) {
      // Not while a receiver works, also one that this app has not noticed yet.
      if(running==1 || (!running && shared::area && shared::area->status.step && shared::area->status.step!=check::StepDone)) return;
      pendingConnectAt=0;
      ihu_log_end();
      const unsigned left=wipe::run(g_base);
      if(shared::area) { shared::clear(); memset(shared::area->sound,0,sizeof shared::area->sound); memset(shared::area->mic,0,sizeof shared::area->mic); shared::area->status=check::Status{}; }
      seen=check::Status{};
      publish(); state(0);
      set("wiped",left ? 2 : 1);
      return;
    }
    if(what!=1 && what!=5) return;
    if(running==1) {
      // The old receiver may still be listening after a disconnect: stop it before starting another,
      // or the second one would only fail on its mutex and say so as an error.
      if(shared::area && shared::area->status.now) return;
      pendingAir=(what==5); pendingConnectAt=GetTickCount()+50;
      if(shared::area) shared::area->stop=1;
      ihu_log(L"[host] reconnecting: stopping the old receiver first");
      return;
    }
    if(running==2 || running==3 || running==4) {
      pendingAir=(what==5); pendingConnectAt=GetTickCount()+200;
      ihu_log(L"[host] reconnecting after the old receiver ended");
      return;
    }
    startReceiver(what==5);
  }
  void begin() {
    set("nativeHost",1);
    set("trackSettings",1);
    set("resizeEnabled",boot::there(boot::in(g_base,L"tile-video")));
    {
      const bool oldMusic=boot::there(boot::in(g_base,L"music-old"));
      const bool voiceRoute=boot::there(boot::in(g_base,L"audio-voice"));
      voice::route=voiceRoute ? voice::RouteVoice : oldMusic ? voice::RouteNav : voice::RouteMedia;
      set("audioRoute",(int)voice::route);
      set("oldMusic",oldMusic ? 1 : 0);
    }
    {
      // How far the music is lowered while navigation speaks: 不压低 / 轻微 / 深度 are kept as files, 标准 is the default.
      const bool duckNone=boot::there(boot::in(g_base,L"duck-none"));
      const bool duckLight=boot::there(boot::in(g_base,L"duck-light"));
      const bool duckDeep=boot::there(boot::in(g_base,L"duck-deep"));
      const int d=duckNone ? 0 : duckLight ? 1 : duckDeep ? 3 : 2;
      voice::duckLow=voice::duckSteps[d];
      set("audioDuck",d);
    }
    cluster::home=g_base; cluster::read(); showMap();
    hw::native::begin(g_base);
    {
      const bool themeLight=boot::there(boot::in(g_base,L"theme-light"));
      const bool themeAuto=boot::there(boot::in(g_base,L"theme-auto"));
      set("theme",themeAuto ? 2 : themeLight ? 0 : 1);
    }
    {
      const bool fps=boot::there(boot::in(g_base,L"fps-badge"));
      hw::fpsShow=fps ? 1 : 0; hw::fpsValue=0; set("fpsBadge",fps ? 1 : 0);
    }
    set("appHome",0);
    if(shared::open()) { startDecoder(); voice::begin(); }
    night::begin(g_base); set("carPlayTheme",night::selected);
    readStatus();
    if(shared::area) {
      fullSeen=shared::area->wantFull; homeSeen=shared::area->wentHome;
    }
    set("autoStart",boot::wanted(g_base)); autoAt=(GetTickCount()+2500)|1;
    { const int sc=(int)stick::count(); set("stickCount",sc); set("stickReady",sc ? 1 : 0); }
    if(!sysui) return;
    look();
    settle=SETTLE;
    startTimer(20,Qt::CoarseTimer);
    if(!videoTick) videoTick=new (ihu_alloc(sizeof(VideoTick) + 64)) VideoTick(view);
  }

protected:
  void timerEvent(QTimerEvent *) override {
    if(shared::area) { shared::area->window=GetTickCount()|1; shared::area->seen=shown; }
    {
      static unsigned fpsAt=0,fpsDrawn=0;
      const unsigned fpsNow=GetTickCount(),fpsD=hw::motion.drawn.get();
      if(!fpsAt) { fpsAt=fpsNow|1; fpsDrawn=fpsD; }
      else if((int)(fpsNow-fpsAt)>=1000) {
        const int v=(int)((fpsD-fpsDrawn)*1000u/(fpsNow-fpsAt));
        static unsigned fpsIn=0,fpsDec=0,fpsSkip=0,fpsLost=0;
        const unsigned inNow=input.total,decNow=hw::motion.decoded.get(),skipNow=hw::motion.skipped.get(),lostNow=input.queue.lost;
        const unsigned inRate=inNow-fpsIn,decRate=decNow-fpsDec,skipRate=skipNow-fpsSkip,lost=lostNow-fpsLost;
        fpsIn=inNow; fpsDec=decNow; fpsSkip=skipNow; fpsLost=lostNow;
        fpsDrawn=fpsD; fpsAt=fpsNow|1;
        if(v!=hw::fpsValue) {
          hw::fpsValue=v;
          if(hw::fpsShow) ihu_log(L"[host] shown frames: %d fps, phone %u/s, decoded %u/s, dropped %u/s, queue lost %u, paint %d ms",v,inRate,decRate,skipRate,lost,(int)hw::paintMs);
        }
      }
    }
    readStatus(); readBlue(); readNames(); automatic();
    if(pendingConnectAt && (int)(GetTickCount()-pendingConnectAt)>=0) {
      if(running==1) {
        if(GetTickCount()-pendingConnectAt<4000) pendingConnectAt=GetTickCount()+100;
        else { pendingConnectAt=0; ihu_log(L"[host] the old receiver does not end; not starting another"); }
      } else {
        pendingConnectAt=0;
        const bool air=pendingAir; pendingAir=false;
        startReceiver(air);
      }
    }
    if(car::beat()) showCar();
    night::poll((unsigned)car::s.info.light,car::s.readAt);
    { static unsigned aoaLast=0xFFFFFFFFu; const unsigned aoaNow=aoaprobe::stage | (aoaprobe::state<<8); if(aoaNow!=aoaLast) { aoaLast=aoaNow; if(aoaprobe::state) showAoa(); } }
    {
      static unsigned probeWas=0;
      static DWORD probeRetryAt=0;
      static unsigned logSeqSeen=0;
      if(aoaprobe::state==aoaprobe::Running) probeWas=1;
      else if(probeWas && (aoaprobe::state==aoaprobe::Done || aoaprobe::state==aoaprobe::Failed)) {
        probeWas=0;
        if(stick::count()) { ihu_log(L"[host] AOA probe finished: exporting the report"); onProbe(2); probeRetryAt=0; }
        else { ihu_log(L"[host] AOA probe finished: no MTP/U disk yet, retry in 10s"); set("stickReady",0); set("stickCount",0); probeRetryAt=GetTickCount()+10000; }
      }
      if(probeRetryAt && (long)(GetTickCount()-probeRetryAt)>=0) { probeRetryAt=0; if(stick::count()) { ihu_log(L"[host] delayed export after MTP remount"); onProbe(2); } }
      if(logSeq!=logSeqSeen) {
        wchar_t snap[4096];
        EnterCriticalSection(logCs); memcpy(snap,logBuf,(logLen+1)*sizeof(wchar_t)); LeaveCriticalSection(logCs);
        logSeqSeen=logSeq; setStr("logTail",snap);
      }
      static int stickBeat=0;
      if(++stickBeat>=100) { stickBeat=0; const int sc=(int)stick::count(); set("stickCount",sc); set("stickReady",sc ? 1 : 0); }   // about two seconds
    }
    if(libraries::state==libraries::Working) { libraries::look(); showLibraries(); }
    watch();
    // Without a live tile the app automatically asks for the whole screen (full.h).
    // Not after Home, or nobody could leave it.
    if (whole.stuck(GetTickCount())) { ihu_log(L"[host] the car does not say how the move ended"); endMove(); }
    if (!leftAlone && !appHome && !settingsOpen && last.state == TILE && whole.ask(GetTickCount())) askFull();
    if (settle > 0) {                                    /* the unit may settle the place a little after its signal */
      settle--;
      if (settle % 12 == 0 && sysui) look();
      if (shown && !frames && ++blank % 100 == 0) {      /* shown for two seconds, nothing drawn: show it again */
        ihu_log(L"[host] nothing drawn yet, showing the window again");
        view->as<QWindow>()->hide();
        view->as<QWindow>()->show();
        if (blank < 500) settle = SETTLE;
      }
    }
  }


private:
  static bool sameName(const char *a,const char *b) { while(*a && *a==*b) { ++a; ++b; } return *a==*b; }
  void set(const char *name, int v)
  {
    static const char *seen[64]; static int seenV[64];
    int freeAt=-1;
    for(int i=0;i<64;i++) {
      if(!seen[i]) { if(freeAt<0) freeAt=i; continue; }
      if(!sameName(seen[i],name)) continue;
      if(seenV[i]==v) return;
      seenV[i]=v; freeAt=-1; break;
    }
    if(freeAt>=0) { seen[freeAt]=name; seenV[freeAt]=v; }
    QObject *root = reinterpret_cast<QObject *>(view->rootObject());
    if (root) root->setProperty(name, QVariant(v));
  }

  enum { SETTLE = 300 };                                 /* beats: six seconds */

  void look()
  {
    SystemUi *ui = reinterpret_cast<SystemUi *>(sysui);
    Layout l = (ui->*ivi_layout)();
    // The unit draws the big icon and title only on the tile it keeps collapsed; the open tile's title is ours
    const bool collapsed = l.state == COLLAPSED;
    const int now = collapsed ? 1 : 2;
    const unsigned names = deviceSeen*131u + musicSeen;
    if (described != now || titleSeen != names) { described = now; titleSeen = names; describe(collapsed); }
    if (whole.moving && l.state != TILE && l.state != FULL) return;
    put(l);
  }

  void put(const Layout &l)
  {
    bool visible = (l.state == TILE || l.state == FULL) && l.w > 0 && l.h > 0;
    if (memcmp(&l, &last, sizeof l)) {
      const bool wasFull = last.state == FULL;
      last = l;
      if (wasFull && l.state != FULL) { leftAlone = true; whole.left = 0; ihu_log(L"[host] left alone: not asking for the whole screen again"); }
      if (l.state == FULL) { if (whole.asked) ihu_log(L"[host] full screen after %u requests", whole.asked); whole.asked = 0; whole.there(); }
      ihu_log(L"[host] place %d,%d %d x %d, free from %d,%d, state %u", l.x, l.y, l.w, l.h, l.free_x, l.free_y, l.state);
      if (visible) {
        place = l;
        if (shared::area && (l.state == TILE || l.state == FULL)) shared::area->moved = GetTickCount()|1;
        banner = 0;                                      /* there the unit takes the touches: room for a title */
        if (l.state == TILE && l.free_y > l.y && l.free_y < l.y + l.h) { banner = l.free_y - l.y; place.y += banner; place.h -= banner; }
        if (place.w > SCREEN_W) place.w = SCREEN_W;
        if (place.h > SCREEN_H) place.h = SCREEN_H;
        set("placeX", place.x);
        set("placeY", place.y);
        set("placeWidth", place.w);
        set("placeHeight", place.h);
        set("banner", banner);
        set("full", l.state == FULL);
        const unsigned confirmed=currentArea();
        position(l.state==TILE && (confirmed==shared::Tile || (confirmed==shared::Whole && (shared::tag()&3))));
        if(shown) watch();   // gate touch and drawing before the next timer tick
      }
    }
    if(shared::area && !whole.moving)
      __atomic_store_n(&shared::area->place,!visible ? shared::Hidden : l.state==TILE ? shared::Tile : shared::Whole,__ATOMIC_RELEASE);
    if (visible == shown) return;
    shown = visible;
    if (shown && l.state == TILE && !dynamic()) whole.opened(GetTickCount()); else whole.there();
    set("activePane", shown);
    ihu_log(shown ? L"[host] shown" : L"[host] hidden");
    if (!shown) { view->as<QWindow>()->hide(); return; }
    view->as<QWindow>()->show();
    view->as<QWindow>()->requestActivate();
  }

  QQuickView *view;
  VideoTick *videoTick=0;
  Layout last, place; int banner = 0;
  bool shown;
  int described;                                         /* the tile's text: 0 to be given, 1 given, 2 cleared */
  unsigned titleSeen;                                    /* which name and song the last text was for */
  unsigned frames;
  int settle, blank;
  FullScreen whole;
  bool leftAlone = false;                                /* the driver pressed Home or opened another app */
};

static void tile_metacall(QObject *o, QMetaObject::Call c, int id, void **a)
{
  TileShell *t = static_cast<TileShell *>(o);
  if (c != QMetaObject::InvokeMetaMethod) return;
  switch (id) {
    case 0: t->onWill(); break;
    case 1: t->onDid(); break;
    case 2: t->onFrame(); break;
    case 3: t->onFull(); break;
    case 4: t->onProbe(*(int*)a[1]); break;
    case 5: if(const unsigned e=hw::paint(watching.get()!=0)) if(!hw::broken.get()) { hw::broken.put(e); ihu_log(L"[host] the picture cannot be drawn: %u",e); } break;
  }
}

static void link(void *from, const char *signal, TileShell *to, const char *slot)
{
  /* "2" and "1" are what Qt's SIGNAL and SLOT macros put in front */
  QMetaObject::Connection c = QObject::connect(reinterpret_cast<QObject *>(from), signal, to, slot, Qt::AutoConnection);
  if (!c.d) {
    wchar_t w[64];
    int i = 0;
    for (; signal[i] && i < 63; i++) w[i] = signal[i];
    w[i] = 0;
    ihu_log(L"[host] NOT connected: %s", w);
  }
}

static void on_qt_message(QtMsgType kind, const QMessageLogContext &, const QString &s) { ihu_log(L"[qt %d] %s", (int)kind, (const wchar_t *)s.utf16()); }

/* ---- start ---- */

/* QtArbiter passes the ID of this run and the package ID. Qt reads them to register the process with the unit, so they
 * must reach it; CE leaves the program's name out of the command line, and it is put back in front. */
static char *g_argv[18];
static int g_argc;
static void read_arguments()
{
  static char buf[1200];
  int o = 0;
  bool quoted = false;
  g_argv[g_argc++] = buf;
  const char *name = "stopwatch.exe";
  while ((buf[o++] = *name++)) {}
  for (const wchar_t *c = ihu_cmdline; c && *c && g_argc < 17 && o < 1190;) {
    if (*c == ' ' || *c == '\t') { c++; continue; }
    g_argv[g_argc++] = buf + o;
    for (; *c && o < 1190 && (quoted || (*c != ' ' && *c != '\t')); c++) {
      if (*c == '"') quoted = !quoted;
      else buf[o++] = *c < 128 ? (char)*c : '?';
    }
    buf[o++] = 0;
  }
}

/* ---- tell Homebrew (0x000000C1, SPAppstore) that this app is installed, so it can be updated from the repository ----
 * The store keeps its installed apps in \HDD3\Qt\0x000000C1\data\installed.json : a JSON array of objects with
 * id, versionCode, name, version, repo. We read our manifest and merge one entry into that file (the file is left
 * untouched if it is not what we expect). Written by hand: no JSON library here. */
static const char *reg_find(const char *h, const char *n)
{
  for (; *h; h++) { const char *a = h, *b = n; while (*b && *a == *b) { a++; b++; } if (!*b) return h; }
  return 0;
}
static unsigned reg_len(const char *s) { unsigned n = 0; while (s[n]) n++; return n; }
static char *reg_add(char *o, const char *s) { while (*s) *o++ = *s++; return o; }
static bool reg_write(HANDLE f, const char *s, unsigned n)
{
  DWORD w = 0;
  while (n) {
    const DWORD part = n > 65536 ? 65536 : n;
    if (!WriteFile(f, s, part, &w, 0) || w != part) return false;
    s += part; n -= part;
  }
  return true;
}
static int homebrew_register()
{
  wchar_t dir[320], data[320], path[320], tmp[320];
  static const char REPO[] = "https://raw.githubusercontent.com/LuSuAllen/SensusCarPlay-CN/main/spappstore.json";
  wsprintfW(dir, L"\\HDD3\\Qt\\0x000000C1\\app");
  if (GetFileAttributesW(dir) == 0xffffffffu) return 0;          // Homebrew is not on this unit: nothing to do
  wsprintfW(data, L"\\HDD3\\Qt\\0x000000C1\\data");
  CreateDirectoryW(data, 0);
  wsprintfW(path, L"%s\\ManifestFile.ini", dir);
  HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
  if (f == INVALID_HANDLE_VALUE) return 0;
  static char raw[16384], text[8192], entry[512];
  DWORD n = 0;
  const bool read = ReadFile(f, raw, sizeof raw - 1, &n, 0) != 0;
  CloseHandle(f);
  if (!read || n < 4) return 0;
  unsigned t = 0;                                                // the manifest is UTF-16LE; the fields we need are ASCII
  for (unsigned i = 0; i + 1 < n && t + 1 < sizeof text; i += 2) {
    const unsigned char c = (unsigned char)raw[i];
    text[t++] = c >= 32 && c < 127 ? (char)c : ' ';
  }
  text[t] = 0;
  int code = 0; char version[96]; version[0] = 0;
  const char *p = reg_find(text, "ApplicationVersion");
  if (p && (p = reg_find(p, "="))) { for (p++; *p == ' ' || *p == '\t'; p++) {} for (; *p >= '0' && *p <= '9'; p++) code = code * 10 + (*p - '0'); }
  p = reg_find(text, "BuildVersion");
  if (p && (p = reg_find(p, "="))) {
    for (p++; *p == ' ' || *p == '\t'; p++) {}
    if (*p == '"') { p++; unsigned v = 0; for (; *p && *p != '"' && v + 1 < sizeof version; p++) version[v++] = *p; version[v] = 0; }
  }
  if (!code || !version[0]) { ihu_log(L"[host] Homebrew registration: no version in the manifest"); return 0; }
  if (version[0] == 'v' || version[0] == 'V') { for (unsigned i = 1; i <= reg_len(version); i++) version[i - 1] = version[i]; }
  char *e = entry;
  e = reg_add(e, "{\"id\":\"0x000000EA\",\"versionCode\":");
  { char rev[16], num[16]; unsigned r = 0, k = 0; for (int x = code; x; x /= 10) rev[r++] = (char)('0' + x % 10); while (r) num[k++] = rev[--r]; num[k] = 0; e = reg_add(e, num); }
  e = reg_add(e, ",\"name\":\"CarPlay+\",\"version\":\"");
  for (const char *q = version; *q; q++) if ((unsigned char)*q >= 32 && (unsigned char)*q < 127 && *q != '"' && *q != '\\') *e++ = *q;
  e = reg_add(e, "\",\"repo\":\"");
  e = reg_add(e, REPO);
  e = reg_add(e, "\"}");
  const unsigned elen = (unsigned)(e - entry);
  wsprintfW(path, L"%s\\installed.json", data);
  wsprintfW(tmp, L"%s\\installed.tmp", data);
  char *old = (char *)ihu_alloc(300000);
  if (!old) return 4;
  DWORD have = 0;
  f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
  if (f != INVALID_HANDLE_VALUE) {
    const bool rok = ReadFile(f, old, 299999, &have, 0) != 0;
    CloseHandle(f);
    if (!rok) { ihu_free(old); return 4; }
  }
  old[have] = 0;
  unsigned keep = have;
  while (keep && (old[keep - 1] == ' ' || old[keep - 1] == '\t' || old[keep - 1] == '\r' || old[keep - 1] == '\n')) keep--;
  unsigned lead = 0;
  while (lead < keep && (old[lead] == ' ' || old[lead] == '\t' || old[lead] == '\r' || old[lead] == '\n')) lead++;
  const bool array = keep >= lead + 2 && old[lead] == '[' && old[keep - 1] == ']';
  int mode = 0;                                                  // 0 new, 1 append, 2 replace, 3 unchanged, -1 refuse
  const char *open = 0, *close = 0, *comma = "";
  if (have == 0) mode = 0;
  else if (!array) mode = -1;
  else {
    const char *id = reg_find(old, "\"0x000000EA\"");
    if (id && id < old + keep) {
      open = id; while (open > old && *open != '{') open--;
      close = id; while (close < old + keep && *close != '}') close++;
      const char *vc = open < old + keep && close < old + keep ? reg_find(open, "\"versionCode\"") : 0;
      if (open < old && *open == '{' && close < old + keep && vc && vc < close && (vc = reg_find(vc, ":")) && vc < close) {
        int haveCode = 0;
        for (vc++; vc < close && (*vc == ' ' || *vc == '\t'); vc++) {}
        if (vc < close && *vc >= '0' && *vc <= '9') {
          for (; vc < close && *vc >= '0' && *vc <= '9'; vc++) haveCode = haveCode * 10 + (*vc - '0');
          mode = haveCode >= code ? 3 : 2;
        } else mode = -1;
      } else mode = -1;
    } else {
      const char *b = old + lead + 1, *be = old + keep - 1;
      while (be > b && (be[-1] == ' ' || be[-1] == '\t' || be[-1] == '\r' || be[-1] == '\n')) be--;
      comma = be > b ? "," : "";
      mode = 1;
    }
  }
  int result = 0;
  if (mode == 3) result = 1;
  else if (mode >= 0) {
    f = CreateFileW(tmp, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    bool ok = f != INVALID_HANDLE_VALUE;
    if (ok) {
      static const char NEW[] = "[\r\n  ", TAIL[] = "\r\n]\r\n", TAIL2[] = "\r\n";
      if (mode == 0) ok = reg_write(f, NEW, 4) && reg_write(f, entry, elen) && reg_write(f, TAIL, 5);
      else if (mode == 1) {
        const unsigned last = keep - 1;
        ok = reg_write(f, old, last) && reg_write(f, comma, reg_len(comma)) && reg_write(f, "\r\n  ", 4) &&
             reg_write(f, entry, elen) && reg_write(f, TAIL, 5);
      } else {
        ok = reg_write(f, old, (unsigned)(open - old)) && reg_write(f, entry, elen) &&
             reg_write(f, close + 1, (unsigned)(old + keep - (close + 1))) && reg_write(f, TAIL2, 2);
      }
      if (ok) ok = FlushFileBuffers(f) != 0;
      CloseHandle(f);
    }
    if (ok) {
      DeleteFileW(path);
      ok = MoveFileW(tmp, path) != 0;
    }
    if (ok) result = mode == 2 ? 3 : 2;
    else { DeleteFileW(tmp); result = 4; }
  }
  ihu_free(old);
  ihu_log(L"[host] Homebrew registration: %d (0 no store, 1 up to date, 2 added, 3 replaced, 4 failed)", result);
  return result;
}

extern "C" int ihu_main(void)
{
  wchar_t path[320];
  int n = (int)GetModuleFileNameW(0, g_dir, 260);
  while (n > 0 && g_dir[n - 1] != L'\\') n--;
  g_dir[n] = 0;
  for (n--; n > 0 && g_dir[n - 1] != L'\\'; n--) {}
  for (int i = 0; i < n; i++) g_base[i] = g_dir[i];
  wsprintfW(path, L"%sdata", g_base);
  CreateDirectoryW(path, 0);
  wsprintfW(path, L"%sdata\\view.log", g_base);
  // A few runs in one file: the radio ends the app and starts it again as it likes.
  HANDLE old = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
  if (old != INVALID_HANDLE_VALUE) {
    const DWORD size = GetFileSize(old, 0); CloseHandle(old);
    if (size > 600000) {
      wchar_t prev[320]; wsprintfW(prev, L"%sdata\\view_prev.log", g_base);
      DeleteFileW(prev); MoveFileW(path, prev);
    }
  }
  InitializeCriticalSection(logCs);
  ihu_log_also=logRingPut;
  ihu_log_to_file(path);
  ihu_log(L"[host] SensusCarPlay in %s, arguments: %s", g_dir, ihu_cmdline ? ihu_cmdline : L"");
  read_arguments();
  homebrew_register();
  static const wchar_t *const reports[] = { L"view.log" };
  live::begin(g_base, reports, 1, 1000);                 /* before anything that can fail */

  qInstallMessageHandler(on_qt_message);
  new (ihu_alloc(1024)) QGuiApplication(g_argc, g_argv, 0x050100);
  QQuickView *view = new (ihu_alloc(1024)) QQuickView(0);
  view->setResizeMode(QQuickView::SizeRootObjectToView);
  view->as<QWindow>()->resize(SCREEN_W, SCREEN_H);
  view->as<QQuickWindow>()->setColor(QColor(Qt::transparent));

  bool hmi = load_ivi();
  tile_meta.superdata = object_meta;
  TileShell *shell = new (ihu_alloc(sizeof(TileShell) + 64)) TileShell(view);
  reinterpret_cast<QObject*>(view)->installEventFilter(shell);
  link(view, "2frameSwapped()", shell, "1onFrame()");
  if (hmi) {
    link(sysui, "2notifyWillSetWidgetState()", shell, "1onWill()");
    link(sysui, "2notifyDidSetWidgetState()", shell, "1onDid()");
  } else sysui = 0;
  wsprintfW(path, L"%sqml\\main.qml", g_dir);
  view->setSource(QUrl::fromLocalFile(text(path)));
  if (!view->rootObject()) {                             /* without a window the radio waits for good, and opens no other app */
    ihu_log(L"[host] main.qml does not load, the plain screen instead");
    wsprintfW(path, L"%sqml\\problem.qml", g_dir);
    view->setSource(QUrl::fromLocalFile(text(path)));
  }
  if (view->rootObject()) link(view->rootObject(), "2wantsFullScreen()", shell, "1onFull()");
  else { ihu_log(L"[host] no screen at all"); live::finish(); return 1; }
  link(view->rootObject(),"2probe(int)",shell,"1onProbe(int)");
  // Before the pictures are swapped, on the thread that draws.
  QObject::connect(reinterpret_cast<QObject*>(view),"2afterRendering()",shell,"1onDraw()",Qt::DirectConnection);
  if (!hmi) { live::finish(); return 2; }
  shell->begin();
  ihu_log(L"[host] running");
  const int rc = QGuiApplication::exec();
  live::finish();
  return rc;
}
