#include "ActorBridge.h"

#include "Config.h"
#include "ShipTriggers.h"
#include "VmBridge.h"

#include "Util/FormLookup.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValues.h"
#include "RE/B/BGSKeyword.h"
#include "RE/B/BGSPerk.h"
#include "RE/E/EffectArchetypes.h"
#include "RE/E/EffectItem.h"
#include "RE/M/MagicItem.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESFurniture.h"
#include "RE/A/AIProcess.h"
#include "RE/T/TESActorBaseData.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

namespace SWP::ActorBridge
{
	namespace
	{
		[[nodiscard]] bool EditorIDContains(std::string_view a_editorID, std::string_view a_filter)
		{
			if (a_filter.empty()) {
				return false;
			}
			return a_editorID.find(a_filter) != std::string_view::npos;
		}

		[[nodiscard]] RE::ActorValueInfo* StarPowerInfo()
		{
			const auto av = RE::ActorValue::GetSingleton();
			return av ? av->starPower : nullptr;
		}
	}

	int GetActorLevel(RE::Actor* a_actor)
	{
		if (!a_actor) {
			return 0;
		}

		const auto av = RE::ActorValue::GetSingleton();
		if (av && av->experience) {
			return static_cast<int>(a_actor->GetActorValue(*av->experience));
		}

		if (const auto* npc = a_actor->GetNPC()) {
			// The game's level function (ID 47237, RVA 0x5D5990 on 1.16.244) takes
			// the ACTOR_BASE_DATA member, not the TESActorBaseData component;
			// CommonLibSF's TESActorBaseData::GetLevel is unmapped and would pass
			// the wrong pointer. Papyrus Actor.GetLevel calls it the same way.
			using LevelFn = std::uint16_t (*)(const RE::ACTOR_BASE_DATA*);
			static REL::Relocation<LevelFn> level{ REL::ID(47237) };
			return static_cast<int>(level(&npc->actorData));
		}
		return 0;
	}

	int GetStarbornRank(RE::Actor* a_actor, std::string_view a_keywordFilter)
	{
		if (!a_actor || !a_actor->perks || !a_actor->perks->perkRanks) {
			return 0;
		}

		int rank = 0;
		for (const auto& entry : *a_actor->perks->perkRanks) {
			if (!entry.perk) {
				continue;
			}
			const auto edid = entry.perk->GetFormEditorID();
			if (EditorIDContains(edid, a_keywordFilter)) {
				rank += std::max(1, static_cast<int>(entry.currentRank));
			}
		}
		return rank;
	}

	int GetSkillRank(RE::Actor* a_actor, std::string_view a_actorValueEditorID)
	{
		if (!a_actor || a_actorValueEditorID.empty()) {
			return 0;
		}

		auto* info = SFCF::Forms::ByEditorID<RE::ActorValueInfo>(a_actorValueEditorID);
		if (!info) {
			return 0;
		}
		return static_cast<int>(a_actor->GetActorValue(*info));
	}

	bool HasPerk(RE::Actor* a_actor, std::uint32_t a_perkFormID)
	{
		if (!a_actor || a_perkFormID == 0 || !a_actor->perks || !a_actor->perks->perkRanks) {
			return false;
		}

		for (const auto& entry : *a_actor->perks->perkRanks) {
			if (entry.perk && entry.perk->GetFormID() == a_perkFormID) {
				return true;
			}
		}
		return false;
	}

	bool HasKeyword(RE::Actor* a_actor, std::string_view a_keywordEditorID)
	{
		if (!a_actor || a_keywordEditorID.empty()) {
			return false;
		}

		auto* keyword = SFCF::Forms::ByEditorID<RE::BGSKeyword>(a_keywordEditorID);
		if (!keyword) {
			REX::WARN("[ActorBridge] keyword '{}' not found.", a_keywordEditorID);
			return false;
		}
		return a_actor->HasKeyword(keyword);
	}

	RE::TESObjectREFR* OccupiedSeat(RE::Actor* a_actor)
	{
		auto* process = a_actor ? a_actor->currentProcess : nullptr;
		if (!process || !process->middleHigh) {
			return nullptr;
		}
		return process->middleHigh->occupiedFurniture.get().get();
	}

	bool IsInStarbornSeat(RE::Actor* a_actor, const std::vector<std::string>& a_seatKeywords)
	{
		auto* seat = OccupiedSeat(a_actor);
		auto  base = seat ? seat->GetBaseObject() : nullptr;
		auto* furniture = base ? base->As<RE::TESFurniture>() : nullptr;
		if (!furniture) {
			return false;
		}

		bool anyKeyword = false;
		for (const auto& edid : a_seatKeywords) {
			auto* keyword = SFCF::Forms::ByEditorID<RE::BGSKeyword>(edid);
			if (!keyword) {
				continue;
			}
			anyKeyword = true;
			if (furniture->HasKeyword(keyword)) {
				return true;
			}
		}

		if (!anyKeyword) {
			// None of the seat keywords is loaded, so no Starborn seat can exist:
			// ShipWeaponPowers.esm (which adds the Starborn pilot cockpit) is missing.
			static bool warned = false;
			if (!warned) {
				warned = true;
				REX::WARN("[ActorBridge] no seat keyword from [Requirements] SeatFurnitureKeywords is loaded; is ShipWeaponPowers.esm enabled?");
			}
		}
		REX::DEBUG("[ActorBridge] pilot seat {:08X} ({}) is not a Starborn seat.",
			furniture->GetFormID(), furniture->GetFormEditorID());
		return false;
	}

	float GetStarPowerPercent(RE::Actor* a_actor)
	{
		if (!a_actor) {
			return 0.0f;
		}

		// Fail closed: without the meter there is nothing to pay with, so the
		// requirement check reads it as empty and blocks the shot.
		auto* info = StarPowerInfo();
		if (!info) {
			static bool warned = false;
			if (!warned) {
				warned = true;
				REX::WARN("[ActorBridge] starPower actor value missing; ship weapon powers are blocked.");
			}
			return 0.0f;
		}

		const float current = a_actor->GetActorValue(*info);
		const float base = a_actor->GetBaseActorValue(*info);
		if (base <= 0.0f) {
			return current > 0.0f ? 1.0f : 0.0f;
		}
		return std::clamp(current / base, 0.0f, 1.0f);
	}

	bool DrainStarPower(RE::Actor* a_actor, float a_costPercent)
	{
		if (!a_actor || a_costPercent <= 0.0f) {
			return true;
		}

		auto* info = StarPowerInfo();
		if (!info) {
			REX::WARN("[ActorBridge] starPower actor value missing; cannot drain, shot refused.");
			return false;
		}

		const float base = a_actor->GetBaseActorValue(*info);
		const float drain = base > 0.0f ? (base * a_costPercent / 100.0f) : a_costPercent;
		a_actor->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, *info, -drain);
		return true;
	}

	bool PowerIsSummon(RE::TESForm* a_powerForm)
	{
		auto* magic = a_powerForm ? a_powerForm->As<RE::MagicItem>() : nullptr;
		if (!magic) {
			return false;
		}

		for (auto* effect : magic->listOfEffects) {
			if (!effect || !effect->effectSetting) {
				continue;
			}
			const auto archetype = effect->effectSetting->data.archetype.get();
			if (archetype == RE::EffectArchetypes::ArchetypeID::kSummonCreature ||
				archetype == RE::EffectArchetypes::ArchetypeID::kSummonDuplicate) {
				return true;
			}
		}
		return false;
	}

	void EnrichFireEvent(FireEvent& a_event)
	{
		if (!a_event.pilot) {
			a_event.pilot = RE::PlayerCharacter::GetSingleton();
		}

		if (a_event.pilot) {
			const auto& req = Config::Get().Requirements();
			a_event.pilotStarPowerPercent = GetStarPowerPercent(a_event.pilot);
			a_event.pilotInStarbornSeat = IsInStarbornSeat(a_event.pilot, req.seatFurnitureKeywords);
		}

		if (!a_event.shipRef && a_event.pilot) {
			a_event.shipRef = a_event.pilot->GetSpaceship();
		}

		if (!a_event.target && a_event.pilot) {
			const auto* player = RE::PlayerCharacter::GetSingleton();
			if (player && player == a_event.pilot) {
				a_event.target = player->commandTarget;
			}
		}

		if (a_event.shipRef) {
			const auto av = RE::ActorValue::GetSingleton();
			if (av && av->health) {
				const float hull = a_event.shipRef->GetActorValue(*av->health);
				const float hullBase = a_event.shipRef->GetBaseActorValue(*av->health);
				if (hullBase > 0.0f) {
					a_event.shipHullPercent = std::clamp(hull / hullBase, 0.0f, 1.0f);
				}
			}
		}
	}

	bool TestFireFirstMappedWeapon()
	{
		auto& cfg = Config::Get();
		if (!cfg.Enabled() || cfg.BindingCount() == 0) {
			REX::WARN("[ActorBridge] TestFire: plugin disabled or no weapon bindings.");
			return false;
		}

		FireEvent event{};
		event.pilot = RE::PlayerCharacter::GetSingleton();
		EnrichFireEvent(event);

		if (!event.shipRef) {
			REX::WARN("[ActorBridge] TestFire: player is not in / near a ship.");
			return false;
		}

		// Fire the first loaded binding's weapon; the real fire hook supplies it otherwise.
		const auto first = cfg.FirstBinding();
		if (!first) {
			REX::WARN("[ActorBridge] TestFire: no weapon bindings loaded.");
			return false;
		}

		auto* weaponForm = SFCF::Forms::ByFormID(first->first);
		if (!weaponForm) {
			REX::WARN("[ActorBridge] TestFire: weapon {:#x} not loaded.", first->first);
			return false;
		}

		event.weaponForm = weaponForm;
		return ShipTriggers::OnShipWeaponFire(event);
	}
}
