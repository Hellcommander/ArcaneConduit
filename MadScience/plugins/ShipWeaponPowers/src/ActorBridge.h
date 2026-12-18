#pragma once

#include "PowerTypes.h"

namespace RE
{
	class Actor;
	class TESForm;
	class TESObjectREFR;
}

namespace SWP::ActorBridge
{
	[[nodiscard]] int GetActorLevel(RE::Actor* a_actor);

	[[nodiscard]] int GetStarbornRank(RE::Actor* a_actor, std::string_view a_keywordFilter);

	[[nodiscard]] int GetSkillRank(RE::Actor* a_actor, std::string_view a_actorValueEditorID);

	[[nodiscard]] bool HasPerk(RE::Actor* a_actor, std::uint32_t a_perkFormID);

	[[nodiscard]] bool HasKeyword(RE::Actor* a_actor, std::string_view a_keywordEditorID);

	// The furniture the actor is sitting in (the pilot seat while flying), or null.
	[[nodiscard]] RE::TESObjectREFR* OccupiedSeat(RE::Actor* a_actor);

	// True when the seat the actor occupies has a base object carrying one of
	// `a_seatKeywords` (EditorIDs), i.e. the Starborn pilot seat itself.
	[[nodiscard]] bool IsInStarbornSeat(RE::Actor* a_actor, const std::vector<std::string>& a_seatKeywords);

	[[nodiscard]] float GetStarPowerPercent(RE::Actor* a_actor);

	[[nodiscard]] bool DrainStarPower(RE::Actor* a_actor, float a_costPercent);

	[[nodiscard]] bool PowerIsSummon(RE::TESForm* a_powerForm);

	// Populate runtime fields on a partially-filled FireEvent (pilot, ship, etc.).
	void EnrichFireEvent(FireEvent& a_event);

	// Debug: fire the first configured weapon binding for the player's current ship.
	bool TestFireFirstMappedWeapon();
}
