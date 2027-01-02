#include "Emitter.h"
#include "../../ArcaneConduit/src/SpellForms.h"
#include "RE/B/BGSProjectile.h"
#include "RE/B/BSPointerHandle.h"
#include "RE/P/Projectile.h"
#include "REX/LOG.h"
#include <atomic>
#include <cstring>
#include "../../ShipWeaponPowers/src/LivingVitals.h"
#include "../../ShipWeaponPowers/src/ShipEntity.h"
#include "Input.h"
#include "VisualFx.h"
#include "RE/A/Actor.h"
#include "RE/A/ActorValues.h"
#include "RE/B/BSContainer.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESObjectCELL.h"
#include "RE/T/TESObjectREFR.h"
#include "RE/U/UI.h"
#include <mutex>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

namespace CMT::Designer::Emit {
    namespace {
        using Point=RE::NiPoint3;
        using Ref=RE::TESObjectREFR;
        using Key=std::pair<unsigned,int>;
        // Only payloads are stored here. Starfield owns movement, collision and destruction.
        struct Shot {
            unsigned ship,host;
            Round type;
            bool surface;
            float power,timeout;
            unsigned form{};
            Contact contact{};
            Point position{};
            int poison{};
            float delay{};
        };
        std::atomic_bool enabled{};
        std::map<RE::Projectile*,Shot> flying;
        std::vector<Shot> effects;
        RE::NiPointer<Ref> resolve(unsigned raw){
            if(!raw) return {};
            RE::BSPointerHandle<Ref> handle{};
            static_assert(sizeof(handle)==sizeof(RE::BSUntypedPointerHandle<>));
            reinterpret_cast<RE::BSUntypedPointerHandle<>&>(handle)=RE::BSUntypedPointerHandle<>{raw};
            return RE::BSPointerHandleManagerInterface<Ref>::GetSmartPointer(handle);
        }
        // Same 1.16.244 engine call as DualWield's weapon pellet loop. The
        // output is a 32-bit reference handle. Use the engine's own defaults
        // and destructor for both Locations and weapon instance data.
        using Data=RE::ProjectileLaunchData;
        static_assert(sizeof(Data)==0xf8 && offsetof(Data,projectileBase)==0x30 && offsetof(Data,useOrigin)==0xe4);
        constexpr std::uintptr_t setLocationCell=0xACC330;
        const auto base=reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
        bool supported(){
            constexpr unsigned char ctor[]={0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x4c,0x24,8,0x57};
            constexpr unsigned char dtor[]={0x48,0x89,0x5c,0x24,8,0x48,0x89,0x74,0x24,0x10,0x57};
            constexpr unsigned char launch[]={0x48,0x8b,0xc4,0x48,0x89,0x58,0x18,0x48,0x89,0x48,8,0x55};
            constexpr unsigned char location[]={0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0x85,0xd2,0x74,0x45};
            return base && !std::memcmp(reinterpret_cast<void*>(base+0x5A3200),ctor,sizeof ctor) &&
                !std::memcmp(reinterpret_cast<void*>(base+0x5A3370),dtor,sizeof dtor) &&
                !std::memcmp(reinterpret_cast<void*>(base+setLocationCell),location,sizeof location) &&
                !std::memcmp(reinterpret_cast<void*>(base+0x1B3BD50),launch,sizeof launch);
        }
        struct LaunchData {
            alignas(Data) std::byte bytes[sizeof(Data)]{};
            Data* data=reinterpret_cast<Data*>(bytes);
            LaunchData(){reinterpret_cast<void(*)(Data*)>(base+0x5A3200)(data);}
            ~LaunchData(){reinterpret_cast<void(*)(Data*)>(base+0x5A3370)(data);}
        };
        constexpr unsigned keys[]={0x4F,0x50,0x51}; // DIK_NUMPAD1..3
        std::mutex lock;
        std::map<Key,float> cooldown;
        Point point(Vec v){return {v.x,v.y,v.z};}
        Ref* lookup(unsigned id){
            auto* form=RE::TESForm::LookupByID(id);
            auto* r=form?form->As<Ref>():nullptr;
            if(!r && form) r=form->As<RE::Actor>();
            return r && !r->IsDeleted() && !r->IsDisabled()?r:nullptr;
        }
        unsigned material(Round type){
            return type==Round::Plasma?20u:type==Round::Venom?3u:30u;
        }
        bool hostile(Ref* r,bool surface){
            auto* player=RE::PlayerCharacter::GetSingleton();
            if(!r || !player || r==player || r->IsDeleted() || r->IsDisabled()) return false;
            auto* actor=surface?r->As<RE::Actor>():r->GetSpaceshipPilot();
            return actor && actor!=player && !actor->IsDead() && actor->IsHostileToActor(player);
        }
        Point center(Ref* r,bool surface){
            auto p=r->GetPosition();
            if(surface) p.z+=std::clamp((r->GetBoundMax().z-r->GetBoundMin().z)*.5f,.35f,2.5f);
            return p;
        }
        Ref* acquire(Ref* ship,Ref* preferred,Point start,Point axis,float range){
            if(!ship->parentCell) return nullptr;
            if(preferred){
                if(auto* vessel=preferred->GetSpaceship()) preferred=vessel;
                if(preferred!=ship && hostile(preferred,false)) return preferred;
            }
            // Gather references before invoking any game logic on candidates.
            std::vector<RE::NiPointer<Ref>> nearby;
            ship->parentCell->ForEachReferenceInRange(RE::NiPoint3A(start.x,start.y,start.z),range,
                [&](const RE::NiPointer<Ref>& r){
                    if(r && r.get()!=ship && r->Is(RE::FormType::kREFR)) nearby.push_back(r);
                    return RE::BSContainer::ForEachResult::kContinue;
                });
            Ref* best=nullptr;
            float score=.70f;
            for(auto& p:nearby){
                if(!hostile(p.get(),false)) continue;
                auto dir=p->GetPosition()-start;
                if(dir.Unitize()<=0) continue;
                float aim=axis.Dot(dir);
                if(aim>score){best=p.get();score=aim;}
            }
            return best;
        }
        void hit(Shot& s,Ref* target,int index){
            float amount=s.power*pulse(s.type,index);
            if(s.surface){
                auto* av=RE::ActorValue::GetSingleton();
                if(av && av->health) target->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage,*av->health,-amount);
            }else SWP::ShipEntity::BioImpact(target,amount,shieldFactor(s.type));
            ARC::VisualFx::OverlayBurst(s.position,material(s.type),index?.42f:s.type==Round::Plasma?1.45f:.8f);
        }
        bool dispatch(Shot& s,float dt){
            // Defer gameplay work out of the engine's impact callback.
            auto* ship=lookup(s.ship);
            auto target=resolve(s.contact.victim);
            if(!ship || !target || !target->parentCell) return false;
            Ref* victim=target.get();
            if(!s.surface){
                if(auto* vessel=victim->GetSpaceship()) victim=vessel;
                if(!ship->IsInSpace(true) || victim->parentCell!=ship->parentCell) return false;
            }else if(RE::PlayerCharacter::GetSingleton()->IsInSpace(true)) return false;
            if(victim==ship || victim->GetFormID()==s.host || !hostile(victim,s.surface)) return false;
            if(s.poison){
                if((s.delay-=dt)>0) return true;
                s.position=center(victim,s.surface);
                hit(s,victim,s.poison++);
                s.delay+=1.f;
                return s.poison<=3;
            }
            static std::atomic_uint contacts{};
            if(contacts.fetch_add(1)<12)
                REX::INFO("[LivingShip] PMIS {:08X} native contact {:08X}",s.form,victim->GetFormID());
            hit(s,victim,0);
            SWP::ShipEntity::GrantGrowth(ship,SWP::Animal::impactXp);
            if(s.type!=Round::Venom) return false;
            s.poison=1;s.delay=1.f;
            return true;
        }
    }
    void EnableMissiles(){
        enabled=supported();
        if(!enabled) REX::WARN("[LivingShip] unsupported native missile launcher, batteries disabled.");
    }
    void Initialize(RE::Projectile* p){
        if(!enabled || p->GetFormType()!=RE::FormType::kPMIS) return;
        std::scoped_lock guard(lock);
        flying.erase(p);
    }
    bool ProcessImpact(RE::Projectile* p){
        if(!enabled || p->GetFormType()!=RE::FormType::kPMIS) return false;
        std::scoped_lock guard(lock);
        auto it=flying.find(p);
        if(it==flying.end() || it->second.form!=p->GetFormID()) return false;
        auto& shot=it->second;
        for(auto& impact:p->impacts){
            if(!shot.contact.take(impact.processed,p->shooterHandle,impact.collidee)) continue;
            shot.position=impact.location.position;
            if(shot.contact.victim) effects.push_back(shot);
            break;
        }
        return true;
    }
    bool Launch(Ref* ship,Ref* target,const Muzzle& muzzle,const Projectile& spec,int key,bool surface,
                const Payment& pay){
        auto* player=RE::PlayerCharacter::GetSingleton();
        auto* host=lookup(muzzle.host);
        if(!enabled || !ship || !host || !player || !host->parentCell || spec.type==Round::None) return false;
        Key id{ship->GetFormID(),key};
        {std::scoped_lock guard(lock); if((spec.cooldown>0 && cooldown.contains(id)) || flying.size()>=96) return false;}
        Point start=point(muzzle.position),axis=point(muzzle.direction);
        if(!(axis.Unitize()>0)) return false;
        float range=reach(spec,surface);
        if(surface){
            if(player->IsInSpace(true)) return false;
        }else{
            if(ship->GetSpaceshipPilot()!=player || !ship->IsInSpace(true)) return false;
            target=acquire(ship,target,start,axis,range);
        }
        if(!hostile(target,surface) || target==host || target==ship) return false;
        auto aim=center(target,surface),dir=aim-start;
        float distance=dir.Unitize();
        if(!(distance>.15f && distance<=range && axis.Dot(dir)>.15f)) return false;
        const float velocity=speed(spec,surface);
        const auto* art=missileArt(spec.type);
        if(!art || !(velocity>0) || !std::isfinite(velocity) || !std::isfinite(range)) return false;
        auto* form=ARC::SpellForms::ShipMissile(art,velocity,range);
        auto* missile=form?form->As<RE::BGSProjectile>():nullptr;
        if(!missile || missile->data.explosionType ||
            missile->data.flags.any(RE::BGSProjectileData::BGSProjectileFlags::kHitScan)) return false;
        Shot shot{ship->GetFormID(),muzzle.host,spec.type,surface,
                  damage(spec,surface,Bonus(ship,3),muzzle.efficiency),range/velocity+1.f};
        return pay([&]{
            LaunchData args;
            auto& data=*args.data;
            data.origin.position=start;
            // Use the engine's Location setter to resolve the cell and own the form reference.
            using SetLocationCell=void(*)(RE::Location*,RE::TESObjectCELL*);
            reinterpret_cast<SetLocationCell>(base+setLocationCell)(&data.origin,host->parentCell);
            data.parentCell=host->parentCell;
            data.projectileBase=missile;
            data.shooter=surface?host:ship;
            data.destination=point(launchAngles({dir.x,dir.y,dir.z}));
            data.useOrigin=true;
            unsigned handle{};
            using Fire=unsigned*(*)(unsigned*,Data*,unsigned);
            reinterpret_cast<Fire>(base+0x1B3BD50)(&handle,&data,0);
            auto ref=resolve(handle);
            if(!ref || ref->GetFormType()!=RE::FormType::kPMIS || ref->GetBaseObject().get()!=missile){
                REX::WARN("[LivingShip] native missile failed for {} handle {:08X}",art,handle);
                return false;
            }
            auto* p=ref->As<RE::Projectile>();
            if(!p) return false;
            p->movementDirection=dir;
            p->velocity=dir*velocity;
            p->range=range;
            p->damage=0.f; // only one payload, on the actual engine contact
            shot.form=p->GetFormID();
            static std::atomic_uint samples{};
            if(samples.fetch_add(1)<12)
                REX::INFO("[LivingShip] PMIS {:08X} PROJ {:08X} host {:08X} {} speed {} range {}",
                    shot.form,missile->GetFormID(),shot.host,art,velocity,range);
            std::scoped_lock guard(lock);
            flying.insert_or_assign(p,shot);
            if(spec.cooldown>0) cooldown[id]=spec.cooldown;
            return true;
        });
    }
    void Install(){for(auto key:keys) ARC::Input::Watch(key);}
    void Reset(){std::scoped_lock guard(lock);flying.clear();effects.clear();cooldown.clear();}
    void Tick(float dt){
        if(!(dt>0)) return;
        if(auto* ui=RE::UI::GetSingleton();ui && (ui->IsMenuOpen(RE::BSFixedString("PauseMenu")) ||
            ui->IsMenuOpen(RE::BSFixedString("MainMenu")) || ui->IsMenuOpen(RE::BSFixedString("LoadingMenu")))) return;
        auto* player=RE::PlayerCharacter::GetSingleton();
        if(!player) return;
        for(int i=0;i<3;i++) if(ARC::Input::Live() && ARC::Input::Held(keys[i])){
            auto* ship=player->GetSpaceship();
            if(ship && ship->GetSpaceshipPilot()==player && ship->IsInSpace(true))
                (void)FireGun(ship,8.f,0,0,i+1,nullptr,true);
        }
        std::vector<Shot> work;
        {
            std::scoped_lock guard(lock);
            std::erase_if(cooldown,[&](auto& kv){return (kv.second-=dt)<=0;});
            std::erase_if(flying,[&](auto& kv){return kv.second.contact.consumed || (kv.second.timeout-=dt)<=0;});
            work.swap(effects);
        }
        std::erase_if(work,[&](Shot& s){return !dispatch(s,dt);});
        if(!work.empty()){
            std::scoped_lock guard(lock);
            effects.insert(effects.end(),work.begin(),work.end());
        }
    }
}
