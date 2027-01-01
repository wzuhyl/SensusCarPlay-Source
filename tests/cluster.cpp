// src/cluster.h: what is kept, what the phone is told, and when the steps of the zoom go out
#include <ihu/ihu.h>
#include "../src/cluster.h"
static std::map<std::wstring,std::string> disk; static std::wstring at; static bool full;
int wsprintfW(wchar_t *o,const wchar_t *f,...) { std::wstring s(f); for(size_t i;(i=s.find(L"%s"))!=s.npos;) s.replace(i,2,L"%ls"); va_list v; va_start(v,f); int n=vswprintf(o,300,s.c_str(),v); va_end(v); return n; }
HANDLE CreateFileW(const wchar_t *n,DWORD,DWORD,void*,DWORD how,DWORD,HANDLE) { if(how==CREATE_ALWAYS) { if(full) return INVALID_HANDLE_VALUE; disk[n]=""; } else if(!disk.count(n)) return INVALID_HANDLE_VALUE; at=n; return (HANDLE)8; }
BOOL ReadFile(HANDLE,void *p,DWORD n,DWORD *g,void*) { auto &d=disk[at]; *g=n<d.size()?n:(DWORD)d.size(); memcpy(p,d.data(),*g); return 1; } BOOL WriteFile(HANDLE,const void *p,DWORD n,DWORD *g,void*) { disk[at].append((const char*)p,n); *g=n; return 1; }
BOOL CloseHandle(HANDLE) { return 1; } BOOL FlushFileBuffers(HANDLE) { return 1; }
using namespace cluster;
static std::string sent(unsigned from,unsigned ms) {
    std::string s;
    for(unsigned i=0;i<ms;i+=20) if(const unsigned action=due(1,from+i)) {
        s+=std::to_string(action)+"@"+std::to_string(i)+" ";
        if(action==Nearer || action==Further) zoomResult(action,true);
    }
    return s;
}
int main() {
    const std::string first="maps:/car/instrumentcluster?showCompass=no&showETA=yes&showSpeedLimit=user";
    assert(!set(Zoom,1)); home=L"\\a\\"; read();
    // Nothing chosen: all as before there was a choice
    assert(usual() && url()==first && width()==640 && of(480)==480 && of(88)==88 && of(110)==110 && of(83)==83);
    restart(); assert(sent(100,20000)=="");
    assert(set(Side,3) && url()==first+"&maneuverLayout=topAligned" && set(Eta,0) && set(View,1) && std::string(url())=="maps:/car/instrumentcluster/map?showCompass=no&showETA=no&showSpeedLimit=user");
    assert(set(View,2) && std::string(url())=="maps:/car/instrumentcluster/instructioncard?showCompass=no&showETA=no&showSpeedLimit=user&maneuverLayout=topAligned");
    assert(!set(View,4) && !set(Size,4) && !set(Zoom,11) && !set(Count,0) && now[View]==2);
    assert(set(Size,2) && width()==800 && of(480)==600 && of(110)==138 && of(83)==104 && of(88)+of(464)<=800 && of(42)+of(370)<=600 && set(Size,1) && width()==720 && of(480)==540);
    // Kept; what cannot be written is not taken; a spoilt file counts as none
    now[View]=0; read(); assert(now[View]==2 && now[Side]==3 && now[Size]==1 && !usual());
    full=true; assert(!set(View,0) && now[View]==2); full=false;
    for(const char *bad:{"","A","ZZZZZ","\1\2\3\4\5"}) { disk[L"\\a\\data\\map-view"]=bad; read(); assert(usual()); }
    // The zoom: nothing before the first picture, then slowly, again in the next session, also when the clock of the radio starts over
    assert(set(Zoom,3)); restart(); assert(!due(0,5) && sent(100,20000)=="1@0 3@6000 3@6600 "); assert(sent(30000,5000)=="");
    // Changing the target while connected sends just the difference; returning to the middle reverses the old steps.
    assert(set(Zoom,4) && sent(36000,2000)=="2@0 ");
    assert(set(Zoom,5) && sent(38000,2000)=="2@0 ");
    assert(set(Zoom,7)); restart(); assert(sent(0xfffff000u,20000)=="1@0 2@6000 2@6600 ");
    assert(set(Zoom,8)); assert(due(1,30000)==Nearer); zoomResult(Nearer,false);
    assert(zoomSent==7 && due(1,30599)==Idle && due(1,30600)==Nearer); zoomResult(Nearer,true);
    assert(zoomSent==8 && due(1,31200)==Idle);
    // The AMap preset uses the documented full scene and an exact 960 x 720 safe rectangle.
    assert(set(View,AMap) && amap() && width()==960 && of(480)==720 && of(110)==165 && physicalHeight()==124);
    const std::string amapUrl="maps:/car/instrumentcluster?showETA=yes&maneuverLayout=topAligned&showSpeedLimit=no";
    const auto safe=safeArea(); assert(safe.x==252 && safe.y==54 && safe.w==456 && safe.h==560);
    assert(url()==amapUrl && now[Eta]==1 && now[Zoom]==Middle);
    assert(set(Side,1) && url()==amapUrl && set(Eta,0) && std::string(url()).find("showETA=no")!=std::string::npos);
    assert(set(Eta,1) && set(Zoom,7)); restart();
    assert(sent(100,12000)=="1@0 1@1200 1@2400 2@6000 2@6600 ");
    // A pending geometry change doesn't change the negotiated display; the zoom can still be adjusted.
    disk[L"\\a\\data\\map-view"]="DABCF";
    bool reconnect=false;
    assert(readActive(reconnect) && reconnect && width()==960 && now[Zoom]==Middle && sent(13000,3000)=="3@0 3@600 ");
    disk[L"\\a\\data\\map-view"]="AABAF";
    assert(readActive(reconnect) && reconnect && amap() && width()==960);
    disk[L"\\a\\data\\map-view"]="";
    assert(!readActive(reconnect) && amap() && width()==960);
    disk[L"\\a\\data\\map-view"]="AABAF"; read();
    assert(!amap() && usual() && width()==640);
    puts("OK");
}
