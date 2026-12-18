#pragma once

#include "SpellGrid.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace ARC::Templates
{
	struct Entry
	{
		std::string              id;
		std::string              name;
		std::string              description;
		std::string              author;
		std::string              source;  // "mod" or "personal"
		std::vector<std::string> tags;
		std::string              path;
		std::string              capsLine;
		bool                     fusion{ false };
		std::string              fusionLine;
		bool                     hasAutoLoad{ false };
		std::vector<std::string> autoZones;
		std::vector<std::string> autoSuits;
		std::vector<std::string> autoSchools;
		std::string              autoLoadLine;
	};

	struct ApplyResult
	{
		bool                     ok{ false };
		std::string              error;
		std::vector<std::string> warnings;
	};

	void Init();

	void ReloadModTemplates();

	[[nodiscard]] std::vector<Entry> List(bool a_modOnly = false, bool a_personalOnly = false);

	[[nodiscard]] ApplyResult Apply(const std::string& a_id, bool a_personal);
	[[nodiscard]] ApplyResult ApplyFile(const std::filesystem::path& a_path);
	[[nodiscard]] ApplyResult ApplyLayout(const Grid::LayoutSnapshot& a_layout);

	// Kit string: compact JSON, or a template id (`npc`, `personal:foo`).
	// Decode does not touch the player hex.
	[[nodiscard]] std::string EncodeLayout(
		const Grid::LayoutSnapshot& a_layout,
		std::string_view            a_id = "kit");
	[[nodiscard]] std::string EncodeCurrent();
	[[nodiscard]] ApplyResult DecodeKit(std::string_view a_kit, Grid::LayoutSnapshot& a_out);
	[[nodiscard]] ApplyResult PeekTemplate(
		const std::string&       a_id,
		bool                     a_personal,
		Grid::LayoutSnapshot&    a_out);

	[[nodiscard]] ApplyResult SavePersonal(
		const std::string& a_name,
		const std::string& a_description = {},
		const std::string& a_author      = {},
		bool               a_fusion      = false);
	[[nodiscard]] ApplyResult SavePersonalFromLayout(
		const std::string&          a_name,
		const std::string&          a_description,
		const Grid::LayoutSnapshot& a_layout,
		const std::string&          a_author = {},
		bool                        a_fusion = false);

	void RefreshSuggestions();
	[[nodiscard]] std::vector<Entry> ListSuggested();
	[[nodiscard]] ApplyResult ApplySuggested(const std::string& a_id);
	[[nodiscard]] ApplyResult KeepSuggested(const std::string& a_id);

	bool DeletePersonal(const std::string& a_name);

	// Rewrites a personal file under a new display name (and slug id).
	// Returns false when asOld is missing or asNew is empty.
	bool RenamePersonal(const std::string& a_old, const std::string& a_new);

	void AutoSaveCurrent();
	bool AutoLoadCurrent();

	// Per-character sidecar. SFSE has no cosave blob, so the live 8-bank
	// grid + fusion partner live in
	// %LOCALAPPDATA%/ArcaneConduit/Saves/{playerID hex}/.
	// current_layout.json is the working copy; a named {save}.json is
	// written on each successful save so loading that save restores the
	// matching layout rather than whatever the character last played.
	void FlushSession();
	void SnapshotSession();
	bool RestoreSession();

	// The same per-character folder and current save name, for other
	// sidecars (Brewing). Empty when no character / save is known yet.
	[[nodiscard]] std::filesystem::path CharacterFolder();
	[[nodiscard]] std::string           CurrentSaveName();
	void ResetSessionGate();

	void Tick(float a_seconds);

	void PollAutoLoad(float a_seconds);
	void ResetAutoLoad();
	[[nodiscard]] std::string DominantSchool();

	// Combat apply slots. Keys come from [TemplateHotkeys]; which template sits
	// on each slot is bound from the template UI and stored next to personal
	// templates. a_slot is 0 .. Config::kTemplateHotkeySlots-1.
	[[nodiscard]] std::size_t      HotkeyCount();
	[[nodiscard]] std::uint32_t    HotkeyCode(std::size_t a_slot);
	[[nodiscard]] std::string      HotkeyLabel(std::size_t a_slot);
	[[nodiscard]] std::string      HotkeyId(std::size_t a_slot);
	[[nodiscard]] std::string      HotkeyName(std::size_t a_slot);
	[[nodiscard]] bool             HotkeyPersonal(std::size_t a_slot);
	bool SetHotkey(std::size_t a_slot, const std::string& a_id, bool a_personal);
	bool ClearHotkey(std::size_t a_slot);

	// Share: Export copies a personal JSON into %LOCALAPPDATA%/ArcaneConduit/Export/.
	// ImportDropped adopts files from Import/ (and rescans Templates/ for drops).
	// Folder kind: 0 personal, 1 export, 2 import.
	[[nodiscard]] ApplyResult ExportPersonal(const std::string& a_id);
	[[nodiscard]] ApplyResult ImportDropped();
	[[nodiscard]] std::string FolderPath(std::int32_t a_kind);
	bool OpenFolder(std::int32_t a_kind);
	[[nodiscard]] std::string LastSharePath();
}
