#pragma once
#include "KnifeCarrier.h"
#include "RE/A/Actor.h"
#include "RE/B/BGSInventoryItem.h"
#include "RE/T/TESObjectWEAP.h"
#include <algorithm>
#include <cctype>
#include <string>

namespace ARC::KnifeCarrier {
    // RemoveItem selects by base form. Only allow a single plain stack
    // with a spare, so it cannot select another instance or a named blade.
    inline RE::TESObjectWEAP* Spare(RE::Actor* actor,int choice) {
        RE::TESObjectWEAP* spare=nullptr;
        if (!actor || choice<=1 || actor->GetFormID()!=0x14) return nullptr;
        actor->ForEachInventoryItem([&](const RE::BGSInventoryItem& item) {
            using F=RE::BGSInventoryItem::Flag;
            auto* weapon=item.object ? item.object->As<RE::TESObjectWEAP>() : nullptr;
            if (!spare && weapon && weapon->model.c_str() && !item.instanceData &&
                !item.IsEquipped() && !item.flags.any(F::kTemporary) &&
                !item.flags.any(F::kInvShouldEquip) && !item.flags.any(F::kEquipStateLocked) &&
                item.stacks.size()==1 && !item.stacks[0].extra && item.stacks[0].count>=2 &&
                ModelIndex(weapon->model.c_str())==choice) spare=weapon;
            return RE::BSContainer::ForEachResult::kContinue;
        });
        return spare;
    }
    inline Inventory Carried(RE::Actor* actor) {
        Inventory owned;
        if (actor) actor->ForEachInventoryItem([&](const RE::BGSInventoryItem& item) {
            auto* weapon=item.object ? item.object->As<RE::TESObjectWEAP>() : nullptr;
            if (weapon && weapon->model.c_str() && std::ranges::any_of(item.stacks,[](const auto& st){return st.count>0;})) {
                owned.Add(ModelIndex(weapon->model.c_str()));
            }
            return RE::BSContainer::ForEachResult::kContinue;
        });
        return owned;
    }
}
