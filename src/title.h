#pragma once
// What the phone plays, for the driver display: title, artist and album. The HMI asks the radio's own CarPlay, DiPO.exe, for
// them, also while the phone is with us; it had nothing to say, as it asks the phone for them only in a session of its own.
// The question is a call without values in the radio's own library (NIPodSystemApdh::StartNowPlaying), and any program can put
// it. DiPO.exe then hears of each title and keeps it in the next of five places. Which place it reads for the HMI it only
// changes in a session of its own: so that one number is set here, as DiPO.exe would, and tiles.h has the HMI ask anew.
// The picture DiPO.exe fetches as well, and lays it in a shared memory, but only while its part for that counts as begun: that mark is
// set here, and taken away at the end. With it DiPO.exe would also mute the car's music by what the phone plays; the two values that
// lead there are kept at 0, as without a session. The HMI takes a title once: so it is told when the picture is there, as DiPO.exe does it.
// Only in the very DiPO.exe that quiet.h knows, in memory only, and never while it has a session of its own. The way was found
// by looking at how these programs behave; the code is our own. No title is in the report.
namespace title {
enum : unsigned { Manager=0xd0574, Places=5, First=0x2c, Size=0x30, Place=0x3c, Music=1,        // of a place: +4 what it holds
    Begun=8, State=0x18, Picture=0x1d, Plays=0x20, Ours=0x2d,        // of the manager: its part has begun; the picture 0 none, 1 on its way, 2 there; whose it was; the two for muting
    Settle=600, Late=4000,                               // ms: until a new title's picture is asked for; how long a title waits for it
    Wait=1000, Again=15000, Most=3 };                    // ms after the session began; until it is asked again; how often
static wchar_t mark[340];                                 // a file, there only while the radio's library is at work
static volatile bool off;
static bool said;
static void *(*make)(void*); static int (*start)(void*);
alignas(8) static unsigned box[16];                       // the radio's object, with more room than it takes
static HANDLE asking;
static unsigned askSession;
static volatile bool askedOk;
static unsigned since,askAt,asks,told=~0u,seen=~0u,newAt,state=~0u;
static bool marked,bare;                                  // the mark is ours; the title was told without its picture
static HANDLE markedProgram,recovered;
static unsigned markedManager,session;
// For the place under the map (under.h), and only for that. told_ is another one with each song, its lowest bit says which of the two holds it; 0: none
struct Song { wchar_t title[64],artist[64]; bool picture; unsigned connection; };
static Song song[2];
static volatile unsigned told_; static unsigned count,guard;
static volatile unsigned pictures;                        // goes up whenever DiPO.exe has fetched a picture: there may be more than one for a song
static void begin(const wchar_t *base) {
    wsprintfW(mark,L"%s",boot::in(base,L"title-try"));
    off=boot::there(mark);
    if(off) ihu_log(L"[title] the radio's library did not come back the last time: no titles");
}
// On a thread of its own: nobody knows how long the radio takes. Should it take the receiver with it, that happens once only.
static DWORD ask(void*) {
    const unsigned t=GetTickCount();
    if(__atomic_load_n(&quiet::over,__ATOMIC_ACQUIRE) || !__atomic_load_n(&quiet::shown,__ATOMIC_ACQUIRE) ||
       __atomic_load_n(&quiet::silent,__ATOMIC_ACQUIRE) || askSession!=__atomic_load_n(&quiet::connection,__ATOMIC_ACQUIRE)) return 0;
    if(!boot::put(mark,1)) { __atomic_store_n(&off,true,__ATOMIC_RELEASE); return 1; }
    HANDLE d=LoadLibraryW(L"NDeviceLib.dll");
    const struct { void *to; const wchar_t *name; } all[]={{&make,L"??0NIPodSystemApdh@@QAA@XZ"},{&start,L"?StartNowPlaying@NIPodSystemApdh@@QAA?AW4NIPOD_ER@NIPodSystemCommon@@XZ"}};
    bool good=true;
    for(auto &a:all) { void *p=d ? (void*)GetProcAddressW(d,a.name) : 0; if(!p) { good=false; ihu_log(L"[title] the radio has no %s",a.name); } memcpy(a.to,&p,sizeof p); }
    if(good) {
        if(!box[0]) make(box);
        const int e=start(box);
        __atomic_store_n(&askedOk,e==0,__ATOMIC_RELEASE);
        ihu_log(L"[title] the phone is asked what it plays: %d (0 is good), %u ms",e,GetTickCount()-t);
    } else __atomic_store_n(&off,true,__ATOMIC_RELEASE);
    DeleteFileW(mark);
    return 0;
}
static void reap() { if(asking && !WaitForSingleObject(asking,0)) { CloseHandle(asking); asking=0; } }
static bool address(unsigned at,unsigned n) { return n && at>=0x10000 && at<0x40000000 && n<=0x40000000-at; }
static bool read(unsigned at,void *to,unsigned n) { DWORD got=0; return quiet::program && address(at,n) && quiet::readOf(quiet::program,(const void*)(size_t)at,to,n,&got) && got==n; }
// A text of the radio's: its second word tells where, there +8 the length in letters and +c the letters
static void letters(unsigned at,wchar_t (&to)[64]) {
    unsigned text[2]={},n=0; WORD w[63];
    to[0]=0;
    if(!read(at,text,8) || text[1]&3 || !address(text[1],12) || !read(text[1]+8,&n,4) || !n || n>4096) return;
    if(n>63) n=63;
    if(!read(text[1]+12,w,n*2)) return;
    for(unsigned i=0;i<n;i++) to[i]=(wchar_t)w[i];
    if(n && w[n-1]>=0xd800 && w[n-1]<=0xdbff) --n;
    to[n]=0;
}
static bool put(unsigned at,const void *v,unsigned n) { DWORD done=0; return quiet::program && address(at,n) && quiet::writeOf(quiet::program,(void*)(size_t)at,v,n,&done) && done==n; }
static bool lockSong() { unsigned expected=0; return __atomic_compare_exchange_n(&guard,&expected,1,false,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED); }
static void unlockSong() { __atomic_store_n(&guard,0u,__ATOMIC_RELEASE); }
static void clearSong() { __atomic_store_n(&told_,0u,__ATOMIC_RELEASE); }
static void reset() { since=asks=0; told=seen=state=~0u; bare=false; clearSong(); __atomic_store_n(&askedOk,false,__ATOMIC_RELEASE); }
static unsigned currentSong() { return __atomic_load_n(&told_,__ATOMIC_ACQUIRE); }
static bool snapshot(Song &s,unsigned &number) {
    if(!lockSong()) return false;
    number=currentSong(); if(number) s=song[number&1];
    unlockSong(); return number!=0;
}
static void keep(unsigned place,bool picture) {
    Song next{}; letters(place+8,next.title); letters(place+0x10,next.artist); next.picture=picture; next.connection=session;
    while(!lockSong()) Sleep(1);
    if(!++count) count=2;
    song[count&1]=next;
    __atomic_store_n(&told_,next.title[0] ? count : 0u,__ATOMIC_RELEASE);
    unlockSong();
}
// The mark goes with the phone. One left by a run of ours that was killed goes as well: without a session of its own DiPO.exe has none
static bool unmark(bool recover=false) {
    unsigned manager=0,face=0,m[3]; unsigned char own=1; const unsigned none=0;
    if(!quiet::program || (marked && markedProgram!=quiet::program)) marked=false;
    if(!quiet::program || (!marked && !recover)) return true;
    if(!read(Manager,&manager,4)) return false;
    if(marked && markedManager!=manager) { marked=false; if(!recover) return true; }
    if(manager&3 || !read(manager,m,sizeof m) || !read(quiet::Face,&face,4) || face&3 ||
       !address(face,quiet::Own+1) || m[1]!=face || !read(face+quiet::Own,&own,1)) return false;
    if(!own && m[2]==1 && (marked || recover)) {
        marked=true; markedProgram=quiet::program; markedManager=manager;
        unsigned old=1;
        if(!put(manager+Begun,&none,4) || !read(manager+Begun,&old,4) || old==1) return false;
    }
    marked=false; return true;
}
static bool release() {
    clearSong(); reap();
    const bool done=unmark();
    return !asking && done;
}
static void crash() { if(marked) unmark(); }
// On the thread of quiet.h, five times a second, while its program is there and known
static void step() {
    reap();
    if(!quiet::program) { marked=false; recovered=0; reset(); return; }
    if(recovered!=quiet::program) { if(!unmark(true)) return; recovered=quiet::program; }
    const unsigned current=__atomic_load_n(&quiet::connection,__ATOMIC_ACQUIRE);
    if(!__atomic_load_n(&quiet::shown,__ATOMIC_ACQUIRE) || session!=current) {
        session=current; reset();
        if(!unmark() || asking || !__atomic_load_n(&quiet::shown,__ATOMIC_ACQUIRE)) return;
    }
    if(asking && askSession!=current) return;
    if(__atomic_load_n(&quiet::silent,__ATOMIC_ACQUIRE)) { release(); reset(); return; }
    if(__atomic_load_n(&off,__ATOMIC_ACQUIRE)) { release(); return; }
    const unsigned t=GetTickCount();
    if(!since) since=t|1;
    unsigned manager=0,face=0,m[12],place=0,holds=0; unsigned char own=1;
    if(!read(Manager,&manager,4) || manager&3 || !read(manager,m,sizeof m) || !read(quiet::Face,&face,4) || face&3 || !address(face,Place+4) || !read(face+quiet::Own,&own,1) || !read(face+Place,&place,4)) return;
    // The manager knows its face, and its number is one of the places: else it is not what we think
    const unsigned now=m[3];
    if(m[1]!=face || m[0]&3 || !address(m[0],First+Places*Size) || m[2]>1 || own>1 || now>=Places || place>=Places) { clearSong(); if(!said) { said=true; ihu_log(L"[title] not as we know it: %u, place %u and %u",(unsigned)(m[1]==face),now,place); } return; }
    if(own) { marked=false; reset(); return; }                     // its own session, and its own mark
    if(!read(m[0]+First+now*Size+4,&holds,4) || !read(face+quiet::Own,&own,1)) return;
    if(own) { marked=false; reset(); return; }
    // Before the phone is asked: with the answer DiPO.exe fetches the picture that belongs to it. The one it had last it would not fetch again
    const unsigned one=1,none=0;
    // Clear the two music-muting inputs before enabling the metadata recipient.
    // On failure leave it disabled and retry in the next pass.
    const bool safe=(!(m[11]>>8&255) || put(manager+Ours,&none,1)) && (!m[8] || put(manager+Plays,&none,4));
    if(!safe) { unmark(); clearSong(); return; }
    if(m[2]!=1) {
        const bool good=put(manager+Picture,&none,1) && put(manager+Begun,&one,4);
        if(!marked) ihu_log(L"[title] the picture is wanted as well: %u (1 is good)",(unsigned)good);
        if(!good) { clearSong(); return; }
    }
    marked=true; markedProgram=quiet::program; markedManager=manager;
    if(m[6]!=state) { state=m[6]; if(state==2) __atomic_add_fetch(&pictures,1u,__ATOMIC_RELEASE); ihu_log(L"[title] the picture: %u (0 none, 1 on its way, 2 there)",state); }
    const bool requested=__atomic_load_n(&askedOk,__ATOMIC_ACQUIRE);
    if((int)(t-since)>=(int)Wait && !asking && asks<Most && (!asks || ((!requested || holds!=Music) && (quiet::source&255)==0x5d && (int)(t-askAt)>=(int)Again))) {
        askAt=t; ++asks; askSession=current;
        asking=CreateThread(0,0,ask,0,0,0);
        if(!asking) ihu_log(L"[title] no thread, error %u",GetLastError());
    }
    // The title is written after its number: only what is still the same the next time counts
    const unsigned what=now|holds<<8|(m[7]&255)<<24;
    if(what!=seen) { seen=what; newAt=t|1; if(holds!=Music) { clearSong(); told=~0u; bare=false; } ihu_log(L"[title] place %u holds %u (1 is music), the HMI's is %u, the next is passed over: %u",now,holds,place,m[7]&255); return; }
    // Told already, but the picture took its time: once more
    const bool late=told==now && bare && state==2;
    if(!asks || askSession!=current || !__atomic_load_n(&askedOk,__ATOMIC_ACQUIRE) || holds!=Music || (told==now && !late)) return;
    const int age=(int)(t-newAt);
    if(age<(int)Settle || (state==1 && age<(int)Late)) return;
    if(!read(face+quiet::Own,&own,1) || own || current!=__atomic_load_n(&quiet::connection,__ATOMIC_ACQUIRE) || !__atomic_load_n(&quiet::shown,__ATOMIC_ACQUIRE)) { clearSong(); return; }
    const bool good=place==now || put(face+Place,&now,4);
    ihu_log(L"[title] a title for the driver display, place %u, %s: %u (1 is good), after %d ms",now,state==2 ? L"with its picture" : L"no picture",(unsigned)good,age);
    told=now; bare=state!=2;
    keep(m[0]+First+now*Size,state==2);
    if(good) __atomic_add_fetch(&quiet::titles,1u,__ATOMIC_RELEASE);
}
}
