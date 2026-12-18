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

namespace ARC::MagmaOrb
{
	// Magma Orb: its own base spell, not Mini Meteorite and not Dragon Breath.
	// Dense iron/ember hull with a lava + liquid-iron + ember core — not glass.
	// Extra emitters fatten mass, heat, and lava-pool radius (sqrt). Stages
	// advance FLP HP (cookbook crack=) and scale the same mesh over a
	// lifetime slice: intact, cracked (lava drip + pressure), rupture
	// (lava Field + fire nova + slag). Bounce / Cluster / Field / Well on
	// the same SPEL pick basaltic / pyroclastic / sulfuric. Unique mesh + wav.

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr);

	[[nodiscard]] bool LastImpact(RE::NiPoint3& a_out);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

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

	// Gravity Matrix overlay. Does not change Magma delivery, materials, or
	// rupture — only heading / speed of live orbs already in flight.
	// Same-caster orbs matching a_skipVolley are not steered.
	void Nudge(
		const RE::NiPoint3& a_origin,
		float               a_radius,
		float               a_accel,
		float               a_seconds,
		NudgeKind           a_kind,
		std::uint32_t       a_skipCaster = 0,
		std::uint32_t       a_skipVolley = 0);

	void Collapse();
	void Clear();
}
