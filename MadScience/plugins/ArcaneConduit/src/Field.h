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

namespace ARC::Field
{
	// A zone that persists somewhere in the world and does something to whoever
	// stands in it. Two behaviours share this module:
	//
	//   Arc_Behavior_Field  a static hazard -- a cryo storm, a nanite cloud, a
	//                       burning fence line. Applies its payload on a tick.
	//   Arc_Behavior_Well   the same, plus it drags bodies toward its core.
	//
	// This is the missing primitive behind most "field", "storm", "zone" and
	// "aura" spell ideas, which is why it is worth its own module rather than
	// being folded into the bloom. A bloom is an event: it happens once and is
	// over. A field is a place: it occupies ground and denies it, and the
	// interesting decisions are about where you put it rather than what you hit.
	//
	// No records are needed for any of it. A zone is a position, a radius and a
	// clock held in this plugin, ticking payload spells onto whatever is inside
	// -- so a new field spell is a catalog entry, not a hazard record, an
	// activator and a placed reference.
	//
	// --- on the well's pull ---
	//
	// Pull is a point yank through Vortex::ApplyForces (additive Motion::Push,
	// linear falloff). Victims still collide with each other; Kinetics prices
	// those impacts. A well does no damage of its own. Gyre / spawned
	// cylinders with spin, ramp, and projectile capture live in ARC::Vortex.

	// Places a zone. For a well the aim point is where the pull will centre, so
	// it is thrown at the combat target rather than dropped at the caster's feet.
	//
	// a_projectiles widens the zone and stiffens the pull -- more emitters means
	// a bigger, deeper sink rather than two separate ones.
	//
	// a_payloads are the spells ticked onto everything inside, which is how a
	// dual-cast mutation reaches a field: fusing a cryo loadout into a well
	// gives you a sink that freezes what it gathers.
	//
	// Hydra on expire: Radial satellite wells at HeadStrength duration/radius
	// (pending, iterator-safe). Children do not PlaceHazard / SpawnAt again.
	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr);

	// Same as Fire, but the zone is centred on a_point instead of the combat
	// target. Used by saw entropy bloom and anything else that needs a field
	// where a body already is.
	bool AtPoint(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		const RE::NiPoint3&                a_point,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr,
		float                              a_duration = -1.0f);

	// Ages every zone, ticks payloads, and applies the pull. Needs a real clock
	// rather than the Papyrus timer, since the pull is a per-frame impulse.
	void Update(float a_seconds);

	bool Compress(RE::Actor* a_caster, RE::SpellItem* a_spell, const RE::NiPoint3& a_point);

	[[nodiscard]] std::size_t Count();

	// Devouring Chaos (Monstrous+): eat zones inside a_radius. Returns
	// absorbed leftover arcane. Does not Dump — the vortex keeps the budget.
	float DevourNear(const RE::NiPoint3& a_origin, float a_radius);

	// Gravity Matrix Shear: shift zone centres. Nullify skips ticks via
	// GravityMatrix::Nullifying rather than eating zones.
	void NudgeZones(
		const RE::NiPoint3& a_origin,
		float               a_radius,
		const RE::NiPoint3& a_delta);

	// Drops every zone. For a load: a field left standing in a cell the player
	// is no longer in is a leak, not a spell. Loadout swap uses Collapse(),
	// which dumps leftover DEST essence first (CollapseWorld) then Clear().
	void Collapse();
	void Clear();
}
