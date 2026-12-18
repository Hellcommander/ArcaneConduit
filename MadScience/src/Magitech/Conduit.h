#pragma once

#include "Magitech/Schools.h"

#include <string_view>

namespace RE
{
	class Actor;
}

namespace Magitech::Conduit
{
	inline constexpr auto kMasterFile = "ArcaneConduit.esm";
	inline constexpr auto kEssenceAV = "Arc_AV_Essence";

	// ArcaneConduit.esm is in the load order and its essence actor value exists.
	[[nodiscard]] bool ContentReady();

	[[nodiscard]] float EssenceOf(RE::Actor* a_actor);

	// Spends Arcane Essence on the caster. False when the reservoir is missing
	// or the actor cannot afford a_amount.
	bool SpendEssence(RE::Actor* a_actor, float a_amount);

	// Catalog essence cost for a Conduit rune, or 0 when unknown.
	[[nodiscard]] float EssenceCost(std::string_view a_spellEditorID);

	// Catalog school for a Conduit rune, or Unknown.
	[[nodiscard]] School SchoolOf(std::string_view a_spellEditorID);
}
