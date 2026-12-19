#include "Templates.h"

#include <Windows.h>
#include <shellapi.h>

#include "Config.h"
#include "Conduit.h"
#include "Construct.h"
#include "DualCast.h"
#include "Essence.h"
#include "Input.h"
#include "LiveProjectile.h"
#include "SpellGrid.h"
#include "SpellCraft.h"
#include "SpellDB.h"
#include "Spells.h"

#include "Util/Jobs.h"

#include "RE/B/BGSSaveLoad.h"
#include "RE/B/BSFixedString.h"
#include "RE/U/UI.h"

#include "REX/LOG.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <exception>
#include <filesystem>
#include <format>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ARC::Templates
{
	namespace fs = std::filesystem;
	using json = nlohmann::json;

	namespace
	{
		constexpr int kSchemaVersion = 1;

		std::vector<Entry> g_mod;
		std::vector<Entry> g_personal;
		float              g_autosaveTimer{ 0.0f };
		bool               g_sessionReady{ false };
		std::size_t        g_writtenActive{ static_cast<std::size_t>(-1) };
		std::size_t        g_writtenStored{ static_cast<std::size_t>(-1) };

		struct HotkeySlot
		{
			std::string id;
			bool        personal{ false };
		};

		std::array<HotkeySlot, Config::kTemplateHotkeySlots> g_hotkeys{};
		std::string                                          g_lastSharePath;

		[[nodiscard]] std::string Slug(std::string a_text)
		{
			for (auto& c : a_text) {
				if (std::isspace(static_cast<unsigned char>(c))) {
					c = '_';
				} else {
					c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
				}
			}
			return a_text;
		}

		[[nodiscard]] fs::path PluginFolder()
		{
			wchar_t buf[MAX_PATH]{};
			HMODULE self = nullptr;
			if (!GetModuleHandleExW(
					GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
					reinterpret_cast<LPCWSTR>(&PluginFolder),
					&self)) {
				return {};
			}
			if (!GetModuleFileNameW(self, buf, MAX_PATH)) {
				return {};
			}
			return fs::path(buf).parent_path();
		}

		[[nodiscard]] fs::path DataRoot()
		{
			if (const char* local = std::getenv("LOCALAPPDATA")) {
				return fs::path(local) / "ArcaneConduit";
			}
			return PluginFolder() / "ArcaneConduit";
		}

		[[nodiscard]] fs::path ModTemplateRoot()
		{
			return PluginFolder() / "ArcaneConduit" / "Templates";
		}

		[[nodiscard]] fs::path PersonalRoot()
		{
			return DataRoot() / "Templates";
		}

		[[nodiscard]] fs::path ExportRoot()
		{
			return DataRoot() / "Export";
		}

		[[nodiscard]] fs::path ImportRoot()
		{
			return DataRoot() / "Import";
		}

		[[nodiscard]] fs::path LegacyAutoSavePath()
		{
			return DataRoot() / "current_layout.json";
		}

		[[nodiscard]] fs::path SavesRoot()
		{
			return DataRoot() / "Saves";
		}

		[[nodiscard]] std::uint64_t CurrentPlayerId()
		{
			auto* mgr = RE::BGSSaveLoadManager::GetSingleton();
			return mgr ? mgr->currentPlayerID : 0;
		}

		[[nodiscard]] std::string SanitizeStem(std::string_view a_raw)
		{
			std::string s{ a_raw };
			const auto  slash = s.find_last_of("\\/");
			if (slash != std::string::npos) {
				s.erase(0, slash + 1);
			}
			const auto dot = s.find_last_of('.');
			if (dot != std::string::npos && dot > 0) {
				s.erase(dot);
			}
			for (char& c : s) {
				const auto u = static_cast<unsigned char>(c);
				if (u < 32 || u == 127 || std::strchr("<>:\"/\\|?*", c) != nullptr) {
					c = '_';
				}
			}
			while (!s.empty() && (s.back() == ' ' || s.back() == '.')) {
				s.pop_back();
			}
			if (s.size() > 96) {
				s.resize(96);
			}
			return s;
		}

		[[nodiscard]] std::string CurrentSaveStem()
		{
			auto* mgr = RE::BGSSaveLoadManager::GetSingleton();
			if (!mgr || !mgr->mostRecentSaveGame) {
				return {};
			}
			return SanitizeStem(mgr->mostRecentSaveGame);
		}

		[[nodiscard]] fs::path CharacterDir()
		{
			const auto id = CurrentPlayerId();
			if (id == 0) {
				return {};
			}
			return SavesRoot() / std::format("{:016X}", id);
		}

		[[nodiscard]] fs::path SessionLivePath()
		{
			const auto dir = CharacterDir();
			if (dir.empty()) {
				return {};
			}
			return dir / "current_layout.json";
		}

		[[nodiscard]] fs::path SessionSnapshotPath()
		{
			const auto dir = CharacterDir();
			const auto stem = CurrentSaveStem();
			if (dir.empty() || stem.empty()) {
				return {};
			}
			return dir / (stem + ".json");
		}

		[[nodiscard]] fs::path HotkeysPath()
		{
			return DataRoot() / "hotkeys.json";
		}

		[[nodiscard]] std::int32_t FindByName(
			Grid::RuneType           a_type,
			const std::string&       a_key)
		{
			const auto& cfg = Config::Get();
			switch (a_type) {
			case Grid::RuneType::kForm:
				for (std::size_t i = 0; i < cfg.Forms().size(); ++i) {
					if (cfg.Forms()[i].displayName == a_key) {
						return static_cast<std::int32_t>(i);
					}
				}
				break;
			case Grid::RuneType::kElement:
				for (std::size_t i = 0; i < cfg.Elements().size(); ++i) {
					if (cfg.Elements()[i].displayName == a_key) {
						return static_cast<std::int32_t>(i);
					}
				}
				break;
			case Grid::RuneType::kModifier:
				for (std::size_t i = 0; i < cfg.Modifiers().size(); ++i) {
					if (cfg.Modifiers()[i].displayName == a_key) {
						return static_cast<std::int32_t>(i);
					}
				}
				break;
			case Grid::RuneType::kTrigger:
				for (std::size_t i = 0; i < cfg.Triggers().size(); ++i) {
					if (cfg.Triggers()[i].displayName == a_key) {
						return static_cast<std::int32_t>(i);
					}
				}
				break;
			default:
				break;
			}
			return -1;
		}

		// Stable rune id of a rune index (spell DB design): "form:<id>" from the
		// SPEL EditorID, "elem:/mod:/trig:<name>" for the others. Empty when the
		// index is out of range.
		[[nodiscard]] std::string RuneOf(Grid::RuneType a_type, std::int32_t a_index)
		{
			if (a_index < 0) {
				return {};
			}
			const auto& cfg = Config::Get();
			const auto  i = static_cast<std::size_t>(a_index);
			switch (a_type) {
			case Grid::RuneType::kForm:
				return i < cfg.Forms().size() ? SpellDB::FormRune(cfg.Forms()[i].spellEditorID) : std::string{};
			case Grid::RuneType::kElement:
				return i < cfg.Elements().size() ? SpellDB::ElementRune(cfg.Elements()[i].displayName) : std::string{};
			case Grid::RuneType::kModifier:
				return i < cfg.Modifiers().size() ? SpellDB::ModifierRune(cfg.Modifiers()[i].displayName) : std::string{};
			case Grid::RuneType::kTrigger:
				return i < cfg.Triggers().size() ? SpellDB::TriggerRune(cfg.Triggers()[i].displayName) : std::string{};
			default:
				return {};
			}
		}

		[[nodiscard]] std::size_t SavedRuneCount(Grid::RuneType a_type)
		{
			const auto& cfg = Config::Get();
			switch (a_type) {
			case Grid::RuneType::kForm:
				return cfg.Forms().size();
			case Grid::RuneType::kElement:
				return cfg.Elements().size();
			case Grid::RuneType::kModifier:
				return cfg.Modifiers().size();
			case Grid::RuneType::kTrigger:
				return cfg.Triggers().size();
			default:
				return 0;
			}
		}

		[[nodiscard]] std::int32_t FindByRune(Grid::RuneType a_type, const std::string& a_rune)
		{
			if (a_rune.empty()) {
				return -1;
			}
			const auto n = SavedRuneCount(a_type);
			for (std::size_t i = 0; i < n; ++i) {
				if (RuneOf(a_type, static_cast<std::int32_t>(i)) == a_rune) {
					return static_cast<std::int32_t>(i);
				}
			}
			return -1;
		}

		// More than one rune of this type carries the display name. 14 spell
		// names do (three "Chain Lightning" rows ...), so a saved name alone
		// cannot say which one the player placed.
		[[nodiscard]] bool NameIsAmbiguous(Grid::RuneType a_type, const std::string& a_key)
		{
			if (a_type != Grid::RuneType::kForm) {
				return false;
			}
			std::size_t hits = 0;
			for (const auto& f : Config::Get().Forms()) {
				hits += f.displayName == a_key ? 1 : 0;
			}
			return hits > 1;
		}

		// Saved index -> current index. A form index from an older file is a
		// row of the [Spells] block it was saved with: the spell DB's
		// legacyForms table names the rune of that row.
		[[nodiscard]] std::int32_t FromSavedIndex(Grid::RuneType a_type, std::int32_t a_index)
		{
			if (a_type == Grid::RuneType::kForm && a_index >= 0) {
				const auto rune = SpellDB::LegacyFormRune(static_cast<std::size_t>(a_index));
				if (!rune.empty()) {
					return FindByRune(a_type, rune);
				}
			}
			return a_index;
		}

		// Cell/relay -> current rune index: rune id first, then the display
		// name when it is unique, then the saved index (through legacyForms).
		// -1 with a warning when none of them names a rune this build has.
		[[nodiscard]] std::int32_t ResolveSaved(
			const json&               a_node,
			Grid::RuneType            a_type,
			std::vector<std::string>& a_warnings)
		{
			const auto index = a_node.value("index", -1);
			if (const auto it = a_node.find("rune"); it != a_node.end() && it->is_string()) {
				const auto rune = it->get<std::string>();
				if (const auto found = FindByRune(a_type, rune); found >= 0) {
					return found;
				}
				a_warnings.push_back("missing rune: " + rune);
				return -1;
			}
			if (const auto it = a_node.find("key"); it != a_node.end() && it->is_string()) {
				const auto key = it->get<std::string>();
				if (!NameIsAmbiguous(a_type, key)) {
					const auto found = FindByName(a_type, key);
					if (found < 0) {
						a_warnings.push_back("missing rune: " + key);
					}
					return found;
				}
				// Ambiguous name: the saved index decides, and must agree with it.
				const auto found = FromSavedIndex(a_type, index);
				const auto& forms = Config::Get().Forms();
				if (found >= 0 && static_cast<std::size_t>(found) < forms.size() &&
				    forms[static_cast<std::size_t>(found)].displayName == key) {
					return found;
				}
				a_warnings.push_back("ambiguous rune name, took the first: " + key);
				return FindByName(a_type, key);
			}
			const auto found = FromSavedIndex(a_type, index);
			if (index >= 0 && (found < 0 || static_cast<std::size_t>(found) >= SavedRuneCount(a_type))) {
				a_warnings.push_back(std::format("missing rune index {}", index));
				return -1;
			}
			return found;
		}

		[[nodiscard]] json CellToJson(std::int32_t a_x, std::int32_t a_y, const Grid::Cell& a_cell)
		{
			json out{
				{ "x", a_x },
				{ "y", a_y },
				{ "type", static_cast<int>(a_cell.type) },
				{ "index", a_cell.index },
			};
            if (a_cell.type == Grid::RuneType::kForm && SpellCraft::IsScratchRecipe(a_cell.recipe)) {
                // Stable identity is the component recipe, never its incidental
                // grid routing index. Legacy scratch templates are migrated in read.
                out["rune"] = "craft:new";
                out["index"] = 0;
                out["recipe"] = a_cell.recipe;
                return out;
            }
            if (a_cell.type == Grid::RuneType::kForm && !a_cell.recipe.empty()) {
                // An unavailable recipe is still player-authored data. Keep
                // it rather than saving a different, fallback preset.
                const auto rune = SpellCraft::RecipeRune(a_cell.recipe);
                out["rune"] = rune.empty() ? "craft:unavailable" : rune;
                out["recipe"] = a_cell.recipe;
                return out;
            }
			if (a_cell.type != Grid::RuneType::kEmpty && a_cell.index >= 0) {
				const auto& cfg = Config::Get();
				const auto  i = static_cast<std::size_t>(a_cell.index);
				switch (a_cell.type) {
				case Grid::RuneType::kForm:
					if (i < cfg.Forms().size()) {
						out["key"] = cfg.Forms()[i].displayName;
					}
					break;
				case Grid::RuneType::kElement:
					if (i < cfg.Elements().size()) {
						out["key"] = cfg.Elements()[i].displayName;
					}
					break;
				case Grid::RuneType::kModifier:
					if (i < cfg.Modifiers().size()) {
						out["key"] = cfg.Modifiers()[i].displayName;
					}
					break;
				case Grid::RuneType::kTrigger:
					if (i < cfg.Triggers().size()) {
						out["key"] = cfg.Triggers()[i].displayName;
					}
					break;
				default:
					break;
				}
				// Stable id (spell DB). Older plugins ignore the field and keep
				// reading key/index, so the schema version stays 1.
				if (!a_cell.recipe.empty()) out["recipe"] = a_cell.recipe;
                if (auto rune = RuneOf(a_cell.type, a_cell.index); !rune.empty()) {
					out["rune"] = std::move(rune);
				}
			}
			return out;
		}

		[[nodiscard]] json LayoutToJson(
			const Grid::LayoutSnapshot& a_layout,
			const std::string&          a_id,
			const std::string&          a_name,
			const std::string&          a_description,
			const std::string&          a_author,
			const std::vector<std::string>& a_tags)
		{
			json banks = json::array();
			for (std::size_t b = 0; b < Grid::kBankCount; ++b) {
				json cells = json::array();
				const auto& bank = a_layout.banks[b];
				for (std::size_t i = 0; i < bank.size(); ++i) {
					const auto& cell = bank[i];
					if (cell.type == Grid::RuneType::kEmpty) {
						continue;
					}
					const auto x = static_cast<std::int32_t>(i % a_layout.width);
					const auto y = static_cast<std::int32_t>(i / a_layout.width);
					cells.push_back(CellToJson(x, y, cell));
				}
				// Relay nodes on the links between sockets. Written only when a
				// bank has some, so older readers see the same file as before.
				json relays = json::array();
				const auto& rbank = a_layout.relays[b];
				for (std::size_t slot = 0; slot < rbank.size(); ++slot) {
					const auto& relay = rbank[slot];
					std::int32_t x1, y1, x2, y2;
					if (relay.type == Grid::RuneType::kEmpty || !Grid::RelayEnds(slot, x1, y1, x2, y2)) {
						continue;
					}
					auto node = CellToJson(x1, y1, relay);
					node["x2"] = x2;
					node["y2"] = y2;
					relays.push_back(std::move(node));
				}
				json bankDoc{
					{ "index", b },
					{ "cells", cells },
					{ "linkSeed", a_layout.linkSeeds[b] },
					{ "linkMode", a_layout.linkModes[b] },
					{ "weightSalt", a_layout.weightSalts[b] },
				};
				if (!relays.empty()) {
					bankDoc["relays"] = std::move(relays);
				}
				banks.push_back(std::move(bankDoc));
			}

			auto tags = a_tags;
			if (a_layout.fusion &&
			    std::find(tags.begin(), tags.end(), "fusion") == tags.end()) {
				tags.push_back("fusion");
			}

			auto stored = a_layout.storedBank;
			if (stored >= Grid::kBankCount) {
				stored = DualCast::Stored();
			}

			json doc{
				{ "schema", "arcane-conduit-template" },
				{ "version", kSchemaVersion },
				{ "id", a_id },
				{ "name", a_name },
				{ "description", a_description },
				{ "author", a_author },
				{ "tags", tags },
				{ "width", a_layout.width },
				{ "height", a_layout.height },
				{ "activeBank", a_layout.activeBank },
				{ "storedBank", stored },
				{ "banks", banks },
			};
			if (a_layout.fusion) {
				doc["fusion"] = true;
			}

			const auto caps = Grid::MeasureCaps(a_layout);
			doc["caps"] = {
				{ "capacity", caps.capacity },
				{ "essence", caps.essence },
				{ "instability", caps.instability },
				{ "triggerCapacity", caps.triggerCapacity },
				{ "durability", caps.durability },
				{ "energy", 0.0f },
				{ "arcane", caps.arcane },
			};
			return doc;
		}

		void WarnIgnoredResourceFields(const json& a_doc, std::vector<std::string>& a_warn)
		{
			static constexpr std::string_view kGrants[] = {
				"essence",
				"durability",
				"energy",
				"potential",
				"arcane",
				"heat",
				"charge",
				"resources",
				"maxEssence",
				"giveEssence",
			};
			for (const auto key : kGrants) {
				if (a_doc.contains(key)) {
					a_warn.push_back(
						std::string("ignored ") + std::string(key) +
						" (templates cannot grant resources)");
				}
			}
			if (a_doc.contains("caps") && a_doc["caps"].is_object()) {
				const auto& caps = a_doc["caps"];
				if (caps.contains("energy") && caps["energy"].is_number() &&
				    caps["energy"].get<float>() > 0.0f) {
					a_warn.push_back("ignored caps.energy (potential is not stored in a template)");
				}
			}
		}

		void WarnIgnoredCellResources(const json& a_cell, std::vector<std::string>& a_warn)
		{
			static constexpr std::string_view kGrants[] = {
				"capacity",
				"essence",
				"cost",
				"durability",
				"energy",
				"arcane",
				"potential",
				"instability",
			};
			for (const auto key : kGrants) {
				if (a_cell.contains(key)) {
					a_warn.push_back(
						std::string("ignored cell ") + std::string(key) +
						" (runes compile from the local catalog)");
				}
			}
		}

		void StripGrantFields(json& a_doc)
		{
			static constexpr std::string_view kGrants[] = {
				"essence",
				"durability",
				"energy",
				"potential",
				"arcane",
				"heat",
				"charge",
				"resources",
				"maxEssence",
				"giveEssence",
			};
			for (const auto key : kGrants) {
				a_doc.erase(std::string{ key });
			}
		}

		void WriteMeasuredCaps(json& a_doc, const Grid::LayoutSnapshot& a_layout)
		{
			const auto caps = Grid::MeasureCaps(a_layout);
			a_doc["caps"] = {
				{ "capacity", caps.capacity },
				{ "essence", caps.essence },
				{ "instability", caps.instability },
				{ "triggerCapacity", caps.triggerCapacity },
				{ "durability", caps.durability },
				{ "energy", 0.0f },
				{ "arcane", caps.arcane },
			};
		}

		[[nodiscard]] std::string FusionLineFor(const Grid::LayoutSnapshot& a_layout)
		{
			if (!a_layout.fusion) {
				return {};
			}
			const auto live = a_layout.activeBank < Grid::kBankCount ? a_layout.activeBank : 0;
			const auto stored = a_layout.storedBank;
			if (stored >= Grid::kBankCount) {
				return "fuse pair has no Grid B";
			}
			if (stored == live) {
				return "fuse pair Grid A and Grid B are the same bank";
			}
			const auto fused = DualCast::Mutate(
				Grid::CompileLayoutBank(a_layout, live),
				Grid::CompileLayoutBank(a_layout, stored),
				a_layout.banks[live],
				a_layout.banks[stored]);
			if (!fused.valid) {
				return fused.error;
			}
			return Grid::Describe(fused);
		}

		[[nodiscard]] std::string CapsLineFor(const Grid::LayoutSnapshot& a_layout)
		{
			auto line = Grid::DescribeCaps(Grid::MeasureCaps(a_layout));
			if (!a_layout.fusion) {
				return line;
			}
			const auto live = a_layout.activeBank < Grid::kBankCount ? a_layout.activeBank : 0;
			const auto stored = a_layout.storedBank;
			if (stored >= Grid::kBankCount || stored == live) {
				return line.empty() ? std::string{ "fuse pair" } : line + " · fuse pair";
			}
			const auto fused = DualCast::Mutate(
				Grid::CompileLayoutBank(a_layout, live),
				Grid::CompileLayoutBank(a_layout, stored),
				a_layout.banks[live],
				a_layout.banks[stored]);
			if (fused.valid) {
				const auto extra = std::format("fuse pair · {:.0f} fused cap", fused.capacity);
				return line.empty() ? extra : line + " · " + extra;
			}
			return line.empty() ? std::string{ "fuse pair" } : line + " · fuse pair";
		}

		void FillEntryLayoutMeta(Entry& a_entry, const Grid::LayoutSnapshot& a_layout)
		{
			a_entry.fusion = a_layout.fusion;
			a_entry.fusionLine = FusionLineFor(a_layout);
			a_entry.capsLine = CapsLineFor(a_layout);
		}

		void ReadStringList(const json& a_node, const char* a_key, std::vector<std::string>& a_out)
		{
			if (!a_node.contains(a_key)) {
				return;
			}
			if (a_node[a_key].is_string()) {
				a_out.push_back(a_node[a_key].get<std::string>());
				return;
			}
			if (!a_node[a_key].is_array()) {
				return;
			}
			for (const auto& item : a_node[a_key]) {
				if (item.is_string()) {
					a_out.push_back(item.get<std::string>());
				}
			}
		}

		void ParseAutoLoad(const json& a_doc, Entry& a_entry)
		{
			a_entry.autoZones.clear();
			a_entry.autoSuits.clear();
			a_entry.autoSchools.clear();
			a_entry.autoLoadLine.clear();
			a_entry.hasAutoLoad = false;
			if (!a_doc.contains("autoload") || !a_doc["autoload"].is_object()) {
				return;
			}
			const auto& al = a_doc["autoload"];
			ReadStringList(al, "zones", a_entry.autoZones);
			ReadStringList(al, "suits", a_entry.autoSuits);
			ReadStringList(al, "schools", a_entry.autoSchools);
			a_entry.hasAutoLoad =
				!a_entry.autoZones.empty() ||
				!a_entry.autoSuits.empty() ||
				!a_entry.autoSchools.empty();
			if (!a_entry.hasAutoLoad) {
				return;
			}
			std::string line = "auto";
			auto append = [&](const std::vector<std::string>& a_items) {
				for (const auto& item : a_items) {
					line += line == "auto" ? ": " : " · ";
					line += item;
				}
			};
			append(a_entry.autoZones);
			append(a_entry.autoSuits);
			append(a_entry.autoSchools);
			a_entry.autoLoadLine = std::move(line);
		}

		void WarnFusion(const Grid::LayoutSnapshot& a_layout, std::vector<std::string>& a_warn)
		{
			if (!a_layout.fusion) {
				return;
			}
			const auto live = a_layout.activeBank < Grid::kBankCount ? a_layout.activeBank : 0;
			const auto stored = a_layout.storedBank;
			std::string aimed = "fuse pair aimed (Grid A " + std::to_string(live + 1) + " / Grid B ";
			aimed += stored < Grid::kBankCount ? std::to_string(stored + 1) : std::string{ "unset" };
			aimed += "); hold the fuse modifier to mutate — apply does not hold it";
			a_warn.push_back(std::move(aimed));
			if (stored >= Grid::kBankCount) {
				a_warn.push_back("fuse pair has no stored bank (Grid B)");
				return;
			}
			if (stored == live) {
				a_warn.push_back("fuse pair Grid A and Grid B are the same bank");
				return;
			}
			const auto fused = DualCast::Mutate(
				Grid::CompileLayoutBank(a_layout, live),
				Grid::CompileLayoutBank(a_layout, stored),
				a_layout.banks[live],
				a_layout.banks[stored]);
			if (!fused.valid) {
				a_warn.push_back(fused.error);
			}
		}

		[[nodiscard]] bool DocMarksFusion(const json& a_doc)
		{
			if (a_doc.value("fusion", false)) {
				return true;
			}
			if (a_doc.contains("tags") && a_doc["tags"].is_array()) {
				for (const auto& tag : a_doc["tags"]) {
					if (tag.is_string() && tag.get<std::string>() == "fusion") {
						return true;
					}
				}
			}
			return false;
		}

		[[nodiscard]] ApplyResult ParseLayout(
			const json&              a_doc,
			Grid::LayoutSnapshot&    a_out,
			std::vector<std::string> a_warn)
		{
			ApplyResult result;
			result.warnings = std::move(a_warn);
			WarnIgnoredResourceFields(a_doc, result.warnings);

			if (!a_doc.contains("schema") ||
			    a_doc["schema"].get<std::string>() != "arcane-conduit-template") {
				result.error = "not an arcane-conduit template";
				return result;
			}

			const int version = a_doc.value("version", 0);
			if (version > kSchemaVersion) {
				result.error = "template version is newer than this plugin";
				return result;
			}

			a_out.width = a_doc.value("width", Grid::Width());
			a_out.height = a_doc.value("height", Grid::Height());
			a_out.activeBank = a_doc.value("activeBank", static_cast<std::size_t>(Grid::ActiveBank()));
			a_out.storedBank = static_cast<std::size_t>(-1);
			a_out.fusion = DocMarksFusion(a_doc);
			if (a_doc.contains("storedBank") && a_doc["storedBank"].is_number()) {
				a_out.storedBank = a_doc.value("storedBank", static_cast<std::size_t>(-1));
			}

			if (a_out.width != Grid::Width() || a_out.height != Grid::Height()) {
				result.error = "template grid size does not match the Conduit array";
				return result;
			}

			const auto cells = static_cast<std::size_t>(a_out.width) * static_cast<std::size_t>(a_out.height);
			for (auto& bank : a_out.banks) {
				bank.assign(cells, Grid::Cell{});
			}
			// Relays are slot-indexed against the live grid; a template of
			// another size is refused later anyway (CompileLayoutBank).
			const bool sameGrid = a_out.width == Grid::Width() && a_out.height == Grid::Height();
			for (auto& relays : a_out.relays) {
				relays.assign(sameGrid ? Grid::RelaySlots() : 0, Grid::Cell{});
			}

			if (!a_doc.contains("banks") || !a_doc["banks"].is_array()) {
				result.error = "template has no banks";
				return result;
			}

			for (const auto& bankNode : a_doc["banks"]) {
				const auto bankIdx = bankNode.value("index", 0u);
				if (bankIdx >= Grid::kBankCount) {
					result.warnings.push_back("skipped bank index out of range");
					continue;
				}
				if (!bankNode.contains("cells") || !bankNode["cells"].is_array()) {
					continue;
				}
				a_out.linkSeeds[bankIdx] = bankNode.value("linkSeed", 0u);
				a_out.linkModes[bankIdx] = static_cast<std::uint8_t>(
					bankNode.value("linkMode", 0));
				a_out.weightSalts[bankIdx] = bankNode.value("weightSalt", 0u);
				if (a_out.linkModes[bankIdx] > static_cast<std::uint8_t>(Grid::LinkageMode::kChaos)) {
					a_out.linkModes[bankIdx] = 0;
				}
				for (const auto& cellNode : bankNode["cells"]) {
					WarnIgnoredCellResources(cellNode, result.warnings);
					const auto x = cellNode.value("x", -1);
					const auto y = cellNode.value("y", -1);
					if (x < 0 || y < 0 ||
					    static_cast<std::uint32_t>(x) >= a_out.width ||
					    static_cast<std::uint32_t>(y) >= a_out.height) {
						result.warnings.push_back("skipped cell with invalid coordinates");
						continue;
					}

					const auto type = static_cast<Grid::RuneType>(cellNode.value("type", 0));
					if (type == Grid::RuneType::kEmpty) {
						continue;
					}
                    const auto flat = static_cast<std::size_t>(y) * a_out.width + static_cast<std::size_t>(x);
                    auto& cell = a_out.banks[bankIdx][flat];
                    const bool hasRecipe = type == Grid::RuneType::kForm && cellNode.contains("recipe");
                    if (hasRecipe) {
                        const auto& value = cellNode["recipe"];
                        auto raw = value.is_string() ? value.get<std::string>() : value.dump();
                        // Only distributed presets opt in. User exports contain the resolved recipe.
                        if (auto id = cellNode.find("preset"); id != cellNode.end() && id->is_string()) {
                            auto packed = SpellDB::DynamicPreset(id->get<std::string>());
                            if (!packed.empty()) raw = std::move(packed);
                        }
                        if (raw.empty()) raw = "[]";
                        const auto rune = SpellCraft::RecipeRune(raw);
                        const auto index = rune == "craft:new" ? 0 : (rune.empty() ? -1 : FindByRune(type, rune));
                        if (index >= 0) {
                            if (auto parsed = SpellCraft::Decode(raw, static_cast<std::size_t>(index))) {
                                cell = Grid::Cell{type, index, parsed->encoded};
                                continue;
                            }
                        }
                        // Keep it uncastable, with the exact recipe data, so a
                        // missing component cannot trigger an unrelated spell
                        // or make RestoreSession fall back to a different save.
                        cell = Grid::Cell{type, -1, std::move(raw)};
                        result.warnings.push_back("Unavailable crafted recipe retained; repair it before casting this bank.");
                        continue;
                    }
                    const auto index = ResolveSaved(cellNode, type, result.warnings);
                    if (index < 0) continue;
                    cell = Grid::Cell{type, index};

				}
				if (bankNode.contains("relays") && bankNode["relays"].is_array() && !a_out.relays[bankIdx].empty()) {
					for (const auto& relayNode : bankNode["relays"]) {
						WarnIgnoredCellResources(relayNode, result.warnings);
						const auto slot = Grid::RelaySlot(
							relayNode.value("x", -1),
							relayNode.value("y", -1),
							relayNode.value("x2", -1),
							relayNode.value("y2", -1));
						if (slot < 0) {
							result.warnings.push_back("skipped relay between cells that are not neighbours");
							continue;
						}
						const auto type = static_cast<Grid::RuneType>(relayNode.value("type", 0));
						auto       index = relayNode.value("index", -1);
						if (type == Grid::RuneType::kSeal) {
							a_out.relays[bankIdx][static_cast<std::size_t>(slot)] = Grid::Cell{ type, -1 };
							continue;
						}
						if (type == Grid::RuneType::kForm) {
							result.warnings.push_back("skipped a spell rune on a relay");
							continue;
						}
						if (type == Grid::RuneType::kEmpty) {
							continue;
						}
						index = ResolveSaved(relayNode, type, result.warnings);
						if (index < 0) {
							continue;
						}
						a_out.relays[bankIdx][static_cast<std::size_t>(slot)] = Grid::Cell{ type, index };
					}
				}
			}

			result.ok = true;
			return result;
		}

		[[nodiscard]] ApplyResult WriteJson(const fs::path& a_path, const json& a_doc)
		{
			ApplyResult result;
			std::error_code ec;
			fs::create_directories(a_path.parent_path(), ec);
			std::ofstream out(a_path);
			if (!out) {
				result.error = "could not write " + a_path.string();
				return result;
			}
			out << a_doc.dump(2);
			result.ok = true;
			return result;
		}

		[[nodiscard]] std::optional<json> ReadJson(const fs::path& a_path)
		{
			std::ifstream in(a_path);
			if (!in) {
				return std::nullopt;
			}
			try {
				return json::parse(in);
			} catch (const json::exception&) {
				return std::nullopt;
			}
		}

		void ScanFolder(const fs::path& a_root, const char* a_source, std::vector<Entry>& a_out)
		{
			if (!fs::is_directory(a_root)) {
				return;
			}
			for (const auto& file : fs::directory_iterator(a_root)) {
				if (!file.is_regular_file()) {
					continue;
				}
				if (file.path().extension() != ".json") {
					continue;
				}
				const auto doc = ReadJson(file.path());
				if (!doc) {
					continue;
				}
				Entry entry;
				entry.path = file.path().string();
				entry.source = a_source;
				entry.id = doc->value("id", Slug(file.path().stem().string()));
				entry.name = doc->value("name", file.path().stem().string());
				entry.description = doc->value("description", std::string{});
				entry.author = doc->value("author", std::string{});
				if (doc->contains("tags") && (*doc)["tags"].is_array()) {
					for (const auto& tag : (*doc)["tags"]) {
						if (tag.is_string()) {
							entry.tags.push_back(tag.get<std::string>());
						}
					}
				}
				Grid::LayoutSnapshot layout;
				if (ParseLayout(*doc, layout, {}).ok) {
					FillEntryLayoutMeta(entry, layout);
				}
				ParseAutoLoad(*doc, entry);
				a_out.push_back(std::move(entry));
			}
			std::sort(a_out.begin(), a_out.end(), [](const Entry& a, const Entry& b) {
				return a.name < b.name;
			});
		}

		[[nodiscard]] const Entry* FindEntry(const std::string& a_id, bool a_personal)
		{
			const auto& pool = a_personal ? g_personal : g_mod;
			for (const auto& entry : pool) {
				if (entry.id == a_id) {
					return &entry;
				}
			}
			return nullptr;
		}

		[[nodiscard]] bool PersonalIdTaken(const std::string& a_id)
		{
			if (FindEntry(a_id, true)) {
				return true;
			}
			std::error_code ec;
			return fs::exists(PersonalRoot() / (a_id + ".json"), ec);
		}

		[[nodiscard]] std::string UniquePersonalId(std::string a_base)
		{
			a_base = Slug(std::move(a_base));
			if (a_base.empty()) {
				a_base = "imported";
			}
			if (!PersonalIdTaken(a_base)) {
				return a_base;
			}
			for (int n = 2; n < 1000; ++n) {
				const auto id = a_base + "_" + std::to_string(n);
				if (!PersonalIdTaken(id)) {
					return id;
				}
			}
			return a_base + "_copy";
		}

		void RegisterPersonal(Entry a_entry)
		{
			g_personal.erase(
				std::remove_if(
					g_personal.begin(),
					g_personal.end(),
					[&](const Entry& e) { return e.id == a_entry.id; }),
				g_personal.end());
			g_personal.push_back(std::move(a_entry));
			std::sort(g_personal.begin(), g_personal.end(), [](const Entry& a, const Entry& b) {
				return a.name < b.name;
			});
		}

		[[nodiscard]] fs::path FolderForKind(std::int32_t a_kind)
		{
			switch (a_kind) {
			case 1:
				return ExportRoot();
			case 2:
				return ImportRoot();
			default:
				return PersonalRoot();
			}
		}

		[[nodiscard]] bool BlockingMenu()
		{
			auto* ui = RE::UI::GetSingleton();
			if (!ui) {
				return false;
			}
			static constexpr const char* kMenus[] = {
				"PauseMenu",
				"DialogueMenu",
				"ContainerMenu",
				"DataMenu",
				"LoadingMenu",
				"MessageBoxMenu",
				"WorkshopMenu",
				"MainMenu",
				"SpaceshipEditorMenu",
				"PhotoModeMenu"
			};
			for (const auto* name : kMenus) {
				if (ui->IsMenuOpen(RE::BSFixedString{ name })) {
					return true;
				}
			}
			return false;
		}

		void SaveHotkeys()
		{
			json doc;
			doc["slots"] = json::array();
			for (std::size_t i = 0; i < Config::kTemplateHotkeySlots; ++i) {
				doc["slots"].push_back({
					{ "id", g_hotkeys[i].id },
					{ "personal", g_hotkeys[i].personal },
				});
			}
			(void)WriteJson(HotkeysPath(), doc);
		}

		void LoadHotkeysFromConfig()
		{
			const auto& cfg = Config::Get();
			for (std::size_t i = 0; i < Config::kTemplateHotkeySlots; ++i) {
				g_hotkeys[i].id = cfg.TemplateHotkeyId(i);
				g_hotkeys[i].personal = cfg.TemplateHotkeyPersonal(i);
			}
		}

		void LoadHotkeysOverride()
		{
			const auto doc = ReadJson(HotkeysPath());
			if (!doc || !doc->contains("slots") || !(*doc)["slots"].is_array()) {
				return;
			}
			const auto& slots = (*doc)["slots"];
			for (std::size_t i = 0; i < Config::kTemplateHotkeySlots && i < slots.size(); ++i) {
				const auto& row = slots[i];
				if (!row.is_object()) {
					continue;
				}
				g_hotkeys[i].id = row.value("id", g_hotkeys[i].id);
				g_hotkeys[i].personal = row.value("personal", g_hotkeys[i].personal);
			}
		}

		void WatchHotkeys()
		{
			const auto& cfg = Config::Get();
			if (!cfg.TemplateHotkeysEnabled()) {
				return;
			}
			for (std::size_t i = 0; i < Config::kTemplateHotkeySlots; ++i) {
				const auto code = cfg.TemplateHotkeyCode(i);
				if (code != 0 && code != Input::kInvalid) {
					Input::Watch(code);
				}
			}
		}

		void PollHotkeys()
		{
			const auto& cfg = Config::Get();
			if (!cfg.TemplateHotkeysEnabled()) {
				for (std::size_t i = 0; i < Config::kTemplateHotkeySlots; ++i) {
					const auto code = cfg.TemplateHotkeyCode(i);
					if (code != 0 && code != Input::kInvalid) {
						Input::Steal(code, false);
					}
				}
				return;
			}

			const bool menu = BlockingMenu();
			const bool equipped = Conduit::Equipped();
			const bool steal = cfg.TemplateHotkeysSteal() && equipped && !menu;

			for (std::size_t i = 0; i < Config::kTemplateHotkeySlots; ++i) {
				const auto code = cfg.TemplateHotkeyCode(i);
				if (code == 0 || code == Input::kInvalid) {
					continue;
				}
				Input::Steal(code, steal && !g_hotkeys[i].id.empty());
			}

			if (menu) {
				return;
			}
			if (cfg.TemplateHotkeysRequireEquipped() && !equipped) {
				return;
			}

			for (std::size_t i = 0; i < Config::kTemplateHotkeySlots; ++i) {
				if (g_hotkeys[i].id.empty()) {
					continue;
				}
				const auto code = cfg.TemplateHotkeyCode(i);
				if (code == 0 || code == Input::kInvalid) {
					continue;
				}
				if (!Input::ConsumeTap(code, cfg.TapSeconds())) {
					continue;
				}
				const auto result = Apply(g_hotkeys[i].id, g_hotkeys[i].personal);
				if (result.ok) {
					REX::INFO(
						"[Templates] hotkey {} applied '{}'",
						Input::Name(code),
						g_hotkeys[i].id);
				} else {
					REX::WARN(
						"[Templates] hotkey {} failed '{}': {}",
						Input::Name(code),
						g_hotkeys[i].id,
						result.error);
				}
			}
		}

		void AfterApply()
		{
			Spells::ClearPending();
			(void)LiveProjectile::SyncLoadout();
		}

		void ApplyStoredFromDoc(const json& a_doc)
		{
			if (!a_doc.contains("storedBank") || !a_doc["storedBank"].is_number()) {
				return;
			}
			DualCast::SetStored(a_doc.value("storedBank", DualCast::Stored()));
		}

		void RememberWrittenSession()
		{
			g_writtenActive = Grid::ActiveBank();
			g_writtenStored = DualCast::Stored();
		}

		[[nodiscard]] bool SessionNeedsWrite()
		{
			return Grid::IsDirty() ||
			       Grid::ActiveBank() != g_writtenActive ||
			       DualCast::Stored() != g_writtenStored;
		}

		[[nodiscard]] bool WriteSessionFile(const fs::path& a_path)
		{
			if (a_path.empty()) {
				return false;
			}
			const auto layout = Grid::ExportLayout();
			auto doc = LayoutToJson(
				layout,
				"current_layout",
				"Current layout",
				"Per-save spell grids",
				"ArcaneConduit",
				{ "session" });
			SFCF::Jobs::Submit([path = a_path, doc = std::move(doc)]() {
				std::error_code ec;
				fs::create_directories(path.parent_path(), ec);
				std::ofstream out(path);
				if (!out) {
					REX::WARN("[Templates] could not write {}", path.string());
					return;
				}
				out << doc.dump(2);
			});
			Grid::ClearDirty();
			RememberWrittenSession();
			return true;
		}

		void MigrateLegacyIfNeeded(const fs::path& a_live)
		{
			if (a_live.empty()) {
				return;
			}
			std::error_code existsEc;
			if (fs::exists(a_live, existsEc)) {
				return;
			}
			const auto legacy = LegacyAutoSavePath();
			if (!fs::exists(legacy, existsEc)) {
				return;
			}
			std::error_code ec;
			fs::create_directories(a_live.parent_path(), ec);
			fs::copy_file(legacy, a_live, fs::copy_options::skip_existing, ec);
			if (!ec) {
				REX::INFO(
					"[Templates] migrated global current_layout.json -> {}",
					a_live.string());
			}
		}

		[[nodiscard]] bool LoadSessionFile(const fs::path& a_path)
		{
			const auto doc = ReadJson(a_path);
			if (!doc) {
				return false;
			}
			Grid::LayoutSnapshot layout;
			auto                 parsed = ParseLayout(*doc, layout, {});
			if (!parsed.ok) {
				REX::WARN("[Templates] session file rejected: {}", parsed.error);
				return false;
			}
            for (const auto& warning : parsed.warnings) REX::WARN("[Templates] session: {}", warning);
			if (!Grid::ImportLayout(layout, true)) {
				return false;
			}
			if (layout.activeBank < Grid::kBankCount) {
				Grid::SetActiveBank(layout.activeBank);
			}
			if (layout.storedBank < Grid::kBankCount) {
				DualCast::SetStored(layout.storedBank);
			} else {
				ApplyStoredFromDoc(*doc);
			}
			if (auto* player = Essence::PlayerActor()) {
				Construct::CollapseWorld(player);
			}
			Spells::EnsureStarter();
			AfterApply();
			Grid::ClearDirty();
			RememberWrittenSession();
			return true;
		}
	}

	void Init()
	{
		fs::create_directories(PersonalRoot());
		fs::create_directories(ExportRoot());
		fs::create_directories(ImportRoot());
		fs::create_directories(ModTemplateRoot());
		fs::create_directories(SavesRoot());
		ReloadModTemplates();
		g_personal.clear();
		ScanFolder(PersonalRoot(), "personal", g_personal);
		LoadHotkeysFromConfig();
		LoadHotkeysOverride();
		WatchHotkeys();
		ResetAutoLoad();
	}

	void ReloadModTemplates()
	{
		g_mod.clear();
		ScanFolder(ModTemplateRoot(), "mod", g_mod);
		if (Config::Get().Verbose()) {
			REX::INFO("[Templates] {} mod template(s) in {}", g_mod.size(), ModTemplateRoot().string());
		}
	}

	std::vector<Entry> List(bool a_modOnly, bool a_personalOnly)
	{
		if (a_modOnly) {
			return g_mod;
		}
		if (a_personalOnly) {
			return g_personal;
		}
		std::vector<Entry> all;
		all.reserve(g_mod.size() + g_personal.size() + 8);
		all.insert(all.end(), g_mod.begin(), g_mod.end());
		all.insert(all.end(), g_personal.begin(), g_personal.end());
		const auto suggested = ListSuggested();
		all.insert(all.end(), suggested.begin(), suggested.end());
		return all;
	}

	ApplyResult ApplyLayout(const Grid::LayoutSnapshot& a_layout)
	{
		ApplyResult result;
		if (!Grid::ImportLayout(a_layout, true)) {
			result.error = "grid import failed";
			return result;
		}
		if (a_layout.activeBank < Grid::kBankCount) {
			Grid::SetActiveBank(a_layout.activeBank);
		}
		if (a_layout.storedBank < Grid::kBankCount) {
			DualCast::SetStored(a_layout.storedBank);
		}
		if (auto* player = Essence::PlayerActor()) {
			// A Collapse component acts on the previous cast's owned pair.
            // Resolve the active recipe itself, including renamed templates.
            const auto compiled = Grid::Compile();
            bool consumesPair = false;
            if (compiled.valid && !compiled.branches.empty()) {
                for (const auto& form : compiled.branches.front().crafted) {
                    if (form.slot != 0) continue;
                    const auto recipe = SpellCraft::Decode(form.recipe, form.index);
                    consumesPair = recipe && recipe->traits.bindRiftPellet;
                    break;
                }
            }
            Construct::CollapseWorld(player, consumesPair);
        }
        AfterApply();
		result.ok = true;
		const auto caps = Grid::MeasureCaps();
		if (Config::Get().EnforceCapacity() && caps.capacity > Conduit::Capacity() + 0.01f) {
			result.warnings.push_back(
				"needs " + std::to_string(static_cast<int>(caps.capacity + 0.5f)) +
				" capacity; this Conduit holds " +
				std::to_string(static_cast<int>(Conduit::Capacity() + 0.5f)));
		}
		WarnFusion(a_layout, result.warnings);
		return result;
	}

	ApplyResult ApplyFile(const fs::path& a_path)
	{
		ApplyResult result;
		const auto  doc = ReadJson(a_path);
		if (!doc) {
			result.error = "could not read template";
			return result;
		}

		Grid::LayoutSnapshot layout;
		result = ParseLayout(*doc, layout, {});
		if (!result.ok) {
			return result;
		}
		auto applied = ApplyLayout(layout);
		if (!applied.ok) {
			return applied;
		}
		ApplyStoredFromDoc(*doc);
		applied.warnings.insert(applied.warnings.end(), result.warnings.begin(), result.warnings.end());
		return applied;
	}

	ApplyResult Apply(const std::string& a_id, bool a_personal)
	{
		const auto& pool = a_personal ? g_personal : g_mod;
		for (const auto& entry : pool) {
			if (entry.id == a_id) {
				return ApplyFile(entry.path);
			}
		}
		ApplyResult result;
		result.error = "template not found: " + a_id;
		return result;
	}

	std::string EncodeLayout(const Grid::LayoutSnapshot& a_layout, std::string_view a_id)
	{
		const auto doc = LayoutToJson(
			a_layout,
			std::string(a_id),
			"kit",
			{},
			"given",
			{ "npc", "kit" });
		return doc.dump();
	}

	std::string EncodeCurrent()
	{
		return EncodeLayout(Grid::ExportLayout(), "current");
	}

	ApplyResult PeekTemplate(
		const std::string&    a_id,
		bool                  a_personal,
		Grid::LayoutSnapshot& a_out)
	{
		ApplyResult result;
		const auto* entry = FindEntry(a_id, a_personal);
		if (!entry) {
			result.error = "template not found: " + a_id;
			return result;
		}
		const auto doc = ReadJson(entry->path);
		if (!doc) {
			result.error = "could not read template";
			return result;
		}
		return ParseLayout(*doc, a_out, {});
	}

	ApplyResult DecodeKit(std::string_view a_kit, Grid::LayoutSnapshot& a_out)
	{
		ApplyResult result;
		std::string kit{ a_kit };
		while (!kit.empty() && std::isspace(static_cast<unsigned char>(kit.front())) != 0) {
			kit.erase(kit.begin());
		}
		while (!kit.empty() && std::isspace(static_cast<unsigned char>(kit.back())) != 0) {
			kit.pop_back();
		}
		if (kit.empty()) {
			result.error = "empty kit";
			return result;
		}
		if (kit.front() == '{') {
			try {
				return ParseLayout(json::parse(kit), a_out, {});
			} catch (const std::exception& ex) {
				result.error = ex.what();
				return result;
			}
		}

		bool        personal = false;
		std::string id = kit;
		if (id.rfind("personal:", 0) == 0) {
			personal = true;
			id.erase(0, 9);
		} else if (id.rfind("mod:", 0) == 0) {
			id.erase(0, 4);
		}
		auto peeked = PeekTemplate(id, personal, a_out);
		if (peeked.ok || personal) {
			return peeked;
		}
		return PeekTemplate(id, true, a_out);
	}

	ApplyResult SavePersonal(
		const std::string& a_name,
		const std::string& a_description,
		const std::string& a_author,
		bool               a_fusion)
	{
		return SavePersonalFromLayout(a_name, a_description, Grid::ExportLayout(), a_author, a_fusion);
	}

	ApplyResult SavePersonalFromLayout(
		const std::string&          a_name,
		const std::string&          a_description,
		const Grid::LayoutSnapshot& a_layout,
		const std::string&          a_author,
		bool                        a_fusion)
	{
		ApplyResult result;
		if (a_name.empty()) {
			result.error = "template name required";
			return result;
		}

		auto layout = a_layout;
		if (a_fusion) {
			layout.fusion = true;
			if (layout.storedBank >= Grid::kBankCount) {
				layout.storedBank = DualCast::Stored();
			}
		}

		const auto id = Slug(a_name);
		const auto doc = LayoutToJson(
			layout,
			id,
			a_name,
			a_description,
			a_author.empty() ? "player" : a_author,
			layout.fusion ? std::vector<std::string>{ "fusion" } : std::vector<std::string>{});

		const auto path = PersonalRoot() / (id + ".json");
		result = WriteJson(path, doc);
		if (!result.ok) {
			return result;
		}

		g_personal.erase(
			std::remove_if(
				g_personal.begin(),
				g_personal.end(),
				[&](const Entry& e) { return e.id == id; }),
			g_personal.end());
		Entry entry;
		entry.id = id;
		entry.name = a_name;
		entry.description = a_description;
		entry.author = doc.value("author", std::string{ "player" });
		entry.source = "personal";
		entry.path = path.string();
		if (layout.fusion) {
			entry.tags.push_back("fusion");
		}
		FillEntryLayoutMeta(entry, layout);
		g_personal.push_back(std::move(entry));
		std::sort(g_personal.begin(), g_personal.end(), [](const Entry& a, const Entry& b) {
			return a.name < b.name;
		});
		AfterApply();
		WarnFusion(layout, result.warnings);
		return result;
	}

	bool DeletePersonal(const std::string& a_name)
	{
		const auto id = Slug(a_name);
		for (const auto& entry : g_personal) {
			if (entry.id != id) {
				continue;
			}
			std::error_code ec;
			fs::remove(entry.path, ec);
			g_personal.erase(
				std::remove_if(
					g_personal.begin(),
					g_personal.end(),
					[&](const Entry& e) { return e.id == id; }),
				g_personal.end());
			bool dirty = false;
			for (auto& slot : g_hotkeys) {
				if (slot.personal && slot.id == id) {
					slot.id.clear();
					slot.personal = false;
					dirty = true;
				}
			}
			if (dirty) {
				SaveHotkeys();
			}
			return true;
		}
		return false;
	}

	bool RenamePersonal(const std::string& a_old, const std::string& a_new)
	{
		if (a_new.empty()) {
			return false;
		}

		const auto oldId = Slug(a_old);
		const auto newId = Slug(a_new);
		const Entry* found = nullptr;
		for (const auto& entry : g_personal) {
			if (entry.id == oldId) {
				found = &entry;
				break;
			}
		}
		if (!found) {
			return false;
		}

		const auto doc = ReadJson(found->path);
		if (!doc) {
			return false;
		}

		json rewritten = *doc;
		rewritten["id"] = newId;
		rewritten["name"] = a_new;

		const auto oldPath = fs::path(found->path);
		const auto newPath = PersonalRoot() / (newId + ".json");
		if (!WriteJson(newPath, rewritten).ok) {
			return false;
		}

		// Drop a colliding personal file, but never the row we are renaming.
		if (oldPath != newPath) {
			std::error_code ec;
			fs::remove(oldPath, ec);
			g_personal.erase(
				std::remove_if(
					g_personal.begin(),
					g_personal.end(),
					[&](const Entry& e) { return e.id == newId && e.id != oldId; }),
				g_personal.end());
		}

		for (auto& entry : g_personal) {
			if (entry.id != oldId) {
				continue;
			}
			entry.id = newId;
			entry.name = a_new;
			entry.path = newPath.string();
			break;
		}
		std::sort(g_personal.begin(), g_personal.end(), [](const Entry& a, const Entry& b) {
			return a.name < b.name;
		});
		bool dirty = false;
		for (auto& slot : g_hotkeys) {
			if (slot.personal && slot.id == oldId) {
				slot.id = newId;
				dirty = true;
			}
		}
		if (dirty) {
			SaveHotkeys();
		}
		return true;
	}

	void AutoSaveCurrent()
	{
		if (!g_sessionReady || !SessionNeedsWrite()) {
			return;
		}
		const auto live = SessionLivePath();
		if (live.empty()) {
			return;
		}
		if (WriteSessionFile(live) && Config::Get().Verbose()) {
			REX::INFO("[Templates] session autosave {}", live.string());
		}
	}

	bool AutoLoadCurrent()
	{
		return RestoreSession();
	}

	void ResetSessionGate()
	{
		g_sessionReady = false;
		g_writtenActive = static_cast<std::size_t>(-1);
		g_writtenStored = static_cast<std::size_t>(-1);
		ResetAutoLoad();
	}

	void FlushSession()
	{
		const auto live = SessionLivePath();
		if (live.empty()) {
			return;
		}
		g_sessionReady = true;
		if (WriteSessionFile(live) && Config::Get().Verbose()) {
			REX::INFO("[Templates] session flush {}", live.string());
		}
	}

	void SnapshotSession()
	{
		FlushSession();
		const auto live = SessionLivePath();
		const auto snap = SessionSnapshotPath();
		if (live.empty() || snap.empty() || live == snap) {
			return;
		}
		std::error_code existsEc;
		if (!fs::exists(live, existsEc)) {
			return;
		}
		std::error_code ec;
		fs::create_directories(snap.parent_path(), ec);
		fs::copy_file(live, snap, fs::copy_options::overwrite_existing, ec);
		if (ec) {
			REX::WARN("[Templates] session snapshot failed: {}", ec.message());
			return;
		}
		REX::INFO(
			"[Templates] session snapshot {} (player {:016X})",
			snap.string(),
			CurrentPlayerId());
	}

	bool RestoreSession()
	{
		g_sessionReady = true;
		ResetAutoLoad();
		const auto live = SessionLivePath();
		if (live.empty()) {
			return false;
		}

		MigrateLegacyIfNeeded(live);

		const auto snap = SessionSnapshotPath();
		std::error_code existsEc;
		if (!snap.empty() && fs::exists(snap, existsEc) && LoadSessionFile(snap)) {
			REX::INFO("[Templates] restored layout from save snapshot {}", snap.string());
			return true;
		}
		if (fs::exists(live, existsEc) && LoadSessionFile(live)) {
			REX::INFO("[Templates] restored layout from character live file {}", live.string());
			return true;
		}
		Spells::EnsureStarter();
		RememberWrittenSession();
		return false;
	}

	void Tick(float a_seconds)
	{
		PollHotkeys();
		PollAutoLoad(a_seconds);
		if (a_seconds <= 0.0f) {
			return;
		}
		g_autosaveTimer += a_seconds;
		if (g_autosaveTimer >= 30.0f) {
			g_autosaveTimer = 0.0f;
			AutoSaveCurrent();
		}
	}

	std::size_t HotkeyCount()
	{
		return Config::kTemplateHotkeySlots;
	}

	std::uint32_t HotkeyCode(std::size_t a_slot)
	{
		return Config::Get().TemplateHotkeyCode(a_slot);
	}

	std::string HotkeyLabel(std::size_t a_slot)
	{
		const auto code = HotkeyCode(a_slot);
		if (code == 0) {
			return "unbound";
		}
		return Input::Name(code);
	}

	std::string HotkeyId(std::size_t a_slot)
	{
		if (a_slot >= Config::kTemplateHotkeySlots) {
			return {};
		}
		return g_hotkeys[a_slot].id;
	}

	std::string HotkeyName(std::size_t a_slot)
	{
		if (a_slot >= Config::kTemplateHotkeySlots || g_hotkeys[a_slot].id.empty()) {
			return {};
		}
		if (const auto* entry = FindEntry(g_hotkeys[a_slot].id, g_hotkeys[a_slot].personal)) {
			return entry->name;
		}
		return g_hotkeys[a_slot].id;
	}

	bool HotkeyPersonal(std::size_t a_slot)
	{
		return a_slot < Config::kTemplateHotkeySlots && g_hotkeys[a_slot].personal;
	}

	bool SetHotkey(std::size_t a_slot, const std::string& a_id, bool a_personal)
	{
		if (a_slot >= Config::kTemplateHotkeySlots) {
			return false;
		}
		if (a_id.empty()) {
			return ClearHotkey(a_slot);
		}
		const auto id = Slug(a_id);
		if (!FindEntry(id, a_personal)) {
			return false;
		}
		g_hotkeys[a_slot].id = id;
		g_hotkeys[a_slot].personal = a_personal;
		SaveHotkeys();
		return true;
	}

	bool ClearHotkey(std::size_t a_slot)
	{
		if (a_slot >= Config::kTemplateHotkeySlots) {
			return false;
		}
		g_hotkeys[a_slot].id.clear();
		g_hotkeys[a_slot].personal = false;
		SaveHotkeys();
		return true;
	}

	ApplyResult ExportPersonal(const std::string& a_id)
	{
		ApplyResult result;
		const auto* entry = FindEntry(Slug(a_id), true);
		if (!entry) {
			result.error = "personal template not found";
			return result;
		}

		std::error_code ec;
		fs::create_directories(ExportRoot(), ec);
		const auto dest = ExportRoot() / (entry->id + ".json");
		fs::copy_file(entry->path, dest, fs::copy_options::overwrite_existing, ec);
		if (ec) {
			result.error = "could not copy to Export folder";
			return result;
		}
		g_lastSharePath = dest.string();
		result.ok = true;
		result.warnings.push_back(g_lastSharePath);
		REX::INFO("[Templates] exported '{}' to {}", entry->id, g_lastSharePath);
		return result;
	}

	ApplyResult ImportDropped()
	{
		ApplyResult result;
		result.ok = true;
		std::error_code ec;
		fs::create_directories(ImportRoot(), ec);
		fs::create_directories(PersonalRoot(), ec);

		std::uint32_t imported = 0;
		if (fs::is_directory(ImportRoot(), ec)) {
			std::vector<fs::path> files;
			for (const auto& file : fs::directory_iterator(ImportRoot(), ec)) {
				if (file.is_regular_file() && file.path().extension() == ".json") {
					files.push_back(file.path());
				}
			}
			for (const auto& src : files) {
				auto doc = ReadJson(src);
				if (!doc) {
					result.warnings.push_back(src.filename().string() + ": not JSON");
					continue;
				}
				Grid::LayoutSnapshot layout;
				auto                 parsed = ParseLayout(*doc, layout, {});
				if (!parsed.ok) {
					result.warnings.push_back(src.filename().string() + ": " + parsed.error);
					continue;
				}
				for (const auto& warn : parsed.warnings) {
					result.warnings.push_back(src.filename().string() + ": " + warn);
				}

				const auto requested = doc->value("id", Slug(src.stem().string()));
				const auto id = UniquePersonalId(requested);
				json       rewritten = *doc;
				rewritten["id"] = id;
				if (id != requested) {
					const auto name = doc->value("name", src.stem().string());
					rewritten["name"] = name + " (" + id + ")";
				}
				StripGrantFields(rewritten);
				WriteMeasuredCaps(rewritten, layout);

				const auto dest = PersonalRoot() / (id + ".json");
				auto       written = WriteJson(dest, rewritten);
				if (!written.ok) {
					result.warnings.push_back(src.filename().string() + ": " + written.error);
					continue;
				}

				Entry entry;
				entry.id = id;
				entry.name = rewritten.value("name", id);
				entry.description = rewritten.value("description", std::string{});
				entry.author = rewritten.value("author", std::string{ "player" });
				entry.source = "personal";
				entry.path = dest.string();
				if (rewritten.contains("tags") && rewritten["tags"].is_array()) {
					for (const auto& tag : rewritten["tags"]) {
						if (tag.is_string()) {
							entry.tags.push_back(tag.get<std::string>());
						}
					}
				}
				FillEntryLayoutMeta(entry, layout);
				RegisterPersonal(std::move(entry));
				fs::remove(src, ec);
				++imported;
			}
		}

		g_personal.clear();
		ScanFolder(PersonalRoot(), "personal", g_personal);
		g_lastSharePath = PersonalRoot().string();
		if (imported == 0 && result.warnings.empty()) {
			result.warnings.push_back("no JSON files in the Import folder");
		} else if (imported > 0) {
			result.warnings.insert(
				result.warnings.begin(),
				"imported " + std::to_string(imported));
		}
		REX::INFO("[Templates] import dropped: {} file(s)", imported);
		return result;
	}

	std::string FolderPath(std::int32_t a_kind)
	{
		return FolderForKind(a_kind).string();
	}

	bool OpenFolder(std::int32_t a_kind)
	{
		const auto path = FolderForKind(a_kind);
		std::error_code ec;
		fs::create_directories(path, ec);
		if (!fs::is_directory(path, ec)) {
			return false;
		}
		const auto wide = path.wstring();
		const auto rc = reinterpret_cast<INT_PTR>(
			ShellExecuteW(nullptr, L"open", wide.c_str(), nullptr, nullptr, SW_SHOWNORMAL));
		return rc > 32;
	}

	std::string LastSharePath()
	{
		return g_lastSharePath;
	}

	std::filesystem::path CharacterFolder()
	{
		return CharacterDir();
	}

	std::string CurrentSaveName()
	{
		return CurrentSaveStem();
	}
}
