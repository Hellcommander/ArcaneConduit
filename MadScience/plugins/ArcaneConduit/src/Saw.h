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

namespace ARC::Saw
{
	// Spinning discs the plugin flies. Not a Havok rigidbody wrap.
	//
	// Each blade is a point mass with linear speed and angular speed. Energy
	// is the honest sum:
	//
	//   E_k = 1/2 m v^2
	//   E_a = 1/2 I ω^2
	//   I   = 1/2 m r^2 * fInertiaScale
	//
	// Damage, shove, leftover blast, and trigger samples all read that total.
	// Extra emitters are extra discs that *split* mass and LastCost, so a fan
	// cannot manufacture energy. Cluster contact does the same mid-flight.
	// Hydra pays extra essence for additional discs on a hostile strike or
	// break — not a second split of the same budget.
	// DEST leftover conversion (Construct::Dump)
	// is the break event; guns chew a family construct spawned for the cast.
	//
	// Motion keywords on the same SPEL (Homing / Orbit / Spiral) are read here,
	// not by Flight -- dispatch checks Saw first. Bounce / Pierce / Cluster
	// are contact rules. Arc_Behavior_Embed sticks the disc in a body and
	// keeps grinding from leftover spin.
	//
	// Existing triggers already cover the design table: impact, broken, speed,
	// potential, durability, delay. No second TriggerModule, no netcode.

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	// Live stored potential on every spinning disc.
	[[nodiscard]] float TotalPotential();
	float               DrainPotential(float a_fraction);

	[[nodiscard]] float ConsumeTravel();

	enum class NudgeKind : std::uint8_t
	{
		Attract,
		Repel,
		Spin,
		Shear,
		Drag
	};

	// Gravity Matrix overlay. Does not change Saw contact rules — only heading
	// / speed of discs already in flight. Same-caster discs matching
	// a_skipVolley are not steered.
	void Nudge(
		const RE::NiPoint3& a_origin,
		float               a_radius,
		float               a_accel,
		float               a_seconds,
		NudgeKind           a_kind,
		std::uint32_t       a_skipCaster = 0,
		std::uint32_t       a_skipVolley = 0);

	void Collapse();
	void InitMarkers();
	void Clear();
}
