#include "Motion.h"
#include "Guard.h"
#include <cassert>
using namespace CombatShields::Motion;
int main(){
 for(float yaw:{0.f,.8f,1.57f,3.14f,-1.2f})for(float pitch:{-.4f,0.f,.4f}){
    const float c=std::cos(yaw),s=std::sin(yaw),p=std::sin(pitch),q=std::cos(pitch);
    struct {float entry[3][3];} m{{{c,-s,0},{s*q,c*q,p},{-s*p,-c*p,q}}};
    assert(std::abs(worldAxis(m,1).dot({s,c,0})-q)<1e-5f);
    assert(std::abs(worldAxis(m,1).z-p)<1e-5f);
    V mount{.18f*c,-.18f*s,0};
    assert((worldAxis(m,0)*.18f-mount).norm2()<1e-10f);
 }
 for(float sight:{.22f,.30f,.38f}){
    auto k=raiseKeys[16]; k.x+=.198f; k.z+=guardLift(sight);
    auto a=solve(k,{-.2f,0,.15f},.271f,.24f);
    assert(std::abs(sight-a.grip.z-.147f)<1e-5f);
 }
 assert(guardLift(-1)==.006f && guardLift(1)==.243f);
 Track hit;
 for(int i=0;i<20;i++) hit.step(1.f/60,true,false,false);
 for(int i=0;i<16;i++){
    auto k=hit.step(1.f/60,true,false,i==0);
    assert(std::abs(k.x-impactKeys[i].x)<1e-5f);
 }
 for(int fps:{30,60,90,120,144}){
    Track braced;
    for(int i=0;i<fps;i++) braced.step(1.f/fps,true,false,false);
    for(int i=0;i<fps;i++){
        auto k=braced.step(1.f/fps,true,i==0,false);
        assert(k.z>-.02f && k.x<-.18f && k.y>.34f);
        if(i==int(.22f*fps)) assert(k.y>.51f);
    }
    Track t; V shoulder{-.2f,0,.15f};
    CombatShields::RaiseMotion gate;
    CombatShields::Field field;
    int opened=-1,closed=-1;
    for(int i=0;i<fps*2;i++){
        const bool held=i>0 && i<fps;
        auto k=t.step(1.f/fps,held,i==fps,i==fps/2);
        auto a=solve(k,shoulder,.271f,.24f);
        CombatShields::Bash::Pose plate{a.grip,a.right,a.front,{0,0,1}};
        bool raised=gate.update("shield",held,plate,{});
        field.advance(1.f/fps,raised);
        if(field.mode(true)==CombatShields::Mode::parry) {
            assert(held && closed<0 && a.grip.z>-.19f);
            if(opened<0) opened=i;
        } else if(opened>=0 && closed<0) closed=i;
        assert(std::abs(std::sqrt((a.elbow-shoulder).norm2())-.271f)<.0001f);
        assert(std::abs(std::sqrt((a.wrist-a.elbow).norm2())-.240f)<.0001f);
        assert(a.grip.x<-.18f && a.front.y>.86f);
        if(i==fps/3) assert(a.grip.z>0);
        if(i==fps+int(.22f*fps)) assert(a.grip.y>.50f);
        if(i==fps*2-1) assert(a.grip.z<-.21f);
    }
    assert(opened>1 && closed>opened && std::abs(float(closed-opened)/fps-.30f)<=1.01f/fps);
 }
}
