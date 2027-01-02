#include "Guard.h"
#include <cstdio>
#include <cassert>
#include <thread>
using namespace CombatShields;
using namespace std::chrono;
int main(){
    const auto published=Guard::Clock::time_point{}+seconds(1);
    const auto mainThread=std::this_thread::get_id();
    int total=0,correct=0,accepted=0;
    for(float speed:{5.f,15.f,50.f,120.f})
    for(float entry:{.002f,.007f,.014f,.023f})
    for(float dt:{.004f,.010f,.016f,.030f})
    for(int age:{0,11,12})
    for(int obstruction:{0,1,2,3}){
        Guard g;
        GuardFrame f{{{0,0,0},{1,0,0},{0,1,0},{0,0,1}}, {},Mode::parry,true,true,{0,10,0},true,"A"};
        g.publish(f,published);
        const Guard::Round r{12,23,34,{0,2.f+speed*entry,0},{0,-speed,0},2,100,40,9,true,.8f,.25f};
        g.prepare({g.sceneTicket(),mainThread},r,34,[&](V a,V b){
            assert(mainThread==std::this_thread::get_id());
            bool link=(b-r.start).norm2()==0;
            bool hit=link ? obstruction==1 : obstruction>=2;
            float d=link?.4f:speed*entry+(obstruction==2?-.005f:.005f);
            return Clearance::world(a,b, true,hit && d<=std::sqrt((b-a).norm2()),d);
        },published);
        V dir{};
        std::uint32_t owner=0;
        bool hit=false;
        std::thread w([&]{hit=g.redirectWorker(r,dt,dir,owner,published+milliseconds(age));});
        w.join();
        const bool expect=age<12 && entry<dt && speed*entry<1 && (obstruction==0 || obstruction==3);
        ++total;correct+=hit==expect;accepted+=hit;
        assert(owner==(hit?34u:0u) && g.chargeOf("A")== (hit?3.f:0.f));
    }
    printf("grenade worker matrix %d/%d correct, %d accepted\n",correct,total,accepted);
    return total!=correct;
}
