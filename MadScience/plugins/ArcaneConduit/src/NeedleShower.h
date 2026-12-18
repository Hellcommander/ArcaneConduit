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

namespace ARC::NeedleShower
{
	// Spectral Needle Shower — channeled volley of thin spectral ice that
	// phases into a cold gas and reforms into solid needles. Host of Chains
	// dual-path: root tap Fire()s (hold-to-channel); dual-cast Hang()s this
	// SPEL on any live delivery and TryProc Fire()s a burst at impact; grid
	// OnImpact / OnBreak / OnTimer still Fire it as a hanging primary.
	//
	// Flavors on one SPEL (sCastMode / hints): shower (default volley) /
	// field (lingering gas node that reforms needles toward prey) / seed
	// (planted gas that bursts needles on expire). Extra emitters fatten
	// rate, reach, and chill (sqrt), not independent showers.
	//
	// Not Spiral of Cold / Spiral of Needles (frost helix), not Frostwall,
	// not Frostshard, not Rimeshard / Shard Cluster (engine CastSpell),
	// not Void Needle, not Dragon Breath. Meshless — spiral_* / shardball_*
	// clips, OverlayBurst. No needle_* bank, no unique HAZD.
	// TES wall-pass is never MissileProjectile::UpdateImpl; needles are
	// plugin point-masses (Travel::Step).

	void Init();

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
