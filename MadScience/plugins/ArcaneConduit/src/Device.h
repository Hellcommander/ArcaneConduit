#pragma once

#include "RE/N/NiPoint.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
	class TESObjectREFR;
}

namespace ARC::SpellCraft { struct Traits; }

namespace ARC::Device
{
	// Placeable and loitering deliveries. Three behaviours, one module:
	//
	//   Arc_Behavior_Mine    armed charge on the ground. Proximity or the
	//                        timer dumps the stored warhead. Guns chew the
	//                        DEST body; leftover essence converts on break.
	//   Arc_Behavior_Turret  a hardpoint that ticks its payload at the
	//                        nearest hostile. Ship Hardpoints assemble, then
	//                        persist on hull + living degen until Recall.
	//   Arc_Behavior_Drone   a point-mass seeker. No Havok wrap: it homes
	//                        like a Flight round and detonates on contact
	//                        or when the clock runs out.
	//   Ship Companion       loitering ally (SpawnAlly). Follows the caster,
	//                        arms, then volleys. Not an NPC. Cap uMaxAllies.
	//   Ship Brood          orbiting Device drones (SpawnBrood). Assemble
	//                        (arm delay), then persist until hull or Recall.
	//                        Extra hexes are extra drones (cap uMaxDrones).
	//                        Not handheld kamikaze seekers.
	//
	// Extra emitters thicken one handheld device (more warhead, wider
	// fuse / range) rather than stacking copies, except the drone which
	// fans extra seekers and splits essence. Ship Hex Mines, Companions,
	// Hardpoints, and Brood spawn extra copies (cap uMaxMines / uMaxAllies /
	// uMaxTurrets / uMaxDrones). Demolition (TacticalBeacon) is one sphere
	// that consumes remaining constructs as charges. Dual-cast payloads ride
	// the detonation, turret tick, ally volley, or brood volley. Ally and brood
	// and demolition ride tracked HAZD shells (fx_ally / fx_brood / fx_sphere).
	// Overlay along heading is the fallback when that form is missing.
	// Mines and hardpoints ride Arc_Hazd_Mine / Arc_Hazd_Turret the same way.
	// Companion / brood / hardpoint volleys fire Arc_Hazd_LivingBolt
	// (proj_living_bolt) as a tracked dart. Overlay spray is the fallback.
	//
	// Recall Automate (virtual Rare) hangs on this family: a 4s intercept
	// drone with a tangible shell that swallows hostile engine PROJs, then
	// dumps the stored warhead on timer, shell break, or loadout swap.

	// The delivery missile has already landed. Never retain its spell as a payload.
	bool ImpactAt(RE::Actor* caster, const SpellCraft::Traits& traits,
		const RE::NiPoint3& point, const RE::NiPoint3& velocity);

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr,
		bool                               a_recall = false);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	// Live warhead + construct potential on every mine, turret, and drone.
	[[nodiscard]] float TotalPotential();
	float               DrainPotential(float a_fraction);

	// Distance drones covered this tick, then zeroes the accumulator.
	[[nodiscard]] float ConsumeTravel();

	enum class MineFlag : std::uint32_t
	{
		None = 0,
		Fractured = 1u << 0,
		Parasitic = 1u << 1,
		Chaotic = 1u << 2,
		VoidTouched = 1u << 3,
		ImpactOnly = 1u << 4, // Charged Seeds: contact, not proximity
		Magnetic = 1u << 5   // settle fast / stick to first hull
	};

	struct MineParams
	{
		float         radius{ 180.0f };
		float         armDelay{ 0.70f };
		float         lifetime{ 12.0f };
		float         energy{ 90.0f };
		float         damage{ 0.0f };
		float         throwSpeed{ 420.0f };
		float         triggerMul{ 1.15f };
		std::uint32_t extraHexes{ 0 };
		std::uint32_t flags{ 0 };
		std::uint32_t material{ 0 };
		std::uint32_t generation{ 0 };
		RE::NiPoint3  velocity{};
	};

	enum class TurretFlag : std::uint32_t
	{
		None = 0,
		PointDefense = 1u << 0, // Hold: planted, tankier, swallows shots
		WarMachine = 1u << 1,  // explosive volley, more degen
		Intercept = 1u << 2,    // Counter Artillery: eat hostile PROJs
		Parasitic = 1u << 3,
		Chaotic = 1u << 4,
		VoidTouched = 1u << 5,
		Mobile = 1u << 6        // Follow: crawl toward the caster
	};

	struct TurretParams
	{
		float         radius{ 900.0f };
		float         armDelay{ 8.0f };
		float         lifetime{ 0.0f }; // unused when degen > 0 (hull persist)
		float         energy{ 40.0f };
		float         damage{ 0.0f };
		float         tickInterval{ 1.10f };
		std::uint32_t volley{ 4 };
		std::uint32_t flags{ 0 };
		std::uint32_t material{ 0 };
	};

	// Ship Hardpoint. Assembles, then explosive volleys. Extra hexes are
	// extra turrets (cap uMaxTurrets). DualCast Recalls. Hold = Point
	// Defense (planted). Follow = Mobile crawl. Focus = combat lock.
	bool SpawnTurret(
		RE::Actor*          a_caster,
		RE::SpellItem*      a_spell,
		const RE::NiPoint3& a_pos,
		const TurretParams& a_params);

	[[nodiscard]] std::size_t CountTurret(RE::Actor* a_caster = nullptr);
	bool                       RecallTurret(RE::Actor* a_caster);

	enum class AllyFlag : std::uint32_t
	{
		None = 0,
		Guardian = 1u << 0,     // tank: slower volley, swallows shots
		Interceptor = 1u << 1,  // striker: faster, thinner hull
		Parasitic = 1u << 2,
		Chaotic = 1u << 3,
		VoidTouched = 1u << 4
	};

	struct AllyParams
	{
		float         radius{ 520.0f };
		float         armDelay{ 1.10f };
		float         lifetime{ 22.0f };
		float         energy{ 70.0f };
		float         damage{ 0.0f };
		float         speed{ 720.0f };
		float         tickInterval{ 0.55f };
		float         hold{ 220.0f };
		std::uint32_t volley{ 1 };
		std::uint32_t flags{ 0 };
		std::uint32_t material{ 0 };
		RE::NiPoint3  offset{};
	};

	// Ship Companion. Follows a_caster, arms, then volleys at hostiles.
	// Extra hexes are extra allies (cap uMaxAllies), not one thicker hull.
	bool SpawnAlly(
		RE::Actor*          a_caster,
		RE::SpellItem*      a_spell,
		const RE::NiPoint3& a_pos,
		const AllyParams&   a_params);

	enum class BroodFlag : std::uint32_t
	{
		None = 0,
		Orbit = 1u << 0,     // ship Brood: orbit + volley (not a kamikaze seeker)
		Assault = 1u << 1,   // hunt: faster tick, orbit toward the target
		Guard = 1u << 2,     // sit between caster and prey, swallow shots
		Predator = 1u << 3,  // last second: dive and detonate on contact
		Pulse = 1u << 4,     // splash when a shot is swallowed
		Parasitic = 1u << 5,
		Chaotic = 1u << 6,
		VoidTouched = 1u << 7
	};

	struct BroodParams
	{
		float         radius{ 480.0f };
		float         armDelay{ 5.0f };
		float         lifetime{ 0.0f }; // 0 = persist until hull / Recall
		float         energy{ 30.0f };
		float         damage{ 0.0f };
		float         speed{ 640.0f };
		float         tickInterval{ 0.50f };
		float         orbit{ 280.0f };
		float         phase{ 0.0f };
		std::uint32_t volley{ 1 };
		std::uint32_t flags{ 0 };
		std::uint32_t material{ 0 };
	};

	// Ship Brood. Orbits the caster, arms (assembly), then volleys at 2/s.
	// Extra hexes are extra drones (cap uMaxDrones). lifetime 0 persists.
	// DualCast on a live brood Recalls (despawn, no dump). Not handheld
	// Arc_Behavior_Drone. Follow = default orbit; Focus = combat lock;
	// Hold = Guard hex (sit between caster and prey).
	bool SpawnBrood(
		RE::Actor*          a_caster,
		RE::SpellItem*      a_spell,
		const RE::NiPoint3& a_pos,
		const BroodParams&  a_params);

	[[nodiscard]] std::size_t CountBrood(RE::Actor* a_caster = nullptr);
	bool                       RecallBrood(RE::Actor* a_caster);

	// Ship Hex Mines. Thrown toward a_pos, arms, then proximity / impact /
	// fuse. Extra hexes spawn extra mines (cap uMaxMines).
	bool SpawnMine(
		RE::Actor*          a_caster,
		RE::SpellItem*      a_spell,
		const RE::NiPoint3& a_pos,
		const MineParams&   a_params);

	struct SphereParams
	{
		float         radius{ 280.0f };
		float         armDelay{ 10.0f };
		float         energy{ 80.0f };
		float         damage{ 0.0f };
		std::uint32_t maxCharges{ 6 };
		std::uint32_t extraHexes{ 0 };
		std::uint32_t flags{ 0 };
		std::uint32_t material{ 0 };
	};

	// DEMOLITION SPHERE. One pooled construct. Remaining live mines / turrets
	// / brood / allies convert into charges. Hits (hostile PROJs or the
	// caster's own shots) and a fast owner ram dump one mine payload each.
	// DualCast Recalls. Cap 1. No HUD.
	bool SpawnSphere(
		RE::Actor*          a_caster,
		RE::SpellItem*      a_spell,
		const RE::NiPoint3& a_pos,
		const SphereParams& a_params);

	[[nodiscard]] std::size_t CountSphere(RE::Actor* a_caster = nullptr);
	bool                       RecallSphere(RE::Actor* a_caster);

	// Papyrus BindElectricOrbMesh — PlaceTrackedHazard hands the HAZD REFR here.
	void BindMesh(RE::TESObjectREFR* a_ref);

	// Loadout swap: leftover warhead converts to a blast.
	void Collapse();
	void Clear();
}
