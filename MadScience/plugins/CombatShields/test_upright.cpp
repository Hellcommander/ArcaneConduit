#include "../DualWield/src/ShieldAttachment.h"
#include <cassert>
#include <cstdio>
using namespace CombatShields::Attachment;

int main(){
    // Camera axes in the old plate space, recorded frame 311208.
    const V ray{.014295353f,.8955059f,-.44482058f};
    const V up{-.9993901f,-.0013770079f,-.034890037f};
    const Frame view{{-.15793177f,-.13894461f,.38046077f},cross(ray,up),ray,up};
    assert(view.valid() && up.z<0);
    for(float scale:{.85f,1.f,1.15f}) for(int i=0;i<=16;++i){
        // A knife wrist with the bar almost horizontal in the view.
        Frame hand{{.04f,-.08f,.02f},{0,1,0},{0,0,-1},{-1,0,0},scale};
        V local{.075f,-.030f,-.004f};
        V knuckles=hand.point(local);
        const auto original=hand.origin;
        const float lift=i/60.f;
        assert(upright(hand,knuckles,view,lift));
        auto plate=grip(hand,knuckles,scale);
        assert(hand.valid() && plate.valid() && plate.z.dot(up)>.9999f);
        assert((hand.origin-original).norm2()<1e-10f);
        assert((hand.point(local)-knuckles).norm2()<1e-10f);
        assert(plate.y.dot(ray)>.92f);
        if(i==16)assert(plate.y.dot(ray)>.9999f);
        assert(upright(hand,knuckles,view,lift));
        auto again=grip(hand,knuckles,scale);
        assert((again.origin-plate.origin).norm2()<1e-10f && again.z.dot(plate.z)>.9999f);
    }
    // A rolled chest and a 90-degree socket bind must not tip the world body.
    namespace M=CombatShields::Motion;
    const Frame chest{{.2f,0,.3f},{.8f,0,.6f},{0,1,0},{-.6f,0,.8f},1.05f};
    const Frame bind{{.02f,0,.04f},{0,0,-1},{0,1,0},{1,0,0}};
    int poses=0;
    for(float height:{1.25f,.78f,.30f})
    for(auto move:{M::Strike::bash,M::Strike::sweep,M::Strike::rise,M::Strike::none}){
        M::Track track;
        for(int i=0;i<144;++i){
            const bool rush=move==M::Strike::none;
            auto k=track.step(1.f/60,i>=15 && i<116,!rush && i==56,i==46,move,rush && i>=56 && i<86);
            auto arm=M::solve(M::Sight{}.place(k),{-.2f,0,.05f},.271f,.24f,height);
            Frame target{arm.grip,arm.right,arm.front,{0,0,1}};
            auto plate=chest.child(slotLocal(chest,bind,target,1)).child(bind);
            assert(plate.valid() && plate.z.z>.9999f && plate.y.dot(arm.front)>.9999f);
            assert((plate.origin-arm.grip).norm2()<1.e-9f);
            if(i==44) assert(plate.y.y>.99f);
            ++poses;
        }
    }
    printf("%d world poses upright through carry, guard, recoil, attacks and recovery\n",poses);
    // Reachable right pane: move the hand by rotating the forearm at the elbow.
    Frame fore{{-.27f,.08f,-.25f}}, camera{};
    V wrist{-.22f,.31f,-.21f};
    Frame plate{{-.19f,.385f,-.19f}};
    auto tip=fore.relative(Frame{wrist});
    assert(sightForearm(fore,wrist,plate,camera,16.f/60,true));
    const V next=fore.child(tip).origin;
    plate.origin=plate.origin+(next-wrist);
    const V pane=plate.point({.153f,.170f,.227f});
    assert(std::abs(pane.x)<.0001f && std::abs(pane.z)<.0001f);
    assert(std::abs((next-fore.origin).norm2()-(wrist-fore.origin).norm2())<1e-6f);
    assert(fittings(plate,next,fore.origin).valid());
    puts("51 upright poses, repeat camera passes and right-pane reach passed");
}
