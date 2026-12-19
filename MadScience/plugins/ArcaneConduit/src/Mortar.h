#pragma once

#include "RE/N/NiPoint.h"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::Mortar
{
	// Grenade-arc delivery. Arc_Behavior_Mortar. Own Fire() in Spells.cpp,
	// not a Hydro mode and not LobbingGrenade (that tag rides an existing shot).
	//
	// Mouse look picks the landing. The gun lobs a plugin-flown seed on a high
	// ballistic so the blast arrives from above. Apex rises with distance and
	// with occupancy / actor / WaveField samples along the parabola. A ceiling
	// that cannot be cleared falls back to a reduced forward dump.
	//
	// Waterfall, Icefall, meteor volleys, and any dual-cast overhead AOE socket
	// this as the shape. Hydro hung on it dumps a vertical column at the
	// overhead point; other payloads Fire from that same origin.

	void Init();

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr,
		std::string_view                   a_hint = {},
		const RE::NiPoint3*                a_origin = nullptr);

	[[nodiscard]] bool LastImpact(RE::NiPoint3& a_out);

	void Update(float a_seconds);
	void Clear();

	[[nodiscard]] std::size_t Count();
	[[nodiscard]] bool UsesSpell(std::uint32_t id);
}
