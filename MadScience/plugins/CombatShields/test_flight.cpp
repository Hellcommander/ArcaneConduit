#include "Guard.h"
#include <cstdio>
#include <cassert>
using namespace CombatShields;
static auto clearScene=[](V a,V b,std::thread::id){return Clearance::world(a,b,true,false,0);};
using namespace std::chrono;
const auto now=Guard::Clock::time_point{}+seconds(5);
GuardFrame frame(float x,float yaw=0){
    float c=std::cos(yaw),s=std::sin(yaw);
    return {{{x,.08f,0},{c,s,0},{-s,c,0},{0,0,1}}, {}, Mode::parry,true,true,{0,80,0},true,"A"};
}
int failures=0;
void test(const char* name,bool expected,GuardFrame old,GuardFrame pose,V start,V velocity,float dt=.01f,
          bool gate=false,float range=100,float moved=0,int gap=10,int age=0,bool reset=false,float expectedLoad=0){
    Guard g;
    g.publish(old,now-milliseconds(gap));
    if(reset) g.reset();
    g.publish(pose,now);
    V aim{};
    auto t=now+milliseconds(age);
    bool hit;
    if(gate){
        MissileScope shot(42,40,start,velocity,moved);
        hit=g.block({0,2,0},Strike::projectile,t,MissileScope::sample([](auto id){return id==42;}));
    }else{
        auto energy=ReturnEnergy::afterImpact(std::sqrt(velocity.norm2()),40,range,moved);
        hit=g.redirect(clearScene,start,velocity,dt,aim,energy,t);
    }
    float load;
    bool returned;
    auto mode=g.consume(nullptr,nullptr,&returned,nullptr,&load);
    assert(spent(mode)==hit && returned==(hit&&!gate));
    assert(g.chargeOf(pose.item)==(hit?3.f:0.f));
    if(returned) assert(g.snapshot().at(pose.item)==75 && std::abs(aim.norm2()-1)<.001f);
    else assert(g.snapshot().empty());
    if(expectedLoad>0 && load!=expectedLoad){
        printf("FAIL %s expected load=%.3f got=%.3f\n",name,expectedLoad,load);
        ++failures;
    }
    printf("%s %s expected=%d got=%d load=%.3f\n",hit==expected?"PASS":"FAIL",name,expected,hit,load);
    failures+=hit!=expected;
}
int main(){
    auto a=frame(0);
    V start{0,.68f,-.09f},v{0,-70,0},fast{0,-200,0},far{0,1.8f,0};
    test("fast",true,a,a,far,fast);
    test("short-step",false,a,a,far,fast,.005f);
    test("fast-glass-line",true,a,a,{0,1.8f,.2f},fast);
    test("fast-field",true,a,a,{.39f,1.8f,0},fast);
    test("fast-corner",false,a,a,{.249f,1.8f,-.635f},fast);
    test("fast-outbound",false,a,a,far,{0,200,0});
    test("fast-behind",false,a,a,{0,-1,0},fast);
    test("range-end",false,a,a,start,v,.01f,false,10,9.9f);
    test("range-fast",false,a,a,far,fast,.01f,false,10,9);
    test("no-limit",true,a,a,far,fast,.01f,false,0);
    auto shortWindow=a;shortWindow.parryLeft=.002f;
    test("expires-before-contact",false,a,shortWindow,start,v);
    test("too-stale",false,a,a,start,v,.01f,false,100,0,10,151);
    test("hitch",false,a,a,{0,12,0},fast,.3f);
    for(bool gate:{false,true}){
        test(gate?"gate-in":"redirect-in",true,frame(.55f),frame(.49f),start,v,.01f,gate);
        test(gate?"gate-out":"redirect-out",false,frame(.39f),frame(.45f),start,v,.01f,gate);
        test(gate?"gate-fast-moving":"redirect-fast-moving",true,frame(.55f),frame(.49f),{0,1.8f,-.09f},fast,.01f,gate);
    }
    auto other=frame(.55f);other.item="B";
    test("swapped",false,other,frame(.49f),start,v);
    test("teleport",false,frame(2),frame(.49f),start,v);
    test("stale-history",false,frame(.55f),frame(.49f),start,v,.01f,false,100,0,200);
    test("reset",false,frame(.55f),frame(.49f),start,v,.01f,false,100,0,10,0,true);
    test("delayed-gate",true,frame(.43f),frame(.49f),{0,-.02f,-.09f},v,.01f,true,100,.7f);
    test("delayed-miss",false,frame(.51f),frame(.45f),{0,-.02f,-.09f},v,.01f,true,100,.7f);
    test("rotation-in",true,frame(.48f,-.10f),frame(.48f),start,v);
    test("rotation-out",false,frame(.47f,.10f),frame(.47f),start,v);
    auto near=a; near.marker={0,1,0};
    test("marker-behind-round",false,near,near,far,fast);
    test("marker-near",false,near,near,{0,1.1f,0},fast);
    test("stopped",false,a,a,start,{});
    test("nan-velocity",false,a,a,start,{0,NAN,0});
    test("fast-low-residual",true,a,a,far,fast,.01f,false,10,8.5f);
    test("gate-moving-plate",true,frame(.31f),frame(.26f),{0,.68f,0},v,.01f,true,100,0,10,0,false,1.f);
    for(int fps:{30,60,90,120,144,240}){
        const float dt=1.f/fps;
        test("fps-800mps",true,a,a,{0,.7f*800*dt,0},{0,-800,0},dt);
    }
    // At z=-.09, x>.3 there is no solid. The field rim is x=.475,
    // y=.238 in shield space. With small lateral velocity the incoming
    // ray hits iff inside the aperture at the rim plane.
    int cases=0, errors=0, falsePositive=0, falseNegative=0;
    for(int gap:{5,10,16,25,33}) for(int speed:{30,70,200,800})
    for(int dx:{-40,-20,0,20,40}) for(int mm=430;mm<=520;mm+=2){
        float dt=gap*.001f, x=mm*.001f, delta=dx*.001f;
        float origin=.318f+.57f*speed*dt;
        bool expected=x+.57f*delta<.475f;
        Guard g;
        g.publish(frame(x-delta),now-milliseconds(gap));
        g.publish(frame(x),now);
        V aim{};
        bool hit=g.redirect(clearScene,{0,origin,-.09f},{0,-float(speed),0},dt,aim,
            ReturnEnergy::afterImpact(float(speed),40,100,0),now);
        ++cases;
        if(expected!=hit){++errors;if(hit)++falsePositive;else ++falseNegative;}
    }
    printf("analytic rim total=%d errors=%d false-positive=%d false-negative=%d\n",cases,errors,falsePositive,falseNegative);
    failures+=errors;
    printf("failures=%d\n",failures);
    return failures!=0;
}
