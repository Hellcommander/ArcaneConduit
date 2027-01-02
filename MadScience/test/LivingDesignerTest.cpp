#include "../plugins/CreatureMount/src/LivingDesigner.h"
#include "../plugins/ShipWeaponPowers/src/UnityEgg.h"
#include "../plugins/CreatureMount/src/LivingWeapons.h"
#include "../plugins/CreatureMount/src/Emitter.h"
#include <cassert>
#include "../plugins/CreatureMount/src/GraftImpact.h"
#include "../plugins/CreatureMount/src/DeckTraffic.h"
#include <cstdio>
#include <string>
using namespace CMT::Designer;
int main(){
    {
        using namespace Traffic;
        assert(decks.size()==8&&!decks.contains("Horn Scythe"));
        Frame frame{{40,-10,1},0,1};
        Vec origin{0,0,3.05f}, goal{0,3,3.05f};
        const Deck hall{3,{{-2,2,-1,4}},{}};
        const auto world=frame.world(goal);
        assert(std::abs(frame.local(world).y-goal.y)<.001f);
        for(auto& [name,d]:decks){
            auto panel=d.panels.front();
            Vec p0{(panel.l+panel.r)/2,(panel.b+panel.t)/2,d.floor+.05f};
            auto landing=next(d,frame,{},p0,.32f,1.9f,0,{},{});
            assert(landing);
            auto second=next(d,frame,{},p0,.32f,1.9f,0,{{*landing,.32f}},{});
            assert(second && std::hypot(second->x-landing->x,second->y-landing->y)>.75f);
        }
        assert(!next(hall,frame,{},goal,.3f,2.5f,0,{},{}));
        assert(!next(hall,frame,{},goal,2.5f,1.8f,0,{},{}));
        auto straight=next(hall,frame,origin,goal,.3f,1.9f,1,{},{});
        assert(straight&&straight->x==0&&straight->y>0);
        Other moving{{0,.85f,3.05f},.32f};
        auto dodge=next(hall,frame,origin,goal,.3f,1.9f,1,{moving},{});
        assert(dodge&&dodge->x!=0);
        Impact::Box rib{};
        rib.center=frame.world({0,1.5f,4});rib.half={.2f,3,1};
        std::vector<Other> crowd;
        std::vector<Impact::Box> obstacles;
        Space live{hall,frame,.3f,1.9f,crowd,obstacles};
        assert(live.accepts(origin,goal,origin,goal,*straight));
        assert(!live.accepts(origin,goal,{1,0,3.05f},goal,*straight));
        assert(!live.accepts(origin,origin,origin,goal,*straight));
        crowd.push_back(moving);
        assert(!live.accepts(origin,goal,origin,goal,*straight));
        crowd.clear();
        obstacles.push_back(rib);
        obstacles.back().center=frame.world(*straight);
        assert(!live.accepts(origin,goal,origin,goal,*straight));
        std::vector<Passage> used;
        assert(reserve(used,{origin,*straight,.32f}));
        assert(!reserve(used,{*straight,origin,.32f}));
        assert(reserve(used,{{1.4f,0,3},{1.4f,.4f,3},.32f}));
        Geometry mask;
        obstacles.clear();mask.prepare(live);
        assert(mask.open(live,0,*straight));
        crowd.push_back(moving);assert(mask.matches(live)&&!mask.open(live,0,*straight));
        crowd.clear();obstacles.push_back(rib);obstacles.back().center=frame.world(*straight);
        assert(!mask.matches(live));mask.prepare(live);assert(!mask.open(live,0,*straight));
        obstacles.back().axes.x={0,1,0};assert(!mask.matches(live));
        Vec current=origin;
        for(int i=0;i<20;i++){
            auto step=next(hall,frame,current,goal,.3f,1.9f,1,{}, {rib});
            if(!step)break;
            current=*step;
            assert(current.y<1.05f);
        }
        assert(!next(hall,frame,{0,0,0},goal,.3f,1.9f,1,{},{}));
        std::puts("Eight passenger decks, boarding spacing, live detours, heading, size limits and graft blocking passed.");
    }
    Plan p;
    {
        std::vector<Impact::Box> boxes{
            {1,2,3,0,{}, {0,3,0},{1,1,1},{}},
            {1,2,4,1,{}, {0,2,0},{1,1,1},{}}};
        Vec from{0,-5,0},to{0,5,0};
        assert(Impact::select(boxes,from,to,0,99)==&boxes[1]);
        assert(Impact::select(boxes,to,from,2,0)==&boxes[0]);
        assert(Impact::select(boxes,from,to,3,0)==&boxes[0]);
        assert(!Impact::select(boxes,from,to,0,1));
        assert(!Impact::select(boxes,from,to,5,0));
        assert(!Impact::select(boxes,from,{0,.8f,0},0,99));
        GraftHealth h;
        h.parts={{Row{1},0,100},{Row{2},0,100}};
        Impact::Contact a{1,1,Row{2},3,true,{}},b{1,0,Row{1},1,true,{}};
        Impact::distribute(h,{a},.125f,0);
        assert(h.parts[0].hp==100 && h.parts[1].hp==50);
        Impact::distribute(h,{a,b},.125f,0);
        assert(h.parts[0].hp==88 && h.parts[1].hp==12);
        Impact::distribute(h,{a},0,0);
        assert(h.parts[1].hp==12);
        Impact::distribute(h,{a},.25f,0);
        assert(h.parts[0].hp==88 && h.parts[1].hp==0);
        assert(!a.matches(GraftHealth{}));
        Plan supported;
        supported.count=3;
        supported.parents={-1,0,1};
        supported.rows[0][0]=6;
        supported.rows[1][0]=10130;
        supported.rows[2][0]=1;
        GraftHealth structure;
        structure.align(supported);
        structure.wound(0,60);
        structure.wound(1,30);
        structure.apply(supported);
        assert(supported.efficiency[2]==40 && structure.parts[2].hp==100);
        assert(std::abs(supported.strengths[1]-.4f)<.0001f);
        assert(std::abs(actionBill({},Action::Shot,8,false,.4f).at("Arc_DAV_ShipPower")-7.68f)<.001f);
        puts("Directional hits, overlapping boxes, owner isolation, weighted damage and structural transmission passed.");
    }
    const auto& cat=catalogue();
    assert(cat.error.empty() && cat.entries.size()>=68);
    for(const auto& [id,m]:cat.entries){
        Plan each;
        each.count=1;
        each.parents[0]=-1;
        each.rows[0][0]=(id<=6?id:id*10)+(m.linked?10000:0)+(m.natural?10000000:0);
        GraftHealth state;
        state.align(each);
        Impact::Box box{};
        box.half=Impact::bounds(m,1.5f);
        box.axes=angles(Row{0,0,90},0);
        box.center={2,3,4};
        assert(box.entry({2,3,-50},{2,3,50})<1);
        assert(box.entry({2,3,4},{2,3,4})==0);
        assert(box.entry({2,3+box.half.x+.1f,4},{3,3+box.half.x+.1f,4})>1);
        assert(box.entry({2,3,4},{2,3,NAN})>1);
        state.wound(0,55);
        state.apply(each);
        assert(!each.offline[0] && each.efficiency[0]==45 && state.dirty && !state.changed);
        for(auto& [key,n]:m.effects)
            assert(each.effects().at(organEffects.at(key).key)==(n*45+50)/100);
        for(int k=1;k<=5;k++) if(m.traits&(1<<k)) assert(std::abs(each.strengths[k]-.45f)<.0001f);
        state.hit(.25f);
        state.apply(each);
        assert(each.offline[0] && !each.bonuses && each.effects().empty() && each.operating()==OperatingCosts{});
        GraftHealth saved;
        saved.load(nlohmann::json::parse(state.save().dump()));
        assert(saved.parts.size()==1 && saved.parts[0].hp==0);
        int paid=0;
        auto pay=[&](const Bill& cost){
            assert(cost.at("Arc_DAV_ShipPower")== (m.linked?4.f:2.f));
            assert(cost.at("Arc_DAV_BioEnergy")==2.f);
            assert(cost.at("Arc_DAV_Biomass")== (paid?1.f:4.f));
            ++paid;
            return true;
        };
        saved.pulse(each,true,pay); // first pulse after a strike is quiet
        saved.pulse(each,false,pay);
        saved.pulse(each,true,[](const Bill&){return false;});
        assert(!paid && !saved.parts[0].hp);
        for(int i=0;i<12;++i){ saved.pulse(each,true,pay);saved.apply(each); }
        assert(paid==10 && saved.parts[0].hp==100 && !each.offline[0]);
    }
    {
        Plan branch;
        assert(branch.decode("1,0,1,0,0,0,0,0,0,0,100,1,0,0,0,310,6,0,0,0,0,0,0,100,1,0,0,0,1,1,0,0,0,0,0,0,100,1,0,0,0"));
        GraftHealth state;
        state.align(branch);
        state.hit(.25f,0);
        state.apply(branch);
        assert(branch.offline[0] && branch.offline[1] && !branch.offline[2]);
        auto traits=nlohmann::json{{"level",3},{"xp",8},{"mutations",nlohmann::json::array()},
            {"organs",nlohmann::json::array()},{"armor",nlohmann::json::array()},{"grafts",state.save()}};
        auto egg=SWP::Egg::make(0,0x140,"graft",traits,SWP::Egg::Strings(10));
        assert(SWP::Egg::valid(egg));
        GraftHealth hatched;
        hatched.load(egg.at("traits").at("grafts"));
        assert(hatched.parts[0].hp==0 && hatched.parts[1].hp==100);
        assert(SWP::Egg::refresh(egg,0,"graft",traits));
        assert(egg.at("traits").at("grafts")==state.save());
        assert(branch.effects().empty() && branch.bonuses==1 && state.parts[1].hp==100);
        state.hit(.125f,1);
        std::swap(branch.rows[0],branch.rows[2]);
        state.align(branch);
        assert(state.parts[0].hp==50 && !state.parts[2].hp);
        branch.rows[2][0]=11;
        branch.rows[2][2]=50;
        state.align(branch);
        assert(!state.parts[2].hp);
        state.load(nlohmann::json{{"parts",{123}}});
        assert(state.parts.empty());
    }
    puts("Graft damage, branch outages, refit, save, resource starvation and paid regrowth passed.");
    for(const auto& [id,m]:cat.entries) if(id<=68){
        assert(m.branches.size()>=2 && !m.accepts.empty());
        if(id>=24){
            assert(!m.linked && m.branches.size()==3 && !m.effects.empty());
            assert(m.costs.contains("Arc_DAV_Biomass") && m.costs.contains("Arc_DAV_BioEnergy"));
        }
    }
    const auto checkBranches=[&]{
        auto row=[](int code,int socket){
            return ","+std::to_string(code)+","+std::to_string(socket)+",0,0,0,0,0,0,100,1,0,0,0";
        };
        assert(cat.rigs.size()==11);
        for(auto& [name,rig]:cat.rigs){
            // Six sockets and a fork. Each child reaches COM exactly once.
            Plan example;
            std::string encoded="1,1"+row(1,0)+row(310,18)+row(310,30);
            for(int i=1;i<6;i++) encoded+=row(1,i);
            assert(example.decode(encoded));
            example.environment={&rig,1};
            GraftHealth health;
            health.align(example);
            health.apply(example);
            auto report=Structure::solve(example,health.parts,cat);
            assert(report.branch[0].mass==960 && report.root[0].mass==960);
            assert(report.bone[0].mass==1560);
            assert(std::abs(report.bone[0].force-1560*.00980665*std::hypot(.2,.25))<.00001);
            health.wound(0,100);
            health.apply(example);
            report=Structure::solve(example,health.parts,cat);
            assert(!report.root[0].mass && report.bone[0].mass==600);
            assert(health.parts[1].hp==100 && !example.efficiency[1]);
        }
        {
            Plan heavy;
            auto& rig=cat.rigs.at("Space Shark");
            assert(heavy.decode("1,1"+row(1,0)+",310,6,500,0,0,0,0,0,200,1,0,0,0"+row(3,1)));
            heavy.environment={&rig,1};
            GraftHealth health;
            health.align(heavy);
            auto solve=[&]{
                health.apply(heavy);
                return Structure::solve(heavy,health.parts,cat);
            };
            auto report=solve();
            assert(report.root[0].mass==3480 && report.bone[0].mass==3565);
            assert(report.branch[0].ratio>1 && heavy.efficiency[2]==100);
            int healthy=heavy.efficiency[1];
            printf("Shark fixture: %.5f kNm, %.5f utilization, %d%% output.\n",
                report.branch[0].moment,report.branch[0].ratio,healthy);
            health.wound(0,50);
            auto hurt=solve();
            assert(std::abs(hurt.branch[0].ratio-2*report.branch[0].ratio)<.00001);
            assert(heavy.efficiency[1]<healthy && health.parts[1].hp==100);
            health.parts[0].hp=100;
            heavy.environment.gravity=0;
            auto space=solve();
            assert(space.branch[0].force>0 && space.branch[0].ratio<report.branch[0].ratio);
            heavy.environment.gravity=3;
            assert(solve().branch[0].ratio>report.branch[0].ratio);
            Structure::Load balanced;
            balanced.add(100,{5,0,0});
            balanced.add(100,{-5,0,0});
            balanced.assess({},1,10,2);
            assert(balanced.moment==0 && balanced.force>0);
        }
        puts("11 species: socket reactions, bending, gravity, branch failures and mass conservation passed.");
        // Relay with a neural lens, a mechanical power tap and a primary child.
        const auto fork=row(1,0)+row(3,18)+row(10100,30)+row(5,6);
        assert(p.decode("1,0"+fork));
        assert(std::abs(p.poses[1].end.x+1.68f)<.001f && std::abs(p.poses[2].end.x-1.68f)<.001f);
        assert(p.poses[1].outlet.y.x<-.99f && p.poses[2].outlet.y.x>.99f);
        assert(!p.decode("1,0"+fork+row(3,18)) && p.decode("1,1"+fork+row(3,18)));
        assert(!p.decode("1,0"+row(1,0)+row(5,18)) && p.decode("1,1"+row(1,0)+row(5,18)));
        assert(!p.decode("1,1"+row(1,0)+row(5,42)) && !p.decode("1,1"+row(1,18)));
        assert(p.decode("1,0"+row(90,0)+row(6,42)) && p.poses[1].outlet.y.z>.99f);
        assert(p.decode("1,0"+row(10100,0)+row(20140,18)+row(5,19)+row(10000210,30)));
        assert(p.poses[2].root==0 && p.poses[3].outlet.y.x>.99f);
        auto old=nlohmann::json::parse(cat.payload);
        for(auto& entry:old){
            entry.erase("massKg");entry.erase("ratingKN");
            entry["growthNodes"].erase("accepts");
            entry["growthNodes"].erase("branches");
        }
        std::istringstream legacyStream(nlohmann::json{{"version",1},{"modules",old}}.dump());
        Catalogue legacy(legacyStream);
        Plan before;
        const auto chain="1,0"+row(1,0)+row(3,6)+row(5,7);
        assert(before.decode(chain,legacy) && p.decode(chain));
        assert(before.poses[2].end.y==p.poses[2].end.y && p.price(before).empty());
        assert(!p.decode("1,1"+fork,legacy));
        auto bad=nlohmann::json::parse(cat.payload);
        auto rejects=[&]{
            std::istringstream stream(nlohmann::json{{"version",1},{"modules",bad}}.dump());
            return Catalogue(stream).entries.empty();
        };
        auto& branch=bad[0]["growthNodes"]["branches"][0];
        branch["id"]=2; assert(rejects());
        branch["id"]=1; branch["type"]="Unknown"; assert(rejects());
        branch["type"]="Universal"; branch["position"]={0,21,0}; assert(rejects());
        std::puts("Typed branches, mixed origins, overrides and legacy catalogue passed.");
    };
    checkBranches();
    {
        auto graft=[](int id){return ","+std::to_string(id*10)+",2,0,0,0,0,0,0,100,1,0,0,0";};
        std::string build="2,0";
        for(int id=24;id<=68;++id) build+=graft(id);
        assert(p.decode(build));
        auto totals=p.effects();
        for(const auto& [name,spec]:organEffects)
            assert(totals.contains(spec.key) && totals.at(spec.key)>0 && totals.at(spec.key)<=spec.cap);
        assert(p.decode("1,0"+graft(25)+graft(31)+graft(32)+graft(30)));
        auto initial=p;
        assert(p.effects().at(0x198bb8)==2000 && p.effects().at(-1)==4000);
        assert(p.effects().at(0x2dc)==250000 && p.effects().at(0x2b344)==100000);
        assert(p.effects().at(0x5bfa8)==150000);
        assert(p.decode("1,0"+graft(25)+graft(25)+graft(25)+graft(25)));
        assert(p.effects().at(0x198bb8)==6000 && p.effects().at(-1)==12000);
        assert(p.price(initial).at("Arc_DAV_Biomass")==108);
        assert(p.decode("") && p.effects().empty());
        auto data=nlohmann::json::parse(cat.payload);
        for(auto invalid:{nlohmann::json{{"ArbitraryStat",1}},nlohmann::json{{"Cargo",-1}},
                          nlohmann::json{{"ShieldCapacity",601}},nlohmann::json{{"IndustrialBench",.5}}}){
            data[0]["effects"]=invalid;
            std::istringstream stream(nlohmann::json{{"version",1},{"modules",data}}.dump());
            assert(Catalogue(stream).entries.empty());
        }
        std::puts("All 45 organs, capped ship stats, services, DynamicAV costs and removal passed.");
    }
    const auto plasma=cat.entries.at(21).projectile;
    const auto spike=cat.entries.at(22).projectile;
    const auto venom=cat.entries.at(23).projectile;
    {
        const auto& mod=cat.entries.at(23);
        assert(mod.artIndex()==3 && mod.artForm(0)==0x890 && mod.artForm(3)==0x893);
        const std::string saved="1,3,1,5,0,0,0,0,0,90,150,1,0,0,0"
                                ",10000230,18,10,20,30,30,0,0,200,2,0,0,45"
                                ",1,7,0,0,0,0,0,0,100,1,0,0,0";
        auto legacy=cat;
        legacy.entries.at(23).muzzle.reset();
        legacy.entries.at(23).venomMesh=false;
        Plan old;
        assert(p.decode(saved,cat) && old.decode(saved,legacy));
        auto close=[](Vec a,Vec b){return std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<.0001f;};
        const auto& t=p.poses[1];
        assert(p.parents[1]==0 && t.root==5 && t.scale==2.f);
        assert(close(p.poses[2].inlet,t.end) && close(p.poses[2].center,old.poses[2].center));
        const Vec delta=t.launchOrigin(mod)-t.end;
        assert(close(delta,t.rotation.apply({0,.4f,0})));
        assert(!close(delta,t.outlet.apply({0,.4f,0})));
        assert(close(old.poses[1].launchOrigin(legacy.entries.at(23)),t.end));
        assert(p.price(old,cat).empty());
    }
    assert(Emit::speed(spike,false)>Emit::speed(plasma,false));
    assert(Emit::damage(venom,true,2,.5f)==17.5f);
    assert(Emit::damage(venom,false,2,.5f)==venom.damage*.5f);
    assert(Emit::damage(venom,true,2)==35.f && Emit::reach(spike,true)==90.f);
    assert(Emit::shieldFactor(plasma.type)>Emit::shieldFactor(spike.type));
    float total=0;
    for(int i=0;i<=4;i++) total+=Emit::pulse(venom.type,i)*Emit::damage(venom,true,2);
    assert(std::abs(total-35.f)<.001f);
    auto spaceRound=Emit::spaceBolt(80,1800);
    assert(spaceRound.type==Round::Spike && spaceRound.cooldown==0 && spaceRound.range==1800);
    assert(Emit::speed(spaceRound,false)==900 && Emit::damage(spaceRound,false,2,.5f)==40);
    assert(Emit::spaceBolt(10,0).range==3000 && Emit::spaceBolt(10,20000).range==10000);
    auto bolt=Emit::batteryBolt(80.f);
    assert(Emit::speed(bolt,true)==90.f && Emit::reach(bolt,true)==90.f);
    assert(std::abs(Emit::damage(bolt,true,0,.5f)-12.f)<.001f);
    assert(Emit::damage(Emit::batteryBolt(400.f),true,2)==35.f);
    assert(Emit::damage(Emit::batteryBolt(0),true,0)==12.f);
    assert(!Emit::missileArt(Round::None));
    assert(std::string(Emit::missileArt(Round::Venom))!=Emit::missileArt(Round::Spike));
    assert(std::string(Emit::missileArt(Round::Plasma))!=Emit::missileArt(Round::Spike));
    const auto right=Emit::launchAngles({1,0,0}),up=Emit::launchAngles({0,1,1});
    assert(std::abs(right.y-1.570796f)<.0001f && right.x==0);
    assert(std::abs(up.x+.785398f)<.0001f && up.y==0);
    Emit::Contact wall,actor;
    assert(!wall.take(true,2,3) && !wall.take(false,2,2));
    assert(wall.take(false,2,0) && !wall.victim && !wall.take(false,2,3));
    assert(actor.take(false,2,4) && actor.victim==4 && !actor.take(false,2,5));

    assert(!p.decode("1,0,210,5,0,0,0,0,0,0,100,1,0,0,0"));
    assert(!p.decode("1,0,10000210,5,0,0,0,0,0,0,100,1,0,0,0,10000220,1,0,0,0,0,0,0,100,1,0,0,0"));
    assert(p.decode("1,0,1,5,0,0,0,0,0,90,100,1,0,0,0,20000220,6,0,0,0,0,0,0,200,1,0,0,0"));
    assert(std::abs(p.poses[1].end.x+2.4f)<.001f && p.poses[1].outlet.y.x<-.99f);
    assert(p.operating()[0].empty());
    GunTable natural;
    natural.configure(p);
    assert(natural.organs[2]==20000220 && natural.codes.empty());
    std::puts("Emitter grouping, animated outlet math, native contact routing, blocked hits and venom budget passed.");
    GunTable shipA,shipB;
    shipA.mounts={{1,{101,102,42}},{2,{201,202,42}}};
    shipB.mounts={{1,{301,302,42}}};
    assert(p.decode("1,0,10180,5,0,0,0,0,0,0,100,1,0,0,0,20190,1,0,0,0,0,0,0,100,1,0,0,0"));
    shipA.configure(p);
    assert(p.operating()[0].empty());
    assert(shipA.exact(102)==1 && shipA.exact(201)==2 && !shipB.exact(101));
    assert(shipA.definition(shipA.exact(102))->ammo.at("Arc_DAV_Plasma")==1);
    assert(shipA.definition(shipA.exact(201))->ammo.at("Arc_DAV_Spines")==1);
    assert(shipA.definition(1)->use[0].at("Arc_DAV_BioEnergy")==4);
    assert(shipA.definition(2)->use[0].at("Arc_DAV_BioEnergy")==1);
    shipA.mounts[3]={102,0,42};
    assert(shipA.exact(102)==1);
    assert(shipA.select(42,1)==1 && shipA.select(42,1)==2 && shipA.select(42,1)==1);
    assert(!shipA.select(77,1) && !shipB.definition(1));
    assert(p.decode("1,0,20010200,5,0,0,0,0,0,0,100,1,0,0,0"));
    shipB.configure(p);
    shipB.mounts.at(1).weapon=0;
    assert(!shipB.select(42,1) && shipB.select(42,2)==1);
    assert(shipB.definition(1)->ammo.at("Arc_DAV_Venom")==1);
    assert(!p.decode("1,0,20010150,5,0,0,0,0,0,0,100,1,0,0,0"));
    shipA.mounts.erase(3);
    shipA.mounts.erase(1);
    assert(!shipA.exact(101) && shipA.select(42,1)==2);
    std::puts("Matched separate mounts, barrels, surface groups and vessels.");
    assert(cargoFit(8,2.5f,8)==3 && cargoFit(4,2,8)==4);
    assert(cargoFit(9,1,0)==0 && cargoFit(2,10,-3)==0);
    assert(cargoFit(5,0,0)==5 && cargoFit(0,1,10)==0);
    assert(cargoFit(6,1,std::numeric_limits<float>::quiet_NaN())==0);
    std::puts("Full, partial, overweight and zero-weight cargo checks passed.");
    for(auto& [id,m]:cat.entries){
        const int code=id<=6?id+30:id*10+3+(m.linked?10000:0)+(m.natural?10000000:0);
        std::string row=","+std::to_string(code)+",0,0,0,0,0,0,0,100,1,0,0,0";
        assert(p.decode("1,1"+row+",1,6,0,0,0,0,0,0,100,1,0,0,0"));
        assert(p.poses[1].center.y>p.poses[0].center.y);
        assert(p.price(p).empty());
        if(m.linked) assert(!p.decode("1,1"+row+row));
    }
    assert(!p.decode("1,0,120,0,0,0,0,0,0,0,100,1,0,0,0"));
    assert(!p.decode("1,0,10070,0,0,0,0,0,0,0,100,1,0,0,0"));
    assert(p.decode("1,0,10150,0,0,0,0,0,0,0,100,1,0,0,0"));
    auto bill=p.price(Plan{});
    assert(bill.at("Arc_DAV_Biomass")==22 && bill.at("Arc_DAV_ShipPower")==12);
    assert(p.bonuses==17);
    auto previous=p;
    assert(p.decode("1,0,10152,1,0,0,0,0,0,0,100,1,0,0,0"));
    assert(p.price(previous).empty());
    assert(p.decode("1,0,70,2,0,0,0,0,0,0,100,1,0,0,0,10150,5,0,0,0,0,0,0,100,1,0,0,0"));
    const auto use=p.operating();
    const auto space=actionBill(use[0],Action::Shot,8,false,2);
    const auto planet=actionBill(use[0],Action::Shot,2,true,2);
    assert(space.at("Arc_DAV_BioEnergy")==5 && planet.at("Arc_DAV_BioEnergy")==1.25f);
    assert(space.at("Arc_DAV_ShipPower")==6.4f && planet.at("Arc_DAV_ShipPower")==1.6f);
    assert(actionBill(use[1],Action::Bite,2,true,2).at("Arc_DAV_BioEnergy")==.5f);
    assert(p.decode("1,0,10170,0,0,0,0,0,0,0,100,1,0,0,0"));
    const auto boost=actionBill(p.operating()[2],Action::Boost,17,true,0);
    assert(boost.at("Arc_DAV_LivingShipBoost")==17 && boost.at("Arc_DAV_BioEnergy")==3 && boost.at("Arc_DAV_ShipPower")==1);
    std::map<int,float> funds{{1,10.f},{2,10.f}},charges{{1,4.f},{2,7.f}};
    int writes=0;
    auto run=[&](int fail,bool commit){
        return transact(charges,[&](int h){return funds[h];},
            [&](int h,float n){++writes;if(h==fail) return false;funds[h]-=n;return true;},
            [&](int h,float n){funds[h]+=n;},[&]{return commit;});
    };
    funds[2]=6;
    assert(!run(0,true) && writes==0);
    funds[2]=10;
    assert(!run(2,true) && funds[1]==10 && funds[2]==10);
    assert(!run(0,false) && funds[1]==10 && funds[2]==10);
    assert(run(0,true) && funds[1]==6 && funds[2]==3);
    auto badUse=nlohmann::json::parse(cat.payload);
    badUse[0]["use"]={{"invalid",nlohmann::json::object()}};
    std::istringstream badStream(nlohmann::json{{"version",1},{"modules",badUse}}.dump());
    assert(Catalogue(badStream).entries.empty());
    std::puts("Combined bills, surface scaling, missing funds and rollback passed.");
    std::istringstream invalid(R"({"version":1,"modules":[{"id":1}]})");
    assert(Catalogue(invalid).entries.empty());
    assert(p.decode("") && p.count==0);
    assert(!p.decode("1,0,"));
    assert(p.decode("1,0,32,1,0,0,0,0,0,0,100,1,0,0,0") && p.bonuses==4);
    assert(!p.decode("1,0,30,1,0,0,0,0,0,0,100,1,0,0,0"));
    assert(!p.decode("1,0,1,6,0,0,0,0,0,0,100,0,0,0,0"));
    assert(!p.decode("1,0,2,2,0,0,0,0,0,0,100,1,0,0,0"));
    assert(p.decode("1,1,2,2,0,0,0,0,0,0,100,1,0,0,0"));
    assert(!p.decode("1,0,6,2,0,0,0,15,0,0,100,1,0,0,0"));
    assert(!p.decode("1,1,6,2,0,0,0,90,0,0,110,1,0,0,0"));
    assert(!p.decode("1,0,1,1,501,0,0,0,0,0,100,1,0,0,0"));
    assert(!p.decode("1,0,1,1,0,0,0,0,0,0,401,1,0,0,0"));
    assert(!p.decode("1,0,1,1,0,0,0,0,0,0,4,1,0,0,0"));
    assert(!p.decode("1,0,1,1,0,0,0,0,0,0,5,1,0,90,0"));
    assert(p.decode("1,2,1,0,100,0,0,0,0,90,100,1,0,0,-90,1,6,0,0,0,0,0,0,200,1,0,0,0"));
    auto a=p.poses[0],b=p.poses[1];
    assert(std::abs(a.end.x-.2f)<.001f && std::abs(a.end.y)<.001f);
    assert(std::abs(b.end.x-.2f)<.001f && std::abs(b.end.y-1.6f)<.001f);
    assert(b.root==0 && p.bonuses==2);
    std::string s="1,0";
    for(int i=0;i<12;++i)s+=",1,0,0,0,0,0,0,0,100,0,0,0,0";
    assert(p.decode(s)&&p.count==12&&p.bonuses==2);
    assert(!p.decode(s+",1,0,0,0,0,0,0,0,100,0,0,0,0"));
    // First branch of parent 0 and primary of parent 12 must never alias.
    s[0]='2';
    s+=",1,70,0,0,0,0,0,0,100,1,0,0,0";
    s+=",1,18,0,0,0,0,0,0,100,1,0,0,0";
    assert(p.decode(s) && p.poses[13].end.x<p.poses[12].end.x);
    for(int i=14;i<63;++i)s+=",1,0,-500,-500,-500,-360,-360,-360,400,1,0,0,0";
    s+=",3,132,0,0,0,0,0,0,100,1,0,0,0";
    assert(s.size()>1500 && p.decode(s) && p.count==64 && p.poses[63].root==0);
    GraftHealth full;
    p.environment={&cat.rigs.at("Horn Ram"),2};
    full.align(p);
    full.cursor=62;
    full.hit(.25f);
    full.apply(p);
    assert(p.offline[62] && p.offline[63] && !p.offline[61] && full.parts[63].hp==100);
    GraftHealth restored;
    restored.load(nlohmann::json::parse(full.save().dump()));
    restored.align(p);
    restored.apply(p);
    assert(restored.parts.size()==64 && p.offline[63] && !p.offline[0]);
    restored.hit(.125f);
    assert(restored.parts[63].hp==50);
    assert(full.parts[63].hp==100); // independent vessel copy
    auto partial=GraftHealth::price(95,false);
    assert(partial.at("Arc_DAV_Biomass")==.5f && partial.at("Arc_DAV_ShipPower")==1.f);
    std::puts("64-graft saved health, high-index branch, vessel isolation and prorated repair passed.");
    assert(!p.decode(s+",1,0,0,0,0,0,0,0,100,0,0,0,0"));
    assert(!p.decode("2,1,1,70,0,0,0,0,0,0,100,0,0,0,0"));
    std::puts("Large layout, high-index parents, independent socket banks and capacity checks passed.");
    std::puts("Living designer validation and chained transforms passed.");
}
