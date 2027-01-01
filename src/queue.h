#pragma once
#include "h264.h"
// Reader of the picture queue between the receiver and the app (shared.h). The layout is
// that of the factory CarPlay queue: magic, write position, four spare words, then a ring.
// A picture is two records, each a length and data padded to four bytes: 8 bytes of time,
// then the H.264 parts, each with its length in front. They are handed on as Annex B.
//
// It never writes and takes no lock. The writer moves the write position past a
// record only after its data, so a chain of records that ends at a position seen
// one poll earlier is complete. Anything else is dropped and searched anew.
namespace projection {
class Queue {
public:
    enum : unsigned { Magic=0x11435612, Capacity=0x200000, Header=0x18, Total=Capacity+Header };
    enum Result { Wait, Ready };
    unsigned lost=0,tag=0;
    void attach(const void *memory) {
        head=(const unsigned*)memory;
        ring=(const unsigned char*)memory+Header;
        lost=tag=0;
        resync();
    }
    void detach() { head=nullptr; }
    unsigned field(unsigned i) const { return head ? load(i) : 0; }
    bool attached() const { return head!=nullptr; }
    bool valid() const { return head && load(0)==Magic && load(1)<=Capacity && !(load(1)&3); }
    // Call at a steady pace, some milliseconds apart.
    void poll(unsigned now) {
        clock=now;
        if(!valid()) return;
        limit=seen;
        seen=load(1)%Capacity;
    }
    // Copies the next picture into out. Needs room for a whole ring.
    Result next(unsigned char *out,unsigned &size) {
        if(!valid()) return Wait;
        unsigned n=0;
        int state=measure(cursor,distance(cursor,limit),n);
        if(state==0) {
            // Not complete. If that lasts, the position is no longer a record.
            if(cursor==limit) stuck=clock;
            else if(clock-stuck>500) { ++lost; resync(); }
            return Wait;
        }
        if(state<0) { ++lost; resync(); return Wait; }
        const unsigned layout=word(cursor+4);
        copy(out,(cursor+16)%Capacity,n);
        // The writer came round while this was being copied.
        unsigned again=0;
        if(measure(cursor,16+pad(n),again)<=0 || again!=n || word(cursor+4)!=layout) { ++lost; resync(); return Wait; }
        if(!startCodes(out,n,n)) { ++lost; resync(); return Wait; }
        size=n;
        tag=layout;
        cursor=(cursor+16+pad(n))%Capacity;
        stuck=clock;
        return Ready;
    }
    // Goes back to the newest picture in the ring that decoding can start from
    // and returns how many pictures there are from it on, or zero.
    // Old data stays there until it is overwritten. key: a picture without its
    // own settings will do, because the caller has them already.
    unsigned rewind(bool key) {
        if(!valid()) return 0;
        const unsigned end=limit;
        unsigned best=0,pictures=0,found=0;
        for(unsigned at=0;at<Capacity;at+=4) {
            unsigned n=0,left=distance(at,end);
            if(!left || (found && left>=best) || measure(at,left,n)<=0) continue;
            unsigned char start[96];
            unsigned len=n<sizeof start?n:(unsigned)sizeof start;
            copy(start,(at+16)%Capacity,len);
            if(!startCodes(start,len,n)) continue;
            unsigned mask=inspect(start,len).mask;
            if(!(mask&NalSps) && !(key && (mask&NalKey))) continue;
            unsigned p=at;
            int state=1;
            pictures=0;
            while(left && (state=measure(p,left,n))>0) {
                p=(p+16+pad(n))%Capacity;
                left-=16+pad(n);
                ++pictures;
            }
            if(state<=0) continue;
            best=distance(at,end); cursor=at; found=pictures;
        }
        if(found) stuck=clock;
        return found;
    }
    void resync() { cursor=limit=seen=valid()?load(1)%Capacity:0; stuck=clock; }
private:
    const unsigned *head=nullptr;
    const unsigned char *ring=nullptr;
    unsigned cursor=0,limit=0,seen=0,clock=0,stuck=0;
    static unsigned pad(unsigned n) { return (n+3)&~3u; }
    static unsigned distance(unsigned from,unsigned to) { return to>=from?to-from:to+Capacity-from; }
    unsigned load(unsigned i) const { return __atomic_load_n(head+i,__ATOMIC_ACQUIRE); }
    unsigned word(unsigned at) const { return __atomic_load_n((const unsigned*)(ring+at%Capacity),__ATOMIC_RELAXED); }
    void copy(unsigned char *out,unsigned at,unsigned n) const {
        using Word=unsigned __attribute__((may_alias));
        for(;n>=4;n-=4,out+=4,at+=4) *(Word*)out=word(at);
        if(n) { unsigned w=word(at); for(unsigned i=0;i<n;i++) out[i]=(unsigned char)(w>>(8*i)); }
    }
    // 1: a complete picture of n bytes at this place, 0: not yet, -1: not a picture.
    int measure(unsigned at,unsigned available,unsigned &n) const {
        if(available<4) return 0;
        if(word(at)!=8) return -1;
        if(available<20) return 0;
        n=word(at+12);
        if(n<5 || n>Capacity-20) return -1;
        if(available<16+pad(n)) return 0;
        const unsigned first=word(at+16),length=__builtin_bswap32(first);
        if((!length || length>n-4) && (first&0xffffff)!=0x010000) return -1;
        return 1;
    }
};
}
