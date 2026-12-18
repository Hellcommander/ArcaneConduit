#pragma once

#include <string>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::Rad
{
	// Entropy rad shares Starfield's environmental rad meter.
	//
	// Arc_MGEF_Rad used to clone RadiationHazardEffect (FO4 leftover:
	// DamageTypeRadiation + EnergyResist). World rad uses EnvDmg plus
	// ENV_EnvDamageType_Radiation. The catalog now clones
	// ENV_DMG_Radiation_AppliedSpell_Generic_Effect so CastSpell goes
	// through that pipeline and BGSRadiationDamageEvent fires.
	//
	// Arc_Behavior_Irradiate is a payload tag, not a delivery. Kinetics
	// on that branch drain env soak then EnvDmg instead of Health, the
	// same way stun drains ElectromagneticHealth.

	void Init();
	void Install();

	[[nodiscard]] bool SpellIrradiates(RE::SpellItem* a_spell);

	struct CastScope
	{
		explicit CastScope(const std::vector<RE::SpellItem*>& a_spells);
		~CastScope();

		CastScope(const CastScope&) = delete;
		CastScope& operator=(const CastScope&) = delete;

	private:
		bool _rad{ false };
	};

	[[nodiscard]] bool Active();

	void Irradiate(RE::Actor* a_victim, float a_damage);

	[[nodiscard]] float EnvDamage(RE::Actor* a_actor);
	[[nodiscard]] float EnvSoak(RE::Actor* a_actor);
	[[nodiscard]] float EnvCapacity(RE::Actor* a_actor);
	[[nodiscard]] bool  LastIngested();
	[[nodiscard]] std::string Describe();
}
