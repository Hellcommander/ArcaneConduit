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

namespace ARC::Horror
{
	// Abyssal horror deliveries. Eleven emitter modes, one module.
	//
	// None of this wraps Havok NP. Tentacles are point-mass tips on a length
	// constraint, maws are wells that also bite, eyes are homing orbs that
	// fire a short beam, and a break still means leftover essence plus stored
	// tension dumped through Construct. The engine already does DEST bodies
	// and the plugin already does yanks; this family is those two composed
	// into shapes that read as horror rather than as tools. Vines are the
	// same point-mass nodes on the ground, not Havok ropes or DEST segments.
	//
	//   Arc_Behavior_Tendril   writhing seeking arms that latch and squeeze
	//   Arc_Behavior_Maw       a mouth on the ground that pulls, bites, implodes
	//   Arc_Behavior_Eye       a floating watcher that beams
	//   Arc_Behavior_Mass      a crawling blob that restrains as it moves
	//   Arc_Behavior_Weave     blood threads between the nearest hostiles
	//   Arc_Behavior_Wraith    a flickering construct that hops in and out
	//   Arc_Behavior_Seed      a bolt that lands and grows a maw plus arms
	//   Arc_Behavior_Flesh     a single thick chain-tentacle that bites
	//   Arc_Behavior_Rift      a standing wound that births short-lived arms
	//   Arc_Behavior_Parasite  a burst of latching drones that drain
	//   Arc_Behavior_Flytrap   ground vine trail plus a charging maw that snaps shut
	//
	// Hydra on expire/starve: satellite copies at HeadStrength (pending).
	// Children skip a second PlaceHazard / Construct::SpawnAt.

	struct Impact
	{
		RE::NiPoint3 point;
		RE::NiPoint3 velocity;
	};

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr,
		const Impact* impact = nullptr);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	[[nodiscard]] float ConsumeTravel();

	// Loadout swap: remaining abyssal energy converts to a blast.
	void Collapse();
	void Clear();
}
