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

namespace ARC::Storm
{
	// Localized weather trigger. Socket on OnImpact / OnBreak / OnTimer;
	// a root tap no-ops. Dual-cast hangs on any live delivery
	// (IsTriggerSpell / HangsAsPayload). Opens a pulsing storm at the hanging
	// branch origin: elemental lashes, slow, light wind. Extra emitters
	// fatten radius and StrikeCount (sqrt), not storm count.
	//
	// Not Mini Twister (wind-column trigger), not Magnetic Twister (magnetic
	// delivery), not Gravity Matrix (payload overlay), not Field Well, not
	// Shadow Vortex, not Groundburst (terrain-dump payload). Meshless —
	// OverlayBurst + field_* / lightning_arc. No storm_* bank, no unique HAZD.

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr,
		std::string_view                   a_hint = {},
		const RE::NiPoint3*                a_origin = nullptr);

	[[nodiscard]] bool LastImpact(RE::NiPoint3& a_out);

	void Init();
	void Update(float a_seconds);

	[[nodiscard]] bool SpellHasStorm(RE::SpellItem* a_spell);

	[[nodiscard]] float ExtraInstability();
	[[nodiscard]] float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells);

	[[nodiscard]] std::size_t Count();
	[[nodiscard]] bool Encloses(const RE::NiPoint3& a_pos);
	[[nodiscard]] float ProjectileSlow(const RE::NiPoint3& a_pos);

	[[nodiscard]] float TotalPotential();
	float               DrainPotential(float a_fraction);

	void Collapse();
	void Clear();
}
