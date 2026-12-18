#pragma once

#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::NonLethal
{
	// Soft support for Korodic's Non-Lethal Framework.
	//
	// NLF restrains humanoids who are unconscious (EM knockout) or pacified.
	// Plugin kinetics normally wound Health, which kills rather than KO's, so
	// a stun-tagged loadout redirects that damage onto ElectromagneticHealth
	// and, once the meter is empty, asks Papyrus to SetUnconscious. NLF's
	// restrain perk then sees a KO'd body the same way it sees an EM pistol
	// knockout. The Framework plugin is optional: stun runes still KO without
	// it; cuffing them is what NLF adds.
	//
	// Arc_Behavior_Stun is a payload tag, not a delivery. It is not in
	// IsDeliverySpell. Socket it (or the NonLethal modifier, or the vanilla
	// Shock element) on a branch and every kinetic hit that branch makes is
	// electromagnetic.

	void Init();

	// True when Non-Lethal Framework.esm is in the compiled load order.
	[[nodiscard]] bool FrameworkLoaded();

	// True when this SPEL should redirect kinetics to EM. Keyword or a
	// configured Editor ID (WeaponEffect_EMShock_Spell, …).
	[[nodiscard]] bool SpellStuns(RE::SpellItem* a_spell);

	// Holdfast / Shackle drain becomes EM. On by INI, and if the Framework
	// is required it also needs NLF in the load order.
	[[nodiscard]] bool RestrainStuns();

	// RAII around one FireBranch. Nested scopes OR together, so a stun
	// payload on a trigger child still marks the whole stack.
	struct CastScope
	{
		explicit CastScope(const std::vector<RE::SpellItem*>& a_spells);
		~CastScope();

		CastScope(const CastScope&) = delete;
		CastScope& operator=(const CastScope&) = delete;

	private:
		bool _stun{ false };
	};

	// True while a stun-tagged branch is on the stack (and the feature is on).
	[[nodiscard]] bool Active();

	// ElectromagneticHealth is at or below the knockout line.
	[[nodiscard]] bool IsDown(RE::Actor* a_actor);

	// Wound EM health. Caps at remaining so leftover cannot convert to Health.
	// At zero, dispatches KnockOutVictim. Never applied to the player.
	void Stun(RE::Actor* a_victim, float a_damage);
}
