#pragma once

#include "FieldDelivery.h"
#include "Construct.h"
#include "Config.h"
#include "SpellCraft.h"
#include "RE/N/NiPoint.h"
#include <algorithm>

namespace ARC::FieldDelivery
{
    // Valid only while dispatching a collision. Persistent fields own copies.
    struct Impact
    {
        RE::NiPoint3 point;
        const SpellCraft::Traits& traits;
        std::uint32_t material;
    };

    // Delayed impacts must not inherit the latest cast's charge or modifiers.
    inline Construct::Charge Charge(float cost, float mass, std::uint32_t material)
    {
        const auto& cfg = Config::Get();
        Construct::Charge out{};
        out.durability = out.maxDurability = (std::max)(1.f,
            cost * cfg.ConstructDurabilityPerEssence() + mass * cfg.ConstructDurabilityPerMass());
        out.arcane = cost;
        out.material = material;
        return out;
    }
}
