// src/cluster.h: what is kept, what the phone is told, and when the steps of the zoom go out
#include <ihu/ihu.h>
#include "../src/cluster.h"
static std::map<std::wstring,std::string> disk; static std::wstring at; static bool full;
int wsprintfW(wchar_t *o,const wchar_t *f,...) { std::wstring s(f); for(size_t i;(i=s.find(L"%s"))!=s.npos;) s.replace(i,2,L"%ls"); va_list v; va_start(v,f); int n=vswprintf(o,300,s.c_str(),v); va_end(v); return n; }
HANDLE CreateFileW(const wchar_t *n,DWORD,DWORD,void*,DWORD how,DWORD,HANDLE) { if(how==CREATE_ALWAYS) { if(full) return INVALID_HANDLE_VALUE; disk[n]=""; } else if(!disk.count(n)) return INVALID_HANDLE_VALUE; at=n; return (HANDLE)8; }
BOOL ReadFile(HANDLE,void *p,DWORD n,DWORD *g,void*) { auto &d=disk[at]; *g=n<d.size()?n:(DWORD)d.size(); memcpy(p,d.data(),*g); return 1; } BOOL WriteFile(HANDLE,const void *p,DWORD n,DWORD *g,void*) { disk[at].append((const char*)p,n); *g=n; return 1; }
BOOL CloseHandle(HANDLE) { return 1; } BOOL FlushFileBuffers(HANDLE) { return 1; }
using namespace cluster;
static bool defaults() { return !memcmp(now,Usual,Count); }
static std::string sent(unsigned from,unsigned ms) {
    std::string s;
    for(unsigned i=0;i<ms;i+=20) if(const unsigned action=due(1,from+i)) {
        s+=std::to_string(action)+"@"+std::to_string(i)+" ";
        if(action==Nearer || action==Further) zoomResult(action,true);
    }
    return s;
}
int main() {
    const std::string first="maps:/car/instrumentcluster?showETA=yes&maneuverLayout=topAligned&showSpeedLimit=no";
    assert(!set(Zoom,1)); home=L"\\a\\"; read();
    // Match the V62 instrument geometry by default; a saved smaller profile still wins.
    assert(defaults() && url()==first && width()==960 && of(480)==720 && of(110)==165 && physicalHeight()==124);
    auto safe=safeArea(); assert(safe.x==258 && safe.y==54 && safe.w==444 && safe.h==564);
    Settings scale; memcpy(scale,now,Count); scale[Zoom]=0;
    assert(physicalWidth(scale)==210 && physicalHeight(scale)==158 && width(scale)==960 && safeArea(scale).w==444);
    scale[Zoom]=10; assert(physicalWidth(scale)==132 && physicalHeight(scale)==99 && width(scale)==960);
    for(unsigned size=0;size<=Most[Size];size++) {
        scale[Size]=(unsigned char)size;
        const auto bounds=safeArea(scale);
        assert(bounds.x*2+bounds.w==width(scale) || bounds.x*2+bounds.w+1==width(scale));
        assert(bounds.y>=of(34,scale) && bounds.y+bounds.h<=of(414,scale));
        scale[Zoom]=0;
        unsigned wide=physicalWidth(scale),high=physicalHeight(scale);
        for(unsigned zoom=1;zoom<=Most[Zoom];zoom++) {
            scale[Zoom]=(unsigned char)zoom;
            assert(physicalWidth(scale)<wide && physicalHeight(scale)<high);
            wide=physicalWidth(scale); high=physicalHeight(scale);
        }
    }
    assert(set(Size,2) && width()==800 && of(480)==600 && of(110)==138 && physicalHeight()==104);
    read(); safe=safeArea(); assert(safe.x==215 && safe.y==45 && safe.w==370 && safe.h==470 && width()==800);
    assert(set(Size,DefaultSize) && defaults());
    restart(); assert(sent(100,20000)=="1@0 1@1200 1@2400 ");
    assert(set(Side,3) && url()==first && set(Eta,0) && set(View,1) && std::string(url())=="maps:/car/instrumentcluster/map?showETA=no&showSpeedLimit=no");
    assert(set(View,2) && std::string(url())=="maps:/car/instrumentcluster/instructioncard?showETA=no&maneuverLayout=topAligned&showSpeedLimit=no");
    assert(!set(View,3) && !set(Size,4) && !set(Zoom,11) && !set(Count,0) && now[View]==2);
    assert(set(Size,2) && width()==800 && of(480)==600 && of(110)==138 && of(83)==104 && of(88)+of(464)<=800 && of(42)+of(370)<=600 && set(Size,1) && width()==720 && of(480)==540);
    // Kept; what cannot be written is not taken; a spoilt file counts as none
    now[View]=0; read(); assert(now[View]==2 && now[Side]==3 && now[Size]==1 && !defaults());
    full=true; assert(!set(View,0) && now[View]==2); full=false;
    for(const char *bad:{"","A","ZZZZZ","\1\2\3\4\5","ADBDFA"}) { disk[L"\\a\\data\\map-view"]=bad; read(); assert(defaults()); }
    // Both the 1.0.34 settings and the former compatibility preset are migrated.
    disk[L"\\a\\data\\map-view"]="AABAF"; read(); assert(now[View]==MapWithDirections && now[Side]==0 && width()==640 && now[Eta]==1 && now[Zoom]==Middle);
    disk[L"\\a\\data\\map-view"]="BBACT"; read(); assert(now[View]==MapOnly && now[Side]==1 && now[Eta]==0 && width()==800 && now[Zoom]==Middle);
    disk[L"\\a\\data\\map-view"]="DABAH"; read(); assert(now[View]==MapWithDirections && now[Side]==Top && width()==640 && now[Zoom]==7);
    // Explicit Auto and 640 x 480 choices saved by this version survive a restart.
    assert(set(Side,0) && set(Size,0)); read(); assert(now[Side]==0 && width()==640 && disk[L"\\a\\data\\map-view"]=="AABAH2C3");
    disk[L"\\a\\data\\map-view"]="AABAF"; read(); assert(now[Side]==0 && width()==640);
    assert(set(Side,Top) && set(Size,DefaultSize) && defaults());
    // The zoom: nothing before the first picture, then slowly, again in the next session, also when the clock of the radio starts over
    assert(set(Zoom,3)); restart(); assert(!due(0,5) && sent(100,20000)=="1@0 1@1200 1@2400 3@6000 3@6600 "); assert(sent(30000,5000)=="");
    // Changing the target while connected sends just the difference; returning to the middle reverses the old steps.
    assert(set(Zoom,4) && sent(36000,2000)=="2@0 ");
    assert(set(Zoom,5) && sent(38000,2000)=="2@0 ");
    assert(set(Zoom,7)); restart(); assert(sent(0xfffff000u,20000)=="1@0 1@1200 1@2400 2@6000 2@6600 ");
    assert(set(Zoom,8)); assert(due(1,30000)==Nearer); zoomResult(Nearer,false);
    assert(zoomAcknowledged==7 && due(1,30599)==Idle && due(1,30600)==Nearer); zoomStarted(Nearer);
    assert(zoomAcknowledged==7 && !due(1,32000));
    assert(set(Zoom,7)); zoomResult(Nearer,false); assert(!due(1,33000) && zoomAcknowledged==7);
    assert(set(Zoom,8) && due(1,34000)==Nearer); zoomStarted(Nearer); zoomResult(Nearer,true);
    assert(zoomAcknowledged==8 && due(1,34600)==Idle);
    assert(set(Zoom,9) && due(1,35000)==Nearer); zoomStarted(Nearer); zoomTimeout();
    assert(set(Zoom,7) && !due(1,40000) && zoomUnknown);
    // Only a new instrument stream or connection resets an uncertain relative scale.
    assert(!due(1,50000)); restart();
    assert(zoomAcknowledged==Middle && sent(51000,10000)=="1@0 1@1200 1@2400 2@6000 2@6600 ");
    assert(set(Side,1) && std::string(url()).find("maneuverLayout=leftAligned")!=std::string::npos);
    assert(set(Side,Top) && set(Eta,1) && set(Zoom,7)); restart();
    assert(sent(100,12000)=="1@0 1@1200 1@2400 2@6000 2@6600 ");
    // A pending geometry change doesn't change the negotiated display; the zoom can still be adjusted.
    disk[L"\\a\\data\\map-view"]="ADBCF2";
    bool reconnect=false;
    assert(readActive(reconnect) && reconnect && width()==960 && now[Zoom]==Middle && sent(13000,3000)=="3@0 3@600 ");
    disk[L"\\a\\data\\map-view"]="BDBAF2";
    assert(readActive(reconnect) && reconnect && now[View]==MapWithDirections && now[Eta]==1 && width()==960 && url()==first);
    disk[L"\\a\\data\\map-view"]="";
    assert(!readActive(reconnect) && now[View]==MapWithDirections && width()==960);
    disk[L"\\a\\data\\map-view"]="ADBAF2"; read();
    assert(now[View]==MapWithDirections && width()==640);
    assert(now[Song]==SongAlways && set(Song,SongOff)); read();
    assert(now[Song]==SongOff && disk[L"\\a\\data\\map-view"]=="ADBAF2A3");
    assert(set(Song,SongChange)); read(); assert(now[Song]==SongChange);
    assert(set(Size,DefaultSize) && set(Zoom,7)); read(); activate(now); restart();
    assert(geometryZoom==7 && physicalWidth()==152 && sent(100,10000)=="1@0 1@1200 1@2400 ");
    // Live changes preserve the advertised geometry and do not open a new scene.
    disk[L"\\a\\data\\map-view"]="BBAAJ2A3";
    assert(readActive(reconnect) && reconnect && now[View]==MapWithDirections && now[Eta]==1 && now[Song]==SongOff);
    Settings advertised; describe(advertised);
    assert(advertised[Zoom]==7 && physicalWidth(advertised)==152 && width(advertised)==960 && url(advertised)==first);
    assert(sent(12000,3000)=="2@0 2@600 ");
    read(); activate(now); restart();
    assert(now[View]==MapOnly && now[Eta]==0 && geometryZoom==9 && width()==640 && sent(100,10000)=="1@0 1@1200 1@2400 ");
    puts("OK");
}
