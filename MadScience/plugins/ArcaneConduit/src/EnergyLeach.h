#pragma once

#include "RE/N/NiPoint.h"
#include "RE/T/TESForm.h"

#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::Construct
{
	struct Charge;
}

namespace ARC::EnergyLeach
{
	// Payload tag, not a delivery. Dual-cast / socket Arc_Behavior_EnergyLeach
	// so a hit harvests kinetic + residual arcane into Construct PotentialEnergy
	// and opens a short viscous slow field. Not in IsDeliverySpell.
	// Allies are never slowed or siphoned unless Risk Mode is on.
	// Audio/visual are filters on the parent clip — no leach_* bank, no unique HAZD.
	//
	// Kinetic sample uses projectile impact speed plus Kinetics::SpeedOf when
	// the tracker has a body (the engine has no actor-velocity read). Arcane
	// residue comes from the victim's Energy AV, nearby Electric Orb /
	// Electric Charge stored packets,
	// corpses, and leftover on the live Charge. FeedbackCap + per-target
	// cooldown + diminishing returns stop harvest loops.

	void Init();
	void Update(float a_seconds);

	[[nodiscard]] bool SpellHasEnergyLeach(RE::SpellItem* a_spell);

	struct CastScope
	{
		explicit CastScope(const std::vector<RE::SpellItem*>& a_spells);
		~CastScope();

		CastScope(const CastScope&) = delete;
		CastScope& operator=(const CastScope&) = delete;

	private:
		bool _tag{ false };
	};

	[[nodiscard]] bool Active();
	[[nodiscard]] bool Armed();
	[[nodiscard]] bool Live();
	[[nodiscard]] bool RiskMode();

	[[nodiscard]] float ExtraInstability();
	[[nodiscard]] float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells);

	// PE credited this armed volley (after caps). HUD / lattice meter.
	[[nodiscard]] float Bank();
	[[nodiscard]] std::size_t FieldCount();

	void Attach(RE::TESFormID a_id);
	[[nodiscard]] bool Has(RE::TESFormID a_id);

	// Hit with a known victim. Credits a_charge when non-null, else StoreEnergy.
	float OnHit(
		RE::Actor*          a_caster,
		RE::Actor*          a_victim,
		const RE::NiPoint3& a_pos,
		float               a_impactSpeed,
		Construct::Charge*  a_charge);

	// World / break sample. Picks the nearest valid body inside SlowRadius.
	float HarvestAt(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		float               a_impactSpeed,
		float               a_fallbackArcane,
		Construct::Charge*  a_charge);

	void OnProjectileImpact(
		RE::TESFormID       a_id,
		RE::Actor*          a_caster,
		RE::Actor*          a_victim,
		const RE::NiPoint3& a_pos,
		float               a_impactSpeed);

	[[nodiscard]] bool OnBreak(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		float               a_arcane,
		float               a_potential);

	void Clear();
}
