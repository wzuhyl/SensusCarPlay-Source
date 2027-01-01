#pragma once
#include "appid.h"
// The radio's firewall (Windows Filtering Platform). Lets the phone in to our doors and us out
// to the phone, and keeps the phone from the factory receiver's door 7000 meanwhile. The
// session is a dynamic one: all rules are gone when it is closed or this program ends.
namespace wall {
struct Guid { unsigned a; unsigned short b,c; unsigned char d[8]; };
struct Value { unsigned type; union { unsigned u; const void *p; }; };          // 1: a byte, 2: 16 bits, 4: where 64 bits are
struct Condition { Guid field; unsigned match; Value value; };
struct Session { Guid key; const wchar_t *name,*text; unsigned flags,any[8]; };
struct Layer { Guid key; const wchar_t *name,*text; unsigned flags,any[3]; unsigned short weight,pad; };
struct Filter { Guid key; const wchar_t *name,*text; unsigned flags,any[3]; Guid layer,sublayer; Value weight; unsigned count; const Condition *conditions; unsigned action,rest[15]; };
#if __SIZEOF_POINTER__==4
static_assert(sizeof(Condition)==28 && sizeof(Filter)==152 && sizeof(Layer)==44 && sizeof(Session)>=48,"as in fwpmtypes.h");
static_assert(__builtin_offsetof(Filter,layer)==40 && __builtin_offsetof(Filter,weight)==72 && __builtin_offsetof(Filter,action)==88,"as in fwpmtypes.h");
#endif
static const Guid In4={0xe1cd9fe7,0xf4b5,0x4273,{0x96,0xc0,0x59,0x2e,0x48,0x7b,0x86,0x50}},In6={0xa3b42c97,0x9f04,0x4672,{0xb8,0x7e,0xce,0xe9,0xc4,0x83,0x25,0x7f}},
    Out6={0x4a72393b,0x319f,0x44bc,{0x84,0xc3,0xba,0x54,0xdc,0xb3,0xb6,0xb4}},
    Out4={0xc38d57d1,0x05a7,0x4c33,{0x90,0x4f,0x7f,0xbc,0xee,0xe6,0x0e,0x82}},
    Protocol={0x3971ef2b,0x623e,0x4f9a,{0x8c,0xb1,0x6e,0x79,0xb8,0x06,0xb9,0xa7}},LocalPort={0x0c1ba1af,0x5765,0x453f,{0xaf,0x22,0xa8,0xf7,0x91,0xac,0x77,0x5b}},
    RemotePort={0xc35a604d,0xd22b,0x4e1a,{0x91,0xb4,0x68,0xf6,0x74,0xee,0x67,0x4b}};
static Guid ours={0x3b0e8d52,0,0,{0xa3,0x7c,0x53,0x43,0x50,0x4c,0x00,appid::PackageByte}};
static HANDLE engine;
static DWORD (*addFilter)(HANDLE,const Filter*,void*,void*);
static DWORD (*closeEngine)(HANDLE);
static unsigned one(const Guid &layer,unsigned protocol,bool local,unsigned port,bool allow) {
    static const unsigned high[2]={~0u,~0u},low[2]={~0u,0x7fffffffu};
    static Condition c[2];
    static Filter f;
    unsigned id[2]={};
    memset(c,0,sizeof c); memset(&f,0,sizeof f);
    c[0].field=Protocol; c[0].value.type=1; c[0].value.u=protocol;
    c[1].field=local?LocalPort:RemotePort; c[1].value.type=2; c[1].value.u=port;
    f.name=f.text=APP_PREFIX_W;
    f.flags=allow?8:0;                                   // a permit that no other rule takes back
    f.layer=layer; f.sublayer=ours;
    f.weight.type=4; f.weight.p=allow?high:low;
    f.count=2; f.conditions=c;
    f.action=allow?0x1002:0x1001;
    return addFilter(engine,&f,0,id);
}
// Ports first..first+count-1, at our side or at the other. A rule for each: the radio takes no
// two conditions on one field (8032002a, seen in the car with 0.2.0).
static unsigned rule(const Guid &layer,unsigned protocol,bool local,unsigned first,unsigned count,bool allow) {
    unsigned e=0;
    for(unsigned i=0;i<count;i++) { const unsigned now=one(layer,protocol,local,first+i,allow); if(!e) e=now; }
    ihu_log(L"[wall] %s, protocol %u, %s port %u to %u: %x",allow?L"let":L"stop",protocol,local?L"own":L"far",first,first+count-1,e);
    return e;
}
static bool lets;                                         // our own rules are in force: only then others may be stopped
static unsigned open() {
    HANDLE d=LoadLibraryW(L"fwpuclnt.dll");
    DWORD (*start)(const wchar_t*,unsigned,void*,const Session*,HANDLE*)=0;
    DWORD (*addLayer)(HANDLE,const Layer*,void*)=0;
    if(d) {
        *(void**)&start=GetProcAddressW(d,L"FwpmEngineOpen0"); *(void**)&closeEngine=GetProcAddressW(d,L"FwpmEngineClose0");
        *(void**)&addLayer=GetProcAddressW(d,L"FwpmSubLayerAdd0"); *(void**)&addFilter=GetProcAddressW(d,L"FwpmFilterAdd0");
    }
    if(!start || !closeEngine || !addLayer || !addFilter) return 127;
    static Session s; static Layer l;
    s.name=s.text=l.name=l.text=APP_PREFIX_W; s.flags=1;
    unsigned e=start(0,10,0,&s,&engine);
    if(e) { engine=0; return e; }
    const unsigned t=GetTickCount();
    ours.b=(unsigned short)t; ours.c=(unsigned short)(t>>16);
    l.key=ours; l.weight=0xffff;
    return addLayer(engine,&l,0);
}
static void close() { if(engine) closeEngine(engine); engine=0; }
}
