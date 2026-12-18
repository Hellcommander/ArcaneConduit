#include "Guard.h"
#include <cassert>
#include <thread>
#include <atomic>
#include <limits>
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
}
