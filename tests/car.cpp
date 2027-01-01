// src/car.h against pretended QtVictoriaIF and AppSettingLib: where the average fuel comes from,
// how its unit is shown, and that the trip computer's average speed is left as the car gave it.
#include <ihu/ihu.h>
#include "../src/copy.h"
wchar_t g_base[260] = L"\\a\\data\\";
#include "../src/car.h"
static DWORD clock_ms = 5000;
static std::vector<std::wstring> logs;
static int fail_disk;

static void *qt_car = (void *)0x100; static void *qt_lib = (void *)0x200, *as_lib = (void *)0x300;
static int make_calls, avg_calls, drop_calls; static void *made_room;
static struct { int settingsFuel, settingsNow; bool qt, as, noExtension; } fake;
static car::Info given{}; static car::More ext{};
static int init_calls; static std::string written;

static void qt_init(void *self) { assert(self == qt_car); ++init_calls; }
static void *qt_instance() { return qt_car; }
static void *qt_get(void *self, void *out) { assert(self == qt_car); memcpy(out, &given, sizeof given); return out; }
static void *qt_more(void *self, void *out) { assert(self == qt_car); memcpy(out, &ext, sizeof ext); return out; }
static void *fuel_make(void *room) { assert(!made_room); for (int i = 0; i < car::FuelRoom; i++) assert(!((unsigned char *)room)[i]); made_room = room; ++make_calls; memset(room, 0x5a, 64); return room; }
static int fuel_avg(void *room) { assert(room == made_room); ++avg_calls; return fake.settingsFuel; }
static int fuel_now(void *room) { assert(room == made_room); ++avg_calls; return fake.settingsNow; }
static void fuel_drop(void *room) { assert(room == made_room); made_room = 0; ++drop_calls; }

DWORD GetTickCount() { return clock_ms; }
void Sleep(DWORD ms) { clock_ms += ms; }
void ihu_log(const wchar_t *f, ...) { wchar_t b[300]; std::wstring s(f); for (size_t i; (i = s.find(L"%s")) != s.npos;) s.replace(i, 2, L"%ls"); va_list v; va_start(v, f); vswprintf(b, 300, s.c_str(), v); va_end(v); logs.push_back(b); }
int wsprintfW(wchar_t *o, const wchar_t *f, ...) { std::wstring s(f); for (size_t i; (i = s.find(L"%s")) != s.npos;) s.replace(i, 2, L"%ls"); va_list v; va_start(v, f); int n = vswprintf(o, 300, s.c_str(), v); va_end(v); return n; }
HANDLE LoadLibraryW(const wchar_t *n) { if (std::wstring(n) == L"QtVictoriaIF.dll") return fake.qt ? qt_lib : 0; if (std::wstring(n) == L"AppSettingLib.dll") return fake.as ? as_lib : 0; return 0; }
void *GetProcAddressW(HANDLE h, const wchar_t *n) {
    if (h == qt_lib) {
        const std::wstring s(n);
        if (s == L"?Initialize@QVICIFCarSignal@@QAAXXZ") return (void *)qt_init;
        if (s == L"?GetInstance@QVICIFCarSignal@@SAPAV1@XZ") return (void *)qt_instance;
        if (s == L"?GetInfo@QVICIFCarSignal@@QBA?AUQVICIF_CarSignal_Info@@XZ") return (void *)qt_get;
        if (s == L"?GetInfoExtension@QVICIFCarSignal@@QBA?AUQVICIF_CarSignal_Info_Extension@@XZ") return fake.noExtension ? 0 : (void *)qt_more;
    }
    if (h == as_lib) {
        const std::wstring s(n);
        if (s == L"??0APS_UserDataSetting@@QAA@XZ") return (void *)fuel_make;
        if (s == L"?GetCurrentFuelConsumption@APS_UserDataSetting@@QAAHXZ") return (void *)fuel_now;
        if (s == L"?GetAvgFuelConsumption@APS_UserDataSetting@@QAAHXZ") return (void *)fuel_avg;
        if (s == L"??1APS_UserDataSetting@@UAA@XZ") return (void *)fuel_drop;
    }
    return 0;
}
HANDLE CreateFileW(const wchar_t *n, DWORD, DWORD, void *, DWORD how, DWORD, HANDLE) {
    if (std::wstring(n) != L"\\a\\data\\car-normal") return INVALID_HANDLE_VALUE;
    if (how == OPEN_EXISTING) return INVALID_HANDLE_VALUE;
    if (fail_disk) return INVALID_HANDLE_VALUE;
    written.clear(); return (HANDLE)8;
}
BOOL ReadFile(HANDLE, void *, DWORD, DWORD *got, void *) { *got = 0; return 0; }
BOOL WriteFile(HANDLE, const void *p, DWORD n, DWORD *put, void *) { written.append((const char *)p, n); *put = n; return 1; }
BOOL FlushFileBuffers(HANDLE) { return 1; } BOOL CloseHandle(HANDLE) { return 1; }

static size_t count(const wchar_t *part) { size_t n = 0; for (auto &l : logs) if (l.find(part) != std::wstring::npos) ++n; return n; }

int main() {
    fake.qt = fake.as = true; fake.settingsFuel = 68; fake.settingsNow = 90;
    given.unit[0] = 4; given.unit[1] = 0; given.unit[2] = 0;            // CarSignal's fuel unit is not filled in
    given.value[0] = 0; given.value[1] = 33; given.value[2] = 506; given.value[3] = 750;
    car::begin();
    assert(car::s.has && init_calls == 1);
    assert(car::s.fuelMake && car::s.fuelAvg && car::s.fuelDrop);

    // AppSettingLib answers the average fuel; an unknown CarSignal unit becomes L/100km, not a dash.
    assert(car::beat());
    assert(make_calls == 1 && avg_calls == 2 && drop_calls == 1 && !made_room);
    assert(car::s.settingsFuel == 68 && car::s.avgFuel == 68 && car::s.fuelUnit == 0);
    assert(car::s.fuelTenths && car::s.fuelSettings);
    assert(car::s.settingsNow == 90 && car::s.nowFuel == 90 && car::s.nowTenths);
    assert(car::s.info.value[1] == 33 && car::s.info.unit[1] == 0 && car::s.info.value[3] == 750);  // speed/range untouched
    assert(logs.size() == 2 && count(L"settings af/fn 68/90 shown af/fn 68/90 unit 0 flags 7") == 1);
    assert(count(L"raw af 0 as 33 fn 506 range 750") == 1);

    // Once a second only; a new reading makes one new line, the same reading none.
    clock_ms = 5500; assert(!car::beat()); assert(make_calls == 1);
    clock_ms = 6001; fake.settingsFuel = 55; fake.settingsNow = 44; assert(car::beat());
    assert(car::s.avgFuel == 55 && car::s.nowFuel == 44 && make_calls == 2 && count(L"settings af/fn 55/44") == 1);
    const size_t was = logs.size();
    clock_ms = 7002; assert(car::beat()); assert(make_calls == 3 && logs.size() == was);

    // Other fuel units the car shows: tenths of L/100km become tenths of that unit, rounded.
    fake.settingsFuel = 68; fake.settingsNow = 90;
    given.unit[0] = 1; clock_ms = 8003; assert(car::beat());
    assert(car::s.fuelUnit == 1 && car::s.avgFuel == 147 && car::s.fuelTenths);    // 14.7 km/L
    assert(car::s.nowFuel == 111 && car::s.nowTenths);                               // 11.1 km/L
    given.unit[0] = 2; clock_ms = 9004; assert(car::beat());
    assert(car::s.fuelUnit == 2 && car::s.avgFuel == 415);                          // 41.5 mpg
    assert(car::s.nowFuel == 314);                                                   // 31.4 mpg
    given.unit[0] = 3; clock_ms = 10005; assert(car::beat());
    assert(car::s.fuelUnit == 3 && car::s.avgFuel == 346);                          // 34.6 mpg (US)
    assert(car::s.nowFuel == 261);
    fake.settingsFuel = 7; given.unit[0] = 0; clock_ms = 11006; assert(car::beat());
    assert(car::s.avgFuel == 7 && car::s.fuelTenths);                                // 0.7 L/100km, not 7
    fake.settingsFuel = 999; given.unit[0] = 1; clock_ms = 12007; assert(car::beat());
    assert(car::s.fuelUnit == 1 && car::s.avgFuel == 10 && car::s.fuelTenths);      // 1.0 km/L
    // No present fuel reading: the average still shows, the present one is a dash, not the old CarSignal field.
    fake.settingsNow = 0; given.unit[0] = 0; clock_ms += 1001; assert(car::beat());
    assert(car::s.avgFuel == 999 && car::s.nowFuel == 0 && !car::s.nowTenths);

    // Out of range from AppSettingLib: the trip computer's own average fuel, as before (no tenths flag).
    for (int bad : {0, -3, 1000}) {
        fake.settingsFuel = bad; given.unit[0] = 0; given.value[0] = 70; clock_ms += 1001; assert(car::beat());
        assert(car::s.settingsFuel == 0 && car::s.avgFuel == 70 && car::s.fuelUnit == 0);
        assert(!car::s.fuelTenths && !car::s.fuelSettings);
        assert(car::s.nowFuel == 0 && !car::s.nowTenths);
    }
    // Missing function: no call is made, the trip computer still shows what it has.
    void (*keep_drop)(void *) = car::s.fuelDrop; car::s.fuelDrop = 0;
    given.value[0] = 0; given.unit[0] = 0; clock_ms += 1001; assert(car::beat());
    assert(car::s.avgFuel == 0 && !car::s.fuelTenths && !car::s.fuelSettings);
    assert(car::s.nowFuel == 0 && !car::s.nowTenths);
    car::s.fuelDrop = keep_drop;

    // The normal sample is 14 bytes: ten parts and four tyres.
    assert(car::record() && written.size() == car::Parts);
    fail_disk = 1; assert(!car::record()); fail_disk = 0;

    // The light signal is available from GetInfo even without the extra car status fields.
    car::s={}; fake.noExtension=true; given.light=2;
    clock_ms+=1001; car::beat(); assert(!car::s.has && car::s.info.light==2 && init_calls==2);
    given.light=1; clock_ms+=1001; car::beat(); assert(car::s.info.light==1 && init_calls==2);
    // No QtVictoriaIF: no vehicle readings, and AppSettingLib is not asked.
    car::s={}; fake.qt = false;
    const int made = make_calls;
    car::begin(); clock_ms += 1001; assert(!car::beat() && make_calls == made && !car::s.has);
    puts("OK");
}
