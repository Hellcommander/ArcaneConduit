#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::Wave
{
	// Geometry with a clock rather than a projectile: a held line, a force
	// along that line, or an expanding front. They share one module the same
	// way a field and a well do.
	//
	//   Arc_Behavior_Beam   a line from the muzzle. On the player it is a
	//                       held current: it lives while the trigger is down
	//                       (and for a short tap floor), re-aims every tick,
	//                       and dies when you let go. It delivers *power* --
	//                       energy per second -- rather than a single hit.
	//                       NPCs and bHoldToChannel=0 still use a duration.
	//
	//   Arc_Behavior_Pull   the same line, yanking bodies toward the muzzle.
	//   Arc_Behavior_Push   the same line, shoving bodies along the aim.
	//                       Force runs every frame (like a well). Damage is
	//                       whatever Kinetics prices from the collisions,
	//                       unless the SPEL also carries Beam.
	//
	//   Arc_Behavior_Pulse  a shell that expands from where it was cast and
	//                       hits each body once, as it passes through them.
	//
	// The pulse is the more interesting of the two physically. Its energy is
	// spread over the surface of the shell, and a sphere's area goes as the
	// square of its radius, so the damage it can deliver falls as 1/r^2:
	//
	//   damage(r) = E * fEnergyToDamage * (r0 / r)^2
	//
	// That is an inverse-square law rather than a tuned falloff curve, and it
	// gives the pulse a character no other delivery here has -- devastating in
	// a corridor at point blank, almost nothing by the time it has crossed a
	// room. Nothing caps it artificially; the geometry does.
	//
	// Pull and push are the beam-gun force field: BGSProjectileData::force
	// applied along a sampled ray, via Motion, without writing projectile
	// DATA per shot and without wrapping BeamProjectile.
	//
	// A beam ticks on an interval instead of every frame, and that is a
	// deliberate constraint rather than a performance shortcut. Its damage is a
	// rate and can be integrated over any step, but its *payload* cannot: the
	// mutation element is a SPEL, and casting a spell sixty times a second
	// would flood the VM. So the interval is the cadence at which the element
	// lands, and the damage between ticks is accumulated and paid in one go.
	//
	// Both are honest about one limit. Neither can be stopped by geometry,
	// because nothing in the engine's raycast surface is exposed to this
	// plugin. A beam reaches its full length through a wall and a pulse passes
	// through the floor. Rather than fake occlusion badly, both are given short
	// ranges by default so the situations where it shows are rare.

	void Init();

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	// Loadout swap: unspent beam/pulse energy converts to a blast.
	void Collapse();
	void Clear();
}
