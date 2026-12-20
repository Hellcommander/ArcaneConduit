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
 const auto carry=Sight{}.place(raiseKeys[0]);
 assert(carry.x<-.30f && carry.y>.41f && carry.z>-.09f && carry.z<-.06f);
 for(float x:{-.065f,0.f,.055f}) for(float z:{.18f,.30f,.342f,.422f}){
    const auto sight=Sight::project({x,0,z},{0,1,0});
    const auto k=sight.place(raiseKeys[16]);
    const auto low=sight.place(raiseKeys[0]);
    assert(low.x==carry.x && low.z==carry.z);
    for(auto shoulder:{V{-.2f,0,.15f},V{-.18f,.01f,.125f}}){
        const auto arm=solve(k,shoulder,.271f,.24f);
        const V pane=arm.grip+arm.right*.080f+arm.front*.169f+V{0,0,.215f};
        assert(std::abs(pane.x-x)<1e-5f && std::abs(pane.z-z)<1e-5f);
    }
 }
 assert(Sight::project({0,0,.3f},{0,1,.5f}).z==.422f);
 assert(Sight::project({0,0,.3f},{0,1,-.5f}).z==.18f);
 assert(Sight::project({0,-3,1},{0,1,0}).z==Sight{}.z);
 assert(Sight::project({},{1,0,0}).z==Sight{}.z);
 Track hit;
 for(int i=0;i<20;i++) hit.step(1.f/60,true,false,false);
 for(int i=0;i<16;i++){
    auto k=hit.step(1.f/60,true,false,i==0);
    assert(std::abs(k.x-impactKeys[i].x)<1e-5f);
 }
 for(int fps:{30,60,90,120,144}){
    const float dt=1.f/fps;
    for(bool held:{false,true}) for(auto move:{Strike::sweep,Strike::rise}){
        Track anim;
        for(int i=0;i<fps;i++) anim.step(dt,held,false,false);
        const auto rest=anim.last;
        auto prev=rest;
        float peakZ=-1,peakX=-1,peakY=0,minX=0;
        for(int i=0;i<fps;i++){
            const auto k=anim.step(dt,held,i==0,false,move);
            if(i==0) assert(k.x==rest.x && k.z==rest.z);
            assert(std::abs(k.x-prev.x)<3.6f*dt && std::abs(k.z-prev.z)<3.6f*dt);
            assert(std::abs(k.yaw-prev.yaw)<12.1f*dt);
            peakZ=std::max(peakZ,k.z); peakX=std::max(peakX,k.x);
            peakY=std::max(peakY,k.y); minX=std::min(minX,k.x);
            const auto arm=solve(k,{-.2f,0,.15f},.271f,.24f);
            assert(std::abs((arm.wrist-arm.elbow).norm2()-.24f*.24f)<1e-5f);
            prev=k;
        }
        assert(peakY>.50f);
        if(move==Strike::rise) assert(peakZ>.115f);
        else assert(minX<-.41f && peakX>-.13f);
        assert(prev.x==rest.x && prev.z==rest.z && prev.y==rest.y);
    }
    SightFilter filter;
    filter.update({.05f,.42f},dt);
    for(int i=0;i<fps;i++) {
        const auto sight=filter.update({},dt);
        assert(std::abs(sight.x-.05f*std::exp(-24.f*(i+1)*dt))<1e-5f);
    }
    for(auto action:{Strike::bash,Strike::rise,Strike::sweep}){
        Track track;
        CombatShields::RaiseMotion raised;
        bool opened=false;
        for(int i=0;i<fps*2;i++){
            const bool held=i>0 && i<fps;
            const auto k=Sight{}.place(track.step(dt,held,i==fps,false,action));
            const auto arm=solve(k,{-.2f,0,.15f},.271f,.24f);
            const CombatShields::Bash::Pose plate{arm.grip,arm.right,arm.front,{0,0,1}};
            assert(plate.valid());
            const bool guarding=raised.update("plate",held,plate,{});
            if(guarding) opened=true;
            if(!held) assert(!guarding);
            if(i==fps/2) assert(guarding);
            if(i==fps*2-1) assert(std::abs(arm.grip.z-carry.z)<1e-5f);
        }
        assert(opened);
    }
    Track dash;
    for(int i=0;i<fps;i++) dash.step(dt,true,false,false,Strike::none,true);
    assert(dash.last.y>.48f);
    for(int i=0;i<fps;i++) dash.step(dt,true,false,false);
    assert(dash.drive==0 && dash.last.y==raiseKeys[16].y);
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
