#include "../src/MagitechShell.h"
#include "../src/WeaponVisibility.h"
#include <string>
#include "../src/ChainMoves.h"
#include "../../CombatShields/MoveInput.h"
#include <cassert>
#include <cstdio>
struct V {
    float x{},y{},z{};
    V operator+(V b)const{return{x+b.x,y+b.y,z+b.z};}
    V operator-(V b)const{return{x-b.x,y-b.y,z-b.z};}
    V operator*(float s)const{return{x*s,y*s,z*s};}
    float Dot(V b)const{return x*b.x+y*b.y+z*b.z;}
};
struct Link { V rest; bool broken{}; V p,last; };
int main(){
    using ARC::ShellIdentity::matches;
    static_assert(matches("Arc_Proj_MagitechShell",""));
    static_assert(matches("","Arc_Ammo_MagitechShell"));
    static_assert(matches("","Arc_Ammo_MagitechShell_Mk2"));
    static_assert(matches("","Arc_Ammo_MagitechShell_Mk3"));
    static_assert(!matches("Arc_Proj_Fireburst","AmmoParticleFuseLight"));
    static_assert(!matches("","Arc_Ammo_MagitechShell_Mk20"));
    using namespace ARC::ChainMoves;
    CombatShields::MoveInput input{{260,258,47},56};
    {
        using namespace ARC::WeaponVisibility;
        struct Node {
            std::string name;
            Node* parent{};
            struct { float scale{1}; } local;
            unsigned flags{};
        };
        Node hand{"Weapon"}, spine{"ConduitDummySpine",&hand}, pivot{"P-Spine",&spine},
            frame{"ArcStock_frame",&pivot}, inactive{"ArcKit_bow",&pivot},
            holster{"R_BackPackHolster",&hand}, other{"Seg_00",&holster};
        int writes=0;
        auto refresh=[&](Node* node){assert(node==&spine);++writes;};
        spine.local.scale=.0004f;
        inactive.flags=frame.flags=other.flags=1;
        assert(!recover(&hand,&frame,false,refresh));
        bool valid=true;
        assert(!recover(&hand,&other,true,refresh,&valid) && !valid);
        assert(liveLeaf("Seg_01",1,true) && liveLeaf("Chassis_enamel",1,false));
        assert(!liveLeaf("Seg_01",.0001f,true) && !liveLeaf("ArcKit_smg",1,false));
        assert(!liveLeaf("ARC_NP_Seg_01",1,true) && !liveLeaf("Seg_01",1,false));
        assert(other.flags && !writes && spine.local.scale==.0004f);
        assert(recover(&hand,&frame,true,refresh));
        assert(!recover(&hand,&frame,true,refresh,&valid) && valid);
        assert(writes==1 && spine.local.scale==1 && !frame.flags && inactive.flags);
        assert(std::string_view(grip("weap_magitech_launcher"))=="Seg_Grip");
        assert(std::string_view(grip("weap_magitech_chain"))=="Seg_00");
        puts("Visibility: collapsed attachment, bounds callback, inactive sibling, holster exclusion and grip selection passed.");
    }
    {
        auto taps=input;
        unsigned events{};
        taps.tick(true,events,11);
        for(unsigned key:{1u,2u,1u}) {
            assert(taps.event(key,true,true,true));
            assert(taps.event(key,false,false,false));
        }
        Cast current;
        for(unsigned key:{1u,2u,1u}) {
            auto next=taps.tick(true,events,11);
            assert(next==key && current.start(chain,next,[](float){return true;}));
            current.tick(.016f);
        }
        assert(current.depth==3 && current.nominal==24 && !taps.tick(true,events,11));
        taps.event(2,true,true,true);
        assert(!taps.tick(true,events,12) && !taps.tick(true,events,12));
        taps.event(4,true,true,true);
        assert(!taps.tick(true,events) && !taps.tick(true,events));
        puts("Three same-frame taps resolved in order. Owner swap and shield flush passed.");
    }
    Route r;
    unsigned seen{};
    r.bound=11;
    r.poll(11,false,input.tick(true,seen));
    assert(!input.event(1,true,true,false));
    input.event(1,false,false,false);
    assert(input.event(1,true,true,true));
    assert(input.event(1,false,false,false));
    assert(!r.poll(11,false,input.tick(true,seen)));
    assert(r.take(11)==1 && !r.take(11));
    assert(r.poll(11,true,2)==2 && !r.take(11));
    r.poll(11,false,1);
    assert(!r.take(11));
    r.poll(11,false,2);
    assert(!r.take(12));
    assert(kind("weap_magitech_launcher")==none);
    for(unsigned k=0;k<none;++k) for(unsigned button:{1u,2u,4u}){
        Cast c;
        int charges=0;
        auto paid=[&](float price){++charges;return price>0;};
        assert(!c.start(Kind(k),button,[](float){return false;}));
        assert(!c.start(Kind(k),3,paid));
        assert(c.start(Kind(k),button,paid));
        assert(!c.start(Kind(k),button,paid) && charges==1);
        float maxTravel=0;
        while(c.spell){
            std::vector<Link> js(10);
            for(int i=0;i<10;i++) js[i].rest={i*.1f,0,0};
            js[8].broken=true;
            c.pose(js,.31f);
            c.guide(js,V{.2f,1.f,.1f});
            for(int i=1;i<8;i++){
                auto d=js[i].rest-js[i-1].rest;
                assert(std::abs(d.Dot(d)-.01f)<.00001f);
            }
            assert(js[0].rest.x==0 && js[8].rest.x==.8f && js[9].rest.y==0);
            maxTravel=std::max(maxTravel,std::abs(js[7].rest.y));
            assert(c.reach()>=0 && c.reach()<=6);
            c.tick(1.f/120);
        }
        assert(c.reach()==0 && maxTravel>.05f);
    }
    Cast redirect;
    int billed=0;
    auto debitMove=[&](float){++billed;return true;};
    assert(redirect.start(flail,1,debitMove,3));
    redirect.tick(.22f);
    redirect.struck.push_back(42);
    assert(!redirect.start(flail,2,[](float){return false;}));
    assert(redirect.age==.22f && redirect.spell==&abilities[flail][0]);
    assert(!redirect.start(rope,2,debitMove));
    assert(redirect.start(flail,2,debitMove,4));
    assert(redirect.reach()==4 && redirect.struck.empty() && redirect.age==0 && redirect.nominal==30.f && billed==2);
    std::vector<Link> moving(5);
    for(int i=0;i<5;++i){
        moving[i].rest={0,i*.1f,0};
        moving[i].p={i*.1f,0,0};
        moving[i].last={i*.1f,.015f,0};
    }
    redirect.inherit(moving);
    assert(std::abs(moving.back().rest.x-.4f)<1e-5f);
    assert(moving.back().p.x==.4f && moving.back().last.y==.015f);
    puts("Mid-swing redirect preserves velocity and extension. Refusal leaves the outgoing cast active.");
    for(unsigned k=0;k<none;k++) for(unsigned i=0;i<3;i++) for(unsigned j=0;j<3;j++) {
        if(i==j) continue;
        for(float portion:{.05f,.5f,.95f}){
            Cast c;
            float spent=0;
            auto pay=[&](float p){spent+=p;return true;};
            assert(c.start(Kind(k),1u<<i,pay));
            float elapsed=abilities[k][i].seconds*portion;
            c.tick(elapsed);
            c.struck.push_back(7);
            c.focus=7;
            float left=c.remaining;
            assert(!c.start(Kind(k),1u<<j,[](float){return false;},3));
            assert(c.age==elapsed && c.focus==7 && c.struck.size()==1 && c.remaining==left);
            assert(c.start(Kind(k),1u<<j,pay,3));
            float factor=elapsed<.8f ? 1.25f : 1.f;
            assert(spent==abilities[k][i].cost+abilities[k][j].cost*factor);
            assert(c.spell==&abilities[k][j] && !c.focus && !c.age && c.struck.empty() && c.reach()==3);
        }
    }
    Cast combo;
    float balance=250;
    auto buy=[&](float amount){if(amount>balance)return false;balance-=amount;return true;};
    for(int i=0;i<5;i++){
        assert(combo.start(chain,i%2?2:4,buy));
        assert(combo.nominal==(i%2?19.f:23.f)*(1.f+i*.25f));
        combo.tick(.17f);
    }
    assert(combo.depth==5);
    combo.tick(.63f);
    assert(combo.start(chain,2,buy) && combo.nominal==19.f && combo.depth==1);
    Cast shortMove;
    assert(shortMove.start(nunchaku,1,buy));
    shortMove.tick(.55f);
    assert(!shortMove.spell && shortMove.start(nunchaku,4,buy) && shortMove.nominal==17.5f);
    puts("90 ordered mid-move transitions, 5-step escalation, expiry, short recovery and rollback passed.");
    Cast arc;
    int debit=0;
    assert(arc.start(chain,1,[&](float){++debit;return true;}));
    arc.tick(1);
    assert(arc.reach()>5 && !arc.recall(2) && arc.recall(1));
    assert(!arc.recall(1) && arc.reach()==0 && debit==1);
    arc.tick(1.2f);
    assert(!arc.spell);
    puts("15 move profiles: debit, chord routing, recovery, endpoint travel, breaks and pitch passed.");
}
