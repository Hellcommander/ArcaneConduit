#pragma once
#include "KnifeCarrier.h"
#include "RE/A/Actor.h"
#include "RE/B/BGSInventoryItem.h"
#include "RE/T/TESObjectWEAP.h"
#include <algorithm>
#include <cctype>
#include <string>

namespace ARC::KnifeCarrier {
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
