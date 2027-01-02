#pragma once
#include "appid.h"
#include "worker.h"
/* Android Open Accessory probe for the IHU.
 *
 * Tries whether the unit's own USB driver (aoap.dll, device "AOA1:") can switch
 * an Android phone into accessory mode, and logs what the phone sends afterwards.
 * Passive read only: no Android Auto / CarLife handshake is sent.
 *
 * Writes data\aoaprobe.txt (carried to the USB stick by "保存日志到 U 盘") and
 * logs the same lines to view.log. The device names, ioctls and the way the
 * phone is put on the driver's list follow the SensusAndroidAutoPlus project by
 * aaayd (GPL-3.0), src/usb.c; the driver itself is the car's own aoap.dll. */
#include "carlife.h"
namespace aoaprobe {
enum { Idle, Running, Done, Failed };
enum {
  REGISTER=0x80002000, RESULT=0x80002008, REGISTERED_COUNT=0x80002010, REGISTERED=0x80002014,
  WRITE_TIMEOUT=0x80002018, READ_TIMEOUT=0x8000201C, READ_RETURN=0x80002020, CONNECTED=0x80002024,
  SOCKET_IOCTL=0x00222004, RESET_PORT=0x00222008, DEVICE_INFO=0x0022200C, INFO_SIZE=0x352
};
struct aoadev {
  DWORD type; WORD flags, vendor, product, language;
  wchar_t maker[128], name[128], serial[128];
};
struct found { int there, at; WORD vendor, product; wchar_t serial[128]; };

static volatile unsigned state = Idle;   // Idle / Running / Done / Failed
static volatile unsigned stage;          // 0 wait phone 1 found 2 switching 3 accessory 4 reading 5 finishing
static volatile unsigned mode;           // 0 passive probe, 1 CarLife 4.1 session
static wchar_t logPath[330];
static HANDLE aoa = INVALID_HANDLE_VALUE;
static HANDLE evt[3] = {0,0,0};
static HANDLE eventThread;
static unsigned listenStop;
static volatile int answer = -1;
static volatile unsigned attaches, datas;
static aoadev g_phone;

static __attribute__((noinline)) void record(const wchar_t *s) {
  ihu_log(L"%s", s);
  if(!logPath[0]) return;
  // 1.0.17: 0x00000004u (FILE_APPEND_DATA) is not a valid access for WinCE CreateFileW: the
  // file opened in start() stayed empty. Open for writing and append by hand.
  HANDLE f = CreateFileW(logPath, GENERIC_WRITE, FILE_SHARE_READ|FILE_SHARE_WRITE, 0, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
  if(f == INVALID_HANDLE_VALUE) { ihu_log(L"[aoa] cannot open log for writing: %u", GetLastError()); return; }
  char b[1800];
  int n = 0;
  for(const wchar_t *p = s; *p && n < (int)sizeof b - 3; ++p) {
    unsigned c = (unsigned)*p;
    b[n++] = (char)(c < 0x80 ? c : '?');
  }
  b[n++] = '\r'; b[n++] = '\n';
  DWORD w = 0;
  SetFilePointer(f, 0, 0, 2);                          // FILE_END
  if(!WriteFile(f, b, (DWORD)n, &w, 0) || w != (DWORD)n) ihu_log(L"[aoa] cannot write log: %u", GetLastError());
  FlushFileBuffers(f);
  CloseHandle(f);
}
// Keep formatting in a separate, bounded frame. The probe and event worker
// may both log, so the scratch area belongs to the current call.
template<class... Args> static __attribute__((noinline)) void log(const wchar_t *format,Args... args) {
  wchar_t line[1000];
  wsprintfW(line,format,args...);
  record(line);
}
#define AOA(...) aoaprobe::log(__VA_ARGS__)

static void hexdump(const unsigned char *p, unsigned n) {
  static const wchar_t d[] = L"0123456789abcdef";
  for(unsigned off = 0; off < n; off += 16) {
    wchar_t line[110]; int o = 0;
    for(unsigned k = 0; k < 16 && off + k < n; k++) {
      unsigned char c = p[off + k];
      line[o++] = d[c >> 4]; line[o++] = d[c & 15]; line[o++] = L' ';
    }
    line[o] = 0;
    AOA(L"[aoa]   +%u: %s", off, line);
  }
}

/* ---- CarLife 4.1 active session (mode 1) ---------------------------------- */
static carlife::Session cl;
static carlife::Assembler clAs;
static unsigned clStart, clTxCmd, clRxCmd, clVideo, clAudio, clBytesIn;
static volatile int clReadStop, clReadErrs;
static HANDLE clReaderThread;

static void clLog(void *, const char *line) {
  wchar_t w[260]; unsigned i = 0;
  for(; line && line[i] && i < 250; i++) w[i] = (wchar_t)(unsigned char)line[i];
  w[i] = 0;
  AOA(L"[cl] %s", w);
}
static int connected();
static void clSend(void *, unsigned port, unsigned type, const carlife::u8 *body, carlife::u32 len) {
  if(aoa == INVALID_HANDLE_VALUE) return;
  static carlife::u8 frame[16384 + 32];
  if(len > 16000) { AOA(L"[cl] tx too large port=%u type=0x%x len=%u", port, type, len); cl.fail("tx frame too large"); return; }
  carlife::u32 n = carlife::packInner(port, type, body, len, frame + 8, sizeof frame - 8);
  if(!n) { AOA(L"[cl] packInner failed port=%u type=0x%x len=%u", port, type, len); cl.fail("packInner failed"); return; }
  carlife::packOuter(carlife::channelOf(port), n, frame);
  /* The verified CarLife phone path sends the 8-byte outer header and the
     inner message as two separate Bulk OUT transfers (fython/wheelplay,
     docs/CARLIFE_USB.md reports a combined write got no answer). Keep them
     apart. Right after the switch the phone may not be listening yet, so a
     write can time out (3 s) and the same bytes have to be offered again:
     give the handshake ~20 s, later messages ~4 s (the same rule AA+ uses). */
  const carlife::u8 *part[2] = { frame, frame + 8 };
  carlife::u32 size[2] = { 8, n };
  DWORD t0 = GetTickCount(); int retries = 0; bool ok = true;
  for(int k = 0; k < 2 && ok; k++) {
    carlife::u32 off = 0;
    while(off < size[k] && !cl.failed) {
      carlife::u32 piece = size[k] - off; if(piece > 16384) piece = 16384;
      DWORD w = 0; SetLastError(0);
      BOOL r = WriteFile(aoa, part[k] + off, piece, &w, 0);
      DWORD e = GetLastError();
      if(r && w == piece) { off += piece; continue; }
      if(w > 0 && w < piece) { off += w; continue; }
      retries++;
      DWORD el = (DWORD)(GetTickCount() - t0);
      if(retries <= 5 || (retries % 20) == 0)
        AOA(L"[cl] write %s port=%u type=0x%x %u/%u failed ok=%d wrote=%u err=%u after %u ms", k ? L"body" : L"header", port, type, off, size[k], r ? 1 : 0, (unsigned)w, e, el);
      if(!connected()) { ok = false; break; }
      if(el > (!cl.matched ? 20000u : 4000u)) { ok = false; break; }
      Sleep(50);
    }
    ok = ok && off == size[k] && !cl.failed;
  }
  clTxCmd++;
  if(clTxCmd < 400) AOA(L"[cl] tx port=%u type=0x%x len=%u ok=%d", port, type, len, ok ? 1 : 0);
  if(ok && retries) AOA(L"[cl] write recovered after %d retries (%u ms)", retries, (unsigned)(GetTickCount() - t0));
  if(!ok && !cl.failed) cl.fail("AOA write failed");
}
static void clOnFrame(void *, unsigned port, unsigned type, carlife::u32, const carlife::u8 *body, carlife::u32 blen) {
  unsigned long now = (unsigned long)(GetTickCount() - clStart);
  if(port == carlife::PORT_CMD) {
    clRxCmd++;
    if(clRxCmd < 400) AOA(L"[cl] rx cmd type=0x%x len=%u", type, blen);
    cl.onCommand(type, body, blen, now);
  } else if(port == carlife::PORT_VIDEO) {
    clVideo++;
    if(clVideo == 1 || (clVideo % 300) == 0) AOA(L"[cl] video frame #%u type=0x%x len=%u", clVideo, type, blen);
  } else if(port == carlife::PORT_MEDIA || port == carlife::PORT_TTS) {
    clAudio++;
    if(clAudio == 1 || (clAudio % 200) == 0) AOA(L"[cl] audio frame #%u port=%u type=0x%x len=%u", clAudio, port, type, blen);
  }
}
/* The verified AA+ / CarLife flow keeps a ReadFile pending while a write is in
   flight; this thread also feeds and advances the protocol state machine, so
   a write's 3 s timeout cannot starve incoming frames of the handshake. */
static DWORD __stdcall clReader(void *) {
  static unsigned char rb[16384];
  while(!__atomic_load_n(&clReadStop,__ATOMIC_ACQUIRE)) {
    DWORD got = 0; SetLastError(0);
    BOOL ok = ReadFile(aoa, rb, sizeof rb, &got, 0);
    DWORD e = GetLastError();
    if(ok && got > 0) { clBytesIn += got; clAs.feed(rb, got, &clOnFrame, 0); }
    else {
      if(e && clReadErrs < 5) { clReadErrs++; AOA(L"[cl] ReadFile err=%u", e); }
      if(!connected()) break;
      Sleep(5);
    }
    cl.tick((unsigned long)(GetTickCount() - clStart));
  }
  return 0;
}

static int aoa_ctl(DWORD code, void *in, unsigned inSize, void *out, unsigned outSize, DWORD *gotOut = 0) {
  DWORD got = 0;
  SetLastError(0);
  BOOL ok = DeviceIoControl(aoa, code, in, (DWORD)inSize, out, (DWORD)outSize, &got, 0);
  if(gotOut) *gotOut = got;
  return ok ? 1 : 0;
}

static int open_aoa() {
  if(aoa != INVALID_HANDLE_VALUE) return 1;
  SetLastError(0);
  aoa = CreateFileW(L"AOA1:", GENERIC_READ|GENERIC_WRITE, FILE_SHARE_READ|FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0);
  if(aoa == INVALID_HANDLE_VALUE) {
    AOA(L"[aoa] CreateFile(AOA1:) failed, err=%u: no aoap.dll / the unit's USB driver is not there?", GetLastError());
    return 0;
  }
  AOA(L"[aoa] CreateFile(AOA1:) ok");
  return 1;
}

static int connected() {
  DWORD v = 0, got = 0;
  if(aoa == INVALID_HANDLE_VALUE) return 0;
  if(!aoa_ctl(CONNECTED, 0, 0, &v, 4, &got)) return 0;
  return v == 1;
}

static int listedNow() {
  WORD n[4] = {0,0,0,0};
  if(aoa == INVALID_HANDLE_VALUE) return -1;
  return aoa_ctl(REGISTERED_COUNT, 0, 0, n, 8, 0) ? (int)n[0] : -1;
}

static int regList(aoadev *list, int most) {
  DWORD all = 0x400, got = 0;
  if(aoa == INVALID_HANDLE_VALUE) return 0;
  memset(list, 0, (size_t)most * sizeof(aoadev));
  if(!aoa_ctl(REGISTERED, &all, 4, list, (unsigned)most * (unsigned)sizeof(aoadev), &got)) {
    AOA(L"[aoa] REGISTERED failed, err=%u", GetLastError());
    return 0;
  }
  int k = (int)(got / sizeof(aoadev));
  if(k > most) k = most;
  for(int i = 0; i < k; i++)
    AOA(L"[aoa] driver list[%d]: type=%x flags=%x vendor=%04x product=%04x", i, list[i].type, list[i].flags, list[i].vendor, list[i].product);
  return k;
}

/* the names of all devices on the unit: for the log, to see whether AOA1: exists at all */
static void listDevices() {
  typedef struct { DWORD size; HANDLE device, parent; wchar_t name[6], key[260], full[260], bus[260]; } DevInfo;
  static DevInfo d;
  HANDLE lib = LoadLibraryW(L"coredll.dll");
  if(!lib) { AOA(L"[aoa] LoadLibrary(coredll.dll) failed"); return; }
  typedef HANDLE (*FirstFn)(int, const wchar_t*, DevInfo*);
  typedef int (*NextFn)(HANDLE, DevInfo*);
  typedef int (*EndFn)(HANDLE);
  FirstFn first = (FirstFn)GetProcAddressW(lib, L"FindFirstDevice");
  NextFn next = (NextFn)GetProcAddressW(lib, L"FindNextDevice");
  EndFn end = (EndFn)GetProcAddressW(lib, L"FindClose");
  if(!first || !next || !end) { AOA(L"[aoa] no FindFirstDevice in coredll"); return; }
  memset(&d, 0, sizeof d); d.size = sizeof d;
  HANDLE h = first(0, L"*", &d);
  if(h == INVALID_HANDLE_VALUE) { AOA(L"[aoa] FindFirstDevice failed, err=%u", GetLastError()); return; }
  wchar_t line[800]; int o = 0, n = 0;
  line[0] = 0;
  do {
    n++;
    for(int k = 0; k < 5 && d.name[k] && o < 680; k++) line[o++] = d.name[k];
    if(o < 690) { line[o++] = L' '; line[o] = 0; }
    memset(&d, 0, sizeof d); d.size = sizeof d;
  } while(n < 300 && next(h, &d));
  end(h);
  AOA(L"[aoa] devices on the unit (%d): %s", n, line);
}

static HANDLE openDummy(int i) {
  wchar_t name[8];
  name[0] = L'D'; name[1] = L'U'; name[2] = L'M'; name[3] = (wchar_t)(L'0' + i); name[4] = L':'; name[5] = 0;
  return CreateFileW(name, GENERIC_READ|GENERIC_WRITE, FILE_SHARE_READ|FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0);
}

/* Looks for a device that may be a phone on DUM0:-DUM9: (the unit's generic device
 * driver). Logs each DUM only when it appears or its vendor/product changes. */
static void look(found *p) {
  static unsigned char info[INFO_SIZE + 8];
  static WORD lv[10], lp[10];
  static unsigned char seen[10] = {0,0,0,0,0,0,0,0,0,0};
  memset(p, 0, sizeof *p);
  int best = -1;
  for(int i = 0; i < 10; i++) {
    HANDLE h = openDummy(i);
    if(h == INVALID_HANDLE_VALUE) {
      if(seen[i]) { seen[i] = 0; AOA(L"[aoa] DUM%u: gone", i); }
      continue;
    }
    DWORD got = 0;
    memset(info, 0, sizeof info);
    SetLastError(0);
    int ok = DeviceIoControl(h, DEVICE_INFO, 0, 0, info, INFO_SIZE, &got, 0) ? 1 : 0;
    DWORD e = GetLastError();
    wchar_t sock[33];
    memset(sock, 0, sizeof sock);
    DeviceIoControl(h, SOCKET_IOCTL, 0, 0, sock, 0x40, &got, 0);
    CloseHandle(h);
    WORD vendor = 0, product = 0;
    memcpy(&vendor, info + 0x42, 2);
    memcpy(&product, info + 0x44, 2);
    int hasSerial = info[0x252] || info[0x253];
    if(!ok) {
      if(seen[i]) { seen[i] = 0; AOA(L"[aoa] DUM%u: no information, err=%u", i, e); }
      continue;
    }
    if(!seen[i] || lv[i] != vendor || lp[i] != product) {
      seen[i] = 1; lv[i] = vendor; lp[i] = product;
      AOA(L"[aoa] DUM%u: vendor=%04x product=%04x class=%02x interfaces=%u lang=%04x serial=%s socket=%s",
          i, vendor, product, info[0x48], (unsigned)info[0x4C], (unsigned)(info[0x50] | (info[0x51] << 8)),
          hasSerial ? L"yes" : L"none", sock[0] ? sock : L"(empty)");
    }
    if(!vendor || vendor == 0x0424 || vendor == 0x1E3A) continue;   // no vendor, or the unit's own hubs
    wchar_t number[128];
    memcpy(number, info + 0x252, 254);
    number[127] = 0;
    int good = !hasSerial ? 0 : 2;
    if(good <= best) continue;
    best = good;
    p->there = 1; p->at = i; p->vendor = vendor; p->product = product;
    memcpy(p->serial, number, sizeof number);
  }
}

static int resetPort(int at) {
  DWORD one = 1, got = 0;
  HANDLE h = openDummy(at);
  if(h == INVALID_HANDLE_VALUE) return 0;
  SetLastError(0);
  int ok = DeviceIoControl(h, RESET_PORT, &one, 4, 0, 0, &got, 0) ? 1 : 0;
  DWORD e = GetLastError();
  CloseHandle(h);
  SetLastError(e);
  return ok;
}

static DWORD __stdcall listen(void *) {
  while(!__atomic_load_n(&listenStop,__ATOMIC_ACQUIRE)) {
    DWORD k = WaitForMultipleObjects(3, evt, 0, 500);
    if(__atomic_load_n(&listenStop,__ATOMIC_ACQUIRE)) break;
    if(k == 0) { attaches++; AOA(L"[aoa] driver event: device attach (#%u)", attaches); }
    else if(k == 1) { datas++; AOA(L"[aoa] driver event: data received (#%u)", datas); }
    else if(k == 2) {
      aoadev r; DWORD got = 0;
      memset(&r, 0, sizeof r);
      if(aoa == INVALID_HANDLE_VALUE || !aoa_ctl(RESULT, 0, 0, &r, sizeof r, &got)) {
        AOA(L"[aoa] driver event: command complete, RESULT failed err=%u", GetLastError());
      } else {
        answer = (int)r.type;
        AOA(L"[aoa] driver event: command complete, answer=%d (0 is good), vendor=%04x product=%04x", r.type, r.vendor, r.product);
      }
    }
  }
  return 0;
}

static void startListen() {
  __atomic_store_n(&listenStop,0u,__ATOMIC_RELEASE);
  evt[0] = CreateEventW(0, 0, 0, L"AOA_DEVICEATTACH_EVENT"); DWORD e0 = GetLastError();
  evt[1] = CreateEventW(0, 0, 0, L"AOA_DATA_RECV_EVENT"); DWORD e1 = GetLastError();
  evt[2] = CreateEventW(0, 0, 0, L"AOA_AOAPCMD_COMPLETE_EVENT"); DWORD e2 = GetLastError();
  AOA(L"[aoa] driver events: attach=%s data=%s complete=%s (errors %u %u %u)", evt[0] ? L"ok" : L"NO", evt[1] ? L"ok" : L"NO", evt[2] ? L"ok" : L"NO", e0, e1, e2);
  if(!evt[0] || !evt[1] || !evt[2]) {
    for(int i = 0; i < 3; i++) if(evt[i]) { CloseHandle(evt[i]); evt[i] = 0; }
    return;
  }
  eventThread = CreateThread(0, 0, listen, 0, 0, 0);
  if(!eventThread) {
    AOA(L"[aoa] event listener did not start, err=%u",GetLastError());
    for(auto &e:evt) { CloseHandle(e); e=0; }
  }
}

static int awaitAccessory(DWORD ms, const found *p) {
  DWORD start = GetTickCount(), looked = 0;
  int againListed = 0;
  for(;;) {
    DWORD t = GetTickCount() - start;
    if(t >= ms) break;
    if(connected()) {
      AOA(L"[aoa] the phone is an accessory now, after %u ms (re-registered %d times)", t, againListed);
      return 1;
    }
    if(listedNow() == 0 && !againListed) {
      againListed = 1;
      int ok = aoa_ctl(REGISTER, &g_phone, sizeof g_phone, 0, 0, 0);
      AOA(L"[aoa] driver list was emptied after %u ms: phone put on it again ok=%d err=%u", t, ok, ok ? 0 : GetLastError());
    }
    if(t - looked >= 250) {
      looked = t;
      found q;
      look(&q);
      if(q.there && (q.vendor != p->vendor || q.product != p->product))
        AOA(L"[aoa] the device on DUM%u is now vendor=%04x product=%04x", q.at, q.vendor, q.product);
    }
    Sleep(t < 5000 ? 5 : 50);
  }
  AOA(L"[aoa] not an accessory after %u ms; the driver's answer is %d", ms, answer);
  return 0;
}

static unsigned probe() {
  stage = 0;
    AOA(L"[aoa] ==== probe start (" APP_NAME_W L" 1.0.34-vocarplay-beta2) ====");
  open_aoa();
  listDevices();
  if(aoa == INVALID_HANDLE_VALUE) {
    AOA(L"[aoa] RESULT: FAILED: AOA1: cannot be opened: the unit's AOA driver is missing or refused");
    return Failed;
  }
  startListen();
  {
    int n = listedNow();
    AOA(L"[aoa] at start: CONNECTED=%d, driver list has %d phone(s)", connected(), n);
    static aoadev list[20];                             // one probe owns this 15 KiB driver buffer
    regList(list, 20);
  }

  /* wait up to 60 s for a phone to show up as a generic device (or as an accessory) */
  found p;
  memset(&p, 0, sizeof p);
  DWORD waitStart = GetTickCount();
  int announced = 0;
  for(;;) {
    look(&p);
    if(p.there || connected()) break;
    DWORD w = GetTickCount() - waitStart;
    if(w >= 60000) break;
    if(w >= 8000 && !announced) {
      announced = 1;
      AOA(L"[aoa] no phone in DUM0:-DUM9: after 8 s (still waiting up to 60 s: plug the Android phone into the unit's USB socket)");
    }
    Sleep(400);
  }
  if(!p.there && !connected()) {
    AOA(L"[aoa] RESULT: FAILED: no phone found within 60 s (plug the Android phone into the unit's USB socket)");
    return Failed;
  }

  if(!connected()) {
    stage = 1;
    AOA(L"[aoa] phone on DUM%u: vendor=%04x product=%04x serial=%s", p.at, p.vendor, p.product, p.serial[0] ? p.serial : L"(none)");
    if(!p.serial[0]) AOA(L"[aoa] NOTE: this device has no serial number; the unit's driver may not switch it");
    if(p.vendor == 0x05AC) AOA(L"[aoa] NOTE: this is an Apple device (vendor 05ac), not an Android phone");
    memset(&g_phone, 0, sizeof g_phone);
    g_phone.type = 0x100; g_phone.flags = 0x11; g_phone.vendor = p.vendor; g_phone.language = 0x409;
    /* AOA identity the CarLife apps match: manufacturer "Baidu", model
       "CarLife" (and the driver's version "1.0.0"). Android Auto accepted
       empty fields, CarLife/CarWith does not register the accessory entry
       without them. */
    wsprintfW(g_phone.maker, L"Baidu");
    wsprintfW(g_phone.name, L"CarLife");
    memcpy(g_phone.serial, p.serial, sizeof g_phone.serial);
    AOA(L"[aoa] accessory identity: maker=%s name=%s serial=%s", g_phone.maker, g_phone.name, g_phone.serial);
    stage = 2;
    int ok = aoa_ctl(REGISTER, &g_phone, sizeof g_phone, 0, 0, 0);
    AOA(L"[aoa] REGISTER(phone as generic accessory) ok=%d err=%u (driver list %d)", ok, ok ? 0 : GetLastError(), listedNow());
    if(ok && !connected()) {
      int r = resetPort(p.at);
      AOA(L"[aoa] RESET_PORT DUM%u ok=%d err=%u", p.at, r, r ? 0 : GetLastError());
    }
    if(ok && awaitAccessory(9000, &p)) stage = 3;
    else if(!connected()) {
      AOA(L"[aoa] first switch attempt failed; trying once more");
      found q;
      look(&q);
      if(q.there) {
        int ok2 = aoa_ctl(REGISTER, &g_phone, sizeof g_phone, 0, 0, 0);
        AOA(L"[aoa] REGISTER again ok=%d err=%u", ok2, ok2 ? 0 : GetLastError());
        if(ok2) {
          int r2 = resetPort(q.at);
          AOA(L"[aoa] RESET_PORT again DUM%u ok=%d err=%u", q.at, r2, r2 ? 0 : GetLastError());
          if(awaitAccessory(9000, &q)) stage = 3;
        }
      } else AOA(L"[aoa] the phone is no longer on DUM%u:, cannot try again", p.at);
    }
  } else {
    stage = 3;
    AOA(L"[aoa] a phone is already an accessory before we did anything (CONNECTED=1)");
  }

  if(!connected()) {
    AOA(L"[aoa] RESULT: FAILED: the phone did NOT become an accessory (CONNECTED=%d, driver answer=%d). answer=-1: the driver did not ask the phone to switch; check that this is the USB socket the car's Android Auto uses and that the phone/ROM is supported.", connected(), answer);
    return Failed;
  }

  stage = 4;
  {
    DWORD ms = 100, one = 1, wms = 3000;
    aoa_ctl(READ_TIMEOUT, &ms, 4, 0, 0, 0);
    aoa_ctl(READ_RETURN, &one, 4, 0, 0, 0);
    aoa_ctl(WRITE_TIMEOUT, &wms, 4, 0, 0, 0);
  }
  {
    unsigned char info[INFO_SIZE]; DWORD ig = 0; memset(info, 0, sizeof info);
    if(aoa_ctl(DEVICE_INFO, 0, 0, info, INFO_SIZE, &ig)) {
      AOA(L"[aoa] accessory info: %u bytes", ig);
      unsigned show = ig < sizeof info ? ig : (unsigned)sizeof info;
      if(show > 160) show = 160;
      hexdump(info, show);
    } else AOA(L"[aoa] DEVICE_INFO failed err=%u", GetLastError());
  }
  if(mode == 1) {
    /* CarLife 4.1 active session: we play the head unit and drive the handshake. */
    AOA(L"[aoa] phone is an accessory; starting CarLife 4.1 session (active)");
    cl.reset(); cl.mode = carlife::Mode41; cl.w = 1280; cl.h = 720;
    cl.send = &clSend; cl.sendCtx = 0; cl.log = &clLog; cl.logCtx = 0;
    clAs.reset();
    clStart = GetTickCount(); clTxCmd = clRxCmd = clVideo = clAudio = clBytesIn = 0;
    __atomic_store_n(&clReadStop,0,__ATOMIC_RELEASE); clReadErrs=0;
    clReaderThread = CreateThread(0, 0, clReader, 0, 0, 0);
    if(!clReaderThread) AOA(L"[cl] reader thread did not start, err=%u", GetLastError());
    cl.begin(0);
    DWORD t0 = GetTickCount();
    if(clReaderThread) {
      while((DWORD)(GetTickCount() - t0) < 120000 && connected() && !cl.failed) Sleep(10);
      __atomic_store_n(&clReadStop,1,__ATOMIC_RELEASE);
      worker::join(clReaderThread,L"CarLife reader");
    } else {
      static unsigned char rbuf[8192]; DWORD t0b = GetTickCount();
      while((DWORD)(GetTickCount() - t0b) < 120000 && connected() && !cl.failed) {
        DWORD got = 0;
        BOOL ok = ReadFile(aoa, rbuf, sizeof rbuf, &got, 0);
        if(ok && got > 0) { clBytesIn += got; clAs.feed(rbuf, got, &clOnFrame, 0); }
        else { DWORD e = GetLastError(); if(e && clReadErrs < 5) { clReadErrs++; AOA(L"[cl] ReadFile err=%u", e); } }
        cl.tick((unsigned long)(GetTickCount() - clStart));
        Sleep(10);
      }
    }
    {
      wchar_t ew[120]; unsigned i = 0;
      for(; cl.error[i] && i < 110; i++) ew[i] = (wchar_t)(unsigned char)cl.error[i];
      ew[i] = 0;
      AOA(L"[cl] end failed=%d err=%s matched=%d admitted=%d seed=%d ready=%d streaming=%d tx=%u rx=%u video=%u audio=%u bytes=%u resync=%u bad=%u",
          cl.failed ? 1 : 0, ew, cl.matched ? 1 : 0, cl.admitted ? 1 : 0, cl.aes_seed_accepted ? 1 : 0,
          cl.ready ? 1 : 0, cl.streaming ? 1 : 0, clTxCmd, clRxCmd, clVideo, clAudio, clBytesIn, clAs.resyncs, clAs.badFrames);
      if(cl.failed) {
        AOA(L"[aoa] RESULT: FAILED: CarLife session: %s", ew);
        return Failed;
      }
    }
    AOA(L"[aoa] RESULT: %s", cl.streaming ? L"SUCCESS: CarLife handshake complete, video streaming started" : L"PARTIAL: CarLife handshake did not reach video (phone must have CarLife mode/permissions and stay in foreground)");
    return Done;
  }
  /* connected: passive read for 30 s, no handshake is sent */
  AOA(L"[aoa] phone is an accessory; reading passively for 30 s (no protocol handshake will be sent)");
  static unsigned char buf[4096];
  DWORD t0 = GetTickCount();
  unsigned total = 0, reads = 0, shown = 0;
  int errs = 0, quietTold = 0;
  while((DWORD)(GetTickCount() - t0) < 30000) {
    DWORD got = 0;
    SetLastError(0);
    BOOL ok = ReadFile(aoa, buf, sizeof buf, &got, 0);
    DWORD e = GetLastError();
    if(ok && got > 0) {
      reads++; total += got;
      AOA(L"[aoa] read #%u: %u bytes (total %u)", reads, got, total);
      if(shown < 2048) {
        unsigned n = got;
        if(n > 256) n = 256;
        if(shown + n > 2048) n = 2048 - shown;
        hexdump(buf, n);
        shown += n;
        if(shown >= 2048) AOA(L"[aoa] (hex dump stops at 2048 bytes)");
      }
    } else {
      if(e && errs < 5) { errs++; AOA(L"[aoa] ReadFile failed err=%u", e); }
      if(!quietTold && !total && (DWORD)(GetTickCount() - t0) > 6000) {
        quietTold = 1;
        AOA(L"[aoa] no bytes in the first 6 s (an accessory waiting for the AA handshake normally sends nothing)");
      }
      if(!connected() && (DWORD)(GetTickCount() - t0) > 500) {
        AOA(L"[aoa] the phone was unplugged after %u ms", (DWORD)(GetTickCount() - t0));
        break;
      }
    }
    Sleep(10);
  }
  AOA(L"[aoa] read phase done: %u reads, %u bytes; CONNECTED=%d; driver answer=%d", reads, total, connected(), answer);
  AOA(L"[aoa] RESULT: SUCCESS: the phone entered accessory mode through the unit's driver (AOA1: CONNECTED=1)");
  return Done;
}

static DWORD __stdcall work(void *) {
  unsigned result=Failed;
  {
    // The radio can launch its receiver without going through the current
    // window. Share the same hardware locks for the lifetime of this probe.
    runlock::Guard receiver,bluetooth;
    if(receiver.open(appid::ReceiverMutex,appid::ReceiverGuard)==runlock::Ready &&
       bluetooth.open(appid::BluetoothMutex,appid::BluetoothGuard)==runlock::Ready) {
      result=probe();
      stage=5;
      __atomic_store_n(&listenStop,1u,__ATOMIC_RELEASE);
      worker::join(eventThread,L"AOA event listener");
      for(auto &e:evt) if(e) { CloseHandle(e); e=0; }
      if(aoa!=INVALID_HANDLE_VALUE) { CloseHandle(aoa); aoa=INVALID_HANDLE_VALUE; }
    } else AOA(L"[aoa] another receiver or wireless helper still owns the hardware");
  }
  stage=5;
  __atomic_store_n(&state,result,__ATOMIC_RELEASE);
  return 0;
}

static void start(const wchar_t *base, int carlifeMode = 0) {
  if(__atomic_load_n(&state,__ATOMIC_ACQUIRE)==Running) return;
  mode = carlifeMode ? 1 : 0;
  wsprintfW(logPath, L"%sdata\\aoaprobe.txt", base);
  {                                                  // keep the last report until it can be carried to the stick
    wchar_t prev[340];
    wsprintfW(prev, L"%sdata\\aoaprobe_prev.txt", base);
    stick::copy(logPath, prev);
  }
  HANDLE f = CreateFileW(logPath, GENERIC_WRITE, FILE_SHARE_READ|FILE_SHARE_WRITE, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
  if(f != INVALID_HANDLE_VALUE) CloseHandle(f);
  answer = -1; attaches = 0; datas = 0; stage = 0;
  __atomic_store_n(&state,(unsigned)Running,__ATOMIC_RELEASE);
  if(HANDLE thread=CreateThread(0, 0, work, 0, 0, 0)) CloseHandle(thread);
  else {
    AOA(L"[aoa] probe thread did not start, err=%u", GetLastError());
    stage=5; __atomic_store_n(&state,(unsigned)Failed,__ATOMIC_RELEASE);
  }
}
}
