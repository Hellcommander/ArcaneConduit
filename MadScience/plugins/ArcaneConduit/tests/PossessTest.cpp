#include "../src/Possess.h"
#include <cassert>
#include <cstdio>

int main() {
    using namespace ARC::Possess;
    assert(Eligible(true,false,false,""));
    assert(Eligible(false,true,false,""));
    for (int i=1; i<=400; ++i) {
        char id[32]{};
        std::snprintf(id,sizeof id,"aaXM_XenoSlotREF%03d",i);
        assert(Eligible(false,false,true,id));
        assert(!Eligible(false,false,false,id));
    }
    for(auto id: {"", "Follower", "aaXM_XenoSlotREF000", "aaXM_XenoSlotREF401",
                 "aaXM_XenoSlotREF0Z1","aaXM_XenoSlotREF1","aaXM_XenoSlotREF001x"})
        assert(!Eligible(false,false,true,id));
    assert(Duration(0,1)==50 && Duration(1,1)==50 && Duration(3,1.5f)==105);
    actor.store(0xff001234u);
    left=Duration(1,1);
    Tick(49.5f,true);
    assert(actor.load()==0xff001234u && left==.5f);
    Tick(.5f,true);
    assert(!actor.load() && !left);
    actor.store(42);
    left=70;
    Tick(.01f,false);
    assert(!actor.load() && !left);
    constexpr unsigned host=0xff001234u;
    auto bind=[] {
        Reset();
        actor.store(host);
        left=30;
        anchor.Track(host,17,1,2,3);
    };
    bind();
    Retire(host+1);
    assert(actor.load()==host && !pending.body);
    anchor.Track(host,17,5,6,7);
    anchor.Track(host,17,NAN,0,0);
    Retire(host);
    assert(!actor.load() && !left && !anchor.body && pending.body==host);
    assert(!pending.Ready(17,true,.55f));
    assert(pending.Ready(17,false,.1f));
    assert(pending.x==5 && pending.y==6 && pending.z==7);
    assert(!pending.Ready(17,false,.1f));
    bind();
    Retire(host);
    assert(!pending.Ready(18,false,.1f) && !pending.body);
    bind();
    Retire(host);
    assert(!pending.Ready(17,true,1.3f) && !pending.body);
    bind();
    Retire(host);
    Reset();
    assert(!pending.Ready(17,false,.1f));
    bind();
    Tick(30,true);
    Retire(host);
    assert(!actor.load() && !pending.body);
    actor.store(44); // ordinary companion without an owned summon ticket
    Retire(44);
    assert(actor.load()==44 && !pending.body);
    Reset();
    std::array<unsigned,8> slots{0,1,2,3,4,5,6,7};
    Assign(slots,2,5,10);
    assert(slots[2]==5 && slots[5]==2);
    Assign(slots,2,10,10);
    Assign(slots,8,1,10);
    Assign(slots,2,11,10);
    assert(slots[2]==10 && slots[1]==1);
    Assign(slots,2,9,10);
    assert(slots[2]==9);
    std::puts("Favorites swap, clear, invalid indices and reassign passed");
    std::puts("Possess eligibility, scaling, timers, summon exit and cancellation passed");
}
