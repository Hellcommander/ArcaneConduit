#pragma once

// SFCF::DynamicAV: actor values without plugin records (docs/DYNAMIC_ACTOR_VALUES.md).
//
// Our own design on MadScience's systems. It is NOT a port of the Skyrim mod
// Actor Value Generator: nobody working on this module may open that mod's
// source (GPL), and nothing here is copied from it.
//
// One handle space covers two kinds of value:
//   plugin AVIFs   resolved by EditorID (EditorIDIndex), read and written
//                  through the engine's ActorValueOwner calls;
//   dynamic values declared in JSON (Data/SFSE/Plugins/MadScience/ActorValues/*.json)
//                  or by C++ modules. Stored ones keep base / modifier /
//                  damage per reference; functional ones are a formula or a
//                  native evaluator, computed when read; exclusive ones are
//                  stored for the player and computed for everyone else.
//
// Stored values and dynamic form lists persist in a per-save sidecar
// (%LOCALAPPDATA%/MadScience/DynAV/<save stem>.json), never in the save or
// the SFSE cosave. Rows of values no longer declared are kept and written
// back, so removing a declaration file loses nothing.
//
// Threads: stored values and lists may be read from any thread. Functional
// values, plugin AVIFs and every write go through the engine or the Bus and
// belong on the main thread.
//
// Bus topic (SFCF::Bus): Actor.Value.Changed  form = reference FormID,
// value = handle, x = new value, y = old value, text = value name. Published
// for dynamic stored values only (functional ones have no change moment).

#include <cstdint>
#include <functional>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace RE
{
	class TESObjectREFR;
}

namespace SFCF::DynamicAV
{
	using Handle = std::uint32_t;
	inline constexpr Handle kNone = 0;

	enum class Kind : std::uint8_t
	{
		kNone,
		kPlugin,      // an AVIF record
		kStored,      // per-reference base / modifier / damage
		kFunctional,  // formula or native evaluator
		kExclusive,   // stored for the player, functional for everyone else
	};

	inline constexpr float kUnset = std::numeric_limits<float>::quiet_NaN();

	struct Declaration
	{
		std::string name;
		Kind        kind{ Kind::kStored };
		float       defaultValue{ 0.0f };
		float       minValue{ kUnset };  // clamps the current value (NaN = none)
		float       maxValue{ kUnset };
		float       regenRate{ 0.0f };   // damage healed per second (0 = none)
		float       regenDelay{ 0.0f };  // seconds after the last damage before regen starts
		std::string formula;             // functional / exclusive (NPC side)
		std::string evaluator;           // or a native evaluator by name
		// Scope: all must hold, empty = no limit.
		std::vector<std::string> requiresPlugins;  // skipped when one is not loaded
		std::string              keyword;          // actor (NPC or race) keyword EditorID
		std::string              list;             // reference or its base in this dynamic list
		bool                     persist{ true };
		std::string              source;  // file or module, for the log
	};

	// Native evaluator: subject (may be null) and numeric arguments.
	using Evaluator = std::function<float(RE::TESObjectREFR* a_subject, std::span<const float> a_args)>;
	// Optional setter that makes a functional value writable.
	using Setter = std::function<bool(RE::TESObjectREFR* a_subject, float a_value)>;

	// --- names -------------------------------------------------------------
	// Dynamic values and AVIF EditorIDs, case-insensitive. kNone when unknown.
	[[nodiscard]] Handle           Find(std::string_view a_name);
	[[nodiscard]] std::string_view NameOf(Handle a_handle);  // as declared; empty when unknown
	[[nodiscard]] Kind             KindOf(Handle a_handle);
	[[nodiscard]] bool             AppliesTo(RE::TESObjectREFR* a_ref, Handle a_handle);

	// --- values ------------------------------------------------------------
	// Out-of-scope or unknown: Get returns the declared default (0 for unknown),
	// writes return false.
	[[nodiscard]] float Get(RE::TESObjectREFR* a_ref, Handle a_handle);
	[[nodiscard]] float GetBase(RE::TESObjectREFR* a_ref, Handle a_handle);
	bool                Set(RE::TESObjectREFR* a_ref, Handle a_handle, float a_value);     // base value
	bool                Mod(RE::TESObjectREFR* a_ref, Handle a_handle, float a_delta);     // permanent modifier
	bool                Damage(RE::TESObjectREFR* a_ref, Handle a_handle, float a_amount); // a_amount > 0
	// Check and debit within one stored-value write. Output is unchanged on failure.
	[[nodiscard]] bool TrySpendStored(RE::TESObjectREFR* ref, Handle handle, float amount, float& before);
	bool                Restore(RE::TESObjectREFR* a_ref, Handle a_handle, float a_amount);

	// --- registration ------------------------------------------------------
	// Declare or replace a dynamic value. False (and a_error) when invalid, when
	// the name is a plugin AVIF, or when a required plugin is missing.
	bool Declare(const Declaration& a_decl, std::string* a_error = nullptr);
	// Same schema as the files: { "values": [...], "lists": [...] }.
	std::size_t DeclareJson(std::string_view a_text, std::string_view a_source, std::string* a_error = nullptr);

	void RegisterEvaluator(std::string_view a_name, Evaluator a_fn);
	[[nodiscard]] bool HasEvaluator(std::string_view a_name);
	// Used by formulas: false in a_found when nothing is registered under the name.
	[[nodiscard]] float CallEvaluator(std::string_view a_name, RE::TESObjectREFR* a_subject, std::span<const float> a_args, bool& a_found);
	bool                SetSetter(std::string_view a_valueName, Setter a_fn);

	// --- dynamic form lists -----------------------------------------------
	// Named runtime lists of FormIDs, free of plugin load order and FLST size.
	// Created on first add; persisted per save like stored values.
	bool                       ListAdd(std::string_view a_list, std::uint32_t a_formID);
	bool                       ListRemove(std::string_view a_list, std::uint32_t a_formID);
	[[nodiscard]] bool         ListHas(std::string_view a_list, std::uint32_t a_formID);
	[[nodiscard]] std::size_t  ListCount(std::string_view a_list);
	[[nodiscard]] std::uint32_t ListAt(std::string_view a_list, std::size_t a_index);  // 0 past the end
	void                       ListClear(std::string_view a_list);

	// --- lifecycle (main.cpp) ---------------------------------------------
	void Install();  // kPostDataLoad, after EditorIDIndex and Bus
	void OnPreLoadGame(std::string_view a_saveName);
	void OnPostLoadGame();
	void OnPreSaveGame(std::string_view a_saveName);
	void Dump();

	// Papyrus natives (script arc_dynav). Safe to call more than once.
	void RegisterPapyrus();
}
