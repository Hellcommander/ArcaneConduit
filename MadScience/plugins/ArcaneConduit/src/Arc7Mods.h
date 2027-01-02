#pragma once
#include <array>
#include <string_view>

namespace ARC::Arc7
{
    constexpr bool Unlocked(unsigned completed, unsigned project, unsigned rank, unsigned required,
                            bool gated, float value, unsigned equal)
    {
        return (!project || (completed & project)) && rank >= required &&
            (!gated || (equal ? value == static_cast<float>(equal) : value > 0.0f));
    }

    // ARC7.esm supplies the chamber-specific model, firing data, pistol
    // grip and attachment list. Repair only missing points on the instance.
    template<class List, class Keyword>
    bool BindSockets(List& current, const List& authored, Keyword fuse, Keyword projectile)
    {
        if (!fuse || authored.empty()) return false;
        // Preflight the complete list before changing anything. Never grow a
        // shared attachment array even if just one optional point is missing.
        for (auto* point : authored) if (!point) return false;
        if (current.data() == authored.data()) {
            if (!current.HasKeyword(fuse)) return false;
            for (auto* point : authored) if (!current.HasKeyword(point)) return false;
            return true;
        }
        const auto add = [&](Keyword point) {
            if (!point || current.HasKeyword(point)) return true;
            if (current.data() == authored.data()) return false;
            (void)current.AddKeyword(point);
            return current.HasKeyword(point);
        };
        for (auto* point : authored)
            if (!add(point)) return false;
        if (!add(fuse)) return false;
        // Projectiles Unbound is optional. Inability to append its socket
        // must not invalidate a complete native chamber.
        if (projectile) (void)add(projectile);
        return true;
    }
}
