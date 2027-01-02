#pragma once
#include <nlohmann/json.hpp>
#include <map>
#include <vector>
#include <set>
#include <fstream>
#include <stdexcept>
#include <array>
#include <cmath>
#include <optional>

namespace CMT::Designer {
    using Bill=std::map<std::string,float>;
    enum class Action : unsigned { Shot, Bite, Boost };
    using OperatingCosts=std::array<Bill,3>;
    inline constexpr std::array<const char*,3> actionNames{"shot","bite","boost"};

    // Check the combined balance first, including costs that resolve to the
    // same AV handle. Undo earlier deductions on a failed write or commit.
    template<class Charges,class Read,class Debit,class Refund,class Commit>
    bool transact(const Charges& charges,Read read,Debit debit,Refund refund,Commit commit){
        for(auto [h,cost]:charges)
            if(!std::isfinite(cost) || cost<=0 || !(read(h)>=cost)) return false;
        auto it=charges.begin();
        for(;it!=charges.end();++it) if(!debit(it->first,it->second)) break;
        if(it==charges.end() && commit()) return true;
        while(it!=charges.begin()){
            --it;
            refund(it->first,it->second);
        }
        return false;
    }
    enum class Round { None, Plasma, Venom, Spike };
    struct Projectile {
        Round type{};
        float damage{},speed{},range{},cooldown{};
    };
    struct Branch {
        std::string type;
        std::array<float,3> position{};
        std::array<int,3> rotation{};
    };
    constexpr int maxBranch=15;
    // Positive IDs are Starfield.esm ship AVIFs. Negative IDs are cabin services
    // or recovery pulses handled by arc_shipgrowth. Units are thousandths.
    struct EffectSpec { int key,cap; };
    inline const std::map<std::string,EffectSpec> organEffects{
        {"Cargo",{0x2dc,2000000}},
        {"ShieldedCargo",{0x2b344,600000}},
        {"ReactorPower",{0x198bb8,6000}},
        {"JumpRange",{0x8551,8000}},
        {"JumpFuel",{0x854f,600000}},
        {"GravThrust",{0x2bfafd,20000}},
        {"CrewSlots",{0x2cc9ea,6000}},
        {"CrewStations",{0x19080,6000}},
        {"Passengers",{0x1e7de,10000}},
        {"LanderRating",{0x30b58a,12000}},
        {"ShieldCapacity",{0x5bfa8,600000}},
        {"ShieldRegen",{0x5bfa7,2000}},
        {"HullHealth",{0x2d4,600000}},
        {"RepairRate",{0x1cac0,2000}},
        {"ScanJammer",{0x1ae52c,500}},
        {"PickupDistance",{0x18dfa,500000}},
        {"ForwardSpeedMult",{0xaceb,300}},
        {"StrafeSpeedMult",{0x249fe1,300}},
        {"BoostFuel",{0x1885,4000}},
        {"BoostRecharge",{0x6a256,2000}},
        {"CriticalChance",{0x32251,100}},
        {"EnergyDamageMult",{0x22264,250}},
        {"KineticDamageMult",{0x22263,250}},
        {"EMDamageMult",{0x22265,250}},
        {"ParticleDamageMult",{0x2c7f05,250}},
        {"MissileDamageMult",{0x2c7f07,250}},
        {"TurretDamageMult",{0x2c7f06,250}},
        {"PowerRecovery",{-0x1,12000}},
        {"BioEnergyRecovery",{-0x2,10000}},
        {"DockedPowerRecovery",{-0x3,20000}},
        {"CabinHealing",{-0x4,10000}},
        {"CabinOxygen",{-0x5,25000}},
        {"BiomassRecovery",{-0x6,6000}},
        {"LandedBoostRecovery",{-0x7,10000}},
        {"IndustrialBench",{-0x1f50ad,1000}},
        {"WeaponBench",{-0x2b6a63,1000}},
        {"SuitBench",{-0x2b6a62,1000}},
        {"PharmaBench",{-0x2b6a61,1000}},
        {"Galley",{-0x2b6a65,1000}},
        {"ResearchStation",{-0x18e3f6,1000}},
    };
    struct Module {
        std::map<std::string,int> effects;
        std::map<int,Branch> branches;
        std::set<std::string> accepts;
        bool acceptsNode(const std::string& type) const {
            return type=="Universal" || accepts.empty() || accepts.contains("Universal") || accepts.contains(type);
        }
        int id{}, skin{}, roots{}, traits{};
        bool venomMesh{};
        std::optional<std::array<float,3>> muzzle;
        int artIndex() const { return venomMesh ? 3 : skin; }
        unsigned artForm(int palette) const {
            if(venomMesh) return 0x890+palette;
            return (palette ? 0x873+3*(palette-1) : 0x809)+skin;
        }
        bool rigid{}, linked{}, weapon{};
        float reach{};
        int massKg{},ratingKN{};
        Bill costs;
        OperatingCosts use;
        bool individual{};
        bool natural{};
        Projectile projectile;
        Bill ammo;
    };

    struct Skeleton {
        using Point=std::array<double,3>;
        struct Bone { int parent; Point point; };
        struct Socket { int bone; Point point; std::array<Point,3> axes; };
        int ratingKN{};
        std::vector<Bone> bones;
        std::array<Socket,6> sockets{};
        std::string payload;
    };
    struct Catalogue {
        std::map<std::string,Skeleton> rigs;
        std::map<int,Module> entries;
        std::string payload,error;

        explicit Catalogue(std::istream& stream) {
            try {
                auto data=nlohmann::json::parse(stream);
                auto require=[](bool ok){if(!ok) throw std::runtime_error("Invalid module field");};
                auto number=[&](const auto& value,int lo,int hi){
                    require(value.is_number_integer() && value>=lo && value<=hi);
                    return value.template get<int>();
                };
                if(data.contains("skeletons")){
                    const auto& rigsData=data.at("skeletons");
                    require(rigsData.is_object() && rigsData.size()<=128);
                    auto point=[&](const auto& p){
                        require(p.is_array() && p.size()==3);
                        auto v=p.template get<Skeleton::Point>();
                        for(double n:v) require(std::isfinite(n) && std::abs(n)<=10000);
                        return v;
                    };
                    for(const auto& [name,src]:rigsData.items()){
                        Skeleton rig;
                        rig.ratingKN=number(src.at("ratingKN"),1,100000);
                        const auto& bones=src.at("bones");
                        require(bones.is_array() && !bones.empty() && bones.size()<=16);
                        for(const auto& b:bones){
                            require(b.is_array() && b.size()==3 && b[0].is_string());
                            rig.bones.push_back({number(b[1],-1,int(rig.bones.size())-1),point(b[2])});
                        }
                        const auto& sockets=src.at("sockets");
                        require(sockets.is_array() && sockets.size()==6);
                        for(int i=0;i<6;++i){
                            auto& s=sockets[i];
                            require(s.is_array() && s.size()==3 && s[2].is_array() && s[2].size()==3);
                            rig.sockets[i]={number(s[0],0,int(bones.size())-1),point(s[1]),
                                {point(s[2][0]),point(s[2][1]),point(s[2][2])}};
                        }
                        rig.payload=src.dump();
                        rigs.emplace(name,std::move(rig));
                    }
                }
                auto& list=data.at("modules");
                require(data.at("version")==1 && list.is_array() && list.size()<=256);
                for(auto& row:list){
                    Module m;
                    m.id=number(row.at("id"),1,999);
                    auto name=row.at("name").get<std::string>();
                    require(!name.empty() && name.size()<=64);
                    auto origin=row.at("origin"), source=row.at("source");
                    require(origin=="Biological" || origin=="Mechanical" || origin=="Hybrid");
                    require(source=="none" || source=="part" || source=="weapon");
                    m.linked=source!="none";
                    m.weapon=source=="weapon";
                    if(!row.contains("massKg")) row["massKg"]=m.linked?450:200;
                    if(!row.contains("ratingKN")) row["ratingKN"]=m.linked?24:14;
                    m.massKg=number(row.at("massKg"),1,100000);
                    m.ratingKN=number(row.at("ratingKN"),1,100000);
                    require(m.linked==(origin!="Biological") && (!m.linked || m.id>6));
                    const auto skin=row.at("skin");
                    require(skin=="vein" || skin=="rib" || skin=="pad");
                    m.skin=skin=="vein"?0:skin=="rib"?1:2;
                    const auto& nodes=row.at("growthNodes");
                    require(nodes.at("inlet")==0);
                    m.reach=nodes.at("outlet").get<float>();
                    require(m.reach>=.01f && m.reach<=20.f);
                    if(row.contains("mesh")){
                        require(row.at("mesh")=="venom_spitter" && m.id==23 && m.skin==2);
                        m.venomMesh=true;
                        const auto& marker=row.at("muzzle");
                        require(marker.is_array() && marker.size()==3);
                        m.muzzle=marker.get<std::array<float,3>>();
                        for(float coord:*m.muzzle) require(std::abs(coord)<=20.f);
                    }else require(!row.contains("muzzle"));
                    // Legacy catalogues expose the original universal tip only.
                    static const std::set<std::string> types{"Structural","Vascular","Neural","Electrical",
                        "Weapon","Interior","Propulsion","Defensive","Arcane","Gravity","Universal"};
                    if(nodes.contains("accepts")){
                        const auto& inputs=nodes.at("accepts");
                        require(inputs.is_array() && !inputs.empty());
                        for(const auto& item:inputs){
                            auto type=item.get<std::string>();
                            require(types.contains(type) && m.accepts.insert(type).second);
                        }
                    }
                    if(nodes.contains("branches")){
                        const auto& outputs=nodes.at("branches");
                        require(outputs.is_array() && outputs.size()<=maxBranch);
                        for(const auto& item:outputs){
                            const int id=number(item.at("id"),1,maxBranch);
                            Branch branch;
                            branch.type=item.at("type").get<std::string>();
                            require(types.contains(branch.type));
                            const auto& pos=item.at("position");
                            const auto& rot=item.at("rotation");
                            require(pos.is_array() && pos.size()==3 && rot.is_array() && rot.size()==3);
                            for(int i=0;i<3;++i){
                                branch.position[i]=pos.at(i).get<float>();
                                require(std::abs(branch.position[i])<=20.f);
                                branch.rotation[i]=number(rot.at(i),-360,360);
                            }
                            require(m.branches.emplace(id,branch).second);
                        }
                    }
                    m.rigid=row.at("rigid").get<bool>();
                    require(row.at("roots").is_array() && row.at("traits").is_array());
                    for(auto& root:row.at("roots")) m.roots|=1<<number(root,0,5);
                    require(m.roots & (1<<number(row.at("root"),0,5)));
                    for(auto& trait:row.at("traits")){
                        int bit=1<<number(trait,1,5);
                        require(!(m.traits&bit));
                        m.traits|=bit;
                    }
                    auto parseBill=[&](const nlohmann::json& costs,Bill& bill){
                        require(costs.is_object() && costs.size()<=8);
                        for(auto it=costs.begin();it!=costs.end();++it){
                            const auto& key=it.key();
                            auto amount=it.value().get<float>();
                            require(key.starts_with("Arc_DAV_") && key.size()<=96 &&
                                key.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")==std::string::npos &&
                                amount>0 && amount<=100000.f);
                            bill.emplace(key,amount);
                        }
                    };
                    parseBill(row.at("install"),m.costs);
                    if(row.contains("effects")){
                        const auto& effects=row.at("effects");
                        require(effects.is_object() && !effects.empty() && effects.size()<=8);
                        for(auto it=effects.begin();it!=effects.end();++it){
                            const auto& spec=organEffects.at(it.key());
                            const auto n=it.value().get<double>();
                            require(n>=.001 && n<=spec.cap/1000.0);
                            if(spec.key<=-1000) require(n==1);
                            m.effects.emplace(it.key(),static_cast<int>(std::round(n*1000)));
                        }
                    }
                    if(row.contains("use")){
                        auto& use=row.at("use");
                        require(use.is_object());
                        for(auto it=use.begin();it!=use.end();++it){
                            auto a=std::find(actionNames.begin(),actionNames.end(),it.key());
                            require(a!=actionNames.end());
                            parseBill(it.value(),m.use[a-actionNames.begin()]);
                        }
                    }
                    auto scope=row.value("scope",std::string("vessel"));
                    require(scope=="vessel" || scope=="weapon" || scope=="emitter");
                    m.individual=scope=="weapon";
                    m.natural=scope=="emitter";
                    if(row.contains("projectile")){
                        require(m.individual || m.natural);
                        auto& spec=row.at("projectile");
                        auto type=spec.at("type");
                        auto& shot=m.projectile;
                        shot.type=type=="plasma"?Round::Plasma:type=="venom"?Round::Venom:
                            type=="boneSpike"?Round::Spike:Round::None;
                        require(shot.type!=Round::None);
                        shot.damage=spec.at("damage").get<float>();
                        shot.speed=spec.at("speed").get<float>();
                        shot.range=spec.at("range").get<float>();
                        shot.cooldown=spec.at("cooldown").get<float>();
                        require(shot.damage>0 && shot.damage<=1000 && shot.speed>=20 && shot.speed<=4000 &&
                                shot.range>=10 && shot.range<=5000 && shot.cooldown>=.1f && shot.cooldown<=60);
                    }
                    if(row.contains("ammo")) parseBill(row.at("ammo"),m.ammo);
                    if(m.individual || m.natural){
                        require(m.use[1].empty() && m.use[2].empty());
                        if(m.natural) require(!m.linked && m.id>6 && m.projectile.type!=Round::None && !m.ammo.empty());
                        else require(m.weapon);
                        require(!m.ammo.empty() || !m.use[0].empty());
                    }else require(m.ammo.empty());
                    require(entries.emplace(m.id,m).second);
                }
                for(int i=1;i<=6;++i) require(entries.contains(i));
                payload=list.dump();
            } catch(const std::exception& ex){
                entries.clear();
                error=ex.what();
            }
        }
    };

    inline const Catalogue& catalogue(){
        static const auto data=[]{
            std::ifstream stream("Data/SFSE/Plugins/MadScience/LivingModules.json");
            return Catalogue(stream);
        }();
        return data;
    }

    // Keep the six original codes and tint digits. Extended codes carry
    // a stable one-based ship part slot and a permanent catalogue ID.
    inline int moduleId(int code){ return code<40 ? code%10 : code%10000/10; }
    inline int paletteOf(int code){ return code<40 ? code/10 : code%10; }
    inline int slotOf(int code){ return code/10000%1000; }
    inline int groupOf(int code){ return code/10000000; }
}
