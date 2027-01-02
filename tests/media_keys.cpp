#include "../src/media_keys.h"
#include <atomic>
#include <cassert>
#include <cstdio>
#include <thread>

using namespace media_keys;

static void bounded() {
    Bus bus{};
    assert(!bus.push(Wheel,3,0,bus.ticket()));
    const unsigned ticket=bus.activate();
    for(unsigned i=0;i<Queue::Capacity;i++) assert(bus.push(Wheel,3,i,ticket));
    assert(!bus.push(Wheel,4,Queue::Capacity,ticket));
    assert(bus.queues[Wheel].overflows()==1 && !bus.queues[Qt].overflows());
    assert(bus.push(Qt,5,1,ticket)); // an overloaded FDB input cannot block Qt
    Event event; Source source;
    unsigned count=0;
    while(bus.take(event,source)) {
        assert(event.ticket==ticket);
        if(source==Wheel) { assert(event.tick==count && event.key==3); ++count; }
        else assert(event.tick==1 && event.key==5);
    }
    assert(count==Queue::Capacity && bus.push(Wheel,4,100,ticket));
    assert(bus.take(event,source) && source==Wheel && event.key==4);
    bus.deactivate(); const unsigned again=bus.activate();
    assert(again!=ticket && !bus.push(Qt,3,101,ticket));
    // A producer was interrupted after its admission check on the previous
    // connection and finished publishing after the new connection began.
    assert(bus.queues[Qt].push({3,102,ticket}));
    assert(bus.push(Wheel,5,103,again));
    assert(bus.take(event,source) && source==Wheel && event.key==5 && event.ticket==again);
    assert(!bus.take(event,source));
    bus.deactivate(); assert(!bus.push(Wheel,1,104,bus.ticket()));

    Queue wrap{}; wrap.written=wrap.read=~0u-2;
    for(unsigned i=0;i<Queue::Capacity;i++) assert(wrap.push({4,i,1}));
    assert(!wrap.push({4,100,1}));
    for(unsigned i=0;i<Queue::Capacity;i++) { assert(wrap.peek(event) && event.tick==i); wrap.pop(); }
    assert(!wrap.peek(event));
}

static void concurrent() {
    Bus bus{}; const unsigned ticket=bus.activate();
    constexpr unsigned total=100000;
    std::atomic<unsigned> started{0};
    auto write=[&](Source source,unsigned key) {
        started.fetch_add(1);
        while(started.load()!=2) std::this_thread::yield();
        for(unsigned i=0;i<total;i++) {
            while(!bus.push(source,key,i,ticket)) std::this_thread::yield();
        }
    };
    std::thread wheel(write,Wheel,3),qt(write,Qt,5);
    unsigned got[Sources]={0,0}; Event event; Source source;
    while(got[Wheel]+got[Qt]<2*total) {
        if(!bus.take(event,source)) { std::this_thread::yield(); continue; }
        assert(event.ticket==ticket && event.key==(source==Wheel ? 3u : 5u));
        assert(event.tick==got[source]++);
    }
    wheel.join(); qt.join();
    assert(got[Wheel]==total && got[Qt]==total && bus.activity()==2*total && !bus.take(event,source));
    std::printf("media queue: %u concurrent publications, %u delivered in order\n",2*total,got[Wheel]+got[Qt]);
}

static void duplicates() {
    Deduper pair{};
    auto press=[&](Source source,unsigned key,unsigned tick) { return pair.accept({key,tick,1},source); };
    assert(press(Wheel,3,100) && !press(Qt,3,150));
    assert(press(Qt,3,200) && !press(Wheel,3,240));
    // Two quick taps from one source, followed by both of their echoes.
    pair.reset();
    assert(press(Wheel,3,200) && press(Wheel,3,270));
    assert(!press(Qt,3,280) && !press(Qt,3,320));
    assert(press(Qt,3,340));
    pair.reset();
    assert(press(Wheel,4,100) && press(Qt,5,101));
    assert(!press(Qt,4,150) && !press(Wheel,5,180));
    assert(press(Wheel,1,181) && press(Qt,1,181)); // an explicit Play is not a toggle
    pair.reset();
    assert(press(Wheel,3,100) && !press(Qt,3,400));
    assert(press(Qt,3,401) && press(Wheel,3,702));
    // Comparing signed tick differences preserves pairing across wrap and
    // when the older event from another producer was published later.
    pair.reset();
    assert(press(Wheel,3,~0u-20) && !press(Qt,3,40));
    pair.reset();
    assert(press(Qt,3,200) && !press(Wheel,3,190));
    pair.reset();
    assert(press(Wheel,3,191)); // no match from the previous session
}

static void qtPresses() {
    QtPresses keys{};
    assert(keys.tap(3,true,1) && keys.tap(4,true,1));
    assert(!keys.tap(3,false,1) && !keys.tap(4,false,1));
    assert(keys.tap(5,false,1)); // release-only notification
    assert(keys.tap(3,true,1) && keys.tap(4,true,1));
    assert(!keys.tap(3,false,3) && !keys.tap(4,false,3)); // both belong to the old session
    assert(keys.tap(3,false,3));
    assert(keys.tap(4,true,4)); // pressed while disconnected
    assert(!keys.tap(4,false,5));
    assert(keys.tap(5,true,5) && keys.tap(5,true,7)); // a new down supersedes an old one
    assert(!keys.tap(5,false,7));
}

int main() {
    bounded(); concurrent(); duplicates(); qtPresses();
    std::puts("media queue bounds, generations and dual-path deduplication: OK");
}
