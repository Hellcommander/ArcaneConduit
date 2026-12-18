#pragma once

#include "Config.h"

#include "RE/B/BSCoreTypes.h"

#include <cstdint>

namespace RE
{
	class Projectile;
}

namespace ARC::Ricochet
{
	// Engine-projectile bounce. Grenades already take this path: ProcessImpacts
	// treats IsGrenadeProjectile() as ImpactResult::kBounce and reflects off the
	// Havok contact normal the engine put on ImpactData. Ricochet rounds are
	// missiles, so they would otherwise destroy on first contact. While a
	// bounce remains, this module:
	//
	//   1. answers IsGrenadeProjectile as true (the grenade bounce gate)
	//   2. stamps resultOverride = kBounce on pending impacts
	//   3. runs *base* Projectile::ProcessImpacts instead of the missile
	//      override, so the engine reflects with the contact normal it has
	//
	// No Havok NP wrap, no ProcessLists scan, no PROJ-record rewrite. Bounce
	// count and restitution live on the instance sidecar; restitution is
	// clamped to 1 so a chain cannot manufacture energy.
	//
	// Armed when the live compile's branch carries Arc_Behavior_Bounce, or
	// when a [ShotPatch] sets ricochet / bounceAdd. Simulated Flight actor-hops
	// stay in Flight.cpp -- this is the gun PMIS bouncing off world geometry.

	// Remaining-bounce sidecar for this instance. Called from LiveProjectile
	// when a shot is claimed. Empty / no bounce fields drops any previous entry.
	void Register(RE::TESFormID a_id, const ShotPatchDef& a_patch);

	// True while this missile should take the grenade bounce path.
	[[nodiscard]] bool ShouldBounce(RE::Projectile* a_proj);

	// Stamps kBounce on unprocessed impacts. True when at least one was stamped,
	// which is the signal to run base ProcessImpacts instead of the missile
	// override.
	bool Prepare(RE::Projectile* a_proj);

	// One bounce consumed. speedMult scales by restitution; instance damage
	// scales by restitution-squared, matching E ~ v^2. Optional knockBounce
	// shoves the collidee actor.
	void After(RE::Projectile* a_proj);

	void Forget(RE::TESFormID a_id);
	void Clear();
}
