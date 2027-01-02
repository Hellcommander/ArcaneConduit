#pragma once
#include "RE/N/NiPoint.h"
#include <cstdint>

namespace ARC::SpellArt
{
    // Local IDs in ArcaneConduit_SpellVisuals.esm. No gameplay data in these records.
    enum class Kind : int { Anchor = 0xFA6, Bolt, Board, Hook, Corrupt, Mutate, Rupture, VolleyShard, Cuff = 0xFF0, Bind, Gaol, VoidCollapse, Unmake, DeathCap, EternalCap, CapRing, BloomBud, HollowMask, HollowRing, Pressure, BloodWard, BloodSlime, KnifeFirst = 0x10000 };  // internal dispatch tag, never a FormID
    using Ticket = std::int32_t;
    void Register();
    void Tick(float seconds);
    void Clear();
    void Show(Ticket& ticket, Kind kind, std::uint32_t actor, RE::NiPoint3 pos,
        RE::NiPoint3 forward = {0,1,0}, RE::NiPoint3 up = {0,0,1}, float scale = 1.0f, float fill = 0.0f);
    void Hide(Ticket& ticket);
}
