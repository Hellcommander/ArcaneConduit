#include "DynamicForms.h"
#include "DynamicFormLifetime.h"

#include "DynamicFormsEngine.h"
#include "DynamicFormsRefs.h"
#include "DynamicFormsSave.h"
#include "SaveFileSpy.h"
#include "SaveHeadroom.h"
#include "SaveSidecar.h"
#include "Util/EditorIDIndex.h"
#include "Util/EngineTables.h"
#include "Util/FormLookup.h"
#include "Util/Ini.h"
#include "Util/Jobs.h"
#include "Util/MainThread.h"

#include "RE/B/BGSSaveLoad.h"
#include "RE/B/BSTEvent.h"
#include "RE/B/BGSInventoryItem.h"
#include "RE/B/BSContainer.h"
#include "RE/E/Events.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESGlobal.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <map>
#include <memory>
#include <thread>
#include <unordered_set>
#include <filesystem>
#include <format>
#include <fstream>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace SFCF::DynamicForms
{
	namespace
	{
		namespace fs = std::filesystem;
		using json = nlohmann::json;

		constexpr int kSchema = 1;

		struct Record
		{
			std::uint32_t formID{ 0 };
			std::string   owner;
			bool factory{ false };
			std::string   baseEdid;
			std::uint32_t baseID{ 0 };  // fallback when the base has no EditorID
			std::uint8_t  formType{ 0 };
			std::string   key;  // owner-scoped stable name (like an EditorID); may be empty
			json          data;
			std::uint32_t unseen{ 0 };       // consecutive save-time scans that found no copy
			float         lastSeenDay{ -1 };  // GameDaysPassed when a copy was last seen (-1 unknown)
		};

		std::recursive_mutex                     g_lock;
		bool                                     g_installed{ false };
		bool                                     g_available{ false };
		bool                                     g_brewingAlways{ false };
		bool                                     g_inPreLoad{ false };
		bool                                     g_census{ true };
		bool                                     g_collect{ false };
		float                                    g_minUnusedDays{ 90.0f };  // ~3 in-game months
		std::unordered_map<std::uint32_t, Record> g_records;  // live, persisted
		std::vector<Record>                      g_parked;   // disposed, reusable this session
		std::unordered_map<std::string, ApplyFn> g_owners;
		struct Hooks { PinFn pinned; std::function<void()> prune; LinksFn links; PinFn temporaryHold; };
		std::unordered_map<std::string, Hooks> g_hooks;
		std::uint64_t g_generation{};
		std::unordered_set<std::uint32_t> g_tracked;

		// Named records (ESM-like, 2026-12-15): "owner\x1Fkey" -> live id.
		// Keys are the identity across sessions; ids only bind a save.
		std::unordered_map<std::string, std::uint32_t> g_byKey;
		// Soft size per owner: one warning per owner and session when passed.
		std::int64_t                          g_softOwnerLimit{ 20000 };
		std::unordered_map<std::string, bool> g_warnedSize;

		[[nodiscard]] std::string KeySlot(std::string_view a_owner, std::string_view a_key)
		{
			std::string k;
			k.reserve(a_owner.size() + 1 + a_key.size());
			k.append(a_owner).push_back('\x1F');
			k.append(a_key);
			return k;
		}

		void IndexKey(const Record& a_rec)
		{
			if (!a_rec.key.empty()) {
				g_byKey[KeySlot(a_rec.owner, a_rec.key)] = a_rec.formID;
			}
		}

		void UnindexKey(const Record& a_rec)
		{
			if (a_rec.key.empty()) {
				return;
			}
			const auto it = g_byKey.find(KeySlot(a_rec.owner, a_rec.key));
			if (it != g_byKey.end() && it->second == a_rec.formID) {
				g_byKey.erase(it);
			}
		}

		// Records per owner, live only.
		[[nodiscard]] std::unordered_map<std::string, std::size_t> OwnerCounts();
		void CheckGrowth();

		// The game's own runtime-created forms (spawned references, generated
		// actor bases, ...) that a save keeps. Ids at or below the data-load
		// high id are rebuilt the same way on every launch and never grow, so
		// only ids above it are tracked.
		struct MemInfo
		{
			std::uint8_t type{ 0 };
			bool         ref{ false };
			bool         used{ false };  // in a cell / persistent (reference), placed or carried (base form)
			bool         idle{ false };  // reference only: disabled, no cell, not persistent, not deleted
		};
		struct Spawn
		{
			std::uint8_t type{ 0 };
			bool         ref{ false };
			float        lastUsedDay{ -1 };  // GameDaysPassed when something last referred to it
		};
		bool                                       g_engineSpawns{ true };
		bool                                       g_collectSpawns{ false };
		std::uint32_t                              g_testRemoveInWorld{ 0 };  // test only: also delete N in-world refs
		std::unordered_map<std::uint32_t, MemInfo> g_mem;      // runtime ids in memory at the last census
		float                                      g_memDay{ -1 };
		std::unordered_map<std::uint32_t, Spawn>   g_spawns;   // unreferenced ones only, persisted per save
		std::vector<std::uint32_t>                 g_removable;  // unreferenced for >= g_minUnusedDays
		std::shared_ptr<const SaveScan::Result>    g_scan;     // newest save written/loaded this session

		[[nodiscard]] std::uint32_t IdOf(const RE::TESForm* a_form)
		{
			return a_form ? static_cast<std::uint32_t>(a_form->GetFormID()) : 0;
		}

		[[nodiscard]] fs::path CharacterDir()
		{
			auto* mgr = RE::BGSSaveLoadManager::GetSingleton();
			const auto id = mgr ? mgr->currentPlayerID : 0ull;
			char* local = nullptr;
			if (_dupenv_s(&local, nullptr, "LOCALAPPDATA") != 0 || !local) {
				return {};
			}
			// A fresh (coc) game has player id 0 until it is named; LoadHealth
			// uses "shared" for that too.
			fs::path root = fs::path(local) / "MadScience" / "Saves" /
			                (id != 0 ? std::format("{:016X}", id) : std::string{ "shared" });
			std::free(local);
			return root;
		}

		[[nodiscard]] std::string StemOf(std::string_view a_raw)
		{
			std::string s{ a_raw };
			if (const auto slash = s.find_last_of("\\/"); slash != std::string::npos) {
				s.erase(0, slash + 1);
			}
			if (const auto dot = s.find_last_of('.'); dot != std::string::npos && dot > 0) {
				s.erase(dot);
			}
			for (char& c : s) {
				const auto u = static_cast<unsigned char>(c);
				if (u < 0x20 || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') {
					c = '_';
				}
			}
			return s;
		}

		[[nodiscard]] std::string ManagerStem()
		{
			auto* mgr = RE::BGSSaveLoadManager::GetSingleton();
			return mgr && mgr->mostRecentSaveGame && mgr->mostRecentSaveGame[0] ? StemOf(mgr->mostRecentSaveGame) : std::string{};
		}

		// Newest .sfs in Documents/My Games/Starfield/Saves written within
		// a_maxAgeSec (0 = any age).
		[[nodiscard]] fs::path SavesDir()
		{
			char* profile = nullptr;
			if (_dupenv_s(&profile, nullptr, "USERPROFILE") != 0 || !profile) {
				return {};
			}
			fs::path dir = fs::path(profile) / "Documents" / "My Games" / "Starfield" / "Saves";
			std::free(profile);
			return dir;
		}

		[[nodiscard]] std::string NewestSaveStem(int a_maxAgeSec)
		{
			const fs::path dir = SavesDir();
			if (dir.empty()) {
				return {};
			}
			std::error_code ec;
			fs::path best;
			fs::file_time_type bestTime{};
			for (const auto& e : fs::directory_iterator(dir, ec)) {
				if (e.path().extension() != ".sfs") {
					continue;
				}
				const auto t = e.last_write_time(ec);
				if (!ec && (best.empty() || t > bestTime)) {
					best = e.path();
					bestTime = t;
				}
			}
			if (best.empty()) {
				return {};
			}
			if (a_maxAgeSec > 0 && fs::file_time_type::clock::now() - bestTime > std::chrono::seconds(a_maxAgeSec)) {
				return {};
			}
			return best.stem().string();
		}

		std::string g_loadedStem;  // name of the save being loaded / last loaded
		bool        g_loadPending{ false };  // load begun, its .sfs not opened yet
		void        OnSaveOpened(const std::string& a_stem);

		// SEH-guarded copy of a C string (no C++ objects in this frame).
		bool CopyCString(const char* a_src, char* a_dst, std::size_t a_cap)
		{
			__try {
				std::size_t i = 0;
				for (; i + 1 < a_cap && a_src[i]; ++i) {
					const auto c = static_cast<unsigned char>(a_src[i]);
					if (c < 0x20 || c > 0x7E) {
						return false;
					}
					a_dst[i] = a_src[i];
				}
				a_dst[i] = 0;
				return i > 0 && a_src[i] == 0;
			} __except (1 /* EXCEPTION_EXECUTE_HANDLER */) {
				return false;
			}
		}

		bool ReadQueuedName(const RE::BGSSaveLoadManager* a_mgr, char* a_dst, std::size_t a_cap)
		{
			__try {
				const auto* entry = a_mgr->queuedEntryToLoad;
				return entry && entry->fileName && CopyCString(entry->fileName, a_dst, a_cap);
			} __except (1 /* EXCEPTION_EXECUTE_HANDLER */) {
				return false;
			}
		}

		// Save about to be loaded: the queued load entry (cold launch: the
		// manager's mostRecentSaveGame is still empty at load begin), else
		// the manager's name.
		[[nodiscard]] std::string LoadingStem()
		{
			if (auto spied = SaveFileSpy::LastOpenedStem(); !spied.empty()) {
				return spied;
			}
			auto* mgr = RE::BGSSaveLoadManager::GetSingleton();
			char  buf[512];
			if (mgr && ReadQueuedName(mgr, buf, sizeof(buf))) {
				return StemOf(buf);
			}
			return ManagerStem();
		}

		// Save just written: the manager's name, else the newest save file.
		[[nodiscard]] std::string SaveStem()
		{
			auto stem = ManagerStem();
			if (stem.empty()) {
				stem = NewestSaveStem(120);
			}
			return stem;
		}

		// Per-save copies sit in one flat folder keyed by save stem, so the
		// pre-load pass can find them before the player id is known.
		[[nodiscard]] fs::path SnapshotPathFor(std::string_view a_stem)
		{
			if (a_stem.empty()) {
				return {};
			}
			char* local = nullptr;
			if (_dupenv_s(&local, nullptr, "LOCALAPPDATA") != 0 || !local) {
				return {};
			}
			fs::path p = fs::path(local) / "MadScience" / "DynForms" / (std::string{ a_stem } + ".json");
			std::free(local);
			return p;
		}

		[[nodiscard]] fs::path LivePath()
		{
			const auto dir = CharacterDir();
			return dir.empty() ? fs::path{} : dir / "dynforms_live.json";
		}

		[[nodiscard]] fs::path SnapshotPath()
		{
			return SnapshotPathFor(SaveStem());
		}

		[[nodiscard]] fs::path LoadedSnapshotPath()
		{
			return SnapshotPathFor(g_loadedStem.empty() ? ManagerStem() : g_loadedStem);
		}

		[[nodiscard]] std::optional<json> ReadDoc(const fs::path& a_path)
		{
			std::error_code ec;
			if (a_path.empty() || !fs::exists(a_path, ec)) {
				return std::nullopt;
			}
			std::ifstream in(a_path, std::ios::binary);
			try {
				return json::parse(in);
			} catch (const std::exception& e) {
				REX::WARN("[DynamicForms] {}: {}", a_path.string(), e.what());
				return std::nullopt;
			}
		}

		bool WriteFile(const fs::path& a_path, const json& a_doc)
		{
			if (a_path.empty()) {
				return false;
			}
			std::error_code ec;
			fs::create_directories(a_path.parent_path(), ec);
			const auto tmp = a_path.string() + ".tmp";
			{
				std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
				if (!out) {
					REX::WARN("[DynamicForms] cannot write {}", a_path.string());
					return false;
				}
				out << a_doc.dump(1);
				out.close();
				if (!out) return false;
			}
			fs::rename(tmp, a_path, ec);
			if (ec) {
				REX::WARN("[DynamicForms] cannot replace {}: {}", a_path.string(), ec.message());
			}
			return !ec;
		}

		[[nodiscard]] std::uint32_t Hex(const json& a_node, const char* a_key);

		// ---- sidecar <-> save binding ----
		// A sidecar is found by the save's file name, and names repeat: a
		// quicksave slot, another character, a save written with the mod
		// off. So each sidecar carries the size and CRC-32 of the save file
		// it belongs to ("save"), added by a worker once the file is
		// complete, and is ignored when the save on disk is a different
		// file. A sidecar without the stamp (older build, or the game was
		// closed within seconds of saving) is accepted only when it was
		// written right after the save file.
		std::unordered_map<std::string, std::uint32_t> g_snapshotSeq;  // stem -> snapshots written this session
		std::string                                    g_checkedStem;  // last verified stem and its verdict
		bool                                           g_checkedOk{ false };

		[[nodiscard]] bool SidecarMatchesSave(const std::string& a_stem, const json& a_doc, const fs::path& a_sidecar)
		{
			if (a_stem == g_checkedStem) {
				return g_checkedOk;
			}
			const auto      save = SavesDir() / (a_stem + ".sfs");
			bool            ok = true;
			std::error_code ec;
			if (const auto it = a_doc.find("save"); it != a_doc.end() && it->is_object()) {
				const auto now = SaveScan::StampOf(save);
				const auto size = it->value("size", std::uint64_t{ 0 });
				const auto crc = Hex(*it, "crc");
				if (!now.ok) {
					REX::WARN("[DynamicForms] cannot read '{}' to check its sidecar; using the sidecar.", save.string());
				} else if (now.size != size || now.crc != crc) {
					REX::WARN("[DynamicForms] sidecar of '{}' belongs to another save file of that name (sidecar {} bytes/{:08X}, file {} bytes/{:08X}): ignored.",
						a_stem, size, crc, now.size, now.crc);
					ok = false;
				}
			} else {
				const auto tSave = fs::last_write_time(save, ec);
				const auto tSide = ec ? fs::file_time_type{} : fs::last_write_time(a_sidecar, ec);
				if (!ec) {
					const auto delta = std::chrono::duration_cast<std::chrono::seconds>(tSide - tSave).count();
					if (delta < -10 || delta > 180) {
						REX::WARN("[DynamicForms] sidecar of '{}' has no save stamp and was written {} s after the save file: ignored.", a_stem, delta);
						ok = false;
					}
				}
			}
			g_checkedStem = a_stem;
			g_checkedOk = ok;
			return ok;
		}

		// The sidecar of a_stem, only when it belongs to the save on disk.
		[[nodiscard]] std::optional<json> ReadSaveDoc(const std::string& a_stem)
		{
			const auto path = SnapshotPathFor(a_stem);
			auto       doc = ReadDoc(path);
			if (doc && !SidecarMatchesSave(a_stem, *doc, path)) {
				doc.reset();
			}
			return doc;
		}

		void ScanSave(const std::string& stem, const SaveScan::Stamp& stamp);

		void StampSidecar(const std::string& a_stem)
		{
			const auto generation = ++g_generation;
			const auto seq = g_snapshotSeq[a_stem];
			const auto file = SavesDir() / (a_stem + ".sfs");
			Jobs::Submit<SaveScan::Stamp>(
				[file]() {
					// The game may still be writing: wait for two equal reads.
					SaveScan::Stamp last;
					for (int attempt = 0; attempt < 12; ++attempt) {
						std::this_thread::sleep_for(std::chrono::milliseconds(400));
						const auto now = SaveScan::StampOf(file);
						if (now.ok && now == last) {
							return now;
						}
						last = now;
					}
					return SaveScan::Stamp{};
				},
				[a_stem, seq, generation](SaveScan::Stamp&& a_stamp) {
					std::scoped_lock lock(g_lock);
					if (!a_stamp.ok || g_snapshotSeq[a_stem] != seq) {
						return;  // unreadable, or a newer save of that name is on its way
					}
					const auto path = SnapshotPathFor(a_stem);
					auto       doc = ReadDoc(path);
					if (!doc || !doc->is_object()) {
						return;
					}
					(*doc)["save"] = { { "size", a_stamp.size }, { "crc", std::format("{:08X}", a_stamp.crc) } };
					if (!WriteFile(path, *doc)) return;
					if (generation == g_generation && a_stem == g_loadedStem) ScanSave(a_stem, a_stamp);
					REX::INFO("[DynamicForms] sidecar of '{}' bound to its save ({} bytes, {:08X}).", a_stem, a_stamp.size, a_stamp.crc);
				});
		}

		[[nodiscard]] json ToJson(const Record& a_rec)
		{
			return {
				{ "id", std::format("{:08X}", a_rec.formID) },
				{ "owner", a_rec.owner },
				{ "factory", a_rec.factory },
				{ "base", a_rec.baseEdid },
				{ "baseID", std::format("{:08X}", a_rec.baseID) },
				{ "type", a_rec.formType },
				{ "key", a_rec.key },
				{ "data", a_rec.data },
				{ "unseen", a_rec.unseen },
				{ "lastSeenDay", a_rec.lastSeenDay },
			};
		}

		[[nodiscard]] std::uint32_t Hex(const json& a_node, const char* a_key)
		{
			const auto s = a_node.value(a_key, std::string{});
			try {
				return s.empty() ? 0u : static_cast<std::uint32_t>(std::stoul(s, nullptr, 16));
			} catch (...) {
				return 0u;
			}
		}

		bool FactoryType(RE::FormType t)
		{
			return t == RE::FormType::kSPEL || t == RE::FormType::kOMOD || t == RE::FormType::kKYWD ||
			       t == RE::FormType::kSTAT;
		}

		[[nodiscard]] std::optional<Record> FromJson(const json& a_node)
		{
			if (!a_node.is_object()) {
				return std::nullopt;
			}
			Record r;
			r.formID = Hex(a_node, "id");
			r.owner = a_node.value("owner", std::string{});
			r.baseEdid = a_node.value("base", std::string{});
			r.baseID = Hex(a_node, "baseID");
			r.formType = a_node.value("type", static_cast<std::uint8_t>(0));
			r.factory = a_node.value("factory", false);
			if (r.factory && (!FactoryType(static_cast<RE::FormType>(r.formType)) || r.baseID || !r.baseEdid.empty())) return std::nullopt;
			r.key = a_node.value("key", std::string{});
			r.data = a_node.value("data", json{});
			r.unseen = a_node.value("unseen", 0u);
			r.lastSeenDay = a_node.value("lastSeenDay", -1.0f);
			if ((r.formID >> 24) != 0xFF || r.owner.empty()) {
				return std::nullopt;
			}
			return r;
		}

		[[nodiscard]] json StateJson()
		{
			json rows = json::array();
			for (const auto& [id, rec] : g_records) {
				rows.push_back(ToJson(rec));
			}
			return { { "schema", kSchema }, { "forms", rows }, { "refs", Refs::StateJson() }, { "shared", SaveSidecar::Collect() } };
		}

		[[nodiscard]] RE::TESForm* ResolveBase(const Record& a_rec)
		{
			RE::TESForm* base = nullptr;
			if (!a_rec.baseEdid.empty()) {
				base = Forms::ByEditorID(a_rec.baseEdid);
			}
			if (!base && a_rec.baseID != 0 && (a_rec.baseID >> 24) != 0xFF) {
				base = RE::TESForm::LookupByID(a_rec.baseID);
			}
			if (base && std::to_underlying(base->GetFormType()) != a_rec.formType) {
				return nullptr;
			}
			return base;
		}

		// How many of a_form the player carries (-1: no player yet, e.g. pre-load).
		[[nodiscard]] int Carried(const RE::TESForm* a_form)
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player || g_inPreLoad) {
				return -1;
			}
			int n = 0;
			player->ForEachInventoryItem([&](const RE::BGSInventoryItem& a_item) {
				if (a_item.object == a_form) {
					for (const auto& stack : a_item.stacks) {
						n += static_cast<int>(stack.count);
					}
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return n;
		}

		// Diagnostic: every created (0xFF) item the player carries.
		void LogPlayerCreatedItems()
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player) {
				return;
			}
			std::string line;
			int         n = 0;
			player->ForEachInventoryItem([&](const RE::BGSInventoryItem& a_item) {
				if (!a_item.object) {
					return RE::BSContainer::ForEachResult::kContinue;
				}
				const auto id = static_cast<std::uint32_t>(a_item.object->GetFormID());
				if ((id >> 24) == 0xFF) {
					int count = 0;
					for (const auto& stack : a_item.stacks) {
						count += static_cast<int>(stack.count);
					}
					line += std::format(" {:08X}/type {:02X}/x{}", id, std::to_underlying(a_item.object->GetFormType()), count);
					++n;
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			REX::INFO("[DynamicForms] player carries {} created item kind(s):{}", n, line);
		}

		bool ApplyOwner(RE::TESForm* a_form, const Record& a_rec)
		{
			const auto it = g_owners.find(a_rec.owner);
			if (it == g_owners.end() || !it->second) {
				return true;  // owner not loaded: keep the copy as is
			}
			try {
				return it->second(a_form, a_rec.data);
			} catch (const std::exception& e) {
				REX::WARN("[DynamicForms] {} apply on {:08X} threw: {}", a_rec.owner, a_rec.formID, e.what());
				return false;
			}
		}

		void ParkAll()
		{
			++g_generation;
			for (auto& [id, rec] : g_records) {
				if (RE::TESForm::LookupByID(id)) {
					g_parked.push_back(std::move(rec));
				}
			}
			g_records.clear();
			g_byKey.clear();
		}

		// Load path: the save's records replace the session's. Forms made in
		// this session that the loaded save does not know are parked.
		void RestoreFrom(const json& a_doc)
		{
			std::vector<Record> wanted;
			for (const auto& row : a_doc.value("forms", json::array())) {
				if (auto rec = FromJson(row)) {
					wanted.push_back(std::move(*rec));
				}
			}

			ParkAll();
			std::size_t                kept = 0, rebuilt = 0, dropped = 0;
			std::vector<std::uint32_t> staged;
			staged.reserve(wanted.size());
			for (auto& rec : wanted) {
				RE::TESForm* form = RE::TESForm::LookupByID(rec.formID);
				if (form && std::to_underlying(form->GetFormType()) != rec.formType) {
					REX::WARN("[DynamicForms] {:08X} is now a different form type; dropping {} record.", rec.formID, rec.owner);
					++dropped;
					continue;
				}
				auto* base = ResolveBase(rec);
				if (!form) {
					if (!base && !rec.factory) {
						REX::WARN("[DynamicForms] base '{}' of {:08X} missing; dropping {} record.", rec.baseEdid, rec.formID, rec.owner);
						++dropped;
						continue;
					}
					form = rec.factory ? Engine::CreateEmpty(static_cast<RE::FormType>(rec.formType), rec.formID) : Engine::Clone(base, rec.formID);
					if (!form) {
						REX::WARN("[DynamicForms] could not rebuild {:08X} from '{}'.", rec.formID, rec.baseEdid);
						++dropped;
						continue;
					}
					++rebuilt;
				} else {
					// Engine kept it (same session, or the save carried it).
					// Re-copy from the base so a parked form from another
					// owner's payload does not leak, then apply ours.
					std::erase_if(g_parked, [&](const Record& p) { return p.formID == rec.formID; });
					if (base) {
						(void)Engine::CopyInto(form, base);
					}
					++kept;
				}
				Engine::MarkUsed(rec.formID);
				(void)Engine::RegisterKey(rec.formID);
				if (const auto hi = Engine::DataLoadHighID(); hi != 0 && rec.formID <= hi) {
					REX::WARN("[DynamicForms] {:08X} is inside this session's data-load id range (up to {:08X}); the save loader will move it and items of it may be lost.",
						rec.formID, hi);
				}
				// Pass 1 only makes every record exist (with its key), so an
				// owner's apply in pass 2 can resolve another record by key,
				// the way plugin FormIDs resolve after all records are read.
				IndexKey(rec);
				staged.push_back(rec.formID);
				g_records.emplace(rec.formID, std::move(rec));
			}

			// Pass 2: owners fill their forms.
			for (const auto id : staged) {
				const auto it = g_records.find(id);
				auto*      form = RE::TESForm::LookupByID(id);
				if (it == g_records.end() || !form) {
					continue;
				}
				if (!ApplyOwner(form, it->second)) {
					UnindexKey(it->second);
					g_parked.push_back(std::move(it->second));
					g_records.erase(it);
					++dropped;
					continue;
				}
				if (const int n = Carried(form); n >= 0) {
					REX::INFO("[DynamicForms]   {:08X} {} player carries {}", id, it->second.owner, n);
				}
			}
			if (!g_inPreLoad) {
				LogPlayerCreatedItems();
			}
			REX::INFO("[DynamicForms] restored {} form(s): kept {}, rebuilt {}, dropped {}, parked {}.",
				g_records.size(), kept, rebuilt, dropped, g_parked.size());
			CheckGrowth();
			Refs::RestoreFrom(a_doc, g_inPreLoad);
			if (!g_inPreLoad) {
				const auto shared = a_doc.find("shared");
				SaveSidecar::Deliver(shared != a_doc.end() ? &*shared : nullptr);
			}
		}

		// Save-time scan. Counts every created (0xFF) base form by type, ours
		// vs the rest, and finds which ones still have a copy somewhere the
		// game keeps in memory: an inventory of an actor or a container
		// reference, or a placed reference of it. Unloaded cells are not in
		// memory, so "unseen" means "not seen in loaded data"; that is why
		// collection waits for several saves in a row.
		float GameDays();
		bool  ReferencedInSave(std::uint32_t a_id);

		bool IsCollectibleConduit(const Record& a_record)
		{
			return a_record.owner == "ConduitCraft" && !a_record.factory &&
				a_record.formType == std::to_underlying(RE::FormType::kWEAP) &&
				(a_record.data.contains("conduitCustomCapacity") || a_record.data.contains("conduitReverted"));
		}

		// Call with g_lock held.
		bool HasCollectibleConduits()
		{
			return std::ranges::any_of(g_records, [](const auto& entry) { return IsCollectibleConduit(entry.second); });
		}

		bool Census(const SaveScan::Stamp& stamp)
		{
			const auto t0 = std::chrono::steady_clock::now();
			std::map<std::uint8_t, std::pair<std::uint32_t, std::uint32_t>> byType;  // type -> (ours, other)
			std::vector<RE::TESObjectREFR*> holders;
			std::unordered_set<std::uint32_t> seen, carried, equipped;
			// Created references (spawns, drops, placed objects): flag reads
			// only, no engine calls, so this is safe under the map lock.
			struct RefStats
			{
				std::uint32_t refs{ 0 }, actors{ 0 }, deleted{ 0 }, persistent{ 0 }, disabledNoCell{ 0 }, noCell{ 0 };
			} cr;
			const auto dataLoadHigh = Engine::DataLoadHighID();
			g_mem.clear();
			const bool mapOk = EngineTables::ForEachForm([&](RE::TESForm& a_form) {
				const auto id = static_cast<std::uint32_t>(a_form.GetFormID());
				const auto type = a_form.GetFormType();
				const bool runtime = g_engineSpawns && dataLoadHigh != 0 && (id >> 24) == 0xFF && id > dataLoadHigh;
				if (type == RE::FormType::kREFR || type == RE::FormType::kACHR) {
					auto* ref = static_cast<RE::TESObjectREFR*>(&a_form);
					if ((id >> 24) == 0xFF) {
						(type == RE::FormType::kACHR ? cr.actors : cr.refs)++;
						cr.deleted += ref->IsDeleted();
						cr.persistent += ref->IsPersistent();
						const bool noCell = ref->parentCell == nullptr;
						cr.noCell += noCell;
						cr.disabledNoCell += noCell && ref->IsDisabled();
						if (runtime) {
							const bool live = !ref->IsDeleted();
							g_mem[id] = { static_cast<std::uint8_t>(std::to_underlying(type)), true,
								live && (!noCell || ref->IsPersistent()),
								live && noCell && !ref->IsPersistent() && ref->IsDisabled() };
						}
					}
					const auto* base = ref->data.objectReference.get();
					if (!base) {
						return;
					}
					const auto baseID = static_cast<std::uint32_t>(base->GetFormID());
					if ((baseID >> 24) == 0xFF && !ref->IsDeleted()) {
						seen.insert(baseID);  // a real drop, not a deleted reference
					}
					if (type == RE::FormType::kACHR || base->GetFormType() == RE::FormType::kCONT) {
						holders.push_back(ref);
					}
					return;
				}
				if ((id >> 24) != 0xFF) {
					return;
				}
				auto& row = byType[static_cast<std::uint8_t>(std::to_underlying(type))];
				(g_records.contains(id) ? row.first : row.second)++;
				if (runtime) {
					g_mem[id] = { static_cast<std::uint8_t>(std::to_underlying(type)), false, false };
				}
			});
			if (!mapOk) {
				REX::WARN("[DynamicForms] census: FormID map unavailable.");
				return false;
			}
			if (auto* player = RE::PlayerCharacter::GetSingleton()) {
				holders.push_back(player);
			}
			for (auto* ref : holders) {
				ref->ForEachInventoryItem([&](const RE::BGSInventoryItem& a_item) {
					if (a_item.object) {
						const auto id = static_cast<std::uint32_t>(a_item.object->GetFormID());
						if ((id >> 24) == 0xFF) {
							const auto owned = g_records.find(id);
							if (owned != g_records.end() && IsCollectibleConduit(owned->second) && !a_item.IsEquipped()) {
								bool positive = false;
								for (const auto& stack : a_item.stacks) positive |= stack.count > 0;
								if (!positive) return RE::BSContainer::ForEachResult::kContinue;
							}
							seen.insert(id);
							if (ref == RE::PlayerCharacter::GetSingleton()) carried.insert(id);
							if (a_item.IsEquipped()) equipped.insert(id);
						}
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
			}

			for (const auto id : seen) {
				if (const auto it = g_mem.find(id); it != g_mem.end()) {
					it->second.used = true;
				}
			}
			g_memDay = GameDays();

			std::uint32_t ours = 0, other = 0, otherSeen = 0;
			std::string types;
			for (const auto& [type, n] : byType) {
				ours += n.first;
				other += n.second;
				types += std::format(" {:02X}:{}/{}", type, n.first, n.second);
			}
			for (const auto id : seen) {
				otherSeen += !g_records.contains(id);
			}

			// Snapshot ownership as well as engine references. A tracked
			// drop can be unloaded or intentionally parked for another use.
			g_tracked.clear();
			Refs::ProtectTracked(g_tracked);
			seen.insert(g_tracked.begin(), g_tracked.end());
			Lifetime::Dependencies links;
			Lifetime::Dependencies::Set held, temporary;
			const bool playerReady = RE::PlayerCharacter::GetSingleton() != nullptr;
			for (const auto& [id, rec] : g_records) {
				const auto hooks = g_hooks.find(rec.owner);
				auto* form = RE::TESForm::LookupByID(id);
				if (!form || std::to_underlying(form->GetFormType()) != rec.formType) {
					REX::WARN("[DynamicForms] incomplete registry at {:08X}, deferring collection.", id);
					return false;
				}
				if (hooks != g_hooks.end() && hooks->second.temporaryHold && hooks->second.temporaryHold(form, rec.key))
					temporary.insert(id);
				if (g_records.contains(rec.baseID)) links.edges[id].push_back(rec.baseID);
				if (hooks != g_hooks.end() && hooks->second.links &&
					!hooks->second.links(form, rec.data, links.edges[id])) return false;
				if (!playerReady || !g_owners.contains(rec.owner) || seen.contains(id) || ReferencedInSave(id) ||
					(hooks == g_hooks.end() && rec.owner != "ConduitCraft") ||
					(hooks != g_hooks.end() && hooks->second.pinned && hooks->second.pinned(form, rec.key))) {
					held.insert(id);
				}
			}
			// Actual use resets the clock for every dependency. A parent
			// still in its grace period protects descendants without adding
			// a second 90-day delay per level of the graph.
			links.Protect(held);
			const float today = g_memDay;
			// Only touch weapons present in the stamped snapshot. New crafts
			// made while the worker was scanning belong to a later save.
			const auto path = SnapshotPathFor(g_loadedStem);
			auto doc = playerReady && HasCollectibleConduits() ? ReadDoc(path) : std::optional<json>{};
			std::unordered_map<std::uint32_t, json*> weapons;
			if (doc && doc->contains("forms") && (*doc)["forms"].is_array() &&
				doc->contains("save") && (*doc)["save"].is_object() &&
				(*doc)["save"].value("size", std::uint64_t{}) == stamp.size && Hex((*doc)["save"], "crc") == stamp.crc) {
				for (auto& row : (*doc)["forms"]) {
					if (row.is_object() && row.contains("owner") && row["owner"] == "ConduitCraft")
						weapons.emplace(Hex(row, "id"), &row);
				}
			}
			bool edited = false;
			std::vector<std::uint32_t> dropped;
			for (auto& [id, rec] : g_records) {
				if (IsCollectibleConduit(rec)) {
					const auto row = weapons.find(id);
					if (row == weapons.end() || !g_owners.contains(rec.owner) || *row->second != ToJson(rec)) {
						held.insert(id);
						continue;
					}
					float away = rec.data.value("conduitAwayDay", -1.0f);
					const bool reverted = rec.data.contains("conduitReverted");
					const auto action = Lifetime::Conduit(away, today, g_minUnusedDays, carried.contains(id),
						held.contains(id), equipped.contains(id), reverted);
					if (action == Lifetime::ConduitAction::retire) {
						dropped.push_back(id);
						continue;
					}
					held.insert(id);
					if (action == Lifetime::ConduitAction::revert) {
						auto* base = ResolveBase(rec);
						if (!base || (IdOf(base) >> 24) == 0xFF) continue;
						auto reset = rec;
						reset.data = json{ { "base", rec.data.value("base", rec.baseEdid) }, { "conduitReverted", true } };
						if (!ApplyOwner(RE::TESForm::LookupByID(id), reset)) continue;
						rec.data = std::move(reset.data);
						REX::INFO("[DynamicForms] reverted absent player's Conduit {:08X} to base, retaining referenced ID.", id);
					} else if (!reverted && away != rec.data.value("conduitAwayDay", -1.0f)) {
						if (away < 0) rec.data.erase("conduitAwayDay");
						else rec.data["conduitAwayDay"] = away;
					} else continue;
					*row->second = ToJson(rec);
					edited = true;
					continue;
				}
				const bool idle = Lifetime::Observe(rec.lastSeenDay, rec.unseen, today, g_minUnusedDays,
					held.contains(id), temporary.contains(id));
				if (idle && g_collect) dropped.push_back(id);
				else held.insert(id);
			}
			if (!dropped.empty()) links.Protect(held);
			std::unordered_set<std::string> changed;
			std::size_t collected = 0;
			for (const auto id : dropped) {
				auto it = g_records.find(id);
				auto& rec = it->second;
				if (held.contains(id)) continue;
				if (IsCollectibleConduit(rec)) {
					*weapons.at(id) = nullptr;
					edited = true;
					REX::INFO("[DynamicForms] retired unreferenced Conduit {:08X}, recipe retained.", id);
				}
				changed.insert(rec.owner);
				UnindexKey(rec);
				g_parked.push_back(std::move(rec));
				g_records.erase(it);
				++collected;
			}
			if (edited) {
				auto& forms = (*doc)["forms"];
				forms.erase(std::remove(forms.begin(), forms.end(), nullptr), forms.end());
				// Preserve the captured shared payload, including ConduitGunRecipes.
				if (WriteFile(path, *doc)) Flush();
			}
			for (const auto& owner : changed) {
				const auto hooks = g_hooks.find(owner);
				if (hooks != g_hooks.end() && hooks->second.prune) hooks->second.prune();
			}
			const auto ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
			REX::INFO("[DynamicForms] census: created references {} + actors {}: deleted {}, persistent {}, no cell {} (disabled {}).",
				cr.refs, cr.actors, cr.deleted, cr.persistent, cr.noCell, cr.disabledNoCell);
			REX::INFO("[DynamicForms] census: created base forms ours {} / other {} (other with a copy in loaded data: {}); "
					  "{} holder(s) scanned; collected {}; {:.1f} ms. type:ours/other{}",
				ours, other, otherSeen, holders.size(), collected, ms, types);
			return true;
		}

		// In-game days since the start (GameDaysPassed), -1 when unavailable.
		[[nodiscard]] float GameDays()
		{
			static RE::TESGlobal* g = nullptr;
			if (!g) {
				g = Forms::ByEditorID<RE::TESGlobal>("GameDaysPassed");
				if (!g) {
					if (auto* f = RE::TESForm::LookupByID(0x39); f && f->Is(RE::FormType::kGLOB)) {
						g = static_cast<RE::TESGlobal*>(f);
					}
				}
			}
			return g ? g->GetValue() : -1.0f;
		}

		// Whether the newest save of this session still refers to a_id
		// (unloaded cells, containers, quest aliases). True when no save has
		// been scanned yet, so nothing is collected on a guess.
		[[nodiscard]] bool ReferencedInSave(std::uint32_t a_id)
		{
			return !g_scan || !g_scan->ok || g_scan->Referenced(a_id);
		}

		[[nodiscard]] fs::path SpawnsPathFor(std::string_view a_stem)
		{
			auto p = SnapshotPathFor(a_stem);
			return p.empty() ? p : p.replace_extension(".spawns.json");
		}

		void LoadSpawns(std::string_view a_stem)
		{
			g_spawns.clear();
			g_removable.clear();
			g_scan.reset();
			const auto doc = ReadDoc(SpawnsPathFor(a_stem));
			if (!doc) {
				return;
			}
			for (const auto& row : doc->value("unreferenced", json::array())) {
				const auto id = Hex(row, "id");
				if ((id >> 24) == 0xFF) {
					g_spawns[id] = { row.value("type", std::uint8_t{ 0 }), row.value("ref", false), row.value("lastUsedDay", -1.0f) };
				}
			}
			REX::INFO("[DynamicForms] spawns: {} unreferenced runtime id(s) carried over from '{}'.", g_spawns.size(), a_stem);
		}

		// Hands old unreferenced spawned references back to the engine:
		// SetDelete(true) on the reference, nothing else. The engine erases
		// the change record, and its own sweep after the next save releases
		// the id (tools/re/out/dynforms-gc-*.txt). Every condition is checked
		// again on the live form, because the scan is a few frames old.
		void RemoveSpawns(bool a_testInWorld = false, std::size_t a_limit = 512)
		{
			const std::size_t kPerPass = a_limit;
			const auto          dataLoadHigh = Engine::DataLoadHighID();
			std::size_t         removed = 0, skipped = 0;
			for (const auto id : g_removable) {
				if (removed >= kPerPass) {
					break;
				}
				auto* form = RE::TESForm::LookupByID(id);
				if (!form || !(form->Is(RE::FormType::kREFR) || form->Is(RE::FormType::kACHR)) || dataLoadHigh == 0 || id <= dataLoadHigh) {
					++skipped;
					continue;
				}
				auto*      ref = static_cast<RE::TESObjectREFR*>(form);
				const auto flags = static_cast<std::uint32_t>(ref->GetFormFlags().underlying());
				const bool parked = a_testInWorld || (ref->IsDisabled() && ref->parentCell == nullptr);
				if (ref->IsDeleted() || !parked || ref->IsPersistent() || Refs::IsDynamic(ref) ||
					(flags & (1u << 14)) != 0 || ref == RE::PlayerCharacter::GetSingleton()) {
					++skipped;
					continue;
				}
				ref->SetDelete(true);
				g_spawns.erase(id);
				++removed;
			}
			g_removable.clear();
			REX::INFO("[DynamicForms] spawns: removed {} old unreferenced reference(s) ({} no longer qualified); the engine frees their ids after the next save.",
				removed, skipped);
		}

		// Main thread, after the save file was scanned on a worker. Decides
		// per runtime-created id the save keeps whether anything still refers
		// to it: another record in the save, the undecoded global data, a
		// cell or an inventory in memory.
		void ApplyScan(const SaveScan::Stamp& stamp, std::uint64_t generation, const std::string& a_stem, SaveScan::Result&& a_result, double a_ms)
		{
			std::scoped_lock lock(g_lock);
			if (generation != g_generation || a_stem != g_loadedStem) return;
			if (!a_result.ok) {
				REX::WARN("[DynamicForms] spawns: could not read save '{}' ({}); nothing is removed.", a_stem, a_result.why);
				g_scan.reset();
				g_removable.clear();
				return;
			}
			auto scan = std::make_shared<const SaveScan::Result>(std::move(a_result));
			g_scan = scan;
			// Run once on the main thread against this exact save, never the
			// previous save or a partially written replacement.
			g_removable.clear();
			if (!Census(stamp)) return;
			SaveHeadroom::Report(a_stem, SavesDir() / (a_stem + ".sfs"), *scan);
			Refs::OnSaveScanned(scan->listed);
			if (!g_engineSpawns) return;
			const float today = g_memDay;
			std::unordered_map<std::uint32_t, Spawn> next;
			std::map<std::uint8_t, std::pair<std::uint32_t, std::uint32_t>> byType;  // type -> (kept, unreferenced)
			std::uint32_t runtime = 0, refs = 0, unref = 0, notLoaded = 0;
			// Parked runtime references in memory: how many the save keeps and
			// what still names them (shows where removal candidates drop out).
			std::uint32_t idleMem = 0, idleKept = 0, idleByRecord = 0, idleByGlobal = 0;
			{
				const std::unordered_set<std::uint32_t> kept(scan->listed.begin(), scan->listed.end());
				for (const auto& [id, mi] : g_mem) {
					if (!mi.ref || !mi.idle) {
						continue;
					}
					++idleMem;
					if (!kept.contains(id)) {
						continue;
					}
					++idleKept;
					idleByRecord += scan->referenced.contains(id);
					idleByGlobal += !scan->referenced.contains(id) && scan->maybeReferenced.contains(id);
				}
			}
			g_removable.clear();
			// Avoid scanning the entire parked pool for every ID in a large save.
			for (const auto& rec : g_parked) g_tracked.insert(rec.formID);
			for (const auto id : scan->listed) {
				if (id <= scan->dataLoadHigh || g_records.contains(id) || g_tracked.contains(id)) {
					continue;
				}
				++runtime;
				const auto mem = g_mem.find(id);
				if (mem == g_mem.end()) {
					++notLoaded;  // kept by the save but no form in memory: left alone
					continue;
				}
				refs += mem->second.ref;
				auto& row = byType[mem->second.type];
				++row.first;
				// A reference counts only when it is parked: disabled, in no
				// cell, not persistent. Anything else is still in the world.
				if (mem->second.used || (mem->second.ref && !mem->second.idle) || scan->Referenced(id)) {
					continue;
				}
				++unref;
				++row.second;
				Spawn sp{ mem->second.type, mem->second.ref, today };
				if (const auto old = g_spawns.find(id); old != g_spawns.end() && old->second.type == sp.type && old->second.ref == sp.ref &&
					old->second.lastUsedDay >= 0.0f && old->second.lastUsedDay <= today) {
					sp.lastUsedDay = old->second.lastUsedDay;  // the clock keeps running
				}
				// Only references can be handed back to the engine safely.
				if (sp.ref && today >= 0.0f && sp.lastUsedDay >= 0.0f && today - sp.lastUsedDay >= g_minUnusedDays) {
					g_removable.push_back(id);
				}
				next.emplace(id, sp);
			}
			g_spawns = std::move(next);

			json rows = json::array();
			for (const auto& [id, sp] : g_spawns) {
				rows.push_back({ { "id", std::format("{:08X}", id) }, { "type", sp.type }, { "ref", sp.ref }, { "lastUsedDay", sp.lastUsedDay } });
			}
			WriteFile(SpawnsPathFor(a_stem), json{ { "schema", kSchema }, { "day", today }, { "unreferenced", std::move(rows) } });

			std::string types;
			for (const auto& [type, n] : byType) {
				types += std::format(" {:02X}:{}/{}", type, n.first, n.second);
			}
			REX::INFO("[DynamicForms] spawns: save '{}' keeps {} created id(s), {} made at runtime (above {:08X}): {} reference(s), {} base form(s), {} not in memory. "
					  "{} change form(s); referenced by other records {}, possibly by global data {}; scan {:.0f} ms.",
				a_stem, scan->listed.size(), runtime, scan->dataLoadHigh, refs, runtime - notLoaded - refs, notLoaded,
				scan->changeForms, scan->referenced.size(), scan->maybeReferenced.size(), a_ms);
			REX::INFO("[DynamicForms] spawns: {} unreferenced, {} reference(s) of them for >= {:.0f} in-game day(s) (day {:.1f}); removal {}. type:kept/unreferenced{}",
				unref, g_removable.size(), g_minUnusedDays, today, g_collectSpawns ? "on" : "off (CollectEngineSpawns=false)", types);
			REX::INFO("[DynamicForms] spawns: parked runtime references in memory {} (disabled, no cell, not persistent): kept by the save {}, "
					  "of those named by another record {}, possibly by global data {}.",
				idleMem, idleKept, idleByRecord, idleByGlobal);
			if (g_collectSpawns && !g_removable.empty()) {
				RemoveSpawns();
			}
			if (g_testRemoveInWorld > 0) {
				// Test only (TestRemoveInWorld): proves the delete path on
				// references that ARE in the world. Never set this in a real game.
				for (const auto& [id, mi] : g_mem) {
					if (mi.ref && mi.type == std::to_underlying(RE::FormType::kREFR) && !scan->referenced.contains(id) &&
						scan->own.contains(id)) {
						g_removable.push_back(id);
					}
				}
				REX::WARN("[DynamicForms] spawns: TEST deleting up to {} of {} in-world created reference(s) (TestRemoveInWorld).",
					g_testRemoveInWorld, g_removable.size());
				RemoveSpawns(true, g_testRemoveInWorld);
				g_testRemoveInWorld = 0;  // once per session
			}
		}

		void ScanSave(const std::string& a_stem, const SaveScan::Stamp& stamp)
		{
			std::scoped_lock guard(g_lock);
			const auto generation = ++g_generation;
			if (!g_engineSpawns && !g_collect && !g_census) {
				std::scoped_lock lock(g_lock);
				if (!HasCollectibleConduits()) return;
			}
			const auto file = SavesDir() / (a_stem + ".sfs");
			struct Out
			{
				SaveScan::Result result;
				double           ms{ 0 };
			};
			Jobs::Submit<Out>(
				[file, stamp]() {
					const auto t0 = std::chrono::steady_clock::now();
					Out out;
					// The file may still be open for writing right after the event.
					for (int attempt = 0; attempt < 8; ++attempt) {
						out.result = SaveScan::Scan(file);
						if (out.result.ok) {
							break;
						}
						std::this_thread::sleep_for(std::chrono::milliseconds(500));
					}
					if (out.result.ok && SaveScan::StampOf(file) != stamp) {
						out.result.ok = false;
						out.result.why = "save changed during scan";
					}
					out.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
					return out;
				},
				[a_stem, generation, stamp](Out&& a_out) { ApplyScan(stamp, generation, a_stem, std::move(a_out.result), a_out.ms); });
		}

		// Console saves can emit kBegin alone. Use the state captured at
		// begin, not whatever the player owns several seconds later.
		void WatchSave(std::uint64_t generation, fs::file_time_type began, json state)
		{
			struct Written
			{
				std::string stem;
				SaveScan::Stamp stamp;
			};
			auto result = std::make_shared<Written>();
			auto detect = [began, generation] {
					const auto dir = SavesDir();
					if (dir.empty()) return Written{};
					Written last;
					for (int retry = 0; retry < 12; ++retry) {
						{
							std::scoped_lock lock(g_lock);
							if (generation != g_generation) return Written{};
						}
						std::this_thread::sleep_for(std::chrono::milliseconds(400));
						std::error_code ec;
						fs::path file;
						for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
							if (it->path().extension() != ".sfs") continue;
							const auto time = it->last_write_time(ec);
							if (ec) return Written{};
							if (time < began) continue;
							if (!file.empty()) return Written{};  // ambiguous
							file = it->path();
						}
						if (ec) return Written{};
						if (file.empty()) continue;
						Written now{ file.stem().string(), SaveScan::StampOf(file) };
						if (now.stamp.ok && now.stem == last.stem && now.stamp == last.stamp &&
							SaveScan::Scan(file).ok && SaveScan::StampOf(file) == now.stamp) return now;
						last = std::move(now);
					}
					return Written{};
				};
			(void)Jobs::TrySubmit([detect, result] { *result = detect(); },
				[generation, state = std::move(state), result]() mutable {
					const auto& save = *result;
					std::scoped_lock lock(g_lock);
					if (generation != g_generation || save.stem.empty()) return;
					const auto manager = ManagerStem();
					if (!manager.empty() && manager != save.stem && manager != g_loadedStem) return;
					const auto path = SnapshotPathFor(save.stem);
					if (path.empty()) return;
					state["save"] = { { "size", save.stamp.size }, { "crc", std::format("{:08X}", save.stamp.crc) } };
					if (!WriteFile(path, state)) return;
					g_loadedStem = save.stem;
					++g_snapshotSeq[g_loadedStem];
					g_checkedStem.clear();
					REX::INFO("[DynamicForms] verified begin-only save '{}'.", save.stem);
					ScanSave(save.stem, save.stamp);
				});
		}

		[[nodiscard]] bool IsSaveOp(RE::SaveLoadEvent::OpType a_op)
		{
			using Op = RE::SaveLoadEvent::OpType;
			switch (a_op) {
			case Op::kAutosave:
			case Op::kQuicksave:
			case Op::kManualSave:
			case Op::kExitSaveToMainMenu:
			case Op::kExitSaveToDesktop:
				return true;
			default:
				return false;
			}
		}

		[[nodiscard]] bool IsLoadOp(RE::SaveLoadEvent::OpType a_op)
		{
			using Op = RE::SaveLoadEvent::OpType;
			switch (a_op) {
			case Op::kLoadMostRecent:
			case Op::kQuickload:
			case Op::kLoad:
			case Op::kLoadNamedFile:
				return true;
			default:
				return false;
			}
		}

		void QueueRestore()
		{
			if (MainThread::Available()) {
				MainThread::Post([]() { Restore(); });
			} else {
				Restore();
			}
		}

		class SaveLoadSink final : public RE::BSTEventSink<RE::SaveLoadEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::SaveLoadEvent& a_event,
				RE::BSTEventSource<RE::SaveLoadEvent>*) override
			{
				using Status = RE::SaveLoadEvent::Status;
				REX::INFO("[DynamicForms] SaveLoadEvent op {} status {}.",
					std::to_underlying(a_event.opType), std::to_underlying(a_event.status));
				// Save ops never report kSaveCompleted (4) on 1.16.244 (seen
				// 2026-12-09: console save gave only kBegin): any non-failed
				// status after kBegin counts as "written".
				const bool saveDone = IsSaveOp(a_event.opType) && a_event.status != Status::kBegin &&
				                      a_event.status != Status::kFailed;
				if (a_event.status == Status::kBegin && IsLoadOp(a_event.opType)) {
					{ std::scoped_lock lock(g_lock); ++g_generation; }
					// Before the save's data is read: rebuild its forms with
					// their saved ids. SFSE kPreLoadGame never arrives on 0.2.17.
					const auto stem = LoadingStem();
					REX::INFO("[DynamicForms] load begin (op {}): loading '{}' (manager '{}').",
						std::to_underlying(a_event.opType), stem, ManagerStem());
					if (!stem.empty() && stem != g_loadedStem) {
						PreLoad(stem);
					} else {
						// The game opens the .sfs after this event: rebuild then.
						g_loadPending = true;
					}
				} else if (a_event.status == Status::kBegin && IsSaveOp(a_event.opType)) {
					const auto began = fs::file_time_type::clock::now();
					std::scoped_lock lock(g_lock);
					++g_generation;
					g_scan.reset();
					g_removable.clear();
					Refs::OnSaveBegin();
					auto state = StateJson();
					WriteFile(LivePath(), state);
					WatchSave(g_generation, began, std::move(state));
				} else if (IsSaveOp(a_event.opType) && a_event.status == Status::kFailed) {
					std::scoped_lock lock(g_lock);
					++g_generation;
				} else if (saveDone) {
					REX::INFO("[DynamicForms] save completed: manager '{}', newest file '{}'.", ManagerStem(), NewestSaveStem(0));
					Snapshot();  // scan only after the save stamp is stable
				} else if (a_event.status == Status::kLoadSucceeded && IsLoadOp(a_event.opType)) {
					QueueRestore();
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};
		SaveLoadSink g_saveSink;
	}

	void Install()
	{
		std::scoped_lock lock(g_lock);
		if (g_installed) {
			return;
		}
		g_installed = true;
		const auto ini = Ini::FromPluginModule("MadScience.ini");
		g_brewingAlways = ini.GetBool("DynamicForms", "BrewingAlways", false);
		g_census = ini.GetBool("DynamicForms", "Census", true);
		g_collect = ini.GetBool("DynamicForms", "CollectUnused", false);
		g_engineSpawns = ini.GetBool("DynamicForms", "EngineSpawns", true);
		g_collectSpawns = ini.GetBool("DynamicForms", "CollectEngineSpawns", false);
		g_testRemoveInWorld = static_cast<std::uint32_t>(std::clamp<std::int64_t>(ini.GetInt("DynamicForms", "TestRemoveInWorld", 0), 0, 512));
		g_minUnusedDays = static_cast<float>(std::max<std::int64_t>(0, ini.GetInt("DynamicForms", "MinUnusedDays", 90)));
		g_softOwnerLimit = ini.GetInt("DynamicForms", "SoftOwnerLimit", 20000);
		if (!ini.GetBool("DynamicForms", "Enabled", true)) {
			REX::INFO("[DynamicForms] off (MadScience.ini [DynamicForms] Enabled=false).");
			return;
		}
		std::string why;
		SaveFileSpy::Install();
		SaveFileSpy::SetOnOpen(&OnSaveOpened);
		g_available = Engine::Probe(why);
		if (g_available) {
			Refs::Configure(ini);
		}
		if (!g_available) {
			REX::WARN("[DynamicForms] engine probe failed ({}): dynamic forms off, owners keep their fallback.", why);
			return;
		}
		if (auto* save = RE::SaveLoadEvent::GetEventSource()) {
			save->RegisterSink(&g_saveSink);
		} else {
			REX::WARN("[DynamicForms] SaveLoadEvent source missing: forms will not persist.");
		}
		REX::INFO("[DynamicForms] ready (sidecar per save, no cosave).");
	}

	bool Available()
	{
		return g_available;
	}

	bool BrewingAlways()
	{
		return g_available && g_brewingAlways;
	}

	bool InEarlyRestore()
	{
		// Only meaningful inside an ApplyFn, which runs under g_lock on the
		// thread that set the flag.
		return g_inPreLoad;
	}

	namespace
	{
		std::unordered_map<std::string, std::size_t> OwnerCounts()
		{
			std::unordered_map<std::string, std::size_t> counts;
			for (const auto& [id, rec] : g_records) {
				++counts[rec.owner];
			}
			return counts;
		}

		// Per-owner record counts (like a plugin's record count) and one
		// warning per owner when it passes [DynamicForms] SoftOwnerLimit.
		void CheckGrowth()
		{
			std::string line;
			for (const auto& [owner, n] : OwnerCounts()) {
				line += std::format(" {}={}", owner, n);
				if (g_softOwnerLimit > 0 && static_cast<std::int64_t>(n) > g_softOwnerLimit && !g_warnedSize[owner]) {
					g_warnedSize[owner] = true;
					REX::WARN("[DynamicForms] owner '{}' holds {} records, past the soft size {} ([DynamicForms] SoftOwnerLimit).",
						owner, n, g_softOwnerLimit);
				}
			}
			REX::INFO("[DynamicForms] records per owner:{}", line.empty() ? " none" : line);
		}
	}

	void RegisterOwner(std::string_view a_owner, ApplyFn a_apply)
	{
		std::scoped_lock lock(g_lock);
		g_owners[std::string{ a_owner }] = std::move(a_apply);
	}

	void RegisterLifetime(std::string_view owner, PinFn pinned, std::function<void()> prune, LinksFn links, PinFn temporaryHold)
	{
		std::scoped_lock lock(g_lock);
		g_hooks[std::string{ owner }] = { std::move(pinned), std::move(prune), std::move(links), std::move(temporaryHold) };
	}

	void Touch(const RE::TESForm* form)
	{
		if (!form) return;
		std::scoped_lock lock(g_lock);
		if (const auto it = g_records.find(IdOf(form)); it != g_records.end()) {
			it->second.lastSeenDay = -1;
			it->second.unseen = 0;
		}
	}

	static RE::TESForm* CreateImpl(RE::FormType type, std::string_view a_owner, RE::TESForm* a_base, json a_data, std::string_view a_key)
	{
		std::scoped_lock lock(g_lock);
		if (!g_available || a_owner.empty() || (!a_base && !FactoryType(type))) {
			return nullptr;
		}
		// A named record exists once per owner, like an EditorID in a plugin:
		// asking again for the same key returns the existing form.
		if (!a_key.empty()) {
			if (const auto it = g_byKey.find(KeySlot(a_owner, a_key)); it != g_byKey.end()) {
				if (auto* existing = Find(a_owner, a_key)) {
					if (existing->GetFormType() == type) Touch(existing);
					return existing->GetFormType() == type ? existing : nullptr;
				}
				g_byKey.erase(it);
			}
		}
		Record rec;
		rec.owner = std::string{ a_owner };
		rec.key = std::string{ a_key };
		rec.formType = static_cast<std::uint8_t>(std::to_underlying(type));
		rec.factory = !a_base;
		if (a_base) {
			// The engine drops most EditorIDs; EditorIDIndex keeps them.
			if (const auto edid = EditorIDIndex::EditorIDOf(IdOf(a_base)); !edid.empty()) {
				rec.baseEdid = std::string{ edid };
			} else if (const char* raw = a_base->GetFormEditorID(); raw && raw[0]) {
				rec.baseEdid = raw;
			}
			rec.baseID = IdOf(a_base);
		}
		rec.data = std::move(a_data);

		RE::TESForm* form = nullptr;
		// Reuse a parked form of the same type first: created IDs are not
		// unlimited, and the engine may keep references to them.
		for (auto it = g_parked.begin(); it != g_parked.end(); ++it) {
			if (!Lifetime::Compatible(*it, rec) || g_records.contains(it->formID)) {
				continue;
			}
			auto* parked = RE::TESForm::LookupByID(it->formID);
			if (parked && parked->GetFormType() == type && (rec.factory || Engine::CopyInto(parked, a_base))) {
				Engine::MarkUsed(it->formID);
				form = parked;
				g_parked.erase(it);
				break;
			}
		}
		if (!form) {
			form = a_base ? Engine::Clone(a_base, 0) : Engine::CreateEmpty(type, 0);
		}
		if (!form) {
			REX::WARN("[DynamicForms] {}: could not copy '{}' ({:08X}).", rec.owner, rec.baseEdid, rec.baseID);
			return nullptr;
		}
		rec.formID = IdOf(form);
		REX::INFO("[DynamicForms] {}: {:08X} from '{}'{}.", rec.owner, rec.formID, rec.baseEdid,
			rec.key.empty() ? std::string{} : std::format(" as '{}'", rec.key));
		IndexKey(rec);
		const auto owner = rec.owner;
		g_records[rec.formID] = std::move(rec);
		if (g_softOwnerLimit > 0 && !g_warnedSize[owner]) {
			std::size_t n = 0;
			for (const auto& [id, r] : g_records) {
				n += r.owner == owner ? 1 : 0;
			}
			if (static_cast<std::int64_t>(n) > g_softOwnerLimit) {
				CheckGrowth();
			}
		}
		return form;
	}

	RE::TESForm* Create(std::string_view a_owner, RE::TESForm* a_base, json a_data, std::string_view a_key)
	{
		return a_base ? CreateImpl(a_base->GetFormType(), a_owner, a_base, std::move(a_data), a_key) : nullptr;
	}

	RE::TESForm* CreateNew(std::string_view owner, RE::FormType type, json data, std::string_view key)
	{
		return CreateImpl(type, owner, nullptr, std::move(data), key);
	}

	void SetData(RE::TESForm* a_form, json a_data)
	{
		std::scoped_lock lock(g_lock);
		if (const auto it = g_records.find(IdOf(a_form)); it != g_records.end()) {
			it->second.data = std::move(a_data);
			Touch(a_form);
		}
	}

	json Data(const RE::TESForm* a_form)
	{
		std::scoped_lock lock(g_lock);
		const auto it = g_records.find(IdOf(a_form));
		return it == g_records.end() ? json{} : it->second.data;
	}

	bool Dispose(RE::TESForm* a_form)
	{
		std::scoped_lock lock(g_lock);
		const auto it = g_records.find(IdOf(a_form));
		if (it == g_records.end()) {
			return false;
		}
		UnindexKey(it->second);
		g_parked.push_back(std::move(it->second));
		g_records.erase(it);
		return true;
	}

	RE::TESForm* Find(std::string_view a_owner, std::string_view a_key)
	{
		std::scoped_lock lock(g_lock);
		const auto it = g_byKey.find(KeySlot(a_owner, a_key));
		if (it == g_byKey.end() || !g_records.contains(it->second) ||
			g_records.at(it->second).owner != a_owner || g_records.at(it->second).key != a_key) {
			return nullptr;
		}
		return RE::TESForm::LookupByID(it->second);
	}

	std::string KeyOf(const RE::TESForm* a_form)
	{
		std::scoped_lock lock(g_lock);
		const auto it = a_form ? g_records.find(IdOf(a_form)) : g_records.end();
		return it == g_records.end() ? std::string{} : it->second.key;
	}

	bool SetKey(RE::TESForm* a_form, std::string_view a_key)
	{
		std::scoped_lock lock(g_lock);
		const auto it = a_form ? g_records.find(IdOf(a_form)) : g_records.end();
		if (it == g_records.end()) {
			return false;
		}
		if (!a_key.empty()) {
			if (const auto other = g_byKey.find(KeySlot(it->second.owner, a_key));
				other != g_byKey.end() && other->second != it->first && g_records.contains(other->second)) {
				REX::WARN("[DynamicForms] {}: key '{}' already names {:08X}; not given to {:08X}.", it->second.owner, a_key,
					other->second, it->first);
				return false;
			}
		}
		UnindexKey(it->second);
		it->second.key = std::string{ a_key };
		Touch(a_form);
		IndexKey(it->second);
		return true;
	}

	bool IsDynamic(const RE::TESForm* a_form)
	{
		std::scoped_lock lock(g_lock);
		return g_records.contains(IdOf(a_form));
	}

	std::vector<RE::TESForm*> Owned(std::string_view a_owner)
	{
		std::scoped_lock lock(g_lock);
		std::vector<RE::TESForm*> out;
		for (const auto& [id, rec] : g_records) {
			if (rec.owner == a_owner) {
				if (auto* f = RE::TESForm::LookupByID(id)) {
					out.push_back(f);
				}
			}
		}
		return out;
	}

	void Flush()
	{
		std::scoped_lock lock(g_lock);
		if (!g_available) {
			return;
		}
		WriteFile(LivePath(), StateJson());
	}

	void Snapshot()
	{
		std::scoped_lock lock(g_lock);
		if (!g_available) {
			return;
		}
		const auto path = SnapshotPath();
		if (path.empty()) {
			REX::WARN("[DynamicForms] snapshot skipped: no save name (manager empty, no recent .sfs).");
			return;
		}
		if (!WriteFile(path, StateJson())) return;
		g_loadedStem = path.stem().string();  // this session now continues from it
		++g_snapshotSeq[g_loadedStem];
		g_checkedStem.clear();
		StampSidecar(g_loadedStem);
		REX::INFO("[DynamicForms] snapshot {} ({} form(s)).", path.string(), g_records.size());
	}

	void Restore()
	{
		std::scoped_lock lock(g_lock);
		if (!g_available) {
			return;
		}
		const auto stem = g_loadedStem.empty() ? ManagerStem() : g_loadedStem;
		const auto doc = ReadSaveDoc(stem);
		if (!doc) {
			// Save made before this module existed, without it, or another
			// save of the same name: nothing of the previous game carries over.
			REX::INFO("[DynamicForms] no sidecar for this save ('{}'): starting empty.", stem);
			ParkAll();
			Refs::Reset();
			SaveSidecar::Deliver(nullptr);
			return;
		}
		RestoreFrom(*doc);
	}

	void PreLoad(std::string_view a_saveName)
	{
		std::scoped_lock lock(g_lock);
		if (!g_available) {
			return;
		}
		++g_generation;
		g_loadedStem = StemOf(a_saveName);
		const auto path = SnapshotPathFor(g_loadedStem);
		REX::INFO("[DynamicForms] pre-load '{}' -> {}", g_loadedStem, path.string());
		g_checkedStem.clear();  // the file on disk may have changed since the last check
		const auto doc = ReadSaveDoc(g_loadedStem);
		g_spawns.clear();
		g_removable.clear();
		g_scan.reset();
		if (doc) {
			LoadSpawns(g_loadedStem);
		}
		if (doc) {
			g_inPreLoad = true;
			RestoreFrom(*doc);
			g_inPreLoad = false;
		}
	}

	namespace
	{
		void OnSaveOpened(const std::string& a_stem)
		{
			// The main menu also reads every save's header: act (and log)
			// only while a load is pending.
			if (std::exchange(g_loadPending, false)) {
				REX::INFO("[DynamicForms] save file opened for the pending load: '{}'.", a_stem);
				PreLoad(a_stem);
			}
		}
	}

	void Dump()
	{
		std::scoped_lock lock(g_lock);
		REX::INFO("[DynamicForms] {} live, {} parked, {} owner(s).", g_records.size(), g_parked.size(), g_owners.size());
		for (const auto& [id, rec] : g_records) {
			REX::INFO("[DynamicForms]   {:08X} {} base='{}' type={}{}", id, rec.owner, rec.baseEdid, rec.formType,
				rec.key.empty() ? std::string{} : std::format(" key='{}'", rec.key));
		}
		CheckGrowth();
		Refs::Dump();
	}
}
