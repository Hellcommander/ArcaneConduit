#pragma once

#include <cstdint>
#include "BombCarrier.h"
namespace RE { class Actor; class BGSExplosion; class TESAmmo; class TESForm; }
#include <string>

namespace ARC::Brewing
{
	// Arcane Brewing: Skyrim-style dynamic potions and poisons.
	// Design: ArcaneConduit/docs/BREWING.md.
	//
	// Catalog: Data/SFSE/Plugins/ArcaneConduit/Brewing.json (staged by
	// build_brewing_plugin.py) lists traits, reagents, perks and the blank
	// ALCH slots in ArcaneConduit_Brewing.esm. Brewing rewrites a slot's name
	// and effects at runtime; recipes per slot are kept in a per-save sidecar
	// next to the Templates session files and re-applied on load.
	//
	// Arcane traits (Essence, heat, overcast) are applied here when the
	// player drinks a slot (TESEquipEvent). Engine traits (Lost Art of
	// Alchemy MED_* / PSN_* effects) ride on the rewritten ALCH itself.

	// kPostDataLoad: read the catalog, resolve forms, hook the equip event.
	void Load();
    BombCarrier::Choices CarriedBombs(RE::Actor* actor);
    bool ThrowBomb(RE::Actor* actor, const std::string& id, const std::string& mode);
    void ClearThrows();
    bool SpendRound(RE::Actor*,RE::TESAmmo*);
    void RefundRound(RE::Actor*,RE::TESAmmo*);
    unsigned FuseMs(RE::TESForm* weapon);
    RE::BGSExplosion* RoundBlast(RE::TESForm* form);
    bool ChamberAvailable(const std::string& id);
    BombCarrier::Choices SlingRounds(RE::Actor* actor);
    std::string PackRound(RE::Actor* actor, const std::string& id, int count);

	[[nodiscard]] bool Available();

	// Other mods add to the catalog in two ways (docs/BREWING.md "Adding
	// reagents from another mod"):
	//  - a JSON file in Data/SFSE/Plugins/ArcaneConduit/Brewing/, read at load;
	//  - these calls (Papyrus: arc_conduitbridge.RegisterBrew*). An entry with
	//    an existing id / EditorID replaces it. What they add is kept in
	//    %LOCALAPPDATA%/ArcaneConduit/Brewing/registered.json and read back on
	//    the next start, so calling once is enough and calling again is safe.
	// Each returns false when brewing is off or the entry cannot be used now
	// (effect or item not found); the entry is still kept for later loads.
	bool RegisterSubstance(const std::string& a_id, const std::string& a_name, const std::string& a_withdrawal, float a_severity);
	// a_effect: EditorID of the magic effect the potion carries.
	bool RegisterTrait(const std::string& a_id, const std::string& a_name, bool a_poison, const std::string& a_effect,
		float a_mag, float a_dur, bool a_overTime);
	// a_edid: EditorID of a MISC item. a_traits: up to four trait ids,
	// strongest first, "A,B,C". a_addiction: "substance:potency,..." or empty.
	bool RegisterReagent(const std::string& a_edid, const std::string& a_rarity, const std::string& a_traits,
		const std::string& a_addiction);

	// SFSE tick: buff timers, toxicity decay.
	void Update(float a_seconds);

	// Sidecar. Flush writes the live file, Snapshot copies it for the save
	// just written, Restore reads the loaded save's copy and rewrites slots.
	void Flush();
	void Snapshot();
	void Restore();

	// UI rows. Reagent row:
	//   "index|name|count|rarity|trait1|trait2|trait3|trait4|failed"
	// failed = "x" when it already failed to brew with a current pick.
	// trait = display name, "???" when undiscovered, "-" when it needs a
	// plugin that is not loaded.
	[[nodiscard]] std::int32_t ReagentCount();
	[[nodiscard]] std::string  ReagentRow(std::int32_t a_index);

	// Four picks (two required), -1 = empty. "a,b,c,d".
	void        SetPick(std::int32_t a_slot, std::int32_t a_reagent);
	void        ClearPicks();
	[[nodiscard]] std::string Picks();

	// "kind|title|effect;effect;...|toxicity|purify|habit;habit|problem"
	// kind = potion (drink, adds toxicity) / poison (weapon coating) / none;
	// undiscovered effects read "Unknown effect"; purify 0 locked, 1 off,
	// 2 on; habit = "Substance:chance%"; problem empty when brewable.
	[[nodiscard]] std::string Preview();

	// Purify toggle: strips the opposite kind at a strength cost.
	void SetPurify(bool a_on);

	// Brews up to a_count. Returns how many were made.
	std::int32_t Brew(std::int32_t a_count);

	// "toxicity|toxicityMax|buff;buff;...|habit;habit"
	// habit = "Substance:dependence%:withdrawalStage:tolerance%"
	[[nodiscard]] std::string Status();

	// Hooks for the Essence mana model (1.0 / 0.0 when nothing is active).
	[[nodiscard]] float RegenMult();      // Essence Flow / Stall Essence
	[[nodiscard]] float RegenDelayMult(); // Quicken Essence
	[[nodiscard]] float MaxBonus();       // Fortify Essence
	[[nodiscard]] float OvercastMult();   // Breath of Overcast
}
