#pragma once
// The Qt window and the FDB reader each have one input thread. Give each
// producer its own bounded queue, with the receiver as their only consumer.
namespace media_keys {
enum Source : unsigned { Wheel, Qt, Sources };
struct Event { unsigned key,tick,ticket; };

struct Queue {
    enum : unsigned { Capacity=64 };
    unsigned written,read,dropped;
    Event entries[Capacity];

    bool push(const Event &event) {
        const unsigned at=__atomic_load_n(&written,__ATOMIC_RELAXED);
        if(at-__atomic_load_n(&read,__ATOMIC_ACQUIRE)>=Capacity) {
            __atomic_add_fetch(&dropped,1u,__ATOMIC_RELAXED);
            return false;
        }
        entries[at%Capacity]=event;
        __atomic_store_n(&written,at+1,__ATOMIC_RELEASE);
        return true;
    }
    bool peek(Event &event) const {
        const unsigned at=__atomic_load_n(&read,__ATOMIC_RELAXED);
        if(at==__atomic_load_n(&written,__ATOMIC_ACQUIRE)) return false;
        event=entries[at%Capacity];
        return true;
    }
    void pop() {
        __atomic_store_n(&read,__atomic_load_n(&read,__ATOMIC_RELAXED)+1,__ATOMIC_RELEASE);
    }
    void discard() {
        __atomic_store_n(&read,__atomic_load_n(&written,__ATOMIC_ACQUIRE),__ATOMIC_RELEASE);
    }
    unsigned count() const { return __atomic_load_n(&written,__ATOMIC_ACQUIRE); }
    unsigned overflows() const { return __atomic_load_n(&dropped,__ATOMIC_RELAXED); }
};

// Only the current receiver admits inputs. An odd ticket names an active
// events session. A producer interrupted during a disconnect can publish its
// old event, but that event keeps its old ticket and is never sent to the next phone.
struct Bus {
    unsigned generation;
    Queue queues[Sources];

    unsigned ticket() const { return __atomic_load_n(&generation,__ATOMIC_ACQUIRE); }
    unsigned activate() {
        const unsigned before=ticket();
        if(before&1) return before;
        for(Queue &q:queues) q.discard();
        __atomic_store_n(&generation,before+1,__ATOMIC_RELEASE);
        return before+1;
    }
    void deactivate() {
        const unsigned before=ticket();
        if(before&1) __atomic_store_n(&generation,before+1,__ATOMIC_RELEASE);
        for(Queue &q:queues) q.discard();
    }
    bool push(Source source,unsigned key,unsigned tick,unsigned current) {
        if(source>=Sources || key<1 || key>6 || !(current&1) || ticket()!=current) return false;
        return queues[source].push({key,tick,current});
    }
    bool take(Event &event,Source &source) {
        const unsigned current=ticket();
        for(;;) {
            Event a{},b{};
            const bool wheel=queues[Wheel].peek(a),qt=queues[Qt].peek(b);
            if(!wheel && !qt) return false;
            source=wheel && (!qt || (int)(a.tick-b.tick)<=0) ? Wheel : Qt;
            event=source==Wheel ? a : b;
            queues[source].pop();
            if((current&1) && event.ticket==current) return true;
        }
    }
    unsigned activity() const { return queues[Wheel].count()+queues[Qt].count(); }
};

// Qt can report only the release. Track each media button independently,
// including releases still owed by a previous events session.
struct QtPresses {
    unsigned down,old,ticket;

    bool tap(unsigned key,bool pressed,unsigned current) {
        const unsigned bit=1u<<key;
        if(current!=ticket) { old|=down; down=0; ticket=current; }
        if(pressed) { old&=~bit; down|=bit; return true; }
        if(old&bit) { old&=~bit; return false; }
        const bool fresh=!(down&bit);
        down&=~bit;
        return fresh;
    }
};

// A car can give the same physical tap to both FDB and Qt. Pair at most one
// event from each source within the window, including when the inputs arrive
// in the opposite order. Quick successive taps from one source remain distinct.
struct Deduper {
    enum : int { Window=300, History=2*Queue::Capacity };
    struct Seen { unsigned key,tick; Source source; bool waiting; } recent[History];
    unsigned next;

    void reset() {
        next=0;
        for(Seen &s:recent) s.waiting=false;
    }
    bool accept(const Event &event,Source source) {
        // The explicit Play used when the driver selects CarPlay is separate
        // from a Play/Pause toggle. Only physical media taps are paired.
        if(event.key<3 || event.key>5) return true;
        for(unsigned i=0;i<History;i++) {
            Seen &s=recent[(next+i)%History];
            if(!s.waiting) continue;
            const int age=(int)(event.tick-s.tick);
            if(age>Window) { s.waiting=false; continue; }
            if(age>=-Window && s.key==event.key && s.source!=source) {
                s.waiting=false;
                return false;
            }
        }
        recent[next]={event.key,event.tick,source,true};
        next=(next+1)%History;
        return true;
    }
};
}
