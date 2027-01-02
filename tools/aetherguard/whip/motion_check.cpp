// Portable checks and pose capture for the same lash that drives the game mesh.
#include "../../../MadScience/plugins/ArcaneConduit/src/AdaptiveWhip.h"
#include "../../../MadScience/plugins/ArcaneConduit/src/ChainDynamics.h"
#include <cassert>
#include <iostream>
#include <fstream>
#include <string>
using namespace ARC::AdaptiveWhip;
struct V {
    float x{},y{},z{};
    float Dot(V b)const{return x*b.x+y*b.y+z*b.z;}
    V operator+(V b)const{return {x+b.x,y+b.y,z+b.z};}
    V operator-(V b)const{return {x-b.x,y-b.y,z-b.z};}
    V operator*(float t)const{return {x*t,y*t,z*t};}
};
using Model=Lash<V>;
using Joints=std::array<ARC::ChainDynamics::Link<V>,12>;
constexpr V right{1,0,0},forward{0,1,0},up{0,0,1};
void drive(Joints& js,Model& model,State& w,float dt,V grip,bool reset=false) {
    model.advance(js,w,dt,grip,V{.32f,.85f,.42f},forward,right,up,right,reset);
    for(unsigned i=1;i<12;++i){
        float distance=Model::len(js[i].p-js[i-1].p);
        const float limit=w.rig->extended+(w.move==hook?.075f:0.f);
        assert(std::isfinite(distance) && distance>.065f && distance<limit+.001f);
    }
}
int main(int argc,char** argv){
    constexpr float contact[]={0,.17f,.24f,.30f,.38f,.33f,.41f};
    constexpr float end[]={0,.44f,.5f,.567f,.667f,.6f,1.12f};
    State w{};
    w.bound=true;w.weapon=1;
    const auto resistance=Model::spring(V{1,0,1},up,1,1);
    const auto free=Model::spring(V{1,0,1},up,0,1);
    assert(resistance.z>4*resistance.x && free.z==free.x && resistance.x>free.x);
    if(argc==3){
        std::ifstream input(argv[1]);
        std::ofstream output(argv[2]);
        int clip,m,f,shift;
        V grip,axis;
        Model model;
        Joints js;
        while(input>>clip>>m>>f>>shift>>grip.x>>grip.y>>grip.z>>axis.x>>axis.y>>axis.z){
            if(!f) w.begin(Move(m),contact[m],end[m]);
            w.age=f/30.f;
            if(shift) w.shift(12,[](float){return true;});
            model.advance(js,w,1.f/30,grip,axis,forward,right,up,right,f==0);
            output<<clip<<" "<<f<<" "<<w.window();
            for(unsigned i=0;i<12;i++){
                V p=js[i].p;
                output<<" "<<p.x<<" "<<p.y<<" "<<p.z<<" "<<w.pose(i/11.f).edge;
            }
            output<<" "<<model.plane.x<<" "<<model.plane.y<<" "<<model.plane.z<<"\n";
        }
        assert(input.eof() && output.good());
    }
    for(int fps:{15,24,30,60,120,144,240}){
        for(int m=1;m<=6;m++){
            Joints js;Model model;
            w.begin(Move(m),contact[m],end[m]);
            float dt=1.f/fps,peak=0,peakAge=0,lag=0,lo=10,hi=-10,backLo=10,backHi=-10,reach=0;
            drive(js,model,w,dt,V{},true);
            for(int f=1;f<=int(end[m]*fps);f++){
                w.age=f*dt;
                drive(js,model,w,dt,V{});
                auto& tip=js.back();
                float speed=Model::len(tip.p-tip.last)/dt;
                if(speed>peak && w.age<=contact[m]+.12f){ peak=speed;peakAge=w.age; }
                lag=std::max(lag,Model::len(tip.p-tip.rest));
                if(w.window()==1){lo=std::min(lo,tip.p.x);hi=std::max(hi,tip.p.x);
                    reach=std::max(reach,Model::len(tip.p-js.front().p));}
                if(w.window()==2){backLo=std::min(backLo,tip.p.x);backHi=std::max(backHi,tip.p.x);}
            }
            if(m==crack) std::cout<<fps<<" Hz primary range "<<reach<<std::endl;
            if(m==hook) {
                assert(reach>4.49f && reach<4.94f);
                std::cout<<fps<<" Hz Sky Lash range "<<reach<<std::endl;
            } else if(m!=cut) assert(reach>3.5f && reach<4.50f);
            else assert(reach<.84f);
            assert(peak>1 && lag>.001f);
            if(m==6) assert(lo<0 && hi>0 && backLo<0 && backHi>0);
            if(fps==120 || m==6) {
                std::cout<<fps<<" Hz "<<ids[m]<<" peak "<<peak<<" m/s at "<<peakAge<<" lag "<<lag<<" x "<<lo<<","<<hi;
                if(m==6) std::cout<<" return "<<backLo<<","<<backHi;
                std::cout<<std::endl;
            }
        }
    }
    Joints js; Model model;
    w.begin(crack,.3f,.567f);
    drive(js,model,w,.01f,V{},true);
    for(int i=1;i<=30;i++){w.age=i*.01f;drive(js,model,w,.01f,V{});}
    auto& tip=js.back();
    auto before=tip.p;
    model.velocity[11]=up*-4.f;
    std::vector<ARC::ChainDynamics::Contact<V>> hits{{before,up,.018f,true,11,42}};
    model.deflect(js,hits);
    assert(tip.contact && model.velocity[11].z>0 && tip.p.z>before.z);
    hits={{js[5].p,up,.08f,true,5,43}};
    model.deflect(js,hits);
    for(unsigned i=1;i<12;++i)
        assert(Model::len(js[i].p-js[i-1].p)<=Model::len(js[i].rest-js[i-1].rest)+1e-5f);
    w.begin(reap,.41f,1.12f);
    w.age=.41f;
    Joints left{},rightward{};
    Model a,b;
    for(int i=0;i<32;++i) {
        a.advance(left,w,.01f,V{},forward-right,forward,right,up,right,!i);
        b.advance(rightward,w,.01f,V{},forward+right,forward,right,up,right,!i);
    }
    std::cout<<"Handle response "<<left[1].p.x<<" to "<<rightward[1].p.x<<std::endl;
    assert(rightward[1].p.x-left[1].p.x>.1f);
    assert(b.advance(rightward,w,.01f,V{1,0,0},forward,forward,right,up,right,false));
    std::cout<<"Handle steering, bound spans and discontinuity detection passed\n";
    w.stop();w.stowed=true;
    drive(js,model,w,.01f,V{20,30,1});
    assert(Model::len(model.velocity[11])==0 && !w.window());
    std::cout<<"Contact recoil and reset passed\n";
    {
        struct Keys {
            std::vector<int*> list;
            bool HasKeyword(int* k){return std::find(list.begin(),list.end(),k)!=list.end();}
            bool AddKeyword(int* k){list.push_back(k);return true;}
        };
        struct Weapon:Keys {Keys attachParents;} weapon;
        int keys[9]{};
        std::array<int*,6> sockets{keys,keys+1,keys+2,keys+3,keys+4,nullptr};
        const std::array families{keys+6,keys+7};
        weapon.attachParents.AddKeyword(keys+8);
        assert(!bindWorkbench(weapon,sockets,families));
        assert(weapon.list.empty() && weapon.attachParents.list.size()==1);
        sockets.back()=keys+5;
        assert(bindWorkbench(weapon,sockets,families));
        assert(bindWorkbench(weapon,sockets,families));
        assert(weapon.list.size()==2 && weapon.attachParents.list.size()==7);
        assert(weapon.attachParents.HasKeyword(keys+8));
        std::cout<<"Runtime sockets, missing provider, repeat binding and foreign socket passed\n";
    }
    {
        State s{};
        s.bound=true;s.weapon=1;
        s.begin(wave,.38f,.667f);
        s.previous=.34f;s.age=.38f;
        assert(s.canDisarm(1,11,true) && !s.canDisarm(1,11,false));
        for(unsigned i=0;i<11;++i) assert(!s.canDisarm(1,i,true));
        assert(!s.canDisarm(2,11,true));
        assert(s.tipContact(V{},forward,forward*.99f,false));
        assert(!s.tipContact(V{},forward,forward*.97f,false));
        assert(s.tipContact(V{},forward,forward*.6f,true));
        assert(!s.tipContact(V{},V{},V{},true));
        assert(onHand(forward*.05f+right*.07f,V{},forward*.11f));
        assert(!onHand(forward*.05f+right*.08f,V{},forward*.11f));
        assert(!onHand(forward*.24f,V{},forward*.11f));
        assert(!onHand(V{},V{},V{}) && !onHand(V{},V{},forward));
        assert(sweepCapsule(right*-.2f,right*.2f,V{},forward*.1f,.073f)==.5f);
        assert(sweepCapsule(right*-.2f+up*.074f,right*.2f+up*.074f,V{},forward*.1f,.073f)<0);
        assert(sweepCapsule(forward*-.13f,forward*.2f,V{},forward*.1f,.073f)>=0);
        assert(sweepCapsule(V{},V{},V{},forward*.1f,.073f)<0);
        assert(s.accept(1,123) && !s.accept(1,123));
        auto paid=[](float){return true;};
        assert(s.shift(0,paid) && !s.canDisarm(1,11,true));
        s.begin(wave,.38f,.667f);
        s.age=.10f;assert(s.shift(0,paid));
        s.age=.24f;assert(s.shift(0,paid));
        s.previous=.32f;s.age=.38f;
        assert(s.canDisarm(1,11,true));
        assert(!s.tipContact(V{},forward,forward*.1f,true));
        assert(s.tipContact(V{},forward,forward*.9f,true));
        s.guard=true;assert(!s.canDisarm(1,11,true));s.guard=false;
        s.anchor.active=true;assert(!s.canDisarm(1,11,true));
        s.begin(cut,.17f,.44f);s.age=.17f;assert(!s.canDisarm(1,11,true));
        s.begin(reap,.41f,1.12f);s.age=.41f;assert(!s.canDisarm(1,11,true));
        s.age=.79f;assert(s.window()==2 && !s.canDisarm(2,11,true));
        std::cout<<"Tip-only disarm, grip limits, shift timing and duplicate rejection passed\n";
    }
    std::ofstream tether;
    if(argc==2) tether.open(argv[1]);
    for(int fps:{15,24,30,60,120,144,240}) {
        State s;
        s.bound=true;s.weapon=1;
        s.begin(hook,.33f,.60f);
        s.anchor={true,123,{0,5,1.5f}};
        Joints links{};
        Model lash;
        const float dt=1.f/fps;
        float y=0;
        bool attached=false;
        float longest=0,shortest=10;
        for(int f=0;f<=fps;++f) {
            s.previous=s.age;
            s.age=f*dt;
            y+=s.anchor.distance(s.previous,s.age,5-y);
            lash.advance(links,s,dt,V{0,y,1.3f},forward,forward,right,up,right,f==0,V{0,y-links[0].p.y,0});
            if(fps==60 && tether.is_open() && s.age<=.601f) {
                const auto t=s.terminal(s.age);
                tether<<f<<" "<<t.point<<" "<<t.hook<<" "<<t.exit();
                for(auto& j:links) tether<<" "<<j.p.x<<" "<<j.p.y<<" "<<j.p.z;
                tether<<'\n';
            }
            assert(!s.window() && !s.blades);
            assert(s.shift(12,[](float){assert(false);return false;}));
            assert(std::abs(Model::len(links[1].p-links[0].p)-.142f)<1e-5f);
            if(s.age>=Anchor::latch && s.age<=Anchor::release) {
                const V d=links.back().p-links[10].p;
                const V end=links.back().p+Model::unit(d,forward)*s.terminal(s.age).exit();
                assert(Model::len(end-V{0,5,1.5f})<1e-4f);
                longest=std::max(longest,Model::len(d));
                shortest=std::min(shortest,Model::len(d));
                attached=true;
            }
        }
        assert(attached && longest>.36f && shortest<.21f);
        assert(std::abs(y-3.95f)<1e-4f && s.anchor.distance(.3f,.4f,8)==0);
        s.stop();
        assert(!s.anchor.active && s.anchor.distance(.3f,.4f,4)==0);
        s.begin(wave,.38f,.667f);
        s.age=.38f;
        lash.advance(links,s,dt,V{0,y,1.3f},forward,forward,right,up,right,true);
        const float extended=Model::len(links[6].p-links[5].p);
        s.stop();
        s.guard=true;
        auto step=[&] { lash.advance(links,s,dt,V{0,y,1.3f},forward,forward,right,up,right,false); };
        step();
        const float closing=Model::len(links[6].p-links[5].p);
        assert(closing>.053f && closing<extended);
        for(int f=0;f<fps;++f) step();
        float span=0;
        for(int i=1;i<12;i++) span+=Model::len(links[i].p-links[i-1].p);
        assert(std::abs(span-.672f)<1e-4f && !s.window());
        const auto point=links[6].p;
        lash.strikeGuard(links,{point.x,point.y,point.z,3.f});
        assert(lash.rate[6]==3 && lash.rate[5]==0 && lash.rate[7]==0);
        float shared=0;
        for(int f=0;f<fps;f++) {
            step();
            shared=std::max(shared,std::min(lash.deflection[5],lash.deflection[7]));
            assert(lash.deflection[0]==0 && std::isfinite(links.back().p.y));
        }
        assert(shared>.0001f && std::abs(lash.deflection[6])<1e-5f);
        s.guard=false;
        for(int f=0;f<fps;++f) step();
        assert(lash.brace==0 && lash.rate[6]==0);
    }
    std::cout<<"Fixed tether, pull bounds, packed guard, adjacent load sharing and damping passed at 15-240 Hz\n";
}

