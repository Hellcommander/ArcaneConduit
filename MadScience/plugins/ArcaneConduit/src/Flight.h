#pragma once

#include "RE/N/NiPoint.h"
#include "RE/T/TESForm.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::Flight
{
	struct ImpactTicket
	{
		std::uint64_t id{};
		float lifetime{};
	};
	// Guided and reactive rounds: motion *forces* and contact *flags* on one
	// point-mass, not exclusive preset paths. Dual-cast hangs a second Flight
	// keyword so homing, spiral, spirally, and orbit stack the way Echoes of
	// Mystralia stacks modifiers on the shot above them.
	//
	// Six keywords plus spirally share one integrator (shatter is bounce+cluster
	// together, not a seventh keyword). Every round is a point mass the plugin
	// flies, and every one of them prices its hit the same way the chain and
	// the flail do:
	//
	//   E      = 1/2 * m * v^2
	//   damage = E * fEnergyToDamage
	//
	// That single line is why speed matters so much here. Energy goes as the
	// square of velocity, so a round that arrives twice as fast hits four times
	// as hard with no damage table involved -- and drag bleeding v over a long
	// flight is a real cost rather than a balance fudge.
	//
	// Motion (charged steering / rotation; leftover arcane scales the force):
	//   Arc_Behavior_Spiral   spin around the current heading
	//   Arc_Behavior_Homing   steer toward a target at a limited turn rate
	//   Arc_Behavior_Orbit    centripetal spring toward the caster
	//   Arc_Behavior_Spirally programmable spin (tighten / unwind / orbital /
	//                         guided). Stacks with the three above.
	//
	// Payload tag (not a seventh keyword): Arc_Behavior_Twining hangs a
	// linked pair around the shared centerline. Extra emitters fatten the
	// braid; they do not mint a third strand.
	//
	// Contact (independent flags; shatter is bounce+cluster):
	//   Arc_Behavior_Pierce   passes through a body and keeps going, paying
	//                         energy for each one. It weakens as it penetrates,
	//                         which is what stops it being a free line-clear.
	//   Arc_Behavior_Bounce   ricochets to the next hostile, keeping the
	//                         restitution fraction of its speed. Since energy
	//                         is v-squared, one bounce at 0.8 speed lands at
	//                         64% -- the decay is steep and self-limiting.
	//                         Simulated Flight hops still come off *bodies*.
	//                         The gun PMIS bouncing off world geometry is
	//                         Ricochet.cpp: it takes the grenade bounce path
	//                         (IsGrenadeProjectile + ImpactResult::kBounce).
	//   Arc_Behavior_Cluster  fractures into children that *divide* the parent's
	//                         remaining energy. Splitting is a trade, not a
	//                         multiplier: four fragments each carry a quarter.
	//
	//   Bounce + Cluster together is Shatter (Crystalline Shardball): the
	//   sphere hops while Construct durability (coherence) holds, then
	//   fractures. The shatter contact does *not* also bank a full Strike â€”
	//   remaining 1/2mv^2 is divided among authored fragments. Penetration
	//   on the impact body is C_pen * fragment count, capped. No Havok
	//   fragment actors; debris is FLP glass + plugin pierce children.
	//
	// The energy split on a cluster is the one design rule worth stating
	// outright, because it is what keeps the whole family honest. Nothing here
	// creates energy. A round can only spend, divide, or lose what it was fired
	// with, so no combination of splits and bounces turns one cast into more
	// total damage than the cast paid for.
	//
	// One honest limit on the *simulated* Flight round: those hops come off
	// bodies, not walls. The live gun projectile is different -- Ricochet.cpp
	// sends it through the same ProcessImpacts path grenades already use, so
	// world geometry bounces off the Havok contact normal the engine filled.

	// Launches a_projectiles rounds. Every round carries the configured energy,
	// so the count scales damage linearly, the same way extra fuel does on a
	// bloom.
	//
	// a_payloads are the rest of the branch, applied to whatever each round
	// touches. That is how an element means something here, and how a dual-cast
	// mutation rides along.
	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr,
		ImpactTicket* ticket = nullptr);

	// Hydra Fork heads: reduced-strength clones from an impact point.
	// a_parentGeneration is the head that just hit (1 = first live shot).
	bool ForkHeads(
		RE::Actor*                       a_caster,
		RE::SpellItem*                   a_spell,
		const std::vector<RE::TESFormID>& a_payloads,
		const RE::NiPoint3&              a_pos,
		const RE::NiPoint3&              a_dir,
		float                            a_arcane,
		float                            a_potential,
		float                            a_durability,
		std::uint32_t                   a_material,
		float                            a_mass,
		float                            a_speed,
		float                            a_radius,
		float                            a_remaining,
		std::uint32_t                   a_parentGeneration,
		bool                             a_seeking = false);

	// ClusterBomb subs: divide parent PE/AR/durability (energy-conserving).
	// Distinct from Shape::kCluster Fracture and from Hydra ForkHeads.
	bool SplitClusterBomb(
		RE::Actor*                        a_caster,
		RE::SpellItem*                    a_spell,
		const std::vector<RE::TESFormID>& a_payloads,
		const RE::NiPoint3&               a_pos,
		const RE::NiPoint3&               a_dir,
		float                             a_arcane,
		float                             a_potential,
		float                             a_durability,
		std::uint32_t                    a_material,
		float                             a_mass,
		float                             a_speed,
		float                             a_radius,
		float                             a_remaining,
		std::uint32_t                    a_parentGeneration,
		bool                              a_seeking = false);

	// Forking children: divide parent budget mid-flight or on trigger.
	// Distinct from Hydra (pays extra) and ClusterBomb (impact rupture).
	bool SplitForking(
		RE::Actor*                        a_caster,
		RE::SpellItem*                    a_spell,
		const std::vector<RE::TESFormID>& a_payloads,
		const RE::NiPoint3&               a_pos,
		const RE::NiPoint3&               a_dir,
		float                             a_arcane,
		float                             a_potential,
		float                             a_durability,
		std::uint32_t                    a_material,
		float                             a_mass,
		float                             a_speed,
		float                             a_radius,
		float                             a_remaining,
		std::uint32_t                    a_parentGeneration,
		bool                              a_piercing,
		bool                              a_seeking = false);

	// Splitter children: equal 1/N cleavage at distance. Mirrored halves
	// or orthogonal lattice. Distinct from SplitForking (cone / HeadStrength).
	bool SplitSplitter(
		RE::Actor*                        a_caster,
		RE::SpellItem*                    a_spell,
		const std::vector<RE::TESFormID>& a_payloads,
		const RE::NiPoint3&               a_pos,
		const RE::NiPoint3&               a_dir,
		float                             a_arcane,
		float                             a_potential,
		float                             a_durability,
		std::uint32_t                     a_material,
		float                             a_mass,
		float                             a_speed,
		float                             a_radius,
		float                             a_remaining,
		std::uint32_t                     a_parentGeneration,
		bool                              a_piercing,
		bool                              a_seeking = false);

	// Native projectile split hooks mark the current birth queue immediately
	// before a synchronous SplitFlight call, then transfer the former glyph
	// only if it succeeded. Failed splits retain their parent rune.
	[[nodiscard]] std::size_t BirthMark();
	void InheritSplitRune(RE::TESFormID a_parent, std::size_t a_first, const RE::NiPoint3& a_pos);
	void InheritNativeHeat(std::size_t a_first, float a_temperatureC);

	// Advances every round. a_seconds must be a real elapsed interval; the
	// caller skips frames spent paused or loading.
	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	// Live stored potential on every flying round.
	[[nodiscard]] float TotalPotential();
	float               DrainPotential(float a_fraction);

	// Distance the fastest round covered this tick, then zeroes the
	// accumulator. Same contract as Bloom::ConsumeTravel, so a distance trigger
	// measures the parent's path and not the sum of every fragment.
	[[nodiscard]] float ConsumeTravel();

	// Devouring Chaos: eat plugin rounds inside a_radius. Returns absorbed
	// arcane + potential. Does not Dump leftover â€” the field keeps the budget.
	float DevourNear(const RE::NiPoint3& a_origin, float a_radius);

	// Steer remaining rounds toward a_origin (Voracious+). Impulse is u/s.
	void PullToward(
		const RE::NiPoint3& a_origin,
		float               a_radius,
		float               a_impulse,
		float               a_seconds);

	enum class NudgeKind : std::uint8_t
	{
		Attract,
		Repel,
		Spin,
		Shear,
		Drag
	};

	// Gravity Matrix: add acceleration to rounds inside a_radius. Attract
	// pulls toward a_origin; Repel inverts; Spin is tangential; Shear is
	// planar; Drag bleeds speed (Nullify). Same-caster rounds whose charge
	// gravityVolley matches a_skipVolley are left alone (multishot siblings).
	void Nudge(
		const RE::NiPoint3& a_origin,
		float               a_radius,
		float               a_accel,
		float               a_seconds,
		NudgeKind           a_kind,
		std::uint32_t       a_skipCaster = 0,
		std::uint32_t       a_skipVolley = 0);

	// Catch Projectile: snapshot + erase a plugin round inside a_radius.
	// Same-caster shots are skipped. Mass / momentum filters leave the
	// rest flying (breakthrough). Twining OnLost runs on plucked strands.
	struct CaughtRound
	{
		RE::TESFormID              caster{ 0 };
		RE::TESFormID              spell{ 0 };
		std::vector<RE::TESFormID> payloads;
		RE::NiPoint3               pos;
		RE::NiPoint3               dir;
		float                      mass{ 40.0f };
		float                      speed{ 0.0f };
		float                      radius{ 40.0f };
		float                      remaining{ 0.0f };
		float                      arcane{ 0.0f };
		float                      potential{ 0.0f };
		std::uint32_t              material{ 0 };
		float                      temperatureC{ 15.f };
		float                      liquidFraction{};
		float                      latentPerMass{};
		std::uint32_t              phaseSolid{}, phaseLiquid{};
	};

	std::size_t PluckNear(
		const RE::NiPoint3&      a_origin,
		float                    a_radius,
		float                    a_maxMass,
		float                    a_momentumLimit,
		RE::TESFormID            a_skipCaster,
		std::vector<CaughtRound>& a_out);

	// Throw a plucked round back. a_catcher becomes the new caster.
	bool Relaunch(
		const CaughtRound&  a_shot,
		RE::Actor*          a_catcher,
		const RE::NiPoint3& a_dir);

	// Loadout swap: leftover kinetic + unused essence convert to a blast.
	void Collapse();
	void Clear();
}
