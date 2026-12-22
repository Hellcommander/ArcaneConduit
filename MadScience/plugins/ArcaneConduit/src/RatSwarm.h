#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::FieldDelivery { struct Impact; }

namespace ARC::RatSwarm
{
	// Arc_Behavior_RatSwarm — conjuration delivery (Osmotics). Root tap Fire()s
	// a kinematic pool of tiny energy-gel rats. No Havok NP per unit: seekers
	// home like Device drones, bite on contact (Host-style MaterialFx), and
	// despawn on lifetime. Extra emitters fatten count via sqrt(emitters) and
	// split LastCost so the family cannot manufacture damage.
	//
	// Not Host (GPU liquid merge/split), not Device drone (few seekers +
	// detonate), not Chaos Balls, not Horror, not Mini Twister, not Groundburst.
	// Unique proj_ratswarm / fx_ratswarm + ratswarm_* audio.

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr,
		const FieldDelivery::Impact*       impact = nullptr);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	[[nodiscard]] float TotalPotential();
	float               DrainPotential(float a_fraction);

	void Collapse();
	void Clear();
}
