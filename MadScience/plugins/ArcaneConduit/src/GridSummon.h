#pragma once
#include "SummonActors.h"
#include "VmBridge.h"
#include "RE/T/TESNPC.h"
#include "Util/FormLookup.h"

// Lifetime is owned by the cast, never by a temporary vector copy.
// arc_summonactor binds a disabled reference, follows orders and deletes it
// when the ticket closes. Never delete by a cached FormID after load.
namespace ARC {
struct GridSummon {
    std::int32_t ticket{};
    float wait{2.5f};
    bool bound{};
    void Open(RE::Actor* owner,const char* editor,RE::NiPoint3 pos,float scale,float duration) {
        auto* base=SFCF::Forms::ByEditorID(editor);
        if (!base || !base->As<RE::TESNPC>() || ticket || duration<=0) return;
        ticket=SummonActors::live.Open();
        pos.z+=.12f;
        if (ticket && !VmBridge::SpawnSummon(owner,base->GetFormID(),ticket,pos,scale,duration)) {
            Close();
            ticket=0;
        }
    }
    void Close() const { if (ticket) SummonActors::live.Close(ticket); }
    void Target(RE::Actor* v) const {
        if (ticket) SummonActors::live.Target(ticket,v ? v->GetFormID() : 0);
    }
    // Failed dispatch retains the original construct. After a successful bind
    // death, deletion or a cell change ends it permanently.
    bool Update(RE::Actor* owner,RE::NiPoint3& pos,float dt,bool anchored=false) {
        if (!ticket) return true;
        const auto id=SummonActors::live.Actor(ticket);
        if (!id && !bound) {
            if ((wait-=dt)<=0) { Close(); ticket=0; }
            return true;
        }
        auto* actor=id ? RE::TESForm::LookupByID<RE::Actor>(id) : nullptr;
        if (!actor || actor->IsDead() || actor->parentCell!=owner->parentCell) {
            if (!bound && (wait-=dt)>0) return true;
            return false;
        }
        bound=true;
        if (!anchored) pos=actor->GetPosition();
        return true;
    }
};
}
