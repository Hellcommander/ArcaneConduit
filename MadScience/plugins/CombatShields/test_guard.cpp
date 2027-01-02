#include "Guard.h"
#include <cassert>
#include <thread>
#include <atomic>
#include <limits>
#include <string_view>
using namespace CombatShields;
int main(){
    const Pose p{{0,.25f,1.25f},{1,0,0},{0,1,0},{0,0,1}};
    const V source{0,5,1.25f}, chest{0,0,1.25f};
    const auto shot=Strike::projectile, melee=Strike::melee;
    assert(trace(p,source,chest,shot,true)==Surface::plate);
    assert(trace(p,chest,source,shot,true)==Surface::miss);
    assert(trace(p,source,{0,1,1.25f},shot,true)==Surface::miss);
    Pose edge=p;edge.origin.x=.39f;
    assert(trace(edge,source,chest,shot,true)==Surface::field);
    assert(trace(edge,source,chest,shot,false)==Surface::miss);
    assert(trace(edge,source,chest,melee,true)==Surface::miss);
    edge.origin.x=.50f;
    assert(trace(edge,source,chest,shot,true)==Surface::miss);
    assert(trace(p,{0,5,.22f},{0,0,.22f},shot,true)==Surface::miss);
    assert(trace(p,source,{0,0,NAN},shot,true)==Surface::miss);
    Pose turned{{.25f,0,1.25f},{0,-1,0},{1,0,0},{0,0,1}};
    assert(trace(turned,{5,0,1.25f},chest,shot,true)==Surface::plate);
    assert(trace(turned,source,chest,shot,true)==Surface::miss);
    Guard g;
    const auto now=Guard::Clock::now();
    GuardFrame f{p,chest,Mode::guard,true,true};
    {
        Field field;
        Guard probe;
        field.advance(.016f,true);
        field.advance(5.f,true);
        assert(field.mode(true)==Mode::guard);
        for(auto kind:{shot,melee}) {
            field.advance(5.f,true,true);
            auto held=f;
            held.mode=field.defensiveMode(true);
            held.parryLeft=field.parry;
            assert(held.mode==Mode::parry);
            probe.publish(held,now);
            assert(!probe.block({0,-5,1.25f},kind,now));
            assert(probe.block(source,kind,now+std::chrono::milliseconds(140)));
            auto result=probe.consume();
            assert(result==Mode::spentParry);
            field.blockEffects(result,kind==melee);
            field.advance(.001f,true,true);
            assert(field.mode(true)==Mode::idle);
            field.advance(field.recharge+.01f,true,true);
            assert(field.mode(true)==Mode::parry);
            probe.publish(held,now);
            assert(!probe.block(source,kind,now+std::chrono::milliseconds(151)));
        }
        field.advance(.01f,false,true);
        assert(field.mode(true)==Mode::passive && field.parry==0);
        field.advance(.01f,true,true);
        field.addHeat(100);
        field.advance(.01f,true,true);
        assert(field.defensiveMode(true)==Mode::guard);
        assert(field.mode(false)==Mode::idle);
    }
    {
        Guard probe;
        BlockDecision info;
        auto check=[&](const char* reason,V start,bool expected=false,int ms=0) {
            const bool caught=probe.block(start,shot,now+std::chrono::milliseconds(ms),40.f,&info);
            assert(caught==expected && std::string_view(info.reason)==reason);
            assert(!info.sampled && info.from.y==start.y && info.to.z==chest.z);
        };
        auto frame=f;
        probe.publish(frame,now);
        check("stale",source,false,151);
        check("direction",{0,-1,1.25f});
        check("caught",source,true);
        assert(info.surface==Surface::plate && info.powered && info.braced);
        check("spent",source);
        assert(info.surface==Surface::miss && probe.consume()==Mode::spentGuard);
        frame.pose=edge;
        probe.publish(frame,now);
        check("geometry",source);
        frame.pose.origin.x=.39f;
        probe.publish(frame,now);
        check("caught",source,true);
        assert(info.surface==Surface::field && probe.consume()==Mode::spentGuard);
        frame.powered=false;
        probe.publish(frame,now);
        check("unpowered",source);
        frame.mode=Mode::idle;
        probe.publish(frame,now);
        check("idle",source);
        probe.reset();
        probe.publish(f,now);
        MissileScope missile(42,40,{0,1,1.25f},{0,-10,0},.25f);
        const auto damage=MissileScope::sample([](auto id){return id==42;});
        // A matched projectile overrides even an attacker behind the player.
        assert(probe.block({0,-1,1.25f},shot,now,damage,&info));
        assert(info.sampled && info.from.y==1.25f && info.to.y==0);
        assert(info.surface==Surface::plate && probe.consume()==Mode::spentGuard);
    }
    g.publish(f,now);
    assert(!g.block(source,shot,now+std::chrono::milliseconds(151)));
    assert(!g.block({0,-1,1.25f},shot,now));
    assert(g.reaction(source,chest,now));
    assert(!g.reaction(source,{0,0,-10},now));
    std::atomic<int> count{};
    std::thread threads[12];
    for(auto& t:threads)t=std::thread([&](){if(g.block(source,shot,now))++count;});
    for(auto& t:threads)t.join();
    assert(count==1);
    g.publish(f,now);
    assert(!g.block(source,shot,now));
    assert(g.consume()==Mode::spentGuard && !g.block(source,shot,now));
    Field state;
    state.braced=true; state.lockout=2;state.heat=94;
    f.mode=state.defensiveMode(true); f.powered=false;
    g.publish(f,now);
    assert(!g.block(source,shot,now) && g.block(source,melee,now));
    state.block(g.consume());
    assert(state.charge==0 && state.heat==94 && state.lockout==2 && state.defensiveMode(true)==Mode::idle);
    g.reset();
    assert(!g.block(source,melee,now) && g.consume()==Mode::idle);

    f.mode=Mode::guard;
    f.powered=true;
    const auto catchLoad=[&](const Pose& pose,std::optional<float> damage) {
        f.pose=pose;
        g.publish(f,now);
        assert(g.block(source,shot,now,damage));
        float load{};
        assert(g.consume(nullptr,nullptr,nullptr,nullptr,&load)==Mode::spentGuard);
        return load;
    };
    const float light=catchLoad(p,8.f);
    const float standard=catchLoad(p,40.f);
    const float heavy=catchLoad(p,120.f);
    edge.origin.x=.39f;
    const float projected=catchLoad(edge,120.f);
    assert(light<standard && standard==1.f && heavy==1.5f && projected==1.875f);
    assert(catchLoad(edge,1000.f)==2.1875f);
    assert(catchLoad(p,std::nullopt)==1.f && catchLoad(p,0.f)==1.f);
    assert(catchLoad(p,std::numeric_limits<float>::quiet_NaN())==1.f);

    Field backed, projectedField;
    backed.blockEffects(Mode::spentGuard,false,heavy);
    projectedField.blockEffects(Mode::spentGuard,false,projected);
    assert(backed.recharge>.65f && backed.recharge<projectedField.recharge);
    assert(backed.heat>28.8f && backed.heat<projectedField.heat);
    projectedField.advance(projectedField.recharge,true);
    projectedField.blockEffects(Mode::spentGuard,false,projected);
    assert(projectedField.lockout==0.f);
    projectedField.advance(projectedField.recharge,true);
    projectedField.blockEffects(Mode::spentGuard,false,projected);
    assert(projectedField.lockout>0.f);
}
