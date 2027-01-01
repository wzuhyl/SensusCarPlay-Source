#pragma once
// The car's own Wi-Fi hotspot: its name and password, whether it is on, and how to switch it on. After
// hotspot.c of SensusAndroidAutoPlus by aaayd (GPL-3.0), read out of IPILib.dll, WLAN.exe and Telematics.exe.
//
// The car's connectivity module makes the hotspot; on the radio Telematics.exe speaks with it. Any program may ask:
//   RequestTelematicsCommand(Telematics, command, 0, 0, kind, length, data), and the answer comes to our own queue
//   "ipi_server_<process>": +0 0x100a, +14 command, +26 kind (0xe0: an error), +30 length, +34 data.
//   0x40b: +0 devices, +4 name (33), +0x25 password (65), +0x68 band, +0x6c state
//   0x400: what the car's Wi-Fi does: 0 nothing, 1 it is in a network, 2 it is a hotspot. Kind 2 with such a number changes it.
// Should Telematics not tell: when somebody opens the car's hotspot page, name and password go through a shared memory.
//   0x402, 0x30a, 0x30f: in the module's own messages these stand next to the one for the Wi-Fi (0x400). They are only read, once each,
//   for the report: where the channel and the source of the car's internet are told is not known yet.
// Neither the name nor the password is ever in the report.
namespace hotspot {
using u8=unsigned char; using U=unsigned;
enum : U { Name=0x40b, Mode=0x400, Answer=0x100a, Room=0x2000, Read=4 };  // q=3 is "told to go off" in this branch, so the read questions start after it
static const U more[]={0x402,0x30a,0x30f};                 // questions Read, Read+1, ...
enum : U { Mores=sizeof more/sizeof *more };
static struct {
    void *(*instance)(); void (*make)(void*); int (*request)(const void*,int,U,U,U,U,const u8*); const void *telematics;
    void *(*queue)(void*); int (*open)(void*,const wchar_t*,U,U); int (*receive)(void*,u8*,U,U*,U);
} api;
alignas(8) static U face[512],box[64];                    // objects of the radio's, with more room than they take
static char name[34],key[66];
static volatile U known,asking,over,devices,band;
static volatile int mode=-1;                              // -1: not known
static volatile U onSince,began,refused;                  // refused: it was told to go on and did not
static volatile U restore,offAsked;                       // restore: put it back if we switched it on
static U reads,readAt;
static U question,nameAt,modeAt,switchAt,switches,switched;
static bool opened,useless,restoring;
static U word(const u8 *p) { return p[0]|p[1]<<8|p[2]<<16|(U)p[3]<<24; }
static bool library() {
    HANDLE s=LoadLibraryW(L"NStandardLib.dll"),i=LoadLibraryW(L"IPILib.dll");
    const struct { HANDLE from; void *to; const wchar_t *name; } all[]={
        {s,&api.queue,L"??0NProcMsgReceiver@@QAA@XZ"},{s,&api.open,L"?Create@NProcMsgReceiver@@QAAHPB_WKG@Z"},{s,&api.receive,L"?ReceiveMsg@NProcMsgReceiver@@QAA?AW4NPROC_MSG_RESULT@@PAEKPAKK@Z"},
        {i,&api.instance,L"?GetInstance@IPI_ExternalInterface@@KAPAV1@XZ"},{i,&api.make,L"??_FIPI_ExternalInterface@@QAAXXZ"},
        {i,&api.request,L"?RequestTelematicsCommand@IPI_Unknown@@SA?AW4IPI_RESULT@@ABVNString@@HKKKKPAE@Z"},{i,&api.telematics,L"?IPI_APLNAME_TELEMATICS@@3VNString@@B"}};
    for(auto &a:all) { void *p=a.from ? (void*)GetProcAddressW(a.from,a.name) : 0; if(!p) { ihu_log(L"[hotspot] the radio has no %s",a.name); return false; } memcpy(a.to,&p,sizeof p); }
    return true;
}
static bool openBox() {
    static wchar_t to[40];
    if(!library()) { useless=true; return false; }
    if(!api.instance()) api.make(face);
    const U *me=(const U*)api.instance();                 // +4 the number of this process; +0x84 its queue, if it has one
    if(!me || me[0x84/4]) { ihu_log(L"[hotspot] there is no way to ask"); useless=true; return false; }
    wsprintfW(to,L"ipi_server_%X",me[1]);
    api.queue(box);
    const int ok=api.open(box,to,Room,1);
    if(!ok) { ihu_log(L"[hotspot] no queue for the answer, error %u",GetLastError()); useless=true; }
    return ok!=0;
}
// On a thread of its own: the call waits for the other side, however long that takes.
static DWORD ask(void*) {
    static const U on=2,off=0;
    const U q=question,t=GetTickCount();
    const int e=q==2 || q==3 ? api.request(api.telematics,(int)Mode,0,0,2,4,(const u8*)(q==2 ? &on : &off))
                 : q>=Read ? api.request(api.telematics,(int)more[q-Read],0,0,0,0,0)
                 : api.request(api.telematics,(int)(q ? Mode : Name),0,0,0,0,0);
    if(q>=Read) { ihu_log(L"[hotspot] asked for %x: %d (0 is good), %u ms",more[q-Read],e,GetTickCount()-t); __atomic_store_n(&asking,0u,__ATOMIC_RELEASE); return 0; }
    static int told[4]={-1,-1,-1,-1};
    if(e!=told[q] || q>=2) { told[q]=e; ihu_log(L"[hotspot] %s: %d (0 is good), %u ms",q==2 ? L"told to go on" : q==3 ? L"told to go off" : q ? L"asked whether it is on" : L"asked for its name",e,GetTickCount()-t); }
    __atomic_store_n(&asking,0u,__ATOMIC_RELEASE);
    return 0;
}
static bool take(const char *n,const char *k,const wchar_t *from) {
    U a=0,b=0;
    while(a<33 && n[a]) a++;
    while(b<64 && k[b]) b++;
    if(a<1 || a>32 || b<8 || b>63) { ihu_log(L"[hotspot] %s: a name of %u letters, a password of %u: not usable",from,a,b); return false; }
    if(known) return true;                                // read by the other thread from now on
    memcpy(name,n,a); name[a]=0; memcpy(key,k,b); key[b]=0;
    ihu_log(L"[hotspot] %s: name and password are there",from);
    __atomic_store_n(&known,1u,__ATOMIC_RELEASE);
    return true;
}
static void answered(const u8 *m,U n) {
    if(n<34 || word(m)!=Answer) return;
    const U command=word(m+14),size=word(m+30),t=GetTickCount();
    const bool good=word(m+26)!=0xe0 && size<=n-34;
    if(command==Mode) {
        const int now=good && size>=4 ? (int)word(m+34) : -1;
        if(now!=mode || now<0) ihu_log(L"[hotspot] the car's Wi-Fi: %d (0 nothing, 1 in a network, 2 a hotspot), result %d",now,(int)word(m+10));
        if(now<0) return;
        if(now==2 && mode!=2) onSince=mode<0 ? t-60000 : t;
        mode=now;
        if(now==2) refused=0;
        if(now!=2 && restoring && restore && !__atomic_load_n(&asking,__ATOMIC_ACQUIRE) && (offAsked || t-switchAt>=2000))
            __atomic_store_n(&restore,0u,__ATOMIC_RELEASE);
    } else if(command==Name) {
        static char a[34],b[66]; static bool told;
        if(!good || size<0x70) { if(!told) ihu_log(L"[hotspot] its name is not told: result %d, kind %x, %u bytes",(int)word(m+10),word(m+26),size); told=true; return; }
        const u8 *d=m+34;
        memcpy(a,d+4,33); a[33]=0; memcpy(b,d+0x25,65); b[65]=0;
        if(!known || word(d)!=devices) ihu_log(L"[hotspot] band %u, state %u, devices %u",word(d+0x68),word(d+0x6c),word(d));
        band=word(d+0x68); devices=word(d);
        take(a,b,L"the car");
        memset(a,0,sizeof a); memset(b,0,sizeof b);
    } else for(U i=0;i<Mores;i++) if(command==more[i]) {
        // Up to four numbers. What is longer could name something, then only its length
        U v[4]={};
        if(size<=16 && size<=n-34) memcpy(v,m+34,size);
        ihu_log(L"[hotspot] %x says: result %d, kind %x, %u bytes: %x %x %x %x",command,(int)word(m+10),word(m+26),size,v[0],v[1],v[2],v[3]);
    }
}
// ---- the car's own hotspot page, read along: a number, name and password (length, 16-bit letters filled up to 4 bytes), two numbers, a 1
static const volatile U *shared_(const wchar_t *what) {
    static HANDLE (*create)(HANDLE,void*,DWORD,DWORD,DWORD,const wchar_t*); static void *(*map)(HANDLE,DWORD,DWORD,DWORD,DWORD);
    if(!create) { HANDLE c=LoadLibraryW(L"coredll.dll"); *(void**)&create=(void*)GetProcAddressW(c,L"CreateFileMappingW"); *(void**)&map=(void*)GetProcAddressW(c,L"MapViewOfFile"); }
    if(!create || !map) return 0;
    SetLastError(0);
    HANDLE h=create(INVALID_HANDLE_VALUE,0,4,0,0x100,what);
    if(!h) return 0;
    const volatile U *p=GetLastError()==183 ? (const volatile U*)map(h,4,0,0,0) : 0;      // only one that is there already
    if(!p) { CloseHandle(h); return 0; }
    return p+1;                                           // behind the size
}
static bool letters(char *to,U room,const volatile U *p,U n) {
    const volatile WORD *w=(const volatile WORD*)p;
    U o=0;
    for(U i=0;i<n;i++) {
        const U c=w[i];
        if(c<32 || c==127 || (c>=0xd800 && c<0xe000)) return false;
        const U k=c<0x80 ? 1 : c<0x800 ? 2 : 3;
        if(o+k>=room) return false;
        if(k==1) to[o++]=(char)c;
        else { if(k==3) { to[o++]=(char)(0xe0|c>>12); to[o++]=(char)(0x80|(c>>6&63)); } else to[o++]=(char)(0xc0|c>>6); to[o++]=(char)(0x80|(c&63)); }
    }
    to[o]=0;
    return true;
}
static bool page(const volatile U *q,char *n,char *k) {
    const volatile U *p=q+4;
    if(p[0]>64) return false;
    const U a=p[1];
    if(a<1 || a>32 || !letters(n,33,p+2,a)) return false;
    p+=2+(a+1)/2;
    const U b=p[0];
    if(b<8 || b>63 || !letters(k,64,p+1,b)) return false;
    p+=1+(b+1)/2;
    return p[0]<256 && p[1]<256 && p[2]==1;
}
static bool same(const char *a,const char *b) { while(*a && *a==*b) a++,b++; return *a==*b; }
static void overhear() {
    static const volatile U *list,*call; static U looked; static int at=-1;
    static char a[2][34],b[2][66];
    const U t=GetTickCount();
    if(!looked || (int)(t-looked)>3000) {
        looked=t|1;
        if(!list) list=shared_(L"UI_FUNCDB_SHAREDINFO_MEMORY");
        int found=-1;
        if(list) for(int i=0,n=(int)list[0x80/4];i<n && i<40;i++) {
            const volatile WORD *w=(const volatile WORD*)list+(0x88+128*i)/2;
            if(w[0]=='W' && w[1]=='L' && w[2]=='A' && w[3]=='N' && !w[4]) found=i;
        }
        if(found>=0 && found!=at) {
            static wchar_t what[48];
            wsprintfW(what,L"UI_FUNCDB_QUEUE_FUNCTION_%02d",found);
            call=shared_(what);
            if(call && call[-1]<0x200) call=0;
            if(call) { at=found; ihu_log(L"[hotspot] the car's own page can be read along"); }
        }
    }
    if(!call || !page(call,a[0],b[0])) return;
    Sleep(20);                                            // it is written word by word
    if(page(call,a[1],b[1]) && same(a[0],a[1]) && same(b[0],b[1])) take(a[0],b[0],L"the car's page");
}
// ---- one round, a tenth of a second
static void step() {
    static u8 m[Room]; static bool kept;
    const U t=GetTickCount();
    if(!began) began=t|1;
    if(!opened && !useless) opened=openBox();
    if(__atomic_load_n(&restore,__ATOMIC_ACQUIRE) && !restoring) { restoring=true; modeAt=0; }
    if(restoring && restore && !switched) __atomic_store_n(&restore,0u,__ATOMIC_RELEASE);
    if(restoring && !restore) { Sleep(100); return; }
    if(opened && !__atomic_load_n(&asking,__ATOMIC_ACQUIRE)) {
        int q=-1;
        if(restoring) {
            if(restore && switched && mode==2 && (!offAsked || t-switchAt>=3000)) { q=3; offAsked=1; switchAt=t; modeAt=0; }
        } else if(mode==0 && switches<2 && (!switches || t-switchAt>15000)) { q=2; switched=1; ++switches; switchAt=t; modeAt=t-1000; }
        else if(mode==1 && !kept) { kept=1; ihu_log(L"[hotspot] the car's Wi-Fi is in a network: the hotspot is left off"); }
        if(q<0 && (!modeAt || (int)(t-modeAt)>(restoring ? 1000 : mode==2 ? 10000 : 2000))) { q=1; modeAt=t|1; }
        if(q<0 && !restoring && (!nameAt || (int)(t-nameAt)>5000)) { q=0; nameAt=t|1; }
        // Last, when all that is needed is there: a question that is never answered would hold up the others
        if(q<0 && !restoring && known && mode==2 && reads<Mores && (!readAt || (int)(t-readAt)>1000)) { q=(int)(Read+reads++); readAt=t|1; }
        if(q>=0) { asking=1; question=(U)q; HANDLE h=CreateThread(0,0,ask,0,0,0); if(h) CloseHandle(h); else asking=0; }
    }
    if(switches==2 && mode!=2 && t-switchAt>15000 && !refused) { refused=1; ihu_log(L"[hotspot] the car does not switch it on"); }
    if(opened) {
        U got=0;
        const int r=api.receive(box,m,sizeof m,&got,100);  // 0 a message, 3 none
        if(!r) answered(m,got<sizeof m ? got : (U)sizeof m); else if(r!=3) Sleep(100);
    } else Sleep(100);
    if(!known) overhear();
}
static DWORD run(void*) {
    while(!over) {
        step();
        if(restoring && !restore && !__atomic_load_n(&asking,__ATOMIC_ACQUIRE)) break;
    }
    while(__atomic_load_n(&asking,__ATOMIC_ACQUIRE)) Sleep(100);
    return 0;
}
// Name and password are known and it is on the air, or nobody can say whether
static bool ready() {
    if(!__atomic_load_n(&known,__ATOMIC_ACQUIRE)) return false;
    const U t=GetTickCount();
    return mode==2 ? t-onSince>=4000 : mode<0 && began && (int)(t-began)>12000;
}
// For the app: 0 it is being found out, 1 ready, 2 the car does not tell, 3 it does not go on
static U state() { return ready() ? 1 : refused ? 3 : began && !known && (int)(GetTickCount()-began)>20000 ? 2 : 0; }
}
