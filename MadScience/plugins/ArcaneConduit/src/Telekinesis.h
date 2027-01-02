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

namespace ARC::SpellCraft { struct DeliveryTuning; }

namespace ARC::Telekinesis
{
	// Physics-controller deliveries. Eight emitter modes, one module.
	//
	// Not a projectile and not a beam: a field that grabs living bodies and
	// moves them. Havok NP grab/constraint internals are not in the Address
	// Library, so the hold is the same as everything else in this plugin --
	// a point mass, a yank toward a hold point, DEST durability, leftover
	// essence converted on collapse. Debris that is not an actor cannot be
	// carried without those impulse entry points; actors are the rigidbodies
	// the plugin can actually move.
	//
	//   Arc_Behavior_Lift      hover in front of the caster; sights push out
	//   Arc_Behavior_Crush     yank together until the field dumps inward
	//   Arc_Behavior_Throw     hold, then launch along aim on collapse
	//   Arc_Behavior_Slam      force downward; collapse is the impact
	//   Arc_Behavior_Gyre      orbit the caster (not Flight's Arc_Behavior_Orbit)
	//   Arc_Behavior_Plate     hold a plate of bodies in front as a shield
	//   Arc_Behavior_Scatter   grab many, dump them outward on collapse
	//   Arc_Behavior_Restrain  pin in place and drink tension
	//
	// Essence burns per second while anything is held. Potential is stored
	// from mass, height and yank energy. A loadout swap dumps the leftover
	// as a telekinetic shockwave, same as every other construct.

	// Projectile fields keep a fixed world anchor and the incoming heading.
	struct Impact
	{
		RE::NiPoint3 point;
		RE::NiPoint3 velocity;
		RE::Actor* victim;
		const SpellCraft::DeliveryTuning* tuning{};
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

	[[nodiscard]] float PeakMass();

	[[nodiscard]] float PeakPotential();

	// Sum of stored field energy across every live grasp.
	[[nodiscard]] float TotalPotential();
	float               DrainPotential(float a_fraction);

	void Collapse();
	void Clear();
}
