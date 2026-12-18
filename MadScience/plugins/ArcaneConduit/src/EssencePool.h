#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ARC::Essence::Pool
{
    // A reserve is a character property. Gear effects come in through a bounded
    // character bonus, never as weapon reserves or a count of inventory items.
    inline float GearBonus(float value, float maximum)
    {
        return std::isfinite(value) ? std::clamp(value, 0.f, maximum) : 0.f;
    }

    inline constexpr float kGearCapacityMax = 100.f;
    inline constexpr float kGearRegenMax = 1.f;   // up to +100%
    inline constexpr float kGearDelayMax = 0.5f;  // up to -50%

    inline constexpr float kGearCostReductionMax = 0.5f; // up to -50% per character

    inline float SpellCost(float nominal, float gear)
    {
        return nominal * (1.f - GearBonus(gear, kGearCostReductionMax));
    }

    inline float GearRegen(float intrinsic, float gear)
    {
        return (std::isfinite(intrinsic) ? std::clamp(intrinsic, 0.f, 10.f) : 1.f) *
            (1.f + GearBonus(gear, kGearRegenMax));
    }

    inline float Ceiling(float base, float perRank, std::uint32_t characterRank,
                         float characterBonus, bool mana)
    {
        const float result = base + characterBonus + (mana ?
            perRank * static_cast<float>(std::max(1u, characterRank) - 1u) : 0.0f);
        return std::isfinite(result) ? std::max(0.0f, result) : 0.0f;
    }

    inline float Bound(float value, float ceiling)
    {
        return std::isfinite(value) && std::isfinite(ceiling) ?
            std::clamp(value, 0.0f, std::max(0.0f, ceiling)) : 0.0f;
    }

    inline bool TryDebit(float current, float amount, float& remaining)
    {
        if (!std::isfinite(current) || !std::isfinite(amount) || amount < 0.0f ||
            current < amount) return false;
        remaining = current - amount;
        return true;
    }
}
