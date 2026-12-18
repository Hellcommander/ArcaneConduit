#pragma once

#include "RE/N/NiPoint.h"

#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::Wildmagic
{
	// Payload tag, not a delivery. Arc_Behavior_Wildmagic on a branch
	// amplifies Overheat instability, rolls spontaneous TriggerChaos
	// microbursts, and may mutate Construct::Dump into InstabilityPulse.
	// Not in IsDeliverySpell — sibling of Charged Runes / Stun / Irradiate.

	void Init();

	[[nodiscard]] bool SpellHasWildmagic(RE::SpellItem* a_spell);

	struct CastScope
	{
		explicit CastScope(const std::vector<RE::SpellItem*>& a_spells);
		~CastScope();

		CastScope(const CastScope&) = delete;
		CastScope& operator=(const CastScope&) = delete;

	private:
		bool _wild{ false };
	};

	[[nodiscard]] bool Active();
	[[nodiscard]] bool RiskMode();

	// Added into Overheat::Misfires while Active (or when scanning a spell list).
	[[nodiscard]] float ExtraInstability();
	[[nodiscard]] float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells);

	void Update(float a_dt);

	// True if mutation consumed the dump (caller should skip Burst / soften).
	[[nodiscard]] bool OnBreak(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		float               a_arcane,
		float               a_potential);

	void Clear();
}
