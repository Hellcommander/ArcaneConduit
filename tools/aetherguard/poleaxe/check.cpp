#include "../../../MadScience/plugins/ArcaneConduit/src/GravityPoleaxe.h"
#include "../../../docs/Aetherguard-Concepts/Combat/Loadout.h"
#include <array>
#include <cstdint>
#include <vector>
#include <limits>
#include <optional>
#include "../../../MadScience/plugins/ArcaneConduit/src/MeleeMesh.h"
#include <cassert>
#include <iostream>
using namespace ARC::GravityPoleaxe;
struct V {
    float x,y,z;
    V operator-(V b) const {return {x-b.x,y-b.y,z-b.z};}
    V operator*(float s) const {return {x*s,y*s,z*s};}
    float Dot(V b) const {return x*b.x+y*b.y+z*b.z;}
};
int main() {
    using namespace aetherguard;
    Gear gear{};
    gear.primary=true;
    gear.grip=ResolveGrip(3);
    gear.fists[0]=WeaponStats{};
    assert(gear.Paired(Side::left) && gear.LeadIndex()==0 && gear.Source(Side::left,Input::chain));
    std::array<int,6> ids{11,0,22,33,44,0};
    assert(paired(ids,ids));
    for(int i:{0,2,3,4}) {
        auto missing=ids; missing[i]=0;
        assert(!paired(missing,ids) && !paired(missing,missing));
    }
    Spin tap;
    assert(tap.step(.1f,true,true,false,false)==Spin::winding);
    assert(tap.step(.01f,false,false,false,false)==Spin::cast);
    for (int fps:{30,60,120,144}) {
        float dt=1.f/fps;
        Spin flight;
        float height=0;
        assert(Rotor::thrust(0)==0 && Rotor::thrust(.6f)==0);
        assert(Rotor::ceiling()>3.f && Rotor::thrust(1)==1);
        for(int i=0;i<fps*2;++i) {
            flight.step(dt,i==0,true,true,false);
            float spool=flight.rotor;
            if (flight.age<.58f) assert(!Rotor::deployment(spool));
            if (Rotor::thrust(spool)>0) assert(Rotor::cone(spool,0)>0);
            height+=2.6f*dt*Rotor::thrust(spool);
        }
        assert(height>3.f && Rotor::deployment(flight.rotor)==1);
        assert(Rotor::span*std::sin(Rotor::cone(1,0))>.37f);
        assert(Rotor::braking(0,1)==1 && Rotor::braking(1,0)==1);
        assert(Rotor::braking(1,1)>.7f && Rotor::braking(1,1)<.8f);
        Spin landing;
        Descent descent;
        descent.begin(3.f);
        float above=3.f;
        for(int i=0;i<fps*8 && above>.055f;++i) {
            const float next=descent.step(dt,above,landing);
            assert(next<above && above-next<1.51f*dt);
            above=next;
        }
        assert(above<=.055f && descent.age>2 && descent.age<4 && landing.rotor==1);
        assert(descent.flareAngle>.9f && Rotor::cone(landing.rotor,descent.flareAngle)>Rotor::cone(1,0));
        Orbit view;
        for(int i=0;i<fps;++i) view.update(dt,1);
        assert(view.distance()>5.7f && view.ease()==1 && view.pitch(0)>.50f);
        assert(view.clip(dt,6)>5.7f && view.clip(dt,1.4f)==1.4f && view.clip(dt,6)<2.5f);
        Spin paid;
        float base=0,rotor=0,heading=0;
        for (int i=0;i<fps;++i) {
            paid.rotor=0; base+=paid.cost(dt);
            paid.rotor=1; rotor+=paid.cost(dt);
            heading=Momentum::steer(heading,(i+1)*dt*6.2831853f,dt);
        }
        assert(std::abs(base-10)<.001f && std::abs(rotor-19)<.001f);
        assert(std::abs(heading-6.2831853f)<.001f);
        assert(Momentum::steer(3.13f,-3.13f,dt)>3.13f);
        Momentum carry;
        carry.release(24,4.8f);
        float traveled=0,afterSpin=0;
        for (int i=0;i<fps*2;++i) {
            const bool spinning=carry.retract<=0;
            const auto before=carry.speed;
            const auto d=carry.advance(dt);
            assert(carry.speed<=before && d>=0 && traveled+d<4.801f);
            traveled+=d;
            if (spinning) afterSpin+=d;
        }
        assert(afterSpin>2.6f && traveled>4.79f && carry.speed==0);
        carry.release(24,.4f);
        assert(std::abs(carry.advance(.1f)-.4f)<.001f && carry.speed==0);
        assert(Momentum::resistance(true,0)>0);
        assert(Momentum::resistance(false,1.225f)>0);
        assert(Momentum::resistance(false,0)==0);
        carry.release(24,.4f);
        float drift=0;
        for(int i=0;i<fps*10;++i) drift+=carry.advance(dt,Momentum::resistance(false,0),false);
        assert(std::abs(drift-240)<.01f && carry.speed==24 && carry.retract==0);
        carry.advance(dt,Momentum::resistance(false,1.225f),false);
        assert(carry.speed<24 && carry.speed>0);
        const float reduced=carry.speed;
        carry.advance(dt,0,false);
        assert(carry.speed==reduced);
        Spin spin;
        int hits=0;
        float slow=0,fast=0;
        for(int i=0;i<fps*2;++i) {
            if(spin.step(dt,!i,true,false,false)==Spin::strike) ++hits;
            slow=Heat::advance(slow,dt,0,dt*10);
            fast=Heat::advance(fast,dt,dt*5,dt*10);
        }
        assert(hits==6 && spin.active && spin.rotor==0);
        assert(std::abs(slow-22)<.01 && std::abs(fast-62)<.01);
        assert(!spin.liftInput(dt,true,false,true));
        spin.finishPull(false);
        assert(!spin.liftInput(dt,false,false,false));
        assert(!spin.liftInput(dt,true,false,true));
        spin.finishPull(true);
        for(int i=0;i<fps/3;++i)
            spin.step(dt,false,true,spin.liftInput(dt,false,false,false),false);
        assert(spin.rotor>.99f);
        for(int i=0;i<fps;++i)
            spin.step(dt,false,true,spin.liftInput(dt,false,false,false),false);
        assert(spin.rotor==0);
        assert(spin.step(dt,false,false,false,false)==Spin::stop);
        assert(spin.step(.25f,false,true,true,false)==Spin::stop);
        assert(spin.step(dt,false,true,true,true)==Spin::stop);
    }
    assert(Heat::excess(100)==0 && Heat::excess(150)==.5f && Heat::excess(200)==1);
    assert(Heat::advance(199,.1f,1,1)==200 && Heat::advance(1,.1f,0,0)==0);
    assert(Heat::advance(0,.1f,12,1)==1.1f);
    assert(Heat::exposure(40,10)==.5f && Heat::exposure(85,25)==0);
    assert(Heat::windCost(true)>Heat::windCost(false));
    assert(Moves::valid(Moves::defaults) && Moves::valid("783212"));
    assert(!Moves::valid("079500") && !Moves::valid("0745000") && !Moves::valid("x74500"));
    assert(Moves::sustain(1,1,'0','0')==19 && Moves::sustain(1,0,'1','0')==13.5f);
    assert(Moves::impulse(0,V{0,1,0}).y<0 && Moves::impulse(1,V{0,1,0}).y>0);
    assert(Moves::impulse(2,V{}).z>0 && Moves::impulse(3,V{}).z<0);
    GuardBreak guard;
    guard.age=.23f; assert(std::abs(guard.yaw()-3.141593f)<.001f);
    guard.age=.47f; assert(guard.exposed() && !guard.ready());
    guard.age=.87f; assert(!guard.exposed() && !guard.ready());
    guard.age=2; assert(guard.ready());
    using namespace ARC;
    WeaveSkin::Catalog catalog("Build/GravityPoleaxe/Data/SFSE/Plugins/ArcaneConduit/MeleeMeshes/Gyre.bin");
    assert(catalog.entries.size()==2);
    WeaveSkin::Part point{catalog.Find("GyreContact\x1fGyrePoint")};
    WeaveSkin::Part edge{catalog.Find("GyreContact\x1fGyreEdge")};
    assert(point.shape && edge.shape && point.shape->indices.size()==24 && edge.shape->indices.size()==384);
    using P=WeaveSpatial::Point;
    auto motion=[](unsigned,P p){return WeaveContact::Vertex{p,p+P{0,.5,0}};};
    assert(point.Pose(motion) && edge.Pose(motion));
    WeaveSkin::Part sheet{std::make_shared<WeaveSkin::Shape>()};
    sheet.shape->indices={0,1,2};
    auto probe=[&](double x,double y) {
        sheet.shape->extra={{x-.04,y,-.06},{x+.04,y,-.06},{x,y,.06}};
        assert(sheet.Pose([](unsigned,P p){return WeaveContact::Vertex{p,p};}));
    };
    probe(0,1.74);
    assert(MeleeMesh::contact(point,sheet,true) && !MeleeMesh::contact(edge,sheet,true));
    probe(.30,1.16);
    assert(!MeleeMesh::contact(point,sheet,true) && MeleeMesh::contact(edge,sheet,true));
    probe(.60,1.25);
    assert(!MeleeMesh::contact(point,sheet,true) && !MeleeMesh::contact(edge,sheet,true));
    std::cout<<"Gyre pairing, chain carry, vacuum inertia, 360 steering, orbit camera, landing, Essence, rotor, heat, loadouts, guard break, exported mesh contact and 30-144 Hz timing passed\n";
}
