#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::ChaosBalls
{
	// Tiny physics-driven swarm. Each ball is a point mass with real velocity,
	// ricochets, and Construct durability. Damage is 1/2 m v^2 scaled by
	// faction: enemies take full hits, allies and neutrals take reduced damage
	// and shove; triggers only fire on enemy or wall contacts.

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
}
