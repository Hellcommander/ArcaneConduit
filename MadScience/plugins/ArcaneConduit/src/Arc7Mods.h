#pragma once
#include <array>
#include <string_view>

namespace ARC::Arc7
{
    // Reuse the heavy frame's six incompatible slots. Never resize KWDA.
    struct Swap { std::string_view frame, pistol; };
    inline constexpr Swap swaps[] = {
        {"s_40_Hand_Shotgun_Bigbang", "ma_Eon"},
        {"WeaponTypeHeavyGun", "WeaponTypePistol"},
        {"WeaponTypeDisplay_Heavy", "WeaponTypeDisplay_Pistol"},
        {"DisplayObjectTypeToolAndHeavyWeapon", "DisplayObjectTypePistol"},
        {"ReticleTypeLaser", "ReticleTypePistol"},
        {"R_BackPackHolster", "ma_CanHaveNullMuzzle"}
    };

    template<class List, class Name>
    bool Classify(List& current, List& source, Name name, bool pistol)
    {
        if (current.data() == source.data()) return false;
        auto find = [&](List& list, std::string_view key) {
            for (auto& kw : list) if (name(kw) == key) return &kw;
            return static_cast<decltype(&list[0])>(nullptr);
        };
        // Resolve the complete plan before writing any slots.
        std::array<decltype(&current[0]), std::size(swaps)> slots{}, values{};
        for (unsigned i = 0; i < std::size(swaps); ++i) {
            auto [from, to] = swaps[i];
            if (!pistol) std::swap(from, to);
            if (find(current, to)) continue;
            slots[i] = find(current, from);
            values[i] = find(source, to);
            if (!slots[i] || !values[i]) return false;
        }
        for (unsigned i = 0; i < slots.size(); ++i)
            if (slots[i]) *slots[i] = *values[i];
        return true;
    }
}
