#pragma once

#include <nlohmann/json.hpp>

#include <functional>
#include <string_view>

namespace SFCF::SaveSidecar
{
	// Shared per-save store. A module registers a section; its data is
	// written next to every save and handed back when that exact save is
	// loaded. A save that has no data for the section (made before the
	// module existed, made without the mod, another character's save that
	// happens to have the same file name) gives nullptr, and the module must
	// then drop whatever it holds from the previous game.
	//
	// Storage: the "shared" object of DynamicForms' per-save sidecar
	// (%LOCALAPPDATA%/MadScience/DynForms/<save name>.json). That file is
	// bound to its save by the save file's size and checksum, so a sidecar
	// left over from an older save of the same name is never applied.
	// Needs [DynamicForms] Enabled=true (it drives the save/load events).
	// A new game started without loading a save does not call a_load.

	// Called when a save starts and again when it is done; may run off the
	// main thread, so return a copy of plain data. Return a null json to
	// store nothing.
	using SaveFn = std::function<nlohmann::json()>;

	// Called on the main thread after every load, also when the same save is
	// restored twice in a row (be idempotent). a_data is nullptr when the
	// loaded save has nothing for this section: reset to empty.
	using LoadFn = std::function<void(const nlohmann::json* a_data)>;

	// a_key: short stable name ("Rift", "ModAssembly"). Register before the
	// first load (data load is fine).
	void Register(std::string_view a_key, SaveFn a_save, LoadFn a_load);

	// ---- driven by DynamicForms ----
	[[nodiscard]] nlohmann::json Collect();
	// a_shared: the loaded save's "shared" object, nullptr when it has none.
	void Deliver(const nlohmann::json* a_shared);
}
