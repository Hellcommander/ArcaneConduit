#include "LivingDesigner.h"
#include "Emitter.h"
#include "LivingHull.h"
#include "../../ArcaneConduit/src/Muzzle.h"
#include "GraftImpact.h"
#include "DeckTraffic.h"
#include "Util/Jobs.h"
#include "Util/Bus.h"
#include "../../EchoIntercept/src/Hook.h"
#include "RE/B/BSTEvent.h"
#include "RE/E/Events.h"
#include "LivingWeapons.h"
#include "../../ShipWeaponPowers/src/ResourceDrain.h"
#include "RE/A/Actor.h"
#include "RE/B/BGSInventoryItem.h"
#include "RE/B/BSContainer.h"
#include "RE/T/TESObjectWEAP.h"
#include "RE/T/TESAmmo.h"
#include "RE/B/BGSProjectile.h"
#include "DynamicAV.h"
#include "RE/G/GameVM.h"
#include "RE/N/NiNode.h"
#include "RE/N/NiUpdateData.h"
#include "RE/T/TESObjectREFR.h"
#include "RE/T/TESDataHandler.h"
#include "RE/T/TESFile.h"
#include <format>
#include "REX/LOG.h"
#include <mutex>
#include <vector>

namespace CMT::Designer {
    namespace {
        constexpr auto av="Arc_DAV_LivingDesign";
        constexpr const char* sockets[]={"Growth_Port","Growth_Starboard","Growth_Dorsal","Growth_Ventral","Growth_Aft","Growth_Fore"};
        struct Graft { std::uint32_t owner,host,piece,base; int root; RE::NiTransform local; int code; Vec muzzle,axis; int index; Row row; };
        std::mutex gate;
        std::vector<Graft> grafts;
        namespace DAV=SFCF::DynamicAV;
        std::map<std::uint32_t,OperatingCosts> activeCosts;
        std::map<std::uint32_t,GunTable> guns;
        std::map<unsigned,std::array<float,6>> strengths;
        std::map<unsigned,Structure::Environment> environments;
        void setStructure(std::monostate,RE::TESObjectREFR* ship,RE::BSFixedString species,float gravity){
            if(!ship || !std::isfinite(gravity)) return;
            auto& rigs=catalogue().rigs;
            auto found=rigs.find(species.c_str()?species.c_str():"");
            auto* rig=found==rigs.end()?nullptr:&found->second;
            std::scoped_lock lock(gate);
            auto& env=environments[ship->GetFormID()];
            if(!rig && env.rig) rig=env.rig;
            gravity=std::clamp(gravity,0.f,20.f);
            if(env.rig!=rig || env.gravity!=gravity) env={rig,gravity,true};
        }
        float traitStrength(std::monostate,RE::TESObjectREFR* ship,int kind){return Bonus(ship,kind);}
        std::map<unsigned,std::map<int,float>> weaponEfficiency;
        std::int32_t salvageCount(std::monostate,std::int32_t count,float weight,float free){
            return cargoFit(count,weight,free);
        }
        std::vector<std::int32_t> salvageForms(std::monostate,RE::Actor* corpse){
            std::vector<std::int32_t> ids;
            if(!corpse || !corpse->IsDead()) return ids;
            // Snapshot only. The script moves real stacks outside the inventory lock.
            corpse->ForEachInventoryItem([&](const RE::BGSInventoryItem& item){
                if(item.object) ids.push_back(static_cast<std::int32_t>(item.object->GetFormID()));
                return ids.size()>=256?RE::BSContainer::ForEachResult::kStop:RE::BSContainer::ForEachResult::kContinue;
            });
            return ids;
        }
        void registerGun(std::monostate,RE::TESObjectREFR* ship,RE::TESObjectREFR* part,
                         RE::TESObjectREFR* barrel,std::int32_t slot){
            if(!ship || !part || slot<1 || slot>999) return;
            auto weapon=[](RE::TESObjectREFR* r)->std::uint32_t{
                if(!r) return 0;
                auto b=r->GetBaseObject();
                return b && b->GetFormType()==RE::FormType::kWEAP ? static_cast<std::uint32_t>(b->GetFormID()):0;
            };
            auto base=weapon(barrel);
            Mount m;
            m.ref=part->GetFormID();
            if(barrel) m.barrel=barrel->GetFormID();
            m.weapon=base?base:weapon(part);
            std::scoped_lock lock(gate);
            guns[ship->GetFormID()].mounts[slot]=m;
        }
        float fireGroup(std::monostate,RE::TESObjectREFR* ship,RE::TESObjectWEAP* gun,std::int32_t group,RE::Actor* victim){
            return victim && group>=1 && group<=3?SWP::ResourceDrain::SurfaceShot(ship,gun,group,victim):0.f;
        }
        void remember(RE::TESObjectREFR* ship,const Plan& plan){
            std::scoped_lock lock(gate);
            guns[ship->GetFormID()].configure(plan);
            strengths[ship->GetFormID()]=plan.strengths;
            auto& rates=weaponEfficiency[ship->GetFormID()];
            rates.clear();
            for(int i=0;i<plan.count;++i) rates[plan.rows[i][0]]=plan.efficiency[i]*.01f;
            if(plan.count) activeCosts[ship->GetFormID()]=plan.operating();
            else activeCosts.erase(ship->GetFormID());
        }
        bool syncPlan(std::monostate,RE::TESObjectREFR* ship,RE::BSFixedString encoded){
            Plan plan;
            if(!ship || !plan.decode(encoded.c_str()?encoded.c_str():"")) return false;
            // Empty sync can mean temporary loss of the host or a linked part.
            if(plan.count && SWP::ShipEntity::Grafts(ship,plan,Care::Commit)<0) return false;
            if(!DAV::Set(ship,DAV::Find(av),static_cast<float>(plan.bonuses))) return false;
            remember(ship,plan);
            return true;
        }
        RE::BSFixedString listModules(std::monostate,RE::TESObjectREFR* ship){
            if(!ship || catalogue().payload.empty()) return {};
            nlohmann::json balances=nlohmann::json::object();
            for(auto& [_,mod]:catalogue().entries){
                auto add=[&](const Bill& bill){
                  for(auto& [name,cost]:bill){
                    if(balances.contains(name)) continue;
                    auto h=DAV::Find(name);
                    balances[name]=h && h!=DAV::Find(av) && DAV::KindOf(h)==DAV::Kind::kStored && DAV::AppliesTo(ship,h) ?
                        DAV::Get(ship,h) : -1.f;
                  }
                };
                add(mod.costs);
                for(auto& bill:mod.use) add(bill);
                if(mod.natural) add(mod.ammo);
            }
            nlohmann::json caps=nlohmann::json::object();
            for(const auto& [name,spec]:organEffects) caps[name]=spec.cap/1000.0;
            auto env=ReadStructure(ship->GetFormID(),false);
            auto profile=env.rig?env.rig->payload:std::string("null");
            if(env.rig&&!profile.empty()&&profile.back()=='}'){
                auto samples=Living::AnimationSamples(ship->GetFormID());
                if(!samples.empty()){
                    profile.pop_back();
                    profile+=",\"live\":"+samples+"}";
                }
            }
            auto text="["+catalogue().payload+","+balances.dump()+","+caps.dump()+","+
                profile+","+std::to_string(env.gravity)+"]";
            return RE::BSFixedString(text.c_str());
        }
        RE::BSFixedString label(std::monostate,RE::TESObjectREFR* part){
            if(!part) return {};
            auto base=part->GetBaseObject();
            if(!base) return {};
            const char* name=part->GetDisplayFullName();
            if(!name || !*name) name=base->GetFormEditorID();
            auto title=std::format("{} [{:08X}]",name && *name ? name : "Module",static_cast<unsigned>(base->GetFormID()));
            nlohmann::json rounds=nlohmann::json::object();
            for(auto& [_,mod]:catalogue().entries) for(auto& [key,n]:mod.ammo){
                auto h=DAV::Find(key);
                rounds[key]=h && h!=DAV::Find(av) && DAV::KindOf(h)==DAV::Kind::kStored && DAV::AppliesTo(part,h)?DAV::Get(part,h):-1.f;
            }
            bool manual=true;
            {
                std::scoped_lock lock(gate);
                for(auto& [id,table]:guns){
                    int slot=table.exact(part->GetFormID());
                    if(slot){manual=!table.mounts.at(slot).weapon;break;}
                }
            }
            return RE::BSFixedString(nlohmann::json::array({title,rounds,manual}).dump().c_str());
        }
        bool resolve(RE::TESObjectREFR* ship,const Bill& bill,std::map<DAV::Handle,float>& charges){
            for(auto& [name,amount]:bill){
                auto h=DAV::Find(name);
                if(!h || h==DAV::Find(av) || DAV::KindOf(h)!=DAV::Kind::kStored || !DAV::AppliesTo(ship,h)) return false;
                charges[h]+=amount;
            }
            return true;
        }
        bool pay(RE::TESObjectREFR* ship,const Bill& bill,const Plan* next=nullptr,
                 RE::TESObjectREFR* part=nullptr,const Module* mod=nullptr,const Emit::Commit& launch={}){
            using Key=std::pair<RE::TESObjectREFR*,DAV::Handle>;
            std::map<Key,float> charges;
            auto collect=[&](RE::TESObjectREFR* owner,const Bill& costs){
                std::map<DAV::Handle,float> amounts;
                if(!owner || !resolve(owner,costs,amounts)) return false;
                for(auto [h,n]:amounts) charges[{owner,h}]+=n;
                return true;
            };
            if(!collect(ship,bill) || (mod && !collect(part,mod->ammo))) return false;
            return transact(charges,
                [](Key k){return DAV::Get(k.first,k.second);},
                [](Key k,float n){return DAV::Damage(k.first,k.second,n);},
                [](Key k,float n){DAV::Restore(k.first,k.second,n);},
                [&]{return launch ? launch() : (!next || DAV::Set(ship,DAV::Find(av),static_cast<float>(next->bonuses)));});
        }
        bool purchase(std::monostate,RE::TESObjectREFR* ship,RE::BSFixedString before,RE::BSFixedString after){
            Plan old,next;
            if(!ship || !next.decode(after.c_str()?after.c_str():"")) return false;
            if(!old.decode(before.c_str()?before.c_str():"") && next.count) return false;
            std::map<DAV::Handle,float> check;
            for(auto& bill:next.operating()) if(!resolve(ship,bill,check)) return false;
            std::set<std::uint32_t> occupied;
            for(int i=0;i<next.count;++i){
                int code=next.rows[i][0];
                auto& mod=catalogue().entries.at(moduleId(code));
                if(mod.natural && (!resolve(ship,mod.use[0],check) || !resolve(ship,mod.ammo,check))) return false;
                if(!mod.individual) continue;
                Mount source;
                {
                    std::scoped_lock lock(gate);
                    auto& table=guns[ship->GetFormID()];
                    if(!table.mounts.contains(slotOf(code))) return false;
                    source=table.mounts.at(slotOf(code));
                }
                if(!occupied.insert(source.ref).second ||
                   (source.barrel && source.barrel!=source.ref && !occupied.insert(source.barrel).second)) return false;
                auto* form=RE::TESForm::LookupByID(source.ref);
                auto* part=form?form->As<RE::TESObjectREFR>():nullptr;
                if(!part || (!source.weapon && !groupOf(code)) || !resolve(ship,mod.use[0],check) || !resolve(part,mod.ammo,check)) return false;
            }
            if(SWP::ShipEntity::Grafts(ship,next,Care::Preview)<0 || !pay(ship,next.price(old),&next)) return false;
            SWP::ShipEntity::Grafts(ship,next,Care::Commit);
            remember(ship,next);
            return true;
        }
        int graftPulse(std::monostate,RE::TESObjectREFR* ship,RE::BSFixedString input,float loss,bool repair){
            Plan p;
            if(!ship || !p.decode(input.c_str()?input.c_str():"") || !p.count) return -1;
            return SWP::ShipEntity::Grafts(ship,p,Care::Pulse,nullptr,loss,repair);
        }
        std::vector<std::int32_t> health(std::monostate,RE::TESObjectREFR* ship,RE::BSFixedString input){
            Plan p;
            GraftHealth snapshot;
            if(!ship || !p.decode(input.c_str()?input.c_str():"") || !p.count ||
                SWP::ShipEntity::Grafts(ship,p,Care::Preview,&snapshot)<0) return {};
            std::vector<std::int32_t> result;
            for(int i=0;i<p.count;++i){
                const int hp=snapshot.parts[i].hp;
                result.push_back(p.offline[i] ? -hp : hp);
            }
            return result;
        }
        std::vector<std::int32_t> activeEffects(std::monostate,RE::TESObjectREFR* ship, RE::BSFixedString input) {
            Plan p;
            if(!p.decode(input.c_str()?input.c_str():"")) return {};
            if(ship && p.count && SWP::ShipEntity::Grafts(ship,p,Care::Preview)<0) return {};
            std::vector<std::int32_t> result{1};
            for(auto [key,amount]:p.effects()){
                result.push_back(key);
                result.push_back(amount);
            }
            return result;
        }
        std::vector<std::int32_t> effects(std::monostate, RE::BSFixedString input) {
            return activeEffects({},nullptr,input);
        }
        std::vector<std::int32_t> inspect(std::monostate, RE::BSFixedString input) {
            Plan p;
            if(!p.decode(input.c_str()?input.c_str():"")) return {};
            std::vector<std::int32_t> v{p.bonuses};
            for(int i=0;i<p.count;++i){
                int code=p.rows[i][0];
                auto& mod=catalogue().entries.at(moduleId(code));
                v.push_back(mod.artIndex()+10*paletteOf(code)); v.push_back(p.poses[i].root);
                v.push_back(mod.weapon ? -slotOf(code) : slotOf(code));
            }
            return v;
        }
        bool attach(std::monostate,RE::TESObjectREFR* owner, RE::TESObjectREFR* host,
                    RE::TESObjectREFR* piece, RE::BSFixedString input, std::int32_t index) {
            if(!owner) return false;
            const auto id=owner->GetFormID();
            if(index==-1){
                std::scoped_lock lock(gate);
                std::erase_if(grafts,[&](const Graft& g){return g.owner==id;});
                return true;
            }
            Plan p;
            if(!host||!piece||piece==host||piece==owner||index<0||
                !p.decode(input.c_str()?input.c_str():"")||index>=p.count) return false;
            const auto base=piece->GetBaseObject();
            // STAT editor names may be stripped at runtime. Match the exact art
            // requested by RenderDesign in the loaded light plugin instead.
            auto* data=RE::TESDataHandler::GetSingleton();
            if(!base || !data) return false;
            const int code=p.rows[index][0], palette=paletteOf(code);
            const auto& mod=catalogue().entries.at(moduleId(code));
            const unsigned art=mod.artForm(palette);
            bool matches=false;
            for(auto* file:data->compiledFileCollection.smallFiles){
                if(file && _stricmp(file->fileName,"ArcaneConduit_LivingShips.esm")==0){
                    matches=base->GetFormID()==(0xFE000000u | (unsigned(file->smallIndex)<<12) | art);
                    break;
                }
            }
            if(!matches) return false;
            const auto& t=p.poses[index];
            auto [x,y,z]=t.rotation;
            RE::NiTransform f;
            f.scale=t.scale;
            f.rotate=RE::NiMatrix3(x.x,y.x,z.x,0,x.y,y.y,z.y,0,x.z,y.z,z.z,0);
            auto c=t.center;
            // Rib geometry runs from z=0 to 2.3 m. Center its pivots on the artwork.
            if(mod.skin==1) c=c-t.rotation.apply({0,0,1.15f*t.scale});
            f.translate={c.x,c.y,c.z};
            std::scoped_lock lock(gate);
            grafts.push_back({id,host->GetFormID(),piece->GetFormID(),base->GetFormID(),t.root,f,code,t.launchOrigin(mod),t.outlet.y,index,p.rows[index]});
            return true;
        }
        RE::NiPointer<RE::NiAVObject> node(std::uint32_t id,std::uint32_t baseID=0){
            auto* form=RE::TESForm::LookupByID(id);
            auto* ref=form ? form->As<RE::TESObjectREFR>() : nullptr;
            // CommonLib's As<TESObjectREFR> checks the exact REFR form type.
            if(!ref && form) ref=form->As<RE::Actor>();
            if(!ref||ref->IsDeleted()||ref->IsDisabled()) return {};
            if(baseID){
                auto base=ref->GetBaseObject();
                if(!base || base->GetFormID()!=baseID) return {};
            }
            auto lock=ref->loadedData.LockRead();
            if(auto* loaded=*lock) return loaded->data3D;
            return {};
        }
    }
    namespace Impact {
        // Separate lock: callbacks never touch the ship registry or the VM.
        std::mutex mutex;
        std::vector<Box> boxes;
        std::vector<Contact> pending;
        std::map<unsigned,Clock::time_point> seen;

        void record(const Box& box,float damage,bool direct){
            if(pending.size()>=512 || !std::isfinite(damage) || damage<=0) return;
            pending.push_back({box.owner,box.index,box.row,std::min(10000.f,damage),direct,Clock::now()});
        }
        void sweep(unsigned id,unsigned shooter,Vec from,Vec to,float damage){
            if(!id || !(damage>0)) return;
            std::scoped_lock lock(mutex);
            if(seen.contains(id)) return;
            const auto* first=select(boxes,from,to,0,shooter);
            if(first){
                seen[id]=Clock::now();
                record(*first,damage,true);
            }
        }
        class Sink final : public RE::BSTEventSink<RE::TESHitEvent> {
            RE::BSEventNotifyControl ProcessEvent(const RE::TESHitEvent& e,RE::BSTEventSource<RE::TESHitEvent>*) override {
                constexpr auto next=RE::BSEventNotifyControl::kContinue;
                if(!tracking || !e.target || !e.usesHitData) return next;
                const unsigned target=e.target->GetFormID();
                const auto& point=e.hitData.impactData.location;
                const auto& v=e.hitData.impactData.velocity;
                const float damage=std::max(e.hitData.healthDamage,e.hitData.totalDamage);
                Vec end{point.x,point.y,point.z},start=end;
                if(e.cause){
                    const auto p=e.cause->GetPosition();
                    const float d=(RE::NiPoint3(end.x,end.y,end.z)-p).Length();
                    float speed=std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);
                    if(speed>.001f && std::isfinite(d)) start=end-Vec{v.x*d/speed,v.y*d/speed,v.z*d/speed};
                }
                std::scoped_lock lock(mutex);
                if(inFlight && seen.contains(inFlight)) return next;
                if(auto* first=select(boxes,start,end,target,0);first && damage>0){
                    if(inFlight) seen[inFlight]=Clock::now();
                    record(*first,damage,target==first->piece);
                }
                return next;
            }
        };
        void install(){
            static Sink sink;
            if(auto* source=RE::TESHitEvent::GetEventSource()) source->RegisterSink(&sink);
            if(!EI::Hook::InstallGrafts()) REX::WARN("Living grafts: missile sweep unavailable, using hit events.");
        }
        void publish(std::vector<Box> next){
            std::scoped_lock lock(mutex);
            boxes=std::move(next);
            tracking=!boxes.empty();
            auto cutoff=Clock::now()-std::chrono::seconds(10);
            std::erase_if(seen,[&](auto& it){return it.second<cutoff;});
            std::erase_if(pending,[&](auto& hit){return hit.time<cutoff;});
        }
        void reset(){
            std::scoped_lock lock(mutex);
            tracking=false; boxes.clear(); seen.clear(); pending.clear();
        }
    }
    Structure::Environment ReadStructure(unsigned ship,bool pulse){
        std::scoped_lock lock(gate);
        auto it=environments.find(ship);
        if(it==environments.end()) return {};
        auto copy=it->second;
        if(pulse) it->second.changed=false;
        return copy;
    }
    void RouteImpact(unsigned ship,GraftHealth& state,float loss,int root,bool pulse){
        using namespace Impact;
        std::vector<Contact> hits;
        {
            std::scoped_lock lock(mutex);
            std::erase_if(pending,[&](const Contact& h){
                if(h.owner!=ship) return false;
                // Allow the next native hull sample to consume a just-arrived
                // contact before a coincident maintenance pulse clears it.
                if(pulse && !(loss>0) && Clock::now()-h.time<std::chrono::milliseconds(350)) return false;
                if(h.matches(state)) hits.push_back(h);
                return true;
            });
        }
        // Armour can absorb a whole hull hit. A standalone crossing of a
        // protruding graft has no hull sample, so resolve it on the care pulse.
        if(pulse && !(loss>0)){
            for(auto& h:hits) if(h.direct) state.wound(h.index,int(std::ceil(h.damage)));
        }else distribute(state,hits,loss,root);
    }
    void Tick(){
        std::vector<Graft> work;
        {std::scoped_lock lock(gate); work=grafts;}
        std::vector<Impact::Box> boxes;
        boxes.reserve(work.size());
        for(const auto& g:work){
            auto host=node(g.host),piece=node(g.piece,g.base);
            if(!host||!piece||host.get()==piece.get()) continue;
            auto* anchor=host->GetObjectByName(RE::BSFixedString{sockets[g.root]});
            if(!anchor || !piece->parent || anchor->world.scale<=.0001f) continue;
            auto desired=anchor->world*g.local;
            auto& parent=piece->parent->world;
            if(parent.scale<=.0001f) continue;
            const auto& mod=catalogue().entries.at(moduleId(g.code));
            auto world=[&](float x,float y,float z){
                auto a=desired.rotate*RE::NiPoint3(x,y,z);
                return Vec{a.x,a.y,a.z};
            };
            const auto pos=desired.translate;
            Vec center{pos.x,pos.y,pos.z};
            if(mod.skin==1) center=center+world(0,0,1.15f*desired.scale);
            boxes.push_back({g.owner,g.host,g.piece,g.index,g.row,center,Impact::bounds(mod,desired.scale),
                {world(1,0,0),world(0,1,0),world(0,0,1)}});
            auto inv=parent.rotate.Transpose();
            auto& local=piece->local;
            local.translate=inv*((desired.translate-parent.translate)/parent.scale);
            local.rotate=inv*desired.rotate;
            local.scale=desired.scale/parent.scale;
            RE::NiUpdateData update{};
            (void)piece->Update(&update);
            (void)piece->UpdateTransformAndBounds(&update);
        }
        Impact::publish(std::move(boxes));
    }
    bool SpendRepair(RE::TESObjectREFR* ship,const Bill& costs){return pay(ship,costs);}
    void Clear(){Emit::Reset();std::scoped_lock lock(gate); grafts.clear(); activeCosts.clear(); guns.clear(); weaponEfficiency.clear(); strengths.clear(); environments.clear(); Impact::reset();}
    void ResetMounts(RE::TESObjectREFR* ship){
        std::scoped_lock lock(gate);
        auto it=guns.find(ship->GetFormID());
        if(it!=guns.end()) it->second.mounts.clear();
    }
    FireResult FireGun(RE::TESObjectREFR* ship,float baseCost,unsigned reference,unsigned weapon,int group,
                       RE::TESObjectREFR* target,bool organOnly){
        constexpr auto blocked=FireResult::Blocked;
        if(!ship || !(baseCost>0) || !std::isfinite(baseCost) || group<0 || group>3) return blocked;
        const bool surface=!reference && !organOnly;
        // Only inspect the firing bonded mount. Never change a shared WEAP or PROJ.
        auto* firingForm=weapon?RE::TESForm::LookupByID(weapon):nullptr;
        auto* gun=firingForm?firingForm->As<RE::TESObjectWEAP>():nullptr;
        unsigned muzzleRef=reference;
        if(reference && !gun){
            // A GBFM mount may expose the actual WEAP only on its registered barrel.
            Mount mount{};
            {
                std::scoped_lock lock(gate);
                if(auto it=guns.find(ship->GetFormID());it!=guns.end()){
                    if(int slot=it->second.exact(reference)) mount=it->second.mounts.at(slot);
                }
            }
            if(mount.weapon){
                auto* barrel=RE::TESForm::LookupByID(mount.weapon);
                gun=barrel?barrel->As<RE::TESObjectWEAP>():nullptr;
                if(mount.barrel) muzzleRef=mount.barrel;
            }
        }
        auto* data=gun?gun->weaponData.get():nullptr;
        auto* ammo=data && data->WeaponAmmoData?data->WeaponAmmoData->ammo:nullptr;
        auto* proj=reference && ammo && ammo->GetFormType()==RE::FormType::kAMMO?ammo->data.projectile:nullptr;
        const bool instant=proj && proj->GetFormType()==RE::FormType::kPROJ &&
            proj->data.flags.any(RE::BGSProjectileData::BGSProjectileFlags::kHitScan);
        Bill extra;
        const Module* mod=nullptr;
        std::uint32_t ref=0;
        int code=0;
        Graft emitter{};
        float efficiency=1;
        {
            std::scoped_lock lock(gate);
            const auto id=ship->GetFormID();
            if(auto it=activeCosts.find(id);it!=activeCosts.end()) extra=it->second[0];
            auto it=guns.find(id);
            if(it!=guns.end() && group && it->second.organs[group]){
                code=it->second.organs[group];
                mod=&catalogue().entries.at(moduleId(code));
                if(surface) baseCost=2.f;
            }else if(organOnly || (surface && !weapon)) return blocked;
            else if(it!=guns.end() && !it->second.codes.empty()){
                auto& table=it->second;
                int slot=surface?table.select(weapon,group):table.exact(reference);
                if(!slot){
                    if(!surface || !group || table.mounts.empty()) return blocked;
                    for(auto [s,c]:table.codes){
                        if(!table.mounts.contains(s) || groupOf(c)==group || table.mounts.at(s).weapon==weapon) return blocked;
                    }
                }else{
                    mod=table.definition(slot);
                    if(mod) code=table.codes.at(slot);
                    ref=table.mounts.at(slot).ref;
                }
            }
            if(code && weaponEfficiency.contains(id) && weaponEfficiency.at(id).contains(code))
                efficiency=weaponEfficiency.at(id).at(code);
            if(efficiency<=0) return blocked;
            if(mod && (surface || instant || mod->projectile.type!=Round::None)){
                auto match=std::find_if(grafts.begin(),grafts.end(),[&](auto& g){return g.owner==id && g.code==code;});
                if(match==grafts.end()) return blocked;
                emitter=*match;
            }
        }
        RE::TESObjectREFR* part=nullptr;
        if(mod){
            auto* form=ref?RE::TESForm::LookupByID(ref):nullptr;
            part=mod->natural?ship:(form?form->As<RE::TESObjectREFR>():nullptr);
            if(!part || part->IsDeleted() || part->IsDisabled()) return blocked;
            for(auto& [name,n]:mod->use[0]) extra[name]+=n;
        }
        // Conventional rounds are engine-owned. Charge additional power
        // for lost efficiency without editing shared weapon records.
        if(!surface && !emitter.host) baseCost/=std::max(.1f,efficiency);
        auto charge=[&](const Emit::Commit& launch={}){return pay(ship,actionBill(extra,Action::Shot,baseCost,surface,Bonus(ship,1)),nullptr,part,mod,launch);};
        Projectile shot=mod?mod->projectile:Projectile{};
        if(surface && shot.type==Round::None){
            if(!gun || !target) return blocked;
            shot=Emit::batteryBolt(data && data->WeaponDamage?data->WeaponDamage->attackDamage:0.f);
            // A stock group has no designer outlet. Use the piloted body's animated mouth.
            if(!emitter.host){
                auto body=CMT::Living::SurfacePilotBody(ship->GetFormID());
                auto* actor=body?RE::TESForm::LookupByID(body):nullptr;
                RE::NiPoint3 pos,axis;
                if(!actor || !ARC::Muzzle::Mouth(actor->As<RE::Actor>(),pos,axis)) return blocked;
                Emit::Muzzle muzzle{{pos.x,pos.y,pos.z},{axis.x,axis.y,axis.z},body};
                return Emit::Launch(ship,target,muzzle,shot,-1000-group,true,charge)?FireResult::Launched:blocked;
            }
        }
        if(instant && shot.type==Round::None){
            shot=Emit::spaceBolt(data->WeaponDamage?data->WeaponDamage->attackDamage:0.f,proj->data.range);
            if(!emitter.host){
                auto mount=node(muzzleRef);
                if(!mount) return blocked;
                const auto& transform=mount->world;
                auto axis=transform.rotate*RE::NiPoint3(0,1,0);
                auto pos=transform.translate+axis;
                Emit::Muzzle muzzle{{pos.x,pos.y,pos.z},{axis.x,axis.y,axis.z},muzzleRef,efficiency};
                return Emit::Launch(ship,target,muzzle,shot,0,false,charge)?FireResult::Launched:blocked;
            }
        }
        if(!emitter.host) return charge()?FireResult::Conventional:blocked;
        auto host=node(emitter.host);
        if(!host || !node(emitter.piece,emitter.base)) return blocked;
        auto* anchor=host->GetObjectByName(RE::BSFixedString{sockets[emitter.root]});
        if(!anchor || !(anchor->world.scale>0)) return blocked;
        auto& w=anchor->world;
        auto v=emitter.muzzle,a=emitter.axis;
        auto pos=w.translate+w.rotate*RE::NiPoint3(v.x,v.y,v.z)*w.scale;
        auto axis=w.rotate*RE::NiPoint3(a.x,a.y,a.z);
        Emit::Muzzle muzzle{{pos.x,pos.y,pos.z},{axis.x,axis.y,axis.z},emitter.host};
        int key=mod->natural?-moduleId(code):slotOf(code);
        muzzle.efficiency=efficiency;
        return Emit::Launch(ship,target,muzzle,shot,key,surface,charge)?FireResult::Launched:blocked;
    }
    bool SpendAction(RE::TESObjectREFR* ship,Action action,float baseCost,bool surface){
        if(!ship || !(baseCost>0) || !std::isfinite(baseCost)) return false;
        Bill extra;
        {
            std::scoped_lock lock(gate);
            auto it=activeCosts.find(ship->GetFormID());
            if(it!=activeCosts.end()) extra=it->second[static_cast<unsigned>(action)];
        }
        return pay(ship,actionBill(extra,action,baseCost,surface,Bonus(ship,1)));
    }
    float Bonus(RE::TESObjectREFR* ship,int kind){
        if(!ship||kind<1||kind>5) return 0;
        {
            std::scoped_lock lock(gate);
            if(auto it=strengths.find(ship->GetFormID());it!=strengths.end()) return it->second[kind];
        }
        const float packed=SFCF::DynamicAV::GetBase(ship,SFCF::DynamicAV::Find(av));
        if(!std::isfinite(packed)||packed<0||packed>1023) return 0;
        return float(std::min(2,(int(packed)>>(2*(kind-1)))&3));
    }
    namespace Routes {
        using Clock=std::chrono::steady_clock;
        struct Metrics {
            std::atomic_uint64_t searches{},inlineRuns{},rejected{},expired{},waitUs{},workUs{};
            void report(){
                const auto n=++searches;
                if(n%256==0)REX::INFO("[LivingShip] {} searches, mean wait {} us, mean search {} us, {} inline, {} rejected steps, {} expired groups",
                    n,waitUs.load()/n,workUs.load()/n,inlineRuns.load(),rejected.load(),expired.load());
            }
        };
        Metrics metrics;
        struct Member {
            int id;
            Traffic::Other shape;
            float height; // zero for obstacles and the reserved hatch
        };
        struct Group {
            uint64_t era=SFCF::Bus::Era();
            Clock::time_point made=Clock::now();
            unsigned shell{},body{};
            const Traffic::Deck* deck{};
            Traffic::Frame frame{};
            Vec goal;
            std::vector<Member> members;
            std::vector<Impact::Box> grafts;
            std::vector<std::optional<Vec>> steps;
            unsigned left{},retries{};
            std::vector<Traffic::Other> others(size_t i)const{
                std::vector<Traffic::Other> out;
                out.reserve(members.size());
                for(size_t j=0;j<members.size();++j)if(i!=j)out.push_back(members[j].shape);
                return out;
            }
            bool current()const{
                return era==SFCF::Bus::Era()&&Clock::now()-made<std::chrono::seconds(1);
            }
        };
        std::mutex lock;
        std::shared_ptr<Group> pending;
        std::vector<int> arrivals;
        void listen(){
            using namespace SFCF::Bus;
            auto reset=[](const Event&){std::scoped_lock guard(lock);pending.reset();arrivals.clear();};
            static auto load=Subscribe("World.Load.Begin",reset,{.deliver=Deliver::kNow});
            static auto place=Subscribe("World.Place.Changed",reset,{.deliver=Deliver::kNow});
            static auto change=Subscribe("LivingShip.Passenger.Changed",[](const Event& e){
                std::scoped_lock guard(lock);
                if(!e.form||e.era!=Era())return;
                std::erase(arrivals,int(e.form));
                if(e.value){
                    if(arrivals.size()>=64)arrivals.erase(arrivals.begin());
                    arrivals.push_back(int(e.form));
                }
                pending.reset();
            },{.deliver=Deliver::kNow});
        }
        void changed(std::monostate,RE::Actor* who,bool joined){
            if(who)SFCF::Bus::Publish("LivingShip.Passenger.Changed",who->GetFormID(),joined);
        }
        std::vector<int> take(std::monostate){
            std::scoped_lock guard(lock);
            return std::exchange(arrivals,{});
        }
        void plan(const std::shared_ptr<Group>& g,size_t i){
            const auto& m=g->members[i];
            auto start=Clock::now();
            metrics.waitUs+=std::chrono::duration_cast<std::chrono::microseconds>(start-g->made).count();
            if(g->current())g->steps[i]=Traffic::next(*g->deck,g->frame,m.shape.feet,g->goal,
                m.shape.radius,m.height,1,g->others(i),g->grafts);
            metrics.workUs+=std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-start).count();
            metrics.report();
        }
        void finish(const std::shared_ptr<Group>& g,size_t i){
            {
                std::scoped_lock guard(lock);
                if(pending!=g||!g->current())return;
                --g->left;
            }
            SFCF::Bus::Publish("LivingShip.Route.Result",g->body,g->members[i].id);
        }
        // The returned indices address the fresh snapshot, never a float FormID.
        std::vector<float> collect(const Group& live){
            std::shared_ptr<Group> g;
            {
                std::scoped_lock guard(lock);
                g=pending;
                if(!g||g->body!=live.body||g->shell!=live.shell||g->deck!=live.deck)return {};
                if(!g->current()){++metrics.expired;pending.reset();return {};}
                if(g->left&&g->retries++<2)return {0.f};
                pending.reset();
                if(g->left){++metrics.expired;return {};}
            }
            std::vector<Traffic::Passage> used;
            std::vector<float> result;
            for(size_t i=0;i<g->members.size();++i){
                if(!g->steps[i])continue;
                auto& old=g->members[i];
                auto it=std::find_if(live.members.begin(),live.members.end(),[&](auto& m){return m.id==old.id;});
                if(it==live.members.end()||it->height!=old.height||it->shape.radius!=old.shape.radius){++metrics.rejected;continue;}
                auto j=size_t(it-live.members.begin());
                auto others=live.others(j);
                Traffic::Space space{*live.deck,live.frame,it->shape.radius,it->height,others,live.grafts};
                Vec end=*g->steps[i];
                if(!space.accepts(it->shape.feet,live.goal,old.shape.feet,g->goal,end)||
                   !Traffic::reserve(used,{it->shape.feet,end,it->shape.radius})){++metrics.rejected;continue;}
                Vec off=live.frame.world(end)-live.frame.origin;
                result.insert(result.end(),{float(j),off.x,off.y,off.z});
            }
            return result;
        }
        std::vector<float> groupStep(std::monostate,RE::TESObjectREFR* shell,RE::TESObjectREFR* body,
            RE::BSFixedString species,std::vector<int> ids,std::vector<float> data,bool poll){
            if(!shell||!body||!species.c_str()||ids.empty()||data.size()!=2+5*ids.size())return {};
            auto it=Traffic::decks.find(species.c_str());
            if(it==Traffic::decks.end())return {};
            auto g=std::make_shared<Group>();
            g->shell=shell->GetFormID();g->body=body->GetFormID();g->deck=&it->second;
            auto p=shell->GetPosition();auto yaw=shell->GetAngleZ();
            g->frame={{p.x,p.y,p.z},std::cos(yaw),std::sin(yaw)};
            g->goal={data[0],data[1],0};
            for(size_t i=0;i<ids.size();++i){
                auto j=2+5*i;
                auto feet=g->frame.local({data[j],data[j+1],data[j+2]});
                g->members.push_back({ids[i],{feet,data[j+3]},data[j+4]});
                if(data[j+4]>0)++g->left;
            }
            {
                std::scoped_lock guard(Impact::mutex);
                for(auto& box:Impact::boxes)if(box.host==g->body)g->grafts.push_back(box);
            }
            if(poll)return collect(*g);
            if(!g->left||g->left>6)return {};
            g->steps.resize(ids.size());
            {
                std::scoped_lock guard(lock);
                pending=g;
            }
            bool async=false;
            for(size_t i=0;i<ids.size();++i)if(g->members[i].height>0){
                if(SFCF::Jobs::Enabled()&&SFCF::Jobs::Healthy()&&SFCF::Jobs::TrySubmit(
                    [g,i]{plan(g,i);},[g,i]{finish(g,i);}))async=true;
                else {++metrics.inlineRuns;plan(g,i);finish(g,i);}
            }
            if(async)return {0.f};
            return collect(*g);
        }
    }
    std::vector<float> route(RE::TESObjectREFR* shell,RE::TESObjectREFR* body,
        RE::BSFixedString species,const std::vector<float>& data,int mode){
        const auto era=SFCF::Bus::Era();
        if(!shell||!body||!species.c_str()||data.size()<7||(data.size()-7)%4)return {};
        auto it=Traffic::decks.find(species.c_str());
        if(it==Traffic::decks.end())return {};
        auto p=shell->GetPosition();
        const auto yaw=shell->GetAngleZ();
        Traffic::Frame frame{{p.x,p.y,p.z},std::cos(yaw),std::sin(yaw)};
        std::vector<Traffic::Other> actors;
        for(size_t i=7;i<data.size();i+=4)
            actors.push_back({frame.local({data[i],data[i+1],data[i+2]}),data[i+3]});
        std::vector<Impact::Box> snapshot;
        {
            std::scoped_lock guard(Impact::mutex);
            for(const auto& b:Impact::boxes)if(b.host==body->GetFormID())snapshot.push_back(b);
        }
        Vec feet=frame.local({data[0],data[1],data[2]}),goal{data[3],data[4],0};
        auto offsetOf=[&](Vec point){
            auto offset=frame.world(point)-frame.origin;
            return std::vector<float>{offset.x,offset.y,offset.z};
        };
        if(era!=SFCF::Bus::Era())return {};
        auto step=Traffic::next(it->second,frame,feet,goal,data[5],data[6],mode,actors,snapshot);
        if(!step||era!=SFCF::Bus::Era())return {};
        return offsetOf(*step);
    }
    std::vector<float> deckStep(std::monostate,RE::TESObjectREFR* shell,RE::TESObjectREFR* body,
        RE::BSFixedString species,std::vector<float> data,int mode){
        return route(shell,body,species,data,mode);
    }
    std::vector<float> riderStep(std::monostate,RE::TESObjectREFR* shell,RE::TESObjectREFR* body,
        RE::BSFixedString species,std::vector<float> data,RE::Actor* mover,bool poll){
        if(!mover)return {};
        if(poll)return {};
        return route(shell,body,species,data,1);
    }
    void Install(){
        auto* game=RE::GameVM::GetSingleton();
        auto* vm=game?game->GetVM():nullptr;
        if(!vm) return;
        Routes::listen();
        vm->BindNativeMethod("arc_livingdesigner","GroupStep",&Routes::groupStep,std::nullopt,false);
        vm->BindNativeMethod("arc_livingdesigner","PassengerChanged",&Routes::changed,std::nullopt,false);
        vm->BindNativeMethod("arc_livingdesigner","PassengerArrivals",&Routes::take,std::nullopt,false);
        vm->BindNativeMethod("arc_livingdesigner","RiderStep",&riderStep,std::nullopt,false);
        vm->BindNativeMethod("arc_livingdesigner","DeckStep",&deckStep,std::nullopt,false);
        vm->BindNativeMethod("arc_livingdesigner","Inspect",&inspect,std::nullopt,false);
        vm->BindNativeMethod("arc_livingdesigner","Effects",&effects,std::nullopt,false);
        vm->BindNativeMethod("arc_livingdesigner","ActiveEffects",&activeEffects,std::nullopt,false);
        vm->BindNativeMethod("arc_livingdesigner","GraftHealth",&health,std::nullopt,false);
        vm->BindNativeMethod("arc_livingdesigner","SetStructure",&setStructure,std::nullopt,false);
        vm->BindNativeMethod("arc_livingdesigner","TraitStrength",&traitStrength,std::nullopt,false);
        vm->BindNativeMethod("arc_livingdesigner","GraftPulse",&graftPulse,std::nullopt,false);
        vm->BindNativeMethod("arc_shipbond","SalvageForms",&salvageForms,std::nullopt,false);
        vm->BindNativeMethod("arc_shipbond","SalvageCount",&salvageCount,std::nullopt,false);
        vm->BindNativeMethod("arc_livingdesigner","RegisterGun",&registerGun,std::nullopt,false);
        vm->BindNativeMethod("arc_livingdesigner","FireGroup",&fireGroup,std::nullopt,false);
        vm->BindNativeMethod("arc_livingdesigner","Catalogue",&listModules,std::nullopt,false);
        vm->BindNativeMethod("arc_livingdesigner","PartLabel",&label,std::nullopt,false);
        vm->BindNativeMethod("arc_livingdesigner","Purchase",&purchase,std::nullopt,false);
        vm->BindNativeMethod("arc_livingdesigner","SyncPlan",&syncPlan,std::nullopt,false);
        if(!catalogue().error.empty()) REX::WARN("[LivingDesigner] LivingModules.json: {}",catalogue().error);
        vm->BindNativeMethod("arc_livingdesigner","AttachGraft",&attach,std::nullopt,false);
        SFCF::DynamicAV::Declaration d;
        d.name=av; d.source="LivingDesigner"; d.minValue=0; d.maxValue=1023;
        std::string error;
        if(!SFCF::DynamicAV::Declare(d,&error)) REX::WARN("[LivingDesigner] {}",error);
        for(auto name:{"Arc_DAV_Plasma","Arc_DAV_Spines","Arc_DAV_Venom"}){
            if(DAV::Find(name)) continue;
            d.name=name; d.defaultValue=d.maxValue=12.f;
            d.regenRate=1.f; d.regenDelay=3.f;
            if(!DAV::Declare(d,&error)) REX::WARN("[LivingDesigner] {}",error);
        }
        if(!DAV::Find("Arc_DAV_BioEnergy")){
            d.name="Arc_DAV_BioEnergy"; d.defaultValue=d.maxValue=100.f;
            d.regenRate=5.f; d.regenDelay=1.f;
            if(!DAV::Declare(d,&error)) REX::WARN("[LivingDesigner] {}",error);
        }
        if(!DAV::Find("Arc_DAV_Biomass")){
            d.name="Arc_DAV_Biomass"; d.defaultValue=d.maxValue=200.f;
            d.regenRate=1.f; d.regenDelay=10.f;
            if(!DAV::Declare(d,&error)) REX::WARN("[LivingDesigner] {}",error);
        }
    }
}
