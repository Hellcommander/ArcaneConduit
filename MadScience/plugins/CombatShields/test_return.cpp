#include "Guard.h"
#include "ReturnEnergy.h"
#include <cassert>
#include <thread>
using namespace CombatShields;
int main() {
    auto match=[](std::uint32_t id){return id==42;};
    assert(!MissileScope::sample(match));
    {
        MissileScope outer(42,40);
        assert(MissileScope::sample(match)==40);
        std::thread unrelated([&]{assert(!MissileScope::sample(match));});
        unrelated.join();
        { MissileScope nested; assert(!MissileScope::sample(match)); }
        { MissileScope other(7,50); assert(!MissileScope::sample(match)); }
        assert(MissileScope::sample(match)==40);
    }
    assert(!MissileScope::sample(match));
    const auto out=ReturnEnergy::afterImpact(100,40,100,80);
    assert(out.recovered==3.f);
    assert(ReturnEnergy::afterImpact(100,0,100,80).recovered==0);
    assert(ReturnEnergy::afterImpact(100,-1,100,80).recovered==0);
    assert(ReturnEnergy::afterImpact(100,NAN,100,80).recovered==0);
    assert(ReturnEnergy::afterImpact(100,INFINITY,100,80).recovered==0);
    assert(out.range==97 && out.damage==34);
    assert(std::abs(out.speed*out.speed/10000.f-.85f)<1e-6f);
    const auto repeat=ReturnEnergy::afterImpact(out.speed,out.damage,out.range,90);
    assert(repeat.recovered<out.recovered && repeat.recovered>0);
    assert(std::abs(repeat.range-95.95f)<1e-5f && repeat.damage<out.damage);
    assert(ReturnEnergy::afterImpact(5,0,0,10).range==0);
    assert(ReturnEnergy::afterImpact(5,0,50,50).range==50);
    assert(ReturnEnergy::afterImpact(5,0,50,60).range==50);
    assert(ReturnEnergy::afterImpact(5,0,100,0).range==85);
    for (int i=0;i<=1000;++i) {
        const float moved=i*.1f;
        const auto r=ReturnEnergy::afterImpact(10,20,100,moved);
        assert(r.range>=moved && r.range<=100);
        assert(std::abs((r.range-moved)-.85f*(100-moved))<1e-5f);
    }
    InventorySlots slots;
    auto one=slots.identify("CS",101,0);
    auto two=slots.identify("CS",102,0);
    assert(one!=two && slots.identify("CS",101,1)==one);
    Guard g;
    GuardFrame f{{{0,0,0},{1,0,0},{0,1,0},{0,0,1}}, {}, Mode::parry,true,true,{6,8.5f,0},true,"A"};
    V start{0,.5f,0}, v{0,-20,0}, dir{};
    {
        Guard ordinary;
        auto frame=f;
        for(auto mode:{Mode::passive,Mode::guard,Mode::parry}) {
            frame.mode=mode;
            frame.braced=mode!=Mode::passive;
            for(float damage:{40.f,0.f,80.f}) {
                ordinary.publish(frame);
                assert(ordinary.block({0,2,0},Strike::projectile,Guard::Clock::now(),damage));
                assert(!ordinary.block({0,2,0},Strike::projectile,Guard::Clock::now(),999.f));
                assert(ordinary.reaction({0,2,0},{}));
                std::optional<float> captured;
                bool returned=true;
                auto spentMode=ordinary.consume(&captured,nullptr,&returned);
                assert(!returned && captured && ordinary.snapshot().empty());
                Field capacitor;
                capacitor.block(spentMode,captured);
                assert(capacitor.charge==damage*(mode==Mode::passive?.0375f:.075f));
                assert(ordinary.consume(&captured)==Mode::idle && !captured);
            }
        }
        ordinary.publish(frame);
        assert(ordinary.block({0,2,0},Strike::melee,Guard::Clock::now(),80.f));
        std::optional<float> captured;
        assert(ordinary.consume(&captured)==Mode::spentParry && !captured);
    }
    auto fire=[&]{return g.redirect(start,v,.016f,dir,out);};
    auto t=Guard::Clock::now();
    f.parryLeft=.01f;
    g.publish(f,t);
    assert(!g.redirect(start,v,.016f,dir,out,t+std::chrono::milliseconds(12)));
    f.parryLeft=.18f;
    g.publish(f);
    assert(!g.redirect(start,v,.001f,dir,out));
    assert(!g.redirect(start,v*(-1),.016f,dir,out));
    assert(!g.redirect({.7f,.5f,0},v,.016f,dir,out));
    assert(!g.redirect(start,v,.016f,dir,out,Guard::Clock::now()+std::chrono::seconds(1)));
    assert(g.snapshot().empty());
    assert(fire() && !fire());
    assert((dir-V{.6f,.8f,0}).norm2()<1e-8f);
    std::optional<float> recovered;
    float left{};
    bool returned=false;
    const auto mode=g.consume(&recovered,&left,&returned);
    assert(returned);
    assert(mode==Mode::spentParry && recovered==3.f && left==75);
    Field field;
    field.advance(.01f,true);
    field.block(mode,recovered);
    assert(field.charge==3 && field.discharge()==0);
    assert(g.consume(&recovered)==Mode::idle && !recovered);
    field.advance(1,true);
    field.block(mode,ReturnEnergy::afterImpact(100,120,200,0).recovered);
    assert(field.discharge()==12 && field.charge==0);
    Field full;
    full.block(mode,0.f);
    assert(full.charge==0);
    full.block(mode,ReturnEnergy::afterImpact(100,1000,100,0).recovered);
    assert(full.charge==60);
    f.marker={-400,300.5f,0};
    for(int n=0;n<3;++n) {
        g.publish(f);
        assert(fire() && (dir-V{-.8f,.6f,0}).norm2()<1e-8f);
        assert(g.consume()==Mode::spentParry);
    }
    g.publish(f);
    assert(!fire() && g.block({0,2,0},Strike::projectile));
    assert(g.consume(&recovered)==Mode::spentParry && !recovered);
    g.reset();
    f.item="B";
    g.publish(f);
    std::atomic<int> wins{};
    auto attempt=[&]{ V aim{}; if(g.redirect(start,v,.016f,aim,out)) ++wins; };
    std::thread a(attempt),b(attempt);
    a.join(); b.join();
    assert(wins==1);
    assert(g.consume(&recovered)==Mode::spentParry && recovered==3.f);
    assert(g.consume(&recovered)==Mode::idle && !recovered);
    auto saved=g.snapshot();
    assert(saved.at("A")==0 && saved.at("B")==75);
    g.restore({});
    assert(!g.ready() && g.snapshot().empty());
    g.restore(saved);
    g.recover(80);
    assert(g.snapshot()==saved);
    for(int i=0;i<7;++i) g.recover(.5f);
    assert(g.snapshot().at("A")==28 && !g.snapshot().contains("B"));
    f.item="A";
    f.aimed=false;
    g.publish(f);
    assert(!fire());
    f.aimed=true;
    g.publish(f);
    assert(fire() && g.snapshot().at("A")==3);
}
