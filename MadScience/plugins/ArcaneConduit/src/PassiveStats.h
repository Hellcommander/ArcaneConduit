#pragma once
#include "PassiveMods.h"
#include "PassiveProgress.h"
#include "RE/A/ActorValues.h"
#include "DynamicAV.h"
#include "RE/A/Actor.h"
#include <algorithm>
#include <array>
#include <unordered_map>
#include <mutex>

namespace ARC::Passive {
    namespace AV=SFCF::DynamicAV;
    inline std::array<AV::Handle,Count> ranks{};
    inline AV::Handle physicalKnives{};
    inline int Bonus(RE::TESObjectREFR* ref) {
        return ref && ref->GetFormID()==0x14 ? progress.load() : 0;
    }
    inline int Effective(RE::TESObjectREFR* ref,AV::Handle handle,int fallback=1,int initial=20) {
        float value=handle ? AV::Get(ref,handle) : float(fallback);
        int base=std::isfinite(value) ? int(std::clamp(value,0.f,float(MaxStored))) : fallback;
        return RankAt(base,Bonus(ref),initial);
    }
    inline void Readout(const std::string& name,AV::Evaluator fn) {
        AV::RegisterEvaluator(name,std::move(fn));
        AV::Declaration d;
        d.name=name; d.source="ArcaneConduit"; d.kind=AV::Kind::kFunctional;
        d.evaluator=name; d.persist=false;
        if (!AV::Find(name)) AV::Declare(d);
    }
    inline void Init() {
        Readout("ArcPassiveRankLimit",[](auto* ref,auto){return float(Cap(Bonus(ref)));});
        Readout("ArcVenomRankLimit",[](auto* ref,auto){return float(Cap(Bonus(ref),100));});
        Readout("ArcVenomRankEffective",[](auto* ref,auto){return float(Effective(ref,AV::Find("ArcVenomRank"),5,100));});
        for (auto name:{"ArcCosmicCharge","ArcCosmicGravity","ArcCosmicExposure"}) {
            AV::Declaration d;
            d.name=name; d.source="ArcaneConduit"; d.persist=false;
            d.minValue=0; d.maxValue=8;
            if (!AV::Find(name)) AV::Declare(d);
        }
        AV::Declaration consume;
        consume.name="ArcKnifeSpendDuplicates"; consume.source="ArcaneConduit";
        consume.minValue=0; consume.maxValue=1;
        if (!AV::Find(consume.name)) AV::Declare(consume);
        physicalKnives=AV::Find(consume.name);
        for (int i=0;i<Count;++i) {
            auto key=std::string("ArcPassive")+rules[i].id;
            AV::Declaration d;
            d.name=key.c_str(); d.source="ArcaneConduit"; d.defaultValue=1;
            d.minValue=0; d.maxValue=MaxStored; d.persist=true;
            if (!(ranks[i]=AV::Find(key.c_str())) && AV::Declare(d)) ranks[i]=AV::Find(key.c_str());
            Readout(key+"Effective",[i](auto* ref,auto){return float(Effective(ref,ranks[i]));});
        }
    }
    inline int Rank(RE::Actor* actor,Mask mask,int i) {
        if (!(mask&Bit(i)) || !actor) return 0;
        return Effective(actor,ranks[i]);
    }
    inline float Mastery(RE::Actor* actor,Mask mask) {
        return 1.f+.08f*Rank(actor,mask,RiftMastery);
    }
    // Temporary native modifiers belong to the player. Store only the
    // changes made here. Other equipment and buffs retain their own deltas.
    struct NativeBonus {float delta{},after{};};
    inline std::array<NativeBonus,4> applied{};
    inline std::mutex bonusLock;
    inline std::atomic_bool outlet{};
    inline float insulation{}, insulatedLife{};
    inline std::array<RE::ActorValueInfo*,4> Values() {
        auto* av=RE::ActorValue::GetSingleton();
        if (!av) return {};
        return {av->fireResist,av->frostResist,av->electricResist,av->speedMult};
    }
    inline void Adjust(float resist,bool near,bool restoring=false) {
        auto* player=RE::TESForm::LookupByID<RE::Actor>(0x14);
        if (!player) return;
        const auto attrs=Values();
        const auto temp=RE::ACTOR_VALUE_MODIFIER::kTemporary;
        const std::scoped_lock lock(bonusLock);
        for (int i=0;i<4;++i) {
            auto& b=applied[i];
            float desired=i==3 ? (near ? 20.f : 0.f) : resist;
            if (i==2) desired=std::min(45.f,desired+insulation);
            if (!attrs[i] || desired==b.delta) continue;
            if (!restoring || std::abs(player->GetModifier(temp,*attrs[i])-b.after)<.01f)
                player->ModActorValue(temp,*attrs[i],desired-b.delta);
            b={desired,player->GetModifier(temp,*attrs[i])};
        }
    }
    inline nlohmann::json Snapshot() {
        const std::scoped_lock lock(bonusLock);
        auto data=nlohmann::json::array();
        for (auto b:applied) data.push_back({b.delta,b.after});
        return data;
    }
    struct Guard {float life,discount;};
    struct Mark {float life,bonus;};
    inline std::unordered_map<std::uint32_t,Mark> touched;
    inline void MarkTarget(RE::Actor* target,int rank) {
        if (!rank || !target || target->IsDead()) return;
        auto& mark=touched[target->GetFormID()];
        mark={6.f,std::max(mark.bonus,Touch(rank))};
    }
    inline float Vulnerability(RE::Actor* target) {
        auto it=touched.find(target->GetFormID());
        return it==touched.end() ? 1.f : 1.f+it->second.bonus;
    }
    inline std::unordered_map<std::uint32_t,Guard> guards;
    inline void RefreshNative(bool near) {
        outlet=near;
        auto it=guards.find(0x14);
        Adjust(it==guards.end() ? 0.f : 100.f*it->second.discount,near);
    }
    inline void Reset(const nlohmann::json* saved=nullptr,bool restoring=false) {
        guards.clear();
        insulation=insulatedLife=0;
        touched.clear();
        outlet=false;
        if (restoring) {
            const std::scoped_lock lock(bonusLock);
            applied={};
            if (saved && saved->is_array() && saved->size()==4)
                for(int i=0;i<4;++i) {
                    const auto& row=saved->at(i);
                    if (row.is_array() && row.size()==2 && row[0].is_number() && row[1].is_number())
                        applied[i]={std::clamp(row[0].get<float>(),0.f,45.f),row[1].get<float>()};
                }
        }
        Adjust(0,false,restoring);
    }
    inline void Protect(RE::Actor* actor,Mask mask) {
        if (int rank=Rank(actor,mask,InsulatedCasingAmp); rank && actor->GetFormID()==0x14) {
            insulation=float(std::min(30,3+rank));
            insulatedLife=10.f;
            RefreshNative(outlet.load());
        }
        if (int rank=Rank(actor,mask,Weathered)) {
            guards[actor->GetFormID()]={30.f,.01f*std::min(45,3*rank)};
            if (actor->GetFormID()==0x14) RefreshNative(outlet.load());
        }
    }
    inline void Age(float dt) {
        if (insulatedLife>0 && (insulatedLife-=dt)<=0) {
            insulation=0;
            RefreshNative(outlet.load());
        }
        for (auto& entry:guards) entry.second.life-=dt;
        if (std::erase_if(guards,[](const auto& entry){return entry.second.life<=0;}))
            RefreshNative(outlet.load());
        for (auto& entry:touched) entry.second.life-=dt;
        std::erase_if(touched,[](const auto& entry){return entry.second.life<=0;});
    }
    inline float Speed(int rank) {return rank ? 1.f+.01f*std::min(60,8+3*rank) : 1.f;}
    inline bool Catch(int rank) {
        // A retained knife returns as one more projectile. No inventory item is consumed.
        if (!rank) return false;
        static thread_local unsigned seed=6151;
        seed=1664525u*seed+1013904223u;
        return int((seed>>16)%100)<std::min(60,10+3*rank);
    }
}
