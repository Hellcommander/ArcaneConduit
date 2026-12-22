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

namespace ARC::Repair
{
	// High-cost Vitalics delivery: a repair sphere that converts arcane into
	// heal / structure charge. Overflow is not wasted. It becomes a corruption
	// DOT at 2× the overflow, after a buildup threshold.
	//
	//   Arc_Behavior_Repair            sanctuary field (default)
	//   + Arc_Behavior_Beam            single-target mend bolt along aim
	//   + Arc_Behavior_Homing/Drone    seeker that follows the most wounded ally
	//   extra emitters                 extra field seeds (cluster / seeder)
	//
	// Allies default to safe heal (clamp to missing HP). Hostiles can be
	// overhealed on purpose: repeated overflow fills CorruptionPool until
	// fActivationThreshold, then a linear / pulsed / ramp DOT spends 2× overflow.
	// Risky ally mode is an INI toggle, not a combat hotkey.

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr,
		const RE::NiPoint3* impact = nullptr);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	[[nodiscard]] float TotalPotential();
	float               DrainPotential(float a_fraction);

	void Collapse();
	void Clear();

	// Removes up to a_units of corruption (building pool first, then the
	// undelivered DOT) from a_target. Returns what was removed. A safe heal on
	// a corrupted ally calls this with the charge it could not use (cure).
	float Purge(RE::Actor* a_target, float a_units);

	// Stabiliser (for a brewed tonic or a spell): for a_seconds no new
	// corruption takes on a_target and its building pool decays
	// [Repair] fStabilizeDecay times faster. Contagion skips it too.
	void Stabilize(RE::Actor* a_target, float a_seconds);

	// Current severity (undelivered + building) and stage 0-3, for a HUD.
	[[nodiscard]] float CorruptionOf(RE::Actor* a_target, int* a_stage = nullptr);
}
