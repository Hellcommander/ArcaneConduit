#pragma once
#include "RE/B/BGSProjectile.h"
#include "RE/P/Projectile.h"

namespace CombatShields {
// Never infer hitscan from a missing velocity or a distant melee gate.
inline bool isHitscan(RE::Projectile* shot) {
    if(!shot || !shot->Is(RE::FormType::kPMIS)) return false;
    auto base=shot->GetBaseObject();
    auto* record=base ? base->As<RE::BGSProjectile>() : nullptr;
    return record && record->data.flags.any(RE::BGSProjectileData::BGSProjectileFlags::kHitScan);
}
}
