#include "Guard.h"
#include <cassert>
#include <cstdio>
using namespace CombatShields;
static auto clearScene=[](V a,V b,std::thread::id){return Clearance::world(a,b,true,false,0);};
int main(){
    setbuf(stdout,nullptr);
    const Pose p{{0,.08f,0},{1,0,0},{0,1,0},{0,0,1}};
    const auto now=Guard::Clock::now();
    constexpr auto shot=Strike::projectile;
    const GuardFrame frame{p,{},Mode::guard,true,true,{},false,"A"};
    auto match=[](auto id){return id==42;};
    auto ray=[&](float x,float z,bool power){
        return trace(p,{x,1,z},{x,0,z},shot,power);
    };
    assert(ray(0,0,false)==Surface::plate);
    assert(ray(0,.20f,false)==Surface::plate); // top pane pixel (281,180)
    assert(ray(0,.20f,true)==Surface::plate);
    assert(ray(.24f,-.59f,false)==Surface::miss);
    assert(ray(.24f,-.59f,true)==Surface::field);
    assert(ray(.249f,-.635f,true)==Surface::miss);
    assert(ray(.39f,0,false)==Surface::miss && ray(.39f,0,true)==Surface::field);
    assert(trace(p,{0,0,0},{0,1,0},shot,true)==Surface::miss);
    auto check=[&](float x,float y,float vy,float history,bool power,bool expected){
        Guard g;
        auto f=frame;
        f.powered=power;
        g.publish(f,now);
        MissileScope s(42,40,{x,y,0},{0,vy,0},history);
        V a{},b{};
        assert(MissileScope::path({},a,b));
        bool hit=g.block({0,2,0},shot,now,MissileScope::sample(match));
        float load;
        Mode m=g.consume(nullptr,nullptr,nullptr,nullptr,&load);
        Field state;
        if(spent(m)) state.blockEffects(m,false,load);
        printf("x=%g vy=%g from=%g to=%g power=%d blocked=%d charge=%g heat=%g recovery=%g\n",
            x,vy,a.y,b.y,power,hit,g.chargeOf("A"),state.heat,state.recharge);
        assert(hit==spent(m) && g.chargeOf("A")== (hit?3.f:0.f));
        return hit==expected && (b-a).y*vy>=0;
    };
    assert(check(0,1,-10,0,true,true));
    assert(check(0,-.05f,-10,.7f,true,true)); // late gate, still in history
    assert(check(.39f,1,-10,0,true,true));
    assert(check(.50f,1,-10,0,true,false));
    assert(check(0,1,-10,0,false,false));
    assert(check(0,-1,10,0,true,false));
    auto parry=frame;
    parry.mode=Mode::parry; parry.aimed=true; parry.marker={0,5,0};
    parry.parryLeft=.10f;
    auto redirect=[&](Guard& g,int ms,float y=1.f){
        V aim{};
        return g.redirect(clearScene,{0,y,0},{0,-200,0},.01f,aim,ReturnEnergy::afterImpact(200,40,100,2),
                          now+std::chrono::milliseconds(ms));
    };
    Guard r;
    r.publish(parry,now);
    assert(!redirect(r,0,2.8f)); // beyond full 2 m step
    assert(redirect(r,95));
    assert(!r.block({0,2,0},shot,now+std::chrono::milliseconds(99),40.f));
    assert(r.consume()==Mode::spentParry && r.chargeOf("A")==3 && r.snapshot().at("A")==75);
    Guard b;
    b.publish(parry,now);
    assert(b.block({0,2,0},shot,now,40.f) && !redirect(b,1));
    assert(b.consume()==Mode::spentParry && b.chargeOf("A")==3 && b.snapshot().empty());
    Guard late;
    late.publish(parry,now);
    assert(!redirect(late,100));
    assert(late.block({0,2,0},shot,now+std::chrono::milliseconds(100),40.f));
    assert(late.consume()==Mode::spentGuard);
    // Translation-only reference: transform both ends into their respective
    // local frames. 6 cm lateral motion during a 10 ms, 70 cm inbound step.
    Pose first=p,last=p;
    first.origin.x=.49f; last.origin.x=.43f;
    V start{0,.68f,-.09f},end{0,-.02f,-.09f};
    auto rel=membraneCrossing(last.local(end),first.local(start)-last.local(end));
    assert(rel && trace(first,start,end,shot,true)==Surface::miss);
    assert(trace(last,start,end,shot,true)==Surface::field);
    printf("motion reference=%d first=miss last=field\n",rel);
    bool ok=check(0,.45f,10,.06f,true,false);
    ok=check(0,.45f,10,0,true,false) && ok;
    Guard order;
    order.publish(frame,now);
    {
        MissileScope outgoing(42,40,{0,.45f,0},{0,10,0},.06f);
        bool falseHit=order.block({0,2,0},shot,now,MissileScope::sample(match));
        ok=ok && !falseHit;
    }
    MissileScope real(42,80,{0,1,0},{0,-10,0},0);
    bool accepted=order.block({0,2,0},shot,now,MissileScope::sample(match));
    printf("subsequent 80 damage accepted=%d total charge=%g\n",accepted,order.chargeOf("A"));
    return ok && accepted && order.chargeOf("A")==6 ? 0 : 1;
}
