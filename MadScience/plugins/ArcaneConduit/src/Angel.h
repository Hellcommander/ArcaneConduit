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

namespace ARC::Angel
{
	// Biblical-accurate construct deliveries — wheels, eyes, many faces.
	// Uncanny and inhuman, not humanoid angels. Three archetypes, one module:
	//
	//   Arc_Behavior_AngelSeraph   eye-wheel striker; gaze-beam lock, dive
	//   Arc_Behavior_AngelCherub   face-wing mass; binding tethers + field
	//   Arc_Behavior_AngelOphanim  nested wheels; shield and crush
	//
	// Each instance obeys the triple-resource model: arcane maintenance tax,
	// potential spent on signature triggers, durability on the shared DEST body.
	// Break and loadout swap convert leftover through Construct::Burst.

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr,
		const FieldDelivery::Impact* impact = nullptr);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	[[nodiscard]] float ConsumeTravel();

	[[nodiscard]] float TotalPotential();
	float               DrainPotential(float a_fraction);

	void Collapse();
	void Clear();
}
