#pragma once
#include "LivingCatalogue.h"
#include "SkeletalLoad.h"
#include <array>
#include <charconv>
#include <cmath>
#include <string_view>
#include <algorithm>
#include <utility>
#include <vector>

namespace RE { class TESObjectREFR; }
namespace CMT::Designer {
    constexpr int legacyLimit=12,limit=64;
    // Type, socket (0-5 hull or 6 + earlier part + version stride * branch ID), offset cm, XYZ degrees,
    // scale percent, pivot, outlet XYZ degrees. Earlier parents make cycles impossible.
    using Row=std::array<int,13>;
    struct Vec {
        float x{},y{},z{};
        Vec operator+(Vec v) const { return {x+v.x,y+v.y,z+v.z}; }
        Vec operator-(Vec v) const { return {x-v.x,y-v.y,z-v.z}; }
    };
    struct Basis {
        Vec x{1,0,0},y{0,1,0},z{0,0,1};
        Vec apply(Vec v) const {
            return {x.x*v.x+y.x*v.y+z.x*v.z,x.y*v.x+y.y*v.y+z.y*v.z,x.z*v.x+y.z*v.y+z.z*v.z};
        }
        Basis operator*(const Basis& b) const {return {apply(b.x),apply(b.y),apply(b.z)};}
    };
    inline Basis angles(const Row& a,int i) {
        const float k=.01745329252f;
        float x=k*a[i],y=k*a[i+1],z=k*a[i+2];
        float sx=std::sin(x),cx=std::cos(x),sy=std::sin(y),cy=std::cos(y),sz=std::sin(z),cz=std::cos(z);
        return {{cz*cy,sz*cy,-sy},{cz*sy*sx-sz*cx,sz*sy*sx+cz*cx,cy*sx},
            {cz*sy*cx+sz*sx,sz*sy*cx-cz*sx,cy*cx}};
    }
    struct Pose {
        Vec inlet{};
        int root{};
        Vec center,end;
        Basis rotation,outlet;
        float scale{};
        Vec meshPoint(const std::array<float,3>& point) const {
            return center+rotation.apply({point[0]*scale,point[1]*scale,point[2]*scale});
        }
        Vec launchOrigin(const Module& mod) const {
            return mod.muzzle ? meshPoint(*mod.muzzle) : end;
        }
    };
    struct Plan {
        Structure::Environment environment{};
        std::array<int,limit> parents{};
        std::array<bool,limit> offline{};
        std::array<int,limit> efficiency=[] {std::array<int,limit> hp{}; hp.fill(100); return hp;}();
        std::array<float,6> strengths{};
        int count{},flags{},bonuses{};
        std::array<Row,limit> rows{};
        std::array<Pose,limit> poses{};
        std::map<int,int> effects(const Catalogue& cat=catalogue()) const {
            std::map<int,int> result;
            for(int i=0;i<count;++i){
                if(offline[i]) continue;
                const auto& mod=cat.entries.at(moduleId(rows[i][0]));
                for(const auto& [name,amount]:mod.effects){
                    const auto spec=organEffects.at(name);
                    auto& value=result[spec.key];
                    value=std::min(spec.cap,value+(amount*efficiency[i]+50)/100);
                }
            }
            return result;
        }
        OperatingCosts operating(const Catalogue& cat=catalogue()) const {
            OperatingCosts result;
            for(int i=0;i<count;++i){
                if(offline[i]) continue;
                auto& mod=cat.entries.at(moduleId(rows[i][0]));
                if(mod.individual || mod.natural) continue;
                auto& use=mod.use;
                for(size_t a=0;a<use.size();++a)
                    for(auto& [name,value]:use[a]) result[a][name]+=value;
            }
            return result;
        }
        Bill price(const Plan& old,const Catalogue& cat=catalogue()) const {
            std::map<std::pair<int,int>,int> credit;
            Bill bill;
            for(int i=0;i<old.count;i++){
                int code=old.rows[i][0];
                ++credit[{moduleId(code),slotOf(code)}];
            }
            for(int i=0;i<count;i++){
                int code=rows[i][0];
                if(credit[{moduleId(code),slotOf(code)}]-->0) continue;
                for(auto& [name,value]:cat.entries.at(moduleId(code)).costs) bill[name]+=value;
            }
            return bill;
        }
        bool decode(std::string_view data,const Catalogue& cat=catalogue()) {
            *this=Plan{};
            if(data.empty()) return true;
            if(data.size()>limit*80+4 || data.back()==',') return false;
            auto read=[&](int& value,int lo,int hi){
                if(data.empty()) return false;
                auto last=data.data()+data.size();
                auto [p,ec]=std::from_chars(data.data(),last,value);
                if(ec!=std::errc{} || value<lo || value>hi || (p!=last && *p!=',')) return false;
                data.remove_prefix(p-data.data()+(p!=last));
                return true;
            };
            int version{};
            if(!read(version,1,2)||!read(flags,0,3)) return false;
            const int stride=version==1?legacyLimit:limit;
            std::array<int,7> totals{};
            std::set<int> used;
            std::set<int> linked;
            std::set<int> organs,groups;
            while(!data.empty()){
                if(count>=stride) return false;
                auto& a=rows[count]; auto& t=poses[count];
                if(!read(a[0],1,39999999)||!read(a[1],0,5+stride*(maxBranch+1))) return false;
                for(int j=2;j<5;++j) if(!read(a[j],-500,500)) return false;
                for(int j=5;j<8;++j) if(!read(a[j],-360,360)) return false;
                if(!read(a[8],5,400)||!read(a[9],0,2)) return false;
                for(int j=10;j<13;++j) if(!read(a[j],-360,360)||(!(flags&2)&&a[j])) return false;
                int kind=moduleId(a[0]),parent=(a[1]-6)%stride,slot=slotOf(a[0]);
                parents[count]=parent;
                auto found=cat.entries.find(kind);
                if(found==cat.entries.end() || paletteOf(a[0])>3 || (a[0]<40)!=(kind<=6)) return false;
                const auto& mod=found->second;
                if(mod.natural){
                    if(!groupOf(a[0]) || !groups.insert(groupOf(a[0])).second || !organs.insert(kind).second) return false;
                }else if(groupOf(a[0]) && !mod.individual) return false;
                if(mod.linked!=(slot>0) || (slot && !linked.insert(slot).second)) return false;
                if(mod.rigid && (a[8]!=100 || a[5]%90 || a[6]%90 || a[7]%90)) return false;
                Pose base{};
                base.root=a[1];
                if(parent>=0){
                    if(parent>=count || (!used.insert(a[1]).second && !(flags&1))) return false;
                    base=poses[parent];
                    if(int id=(a[1]-6)/stride){
                        const auto& outlets=cat.entries.at(moduleId(rows[parent][0])).branches;
                        auto match=outlets.find(id);
                        if(match==outlets.end()) return false;
                        const auto& branch=match->second;
                        if(!(flags&1) && !mod.acceptsNode(branch.type)) return false;
                        base.end=base.meshPoint(branch.position);
                        const auto& r=branch.rotation;
                        base.outlet=base.outlet*angles(Row{r[0],r[1],r[2]},0);
                    }
                }
                t.root=base.root;
                t.inlet=base.end;
                if(!(flags&1) && !(mod.roots & (1<<t.root))) return false;
                t.scale=a[8]*.01f;
                float h=mod.reach*t.scale;
                float p=a[9]==1 ? -h : a[9]==2 ? h : 0.f;
                Vec offset{a[2]*.01f,a[3]*.01f,a[4]*.01f};
                t.rotation=base.outlet*angles(a,5);
                t.center=base.end+base.outlet.apply(offset+Vec{0,h+p,0})-t.rotation.apply({0,p,0});
                t.end=t.center+t.rotation.apply({0,h,0});
                t.outlet=t.rotation*angles(a,10);
                for(int j=1;j<=5;++j) if(mod.traits&(1<<j)) ++totals[j];
                ++count;
            }
            for(int j=1;j<=5;++j) bonuses|=std::min(2,totals[j])<<(2*(j-1));
            return true;
        }
    };
    enum class Care { Preview, Commit, Pulse };
    struct GraftHealth {
        struct Part { Row row{}; int root{},hp{100}; };
        std::vector<Part> parts;
        int cursor{};
        bool struck{},changed{},dirty{};

        // Reserve exact placements before matching moved or recoloured duplicates.
        // Same identity rule as the installation credit. Never reuse a wound twice.
        void align(const Plan& plan){
            std::vector<Part> next(plan.count);
            std::array<bool,limit> used{},matched{};
            for(int pass=0;pass<2;++pass) for(int i=0;i<plan.count;++i){
                if(matched[i]) continue;
                auto& part=next[i];
                part.row=plan.rows[i]; part.root=plan.poses[i].root;
                const int code=part.row[0];
                for(int j=0;j<int(parts.size());++j){
                    const auto& old=parts[j];
                    if(used[j] || moduleId(old.row[0])!=moduleId(code) || slotOf(old.row[0])!=slotOf(code)) continue;
                    if(!pass && !std::equal(part.row.begin()+1,part.row.end(),old.row.begin()+1)) continue;
                    part.hp=old.hp;
                    matched[i]=used[j]=true;
                    break;
                }
            }
            parts=std::move(next);
            if(cursor>=plan.count) cursor=0;
        }
        void apply(Plan& plan,const Catalogue& cat=catalogue()) const {
            plan.bonuses=0; plan.strengths={};
            std::array<int,limit> support{};
            for(int i=0;i<plan.count;++i){
                const int parent=plan.parents[i];
                plan.offline[i]=!parts[i].hp || (parent>=0 && plan.offline[parent]);
                const auto& mod=cat.entries.at(moduleId(plan.rows[i][0]));
                // Passive ribs and brackets transmit a branch's supply. Use
                // the weakest structural link, never exponential depth loss.
                support[i]=parent>=0?support[parent]:100;
                plan.efficiency[i]=plan.offline[i]?0:std::min(support[i],parts[i].hp);
                if(!mod.traits && mod.effects.empty() && !mod.individual && !mod.natural)
                    support[i]=plan.efficiency[i];
            }
            if(plan.environment.rig) Structure::solve(plan,parts,cat);
            for(int i=0;i<plan.count;++i){
                if(plan.offline[i]) continue;
                const auto traits=cat.entries.at(moduleId(plan.rows[i][0])).traits;
                for(int k=1;k<=5;++k){
                    const int bit=1<<(2*(k-1));
                    if(traits&(1<<k)) plan.strengths[k]=std::min(2.f,plan.strengths[k]+plan.efficiency[i]*.01f);
                    if((traits&(1<<k)) && !(plan.bonuses&(bit*2))) plan.bonuses+=bit;
                }
            }
        }
        void wound(int index,int amount){
            if(index<0 || index>=int(parts.size()) || amount<=0 || !parts[index].hp) return;
            auto& part=parts[index];
            part.hp=std::max(0,part.hp-amount);
            struck=dirty=true;
            if(!part.hp) changed=true;
        }
        void hit(float fraction,int root=-1){
            if(parts.empty() || !std::isfinite(fraction) || fraction<=0) return;
            int damage=int(std::ceil(std::min(1.f,fraction)*400.f));
            const int n=int(parts.size());
            for(int pass=0;pass<2 && damage;++pass){
                const int start=cursor;
                for(int i=0;i<n && damage;++i){
                    int index=(start+i)%n;
                    auto& part=parts[index];
                    if(!part.hp || (!pass && root>=0 && part.root!=root)) continue;
                    const int loss=std::min(damage,part.hp);
                    wound(index,loss); damage-=loss;
                    cursor=(index+1)%n;
                }
            }
        }
        static Bill price(int hp,bool linked){
            const float step=std::min(10,100-hp)/10.f;
            return {{"Arc_DAV_Biomass",step+(hp==0?3.f:0.f)},{"Arc_DAV_BioEnergy",2.f*step},
                    {"Arc_DAV_ShipPower",(linked?4.f:2.f)*step}};
        }
        template<class Pay> void pulse(const Plan& plan,bool allowed,Pay pay){
            if(std::exchange(struck,false) || !allowed) return;
            // Restore parent support before dependent tissue. One paid operation per pulse.
            for(int pass=0;pass<2;++pass) for(int i=0;i<plan.count;++i){
                auto& part=parts[i];
                if(part.hp==100 || (!pass && part.hp) || (pass && !part.hp)) continue;
                const int parent=plan.parents[i];
                if(parent>=0 && plan.offline[parent]) continue;
                if(!pay(price(part.hp,slotOf(part.row[0])!=0))) continue;
                if(!part.hp) changed=true;
                dirty=true;
                part.hp=std::min(100,part.hp+10);
                return;
            }
        }
        nlohmann::json save() const {
            auto entries=nlohmann::json::array();
            for(const auto& part:parts) entries.push_back({part.row,part.root,part.hp});
            return {{"parts",entries},{"cursor",cursor},{"struck",struck}};
        }
        void load(const nlohmann::json& data){
            *this={};
            try{
                const auto& entries=data.at("parts");
                if(!entries.is_array() || entries.size()>limit) return;
                GraftHealth next;
                for(const auto& item:entries){
                    Part p{item.at(0).get<Row>(),item.at(1).get<int>(),item.at(2).get<int>()};
                    if(p.hp<0 || p.hp>100 || p.root<0 || p.root>5 || p.row[0]<1 || p.row[0]>39999999) return;
                    next.parts.push_back(p);
                }
                next.cursor=std::clamp(data.value("cursor",0),0,std::max(0,int(entries.size())-1));
                next.struck=data.value("struck",false);
                *this=std::move(next);
            } catch(const nlohmann::json::exception&) {}
        }
    };
    bool SpendRepair(RE::TESObjectREFR*,const Bill&);
    void Install();
    inline Bill actionBill(const Bill& extra,Action action,float baseCost,bool surface,float relays){
        Bill result=extra;
        const bool boost=action==Action::Boost;
        // The existing shot and bite paths have already scaled the base.
        if(surface && !boost) for(auto& [_,amount]:result) amount*=.25f;
        result[boost?"Arc_DAV_LivingShipBoost":"Arc_DAV_ShipPower"]+=baseCost;
        if(!boost) result["Arc_DAV_ShipPower"]*=1.f-.1f*std::clamp(relays,0.f,2.f);
        return result;
    }
    bool SpendAction(RE::TESObjectREFR* ship,Action action,float baseCost,bool surface);
    enum class FireResult { Blocked, Conventional, Launched };
    FireResult FireGun(RE::TESObjectREFR* ship,float baseCost,unsigned reference,unsigned weapon,int group,
                       RE::TESObjectREFR* target,bool organOnly=false);
    void ResetMounts(RE::TESObjectREFR* ship);
    void Tick();
    void Clear();
    Structure::Environment ReadStructure(unsigned ship,bool pulse);
    void RouteImpact(unsigned ship,GraftHealth&,float loss,int root,bool pulse);
    float Bonus(RE::TESObjectREFR*,int);
}
namespace SWP::ShipEntity {
    int Grafts(RE::TESObjectREFR*,CMT::Designer::Plan&,CMT::Designer::Care,
               CMT::Designer::GraftHealth* snapshot=nullptr,float surfaceLoss=0,bool repair=false);
}
