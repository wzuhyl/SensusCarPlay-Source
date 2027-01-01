#pragma once
#include "boot.h"
#include "shared.h"
// Adapted from upstream SensusCarPlay 1.0.21 (Egor Blinov, fbe5f1c).
// CN already reads QVICIFCarSignal for the car status cards (car.h).
namespace night {
using shared::Light;
using shared::Dark;
enum : unsigned { Auto=0 };

static unsigned choice(const wchar_t *base) {
    unsigned n=0;
    return boot::there(boot::in(base,L"theme"),&n) && n<=Dark ? n : Auto;
}

// The stored setting is available to the receiver before the Qt window opens.
static unsigned stored() {
    HANDLE lib=LoadLibraryW(L"AppSettingLib.dll");
    if(!lib) return Light;
    auto make=(void*(*)(void*))GetProcAddressW(lib,L"??0APS_UserDataSetting@@QAA@XZ");
    auto get=(unsigned char(*)(void*))GetProcAddressW(lib,L"?GetNightMode@APS_UserDataSetting@@QAAEXZ");
    auto drop=(void(*)(void*))GetProcAddressW(lib,L"??1APS_UserDataSetting@@UAA@XZ");
    if(!make || !get || !drop) return Light;
    alignas(8) unsigned char room[1024]={};
    make(room);
    const unsigned mode=get(room)==1 ? Dark : Light;
    drop(room);
    return mode;
}

static inline void prime(const wchar_t *base) {
    if(!shared::area || shared::theme()) return;
    const unsigned mode=choice(base);
    unsigned empty=0;
    __atomic_compare_exchange_n(&shared::area->theme,&empty,mode ? mode : stored(),false,__ATOMIC_RELEASE,__ATOMIC_RELAXED);
}

struct Signal {
    unsigned current,pending,since;
    // Take the first valid reading at once; wait for three stable seconds on a change.
    void sample(unsigned value,unsigned t) {
        if(value!=Light && value!=Dark) { pending=0; return; }
        if(!current || value==current) { current=value; pending=0; return; }
        if(value!=pending) { pending=value; since=t; }
        else if(t-since>=3000) { current=value; pending=0; }
    }
};
static Signal car;
static unsigned selected,fallback,last;
static bool sampled;

static void publish() {
    const unsigned mode=selected ? selected : car.current ? car.current : fallback;
    if(shared::area && mode!=shared::theme()) {
        __atomic_store_n(&shared::area->theme,mode,__ATOMIC_RELEASE);
        ihu_log(L"[theme] %s (%s)",mode==Dark ? L"dark" : L"light",selected ? L"manual" : car.current ? L"car" : L"stored");
    }
}
static inline bool selectMode(const wchar_t *base,unsigned mode) {
    if(mode==selected) return true;
    if(mode>Dark) return false;
    const wchar_t *file=boot::in(base,L"theme");
    if(mode) { if(!boot::put(file,mode)) return false; }
    else if(boot::there(file) && !DeleteFileW(file)) return false;
    selected=mode;
    publish();
    return true;
}

// Called with the timestamp of the car status reading, so repeated UI ticks do not count as new samples.
static void poll(unsigned value,unsigned t) {
    if(sampled && t==last) return;
    if(sampled && t-last>2000) car.pending=0;
    sampled=true;
    last=t;
    car.sample(value,t);
    publish();
}
static inline void begin(const wchar_t *base) {
    selected=choice(base);
    fallback=selected ? 0 : shared::theme();
    if(!fallback) fallback=stored();
    car={}; sampled=false;
    publish();
}
}
