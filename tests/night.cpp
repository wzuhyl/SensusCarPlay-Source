// Startup fallback, stable car signal, and the persisted driver's choice.
#define TEST
#include <ihu/ihu.h>
#include "../src/night.h"

static unsigned bytes,clock_=0xfffff000u;
static bool locked,missing,present;
static void *make(void *p) { return p; }
static void drop(void*) {}
static unsigned char stored(void*) { return 1; }
void ihu_log(const wchar_t*,...) {}
HANDLE LoadLibraryW(const wchar_t*) { return missing ? 0 : (HANDLE)1; }
void *GetProcAddressW(HANDLE,const wchar_t *name) {
    const std::wstring n=name;
    if(n==L"??0APS_UserDataSetting@@QAA@XZ") return (void*)make;
    if(n==L"??1APS_UserDataSetting@@UAA@XZ") return (void*)drop;
    if(n==L"?GetNightMode@APS_UserDataSetting@@QAAEXZ") return (void*)stored;
    return 0;
}
int wsprintfW(wchar_t *out,const wchar_t*,...) { *out=0; return 0; }
HANDLE CreateFileW(const wchar_t*,DWORD access,DWORD,void*,DWORD,DWORD,HANDLE) {
    return (access==GENERIC_WRITE ? locked : !present) ? INVALID_HANDLE_VALUE : (HANDLE)1;
}
DWORD GetFileSize(HANDLE,DWORD*) { return bytes; }
BOOL WriteFile(HANDLE,const void*,DWORD n,DWORD *done,void*) { present=true; bytes=*done=n; return 1; }
BOOL FlushFileBuffers(HANDLE) { return 1; }
BOOL CloseHandle(HANDLE) { return 1; }
BOOL DeleteFileW(const wchar_t*) { if(locked) return 0; present=false; bytes=0; return 1; }

int main() {
    using namespace night;
    static shared::Area area;
    shared::area=&area;
    const wchar_t *base=L"";
    missing=true; begin(base); assert(shared::theme()==Light);
    assert(selectMode(base,Dark) && shared::theme()==Dark && choice(base)==Dark);
    assert(selectMode(base,Auto) && shared::theme()==Light && !present);
    missing=false; area.theme=0;
    bytes=99; present=true; assert(choice(base)==Auto);
    prime(base); assert(shared::theme()==Dark); // service before Qt
    begin(base); assert(shared::theme()==Dark);
    auto sample=[](unsigned value,unsigned ms=1000) {
        clock_+=ms; poll(value,clock_); return shared::theme();
    };
    assert(sample(0)==Dark && sample(Light)==Light);
    assert(sample(Dark)==Light && sample(Dark)==Light && sample(Light)==Light);
    assert(sample(Dark)==Light && sample(0)==Light);
    // Wrap the clock while a stable change is being confirmed.
    clock_=0xfffff800u;
    assert(sample(Dark)==Light && sample(Dark)==Light && sample(Dark)==Light && sample(Dark)==Dark);
    assert(sample(0)==Dark && sample(3)==Dark);
    assert(selectMode(base,Light) && shared::theme()==Light && choice(base)==Light);
    locked=true; assert(!selectMode(base,Auto) && !selectMode(base,Dark) && selected==Light); locked=false;
    assert(selectMode(base,Auto) && shared::theme()==Dark && !present);
    assert(selectMode(base,Dark) && choice(base)==Dark && !selectMode(base,3));
    assert(sample(Light)==Dark && sample(Light,5000)==Dark && sample(Light)==Dark && sample(Light)==Dark);
    poll(Light,clock_); assert(car.current==Dark); // same reading is not another poll
    assert(sample(Light)==Dark && car.current==Light);
    assert(selectMode(base,Auto) && shared::theme()==Light);
    prime(base); assert(shared::theme()==Light);
    assert(selectMode(base,Light)); area.theme=0; prime(base); assert(shared::theme()==Light);
    shared::area=0; begin(base); poll(Dark,++clock_);
    puts("OK");
}
