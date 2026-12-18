#pragma once

#include "RE/N/NiPoint.h"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::Meteorite
{
	// Mini Meteorite: its own base spell, not Chaos Spray and not a lightning
	// orb. A volley of molten rigidbodies (mass, gravity, heat, shatter).
	// Damage = 1/2 m v^2 * Ckin + thermal. Break dumps leftover into shards
	// and a crater. Extra emitters multiply count; essence splits across the
	// volley.
	//
	// Hailstorm / Iron Shot / Molten Rain / Seeker Cores / Cluster Seed are
	// grid rescales (modifiers and impact triggers), not extra catalog SPELs.
	// Dual-cast well / field / bloom / cluster / bounce / homing / orbit /
	// pull stay on this module as delivery flavors.

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr,
		std::string_view                   a_flavorHint = {},
		const RE::NiPoint3*                a_origin = nullptr);

	// Last body/ground strike this module reported. Impact-kind trigger
	// branches spawn their hanging Mini Meteorite here (Cluster Seed, OnImpact)
	// instead of back at the caster.
	[[nodiscard]] bool LastImpact(RE::NiPoint3& a_out);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	[[nodiscard]] float TotalPotential();
	float               DrainPotential(float a_fraction);

	[[nodiscard]] float ConsumeTravel();

	void Collapse();
	void Clear();
}
