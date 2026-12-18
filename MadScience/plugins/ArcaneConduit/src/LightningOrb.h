#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::LightningOrb
{
	// This mod's ball lightning: one self-contained plasma sphere per cast.
	// Extra emitters fatten mass, charge, and arc reach (sqrt), they do not
	// spawn a spray. Arcane pays spawn/sustain; potential is stored charge
	// plus residual 1/2 m v^2; durability is coherence before collapse.
	// Companion arcs are ArcPath DrawBolt (conductive SelectTarget hops),
	// not overlay-only sparks. Extra keywords pick a flavor (claimed before
	// Field / Flight / Wave):
	//   (none)     drifting ball that arcs to conductors
	//   Field      hovers, high charge, strong arcs
	//   Bounce     faster kinetic ram, still one orb
	//   Homing     seeks, then chain-jumps the arc
	//   Pull       magnetized; yanks metal/bodies in
	//   Well       grounds and emits radial EMP
	//   Orbit      companion circling the caster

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
