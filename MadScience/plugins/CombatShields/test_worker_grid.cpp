#include "Guard.h"
#include <thread>
#include <cstdio>
#include <cassert>
using namespace CombatShields;
using namespace std::chrono;
const auto now=Guard::Clock::time_point{}+seconds(3);
GuardFrame pose(float x=0){
    return {{{x,.08f,0},{1,0,0},{0,1,0},{0,0,1}}, {},Mode::parry,true,true,{0,80,0},true,"A"};
}
int main(){
    const auto game=std::this_thread::get_id();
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
        auto query=[&](V a,V b){
            assert(game==std::this_thread::get_id());
            auto path=Clearance::world(a,b,true,!actor,first);
            if(actor){
                V center=a+dir*(first+.235f);
                path.actor(center-V{0,0,1.25f},center);
            }
            return path;
        };
        Guard::Round r{12,23,34,start,dir*800.f,0,100,40,9};
        g.prepare({g.sceneTicket(),game},r,34,query,now);
        bool hit=false;
        std::uint32_t owner{};
        std::thread t([&]{hit=g.redirectWorker(r,1.f/30,aim,owner,now+milliseconds(2));});
        t.join();
        assert(owner==(hit?34u:0u));
        assert(g.chargeOf("A")== (hit?3.f:0.f));
        bool expected=offset>.001f;
        if(hit!=expected){
            if(fp+fn<5) printf("mismatch x=%g z=%g angle=%g d=%g offset=%g actor=%d got=%d\n",x,z,angle,distance,offset,actor,hit);
            if(hit)++fp;else ++fn;
        }
        ++cases;
    }
    printf("grid cases=%d false-positive=%d false-negative=%d\n",cases,fp,fn);
    return fp+fn ? 1 : 0;
}
