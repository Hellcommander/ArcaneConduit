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

namespace ARC::ShadowVortex
{
	// Rotating shadow singularity. Host of Chains dual-path: root tap Fire()s
	// now; dual-cast Hang()s this SPEL on the live delivery and TryProc Fire()s
	// at that shot's impact; grid OnImpact / OnBreak / OnTimer still Fire it as
	// a hanging primary. Not Mini Twister (wind column), not Gravity Matrix
	// (payload overlay), not Dim Rift (teleport hole), not Devouring Chaos
	// (shot becomes a consumption field), not Cloak (caster shroud).
	//
	// Sphere: inward pull, void shear DPS, sneak AV while inside, Overheat
	// amp when the player is inside. Grows while it lives. Anchor flavors on
	// one SPEL: field / orb / orbit. Meshless — OverlayBurst + field_* /
	// rift_collapse. No shadow_* bank, no unique HAZD.

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr,
		std::string_view                   a_hint = {},
		const RE::NiPoint3*                a_origin = nullptr);

	void Hang(
		RE::Actor*                         a_caster,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		std::string_view                   a_hint = {});

	void TryProc(const RE::NiPoint3& a_pos, std::string_view a_hint = {});

	[[nodiscard]] bool LastImpact(RE::NiPoint3& a_out);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	[[nodiscard]] bool Encloses(const RE::NiPoint3& a_pos);

	[[nodiscard]] float TotalPotential();
	float               DrainPotential(float a_fraction);

	[[nodiscard]] float ExtraInstability();
	[[nodiscard]] float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells);

	void Collapse();
	void Clear();
}
