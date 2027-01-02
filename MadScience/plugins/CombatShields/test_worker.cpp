#include "Guard.h"
#include <cassert>
#include <cstdio>
#include <thread>
#include <barrier>
using namespace CombatShields;
using namespace std::chrono;
const auto now=Guard::Clock::time_point{}+seconds(1);
const auto mainId=std::this_thread::get_id();
const Guard::Round roundA{12,23,34,{0,12,-.09f},{0,-800,0},4,100,40,9};
GuardFrame pose(float x=0.f){
    return {{{x,.08f,0},{1,0,0},{0,1,0},{0,0,1}}, {},Mode::parry,true,true,{0,80,0},true,"A"};
}
Guard::ScenePass pass(Guard& g){ return {g.sceneTicket(),mainId}; }
int calls=0;
auto scene(float wall=-1,float actor=-100){
    return [=](V a,V b){
        assert(std::this_thread::get_id()==mainId);
        ++calls;
        auto p=Clearance::world(a,b,true,wall!=-1,wall);
        if(actor!=-100) p.actor({0,actor,-1.25f},{0,actor,-.09f});
        return p;
    };
}
bool worker(Guard& g,Guard::Round r=roundA,int age=2,float dt=.02f){
    V aim{4,5,6}; std::uint32_t owner=999;
    bool hit=g.redirectWorker(r,dt,aim,owner,now+milliseconds(age));
    if(hit) assert(owner==34 && aim.y>0 && std::abs(aim.norm2()-1)<.001f);
    else assert(owner==999 && aim.x==4 && aim.y==5 && aim.z==6);
    return hit;
}
int main(){
    int tested=0;
    auto trial=[&](const char* name,bool expected,float wall=-1,float actor=-100,int age=2,float dt=.02f,
                   float x=0,float old=0){
        Guard g;
        g.publish(pose(old),now-milliseconds(10));
        g.publish(pose(x),now);
        g.prepare(pass(g),roundA,34,scene(wall,actor),now);
        bool result=false;
        std::thread t([&]{result=worker(g,roundA,age,dt);}); t.join();
        printf("%s expected=%d hit=%d charge=%g\n",name,expected,result,g.chargeOf("A"));
        assert(result==expected);
        if(result){
            assert(g.snapshot().at("A")==75 && g.chargeOf("A")==3);
            assert(g.consume()==Mode::spentParry && g.consume()==Mode::idle);
        }else assert(g.ready() && g.snapshot().empty() && g.chargeOf("A")==0);
        ++tested;
    };
    trial("clear",true);
    trial("wall",false,3);
    trial("actor",false,-1,5);
    trial("both",false,10,4);
    trial("actor-before-wall",false,13,4);
    trial("behind",true,12.5f,-.5f);
    trial("between-field-and-plate",true,11.66f);
    trial("tie",false,11.578f);
    trial("short-step",false,-1,-100,2,.01f);
    trial("expired",false,-1,-100,12);
    trial("fresh",true,-1,-100,11);
    trial("clock-backwards",false,-1,-100,-1);
    trial("moving-in",true,-1,-100,1,.02f,.49f,.55f);
    trial("moving-out",false,-1,-100,1,.02f,.45f,.39f);
    trial("moving-blocked",false,8,-100,1,.02f,.49f,.55f);
    {
        Guard g;g.publish(pose(),now);
        auto token=pass(g);
        auto before=calls;
        std::thread wrong([&]{
            assert(!g.prepare(token,roundA,34,scene(),now));
            assert(!worker(g));
        });wrong.join();
        assert(calls==before);
        assert(!g.prepare(token,roundA,0,scene(),now));
        assert(!g.prepare(token,roundA,23,scene(),now));
        assert(!g.prepare(token,roundA,34,[](V,V){return Clearance{};},now));
        assert(!worker(g));
        assert(g.prepare(token,roundA,34,scene(),now));
        auto mismatch=[&](auto edit){auto r=roundA;edit(r);assert(!worker(g,r));};
        mismatch([](auto& r){++r.id;});mismatch([](auto& r){++r.shooter;});
        mismatch([](auto& r){++r.target;});mismatch([](auto& r){++r.era;});
        mismatch([](auto& r){r.start.x=.0001f;});mismatch([](auto& r){r.velocity.y+=1;});
        mismatch([](auto& r){r.traveled+=.1f;});mismatch([](auto& r){r.range+=1;});
        mismatch([](auto& r){r.damage+=1;});
        g.publish(pose(),now);
        assert(!worker(g) && !g.prepare(token,roundA,34,scene(),now));
        assert(!g.prepare(pass(g),roundA,34,[&](V a,V b){
            g.publish(pose(),now);return scene()(a,b);
        },now));
        assert(!worker(g));
        assert(g.prepare(pass(g),roundA,34,scene(),now));
        g.reset(); assert(!worker(g));
        puts("PASS identity, thread, time, reset, reentrant scene and republish");
    }
    {
        Guard g;g.publish(pose(),now);
        std::barrier gate(2);
        std::thread t([&]{
            gate.arrive_and_wait();
            assert(!worker(g)); // scene query hasn't completed
            gate.arrive_and_wait();
        });
        assert(g.prepare(pass(g),roundA,34,[&](V a,V b){
            gate.arrive_and_wait();
            gate.arrive_and_wait();
            return scene()(a,b);
        },now));t.join();
        assert(worker(g));
        puts("PASS in-flight query does not hold guard mutex or grant early permission");
    }
    {
        Guard g;g.publish(pose(),now);
        for(unsigned i=0;i<Guard::maxPaths;i++){
            auto shot=roundA;shot.id+=i;
            assert(g.prepare(pass(g),shot,34,scene(i==0?3:-1),now));
        }
        auto extra=roundA;extra.id+=Guard::maxPaths;
        assert(!g.prepare(pass(g),extra,34,scene(),now));
        assert(!worker(g,extra) && !worker(g));
        extra.id=13; assert(worker(g,extra));
        puts("PASS bounded capacity, blocked and clear rounds do not borrow paths");
    }
    for(int i=0;i<64;++i){
        Guard g;g.publish(pose(),now);
        assert(g.prepare(pass(g),roundA,34,scene(),now));
        std::atomic<int> wins{};
        std::barrier go(8);
        std::thread threads[8];
        for(auto& t:threads)t=std::thread([&]{go.arrive_and_wait();if(worker(g))++wins;});
        for(auto& t:threads)t.join();
        assert(wins==1 && g.chargeOf("A")==3 && g.snapshot().at("A")==75);
    }
    printf("PASS %d worker scenarios, 64 eight-way races, %d scene calls all on main\n",tested,calls);
}
