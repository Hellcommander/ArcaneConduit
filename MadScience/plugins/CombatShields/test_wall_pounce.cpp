#include "Guard.h"
#include "WallPounce.h"
#include <cassert>
using namespace CombatShields;
int main() {
    using WallPounce::Phase;
    using WallPounce::Clearance;
    int checks=0;
    auto ceiling=[&](float h){++checks;return h>.8f ? Clearance::blocked : Clearance::clear;};
    assert(WallPounce::kickArc(.7f,ceiling)==.7f && checks==1);
    checks=0;
    assert(WallPounce::kickArc(1.f,ceiling)==.55f && checks==2);
    checks=0;
    assert(!WallPounce::kickArc(2.f,ceiling) && checks==2);
    checks=0;
    assert(!WallPounce::kickArc(1.f,[&](float){++checks;return Clearance::unknown;}) && checks==1);
    assert(!WallPounce::kickArc(-1.f,ceiling) && checks==1);
    assert(WallPounce::clip(Phase::none,0,.1f)==0);
    assert(WallPounce::clip(Phase::approach,.2f,.5f)==0);
    assert(WallPounce::clip(Phase::approach,.35f,.5f)==15);
    assert(WallPounce::clip(Phase::rebound,.01f,.5f)==16);
    assert(WallPounce::clip(Phase::rebound,.21f,.5f)==0);
    assert(WallPounce::clip(Phase::missed,.01f,.5f)==0);
    assert(WallPounce::turn(3.f,-3.f,.1f)>3.f);
    assert(WallPounce::turn(0,2,.3f)==0 && WallPounce::turn(0,2,0)==2);
    Guard guard;
    auto now=Guard::Clock::now();
    for(float z:{1.25f,.72f}) {
        Pose p{{0,0,z},{1,0,0},{0,1,0},{0,0,1}};
        GuardFrame f{p,{0,-.5f,z},Mode::parry,true,true,{0,6,1},true,"shield"};
        guard.publish(f,now);
        assert(guard.springboard(now) && guard.ready());
        assert(!guard.springboard(now+std::chrono::milliseconds(151)));
        const V cat{1,1,0},foe{0,6,0};
        assert(WallPounce::presented(p,{0,-.3f,0},{0,1,0}));
        assert(!WallPounce::presented(p,{0,.3f,0},{0,1,0}));
        assert(!WallPounce::presented(p,{0,-.3f,0},{0,-1,0}));
        WallPounce::Choice choice;
        choice.consider(20,false,p,cat,foe);
        Pose npc=p; npc.origin.x=1;
        choice.consider(42,true,npc,cat,foe);
        choice.consider(51,false,p,cat,foe);
        assert(choice.owner==42 && choice.right && choice.point);
        assert(WallPounce::rebound(npc,*choice.point,foe));
        assert(!WallPounce::rebound(p,*choice.point,foe));
        auto pad=WallPounce::approach(p,cat,foe);
        assert(pad && pad->y>.1f && pad->y<.32f);
        auto land=WallPounce::rebound(p,*pad,foe);
        assert(land && land->y>5.45f && land->y<5.55f);
        assert(!WallPounce::approach(p,{0,-1,0},foe));
        assert(!WallPounce::approach(p,cat,{0,-4,0}));
        assert(!WallPounce::approach(p,cat,{0,10,0}));
        assert(!WallPounce::approach(p,{5,1,0},foe));
        p.origin.x+=.3f;
        assert(!WallPounce::rebound(p,*pad,foe));
        assert(guard.snapshot().empty() && guard.ready());
        f.braced=false;
        guard.publish(f,now);
        assert(!guard.springboard(now));
        guard.reset();
        assert(!guard.springboard(now));
    }
}
