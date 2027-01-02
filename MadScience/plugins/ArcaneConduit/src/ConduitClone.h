#pragma once

#include <nlohmann/json.hpp>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace RE
{
	class Actor;
	class BGSKeyword;
	class TESForm;
	class TESObjectWEAP;
}

// Runtime copies of weapons (WEAP) through SFCF::DynamicForms: crafted
// weapons. Research and results: SFCoreFixes/docs/WEAPON_CLONE.md.
//
// Install() registers a WEAP field copier with the DynamicForms engine (the
// weapon class has no engine Copy) and the owner "ConduitCraft", which
// persists every crafted weapon in the per-save sidecar and rebuilds it on
// load (stats, name, weapon type).
//
// Test switches, ArcaneConduit.ini [ConduitClone] (all off by default):
//   bTest=1      clone Arc_Weap_Conduit (key "TestClone"), give, equip a bit later
//   bTestCraft=1 the clone gets fixed crafted stats
//   bTestAll=1   craft one copy of every base in CraftableBases() (key
//                "All_<EditorID>") and log what each one got
//   bTestDump=1  log the base's stat blocks (field mapping)

namespace ARC::ConduitClone
{
	enum class WeaponForm : std::uint8_t { Standard = 0, Launcher = 1, Forearm = 2, SMG = 3, Bow = 4, Sling = 5 };

	void Install();
	void RefreshFuses(RE::Actor* actor);
    unsigned ShotFuse(RE::TESForm* gun, bool left);
    [[nodiscard]] WeaponForm HandForm(RE::Actor* a_actor, bool left);
	[[nodiscard]] WeaponForm EquippedForm(RE::Actor* a_actor);
	// Main thread. Resolve the class of a crafted form or an authored weapon/device.
	[[nodiscard]] RE::BGSKeyword* KeywordFor(RE::TESObjectWEAP* weapon);

	struct CraftSpec
	{
		std::string    base;       // EditorID of the base weapon
		std::string    key;        // record key within the owner; same key = same weapon (empty: always new)
		std::string    name;       // display name; empty keeps the base's
		nlohmann::json stats;      // crafted values {damage, shots_per_second, reload_seconds, weight, value, ...}; explicit overrides
		std::uint32_t conduitRank{ 0 };  // Legacy fixed rank.
		WeaponForm weaponForm{ WeaponForm::Standard };
		float conduitCapacity{ 0 };    // Exact capacity for a custom build.
	};

	// Makes (or, with an existing key, returns) a crafted weapon. Main thread.
	// Write order: base copy -> authored role -> explicit stats. Null on failure
	// (reason in the log). Give it to an actor on a later frame than you equip it.
	[[nodiscard]] RE::TESObjectWEAP* Craft(const CraftSpec& a_spec);

	// Rank stored on a crafted weapon, or 0 if it uses the wielder rank.
	[[nodiscard]] std::uint32_t RankOf(const RE::TESObjectWEAP* a_weapon);

	[[nodiscard]] float CapacityOf(const RE::TESObjectWEAP* a_weapon);
	[[nodiscard]] std::string BuildCustom(std::string_view a_recipe, std::uint32_t completed);
	[[nodiscard]] std::string SavedRecipes(std::uint32_t completed);
    int ResearchCount();
    RE::TESForm* ResearchProject(int index);
	[[nodiscard]] RE::TESForm* RefitPart(std::string_view ticket, int index);
	[[nodiscard]] bool RejectedPart(std::string_view ticket, int index);
	[[nodiscard]] std::string FinishRefit(std::string_view ticket, bool accepted);

	// EditorIDs of the weapons crafting may start from: the mod's own plugin
	// weapons (Arc_Weap_*), not runtime copies.
	[[nodiscard]] std::vector<std::string> CraftableBases();
}
