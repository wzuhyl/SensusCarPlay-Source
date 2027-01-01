// The request for the whole screen, with a car that loses some
#include <cassert>
#include <cstdio>
#include <initializer_list>
#include "../src/full.h"
#include "../src/reconnect.h"
int main() {
    for(unsigned start:{0u,1000u,0xfffffe00u}) {
        PendingConnect p{};
        p.request(start,false,50);
        assert(!p.ready(start+49) && p.ready(start+50) && !p.expired(start+50));
        for(unsigned t=50;t<PendingConnect::Most;t+=100) {
            assert(!p.expired(start+t));
            p.request(start+t,true,100);
        }
        assert(p.air && p.expired(start+PendingConnect::Most));
        p.clear(); assert(!p.ready(start+5000));
        p.request(start+5000,false,20);
        assert(!p.expired(start+5020) && p.ready(start+5020) && !p.air);
    }
    for(unsigned start:{1000u,0xfffffe00u}) for(unsigned lost=0;lost<8;lost++) {     // also where the clock begins anew
        FullScreen f; f.opened(start);
        unsigned asks=0,t=0; bool full=false;
        for(;t<30000 && !full;t+=20) if(f.ask(start+t) && asks++==lost) { full=true; f.there(); }
        assert(full && asks==lost+1 && t<=500+2000*lost+40);
        for(;t<60000;t+=20) assert(!f.ask(start+t));     // and then it is left alone: Home works
    }
    FullScreen f; f.opened(0); unsigned n=0; for(unsigned t=0;t<60000;t+=20) n+=f.ask(t); assert(n==8);      // it never does: an end
    f.touched(60000); assert(f.ask(60000) && !f.ask(60020) && f.ask(62000));
    f.begins(62010); assert(!f.ask(65000) && !f.stuck(65000) && f.stuck(68100) && f.ask(68100)); f.begins(68200); f.ends(); assert(!f.stuck(90000) && f.ask(90000));
    f.there(); assert(!f.ask(99000));
    // A touch while the car has not said that a move is over
    f.begins(100000); f.touched(100100); assert(f.ask(100100)); f.there();
    // A phone comes: once the app is in its tile it is asked for, soon after; long afterwards it is left alone
    f.came(200000); assert(!f.ask(203000) && f.ask(203500)); f.there(); assert(!f.ask(204000) && !f.ask(206000)); f.came(300000); assert(!f.ask(308100) && !f.ask(309000));
    puts("OK");
}
