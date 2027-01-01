#pragma once
// Sockets: the radio's ws2.dll, or those of the test's computer. Over IPv6 on the cable, over IPv4
// through the car's hotspot.
#ifdef HOST
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#endif
namespace sock {
using S=long;
enum : long { None=-1 };
struct Address { alignas(4) unsigned char b[28]; };       // sockaddr_in6
static bool four;                                         // IPv4: set before the first socket
static unsigned size() { return four ? 16 : 28; }
// From the same machine?
static bool same(const Address &a,const Address &b) { return four ? !memcmp(a.b+4,b.b+4,4) : !memcmp(a.b+8,b.b+8,16); }
static void setPort(Address &a,unsigned port) { a.b[2]=(unsigned char)(port>>8); a.b[3]=(unsigned char)port; }
#ifdef HOST
static int fault() { return errno; }
static bool start() { return true; }
static S raw(bool udp) { return ::socket(four?AF_INET:AF_INET6,udp?SOCK_DGRAM:SOCK_STREAM,0); }
#ifdef __APPLE__
static Address any() { Address a={}; a.b[0]=(unsigned char)size(); a.b[1]=four?AF_INET:AF_INET6; return a; }
#else
static Address any() { Address a={}; a.b[0]=four?AF_INET:AF_INET6; return a; }
#endif
static void close(S s) { if(s!=None) ::close((int)s); }
static bool bind(S s,const Address &a) { int one=1; ::setsockopt((int)s,SOL_SOCKET,SO_REUSEADDR,&one,4); return !::bind((int)s,(const sockaddr*)a.b,size()); }
static bool listen(S s) { return !::listen((int)s,4); }
static S accept(S s,Address &a) { socklen_t n=28; return ::accept((int)s,(sockaddr*)a.b,&n); }
static int receive(S s,void *to,unsigned n) { return (int)::recv((int)s,to,n,0); }
static int put(S s,const void *p,unsigned n) { return (int)::send((int)s,p,n,0); }
static int receiveFrom(S s,void *to,unsigned n,Address &a) { socklen_t k=28; return (int)::recvfrom((int)s,to,n,0,(sockaddr*)a.b,&k); }
static int sendTo(S s,const void *p,unsigned n,const Address &a) { return (int)::sendto((int)s,p,n,0,(const sockaddr*)a.b,size()); }
static void room(S s) { int n=65536; ::setsockopt((int)s,SOL_SOCKET,SO_RCVBUF,&n,4); }
static void direct(S s) { int one=1; ::setsockopt((int)s,IPPROTO_TCP,TCP_NODELAY,&one,4); }
static bool blocking(S s,bool on) { const int f=::fcntl((int)s,F_GETFL); return f>=0 && !::fcntl((int)s,F_SETFL,on ? f&~O_NONBLOCK : f|O_NONBLOCK); }
static bool full() { return errno==EAGAIN || errno==EWOULDBLOCK; }
static bool takes(S s,unsigned ms) { fd_set set; FD_ZERO(&set); FD_SET((int)s,&set); timeval t={(time_t)(ms/1000),(suseconds_t)(ms%1000*1000)}; return ::select((int)s+1,0,&set,0,&t)>0; }
// ready[i] is set for each socket that has something. 0: nothing came.
static int wait(const S *list,unsigned count,unsigned char *ready,unsigned ms) {
    fd_set set; FD_ZERO(&set); int top=0;
    for(unsigned i=0;i<count;i++) { ready[i]=0; if(list[i]!=None) { FD_SET((int)list[i],&set); if(list[i]>top) top=(int)list[i]; } }
    timeval t={(time_t)(ms/1000),(suseconds_t)(ms%1000*1000)};
    const int n=::select(top+1,&set,0,0,&t);
    if(n>0) for(unsigned i=0;i<count;i++) ready[i]=list[i]!=None && FD_ISSET((int)list[i],&set);
    return n;
}
#else
static struct {
    int (*startup)(WORD,void*);
    unsigned (*open)(int,int,int);
    int (*bind)(unsigned,const void*,int);
    int (*listen)(unsigned,int);
    unsigned (*accept)(unsigned,void*,int*);
    int (*connect)(unsigned,const void*,int);
    int (*recv)(unsigned,void*,int,int);
    int (*send)(unsigned,const void*,int,int);
    int (*from)(unsigned,void*,int,int,void*,int*);
    int (*to)(unsigned,const void*,int,int,const void*,int);
    int (*close)(unsigned);
    int (*select)(int,void*,void*,void*,const void*);
    int (*control)(unsigned,long,unsigned*);
    int (*option)(unsigned,int,int,const void*,int);
    int (*error)();
    int (*state)(unsigned,int,int,void*,int*);
} api;
static int fault() { return api.error ? api.error() : 0; }
static bool start() {
    static unsigned char data[1024];
    HANDLE w=LoadLibraryW(L"ws2.dll");
    const struct { void **to; const wchar_t *name; } want[]={
        {(void**)&api.startup,L"WSAStartup"},{(void**)&api.open,L"socket"},{(void**)&api.bind,L"bind"},{(void**)&api.listen,L"listen"},
        {(void**)&api.accept,L"accept"},{(void**)&api.connect,L"connect"},{(void**)&api.recv,L"recv"},{(void**)&api.send,L"send"},
        {(void**)&api.from,L"recvfrom"},{(void**)&api.to,L"sendto"},{(void**)&api.close,L"closesocket"},{(void**)&api.select,L"select"},
        {(void**)&api.control,L"ioctlsocket"},{(void**)&api.option,L"setsockopt"},{(void**)&api.error,L"WSAGetLastError"},{(void**)&api.state,L"getsockopt"}};
    for(auto &f:want) if(!w || !(*f.to=GetProcAddressW(w,f.name))) { ihu_log(L"[net] ws2.dll has no %s",f.name); return false; }
    const int e=api.startup(0x0202,data);
    if(e) ihu_log(L"[net] sockets: %d",e);
    return !e;
}
static S raw(bool udp) { return (S)api.open(four?2:23,udp?2:1,udp?17:6); }
static Address any() { Address a={}; a.b[0]=four?2:23; return a; }
static void close(S s) { if(s!=None) api.close((unsigned)s); }
static bool bind(S s,const Address &a) { return !api.bind((unsigned)s,a.b,(int)size()); }
static bool listen(S s) { return !api.listen((unsigned)s,4); }
static S accept(S s,Address &a) { int n=28; return (S)api.accept((unsigned)s,a.b,&n); }
static int receive(S s,void *to,unsigned n) { return api.recv((unsigned)s,to,(int)n,0); }
static int put(S s,const void *p,unsigned n) { return api.send((unsigned)s,p,(int)n,0); }
static int receiveFrom(S s,void *to,unsigned n,Address &a) { int k=28; return api.from((unsigned)s,to,(int)n,0,a.b,&k); }
static int sendTo(S s,const void *p,unsigned n,const Address &a) { return api.to((unsigned)s,p,(int)n,0,a.b,(int)size()); }
static void room(S s) { const int n=65536; if(s!=None) api.option((unsigned)s,0xffff,0x1002,&n,4); }
static void direct(S s) { const int one=1; api.option((unsigned)s,6,1,&one,4); }
struct Set { unsigned count,s[64]; };
static bool blocking(S s,bool on) { unsigned no=!on; return !api.control((unsigned)s,(long)0x8004667e,&no); }
static bool full() { return fault()==10035; }
static bool takes(S s,unsigned ms) { Set set={1,{(unsigned)s}}; const int t[2]={(int)(ms/1000),(int)(ms%1000*1000)}; return api.select(0,0,&set,0,t)>0; }
static int wait(const S *list,unsigned count,unsigned char *ready,unsigned ms) {
    Set set; set.count=0;
    for(unsigned i=0;i<count;i++) { ready[i]=0; if(list[i]!=None && set.count<64) set.s[set.count++]=(unsigned)list[i]; }
    if(!set.count) { Sleep(ms); return 0; }
    const int t[2]={(int)(ms/1000),(int)(ms%1000*1000)};
    const int n=api.select(0,&set,0,0,t);
    if(n>0) for(unsigned i=0;i<count;i++) for(unsigned k=0;k<set.count;k++) if(list[i]!=None && set.s[k]==(unsigned)list[i]) ready[i]=1;
    return n;
}
// A connection that is given up after a while. Leaves by one of our own ports, which the firewall knows.
static S connect(const Address &to,unsigned from,unsigned ms) {
    const bool v4=to.b[0]==2;                             // on the cable the phone may have only such an address
    const int length=v4 ? 16 : 28;
    const S s=(S)api.open(v4?2:23,1,6);
    if(s==None) return None;
    Address a={};
    a.b[0]=v4?2:23;
    setPort(a,from);
    unsigned on=1;
    if(api.bind((unsigned)s,a.b,length)) { close(s); return None; }
    api.control((unsigned)s,(long)0x8004667e,&on);
    if(api.connect((unsigned)s,to.b,length)) {
        const int e=fault();
        Set done={1,{(unsigned)s}},bad={1,{(unsigned)s}};
        const int t[2]={(int)(ms/1000),(int)(ms%1000*1000)};
        if(e!=10035) { ihu_log(L"[net] connect: %d",e); close(s); return None; }
        const int n=api.select(0,0,&done,&bad,t);
        int why=0,size=4;
        if(n>0) api.state((unsigned)s,0xffff,0x1007,&why,&size);
        if(n<=0 || !done.count || why) { ihu_log(L"[net] connect: %s %d",n>0?L"refused":L"no answer",why); close(s); return None; }
    }
    on=0;
    api.control((unsigned)s,(long)0x8004667e,&on);
    return s;
}
#endif
// A phone that stops reading must not block the receiver thread that also watches for silence and Stop.
enum : unsigned { PutMost=2000 };
static bool putAll(S s,const void *p,unsigned n) {
    const unsigned char *b=(const unsigned char*)p;
    if(!blocking(s,false)) return false;
    const unsigned began=GetTickCount();
    while(n) {
        const unsigned elapsed=GetTickCount()-began;
        if(elapsed>=PutMost) break;
        const int k=put(s,b,n);
        if(k>0) { b+=k; n-=(unsigned)k; continue; }
        if(!k || !full()) break;
        const unsigned waited=GetTickCount()-began;
        if(waited>=PutMost || !takes(s,PutMost-waited)) break;
    }
    return blocking(s,true) && !n;
}
static S door(unsigned port,bool udp) {
    const S s=raw(udp);
    if(s==None) return None;
    Address a=any();
    setPort(a,port);
    if(!bind(s,a) || (!udp && !listen(s))) { close(s); return None; }
    return s;
}
}
