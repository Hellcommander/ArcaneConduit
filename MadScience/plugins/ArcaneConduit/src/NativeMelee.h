#pragma once
#include "MeleeDamage.h"
#include "Util/Memory.h"
#include "Util/SigScan.h"
#include "RE/A/Actor.h"
#include "RE/B/BGSInventoryItem.h"
#include "RE/T/TESObjectWEAP.h"
#include "RE/B/BSTSmartPointer.h"
#include "RE/T/TBO_InstanceData.h"
#include "RE/T/TESForm.h"
#include "REX/LOG.h"
#include "REL/Relocation.h"
#include <array>

namespace ARC::NativeMelee {
// Starfield 1.16.244. The ordinary melee target loop (101669) calls
// 101670 with RCX=attacker, RDX=victim, R8D=equip index, R9=null.
// This enters after target selection. The game builds and owns HitData,
// evaluates the equipped instance and invokes its usual hit dispatcher.
// No replay of the attack input, no fabricated TESHitEvent or AV debit.
struct Equipped {
    RE::TESForm* object{};
    RE::BSTSmartPointer<RE::TBO_InstanceData> instance;
};
static_assert(sizeof(Equipped)==16 && offsetof(Equipped,instance)==8);

struct Engine {
    // Explicit caller-owned return storage. The getter retains the instance
    // once, released by Equipped even on an equipment mismatch.
    using Get=Equipped* (*)(RE::Actor*,Equipped*,std::uint32_t);
    using Strike=void (*)(RE::Actor*,RE::Actor*,std::uint32_t,void*);
    Get get{};
    Strike strike{};
    bool bind() {
        const auto version=SFCF::Memory::ModuleVersionString();
        if(version!="1.16.244.0" && version!="1.16.244") return false;
        const auto getter=SFCF::Sig::TryID(101697,"Melee equipped instance");
        const auto hit=SFCF::Sig::TryID(101670,"Melee target impact");
        constexpr std::array<std::uint8_t,24> lookup{
            0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,
            0x83,0xec,0x50,0x41,0x8b,0xc0,0x48,0x8b,0xda,0xc5,0xf9,0xef};
        constexpr std::array<std::uint8_t,24> impact{
            0x48,0x85,0xd2,0x0f,0x84,0xe0,0x0d,0x00,0x00,0x48,0x8b,0xc4,
            0x48,0x89,0x58,0x08,0x44,0x89,0x40,0x18,0x48,0x89,0x50,0x10};
        if(!getter || !hit || !SFCF::Sig::BytesMatch(*getter,lookup,"Melee equipped instance") ||
           !SFCF::Sig::BytesMatch(*hit,impact,"Melee target impact")) return false;
        get=reinterpret_cast<Get>(*getter);
        strike=reinterpret_cast<Strike>(*hit);
        return true;
    }
};
inline Engine engine;

// 101703 uses the race slot to find an inventory item and then calls
// 48517 on it. HumanRace has no QNAM index for RightLeg or LeftLeg.
// For those hits supply that same query's result from the actual stack.
// The context exists only during the synchronous builder call.
struct StackContext {
    RE::Actor* actor;
    const MeleeMesh::HitStorage* hit;
    const Equipped* weapon;
    float value;
};
inline thread_local const StackContext* building{};
inline float (*originalStack)(RE::Actor*,unsigned){};
inline float stackForHit(RE::Actor* actor,unsigned index) {
    const auto* c=building;
    if(c && actor==c->actor && index==MeleeMesh::noSlot &&
       c->hit->read<RE::TESForm*>(0x58)==c->weapon->object &&
       c->hit->read<RE::TBO_InstanceData*>(0x60)==c->weapon->instance.get()) {
        building=nullptr;
        return c->value;
    }
    return originalStack(actor,index);
}

// Foot equipment is not a hand slot. Pass the weapon pair explicitly to
// the same builder and queue used by 101670, never select a held gun.
struct ContactEngine {
    using Storage=MeleeMesh::HitStorage;
    using Init=Storage* (*)(Storage*);
    using Destroy=void (*)(Storage*);
    using Build=void (*)(Storage*,RE::Actor*,RE::Actor*,const Equipped*,unsigned,bool);
    using Submit=void (*)(void*,RE::Actor*,Storage*);
    using SlotAt=const void* (*)(RE::Actor*,unsigned);
    using ItemSlot=const void* (*)(RE::Actor*,const RE::BGSInventoryItem*);
    SlotAt slotAt{};
    ItemSlot itemSlot{};
    float (*stackValue)(const RE::BGSInventoryItem*){};
    Init init{};
    Destroy destroy{};
    Build build{};
    Submit submit{};
    void** queue{};
    bool bind() {
        const auto version=SFCF::Memory::ModuleVersionString();
        if(version!="1.16.244.0" && version!="1.16.244") return false;
        const auto ctor=SFCF::Sig::TryID(104838,"HitData::ctor");
        const auto dtor=SFCF::Sig::TryID(104840,"HitData::dtor");
        const auto populate=SFCF::Sig::TryID(104846,"Melee hit builder");
        const auto process=SFCF::Sig::TryID(99967,"Melee target dispatch");
        const auto manager=SFCF::Sig::TryID(883606,"Hit queue singleton");
        const auto slots=SFCF::Sig::TryID(63537,"Actor equip slot by index");
        const auto item=SFCF::Sig::TryID(63538,"Actor inventory equip slot");
        constexpr std::array<std::uint8_t,24> slotLookup{
            0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,
            0x83,0xec,0x40,0x8b,0xda,0x48,0x8b,0xf1,0x48,0x8b,0x01,0xff};
        constexpr std::array<std::uint8_t,24> itemLookup{
            0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x18,0x57,0x48,
            0x83,0xec,0x40,0x48,0x8b,0xfa,0x48,0x8b,0xf1,0x48,0x8b,0x0a};
        if(!slots || !item ||
           !SFCF::Sig::BytesMatch(*slots,slotLookup,"Actor equip slots") ||
           !SFCF::Sig::BytesMatch(*item,itemLookup,"Inventory equip slot")) return false;
        constexpr std::array<std::uint8_t,24> construct{
            0x48,0x89,0x4c,0x24,0x08,0x53,0x48,0x83,0xec,0x30,0x48,0x8b,
            0xd9,0xc5,0xfb,0x10,0x05,0xfb,0xd9,0xfb,0x02,0xc5,0xfb,0x11};
        constexpr std::array<std::uint8_t,24> cleanup{
            0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,
            0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8,0x89,0x00,0x00,0x00,0x90};
        constexpr std::array<std::uint8_t,24> builder{
            0x48,0x8b,0xc4,0x4c,0x89,0x48,0x20,0x55,0x53,0x56,0x57,0x41,
            0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8d,0x68,0x98,0x48};
        constexpr std::array<std::uint8_t,24> dispatch{
            0x48,0x89,0x5c,0x24,0x08,0x55,0x56,0x57,0x41,0x54,0x41,0x55,
            0x41,0x56,0x41,0x57,0x48,0x81,0xec,0x60,0x01,0x00,0x00,0x4d};
        if(!ctor || !dtor || !populate || !process || !manager ||
           !SFCF::Sig::BytesMatch(*ctor,construct,"HitData::ctor") ||
           !SFCF::Sig::BytesMatch(*dtor,cleanup,"HitData::dtor") ||
           !SFCF::Sig::BytesMatch(*populate,builder,"Melee hit builder") ||
           !SFCF::Sig::BytesMatch(*process,dispatch,"Melee target dispatch") ||
           *manager!=SFCF::Memory::ModuleBase()+0x5e71728) return false;
        init=reinterpret_cast<Init>(*ctor);
        slotAt=reinterpret_cast<SlotAt>(*slots);
        itemSlot=reinterpret_cast<ItemSlot>(*item);
        destroy=reinterpret_cast<Destroy>(*dtor);
        build=reinterpret_cast<Build>(*populate);
        submit=reinterpret_cast<Submit>(*process);
        queue=reinterpret_cast<void**>(*manager);
        const auto stack=SFCF::Sig::TryID(48517,"Inventory stack value");
        const auto equipped=SFCF::Sig::TryID(101703,"Equipped stack value");
        constexpr std::array<std::uint8_t,24> stackRead{
            0x48,0x83,0xec,0x38,0x8b,0x41,0x10,0xc5,0xf8,0x29,0x74,0x24,
            0x20,0xc5,0xfa,0x10,0x35,0x77,0x5a,0x8c,0x04,0x85,0xc0,0x74};
        constexpr std::array<std::uint8_t,10> stackSite{0x8b,0xd3,0x48,0x8b,0xce,0xe8,0x22,0x9d,0xe5,0xff};
        if(!originalStack && stack && equipped && *equipped==SFCF::Memory::ModuleBase()+0x1985950 &&
           SFCF::Sig::BytesMatch(*stack,stackRead,"Inventory stack value") &&
           SFCF::Sig::BytesMatch(*populate+0x444,stackSite,"Melee equipped stack call")) {
            originalStack=reinterpret_cast<decltype(originalStack)>(*equipped);
            stackValue=reinterpret_cast<decltype(stackValue)>(*stack);
            REL::GetTrampoline().write_call<5>(*populate+0x449,reinterpret_cast<std::uintptr_t>(&stackForHit));
        }
        if(!stackValue) REX::WARN("[MeshMelee] Unindexed gear disabled, equipped stack call unavailable");
        return true;
    }
};
inline ContactEngine contact;

// Preserve 101670's normal perks and post-hit processing. Only the explicit
// synchronous mesh dispatch carries an energy adjustment. Nested native
// attacks and other threads run the original builder without adjustment.
struct RigidStrike {
    RE::Actor* actor;
    RE::Actor* target;
    const Equipped& weapon;
    unsigned index;
    float factor;
    RE::NiPoint3 point;
};
inline thread_local const RigidStrike* rigid{};
inline void buildRigid(MeleeMesh::HitStorage* hit,RE::Actor* actor,RE::Actor* target,
                       const Equipped* weapon,unsigned index,bool melee) {
    const auto* request=rigid;
    const bool ours=request && melee && request->actor==actor && request->target==target &&
        request->index==index && weapon && weapon->object==request->weapon.object &&
        weapon->instance.get()==request->weapon.instance.get();
    if(ours) rigid=nullptr;
    contact.build(hit,actor,target,weapon,index,melee);
    if(!ours || hit->read<RE::TESForm*>(0x58)!=request->weapon.object ||
       hit->read<RE::TBO_InstanceData*>(0x60)!=request->weapon.instance.get()) return;
    auto adjusted=*hit;
    if(!adjusted.scale(request->factor)) return;
    adjusted.write(0,request->point.x);
    adjusted.write(4,request->point.y);
    adjusted.write(8,request->point.z);
    *hit=adjusted;
}
inline bool bindRigid() {
    if(!contact.build || !engine.strike) return false;
    constexpr std::array<std::uint8_t,11> site{
        0xe8,0xa0,0xc6,0x1a,0x00,0x8b,0x8d,0x08,0x02,0x00,0x00};
    const auto address=reinterpret_cast<std::uintptr_t>(engine.strike)+0x61b;
    if(!SFCF::Sig::BytesMatch(address,site,"Mesh melee builder call")) return false;
    REL::GetTrampoline().write_call<5>(address,reinterpret_cast<std::uintptr_t>(&buildRigid));
    return true;
}

struct Source {
    MeleeMesh::WeaponKey key{};
    unsigned index=MeleeMesh::noSlot;
    float stack{};
    const void* equipSlot{};
    MeleeMesh::WeaponRole role{};
    Equipped held{};
    bool capture(RE::Actor* actor,unsigned form,bool left,MeleeMesh::WeaponRole kind) {
        *this={};
        role=kind;
        if(!actor || !form || !contact.itemSlot || !contact.slotAt) return false;
        const void* slot=nullptr;
        unsigned found=0;
        actor->ForEachEquippedItem([&](const RE::BGSInventoryItem& item) {
            if(item.IsEquipped() && item.object && item.object->GetFormID()==form &&
               item.object->As<RE::TESObjectWEAP>()) {
                ++found;
                held.object=item.object;
                held.instance=item.instanceData;
                slot=contact.itemSlot(actor,&item);
                if(kind!=MeleeMesh::WeaponRole::segmented && contact.stackValue)
                    stack=contact.stackValue(&item);
            }
            return RE::BSContainer::ForEachResult::kContinue;
        });
        if(found!=1 || !slot) return false;
        equipSlot=slot;
        index=MeleeMesh::resolveSlot(slot,[&](unsigned i){return contact.slotAt(actor,i);});
        if(index==MeleeMesh::noSlot && kind==MeleeMesh::WeaponRole::segmented && engine.get) {
            // A two-handed equip type may only expose its primary hand.
            Equipped hand{};
            if(engine.get(actor,&hand,left?1u:0u)==&hand && hand.object==held.object &&
               hand.instance.get()==held.instance.get()) index=left?1u:0u;
        }
        if(!MeleeMesh::usableSlot(kind,index,contact.stackValue && std::isfinite(stack))) return false;
        key={actor->GetFormID(),form,left?1u:0u,held.instance.get()};
        return true;
    }
    bool current(RE::Actor* actor,float* value=nullptr) const {
        Source live;
        if(!live.capture(actor,key.form,key.hand==1,role) || live.key!=key || live.index!=index ||
           live.equipSlot!=equipSlot || live.held.object!=held.object) return false;
        if(value) *value=live.stack;
        return true;
    }
    // Never keep a borrowed HitData object or destroy one using a local
    // SDK layout. Dispatch makes its own native copy before returning.
    template<class Deliver>
    bool apply(RE::Actor* actor,RE::Actor* target,RE::NiPoint3 point,float factor,Deliver deliver) const {
        float liveStack{};
        if(!contact.queue || !*contact.queue || !actor || !actor->currentProcess ||
           !target || target==actor || target->IsDead() || actor->IsDead() ||
           !actor->parentCell || actor->parentCell!=target->parentCell || !current(actor,&liveStack)) return false;
        MeleeMesh::HitStorage hit;
        contact.init(&hit);
        struct Lifetime {
            MeleeMesh::HitStorage& hit;
            ~Lifetime(){contact.destroy(&hit);}
        } lifetime{hit};
        hit.write(0,point.x);
        hit.write(4,point.y);
        hit.write(8,point.z);
        {
            StackContext context{actor,&hit,&held,liveStack};
            struct Restore { const StackContext* previous; ~Restore(){building=previous;} } restore{building};
            building=index==MeleeMesh::noSlot?&context:nullptr;
            contact.build(&hit,actor,target,&held,index,true);
            if(building) return false;
        }
        if(hit.read<unsigned>(0xdc)!=index || hit.read<const void*>(0x80)) return false;
        if(hit.read<RE::TESForm*>(0x58)!=held.object ||
           hit.read<RE::TBO_InstanceData*>(0x60)!=held.instance.get() || !hit.scale(factor)) return false;
        return deliver(hit);
    }
};

// Retain only the instance across frames. Resolve both actors on the
// gameplay thread and compare the hand, form and instance before dispatch.
struct Binding {
    MeleeMesh::WeaponKey key{};
    RE::BSTSmartPointer<RE::TBO_InstanceData> pin;
    bool capture(RE::Actor* actor,std::uint32_t form,bool left) {
        if(!actor || !form || !engine.get || !engine.strike) return false;
        Equipped held{};
        const auto hand=left?1u:0u;
        if(engine.get(actor,&held,hand)!=&held || !held.object || held.object->GetFormID()!=form) return false;
        pin=held.instance;
        key={actor->GetFormID(),form,hand,pin.get()};
        return true;
    }
    bool dispatch(RE::Actor* actor,RE::Actor* target,std::uint32_t form,bool left,
                  float factor,RE::NiPoint3 point) const {
        if(!(factor>0) || !std::isfinite(factor)) return false;
        if(!actor || !target || actor==target || actor->IsDead() || target->IsDead() ||
           actor->IsDisabled() || target->IsDisabled() || !actor->parentCell ||
           actor->parentCell!=target->parentCell || !engine.strike || !engine.get) return false;
        Equipped held{};
        const auto hand=left?1u:0u;
        if(engine.get(actor,&held,hand)!=&held || !held.object || held.object->GetFormID()!=form) return false;
        return key.submit({actor->GetFormID(),form,hand,held.instance.get()},target->GetFormID(),
            [&](auto slot){
                RigidStrike request{actor,target,held,slot,factor,point};
                struct Restore { const RigidStrike* previous; ~Restore(){rigid=previous;} } restore{rigid};
                rigid=&request;
                engine.strike(actor,target,slot,nullptr);
            });
    }
};
}
