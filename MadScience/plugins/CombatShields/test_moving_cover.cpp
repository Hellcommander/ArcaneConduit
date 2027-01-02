#include "Guard.h"
#include "MovingCover.h"
#include <thread>
#include <memory>
#include <cassert>
#include <cstdio>
#include <barrier>
using namespace CombatShields;
using namespace std::chrono;
const auto stamp=Guard::Clock::time_point{}+seconds(3);
const auto mainID=std::this_thread::get_id();
const GuardFrame frame{{{0,0,0},{1,0,0},{0,1,0},{0,0,1}}, {},Mode::parry,true,true,{0,10,0},true,"A"};
const Guard::Round grenade{4,23,34,{0,2.05f,0},{0,-10,0},2,50,40,7,true,.8f,.2f};
const Guard::Round missile{5,23,34,{0,4,0},{0,-200,0},2,50,40,7};
struct Fixture {
    Guard g;
    std::unique_ptr<MovingCover> motion=std::make_unique<MovingCover>();
    int calls=0;
    float wall=-1, sight=-1;
    bool missing=false;
    Fixture(float x=0,float vx=0,float y=0,bool actor=false,float radius=0){
        for(int i=-1;i<=0;++i){
            g.publish(frame,stamp+milliseconds(i*10));
            motion->begin(g.sceneTicket(),7,stamp+milliseconds(i*10));
            const float px=x+vx*i*.01f;
            if(actor) motion->actor(999,{px,y,-1.25f},{px,y,0});
            else if(radius>0) motion->prop(999,{px,y,0},radius);
            motion->finish();
        }
    }
    Clearance query(const Guard::Round& r,V a,V b,bool prepared){
        assert(mainID==std::this_thread::get_id());++calls;
        bool link=r.grenade && (b-r.start).norm2()==0;
        auto first=link?sight:wall;
        auto p=Clearance::world(a,b,!missing,first>=0,first);
        const float flight=link?0:p.length/std::sqrt(r.velocity.norm2());
        if(prepared) motion->cached(p,r.shooter,g.sceneTicket(),7,stamp,flight,link?1.f/30:0.f,r.grenade?.06f:0.f);
        else motion->clip(p,r.shooter,g.sceneTicket(),7,stamp,flight,link?1.f/30:0.f,r.grenade?.06f:0.f);
        return p;
    }
    bool prepare(Guard::Round r){
        return g.prepare({g.sceneTicket(),mainID},r,34,[&](V a,V b){return query(r,a,b,true);},stamp);
    }
    bool fire(Guard::Round r,int age=2,float dt=.01f){
        V dir{4,5,6};std::uint32_t owner=77;
        const bool accepted=g.redirectWorker(r,dt,dir,owner,stamp+milliseconds(age));
        if(accepted) assert(owner==34 && dir.y>0);
        else assert(owner==77 && dir.x==4 && dir.y==5 && dir.z==6);
        return accepted;
    }
    void trial(const char* name,Guard::Round r,bool expected,float dt=.01f,int age=2){
        prepare(r);
        int before=calls;
        bool hit=false;
        std::thread t([&]{hit=fire(r,age,dt);});t.join();
        printf("%s expected=%d actual=%d calls=%d\n",name,expected,hit,calls);
        assert(hit==expected && calls==before);
        if(hit) assert(g.chargeOf("A")==3 && g.snapshot().at("A")==75 && g.consume()==Mode::spentParry);
        else assert(g.ready() && g.chargeOf("A")==0 && g.snapshot().empty());
    }
};
int main(){
    setbuf(stdout,nullptr);
    Fixture().trial("grenade enters field",grenade,true);
    auto inside=grenade;inside.start.y=1.8f;
    Fixture().trial("grenade inside",inside,true);
    Fixture().trial("insufficient step",grenade,false,.003f);
    Fixture().trial("expired snapshot",grenade,false,.01f,12);
    {Fixture f;f.sight=.7f;f.trial("wall inside field",inside,false);}
    {Fixture f;f.wall=.02f;f.trial("flight obstructed",grenade,false);}
    {Fixture f;f.wall=.05f;f.trial("flight tie",grenade,false);}
    {Fixture f;f.missing=true;f.trial("missing scene",inside,false);}
    {Fixture f;f.sight=.25f;
     V aim{};assert(!f.g.redirect([&](V a,V b,std::thread::id){return f.query(inside,a,b,false);},
                inside.start,inside.velocity,.01f,aim,inside.energy(),stamp,true));
     assert(f.calls==1 && f.g.ready() && f.g.snapshot().empty());}
    for(float fuse:{0.f,-1.f,.025f,.05f,NAN}){
        auto r=grenade;r.fuse=fuse;Fixture().trial("unsafe timer",r,false);
    }
    auto outbound=grenade;outbound.velocity.y=10;Fixture().trial("outbound",outbound,false);
    auto back=grenade;back.start.y=-1;Fixture().trial("rear",back,false);
    auto far=grenade;far.start.y=2.5f;Fixture().trial("out of reach",far,false);
    auto range=grenade;range.range=2.03f;Fixture().trial("insufficient range",range,false);
    {Fixture f;assert(f.prepare(grenade));auto r=grenade;r.fuse-=.01f;assert(!f.fire(r));
     r=grenade;r.age+=.01f;assert(!f.fire(r));r=grenade;r.grenade=false;assert(!f.fire(r));
     assert(f.fire(grenade));}
    Fixture(.30f,-10,2,true).trial("crossing actor",missile,false,.025f);
    Fixture(.30f,10,2,true).trial("departing actor",missile,true,.025f);
    Fixture(.4f,-20,2,false,.22f).trial("crossing cover",missile,false,.025f);
    Fixture(.4f,20,2,false,.22f).trial("departing cover",missile,true,.025f);
    Fixture(.4f,-10,2,false,.2f).trial("early worker clear",missile,true,.025f,1);
    Fixture(.4f,-10,2,false,.2f).trial("late worker crossing",missile,false,.025f,11);
    Fixture(.4f,-15,1,true).trial("moving actor blocks grenade",inside,false);
    Fixture(.45f,-15,1,false,.2f).trial("moving door blocks grenade",inside,false);
    Fixture(.9f,10,1,false,.2f).trial("moving door clear",inside,true);
    Fixture(.3f,-10,-1,true).trial("actor after shield",missile,true,.025f);
    {Fixture f;assert(f.prepare(grenade) && f.prepare(missile));
     std::barrier gate(8);std::atomic<int> wins{};
     std::thread threads[8];
     for(int i=0;i<8;++i) threads[i]=std::thread([&,i]{gate.arrive_and_wait();if(f.fire(i%2?missile:grenade,2,.025f)) ++wins;});
     for(auto& t:threads)t.join();
     assert(wins==1 && f.g.chargeOf("A")==3 && f.g.snapshot().at("A")==75);}
    puts("PASS mixed grenade/missile race and identity checks");
}
