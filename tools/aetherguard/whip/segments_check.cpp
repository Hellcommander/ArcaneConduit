#include "../../../MadScience/plugins/ArcaneConduit/src/AdaptiveWhip.h"
#include "../../../MadScience/plugins/ArcaneConduit/src/ChainDynamics.h"
#include "../../../MadScience/plugins/ArcaneConduit/src/MeleeMesh.h"
#include "../../../MadScience/plugins/ArcaneConduit/src/MeleeDamage.h"
#include <cassert>
#include <iostream>
#include <fstream>
#include <filesystem>
#include <set>

using namespace ARC::AdaptiveWhip;
struct V {
    float x{},y{},z{};
    float Dot(V b)const{return x*b.x+y*b.y+z*b.z;}
    V operator+(V b)const{return {x+b.x,y+b.y,z+b.z};}
    V operator-(V b)const{return {x-b.x,y-b.y,z-b.z};}
    V operator*(float t)const{return {x*t,y*t,z*t};}
};
using Model=Lash<V>;
using Point=ARC::WeaveSpatial::Point;
using Part=ARC::WeaveSkin::Part;
Part triangle(Point a,Point b,Point c,Point delta={}) {
    Part result{std::make_shared<ARC::WeaveSkin::Shape>()};
    result.shape->indices={0,1,2};
    for(auto p:{a,b,c}) {
        result.points.push_back({p-delta,p});
        result.bounds.Add(p-delta);
        result.bounds.Add(p);
    }
    result.Refit();
    return result;
}
int main(){
    using ARC::MeleeMesh::contact;
    auto body=triangle({0,0,0},{1,0,0},{0,1,0});
    {
        using namespace ARC::MeleeMesh;
        Materials db;
        assert(db.insert("Sword|Custom edge|7.8 .85 .99 0"));
        assert(db.insert("@armor|Custom plate|4 .91 0 95"));
        assert(!db.insert("@armor|bad|4 1.1 0 20") && !db.insert("W|bad|-2 .5 0 0"));
        assert(!db.insert("W|bad|1 .5 0 0 junk"));
        assert(db.insert("W|X|2 .2 0 0") && !db.insert("W|X|4 .4 0 0") && !db.find("W","X"));
        assert(db.weapon("Sword","Custom edge").sharpness==.99f);
        assert(db.weapon("Sword","bowiehandle",true).sharpness==0);
        assert(db.weapon("Sword","AW_Link_03").sharpness==0 && db.weapon("Sword","AW_Edge_03").sharpness>0);
        assert(db.armor("Outfit_Miner_Jumpsuit_LowerBody_F:0").resistance<db.armor("Spacesuit_Assault_UpperBody_01_F:0").resistance);
        assert(db.armor("Custom plate").resistance==95);
        Interface m{db.weapon("Sword","Custom edge"),db.armor("Custom plate")};
        const auto scale=[&](){return m.apply(.6f,1,6);};
        const auto sharp=scale();
        m.incidence=.3f; assert(scale()<sharp);
        m.incidence=1; m.tool.hardness=.1f; assert(scale()<sharp);
        m.tool.hardness=.85f; m.tool.density=1; assert(scale()<sharp);
        m.tool.density=7.8f; m.tool.sharpness=0; assert(scale()<sharp && scale()>0);
        m.tool.sharpness=.99f; m.layer.resistance=0; assert(scale()>sharp);
        assert(!m.apply(1,0,5) && m.apply(2,5,8)<=1.6f);
        assert(edgeExposure(body,{{.2,.2,0},1},{0,0,1})==0);
        auto bevel=triangle({-.01,0,0},{.01,0,0},{0,.01,-.01});
        assert(edgeExposure(bevel,{{0,0,0},1},{0,0,1})>.9f);
        for(const auto& rig:profiles) {
            auto fraction=[&](unsigned seat){return seatFraction(seat,rig.last(),rig.tipMass,
                [](unsigned i){return i==1?2.f:4.f;});};
            float sum=0;
            for(unsigned i=0;i<rig.seats;++i) sum+=fraction(i);
            assert(std::abs(sum-1)<1e-5 && std::abs(fraction(rig.last())/fraction(1)-2*rig.tipMass)<1e-5);
        }
        MassMoments mass;
        mass.add(body,1,1);
        mass.add(triangle({2,0,0},{3,0,0},{2,1,0}),1,3);
        assert(std::abs(mass.sum.x/mass.area-(1./3+1.5))<1e-6);
        std::cout<<"Material overrides, blade flat versus bevel, armor, density and five rig mass budgets passed.\n";
    }
    for(double fps:{120.,144.,240.}) {
        using namespace ARC::MeleeMesh;
        const auto dt=1./fps;
        const auto z=3.5*dt;
        auto skin=triangle({.1,.1,z},{.2,.1,z},{.1,.2,z},{0,0,2*z});
        skin.shape->bones.push_back({"L_Foot",{}});
        skin.shape->width=1;
        skin.shape->weights.assign(3,{0,65535});
        auto foot=limbSurface(skin,true);
        assert(!limbSurface(skin,false).shape);
        skin.shape->bones[0].name="R_Middle1";
        assert(limbSurface(skin,false,true).shape && !limbSurface(skin,true,true).shape);
        const auto hit=contact(foot,body,true);
        assert(hit && std::abs(hit.time-.5)<.001);
        const auto a=travel(foot,hit),b=travel(body,hit);
        const auto v=a.displacement;
        assert(std::abs(impactSpeed(v,b.displacement,b.normal,dt)-7)<.001);
        assert(std::abs(impactSpeed(v,{},Point{.8660254,0,.5},dt)-3.5)<.001);
        assert(impactSpeed(v,{},Point{1,0,0},dt)==0);
        assert(impactSpeed(v,v,b.normal,dt)==0 && impactSpeed({},v,b.normal,dt)==0);
        assert(std::abs(impactSpeed(v,v*.5,b.normal,dt)-3.5)<.001);
        assert(impactSpeed(v,v*(-.25),b.normal,dt)>7);
        assert(impactSpeed(v,{},b.normal,0)==0);
        const auto lash=[&](double inward,double target,double slide) {
            return impactSpeed({slide*dt,0,inward*dt},{0,0,target*dt},{0,0,1},dt,38,whipMinNormalSpeed);
        };
        assert(lash(1.99,0,18)==0 && lash(1.9,-7,0)==0);
        assert(lash(6,4.1,0)==0 && lash(0,-8,0)==0);
        assert(lash(2,0,0)==2 && lash(7,3,9)==4);
        // One link enters, stays in contact, leaves, then enters again.
        // Each step moves at 6 m/s except the resting overlap.
        const auto entry=[&](double start,double end) {
            auto link=triangle({.1,.1,end*dt},{.2,.1,end*dt},{.1,.2,(end+8)*dt},
                               {0,0,(end-start)*dt});
            return contact(link,body,true) && !edges(link,body,true) && lash(end-start,0,0)>0;
        };
        assert(entry(5,-1));
        assert(!entry(-1,-7) && !entry(-7,-7) && !entry(-7,-1) && !entry(-1,5));
        assert(entry(5,-1) && !entry(.5,-.5));
        skin.points[1].a.z-=dt;
        const auto toe=travel(skin,{{.2,.1,z},1});
        assert(std::abs(toe.displacement.z/dt-8)<.001);
    }
    std::cout<<"Foot selection, rotation, normal velocity and moving targets passed at 120/144/240 FPS.\n";
    {
        using namespace ARC::MeleeMesh;
        MassMoments bar;
        bar.add({-1,-.1,0},{1,-.1,0},{1,.1,0});
        bar.add({-1,-.1,0},{1,.1,0},{-1,.1,0});
        assert(bar.fraction({0,0,0},{0,1,0})==1);
        assert(bar.fraction({1,0,0},{1,0,0})==1);
        const float end=bar.fraction({1,0,0},{0,1,0});
        assert(end>.25f && end<.26f);
        assert(energyScale(3,7,73.5f)==1 && energyScale(3,3.5f,73.5f)==.25f);
        assert(energyScale(1,8,32)==1 && energyScale(.5f,8,32)==.5f);
        assert(energyScale(3,0,32)==0 && energyScale(3,20,32)==1.6f);
        for(const auto& rig:profiles) {
            float total=0;
            for(unsigned i=0;i<rig.seats;++i) total+=rig.linkMass(4,i);
            assert(std::abs(total-4)<.00001 && !rig.linkMass(4,rig.seats));
            assert(std::abs(rig.linkMass(4,rig.last())/rig.linkMass(4,1)-rig.tipMass)<.00001);
        }
        const auto& flail=profiles[2];
        for(double fps:{120.,144.,240.}) {
            double d[]={6./fps,0,0,0,0,0,1,0,0};
            auto scale=[&](unsigned seat){return energyScale(flail.linkMass(1,seat),
                impactSpeed({d[0],0,0},{d[3],0,0},{d[6],d[7],0},1./fps,38),18);};
            const auto head=scale(flail.last());
            assert(std::abs(head/scale(1)-4.2f)<.0001);
            d[6]=.5;d[7]=std::sqrt(.75);
            assert(std::abs(scale(flail.last())-head*.25f)<.0001);
            d[3]=d[0];
            assert(!scale(flail.last()));
            assert(energyScale(1,6,18,0)==.75f && energyScale(1,6,18,1)==1.25f);
        }
        std::cout<<"Punch energy, rigid inertia, link mass conservation and flail angle passed.\n";
    }
    auto hit=triangle({.25,.25,-.3},{.25,.25,.3},{.5,.25,.3});
    auto gap=triangle({.8,.8,-.3},{.8,.8,.3},{.9,.8,.3});
    assert(contact(hit,body) && contact(body,hit));
    using Damage=ARC::MeleeMesh::SwingDamage;
    using Key=ARC::MeleeMesh::WeaponKey;
    using ARC::MeleeMesh::limbSlot;
    {
        using namespace ARC::MeleeMesh;
        static_assert(!usableSlot(WeaponRole::boot,0,true) && !usableSlot(WeaponRole::boot,1,true));
        static_assert(usableSlot(WeaponRole::boot,noSlot,true) && !usableSlot(WeaponRole::boot,noSlot,false));
        static_assert(usableSlot(WeaponRole::fist,1,true) && !usableSlot(WeaponRole::segmented,noSlot,true));
        int rifle,glove,boot,upgrade,other;
        const void* slots[]={&rifle,&glove,&boot,nullptr};
        auto lookup=[&](unsigned i){return slots[i];};
        assert(resolveSlot(&boot,lookup)==2 && resolveSlot(&other,lookup)==noSlot);
        for(unsigned slot:{2u,noSlot}) {
        ImpactSource kick{1,2,3,slot,&upgrade,{1,2,3}};
        for(auto v:{Verdict::hit,Verdict::blocked,Verdict::miss}) {
            Receipt receipt{kick,7,300};
            std::vector<HitEvent> events{{kick,7,Verdict::hit}};
            for(int i=0;i<6;++i) {
                auto wrong=kick;
                if(i==0) wrong.actor++;
                if(i==1) wrong.target++;
                if(i==2) wrong.form++;
                if(i==3) wrong.slot=0;
                if(i==4) wrong.instance=&other;
                if(i==5) wrong.point[0]+=.1f;
                events.push_back({wrong,8,Verdict::hit});
            }
            assert(receipt.poll(90,events)==Verdict::waiting);
            events.push_back({kick,9,v});
            auto expired=receipt,otherPass=receipt;
            assert(expired.poll(301,events)==Verdict::miss);
            assert(receipt.poll(200,events)==v);
            assert(otherPass.poll(200,events)==Verdict::waiting);
            assert(receipt.poll(200,events)==Verdict::miss);
        }
        }
        std::cout<<"Indexed and unindexed boots, instance attribution, stale and duplicate events, delayed confirmation passed.\n";
    }
    static_assert(limbSlot(false,false)==0 && limbSlot(false,true)==1 &&
                  limbSlot(true,false)==2 && limbSlot(true,true)==3);
    // Simulate an already mitigated hit. Keep the source pointer, physical
    // contact, block fraction and flags intact while applying a move bonus.
    for(float factor:{1.f,1.25f,.65f*1.30f,1.5f*1.1f}) {
        ARC::MeleeMesh::HitStorage native;
        native.bytes.fill(0x5a);
        const unsigned fields[]={0x90,0x94,0x98,0x9c,0xa0,0xb4,0xbc,0xc0};
        for(auto off:fields) native.write(off,32.f);
        native.write(0xb8,.25f);
        auto expected=native;
        assert(native.scale(factor));
        for(auto off:fields) expected.write(off,32.f*factor);
        assert(expected.bytes==native.bytes && native.read<float>(0xb8)==.25f);
        assert(!native.scale(0) && !native.scale(-1) && !native.scale(NAN));
    }
    std::cout<<"Four limb slots and native amount scaling passed. Block fraction and metadata preserved.\n";
    int first{},second{};
    for(unsigned slot:{0u,1u}) {
        const Key equipped{17,45,slot,&first};
        unsigned calls=0;
        const auto fire=[&](unsigned hand){assert(hand==slot);++calls;};
        assert(!equipped.submit({17,45,slot,&second},27,fire));
        assert(!equipped.submit({17,45,1-slot,&first},27,fire));
        assert(!equipped.submit({17,46,slot,&first},27,fire));
        assert(!equipped.submit({18,45,slot,&first},27,fire));
        assert(!equipped.submit(equipped,17,fire) && !equipped.submit(equipped,0,fire));
        assert(!calls && equipped.submit(equipped,27,fire) && calls==1);
        Damage changed;
        assert(changed.begin(0,170,440,true) && changed.advance(170));
        assert(!changed.impact(1,false,[&]{return equipped.submit({17,45,slot,&second},27,fire);}));
        assert(!changed.impact(1,false,[&]{return equipped.submit(equipped,27,fire);}));
        assert(calls==1);
    }
    std::cout<<"Hand, attacker, target, equipped form and same-form instance swap checks passed.\n";
    for(auto fps:{120,144,240}) {
        for(auto scenario:{0,1,2,3,4}) {
            Damage s;
            unsigned calls=0;
            const Key equipped{17,45,0,&first};
            const auto debit=[&](){return equipped.submit(equipped,27,[&](unsigned){++calls;});};
            assert(s.begin(1000,170,440,scenario!=4)==(scenario!=4));
            for(int f=1;f<=fps;++f) {
                if(scenario==3 && f==2) s={};
                if(!s.advance(1000+1000*f/fps)) continue;
                const auto touch=contact(scenario==1?gap:hit,body);
                if(!touch) continue;
                const bool landed=s.impact(touch.time,scenario==2,debit);
                assert(landed==(scenario==0));
                assert(!s.impact(touch.time,false,debit));
            }
            assert(calls==(scenario==0?1:0));
        }
    }
    std::cout<<"Damage ledger passed for hit, gap, shield, cancel and graph rejection at 120/144/240 FPS.\n";
    assert(gap.bounds.Overlaps(body.bounds) && !contact(gap,body));
    auto flat=triangle({.1,.2,0},{.3,.1,0},{.1,.1,0});
    auto flatGap=triangle({.8,.8,0},{.8,.9,0},{.9,.8,0});
    assert(contact(flat,body) && contact(body,flat) && !contact(flatGap,body));
    auto moving=triangle({0,0,.25},{1,0,.25},{0,1,.25},{0,0,1});
    auto crossing=contact(flat,moving);
    assert(crossing && std::abs(crossing.time-.75)<.0001);
    auto fast=triangle({.2,.2,.3},{.2,.3,.3},{.4,.2,.3},{0,0,1});
    auto strike=contact(fast,body);
    assert(strike && std::abs(strike.time-.7)<.0001);
    // A 50 ms special can cross the target in the middle of the interval.
    // Feed only adjacent frame samples, including an uneven cadence.
    for(int rate:{120,144,240,0}) {
        const int varying[]={240,144,120,144};
        double time=0;
        unsigned steps=0,crossings=0;
        while(time<.05) {
            const double dt=1./(rate?rate:varying[steps%4]);
            const double z=12*(time+dt-.019);
            auto special=triangle({.2,.2,z},{.2,.3,z},{.4,.2,z},{0,0,12*dt});
            if(auto h=contact(special,body)) {
                assert(std::abs(time+h.time*dt-.019)<.00001);
                ++crossings;
            }
            time+=dt;
            ++steps;
        }
        assert(crossings==1);
    }
    std::cout<<"Coplanar, moving target and 19 ms crossing at 120/144/240 and variable FPS passed.\n";
    ARC::WeaveSkin::Catalog catalog("Data/SFSE/Plugins/ArcaneConduit/MeleeMeshes/ArcaneConduit.bin");
    unsigned triangles=0;
    for(auto& [key,entry]:catalog.entries) {
        const auto shape=catalog.Find(key.c_str());
        assert(shape);
        triangles+=unsigned(shape->indices.size()/3);
    }
    assert(triangles>0);
    std::cout<<catalog.entries.size()<<" surfaces, "<<triangles<<" triangles. Gap, edge and swept contact passed.\n";
    namespace fs=std::filesystem;
    const fs::path providers="Providers/SFSE/Plugins/ArcaneConduit/MeleeMeshes";
    if(fs::exists(providers)) for(auto& file:fs::directory_iterator(providers)) {
        if(file.path().extension()!=".bin") continue;
        ARC::WeaveSkin::Catalog source(file.path().string().c_str());
        std::set<std::string> weapons;
        assert(!source.entries.empty());
        for(const auto& [key,entry]:source.entries) {
            const auto separator=key.find('\x1f');
            assert(separator!=key.npos && separator && separator+1<key.size());
            weapons.insert(key.substr(0,separator));
            Part part{source.Find(key.c_str())};
            assert(part.shape && part.shape->indices.size()>=3);
            assert(part.Stationary([](Point p){return p;}));
            // Place a test surface across an actual indexed vertex of each
            // imported mesh, then offset that surface beyond all geometry.
            const auto v=part.points[part.shape->indices.front()].b;
            auto surface=[&](double offset) {
                return triangle(v+Point{-.1,offset,-.1},v+Point{.1,offset,-.1},v+Point{0,offset,.1});
            };
            auto touch=contact(part,surface(0));
            assert(touch && !contact(part,surface(100)));
            Damage ledger;
            assert(ledger.begin(0,240,500,true) && ledger.advance(240));
            int count=0;
            const Key held{17,45,1,&first};
            auto debit=[&](){return held.submit(held,27,[&](unsigned hand){assert(hand==1);++count;});};
            assert(ledger.impact(touch.time,false,debit));
            assert(!ledger.impact(touch.time,false,debit) && count==1);
        }
        std::cout<<file.path().filename()<<" read and posed "<<source.entries.size()
                 <<" surfaces for "<<weapons.size()<<" weapons.\n";
    }
    std::ofstream paths("poses.txt");
    for(unsigned n=0;n<profiles.size();++n){
        const auto& rig=profiles[n];
        enabledWeapons[n]=n+1;
        assert(profile(n+1)==&rig && !profile(0) && !profile(777));
        Part tip{catalog.Find((std::string(rig.editor)+"\x1f"+std::string(rig.core)).c_str())};
        assert(tip.shape);
        {
            std::ifstream clips("../Aetherguard-Whip/grips.txt");
            assert(clips && paths);
            State w{};w.weapon=n+1;w.bound=true;w.rig=&rig;
            std::vector<ARC::ChainDynamics::Link<V>> js(rig.seats);
            Model model;
            int clip,move,frame,shift;
            V grip,axis;
            while(clips>>clip>>move>>frame>>shift>>grip.x>>grip.y>>grip.z>>axis.x>>axis.y>>axis.z) {
                if(clip!=3 && clip!=4) continue;
                auto step=[&](bool reset) {
                    model.advance(js,w,1.f/240,grip,axis,V{0,1,0},V{1,0,0},V{0,0,1},V{1,0,0},reset);
                };
                if(!frame) {
                    w.stop();
                    for(int k=0;k<240;++k) step(!k);
                    w.begin(Move(move),move==crack?.3f:.38f,move==crack?.567f:.667f);
                } else {
                    const auto origin=js.front().p,goal=grip;
                    for(int k=1;k<=8;++k) {
                        grip=origin+(goal-origin)*(k/8.f);
                        w.age=(8*(frame-1)+k)/240.f;
                        step(false);
                    }
                }
                paths<<rig.stem<<" "<<clip<<" "<<frame;
                for(auto& j:js) paths<<" "<<j.p.x<<" "<<j.p.y<<" "<<j.p.z;
                paths<<"\n";
            }
        }
        for(float scale:{.5f,1.f,2.f}) {
            assert(tip.Stationary([&](Point p){return p*scale+Point{0,7,0};}));
            const double y=7+.065*scale;
            auto plane=triangle({-.2,y,-.2},{.2,y,-.2},{0,y,.2});
            assert(contact(tip,plane));
            auto miss=triangle({-.2,y+.03,-.2},{.2,y+.03,-.2},{0,y+.03,.2});
            assert(!contact(tip,miss));
        }
        double reference=-1;
        for(auto fps:{15,30,60,120,144,240}) {
            float dt=1.f/fps;
            State w{};w.weapon=n+1;w.bound=true;w.rig=&rig;
            std::vector<ARC::ChainDynamics::Link<V>> js(rig.seats);
            Model model;
            auto step=[&](float x=0.f,bool reset=false){
                model.advance(js,w,dt,V{x,0,0},V{0,1,0},V{0,1,0},V{1,0,0},V{0,0,1},V{1,0,0},reset);
                for(unsigned i=1;i<rig.seats;++i) {
                    const auto d=Model::len(js[i].p-js[i-1].p);
                    assert(std::isfinite(d) && d>0);
                    if(i==1 || &rig==&profiles[3]) assert(std::abs(d-rig.grip)<1e-4f);
                }
            };
            step(0,true);
            for(int i=0;i<fps*2;++i) step();
            float sag=-js.back().p.z;
            assert(sag>.04f);
            for(int i=0;i<fps;++i) step(.12f*std::sin(6.283185f*i/fps));
            w.begin(crack,.3f,.567f);
            float peak=0;
            unsigned hits=0;
            double when=-1;
            auto prior=js.back().p;
            const double reach=rig.grip+rig.extended*(rig.seats-2);
            const auto plane=triangle({-8,.74*reach,-8},{8,.74*reach,-8},{0,.74*reach,8});
            for(int i=1;i<=int(.567f*fps);++i) {
                w.previous=w.age;w.age=i*dt;step();
                peak=std::max(peak,Model::len(js.back().p));
                if(fps>=120 && w.window()) {
                    assert(tip.Pose([&](unsigned,Point local){
                        return ARC::WeaveContact::Vertex{local+Point{prior.x,prior.y,prior.z},
                            local+Point{js.back().p.x,js.back().p.y,js.back().p.z}};
                    }));
                    if(auto impact=contact(tip,plane,true);impact &&
                       (&rig==&profiles[0] ? !ARC::MeleeMesh::edges(tip,plane,true) : w.accept(w.window(),42))) {
                        ++hits;
                        when=w.previous+impact.time*dt;
                        if(&rig!=&profiles[0]) assert(!w.accept(w.window(),42));
                    }
                }
                prior=js.back().p;
                if(w.window() && w.smoothContact(w.age)) assert(w.canDisarm(1,rig.last(),true)==rig.disarm);
                assert(!w.canDisarm(1,rig.last()-1,true));
            }
            assert(peak<=rig.grip+rig.extended*(rig.seats-2)+.001f);
            w.stop();w.guard=true;
            for(int i=0;i<fps;++i) step();
            for(unsigned i=2;i<rig.seats;++i) assert(std::abs(Model::len(js[i].p-js[i-1].p)-rig.packed)<.0001f);
            if(fps>=120) {
                std::cout<<rig.stem<<" "<<fps<<" FPS sag="<<sag<<" peak="<<peak<<" hit="<<when<<" count="<<hits<<std::endl;
                assert(hits==1);
                if(reference<0) reference=when;
                assert(std::abs(when-reference)<.012);
            }
        }
    }
}
