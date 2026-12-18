#pragma once

// SFCF::ModAssembly: player-made, reusable packages of object-mod effects
// (docs/MOD_ASSEMBLY.md). Skyrim-style enchanting on top of Starfield's OMODs.
//
// Our own design on MadScience's systems; no other mod's code was read for it.
//
// Four registries, all keyed by text ids (no enums, no FormIDs in the save data):
//   slots       attachment categories ("enchantment", "core", ...), declared in
//               Data/SFSE/Plugins/MadScience/ModAssembly/*.json. Each takes one of
//               the configured attach-point keywords (MA_AP_nn can be dynamic).
//   effects     one property of one loaded OMOD, from any plugin. Id =
//               "<OMOD EditorID>#<index>", so it survives load-order changes and
//               needs no patch between mods. Resolved from the live form each time.
//   assemblies  a named list of effect ids (the reusable blueprint).
//   recipes     what an assembly costs to apply, declared in the same JSON files.
//
// Bind creates an OMOD keyed by assembly id through DynamicForms. The
// engine attaches that form with AttachModToInventoryItem. Old numbered
// bindings still use their original plugin records. Dynamic form identities
// and assembly recipes are restored from matching per-save sidecars.
//
// Threads: every call takes the module lock. Bind() writes a slot mod's
// property list; call it from the main thread or a Papyrus native.

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace RE
{
	class TESForm;
	class TESObjectREFR;
	class ExtraDataList;
}

namespace SFCF::ModAssembly
{
	enum class Target : std::uint8_t
	{
		kNone,
		kWeapon,
		kArmor,
		kOther,  // NPC, flora, ship: listed, not usable in an assembly
	};

	enum class EffectState : std::uint8_t
	{
		kActive,   // source loaded and learned
		kLocked,   // source loaded, not learned by this character (imported blueprint)
		kMissing,  // source mod not loaded, or the property is gone from it
	};

	struct EffectInfo
	{
		std::string id;
		std::string label;     // "Advanced Receiver: WDMG"
		std::string category;  // EditorID of the source mod's attach point
		Target      target{ Target::kNone };
		EffectState state{ EffectState::kMissing };
	};

	// Reason for the last refused call on this thread ("" when it succeeded).
	[[nodiscard]] std::string LastError();

	// --- effects -----------------------------------------------------------
	// Learns every usable property of an OMOD. Returns how many were new.
	std::size_t LearnFromMod(RE::TESForm* a_omod);
	// Learns from every mod attached to the stacks of a_item in a_holder's inventory.
	std::size_t LearnFromItem(RE::TESObjectREFR* a_holder, RE::TESForm* a_item);
	// Teaches an effect declared in a config file by its id (quest rewards, books).
	bool LearnEffect(std::string_view a_effect);
	[[nodiscard]] std::vector<EffectInfo> LearnedEffects();
	[[nodiscard]] EffectInfo              Effect(std::string_view a_id);

	// --- assemblies --------------------------------------------------------
	// New empty assembly; returns its id, "" when refused.
	std::string Create(std::string_view a_name, std::string_view a_slot = {});
	bool        Rename(std::string_view a_assembly, std::string_view a_name);
	bool        Delete(std::string_view a_assembly);
	std::string Duplicate(std::string_view a_assembly, std::string_view a_name);
	bool        AddEffect(std::string_view a_assembly, std::string_view a_effect);
	bool        RemoveEffect(std::string_view a_assembly, std::string_view a_effect);
	// a_index picks one of the slot's attach points when it holds more than one
	// assembly per item (two "rune" slots: index 0 and 1).
	bool        SetSlot(std::string_view a_assembly, std::string_view a_slot, int a_index = 0);

	[[nodiscard]] std::vector<std::string> Assemblies();
	[[nodiscard]] std::string              NameOf(std::string_view a_assembly);
	[[nodiscard]] std::vector<EffectInfo>  EffectsOf(std::string_view a_assembly);
	// "ok", "degraded" (some effects missing or locked), "empty" (none usable), "unknown".
	[[nodiscard]] std::string StatusOf(std::string_view a_assembly);

	// Blueprints: %LOCALAPPDATA%/MadScience/ModAssembly/Blueprints/<file>.json.
	bool        Export(std::string_view a_assembly, std::string_view a_file);
	std::string Import(std::string_view a_file);

	// --- applying ----------------------------------------------------------
	// The slot mod (an OMOD form) carrying the assembly, filled and ready to
	// attach. Null on creation failure or when no usable effects remain.
	[[nodiscard]] RE::TESForm* Bind(std::string_view a_assembly);
	// Records that a_item in a_holder now carries the assembly (after the attach).
	void NoteApplied(std::string_view a_assembly, RE::TESObjectREFR* a_holder, RE::TESForm* a_item);
	void NoteRemoved(std::string_view a_assembly, RE::TESObjectREFR* a_holder, RE::TESForm* a_item);
	// Assembly carried by a slot mod, "" when it is not one of ours / unbound.
	// Fail closed if even one entry of the stack cannot be decoded.
	[[nodiscard]] bool ReadAttachments(RE::ExtraDataList* extra, std::vector<RE::TESForm*>& out);
	[[nodiscard]] std::string AssemblyOfMod(const RE::TESForm* a_omod);

	struct Instance
	{
		std::string   assembly;
		std::uint32_t holder{ 0 };  // reference FormID
		std::uint32_t item{ 0 };    // base FormID, 0 when its plugin is gone
		std::string   itemKey;      // EditorID, or the FormID as text
	};
	[[nodiscard]] std::vector<Instance> Instances();
	// True after a load or an edit changed what a slot mod holds: the script
	// re-attaches the instances (RefreshPlayer) and then calls ClearRefresh().
	[[nodiscard]] bool NeedsRefresh();
	void               ClearRefresh();

	// Recipe cost of applying the assembly: (item form, count) rows.
	struct Cost
	{
		RE::TESForm*  item{ nullptr };
		std::uint32_t count{ 0 };
	};
	[[nodiscard]] std::vector<Cost> CostOf(std::string_view a_assembly, bool strict = false);

	// --- balance -----------------------------------------------------------
	// Strength of an effect: where its number stands among the same property on
	// every loaded object mod (1 weakest .. 5 strongest by default), times the
	// multipliers a config gives its property or source mod. An enchantment's
	// power is the sum; the rank's budget caps it.
	[[nodiscard]] float EffectStrength(std::string_view a_effect);
	[[nodiscard]] float AssemblyPower(std::string_view a_assembly);
	[[nodiscard]] float PowerBudget();

	// Read a derived declared value directly from the character's worn armor.
	// No saved delta; inventory copies and weapon mods cannot contribute.
	[[nodiscard]] float EquippedDerivedValue(RE::TESObjectREFR* wearer, std::string_view value);

	// --- progression -------------------------------------------------------
	[[nodiscard]] std::uint32_t Rank();
	[[nodiscard]] float         Experience();
	void                        AddExperience(float a_amount);

	// --- UI (the Enchanting tab of the F7 view) ----------------------------
	// Everything the screen shows as one JSON text: rank, slots, learned
	// effects, assemblies, and the weapons and armor the player carries.
	[[nodiscard]] std::string UiState();
	// Item of the state's "items" list by its key.
	[[nodiscard]] RE::TESForm* UiItem(std::string_view a_key);
	// Message of the last screen action, shown once ("" = it worked).
	void UiSetResult(std::string_view a_text);

	// --- lifecycle (main.cpp) ---------------------------------------------
	void Install();  // kPostDataLoad, after EditorIDIndex
	void RegisterPapyrus();
	void Dump();
}
