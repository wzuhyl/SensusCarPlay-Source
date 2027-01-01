#pragma once
// Pictures on their way from the capture thread to the decoder. One thread puts,
// one takes, no locks. A picture that finds no room is left out and counted.
namespace projection {
template<unsigned Size> class Flow {
public:
    unsigned dropped=0;
    bool put(const unsigned char *data,unsigned n,unsigned tag=0) {
        const unsigned need=8+((n+3)&~3u),from=__atomic_load_n(&tail,__ATOMIC_ACQUIRE);
        unsigned at=head;
        // One place always stays free, so that full is not taken for empty.
        if(at>=from) {
            if(Size-at<need+8) {
                if(from<=need) { ++dropped; return false; }
                word(at)=0;                     // the rest of the ring is not used
                at=0;
            }
        } else if(from-at<=need) { ++dropped; return false; }
        word(at)=n;
        word(at+4)=tag;
        copyAligned(ring+at+8,data,(n+3)&~3u);
        __atomic_store_n(&head,at+need,__ATOMIC_RELEASE);
        return true;
    }
    const unsigned char *peek(unsigned &n,unsigned *tag=nullptr) {
        const unsigned to=__atomic_load_n(&head,__ATOMIC_ACQUIRE);
        if(tail==to) return nullptr;
        if(!word(tail)) { __atomic_store_n(&tail,0u,__ATOMIC_RELEASE); if(!to) return nullptr; }
        n=word(tail);
        if(tag) *tag=word(tail+4);
        return ring+tail+8;
    }
    void pop() { __atomic_store_n(&tail,tail+8+((word(tail)+3)&~3u),__ATOMIC_RELEASE); }
    unsigned waiting() const { const unsigned h=__atomic_load_n(&head,__ATOMIC_ACQUIRE),t=__atomic_load_n(&tail,__ATOMIC_ACQUIRE); return h>=t?h-t:Size-t+h; }
    void clear() { head=tail=dropped=0; }       // only while nobody uses it
private:
    alignas(8) unsigned char ring[Size];
    unsigned head,tail;
    unsigned &word(unsigned at) { return *(unsigned*)(ring+at); }
};
}
