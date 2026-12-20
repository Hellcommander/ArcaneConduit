#pragma once

#include "RE/N/NiPoint.h"

#include <cstddef>
#include <cstdint>
#include <vector>
#include <string_view>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::Liquid
{
	// GPU-liquid delivery. Arc_Behavior_Liquid.
	//
	// MaterialID (stamped at Fire from the compiled branch) picks the solver:
	//   gas / phase-fluid / viscosity < 0.22  → a short stream
	//   everything else                       → a glob that falls under gravity
	//
	// Impact splashes the GPU particle field, damages what it hits, splits
	// tagged meshes (FLP_Detach / tiles), and may merge with a nearby glob.
	// School overlay (Pyrolysis ignite, Cryonics shards, Bindings web,
	// Clockwork cogs, Runics inscriptions, Tactics shrapnel, Illumination motes)
	// rescales droplet count / spread without authoring a new SPEL per school.

	// One terminal contact. The caller owns projectile lifetime and Grid events.
	void Spill(RE::Actor* caster, const RE::NiPoint3& point, std::uint32_t material,
		std::string_view school, float mass, float energy, float radius, float speedScale = 1.f);

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	[[nodiscard]] float TotalPotential();
	float               DrainPotential(float a_fraction);
	[[nodiscard]] float ConsumeTravel();

	void Collapse();
	void Clear();

	// Storm / well / pulse shove on live globs. vel is added with distance falloff.
	void Stir(const RE::NiPoint3& a_pos, float a_radius, const RE::NiPoint3& a_vel, float a_energy);
	// Flail (and similar) drink a nearby glob. Returns false if none in range.
	bool AbsorbAt(const RE::NiPoint3& a_pos, float a_radius, std::uint32_t& a_mat, float& a_mass);
}
