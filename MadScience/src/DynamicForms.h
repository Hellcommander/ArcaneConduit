#pragma once

#include <nlohmann/json.hpp>

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace RE
{
	class TESForm;
	enum class FormType;
}

namespace SFCF::DynamicForms
{
	// Base forms made while the game runs (Skyrim's "Dynamic Persistent
	// Forms" idea). Create() copies a base form into a new created (0xFF)
	// FormID; the owner keeps a JSON payload per form and re-applies it on
	// load through its ApplyFn. Records live in a per-character sidecar
	// (%LOCALAPPDATA%/MadScience/Saves/<player id>/dynforms_live.json) and a
	// copy per save (%LOCALAPPDATA%/MadScience/DynForms/<save stem>.json), like the other MadScience
	// sidecars: no SFSE cosave.
	//
	// Engine side: see DynamicFormsEngine.cpp (factory, FormID, copy).

	// Rewrites a form from its stored payload (name, effects, ...). Called
	// after Create() is restored on load. Return false to drop the record.
	//
	// It runs twice per load: once early (InEarlyRestore() is true), on the
	// save loader's thread before the save's inventories are read, where the
	// form only has to exist under its id; and once after the load on the
	// main thread. Do nothing that allocates through the engine in the early
	// call. The form object is reused within a session (so it still holds
	// what the last apply wrote) and is a new object after a relaunch.
	// Types without an engine Copy (OMOD) are never reset to the base: the
	// apply must write every field it owns.
	using ApplyFn = std::function<bool(RE::TESForm* a_form, const nlohmann::json& a_data)>;

	// True inside an ApplyFn called from the early (pre-load) restore.
	[[nodiscard]] bool InEarlyRestore();

	// kPostDataLoad: probes the engine functions, hooks save/load events.
	void Install();

	// False when the engine side failed its probe: callers keep their
	// fallback (e.g. Brewing's plugin slots).
	[[nodiscard]] bool Available();

	// MadScience.ini [DynamicForms] BrewingAlways: Brewing skips its plugin
	// slots (testing, or players who want no 64-recipe pool).
	[[nodiscard]] bool BrewingAlways();

	// Register before the first save load. a_owner is a short stable key
	// ("Brewing"). Records whose owner never registers are kept untouched.
	void RegisterOwner(std::string_view a_owner, ApplyFn a_apply);

	// Main-thread census hooks. A pin protects owner state not visible to
	// inventory/save scans. The second hook purges retired cache entries.
	using PinFn = std::function<bool(RE::TESForm*, std::string_view)>;
	// Report runtime links that the save does not serialize. Return false
	// when the graph cannot be inspected safely to defer this sweep.
	using LinksFn = std::function<bool(RE::TESForm*, const nlohmann::json&, std::vector<std::uint32_t>&)>;
	void RegisterLifetime(std::string_view owner, PinFn pinned, std::function<void()> prune = {}, LinksFn links = {},
		PinFn temporaryHold = {});  // veto retirement without resetting age on load
	void Touch(const RE::TESForm* form);

	// Factory creation. No donor, slot or caller-supplied ID. Owner initializes the form.
	[[nodiscard]] RE::TESForm* CreateNew(std::string_view owner, RE::FormType type, nlohmann::json data, std::string_view key);

	// New form copied from a_base. Reuses an unused form of the same owner
	// and base when one exists. Returns null on failure. Main thread only.
	// a_key (optional) names the record within its owner, like an EditorID in
	// a plugin: it is stored in the sidecar, survives relaunches, and a second
	// Create with the same key returns the existing form instead of a new one.
	[[nodiscard]] RE::TESForm* Create(std::string_view a_owner, RE::TESForm* a_base, nlohmann::json a_data = {},
		std::string_view a_key = {});

	// Named records (ESM-like). Find resolves an owner's key to its live form
	// (nullptr if none). On load all records are created first and owners
	// apply afterwards, so an ApplyFn may Find() records of any owner.
	[[nodiscard]] RE::TESForm* Find(std::string_view a_owner, std::string_view a_key);
	[[nodiscard]] std::string  KeyOf(const RE::TESForm* a_form);
	// Renames a record. False when the key names another live record of the
	// same owner. An empty key removes the name.
	bool SetKey(RE::TESForm* a_form, std::string_view a_key);

	// Replace the stored payload (call after changing the form).
	void SetData(RE::TESForm* a_form, nlohmann::json a_data);

	// Payload as stored, null json when not ours.
	[[nodiscard]] nlohmann::json Data(const RE::TESForm* a_form);

	// Stops persisting the form and parks it for reuse by Create(). The
	// caller removes copies from inventories first.
	bool Dispose(RE::TESForm* a_form);

	[[nodiscard]] bool IsDynamic(const RE::TESForm* a_form);
	[[nodiscard]] std::vector<RE::TESForm*> Owned(std::string_view a_owner);

	// Sidecar (also driven by the save/load sinks Install registers).
	void Flush();
	void Snapshot();
	void Restore();

	// SFSE kPreLoadGame (data = save name): rebuilds the save's forms with
	// their saved ids before the save's inventories are read. Restore()
	// after the load re-applies them (idempotent).
	void PreLoad(std::string_view a_saveName);

	// Console/log dump.
	void Dump();
}
