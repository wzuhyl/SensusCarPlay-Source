#pragma once
// Our own addresses, for the phone, and whether somebody knocks at our door. After net.c of
// SensusAndroidAutoPlus by aaayd (GPL-3.0). The hotspot is made by another box in the car, so the phone may
// reach us only while the car has its internet through the radio, over Bluetooth: seen in the car, the private
// address the radio has then answers from the hotspot, the inner one never does. The report includes the local
// IPv4 addresses and their kind for connection diagnostics.
namespace places {
using u8=unsigned char; using U=unsigned;
enum { Most=4 };
static char ours[Most][16];
static U count,way,all;                                  // way: how many of them, the first ones, a phone may reach; all: changes with them
static U (*adapters)(void*,U*),(*links)(void*,U*,int);
static bool parse(const char *t,U &ip) {
    U out=0;
    for(U i=0;i<4;i++) {
        U v=0,d=0;
        for(;*t>='0' && *t<='9' && d<4;t++,d++) v=v*10+(U)(*t-'0');
        if(!d || v>255 || *t!=(i<3 ? '.' : 0)) return false;
        if(i<3) t++;
        out=out<<8|v;
    }
    ip=out;
    return out!=0;
}
static bool guests(U a) { return a>>24==10 || a>>16==0xc0a8 || a>>20==0xac1; }     // a private network
static bool inner(U a) { return a>>16==0xc612; }                                   // 198.18: between the car's own boxes
static void look() {
    static u8 b[16384]; static U seen;
    if(!adapters) { HANDLE d=LoadLibraryW(L"iphlpapi.dll"); if(d) { *(void**)&adapters=(void*)GetProcAddressW(d,L"GetAdaptersInfo"); *(void**)&links=(void*)GetProcAddressW(d,L"GetTcpTable"); } }
    U size=sizeof b,sum=1,any=0;
    count=way=0;
    if(!adapters || adapters(b,&size)) { all=0; return; }
    // Private ones first, those with a way out before the others; the car's inner network last
    for(int kind=0;kind<4;kind++) {
        int left=24;
        for(const u8 *a=b;a && left--;a=*(u8 *const*)(const void*)a) {
            U own=0,gate=0;
            const char *text=(const char*)a+0x1b0;
            if(!parse(text,own) || own>>24==127 || own>>16==0xa9fe) continue;
            parse((const char*)a+0x1d8,gate);
            const int k=inner(own) ? 3 : !guests(own) ? 2 : gate ? 0 : 1;
            if(k!=kind || count>=Most) continue;
            U n=0; while(n<15 && text[n]) { ours[count][n]=text[n]; n++; }
            ours[count++][n]=0;
            sum=sum*31+own;
            if(k<2) { ++way; any+=own*2654435761u; }
        }
    }
    all=any;
    if(sum!=seen) {
        seen=sum;
        ihu_log(L"[places] addresses of ours: %u, %u with a way out",count,way);
        for(U i=0;i<count;i++) {
            U a=0; parse(ours[i],a);
            wchar_t w[16]; U n=0;
            while(n<15 && ours[i][n]) { w[n]=(wchar_t)(unsigned char)ours[i][n]; n++; }
            w[n]=0;
            ihu_log(L"[places]   %u: %s %s",i,inner(a) ? L"inside the car" : guests(a) ? L"a private network" : L"another",w);
        }
    }
}
// Connections to our door that the radio knows of. begun: the phone gets through to us, our answer not back to it.
static void knocks(U port,U &begun,U &up) {
    static U t[1+5*256];
    U size=sizeof t;
    begun=up=0;
    if(!links || links(t,&size,0)) return;
    for(U i=0;i<t[0] && i<256;i++) {
        const U *r=t+1+5*i;                               // state, our address, our port, theirs, theirs
        if(((r[2]>>8&255)|(r[2]&255)<<8)!=port) continue;
        if(r[0]==4) ++begun; else if(r[0]==5) ++up;
    }
}
}
