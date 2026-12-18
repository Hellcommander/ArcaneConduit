#pragma once

#include "RE/N/NiPoint.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::ArcingBolt
{
	// Forward Arcing Bolt — directional Voltaics delivery.
	//
	// A plugin-flown filament that carries a conserved charge Q (capacitance
	// C, capacity Qcap) and projects a forward arc cone. Each tick it rolls
	// one seeded arc into the cone (P = P0 * e^(-beta r) * min(1, gamma V/Vth)),
	// hands f_arc * Q to the struck node, and keeps flying with the rest.
	// Struck nodes leave residual charge at their feet; residue decays and
	// is harvested back by any bolt that passes through it. Harvest past
	// Qcap is an overload: one radial burst, then the bolt is spent.
	//
	//   dQ/dt = G_in - I_out - eta Q        (leak eta = fLeakRate)
	//   D(dQ) = D0 (1 + alpha sqrt(dQ / Qcap))
	//
	// Not Voltspike (pierce point-mass, energy = 1/2 m v^2, hops on impact),
	// not Arcbolt (engine CastSpell), not Conductor Stream (hold cascade),
	// not Electric Charge (stored packet, one discharge). Meshless — Trail /
	// Overlay + ArcPath strikes + lightning_* clips.
	//
	// Runs on the main-thread Update like every other delivery; the cone
	// sample is a cheap ActorsNearPoint filter and arcs are capped per bolt
	// per tick and globally per frame (ArcPath budget on top of that).
	// Not persisted: bolts (<= ~6 s) and residue are dropped on load.
	//
	// Claim: Arc_Behavior_ArcingBolt and/or Editor ID Arc_Spell_ArcingBolt
	// (see [ArcingBolt] in ArcaneConduit.ini).

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	// Live charge on the player's newest bolt as Q / Qcap (0 when none).
	// For a spell-icon charge meter; >1 means it is about to overload.
	[[nodiscard]] float PlayerChargeFraction();

	// Residual charge left on surfaces. Other sparks may pull from it:
	// takes up to a_fraction of every residue within a_radius, returns Q.
	[[nodiscard]] float TotalResidue();
	float               HarvestResidue(const RE::NiPoint3& a_pos, float a_radius, float a_fraction);

	void Collapse();
	void Clear();
}
