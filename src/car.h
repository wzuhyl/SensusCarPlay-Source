#pragma once
// What the car says about itself: doors, boot, windows, roof, tyres and the trip computer, read from
// QtVictoriaIF.dll (QVICIFCarSignal) that every app on the unit may use. The API names, the structure
// layout and the idea of a "normal" sample for the door/window/tyre codes are taken from car.c of Lysview
// (GPL-3.0); this file is written anew. There is no odometer and no oil level in what the car offers.
namespace car {
// units: fuel, speed, distance; values: average fuel, average speed, fuel now, distance to empty
typedef struct { int light; char night; unsigned char tyre[4]; int unit[3], value[4]; } Info;
// part[0..4]: four doors and the boot; part[5..9]: four windows and the roof
typedef struct { unsigned char part[10], climate[2], air, spare; } More;
enum { Parts = 14, FuelRoom = 1024 };
static_assert(sizeof(Info) == 0x28 && __builtin_offsetof(Info, unit) == 0xC && sizeof(More) == 0xE, "car signal layout");
// The trip computer's average fuel in CarSignal is zero on some units. AppSettingLib.dll
// (APS_UserDataSetting) answers the average and the present fuel use as tenths of a litre
// per 100 km; the idea is from hex's sensus-glance (host/sources.c, MIT). The trip
// computer's average speed is whole km/h or mph as its unit says; the car gives no present
// road speed, and on some units its average speed moves between readings no trip computer
// would show (1.0.21 reports 4 and 200+ km/h). It stays in the log only, never on the card.
static struct {
    bool tried, has;
    void *(*instance)(void);
    void (*init)(void *);
    void *(*get)(void *, void *);
    void *(*getMore)(void *, void *);
    void *(*fuelMake)(void *);
    int (*fuelAvg)(void *);
    int (*fuelNow)(void *);
    unsigned char (*nightMode)(void *);
    void (*fuelDrop)(void *);
    Info info;
    More more;
    int settingsFuel, settingsNow;      // 0.1 L/100km from AppSettingLib, 0 when it has none
    int avgFuel, nowFuel, fuelUnit;     // what the card shows: tenths when fuelTenths / nowTenths
    bool fuelTenths, fuelSettings;      // fuelSettings: AppSettingLib answered, else CarSignal
    bool nowTenths;                     // present fuel use is from AppSettingLib as well
    int night;                          // -1 unknown, 0 关灯（白天）, 1 开灯（夜间），供“自适应”主题使用
    unsigned char normal[Parts];
    bool known;                         // a sample when everything was shut and right is kept on disk
    bool any;                           // a door, window, roof or tyre says something other than zero
    int openMask, tyreMask;             // those that differ from the normal sample
    unsigned readAt;
} s;

static wchar_t *file()
{
    static wchar_t path[320];
    wsprintfW(path, L"%scar-normal", g_base);
    return path;
}

static void begin()
{
    if (s.tried) return;
    s.tried = true;
    HANDLE lib = LoadLibraryW(L"QtVictoriaIF.dll");
    if (lib) {
        s.init = (void (*)(void *))GetProcAddressW(lib, L"?Initialize@QVICIFCarSignal@@QAAXXZ");
        s.instance = (void *(*)(void))GetProcAddressW(lib, L"?GetInstance@QVICIFCarSignal@@SAPAV1@XZ");
        s.get = (void *(*)(void *, void *))GetProcAddressW(lib, L"?GetInfo@QVICIFCarSignal@@QBA?AUQVICIF_CarSignal_Info@@XZ");
        s.getMore = (void *(*)(void *, void *))GetProcAddressW(lib, L"?GetInfoExtension@QVICIFCarSignal@@QBA?AUQVICIF_CarSignal_Info_Extension@@XZ");
        if (s.instance && s.init && s.instance()) s.init(s.instance());
        s.has = s.instance && s.get && s.getMore;
    }
    HANDLE as = LoadLibraryW(L"AppSettingLib.dll");
    if (as) {
        s.fuelMake = (void *(*)(void *))GetProcAddressW(as, L"??0APS_UserDataSetting@@QAA@XZ");
        s.fuelAvg = (int (*)(void *))GetProcAddressW(as, L"?GetAvgFuelConsumption@APS_UserDataSetting@@QAAHXZ");
        s.fuelNow = (int (*)(void *))GetProcAddressW(as, L"?GetCurrentFuelConsumption@APS_UserDataSetting@@QAAHXZ");
        s.nightMode = (unsigned char (*)(void *))GetProcAddressW(as, L"?GetNightMode@APS_UserDataSetting@@QAAEXZ");
        s.fuelDrop = (void (*)(void *))GetProcAddressW(as, L"??1APS_UserDataSetting@@UAA@XZ");
    }
    s.night = -1;
    HANDLE f = CreateFileW(file(), GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    if (f != INVALID_HANDLE_VALUE) {
        DWORD got = 0;
        s.known = ReadFile(f, s.normal, Parts, &got, 0) && got == Parts;
        CloseHandle(f);
    }
    ihu_log(L"[car] car signals: %s, %s", s.has ? L"read" : L"not available", s.known ? L"normal state kept" : L"no normal state yet");
}

// AppSettingLib says litres per 100 km in tenths, whatever fuel unit the car shows.
static void readFuel()
{
    s.settingsFuel = s.settingsNow = 0;
    if (!s.fuelMake || !s.fuelAvg || !s.fuelDrop) return;
    alignas(8) static unsigned char room[FuelRoom];
    memset(room, 0, sizeof room);
    s.fuelMake(room);
    const int now = s.fuelNow ? s.fuelNow(room) : 0;
    const int avg = s.fuelAvg(room);
    s.fuelDrop(room);
    memset(room, 0, sizeof room);
    // The same bounds as sensus-glance: 0 and 1000+ are no reading, not a value.
    s.settingsNow = now > 0 && now < 1000 ? now : 0;
    s.settingsFuel = avg > 0 && avg < 1000 ? avg : 0;
}

// 车灯/夜间状态：AppSettingLib 的 APS_UserDataSetting::GetNightMode，与 CarPlay 的自适应逻辑一致
//（开灯返回 1，关灯返回 0）；Lysview 的 auto/src/car.c 也这样读。
static void readNight()
{
    s.night = -1;
    if (!s.fuelMake || !s.fuelDrop || !s.nightMode) return;
    alignas(8) static unsigned char room[FuelRoom];
    memset(room, 0, sizeof room);
    s.fuelMake(room);
    s.night = (s.nightMode(room) & 0xFF) == 1 ? 1 : 0;
    s.fuelDrop(room);
    memset(room, 0, sizeof room);
}

// Tenths of the unit the car shows, from tenths of L/100km.
static int fuelTenths(int n, int unit)
{
    switch (unit) {
        case 1: return (10000 + n / 2) / n;                 // km/L
        case 2: return (282481 + 5 * n) / (10 * n);         // mpg
        case 3: return (235215 + 5 * n) / (10 * n);         // mpg (US)
        default: return n;                                  // L/100km
    }
}

// One line when the raw readings change; this is what a view.log needs to tell a wrong unit from a wrong source.
static void report()
{
    const int now[13] = { s.info.unit[0], s.info.unit[1], s.info.unit[2], s.info.value[0], s.info.value[1],
                          s.info.value[2], s.info.value[3], s.settingsFuel, s.settingsNow, s.avgFuel, s.nowFuel,
                          s.fuelUnit, (s.fuelTenths ? 1 : 0) | (s.fuelSettings ? 2 : 0) | (s.nowTenths ? 4 : 0) };
    static int was[13]; static bool told;
    if (told) {
        bool same = true;
        for (int k = 0; k < 13; k++) if (now[k] != was[k]) same = false;
        if (same) return;
    }
    told = true;
    memcpy(was, now, sizeof was);
    ihu_log(L"[car] units %d/%d/%d raw af %d as %d fn %d range %d settings af/fn %d/%d shown af/fn %d/%d unit %d flags %d",
            now[0], now[1], now[2], now[3], now[4], now[5], now[6], now[7], now[8], now[9], now[10], now[11], now[12]);
}

// Once a second. True when the car was read now.
static bool beat()
{
    const unsigned t = GetTickCount();
    if (s.tried && t - s.readAt < 1000) return false;
    s.readAt = t | 1;
    if (!s.tried) begin();
    const int wasNight = s.night;
    readNight();
    const bool nightMoved = s.night != wasNight;
    if (nightMoved) ihu_log(L"[car] headlights %s (night mode %d)", s.night == 1 ? L"on" : L"off", s.night);
    // CarSignal supplies the live day/night mode even on a car without GetInfoExtension.
    // Share this reading between the car status and CarPlay theme instead of initializing the singleton twice.
    void *current=s.instance ? s.instance() : 0;
    s.info.light=0;
    if(current && s.get) { memset(&s.info,0,sizeof s.info); s.get(current,&s.info); }
    if (!s.has || !current) return nightMoved;
    memset(&s.more, 0, sizeof s.more);
    s.getMore(current, &s.more);
    readFuel();
    if (s.settingsFuel) {
        const int unit = s.info.unit[0];
        s.fuelUnit = unit >= 0 && unit < 4 ? unit : 0;
        s.avgFuel = fuelTenths(s.settingsFuel, s.fuelUnit);
        s.fuelTenths = s.fuelSettings = true;
        s.nowFuel = s.settingsNow ? fuelTenths(s.settingsNow, s.fuelUnit) : 0;
        s.nowTenths = s.settingsNow != 0;
    } else {                                                // as before: the trip computer's own field and unit
        s.fuelUnit = s.info.unit[0];
        s.avgFuel = s.info.value[0];
        s.fuelTenths = s.fuelSettings = false;
        s.nowFuel = 0;
        s.nowTenths = false;
    }
    report();
    unsigned char now[Parts];
    memcpy(now, s.more.part, 10); memcpy(now + 10, s.info.tyre, 4);
    s.any = false;
    for (int k = 0; k < Parts; k++) if (now[k]) s.any = true;
    s.openMask = s.tyreMask = 0;
    if (s.known) {
        for (int k = 0; k < 10; k++) if (now[k] != s.normal[k]) s.openMask |= 1 << k;
        for (int k = 0; k < 4; k++) if (now[10 + k] != s.normal[10 + k]) s.tyreMask |= 1 << k;
    }
    return true;
}

// Everything is shut and right at this moment: keep it as the sample to compare with.
static bool record()
{
    unsigned char now[Parts];
    memcpy(now, s.more.part, 10); memcpy(now + 10, s.info.tyre, 4);
    HANDLE f = CreateFileW(file(), GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD put = 0;
    const bool ok = WriteFile(f, now, Parts, &put, 0) && put == Parts;
    FlushFileBuffers(f); CloseHandle(f);
    if (ok) { memcpy(s.normal, now, Parts); s.known = true; }
    return ok;
}
}
