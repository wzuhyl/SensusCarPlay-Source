// VoCarplayBluetooth.exe: the way to CarPlay without a cable, as a program of its own, so that neither a
// crash nor what it does to the car's Bluetooth outlives it or touches the receiver. Started by the app.
#include <ihu/ihu.h>
static unsigned begun;
#define ihu_log(text,...) ihu_log(L"%u " text,GetTickCount()-begun,##__VA_ARGS__)
#include "shared.h"
#include "runlock.h"
#include "worker.h"
#include "bluetooth.h"
#include "hotspot.h"
#include "source.h"
#include "places.h"
#include "traces.h"
#include "names.h"
#include "export.h"
#include "live.h"
extern "C" int ihu_main(void) {
    static wchar_t base[260],file[320];
    int n=(int)GetModuleFileNameW(0,base,260);
    for(int level=0;level<2;level++) { if(level) n--; while(n>0 && base[n-1]!=L'\\') n--; }
    base[n]=0;
    runlock::Guard only;
    const auto lock=only.open(appid::BluetoothMutex,appid::BluetoothGuard);
    if(lock!=runlock::Ready) {
        if(lock==runlock::OtherBusy && shared::open()) {
            ihu_log(L"[bluetooth] the original CarPlay Bluetooth helper is running");
            shared::area->blue.error=183;
            shared::requestStop();
            __atomic_store_n(&shared::area->blue.done,1u,__ATOMIC_RELEASE);
        }
        return 1;
    }
    check::path(file,base,L"bluetooth.txt");
    wchar_t prev[320];
    check::path(prev,base,L"bluetooth_prev.txt");
    DeleteFileW(prev);
    stick::copy(file,prev);                               // keep the report of the run before
    DeleteFileW(file);
    ihu_log_to_file(file);
    begun=GetTickCount();
    ihu_log(L"[bluetooth] " APP_PREFIX_W L" 1.0.34-vocarplay-beta1");
    static const wchar_t *const reports[]={L"bluetooth.txt"};
    live::begin(base,reports,1,0);
    source::repair(base);                                 // a test cut short last time may have left the car's internet switched
    if(!shared::open()) { live::finish(); return 2; }
    auto &b=shared::area->blue; auto &air=shared::area->air; auto &status=shared::area->status;
    b.beat=1;
    // The receiver first: the phone has to be told its door.
    for(int i=0;i<200 && !__atomic_load_n(&air.known,__ATOMIC_ACQUIRE) && !b.stop && !shared::stopRequested() && status.step!=check::StepDone;i++) { b.beat=GetTickCount()-begun+1; Sleep(100); }
    blue::Net &net=blue::net;
    net.port=air.port; memcpy(net.id,air.id,sizeof net.id); memcpy(net.mac,air.mac,sizeof net.mac); memcpy(net.number,air.number,6); net.ip=places::ours;
    if(!air.known || b.stop || shared::stopRequested() || status.step==check::StepDone) {
        ihu_log(L"[bluetooth] the receiver is not ready or the test was stopped");
        shared::requestStop(); __atomic_store_n(&b.done,1u,__ATOMIC_RELEASE); live::finish(); return 3;
    }
    HANDLE side=CreateThread(0,0,hotspot::run,0,0,0);
    unsigned lookAt=0,begunSeen=0,upSeen=0,told=0;
    blue::run([&]{ return b.stop!=0 || shared::stopRequested() || status.step==check::StepStopping || status.step==check::StepDone; },[&]{
        b.step=blue::best; b.error=blue::code; b.tries=blue::tries_; b.hotspot=hotspot::state(); b.devices=hotspot::devices; b.beat=GetTickCount()-begun+1;
        if(!told && blue::best>=blue::Trusted) { told=1; traces::tell(L"a phone is there"); }
        if(lookAt && (int)(GetTickCount()-lookAt)<1000) return;
        lookAt=GetTickCount()|1;
        // The inner address when there is no other: a guest did not get there in our tests, but the car needs no phone for its internet.
        places::look(); net.ips=places::way ? places::way : places::count; net.all=places::all; net.way=places::way; b.way=places::way;
        unsigned half,up;
        places::knocks(net.port,half,up);
        if(half!=begunSeen || up!=upSeen) { begunSeen=half; upSeen=up; ihu_log(L"[places] at our door: %u begun and not finished, %u open",half,up); }
        traces::visitors(net.port);
        if(half) b.knocks|=1;
        if(up) b.knocks|=2;
    },[&]{
        if(!hotspot::ready()) return false;
        if(!net.name[0]) { memcpy(net.name,hotspot::name,sizeof net.name); memcpy(net.key,hotspot::key,sizeof net.key); }
        return true;
    },[&]{ return status.now ? 2 : status.joined ? 1 : 0; });
    traces::tell(L"at the end");
    shared::requestStop();                               // no more phone to wait for
    if(side) {
        __atomic_store_n(&hotspot::restore,1u,__ATOMIC_RELEASE);
        // Keep the Bluetooth interlocks until the Wi-Fi is confirmed restored
        // and all outstanding radio calls have returned.
        worker::join(side,L"hotspot",[](bool){ shared::area->blue.beat=GetTickCount()-begun+1; });
    } else hotspot::over=1;
    b.step=blue::best; b.error=blue::code;
    __atomic_store_n(&b.done,1u,__ATOMIC_RELEASE);
    names::run();                                         // last, for the report: see names.h
    live::finish();
    return 0;
}
