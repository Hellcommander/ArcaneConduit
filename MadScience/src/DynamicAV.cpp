#include "DynamicAV.h"

#include "DynamicAVFormula.h"
#include "SaveFileSpy.h"
#include "Util/Bus.h"
#include "Util/EditorIDIndex.h"
#include "Util/FormLookup.h"
#include "Util/Ini.h"
#include "Util/MainThread.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValueInfo.h"
#include "RE/B/BGSKeyword.h"
#include "RE/B/BGSKeywordForm.h"
#include "RE/B/BGSSaveLoad.h"
#include "RE/B/BSTEvent.h"
#include "RE/E/Events.h"
#include "RE/T/TESNPC.h"
#include "RE/T/TESObjectREFR.h"
#include "RE/T/TESRace.h"

#include "REX/LOG.h"

#include <nlohmann/json.hpp>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <format>
#include <fstream>
#include <mutex>
#include <shared_mutex>
#include <unordered_map>
#include <unordered_set>

namespace SFCF::DynamicAV
{
	namespace
	{
		namespace fs = std::filesystem;
		using json = nlohmann::json;

		constexpr int           kSchema = 1;
		constexpr std::uint32_t kPlayerID = 0x14;
		constexpr auto          kTopic = "Actor.Value.Changed";
		constexpr int           kMaxDepth = 16;     // functional values reading functional values
		constexpr double        kTickSeconds = 0.25;

		struct Def
		{
			Declaration                            decl;
			std::shared_ptr<const Formula::Program> program;
			std::uint32_t                          keywordID{ 0 };
			Setter                                 setter;
		};

		struct Slot
		{
			std::string                name;  // as declared / as the AVIF's EditorID was asked
			Kind                       kind{ Kind::kNone };
			std::uint32_t              avifID{ 0 };
			std::shared_ptr<const Def> def;
		};

		struct View
		{
			Kind                       kind{ Kind::kNone };
			std::uint32_t              avifID{ 0 };
			std::shared_ptr<const Def> def;
		};

		struct Entry
		{
			float  base{ 0.0f };
			float  mod{ 0.0f };
			float  damage{ 0.0f };
			double lastDamage{ 0.0 };
		};

		struct List
		{
			std::string                name;
			std::vector<std::uint32_t> forms;
			std::vector<std::uint32_t> seed;      // from a declaration file
			bool                       declared{ false };
		};

		std::shared_mutex                          g_lock;
		std::deque<Slot>                           g_slots;   // handle = index + 1; never shrinks
		std::unordered_map<std::string, Handle>    g_byName;  // lower-case
		std::unordered_map<std::uint64_t, Entry>   g_store;   // (ref << 32) | handle
		std::unordered_set<std::uint64_t>          g_regen;   // store keys with damage and a regen rate
		std::vector<json>                          g_orphans; // saved rows of undeclared values
		std::unordered_map<std::string, List>      g_lists;   // lower-case

		std::mutex                                 g_evalLock;
		std::unordered_map<std::string, Evaluator> g_evaluators;  // lower-case

		std::atomic_bool g_installed{ false };
		bool             g_persist{ true };
		std::string      g_currentStem;     // save the session came from / last went to
		std::uint64_t    g_playerID{ 0 };   // BGSSaveLoadManager::currentPlayerID at the last restore
		bool             g_playerKnown{ false };  // g_playerID belongs to the running game (0 is a valid id: fresh coc games)
		json             g_pendingSave;     // state captured when a save began
		thread_local int t_depth{ 0 };

		// ------------------------------------------------------------ helpers

		[[nodiscard]] std::string Lower(std::string_view a_text)
		{
			std::string s{ a_text };
			std::ranges::transform(s, s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return s;
		}

		[[nodiscard]] std::uint32_t IdOf(const RE::TESForm* a_form)
		{
			return a_form ? static_cast<std::uint32_t>(a_form->GetFormID()) : 0u;
		}

		[[nodiscard]] std::uint64_t Key(std::uint32_t a_ref, Handle a_handle)
		{
			return (static_cast<std::uint64_t>(a_ref) << 32) | a_handle;
		}

		[[nodiscard]] double Now()
		{
			using clock = std::chrono::steady_clock;
			static const auto start = clock::now();
			return std::chrono::duration<double>(clock::now() - start).count();
		}

		[[nodiscard]] float Clamp(const Declaration& a_decl, float a_value)
		{
			if (!std::isfinite(a_value)) {
				a_value = a_decl.defaultValue;
			}
			if (!std::isnan(a_decl.minValue) && a_value < a_decl.minValue) {
				a_value = a_decl.minValue;
			}
			if (!std::isnan(a_decl.maxValue) && a_value > a_decl.maxValue) {
				a_value = a_decl.maxValue;
			}
			return a_value;
		}

		[[nodiscard]] float Current(const Declaration& a_decl, const Entry& a_entry)
		{
			return Clamp(a_decl, a_entry.base + a_entry.mod - a_entry.damage);
		}

		[[nodiscard]] View ViewOf(Handle a_handle)
		{
			std::shared_lock lock(g_lock);
			if (a_handle == kNone || a_handle > g_slots.size()) {
				return {};
			}
			const auto& s = g_slots[a_handle - 1];
			return { s.kind, s.avifID, s.def };
		}

		[[nodiscard]] RE::ActorValueInfo* Avif(std::uint32_t a_id)
		{
			auto* form = a_id ? RE::TESForm::LookupByID(a_id) : nullptr;
			return form ? form->As<RE::ActorValueInfo>() : nullptr;
		}

		[[nodiscard]] RE::ActorValueInfo* AvifByName(std::string_view a_name)
		{
			auto* form = EditorIDIndex::Find(a_name);
			if (!form) {
				form = Forms::ByEditorID(a_name);
			}
			return form ? form->As<RE::ActorValueInfo>() : nullptr;
		}

		[[nodiscard]] bool StoredFor(Kind a_kind, const RE::TESObjectREFR* a_ref)
		{
			return a_kind == Kind::kStored || (a_kind == Kind::kExclusive && IdOf(a_ref) == kPlayerID);
		}

		[[nodiscard]] bool ListHasLocked(const std::string& a_lower, std::uint32_t a_id)
		{
			const auto it = g_lists.find(a_lower);
			return it != g_lists.end() && std::ranges::find(it->second.forms, a_id) != it->second.forms.end();
		}

		[[nodiscard]] bool InScope(RE::TESObjectREFR* a_ref, const Def& a_def)
		{
			if (a_def.keywordID != 0) {
				auto* actor = a_ref ? a_ref->As<RE::Actor>() : nullptr;
				auto* kwForm = RE::TESForm::LookupByID(a_def.keywordID);
				auto* kw = kwForm ? kwForm->As<RE::BGSKeyword>() : nullptr;
				if (!actor || !kw) {
					return false;
				}
				auto* npc = actor->GetNPC();
				const bool has = (npc && static_cast<RE::BGSKeywordForm*>(npc)->HasKeyword(kw)) ||
				                 (actor->race && static_cast<RE::BGSKeywordForm*>(actor->race)->HasKeyword(kw));
				if (!has) {
					return false;
				}
			}
			if (!a_def.decl.list.empty()) {
				if (!a_ref) {
					return false;
				}
				const auto       list = Lower(a_def.decl.list);
				const auto       base = a_ref->GetBaseObject();
				std::shared_lock lock(g_lock);
				if (!ListHasLocked(list, IdOf(a_ref)) && !(base && ListHasLocked(list, IdOf(base.get())))) {
					return false;
				}
			}
			return true;
		}

		void Publish(std::uint32_t a_ref, Handle a_handle, const std::string& a_name, float a_old, float a_new)
		{
			if (a_old == a_new || !Bus::HasSubscribers(kTopic)) {
				return;
			}
			Bus::Event e;
			e.topic = kTopic;
			e.form = a_ref;
			e.value = a_handle;
			e.x = a_new;
			e.y = a_old;
			e.text = a_name;
			Bus::Publish(std::move(e));
		}

		[[nodiscard]] float EvalFunctional(const Def& a_def, RE::TESObjectREFR* a_ref)
		{
			if (t_depth >= kMaxDepth) {
				static std::atomic_int warned{ 0 };
				if (warned.fetch_add(1) < 5) {
					REX::WARN("[DynamicAV] '{}' nests more than {} values deep (a loop?); using its default.", a_def.decl.name, kMaxDepth);
				}
				return a_def.decl.defaultValue;
			}
			++t_depth;
			float v = a_def.decl.defaultValue;
			if (a_def.program) {
				v = Formula::Run(*a_def.program, a_ref);
			} else if (!a_def.decl.evaluator.empty()) {
				bool found = false;
				const float r = CallEvaluator(a_def.decl.evaluator, a_ref, {}, found);
				if (found) {
					v = r;
				}
			}
			--t_depth;
			return Clamp(a_def.decl, v);
		}

		// Writes to a stored value. a_fn changes the entry; returns false to refuse.
		template <class Fn>
		bool WriteStored(RE::TESObjectREFR* a_ref, Handle a_handle, const Def& a_def, Fn&& a_fn)
		{
			if (!a_ref || !InScope(a_ref, a_def)) {
				return false;
			}
			const auto id = IdOf(a_ref);
			float      oldV = 0.0f, newV = 0.0f;
			{
				std::unique_lock lock(g_lock);
				const auto key = Key(id, a_handle);
				auto [it, fresh] = g_store.try_emplace(key);
				if (fresh) {
					it->second.base = a_def.decl.defaultValue;
				}
				oldV = Current(a_def.decl, it->second);
				if (!a_fn(it->second)) {
					return false;
				}
				if (it->second.damage > 0.0f && a_def.decl.regenRate > 0.0f) {
					g_regen.insert(key);
				} else {
					g_regen.erase(key);
				}
				newV = Current(a_def.decl, it->second);
			}
			Publish(id, a_handle, a_def.decl.name, oldV, newV);
			return true;
		}

		// ---------------------------------------------------------- persistence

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

		[[nodiscard]] std::string MostRecentStem()
		{
			auto* mgr = RE::BGSSaveLoadManager::GetSingleton();
			return mgr && mgr->mostRecentSaveGame ? StemOf(mgr->mostRecentSaveGame) : std::string{};
		}

		// Newest .sfs in Documents/My Games/Starfield/Saves written within a_maxAgeSec (0 = any age).
		[[nodiscard]] std::string NewestSaveStem(int a_maxAgeSec)
		{
			char* profile = nullptr;
			if (_dupenv_s(&profile, nullptr, "USERPROFILE") != 0 || !profile) {
				return {};
			}
			const fs::path dir = fs::path(profile) / "Documents" / "My Games" / "Starfield" / "Saves";
			std::free(profile);
			std::error_code    ec;
			fs::path           best;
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
			return StemOf(best.filename().string());
		}

		// Save the game just loaded. On a cold launch the manager's name is empty at load
		// begin (seen 2026-12-09), so the .sfs the game opened is asked first.
		[[nodiscard]] std::string LoadedStem()
		{
			if (auto spied = SaveFileSpy::LastOpenedStem(); !spied.empty()) {
				return spied;
			}
			return MostRecentStem();
		}

		// Save just written: the manager's name, else the newest save file.
		[[nodiscard]] std::string WrittenStem()
		{
			auto stem = MostRecentStem();
			return stem.empty() ? NewestSaveStem(120) : stem;
		}

		[[nodiscard]] std::uint64_t CurrentPlayerID()
		{
			auto* mgr = RE::BGSSaveLoadManager::GetSingleton();
			return mgr ? mgr->currentPlayerID : 0ull;
		}

		[[nodiscard]] fs::path SidecarPath(std::string_view a_stem)
		{
			if (a_stem.empty()) {
				return {};
			}
			char* local = nullptr;
			if (_dupenv_s(&local, nullptr, "LOCALAPPDATA") != 0 || !local) {
				return {};
			}
			fs::path p = fs::path(local) / "MadScience" / "DynAV" / (std::string{ a_stem } + ".json");
			std::free(local);
			return p;
		}

		[[nodiscard]] std::string Hex(std::uint32_t a_id)
		{
			return std::format("{:08X}", a_id);
		}

		[[nodiscard]] std::uint32_t ParseHex(const json& a_value)
		{
			if (a_value.is_number_unsigned()) {
				return a_value.get<std::uint32_t>();
			}
			if (!a_value.is_string()) {
				return 0;
			}
			try {
				return static_cast<std::uint32_t>(std::stoul(a_value.get<std::string>(), nullptr, 16));
			} catch (...) {
				return 0;
			}
		}

		// Caller holds g_lock (unique).
		[[nodiscard]] json StateLocked()
		{
			json values = json::array();
			for (const auto& [key, entry] : g_store) {
				const auto ref = static_cast<std::uint32_t>(key >> 32);
				const auto h = static_cast<Handle>(key & 0xFFFFFFFFu);
				if (h == kNone || h > g_slots.size()) {
					continue;
				}
				const auto& slot = g_slots[h - 1];
				if (!slot.def || !slot.def->decl.persist) {
					continue;
				}
				if (entry.base == slot.def->decl.defaultValue && entry.mod == 0.0f && entry.damage == 0.0f) {
					continue;
				}
				// Created references (FF) that are gone will never come back.
				if ((ref >> 24) == 0xFF && !RE::TESForm::LookupByID(ref)) {
					continue;
				}
				values.push_back({ { "ref", Hex(ref) }, { "name", slot.name }, { "base", entry.base }, { "mod", entry.mod }, { "damage", entry.damage } });
			}
			for (const auto& row : g_orphans) {
				values.push_back(row);
			}
			json lists = json::array();
			for (const auto& [lower, list] : g_lists) {
				json forms = json::array();
				for (const auto id : list.forms) {
					forms.push_back(Hex(id));
				}
				lists.push_back({ { "name", list.name }, { "forms", forms } });
			}
			return { { "schema", kSchema }, { "values", values }, { "lists", lists } };
		}

		[[nodiscard]] json State()
		{
			std::unique_lock lock(g_lock);
			return StateLocked();
		}

		void WriteFile(const fs::path& a_path, const json& a_doc)
		{
			if (a_path.empty()) {
				return;
			}
			std::error_code ec;
			fs::create_directories(a_path.parent_path(), ec);
			const auto tmp = a_path.string() + ".tmp";
			{
				std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
				if (!out) {
					REX::WARN("[DynamicAV] cannot write {}", a_path.string());
					return;
				}
				out << a_doc.dump(1);
			}
			fs::rename(tmp, a_path, ec);
			if (ec) {
				REX::WARN("[DynamicAV] cannot replace {}: {}", a_path.string(), ec.message());
			}
		}

		[[nodiscard]] std::optional<json> ReadFile(const fs::path& a_path)
		{
			std::error_code ec;
			if (a_path.empty() || !fs::exists(a_path, ec)) {
				return std::nullopt;
			}
			std::ifstream in(a_path, std::ios::binary);
			try {
				return json::parse(in);
			} catch (const std::exception& e) {
				REX::WARN("[DynamicAV] {}: {}", a_path.string(), e.what());
				return std::nullopt;
			}
		}

		// Back to a fresh game: no stored values, declared lists at their seeds.
		void ResetLocked()
		{
			g_store.clear();
			g_regen.clear();
			g_orphans.clear();
			std::erase_if(g_lists, [](auto& a_pair) {
				if (!a_pair.second.declared) {
					return true;
				}
				a_pair.second.forms = a_pair.second.seed;
				return false;
			});
		}

		// Caller holds g_lock (unique).
		void AdoptRowLocked(const json& a_row)
		{
			const auto ref = ParseHex(a_row.value("ref", json{}));
			const auto name = a_row.value("name", std::string{});
			if (ref == 0 || name.empty()) {
				return;
			}
			const auto it = g_byName.find(Lower(name));
			const Slot* slot = it != g_byName.end() ? &g_slots[it->second - 1] : nullptr;
			if (!slot || !slot->def || slot->kind == Kind::kPlugin || slot->kind == Kind::kFunctional) {
				g_orphans.push_back(a_row);  // kept and written back
				return;
			}
			Entry e;
			e.base = a_row.value("base", slot->def->decl.defaultValue);
			e.mod = a_row.value("mod", 0.0f);
			e.damage = (std::max)(0.0f, a_row.value("damage", 0.0f));
			e.lastDamage = Now();
			const auto key = Key(ref, it->second);
			g_store[key] = e;
			if (e.damage > 0.0f && slot->def->decl.regenRate > 0.0f) {
				g_regen.insert(key);
			}
		}

		void Restore()
		{
			if (!g_persist) {
				return;
			}
			const auto stem = !g_currentStem.empty() ? g_currentStem : LoadedStem();
			g_currentStem = stem;
			const auto path = SidecarPath(stem);
			const auto doc = ReadFile(path);
			std::unique_lock lock(g_lock);
			ResetLocked();
			g_playerID = CurrentPlayerID();
			g_playerKnown = true;
			if (!doc) {
				REX::INFO("[DynamicAV] no sidecar for '{}': all values at their defaults.", stem);
				return;
			}
			for (const auto& row : doc->value("values", json::array())) {
				AdoptRowLocked(row);
			}
			for (const auto& row : doc->value("lists", json::array())) {
				const auto name = row.value("name", std::string{});
				if (name.empty()) {
					continue;
				}
				auto& list = g_lists[Lower(name)];
				if (list.name.empty()) {
					list.name = name;
				}
				list.forms.clear();
				for (const auto& id : row.value("forms", json::array())) {
					if (const auto v = ParseHex(id); v != 0) {
						list.forms.push_back(v);
					}
				}
			}
			REX::INFO("[DynamicAV] restored '{}': {} value row(s), {} kept for undeclared values, {} list(s).",
				stem, g_store.size(), g_orphans.size(), g_lists.size());
		}

		void Save(std::string_view a_stem, const json& a_state)
		{
			if (!g_persist || a_stem.empty()) {
				return;
			}
			WriteFile(SidecarPath(a_stem), a_state);
			g_currentStem = std::string{ a_stem };
		}

		[[nodiscard]] bool IsSaveOp(RE::SaveLoadEvent::OpType a_op)
		{
			using Op = RE::SaveLoadEvent::OpType;
			return a_op == Op::kAutosave || a_op == Op::kQuicksave || a_op == Op::kManualSave ||
			       a_op == Op::kExitSaveToMainMenu || a_op == Op::kExitSaveToDesktop;
		}

		[[nodiscard]] bool IsLoadOp(RE::SaveLoadEvent::OpType a_op)
		{
			using Op = RE::SaveLoadEvent::OpType;
			return a_op == Op::kLoadMostRecent || a_op == Op::kQuickload || a_op == Op::kLoad || a_op == Op::kLoadNamedFile;
		}

		// The game's own save/load events drive the sidecar. Facts from 1.16.244 / SFSE 0.2.17
		// (DynamicForms bot runs, 2026-12-09): SFSE kPreLoadGame never arrives, save ops never
		// report kSaveCompleted (any status after kBegin that is not kFailed means written), and
		// on a cold launch the manager has no save name at load begin.
		class SaveLoadSink final : public RE::BSTEventSink<RE::SaveLoadEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::SaveLoadEvent& a_event, RE::BSTEventSource<RE::SaveLoadEvent>*) override
			{
				using Status = RE::SaveLoadEvent::Status;
				const bool save = IsSaveOp(a_event.opType);
				const bool load = IsLoadOp(a_event.opType);
				if (save && a_event.status == Status::kBegin) {
					g_pendingSave = State();
				} else if (save && a_event.status != Status::kFailed) {
					if (!g_pendingSave.is_null()) {
						const auto stem = WrittenStem();
						REX::INFO("[DynamicAV] save written (op {} status {}): sidecar '{}'.",
							std::to_underlying(a_event.opType), std::to_underlying(a_event.status), stem);
						Save(stem, g_pendingSave);
						g_pendingSave = json{};
					}
				} else if (load && a_event.status == Status::kBegin) {
					// The old game's values must not leak into the one being loaded.
					g_currentStem.clear();
					std::unique_lock lock(g_lock);
					ResetLocked();
					g_playerKnown = false;
				} else if (load && a_event.status == Status::kLoadSucceeded) {
					// Restore is idempotent; kPostLoadGame may also run it.
					g_currentStem = LoadedStem();
					if (MainThread::Available()) {
						MainThread::Post([]() { Restore(); });
					} else {
						Restore();
					}
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};
		SaveLoadSink g_saveSink;

		// ------------------------------------------------------------------ tick

		void Tick()
		{
			static double last = Now();
			static double acc = 0.0;
			const double  now = Now();
			// Loads and cell swaps skip this task; do not pay out the gap.
			acc += (std::min)(now - last, 1.0);
			last = now;
			if (acc < kTickSeconds) {
				return;
			}
			const float dt = static_cast<float>(acc);
			acc = 0.0;

			// A new game never sends a load message: the character id changing without a load
			// is how it shows. Fresh coc games have id 0, so 0 counts once a game is known.
			if (const auto pid = CurrentPlayerID(); !g_playerKnown || pid != g_playerID) {
				std::unique_lock lock(g_lock);
				if (g_playerKnown) {
					REX::INFO("[DynamicAV] new game (character {:016X} -> {:016X}): stored values reset.", g_playerID, pid);
					ResetLocked();
					g_currentStem.clear();
				}
				g_playerID = pid;
				g_playerKnown = true;
			}

			struct Change
			{
				std::uint32_t ref;
				Handle        handle;
				std::string   name;
				float         oldV;
				float         newV;
			};
			std::vector<Change> changes;
			{
				std::unique_lock lock(g_lock);
				if (g_regen.empty()) {
					return;
				}
				for (auto it = g_regen.begin(); it != g_regen.end();) {
					const auto h = static_cast<Handle>(*it & 0xFFFFFFFFu);
					auto       entry = g_store.find(*it);
					const auto& def = h && h <= g_slots.size() ? g_slots[h - 1].def : nullptr;
					if (entry == g_store.end() || !def || def->decl.regenRate <= 0.0f || entry->second.damage <= 0.0f) {
						it = g_regen.erase(it);
						continue;
					}
					if (now - entry->second.lastDamage < def->decl.regenDelay) {
						++it;
						continue;
					}
					const float oldV = Current(def->decl, entry->second);
					entry->second.damage = (std::max)(0.0f, entry->second.damage - def->decl.regenRate * dt);
					changes.push_back({ static_cast<std::uint32_t>(*it >> 32), h, def->decl.name, oldV, Current(def->decl, entry->second) });
					it = entry->second.damage <= 0.0f ? g_regen.erase(it) : std::next(it);
				}
			}
			for (const auto& c : changes) {
				Publish(c.ref, c.handle, c.name, c.oldV, c.newV);
			}
		}

		// ----------------------------------------------------------- declaring

		[[nodiscard]] bool PluginLoaded(std::string_view a_plugin)
		{
			return EditorIDIndex::RuntimeFormID(a_plugin, 0x800) != 0;
		}

		// "EditorID", "Plugin.esm|0x800" (local id) or "0x0001A2B3" (runtime id).
		[[nodiscard]] std::uint32_t ResolveForm(std::string_view a_text)
		{
			if (const auto bar = a_text.find('|'); bar != std::string_view::npos) {
				try {
					const auto local = static_cast<std::uint32_t>(std::stoul(std::string{ a_text.substr(bar + 1) }, nullptr, 16));
					return EditorIDIndex::RuntimeFormID(a_text.substr(0, bar), local);
				} catch (...) {
					return 0;
				}
			}
			if (a_text.starts_with("0x") || a_text.starts_with("0X")) {
				try {
					return static_cast<std::uint32_t>(std::stoul(std::string{ a_text }, nullptr, 16));
				} catch (...) {
					return 0;
				}
			}
			if (auto* f = EditorIDIndex::Find(a_text)) {
				return IdOf(f);
			}
			return IdOf(Forms::ByEditorID(a_text));
		}

		[[nodiscard]] bool ValidName(std::string_view a_name)
		{
			return !a_name.empty() && a_name.size() <= 128 && std::ranges::all_of(a_name, [](unsigned char c) {
				return std::isalnum(c) || c == '_' || c == '.' || c == '-';
			});
		}

		[[nodiscard]] float JsonFloat(const json& a_obj, const char* a_key, float a_fallback)
		{
			const auto it = a_obj.find(a_key);
			return it != a_obj.end() && it->is_number() ? it->get<float>() : a_fallback;
		}

		[[nodiscard]] std::optional<Kind> ParseKind(std::string_view a_text)
		{
			const auto t = Lower(a_text);
			if (t.empty() || t == "stored") {
				return Kind::kStored;
			}
			if (t == "function" || t == "functional" || t == "formula") {
				return Kind::kFunctional;
			}
			if (t == "exclusive") {
				return Kind::kExclusive;
			}
			return std::nullopt;
		}

		void DeclareList(const json& a_row, std::string_view a_source)
		{
			const auto name = a_row.value("name", std::string{});
			if (!ValidName(name)) {
				REX::WARN("[DynamicAV] {}: list name '{}' is not valid.", a_source, name);
				return;
			}
			std::vector<std::uint32_t> seed;
			for (const auto& f : a_row.value("forms", json::array())) {
				if (!f.is_string()) {
					continue;
				}
				const auto text = f.get<std::string>();
				if (const auto id = ResolveForm(text); id != 0) {
					seed.push_back(id);
				} else {
					REX::WARN("[DynamicAV] {}: list '{}' entry '{}' not found.", a_source, name, text);
				}
			}
			std::unique_lock lock(g_lock);
			auto& list = g_lists[Lower(name)];
			list.name = name;
			if (!list.declared && list.forms.empty()) {
				list.forms = seed;
			}
			list.seed = std::move(seed);
			list.declared = true;
		}

		void LoadFiles()
		{
			const fs::path dir = fs::path(Ini::FromPluginModule("MadScience.ini").Path()).parent_path() / "MadScience" / "ActorValues";
			std::error_code ec;
			if (!fs::is_directory(dir, ec)) {
				REX::INFO("[DynamicAV] no declaration folder ({}).", dir.string());
				return;
			}
			std::vector<fs::path> files;
			for (const auto& e : fs::directory_iterator(dir, ec)) {
				if (e.is_regular_file() && Lower(e.path().extension().string()) == ".json") {
					files.push_back(e.path());
				}
			}
			std::ranges::sort(files);
			for (const auto& file : files) {
				std::ifstream in(file, std::ios::binary);
				std::string   text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
				std::string   error;
				const auto    n = DeclareJson(text, file.filename().string(), &error);
				if (!error.empty()) {
					REX::WARN("[DynamicAV] {}: {}", file.filename().string(), error);
				}
				REX::INFO("[DynamicAV] {}: {} declaration(s).", file.filename().string(), n);
			}
		}
	}

	// ================================================================== names

	Handle Find(std::string_view a_name)
	{
		if (a_name.empty()) {
			return kNone;
		}
		const auto key = Lower(a_name);
		{
			std::shared_lock lock(g_lock);
			if (const auto it = g_byName.find(key); it != g_byName.end()) {
				return it->second;
			}
		}
		auto* info = AvifByName(a_name);
		if (!info) {
			return kNone;
		}
		std::unique_lock lock(g_lock);
		if (const auto it = g_byName.find(key); it != g_byName.end()) {
			return it->second;
		}
		g_slots.push_back({ std::string{ a_name }, Kind::kPlugin, IdOf(info), nullptr });
		const auto h = static_cast<Handle>(g_slots.size());
		g_byName.emplace(key, h);
		return h;
	}

	std::string_view NameOf(Handle a_handle)
	{
		std::shared_lock lock(g_lock);
		// std::deque keeps element addresses on push_back, and slots never go away.
		return a_handle != kNone && a_handle <= g_slots.size() ? std::string_view{ g_slots[a_handle - 1].name } : std::string_view{};
	}

	Kind KindOf(Handle a_handle)
	{
		return ViewOf(a_handle).kind;
	}

	bool AppliesTo(RE::TESObjectREFR* a_ref, Handle a_handle)
	{
		const auto v = ViewOf(a_handle);
		if (v.kind == Kind::kPlugin) {
			return a_ref != nullptr;
		}
		return v.def && InScope(a_ref, *v.def);
	}

	// ================================================================= values

	float Get(RE::TESObjectREFR* a_ref, Handle a_handle)
	{
		const auto v = ViewOf(a_handle);
		if (v.kind == Kind::kPlugin) {
			auto* info = Avif(v.avifID);
			return a_ref && info ? a_ref->GetActorValue(*info) : 0.0f;
		}
		if (!v.def) {
			return 0.0f;
		}
		const auto& decl = v.def->decl;
		if (a_ref && !InScope(a_ref, *v.def)) {
			return decl.defaultValue;
		}
		if (StoredFor(v.kind, a_ref)) {
			if (!a_ref) {
				return Clamp(decl, decl.defaultValue);
			}
			std::shared_lock lock(g_lock);
			const auto it = g_store.find(Key(IdOf(a_ref), a_handle));
			return it != g_store.end() ? Current(decl, it->second) : Clamp(decl, decl.defaultValue);
		}
		return EvalFunctional(*v.def, a_ref);
	}

	float GetBase(RE::TESObjectREFR* a_ref, Handle a_handle)
	{
		const auto v = ViewOf(a_handle);
		if (v.kind == Kind::kPlugin) {
			auto* info = Avif(v.avifID);
			// ActorValueOwner slot 03; not yet used elsewhere in MadScience.
			return a_ref && info ? a_ref->GetBaseActorValue(*info) : 0.0f;
		}
		if (!v.def) {
			return 0.0f;
		}
		if (StoredFor(v.kind, a_ref) && a_ref) {
			std::shared_lock lock(g_lock);
			const auto it = g_store.find(Key(IdOf(a_ref), a_handle));
			return it != g_store.end() ? it->second.base : v.def->decl.defaultValue;
		}
		return Get(a_ref, a_handle);
	}

	bool Set(RE::TESObjectREFR* a_ref, Handle a_handle, float a_value)
	{
		if (!std::isfinite(a_value)) {
			return false;
		}
		const auto v = ViewOf(a_handle);
		if (v.kind == Kind::kPlugin) {
			auto* info = Avif(v.avifID);
			if (!a_ref || !info) {
				return false;
			}
			a_ref->SetActorValue(*info, a_value);
			return true;
		}
		if (!v.def) {
			return false;
		}
		if (StoredFor(v.kind, a_ref)) {
			return WriteStored(a_ref, a_handle, *v.def, [&](Entry& e) { e.base = a_value; return true; });
		}
		return v.def->setter && InScope(a_ref, *v.def) && v.def->setter(a_ref, a_value);
	}

	bool Mod(RE::TESObjectREFR* a_ref, Handle a_handle, float a_delta)
	{
		if (!std::isfinite(a_delta)) {
			return false;
		}
		const auto v = ViewOf(a_handle);
		if (v.kind == Kind::kPlugin) {
			auto* info = Avif(v.avifID);
			if (!a_ref || !info) {
				return false;
			}
			a_ref->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kPermanent, *info, a_delta);
			return true;
		}
		if (!v.def) {
			return false;
		}
		if (StoredFor(v.kind, a_ref)) {
			return WriteStored(a_ref, a_handle, *v.def, [&](Entry& e) { e.mod += a_delta; return true; });
		}
		return v.def->setter && InScope(a_ref, *v.def) && v.def->setter(a_ref, Get(a_ref, a_handle) + a_delta);
	}

	bool TrySpendStored(RE::TESObjectREFR* ref, Handle handle, float amount, float& before)
	{
		const auto v = ViewOf(handle);
		if (!v.def || !StoredFor(v.kind, ref) || !std::isfinite(amount) || amount <= 0.f) {
			return false;
		}
		const auto& decl = v.def->decl;
		return WriteStored(ref, handle, *v.def, [&](Entry& entry) {
			const float balance = entry.base + entry.mod - entry.damage;
			const float remaining = balance - amount;
			if (!std::isfinite(balance) || balance < amount || remaining >= balance ||
			    Clamp(decl, balance) != balance || Clamp(decl, remaining) != remaining) {
				return false;
			}
			before = balance;
			entry.damage += amount;
			entry.lastDamage = Now();
			return true;
		});
	}

	bool Damage(RE::TESObjectREFR* a_ref, Handle a_handle, float a_amount)
	{
		if (!std::isfinite(a_amount) || a_amount <= 0.0f) {
			return false;
		}
		const auto v = ViewOf(a_handle);
		if (v.kind == Kind::kPlugin) {
			auto* info = Avif(v.avifID);
			if (!a_ref || !info) {
				return false;
			}
			a_ref->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, *info, -a_amount);
			return true;
		}
		if (!v.def || !StoredFor(v.kind, a_ref)) {
			return false;
		}
		const auto& decl = v.def->decl;
		return WriteStored(a_ref, a_handle, *v.def, [&](Entry& e) {
			e.damage += a_amount;
			// Damage stops at the minimum, so a later restore is not swallowed.
			if (!std::isnan(decl.minValue)) {
				e.damage = (std::min)(e.damage, (std::max)(0.0f, e.base + e.mod - decl.minValue));
			}
			e.lastDamage = Now();
			return true;
		});
	}

	bool Restore(RE::TESObjectREFR* a_ref, Handle a_handle, float a_amount)
	{
		if (!std::isfinite(a_amount) || a_amount <= 0.0f) {
			return false;
		}
		const auto v = ViewOf(a_handle);
		if (v.kind == Kind::kPlugin) {
			auto* info = Avif(v.avifID);
			if (!a_ref || !info) {
				return false;
			}
			// Positive change to the damage modifier; untested whether the
			// engine stops it at zero damage.
			a_ref->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, *info, a_amount);
			return true;
		}
		if (!v.def || !StoredFor(v.kind, a_ref)) {
			return false;
		}
		return WriteStored(a_ref, a_handle, *v.def, [&](Entry& e) {
			e.damage = (std::max)(0.0f, e.damage - a_amount);
			return true;
		});
	}

	// =========================================================== registration

	bool Declare(const Declaration& a_decl, std::string* a_error)
	{
		const auto fail = [&](std::string a_why) {
			if (a_error) {
				*a_error = std::format("'{}': {}", a_decl.name, a_why);
			}
			return false;
		};
		if (!ValidName(a_decl.name)) {
			return fail("name must be letters, digits, _ . - (max 128)");
		}
		if (a_decl.kind != Kind::kStored && a_decl.kind != Kind::kFunctional && a_decl.kind != Kind::kExclusive) {
			return fail("type must be stored, function or exclusive");
		}
		for (const auto& plugin : a_decl.requiresPlugins) {
			if (!PluginLoaded(plugin)) {
				return fail(std::format("needs {}, which is not loaded (skipped)", plugin));
			}
		}
		if (AvifByName(a_decl.name)) {
			return fail("a plugin actor value already has this EditorID; use that one");
		}

		auto def = std::make_shared<Def>();
		def->decl = a_decl;
		if (a_decl.kind != Kind::kStored) {
			if (!a_decl.formula.empty()) {
				std::string why;
				def->program = Formula::Compile(a_decl.formula, why);
				if (!def->program) {
					return fail("formula: " + why);
				}
			} else if (a_decl.evaluator.empty()) {
				return fail("a function value needs a formula or an evaluator");
			}
		}
		if (!a_decl.keyword.empty()) {
			auto* f = EditorIDIndex::Find(a_decl.keyword);
			if (!f) {
				f = Forms::ByEditorID(a_decl.keyword);
			}
			if (!f || !f->As<RE::BGSKeyword>()) {
				return fail(std::format("keyword '{}' not found", a_decl.keyword));
			}
			def->keywordID = IdOf(f);
		}

		std::unique_lock lock(g_lock);
		const auto key = Lower(a_decl.name);
		Handle     h = kNone;
		if (const auto it = g_byName.find(key); it != g_byName.end()) {
			h = it->second;
			auto& slot = g_slots[h - 1];
			if (slot.kind == Kind::kPlugin) {
				return fail("a plugin actor value already has this EditorID; use that one");
			}
			if (slot.def) {
				def->setter = slot.def->setter;  // a re-declaration keeps the module's setter
				REX::INFO("[DynamicAV] '{}' re-declared by {} (was {}).", a_decl.name, a_decl.source, slot.def->decl.source);
			}
			slot.kind = a_decl.kind;
			slot.def = def;
		} else {
			g_slots.push_back({ a_decl.name, a_decl.kind, 0, def });
			h = static_cast<Handle>(g_slots.size());
			g_byName.emplace(key, h);
		}
		// Saved rows that were waiting for this declaration.
		if (a_decl.kind != Kind::kFunctional && !g_orphans.empty()) {
			std::vector<json> waiting;
			std::erase_if(g_orphans, [&](const json& a_row) {
				if (Lower(a_row.value("name", std::string{})) == key) {
					waiting.push_back(a_row);
					return true;
				}
				return false;
			});
			for (const auto& row : waiting) {
				AdoptRowLocked(row);
			}
		}
		return true;
	}

	std::size_t DeclareJson(std::string_view a_text, std::string_view a_source, std::string* a_error)
	{
		json doc;
		try {
			doc = json::parse(a_text, nullptr, true, true);  // comments allowed
		} catch (const std::exception& e) {
			if (a_error) {
				*a_error = e.what();
			}
			return 0;
		}
		if (!doc.is_object()) {
			if (a_error) {
				*a_error = "top level must be an object with \"values\" and/or \"lists\"";
			}
			return 0;
		}
		std::size_t n = 0;
		// Lists first: a value's scope may name one.
		for (const auto& row : doc.value("lists", json::array())) {
			if (row.is_object()) {
				DeclareList(row, a_source);
				++n;
			}
		}
		for (const auto& row : doc.value("values", json::array())) {
			if (!row.is_object()) {
				continue;
			}
			Declaration d;
			d.source = std::string{ a_source };
			d.name = row.value("name", std::string{});
			const auto kind = ParseKind(row.value("type", std::string{ "stored" }));
			if (!kind) {
				REX::WARN("[DynamicAV] {}: '{}' has an unknown type.", a_source, d.name);
				continue;
			}
			d.kind = *kind;
			d.defaultValue = JsonFloat(row, "default", 0.0f);
			d.minValue = JsonFloat(row, "min", kUnset);
			d.maxValue = JsonFloat(row, "max", kUnset);
			if (const auto regen = row.find("regen"); regen != row.end() && regen->is_object()) {
				d.regenRate = (std::max)(0.0f, JsonFloat(*regen, "rate", 0.0f));
				d.regenDelay = (std::max)(0.0f, JsonFloat(*regen, "delay", 0.0f));
			}
			d.formula = row.value("formula", std::string{});
			d.evaluator = row.value("evaluator", std::string{});
			d.persist = row.value("persist", true);
			if (const auto scope = row.find("scope"); scope != row.end() && scope->is_object()) {
				if (const auto req = scope->find("requires"); req != scope->end()) {
					if (req->is_string()) {
						d.requiresPlugins.push_back(req->get<std::string>());
					} else if (req->is_array()) {
						for (const auto& p : *req) {
							if (p.is_string()) {
								d.requiresPlugins.push_back(p.get<std::string>());
							}
						}
					}
				}
				d.keyword = scope->value("keyword", std::string{});
				d.list = scope->value("list", std::string{});
			}
			std::string why;
			if (Declare(d, &why)) {
				++n;
			} else {
				REX::WARN("[DynamicAV] {}: {}", a_source, why);
			}
		}
		return n;
	}

	void RegisterEvaluator(std::string_view a_name, Evaluator a_fn)
	{
		std::scoped_lock lock(g_evalLock);
		if (a_fn) {
			g_evaluators[Lower(a_name)] = std::move(a_fn);
		} else {
			g_evaluators.erase(Lower(a_name));
		}
	}

	bool HasEvaluator(std::string_view a_name)
	{
		std::scoped_lock lock(g_evalLock);
		return g_evaluators.contains(Lower(a_name));
	}

	float CallEvaluator(std::string_view a_name, RE::TESObjectREFR* a_subject, std::span<const float> a_args, bool& a_found)
	{
		Evaluator fn;
		{
			std::scoped_lock lock(g_evalLock);
			const auto it = g_evaluators.find(Lower(a_name));
			if (it == g_evaluators.end()) {
				a_found = false;
				return 0.0f;
			}
			fn = it->second;
		}
		a_found = true;
		try {
			return fn(a_subject, a_args);
		} catch (const std::exception& e) {
			REX::WARN("[DynamicAV] evaluator '{}' threw: {}", a_name, e.what());
			return 0.0f;
		}
	}

	bool SetSetter(std::string_view a_valueName, Setter a_fn)
	{
		std::unique_lock lock(g_lock);
		const auto it = g_byName.find(Lower(a_valueName));
		if (it == g_byName.end()) {
			return false;
		}
		auto& slot = g_slots[it->second - 1];
		if (!slot.def || slot.kind == Kind::kPlugin) {
			return false;
		}
		auto def = std::make_shared<Def>(*slot.def);
		def->setter = std::move(a_fn);
		slot.def = std::move(def);
		return true;
	}

	// ================================================================== lists

	bool ListAdd(std::string_view a_list, std::uint32_t a_formID)
	{
		if (a_formID == 0 || !ValidName(a_list)) {
			return false;
		}
		std::unique_lock lock(g_lock);
		auto& list = g_lists[Lower(a_list)];
		if (list.name.empty()) {
			list.name = std::string{ a_list };
		}
		if (std::ranges::find(list.forms, a_formID) != list.forms.end()) {
			return false;
		}
		list.forms.push_back(a_formID);
		return true;
	}

	bool ListRemove(std::string_view a_list, std::uint32_t a_formID)
	{
		std::unique_lock lock(g_lock);
		const auto it = g_lists.find(Lower(a_list));
		if (it == g_lists.end()) {
			return false;
		}
		return std::erase(it->second.forms, a_formID) > 0;
	}

	bool ListHas(std::string_view a_list, std::uint32_t a_formID)
	{
		std::shared_lock lock(g_lock);
		return ListHasLocked(Lower(a_list), a_formID);
	}

	std::size_t ListCount(std::string_view a_list)
	{
		std::shared_lock lock(g_lock);
		const auto it = g_lists.find(Lower(a_list));
		return it == g_lists.end() ? 0 : it->second.forms.size();
	}

	std::uint32_t ListAt(std::string_view a_list, std::size_t a_index)
	{
		std::shared_lock lock(g_lock);
		const auto it = g_lists.find(Lower(a_list));
		return it == g_lists.end() || a_index >= it->second.forms.size() ? 0u : it->second.forms[a_index];
	}

	void ListClear(std::string_view a_list)
	{
		std::unique_lock lock(g_lock);
		if (const auto it = g_lists.find(Lower(a_list)); it != g_lists.end()) {
			it->second.forms.clear();
		}
	}

	// ============================================================== lifecycle

	void Install()
	{
		if (g_installed.exchange(true)) {
			return;
		}
		const auto ini = Ini::FromPluginModule("MadScience.ini");
		if (!ini.GetBool("DynamicAV", "bEnabled", true)) {
			REX::INFO("[DynamicAV] off (MadScience.ini [DynamicAV] bEnabled=0); C++ declarations still work, nothing loads or persists.");
			g_persist = false;
			return;
		}
		g_persist = ini.GetBool("DynamicAV", "bPersist", true);
		LoadFiles();
		if (g_persist) {
			SaveFileSpy::Install();  // which .sfs is being loaded (shared with DynamicForms; installs once)
			if (auto* source = RE::SaveLoadEvent::GetEventSource()) {
				source->RegisterSink(&g_saveSink);
			} else {
				REX::WARN("[DynamicAV] SaveLoadEvent source missing: only SFSE's save/load messages drive the sidecar.");
			}
		}
		MainThread::PostPermanent([]() { Tick(); }, "DynamicAV");
		RegisterPapyrus();
		std::shared_lock lock(g_lock);
		REX::INFO("[DynamicAV] ready: {} value(s), {} list(s); sidecar {}.", g_slots.size(), g_lists.size(), g_persist ? "per save" : "off");
	}

	void OnPreLoadGame(std::string_view a_saveName)
	{
		g_currentStem = StemOf(a_saveName);
		std::unique_lock lock(g_lock);
		ResetLocked();
		g_playerKnown = false;
	}

	void OnPostLoadGame()
	{
		Restore();
	}

	void OnPreSaveGame(std::string_view a_saveName)
	{
		const auto stem = a_saveName.empty() ? std::string{} : StemOf(a_saveName);
		if (!stem.empty()) {
			Save(stem, State());
		}
		// Without a name the SaveLoadEvent sink writes it when the save completes.
	}

	void Dump()
	{
		std::shared_lock lock(g_lock);
		REX::INFO("[DynamicAV] {} name(s), {} stored row(s), {} regenerating, {} orphan row(s), {} list(s), save '{}'.",
			g_slots.size(), g_store.size(), g_regen.size(), g_orphans.size(), g_lists.size(), g_currentStem);
		for (std::size_t i = 0; i < g_slots.size(); ++i) {
			const auto& s = g_slots[i];
			if (s.kind == Kind::kPlugin) {
				REX::INFO("[DynamicAV]   #{} {} plugin AVIF {:08X}", i + 1, s.name, s.avifID);
			} else if (s.def) {
				const auto& d = s.def->decl;
				REX::INFO("[DynamicAV]   #{} {} {} default={} {} ({})", i + 1, s.name,
					s.kind == Kind::kStored ? "stored" : s.kind == Kind::kExclusive ? "exclusive" : "function",
					d.defaultValue, d.formula.empty() ? d.evaluator : d.formula, d.source);
			}
		}
		for (const auto& [lower, list] : g_lists) {
			REX::INFO("[DynamicAV]   list {}: {} form(s){}", list.name, list.forms.size(), list.declared ? " (declared)" : "");
		}
	}
}
