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

namespace ARC::MagneticTwister
{
	// Magnetic Twister — compact rotating magnetic vortex. Host of Chains
	// dual-path: root tap Fire()s now; dual-cast Hang()s this SPEL on the live
	// delivery and TryProc Fire()s at that shot's impact; grid OnImpact /
	// OnBreak / OnTimer still Fire it as a hanging primary.
	//
	// Dual zones: Core (strong pull + torque, can rip soak) and Envelope
	// (eddy tag + slow). Metallic / conductive targets take the full field;
	// others get a kinetic gust unless compiled universal. Magnetized tags
	// raise later pull. Harvest converts a slice of shear into Essence at
	// an instability cost. Flavors on one SPEL (sCastMode / hints): field
	// (anchored) / sweep (dust-devil spiral, default) / orbit.
	//
	// Not Mini Twister (wind-column trigger), not Shadow Vortex (void well),
	// not Gravity Matrix, not Spiral of Cold, not Host of Chains. Meshless —
	// OverlayBurst + field_* clips. No magnetictwister_* bank, no unique HAZD.
	// Extra emitters fatten radius, pull, and torque (sqrt), not count.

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
