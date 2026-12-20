#pragma once

namespace ARC::FieldDelivery { struct Impact; }

#include "RE/N/NiPoint.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::Host
{
	// Living liquid construct. Arc_Behavior_Host.
	//
	// Not an NPC and not a CritterRace reskin. The body is GPU liquid + mesh
	// morph on whatever it touches. Split minions keep the same MaterialID.
	// Nearby siblings merge into the leader (it swells). Damage bleeds the
	// reagent; death is Catalog DeathOf with no corpse. 80% of damage to the
	// leader is billed to the caster. Dual-cast payloads ride hits; the swarm
	// does not carry an editable grid.

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr,
		const FieldDelivery::Impact* impact = nullptr);

	void Update(float a_seconds);
	void Install();
	void Clear();
	void Collapse();

	[[nodiscard]] std::size_t Count();
	[[nodiscard]] float TotalPotential();
	float               DrainPotential(float a_fraction);

	void Stir(const RE::NiPoint3& a_pos, float a_radius, const RE::NiPoint3& a_vel, float a_energy);
	bool AbsorbAt(const RE::NiPoint3& a_pos, float a_radius, std::uint32_t& a_mat, float& a_mass);
}
