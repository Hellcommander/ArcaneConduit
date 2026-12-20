#pragma once

namespace ARC::FieldDelivery { struct Impact; }

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::Flora
{
	// Native flora verbs as Conduit deliveries. Field.cpp only walks Actors,
	// so this module owns the FLOR scan. No new archetype IDs.
	//
	//   Arc_Behavior_Regrow   standing zone. Cloned ResetFloraEffect
	//                         (archetype 51) plus SetHarvested(false), the
	//                         same pair Eternal Harvest already uses. Engine
	//                         51 re-grows; it does not blight.
	//   Arc_Behavior_Extract  look ray. Cloned DropResourcesEffect
	//                         (archetype 52) on flora along the beam.
	//                         Vanilla's only 52 MGEF is Elemental Blast.
	//
	// Radius / range scale with PlanetContext::FloraScale() (keyword types
	// 42/47 plus PNDT resourceCreationSpeed when the planet form is PNDT).
	// Dual-cast payloads tick onto hostiles in the zone or on the beam;
	// the native verb lands only on FLOR refs.

	void Init();

	bool ImpactAt(RE::Actor* caster, const FieldDelivery::Impact& impact, bool extract);

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	void Collapse();
	void Clear();
}
