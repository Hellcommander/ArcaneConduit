#include "Guard.h"
#include "ReturnEnergy.h"
#include <cassert>
#include <thread>
using namespace CombatShields;
static auto clearScene=[](V a,V b,std::thread::id){return Clearance::world(a,b,true,false,0);};
int main() {
    {
        Field timer;
        timer.advance(.01f,true);
        assert(timer.parry==.30f);
        timer.advance(.299f,true);
        assert(timer.mode(true)==Mode::parry);
        timer.advance(.002f,true);
        assert(timer.mode(true)==Mode::guard);
        GuardFrame frame{{{0,0,0},{1,0,0},{0,1,0},{0,0,1}}, {}, Mode::parry,true,true,{6,10,0},true,"grenade"};
        auto check=[&](V pos,V velocity,bool grenade,int elapsed) {
            Guard guard;
            const auto now=Guard::Clock::now();
            frame.parryLeft=.10f; // refreshed 200 ms into the window
            guard.publish(frame,now);
            V aim{};
            auto energy=ReturnEnergy::afterImpact(10,40,100,10);
            bool caught=guard.redirect(clearScene,pos,velocity,.01f,aim,energy,now+std::chrono::milliseconds(elapsed),grenade);
            if (caught) assert(aim.x>0 && aim.y>0 && guard.chargeOf("grenade")==3.f);
            return caught;
        };
        assert(check({0,1.8f,0},{0,-10,0},true,99));
        // Entry takes five milliseconds. One remaining millisecond is too short.
        assert(!check({0,2.05f,0},{0,-10,0},true,99));
        assert(check({0,2.05f,0},{0,-10,0},true,93));
        assert(!check({0,1.8f,0},{0,-10,0},true,101));
        assert(!check({0,1.8f,0},{0,-10,0},false,99));
        assert(!check({0,2.2f,0},{0,-10,0},true,99));
        assert(!check({0,-1,0},{0,-10,0},true,99));
        assert(!check({0,1,0},{0,10,0},true,99));
        assert(!check({0,1,0},{0,0,0},true,99));
    }
    {
        RaiseMotion motion;
        Pose pose{{0,.1f,-.25f},{1,0,0},{0,1,0},{0,0,1}};
        assert(!motion.update("A",false,pose,{}));
        assert(!motion.update("A",true,pose,{}));
        pose.origin.z+=1;
        assert(!motion.update("A",true,pose,{0,0,1}));
        pose.origin.z+=.06f;
        assert(motion.update("A",true,pose,{0,0,1}));
        assert(motion.update("A",true,pose,{0,0,1}));
        assert(!motion.update("B",true,pose,{0,0,1}));
        assert(!motion.update("B",true,{},{}));
    }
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
    assert(out.range==100 && out.damage==34);
    assert(std::abs(out.speed*out.speed/10000.f-.85f)<1e-6f);
    const auto repeat=ReturnEnergy::afterImpact(out.speed,out.damage,out.range,90);
    assert(repeat.recovered<out.recovered && repeat.recovered>0);
    assert(std::abs(repeat.range-100.f)<1e-5f && repeat.damage<out.damage);
    assert(ReturnEnergy::afterImpact(5,0,0,10).range==0);
    assert(ReturnEnergy::afterImpact(5,0,50,50).range==50);
    assert(ReturnEnergy::afterImpact(5,0,50,60).range==50);
    assert(ReturnEnergy::afterImpact(5,0,100,0).range==100);
    for (int i=0;i<=1000;++i) {
        const float moved=i*.1f;
        const auto r=ReturnEnergy::afterImpact(10,20,100,moved);
        assert(r.range>=moved && r.range<=100);
        assert(std::abs((r.range-moved)-(100-moved))<1e-5f);
    }
    InventorySlots slots;
    auto one=slots.identify("CS",101,0);
    auto two=slots.identify("CS",102,0);
    assert(one!=two && slots.identify("CS",101,1)==one);
    Guard g;
    GuardFrame f{{{0,0,0},{1,0,0},{0,1,0},{0,0,1}}, {}, Mode::parry,true,true,{6,8.5f,0},true,"A"};
    V start{0,.5f,0}, v{0,-20,0}, dir{};
    {
        Guard probe;
        GuardFrame held{{{0,.25f,1.25f},{1,0,0},{0,1,0},{0,0,1}},
            {0,0,1.25f},Mode::parry,true,true,{0,30,1.25f},true,"ray"};
        const auto now=Guard::Clock::now();
        const V source{0,5.25f,1.25f};
        MissileScope sample(77,40,{},v,6,true,20);
        assert(MissileScope::hitscan() && MissileScope::remaining(5)==14);
        assert(!MissileScope::sample([](auto id){return id==78;}));
        { MissileScope other; assert(!MissileScope::hitscan()); }
        assert(MissileScope::hitscan());
        std::optional<Guard::RayReturn> ray;
        bool returned{};
        auto fire=[&](bool instant=true,int ms=0) {
            probe.publish(held,now);
            auto time=now+std::chrono::milliseconds(ms);
            assert(!probe.block({0,-3,1.25f},Strike::projectile,time,40,nullptr,instant));
            assert(probe.block(source,Strike::projectile,time,40,nullptr,instant));
            assert(!probe.block(source,Strike::projectile,time,40,nullptr,instant));
            auto mode=probe.consume(nullptr,nullptr,&returned,nullptr,nullptr,&ray);
            assert(returned==ray.has_value());
            return mode;
        };
        Field field;
        field.advance(.01f,true,true);
        field.advance(10,true,true);
        held.mode=field.mode(true);
        held.parryLeft=field.parry;
        assert(fire()==Mode::spentParry && ray && ray->damage==34.f);
        assert(ray->end.y==14.25f && probe.snapshot().at("ray")==75);
        assert(ray->nearer({0,9,0},{0,9,1.25f}));
        assert(ray->nearer({0,4,0},{0,4,1.25f}));
        assert(!ray->nearer({0,6,0},{0,6,1.25f}));
        assert(probe.consume(nullptr,nullptr,nullptr,nullptr,nullptr,&ray)==Mode::idle && !ray);
        assert(fire(false)==Mode::spentParry && !ray);
        held.parryLeft=.03f;
        assert(fire(true,40)==Mode::spentGuard && !ray);
        held.parryLeft=.3f;
        { MissileScope shortShot(77,40,{},v,0,true,4);
          assert(fire()==Mode::spentParry && !ray); }
        held.aimed=false;
        assert(fire()==Mode::spentParry && !ray);
        held.aimed=true;
        assert(probe.snapshot().at("ray")==75);
        probe.restore({{"ray",5}});
        assert(fire()==Mode::spentParry && !ray);
    }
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
    auto fire=[&]{return g.redirect(clearScene,start,v,.016f,dir,out);};
    auto t=Guard::Clock::now();
    f.parryLeft=.01f;
    g.publish(f,t);
    assert(!g.redirect(clearScene,start,v,.016f,dir,out,t+std::chrono::milliseconds(12)));
    f.parryLeft=Modules::baseParrySeconds;
    g.publish(f);
    assert(!g.redirect(clearScene,start,v,.001f,dir,out));
    assert(!g.redirect(clearScene,start,v*(-1),.016f,dir,out));
    assert(!g.redirect(clearScene,{.7f,.5f,0},v,.016f,dir,out));
    assert(!g.redirect(clearScene,start,v,.016f,dir,out,Guard::Clock::now()+std::chrono::seconds(1)));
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
    auto attempt=[&]{ V aim{}; if(g.redirect(clearScene,start,v,.016f,aim,out)) ++wins; };
    std::thread a(attempt),b(attempt);
    a.join(); b.join();
    assert(wins==1);
    assert(g.consume(&recovered)==Mode::spentParry && recovered==3.f);
    assert(g.consume(&recovered)==Mode::idle && !recovered);
    // Four 3-point redirects plus an unmatched timed block on A. Only one
    // concurrent round on B can contribute, even if consumed more than once.
    assert(g.chargeOf("A")==32 && g.chargeOf("B")==3);
    auto saved=g.snapshot();
    auto stored=g.chargeSnapshot();
    g.reset();
    assert(g.chargeSnapshot()==stored);
    g.loadCharge({});
    assert(g.chargeOf("A")==0 && g.chargeOf("B")==0);
    g.loadCharge({{"bad",NAN},{"over",61.f},{"negative",-2.f},{"",20.f},{"ok",12.5f}});
    assert(g.chargeSnapshot().size()==1 && g.chargeOf("ok")==12.5f);
    g.loadCharge(stored);
    g.spendCharge("A",32);
    assert(g.chargeOf("A")==0 && g.chargeOf("B")==3);
    g.publish(f);
    assert(fire());
    assert(g.chargeOf("B")==6);
    g.spendCharge("B",3);
    assert(g.chargeOf("B")==3);
    g.reset();
    assert(g.snapshot().at("B")==50);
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
    g.reset();
    assert(g.chargeOf("A")==3);
    f.mode=Mode::guard;
    for(int i=0;i<8;++i) {
        g.publish(f);
        assert(g.block({0,2,0},Strike::melee));
        g.reset();
    }
    assert(g.chargeOf("A")==60);
    g.spendCharge("A",60);
    f.powered=false;
    g.publish(f);
    assert(g.block({0,2,0},Strike::melee));
    assert(g.chargeOf("A")==0);
}
