#include "Guard.h"
#include <thread>
#include <cstdio>
#include <cassert>
using namespace CombatShields;
using namespace std::chrono;
int errors=0;
const auto now=Guard::Clock::time_point{}+seconds(3);
GuardFrame pose(float x=0){
    return {{{x,.08f,0},{1,0,0},{0,1,0},{0,0,1}}, {},Mode::parry,true,true,{0,80,0},true,"A"};
}
// Hit distances from the starting point along -Y. Field apex at y=.422.
void trial(const char* label,bool expected,float wall=-1,float actorY=-100,float actorX=0,
           float startY=12,float x=0,float previousX=0,int action=0){
    Guard g;
    g.publish(pose(previousX),now-milliseconds(10));
    g.publish(pose(x),now);
    V aim{4,5,6};
    int count=0;
    bool hit=false;
    auto attempt=[&]{
        auto query=[&](V start,V end,std::thread::id owner){
            if(owner!=std::this_thread::get_id()) return Clearance{};
            ++count;
            assert(g.chargeOf("A")==0 && g.snapshot().empty()); // engine may reenter
            if(action==1) g.publish(pose(),now);
            if(action==2) g.reset();
            if(action==3) return Clearance{};
            if(action==4) g.block({0,3,0},Strike::projectile,now,40.f);
            auto path=Clearance::world(start,end,true,wall!=-1,wall);
            if(actorY!=-100) path.actor({actorX,actorY,-1.25f},{actorX,actorY,-.09f});
            return path;
        };
        hit=g.redirect(
            query,
            {0,startY,-.09f},{0,-800,0},.02f,aim,ReturnEnergy::afterImpact(800,40,100,0),now);
    };
    if(action==5) { std::thread worker(attempt); worker.join(); }
    else attempt();
    printf("%s %s hit=%d expected=%d checks=%d\n",hit==expected?"PASS":"FAIL",label,hit,expected,count);
    errors+=hit!=expected;
    if(!hit){
        assert(aim.x==4 && aim.y==5 && aim.z==6);
        assert(g.snapshot().empty());
        assert(g.chargeOf("A")== (action==4?3.f:0.f));
        if(action==0 || action==3 || action==5) assert(g.ready());
    }else{
        assert(g.snapshot().at("A")==75 && g.chargeOf("A")==3);
        assert(g.consume()==Mode::spentParry);
    }
}
int main(){
    trial("clear",true);
    trial("wall-first",false,3.f);
    trial("near-wall",false,.01f,-100,0,.7f);
    trial("wall-at-start",false,0);
    trial("wall-behind",true,12.5f);
    trial("wall-between-field-and-solid",true,11.66f);
    trial("wall-tie",false,11.578f);
    trial("actor-first",false,-1,5);
    trial("actor-behind",true,-1,-.5f);
    trial("actor-overlapping-start",false,-1,12);
    trial("actor-near-miss",true,-1,6,.36f);
    trial("actor-edge",false,-1,6,.22f);
    trial("wall-then-actor",false,3,5);
    trial("actor-then-wall",false,12.5f,5);
    trial("both-behind",true,12.5f,-1);
    trial("moving-wall-first",false,8,-100,0,12,.49f,.55f);
    trial("moving-clear",true,12.5f,-100,0,12,.49f,.55f);
    trial("missing-scene",false,-1,-100,0,12,0,0,3);
    trial("invalid-world-hit",false,NAN);
    trial("invalid-actor",false,-1,NAN);
    trial("republish",false,-1,-100,0,12,0,0,1);
    trial("reset",false,-1,-100,0,12,0,0,2);
    trial("other-block-wins",false,-1,-100,0,12,0,0,4);
    trial("wrong-thread",false,-1,-100,0,12,0,0,5);
    // Construct the ray backwards from an exact surface point. Distances
    // are along the ray, including for oblique shots and rotating headings.
    int cases=0,fp=0,fn=0;
    for(float x:{-.38f,0.f,.38f}) for(float z:{-.25f,0.f,.25f})
    for(float angle:{-.68f,-.25f,0.f,.25f,.68f})
    for(float distance:{.6f,2.f,8.f,20.f})
    for(float offset:{-.1f,-.003f,0.f,.0005f,.003f,.1f})
    for(bool actor:{false,true}){
        const V dir{std::sin(angle),-std::cos(angle),0};
        const V point{x,.422f-.104f*((x/.475f)*(x/.475f)+(z/.63f)*(z/.63f)),z-.09f};
        const V start=point-dir*distance;
        const float first=distance+offset;
        Guard g;
        g.publish(pose(),now);
        V aim{};
        auto query=[&](V a,V b,std::thread::id){
            auto path=Clearance::world(a,b,true,!actor,first);
            if(actor){
                V center=a+dir*(first+.235f);
                path.actor(center-V{0,0,1.25f},center);
            }
            return path;
        };
        bool hit=g.redirect(
            query,
            start,dir*800.f,1.f/30,aim,ReturnEnergy::afterImpact(800,40,100,0),now);
        bool expected=offset>.001f;
        if(hit!=expected){
            if(fp+fn<5) printf("mismatch x=%g z=%g angle=%g d=%g offset=%g actor=%d got=%d\n",x,z,angle,distance,offset,actor,hit);
            if(hit)++fp;else ++fn;
        }
        ++cases;
    }
    printf("grid cases=%d false-positive=%d false-negative=%d\n",cases,fp,fn);
    errors+=fp+fn;
    {
        Guard g;
        g.publish(pose(),now);
        V aim{};
        int calls=0;
        auto run=[&](float wallDistance,float x=0.f){
            auto query=[&](V a,V b,std::thread::id){
                ++calls;
                return Clearance::world(a,b,true,wallDistance>0,wallDistance);
            };
            return g.redirect(query,{x,12,-.09f},{0,-800,0},.02f,aim,
                ReturnEnergy::afterImpact(800,40,100,0),now);
        };
        assert(!run(2,.7f) && !calls);
        assert(!run(2) && calls==1 && g.ready() && g.snapshot().empty());
        assert(run(0) && calls==2 && !run(0) && calls==2);
        assert(g.chargeOf("A")==3 && g.snapshot().at("A")==75);
        assert(g.consume()==Mode::spentParry && g.consume()==Mode::idle);
        puts("PASS rejected obstruction leaves next round eligible");
    }
    printf("failures=%d\n",errors);
    return errors!=0;
}
