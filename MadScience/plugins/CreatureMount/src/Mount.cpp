#include "LivingHull.h"
#include "../../ArcaneConduit/src/Input.h"
#include "../../ArcaneConduit/src/Spells.h"
#include "Atmosphere.h"
#include "LivingDesigner.h"
#include "DynamicAV.h"
#include "../../ArcaneConduit/src/WorldRay.h"
#include "Mount.h"

#include "Config.h"
#include "FluidTags.h"
#include "Myconidra.h"
#include "VmBridge.h"

#include "Util/FormLookup.h"
#include "Util/Ini.h"
#include "Util/Jobs.h"
#include "Util/ProcessActors.h"

#include "RE/A/Actor.h"
#include "RE/B/BGSKeyword.h"
#include "RE/B/BGSListForm.h"
#include "RE/B/BSFixedString.h"
#include "RE/B/BSTEvent.h"
#include "RE/E/Events.h"
#include "RE/N/NiAVObject.h"
#include "RE/N/NiNode.h"
#include "RE/N/NiPoint.h"
#include "RE/P/PlayerCamera.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/P/ProcessLists.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESModel.h"
#include "RE/T/TESNPC.h"
#include "RE/T/TESObjectCELL.h"
#include "RE/T/TESObjectREFR.h"
#include "RE/T/TESRace.h"
#include "RE/U/UI.h"

#include "REX/LOG.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include <Xinput.h>

#include <chrono>
#include <optional>
#include <unordered_map>
#undef ERROR

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include <nlohmann/json.hpp>

namespace CMT
{
	namespace
	{
		using json = nlohmann::json;
		namespace fs = std::filesystem;

		constexpr int         kMaxDepth = 16;
		constexpr std::size_t kMaxVisit = 768;

		constexpr const char* kFallbackBones[] = {
			"Mount_Seat",
			"Mount_Saddle",
			"FLP_Mount",
			"Saddle",
			"Seat_Rider",
			"Rider",
			"Spine2",
			"Spine1",
			"Spine",
			"C_Spine",
			"Pelvis",
			"C_Hips",
			"COM",
			"NPC COM",
			"Root",
			"NPC Root",
		};

		bool g_installed{ false };
		bool g_hotkeyHeld{ false };
		bool g_activateHeld{ false };
		bool g_jumpHeld{ false };
		float g_activateCool{ 0.0f };
		float g_promptCool{ 0.0f };
		// Sidecar docs by path, filled on the main thread from Jobs results (see LoadSidecarSeats).
		std::unordered_map<std::string, std::optional<nlohmann::json>> g_sidecars;
		std::unordered_set<std::string> g_sidecarReads;

		struct Ride
		{
			RE::TESFormID mountID{ 0 };
			std::string   seatName;
			float         seatOffsetZ{ 0.0f };
			float         dismount{ 0.0f };   // metres to the side on dismount; 0 = Ride.DismountOffset
			float         maxSpeed{ 0.0f };
			RE::NiPoint3  lastPlayer{};
			int           missing3D{ 0 };
			bool          seated{ false };
			bool          blockedPlayerMove{ false };
			bool          disabledMountAttack{ false };
			bool          restoreFirstPerson{ false };
		};

		Ride g_ride;

		[[nodiscard]] const Settings& Cfg()
		{
			return Config::Get().GetSettings();
		}

		[[nodiscard]] bool ActorOrRaceHasKeyword(RE::Actor* a_actor, std::string_view a_editorID);

		[[nodiscard]] RE::Actor* Player()
		{
			return RE::PlayerCharacter::GetSingleton();
		}

		[[nodiscard]] std::string LowerCopy(std::string_view a_text)
		{
			std::string out{ a_text };
			for (auto& c : out) {
				c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			}
			return out;
		}

		[[nodiscard]] std::string_view NodeName(RE::NiAVObject* a_obj)
		{
			if (!a_obj || !a_obj->name.c_str()) {
				return {};
			}
			return a_obj->name.c_str();
		}

		[[nodiscard]] RE::NiAVObject* Root3D(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return nullptr;
			}
			const auto lock = a_ref->loadedData.LockRead();
			const auto* data = *lock;
			return data ? data->data3D.get() : nullptr;
		}

		[[nodiscard]] RE::TESRace* RaceOf(RE::Actor* a_actor)
		{
			if (!a_actor) {
				return nullptr;
			}
			if (a_actor->race) {
				return a_actor->race;
			}
			if (auto* npc = a_actor->GetNPC()) {
				return npc->GetRace();
			}
			return nullptr;
		}

		void NotifyHud(std::string_view a_text)
		{
			if (a_text.empty()) {
				return;
			}
			if (Cfg().hudNotify || Cfg().verbose) {
				REX::INFO("[CreatureMount] {}", a_text);
			}
			if (Cfg().hudNotify) {
				(void)ARC::VmBridge::NotifyHud(std::string{ a_text }.c_str());
			}
		}

		[[nodiscard]] std::string StemOf(std::string path)
		{
			for (auto& c : path) {
				if (c == '/') {
					c = '\\';
				}
			}
			const auto slash = path.find_last_of('\\');
			if (slash != std::string::npos) {
				path.erase(0, slash + 1);
			}
			const auto dot = path.find_last_of('.');
			if (dot != std::string_view::npos && dot > 0) {
				path.erase(dot);
			}
			return path;
		}

		[[nodiscard]] std::string ModelPath(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return {};
			}
			// Not GetTESModel(): that virtual slot (0xAF) calls a different function on
			// 1.16.244 and wrote through null. RTTI-cast the base form instead.
			const auto base = a_ref->GetBaseObject();
			if (auto* model = base ? starfield_cast<RE::TESModel*>(base.get()) : nullptr; model && model->model.c_str()) {
				return model->model.c_str();
			}
			return {};
		}

		[[nodiscard]] RE::NiAVObject* FindNamedCI(
			RE::NiAVObject*  a_obj,
			std::string_view a_lower,
			int              a_depth,
			std::size_t&     a_visited)
		{
			if (!a_obj || a_depth > kMaxDepth || a_visited >= kMaxVisit) {
				return nullptr;
			}
			++a_visited;
			const auto name = NodeName(a_obj);
			if (!name.empty() && LowerCopy(name) == a_lower) {
				return a_obj;
			}
			if (auto* node = a_obj->GetAsNiNode()) {
				for (auto& child : node->Children()) {
					if (auto* hit = FindNamedCI(child.get(), a_lower, a_depth + 1, a_visited)) {
						return hit;
					}
				}
			}
			return nullptr;
		}

		// By-name lookups walk the whole scene graph. Callers ask for the same few nodes every frame (whisker pads,
		// tail tip, booster sockets, saddle), which cost 13-17 ms a frame for one kitten (TickProfile, 2026-12-11).
		// Answers, misses included, are kept per 3D root and name for half a second.
		struct NodeMemo
		{
			RE::NiAVObject*                       root{ nullptr };
			std::string                           name;
			RE::NiAVObject*                       node{ nullptr };
			std::chrono::steady_clock::time_point at{};
		};
		inline std::vector<NodeMemo> g_nodeMemo;
		inline std::mutex            g_nodeMemoLock;

		[[nodiscard]] bool NodeMemoGet(RE::NiAVObject* a_root, std::string_view a_name, RE::NiAVObject*& a_out)
		{
			const auto       now = std::chrono::steady_clock::now();
			std::scoped_lock lock(g_nodeMemoLock);
			for (auto& m : g_nodeMemo) {
				if (m.root == a_root && m.name == a_name) {
					if (now - m.at > std::chrono::milliseconds(500)) {
						return false;
					}
					a_out = m.node;
					return true;
				}
			}
			return false;
		}

		void NodeMemoPut(RE::NiAVObject* a_root, std::string_view a_name, RE::NiAVObject* a_node)
		{
			const auto       now = std::chrono::steady_clock::now();
			std::scoped_lock lock(g_nodeMemoLock);
			for (auto& m : g_nodeMemo) {
				if (m.root == a_root && m.name == a_name) {
					m.node = a_node;
					m.at = now;
					return;
				}
			}
			if (g_nodeMemo.size() >= 256) {   // roots come and go with loaded 3D: start over rather than grow
				g_nodeMemo.clear();
			}
			g_nodeMemo.push_back({ a_root, std::string(a_name), a_node, now });
		}

		[[nodiscard]] RE::NiAVObject* FindNamed(RE::NiAVObject* a_root, std::string_view a_name)
		{
			if (!a_root || a_name.empty()) {
				return nullptr;
			}
			RE::NiAVObject* memo = nullptr;
			if (NodeMemoGet(a_root, a_name, memo)) {
				return memo;
			}
			const RE::BSFixedString exact{ std::string{ a_name }.c_str() };
			auto* hit = a_root->GetObjectByName(exact);
			if (!hit) {
				std::size_t visited = 0;
				hit = FindNamedCI(a_root, LowerCopy(a_name), 0, visited);
			}
			NodeMemoPut(a_root, a_name, hit);
			return hit;
		}

		struct SeatHit
		{
			std::string name;
			float       offsetZ{ 0.0f };
			float       speed{ 0.0f };
			float       dismount{ 0.0f };
			int         rank{ 0 };
		};

		void WalkSeats(RE::NiAVObject* a_obj, std::vector<SeatHit>& a_out, int a_depth, std::size_t& a_visited)
		{
			if (!a_obj || a_depth > kMaxDepth || a_visited >= kMaxVisit) {
				return;
			}
			++a_visited;
			const auto name = NodeName(a_obj);
			if (!name.empty()) {
				const auto tags = FLP::ParseTags(name);
				const bool tagged = tags.hasMount || FLP::LooksLikeMount(name);
				if (tagged) {
					SeatHit hit;
					hit.name = std::string{ name };
					hit.offsetZ = tags.mountOffset;
					hit.speed = tags.mountSpeed;
					hit.rank = tags.hasMount ? 3 : 2;
					a_out.push_back(std::move(hit));
				}
			}
			if (auto* node = a_obj->GetAsNiNode()) {
				for (auto& child : node->Children()) {
					WalkSeats(child.get(), a_out, a_depth + 1, a_visited);
				}
			}
		}

		void ApplyJsonSeat(const json& a_doc, std::vector<SeatHit>& a_out)
		{
			if (!a_doc.is_object()) {
				return;
			}
			if (a_doc.contains("mount") && a_doc["mount"].is_object()) {
				const auto& m = a_doc["mount"];
				SeatHit hit;
				if (m.contains("node") && m["node"].is_string()) {
					hit.name = m["node"].get<std::string>();
				}
				if (m.contains("offsetZ") && m["offsetZ"].is_number()) {
					hit.offsetZ = m["offsetZ"].get<float>();
				} else if (m.contains("offset") && m["offset"].is_number()) {
					hit.offsetZ = m["offset"].get<float>();
				}
				if (m.contains("speed") && m["speed"].is_number()) {
					hit.speed = std::max(0.0f, m["speed"].get<float>());
				}
				// Metres beside the mount on dismount (2026-12-12: a 24 m living ship needs more than the INI default).
				if (m.contains("dismount") && m["dismount"].is_number()) {
					hit.dismount = std::max(0.0f, m["dismount"].get<float>());
				}
				hit.rank = 4;
				if (!hit.name.empty() || hit.offsetZ != 0.0f) {
					a_out.push_back(std::move(hit));
				}
			}
			if (!a_doc.contains("segments") || !a_doc["segments"].is_array()) {
				return;
			}
			for (const auto& row : a_doc["segments"]) {
				if (!row.is_object()) {
					continue;
				}
				bool isMount = false;
				if (row.contains("mount")) {
					if (row["mount"].is_boolean()) {
						isMount = row["mount"].get<bool>();
					} else if (row["mount"].is_number()) {
						isMount = row["mount"].get<int>() != 0;
					} else if (row["mount"].is_string()) {
						const auto v = LowerCopy(row["mount"].get<std::string>());
						isMount = v != "0" && v != "false" && v != "no" && v != "off";
					}
				}
				if (!isMount) {
					continue;
				}
				SeatHit hit;
				hit.rank = 4;
				if (row.contains("node") && row["node"].is_string()) {
					hit.name = row["node"].get<std::string>();
				}
				if (row.contains("offsetZ") && row["offsetZ"].is_number()) {
					hit.offsetZ = row["offsetZ"].get<float>();
				}
				if (row.contains("speed") && row["speed"].is_number()) {
					hit.speed = std::max(0.0f, row["speed"].get<float>());
				}
				if (!hit.name.empty()) {
					a_out.push_back(std::move(hit));
				}
			}
		}

		bool LoadSidecarSeats(RE::Actor* a_actor, std::vector<SeatHit>& a_out)
		{
			if (!a_actor) {
				return true;
			}
			// Folders and sidecar files cached for the session (2026-12-07): this ran per actor per call, re-reading
			// FluidProbe.ini and probing every .flp.json path through MO2's virtual file system, which blocked the main
			// thread ~1.6 s at a time (Robo-Kitten SurfaceMesh::GatherMounts, bot run 14:52). Sidecars do not change
			// while the game runs.
			static const fs::path pluginsDir = fs::path{ SFCF::Ini::FromPluginModule("FluidProbe.ini").Path() }.parent_path();
			static const fs::path dataDir = pluginsDir.parent_path().parent_path();
			const auto model = ModelPath(a_actor);

			std::vector<std::string> stems;
			auto pushStem = [&](std::string_view a_stem) {
				if (a_stem.empty()) {
					return;
				}
				for (const auto& have : stems) {
					if (have == a_stem) {
						return;
					}
				}
				stems.emplace_back(a_stem);
			};
			pushStem(StemOf(model));
			if (auto* race = RaceOf(a_actor); race && race->GetFormEditorID()) {
				pushStem(race->GetFormEditorID());
			}
			if (auto* npc = a_actor->GetNPC(); npc && npc->GetFormEditorID()) {
				pushStem(npc->GetFormEditorID());
			}
			if (stems.empty()) {
				return true;
			}

			std::vector<fs::path> paths;
			for (const auto& stem : stems) {
				paths.push_back(pluginsDir / "MadScience" / "Segments" / (stem + ".flp.json"));
			}
			if (!model.empty()) {
				paths.push_back(dataDir / fs::path(model).replace_extension(".flp.json"));
			}

			// path -> parsed doc (nullopt = no file). Reads run on a Jobs worker: the first open of each path goes
			// through MO2's virtual file system and stalled GatherMounts 1.1 s when a new creature came into range
			// (TickProfile 2026-12-08 17:20:26). Until a path is read the actor counts as pending and is retried.
			bool complete = true;
			for (const auto& path : paths) {
				auto key = path.string();
				if (auto it = g_sidecars.find(key); it != g_sidecars.end()) {
					if (it->second) {
						ApplyJsonSeat(*it->second, a_out);
					}
					continue;
				}
				complete = false;
				if (!g_sidecarReads.insert(key).second) {
					continue;   // already queued
				}
				auto doc = std::make_shared<std::optional<json>>();
				auto work = [path, key, doc] {
					if (std::ifstream in(path); in) {
						try {
							json d;
							in >> d;
							*doc = std::move(d);
						} catch (const std::exception& e) {
							REX::WARN("[CreatureMount] sidecar '{}' parse failed: {}", key, e.what());
						}
					}
				};
				auto apply = [key, doc] {
					g_sidecars[key] = std::move(*doc);
					g_sidecarReads.erase(key);
				};
				if (!SFCF::Jobs::Enabled() || !SFCF::Jobs::TrySubmit(work, apply)) {
					work();
					apply();
					if (const auto& d = g_sidecars[key]) {
						ApplyJsonSeat(*d, a_out);
					}
					continue;
				}
			}
			return complete;
		}

		void ApplyKeywordSeats(RE::Actor* a_actor, std::vector<SeatHit>& a_out)
		{
			if (!a_actor) {
				return;
			}
			auto* root = Root3D(a_actor);
			for (const auto& bind : Cfg().seats) {
				if (!ActorOrRaceHasKeyword(a_actor, bind.keyword)) {
					continue;
				}
				SeatHit hit;
				hit.name = bind.node;
				hit.offsetZ = bind.offsetZ;
				hit.speed = bind.speed;
				hit.rank = (root && FindNamed(root, bind.node)) ? 3 : 2;
				a_out.push_back(std::move(hit));
			}
		}

		[[nodiscard]] SeatHit ComputeSeat(RE::Actor* a_actor, bool a_taggedOnly, bool& a_complete)
		{
			SeatHit best;
			a_complete = true;
			if (!a_actor) {
				return best;
			}
			std::vector<SeatHit> hits;
			if (auto* root = Root3D(a_actor)) {
				std::size_t visited = 0;
				WalkSeats(root, hits, 0, visited);
			}
			a_complete = LoadSidecarSeats(a_actor, hits);
			ApplyKeywordSeats(a_actor, hits);

			for (auto& hit : hits) {
				if (hit.rank > best.rank) {
					best = hit;
				}
			}
			if (best.rank > 0 || a_taggedOnly) {
				return best;
			}

			if (auto* root = Root3D(a_actor)) {
				for (const auto* name : kFallbackBones) {
					if (FindNamed(root, name)) {
						best.name = name;
						best.rank = 1;
						return best;
					}
				}
			}
			return best;
		}

		// The seat pick walks the whole node tree, reads sidecars and looks up keywords. It ran for every actor in
		// the look cone on every facing scan and every SurfaceMesh pass (0.75 ms/frame, 125 ms peaks, 2026-12-08).
		// The answer only changes when the actor's 3D is rebuilt, so it is kept per actor and loaded root.
		struct SeatCache
		{
			const RE::NiAVObject* root{ nullptr };
			SeatHit               tagged;
			SeatHit               any;
		};
		std::unordered_map<std::uint32_t, SeatCache> g_seatCache;

		[[nodiscard]] SeatHit BestSeat(RE::Actor* a_actor, bool a_taggedOnly)
		{
			if (!a_actor) {
				return {};
			}
			const auto* root = Root3D(a_actor);
			const auto  id = a_actor->GetFormID();
			if (auto it = g_seatCache.find(id); it != g_seatCache.end() && root && it->second.root == root) {
				return a_taggedOnly ? it->second.tagged : it->second.any;
			}
			bool       complete = true;
			const auto tagged = ComputeSeat(a_actor, true, complete);
			const auto any = tagged.rank > 0 ? tagged : ComputeSeat(a_actor, false, complete);
			if (root && complete) {
				if (g_seatCache.size() > 4096) {
					g_seatCache.clear();
				}
				g_seatCache[id] = SeatCache{ root, tagged, any };
			}
			return a_taggedOnly ? tagged : any;
		}

		[[nodiscard]] bool HasTagSeat(RE::Actor* a_actor)
		{
			return BestSeat(a_actor, true).rank >= 2;
		}

		[[nodiscard]] float ResolveRideSpeed(RE::Actor* a_actor, const SeatHit& a_seat)
		{
			if (a_seat.speed > 0.0f) {
				return a_seat.speed;
			}
			if (a_actor) {
				for (const auto& bind : Cfg().seats) {
					if (bind.speed > 0.0f && ActorOrRaceHasKeyword(a_actor, bind.keyword)) {
						return bind.speed;
					}
				}
			}
			return Cfg().maxSpeed;
		}

		[[nodiscard]] bool NameInList(std::string_view a_name, const std::vector<std::string>& a_list)
		{
			if (a_name.empty()) {
				return false;
			}
			const auto lower = LowerCopy(a_name);
			for (const auto& item : a_list) {
				if (LowerCopy(item) == lower) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] bool ActorOrRaceHasKeyword(RE::Actor* a_actor, std::string_view a_editorID)
		{
			if (!a_actor || a_editorID.empty()) {
				return false;
			}
			if (auto* kw = SFCF::Forms::ByEditorID<RE::BGSKeyword>(a_editorID)) {
				if (a_actor->HasKeyword(kw)) {
					return true;
				}
			}
			if (auto* npc = a_actor->GetNPC()) {
				if (npc->HasKeyword(a_editorID)) {
					return true;
				}
			}
			if (auto* race = RaceOf(a_actor); race && race->HasKeywordString(a_editorID)) {
				return true;
			}
			return false;
		}

		[[nodiscard]] bool Skipped(RE::Actor* a_actor)
		{
			for (const auto& kw : Cfg().skipKeywords) {
				if (ActorOrRaceHasKeyword(a_actor, kw)) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] bool InFormLists(RE::Actor* a_actor)
		{
			if (!a_actor || Cfg().formLists.empty()) {
				return false;
			}
			auto* npc = a_actor->GetNPC();
			auto* race = RaceOf(a_actor);
			for (const auto& edid : Cfg().formLists) {
				auto* list = SFCF::Forms::ByEditorID<RE::BGSListForm>(edid);
				if (!list) {
					continue;
				}
				for (auto* form : list->arrayOfForms) {
					if (!form) {
						continue;
					}
					if (form == a_actor || form == npc || form == race) {
						return true;
					}
					if (form == a_actor->GetBaseObject().get()) {
						return true;
					}
				}
			}
			return false;
		}

		[[nodiscard]] bool EditorIDMatch(RE::Actor* a_actor)
		{
			if (!a_actor) {
				return false;
			}
			auto check = [](RE::TESForm* a_form, const std::vector<std::string>& a_list) {
				if (!a_form || a_list.empty()) {
					return false;
				}
				const char* edid = a_form->GetFormEditorID();
				return edid && NameInList(edid, a_list);
			};
			if (check(a_actor, Cfg().editorIDs) || check(a_actor->GetBaseObject().get(), Cfg().editorIDs)) {
				return true;
			}
			if (auto* npc = a_actor->GetNPC(); check(npc, Cfg().editorIDs)) {
				return true;
			}
			return check(RaceOf(a_actor), Cfg().raceEditorIDs);
		}

		[[nodiscard]] bool HasMountFlag(RE::Actor* a_actor)
		{
			return a_actor && a_actor->boolFlags.all(RE::Actor::BOOL_FLAGS::kIsAMount);
		}

		[[nodiscard]] bool HasMountKeyword(RE::Actor* a_actor)
		{
			for (const auto& kw : Cfg().keywords) {
				if (ActorOrRaceHasKeyword(a_actor, kw)) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] bool QualifiesUncached(RE::Actor* a_actor);

		// Cached per actor for 10 s and per 3D root (2026-12-07): the seat search under it walks the whole node tree
		// case-insensitively and probes sidecar files, which gave this task ~45 ms spikes every few seconds.
		[[nodiscard]] bool Qualifies(RE::Actor* a_actor)
		{
			if (!a_actor) {
				return false;
			}
			struct Entry
			{
				bool        result{ false };
				const void* root{ nullptr };
				std::chrono::steady_clock::time_point at{};
			};
			static std::unordered_map<std::uint32_t, Entry> cache;
			const auto now = std::chrono::steady_clock::now();
			const void* root = Root3D(a_actor);
			auto& e = cache[a_actor->GetFormID()];
			if (e.at.time_since_epoch().count() != 0 && e.root == root && now - e.at < std::chrono::seconds(10)) {
				return e.result;
			}
			if (cache.size() > 512) {
				cache.clear();
			}
			Entry fresh{ QualifiesUncached(a_actor), root, now };
			cache[a_actor->GetFormID()] = fresh;
			return fresh.result;
		}

		[[nodiscard]] bool QualifiesUncached(RE::Actor* a_actor)
		{
			const auto& cfg = Cfg();
			if (Skipped(a_actor)) {
				return false;
			}

			// The seat search (HasTagSeat / BestSeat: 3D walk + sidecar JSON read) is the expensive test: run it last,
			// after the cheap keyword / flag / list / EditorID tests (88 ms hitch in a 4-creature fight, 2026-12-07).
			if (cfg.requireTag) {
				return HasTagSeat(a_actor);
			}
			if (cfg.allowKeywords && HasMountKeyword(a_actor)) {
				return true;
			}
			if (cfg.allowActorFlag && HasMountFlag(a_actor)) {
				return true;
			}
			if (cfg.allowFormList && InFormLists(a_actor)) {
				return true;
			}
			if (cfg.allowEditorIDs && EditorIDMatch(a_actor)) {
				return true;
			}
			// rank >= 1 includes tagged seats (rank >= 2), so one search covers both cases.
			return cfg.allowUntaggedBones ? BestSeat(a_actor, false).rank >= 1 : HasTagSeat(a_actor);
		}

		[[nodiscard]] RE::NiPoint3 SeatWorld(RE::Actor* a_mount, const Ride& a_ride)
		{
			RE::NiPoint3 pos = a_mount->GetPosition();
			pos.z += Cfg().seatOffsetZ + a_ride.seatOffsetZ;
			if (a_ride.seatName.empty()) {
				return pos;
			}
			if (auto* root = Root3D(a_mount)) {
				if (auto* node = FindNamed(root, a_ride.seatName)) {
					pos = node->world.translate;
					pos.z += Cfg().seatOffsetZ + a_ride.seatOffsetZ;
				}
			}
			return pos;
		}

		[[nodiscard]] RE::Actor* LookupActor(RE::TESFormID a_id)
		{
			if (a_id == 0) {
				return nullptr;
			}
			auto* form = RE::TESForm::LookupByID(a_id);
			return form ? form->As<RE::Actor>() : nullptr;
		}

		void RestoreRideFlags(RE::Actor* a_player, RE::Actor* a_mount)
		{
			if (g_ride.blockedPlayerMove && a_player) {
				a_player->boolFlags.reset(RE::Actor::BOOL_FLAGS::kMovementBlocked);
			}
			if (g_ride.disabledMountAttack && a_mount) {
				a_mount->boolFlags.reset(RE::Actor::BOOL_FLAGS::kAttackingDisabled);
			}
			g_ride.blockedPlayerMove = false;
			g_ride.disabledMountAttack = false;
		}

		void RestoreRideCamera()
		{
			if (!g_ride.restoreFirstPerson) {
				return;
			}
			g_ride.restoreFirstPerson = false;
			auto* cam = RE::PlayerCamera::GetSingleton();
			if (!cam || !cam->IsInThirdPerson()) {
				return;
			}
			cam->ForceFirstPerson();
		}

		void ApplyRideCamera()
		{
			g_ride.restoreFirstPerson = false;
			if (!Cfg().forceThirdPerson) {
				return;
			}
			auto* cam = RE::PlayerCamera::GetSingleton();
			if (!cam || !cam->IsInFirstPerson()) {
				return;
			}
			cam->ForceThirdPerson();
			g_ride.restoreFirstPerson = true;
		}

		void ApplyRideFlags(RE::Actor* a_player, RE::Actor* a_mount)
		{
			if (!Cfg().pacifyMount || !a_player || !a_mount) {
				return;
			}
			a_player->StopCombat();
			a_mount->StopCombat();
			if (a_player->boolFlags.none(RE::Actor::BOOL_FLAGS::kMovementBlocked)) {
				a_player->boolFlags.set(RE::Actor::BOOL_FLAGS::kMovementBlocked);
				g_ride.blockedPlayerMove = true;
			}
			if (a_mount->boolFlags.none(RE::Actor::BOOL_FLAGS::kAttackingDisabled)) {
				a_mount->boolFlags.set(RE::Actor::BOOL_FLAGS::kAttackingDisabled);
				g_ride.disabledMountAttack = true;
			}
		}

		void FinishDismount(RE::Actor* a_player, RE::Actor* a_mount, const char* a_why, bool a_relocate)
		{
			RestoreRideFlags(a_player, a_mount);
			RestoreRideCamera();
			if (a_relocate && a_player && a_mount) {
				const float yaw = a_mount->GetAngleZ();
				RE::NiPoint3 side{ std::cos(yaw), -std::sin(yaw), 0.0f };
				auto pos = a_mount->GetPosition();
				const float away = g_ride.dismount > 0.0f ? g_ride.dismount : Cfg().dismountOffset;
				pos.x += side.x * away;
				pos.y += side.y * away;
				a_player->SetPosition(pos, true);
				a_player->NotifyAnimationGraphImpl(RE::BSFixedString("SitStop"));
			} else if (a_player) {
				a_player->NotifyAnimationGraphImpl(RE::BSFixedString("SitStop"));
			}
			if (Cfg().verbose) {
				REX::INFO("[CreatureMount] dismount ({})", a_why);
			}
			if (a_why && std::string_view{ a_why } != "clear") {
				NotifyHud("Dismounted.");
			}
			g_ride = {};
		}

		// Reach is measured to the creature's edge, not its origin (2026-12-12): with Range in metres (4 m) a 24 m
		// living ship's origin sits under its belly, out of reach from beside the body. Range + the 3D bound radius
		// (capped) keeps small mounts as before and lets big ones be mounted from their side.
		constexpr float kMaxMountRadius = 40.0f;

		[[nodiscard]] bool InReach(const RE::NiPoint3& a_from, RE::Actor* a_actor, float a_range)
		{
			RE::NiPoint3 centre = a_actor->GetPosition();
			float        radius = 0.0f;
			if (auto* root = Root3D(a_actor); root && root->worldBound.radius > 0.05f) {
				centre = root->worldBound.center;
				radius = std::min(root->worldBound.radius, kMaxMountRadius);
			}
			const float reach = a_range + radius;
			return a_from.GetSquaredDistance(centre) <= reach * reach ||
			       a_from.GetSquaredDistance(a_actor->GetPosition()) <= a_range * a_range;
		}

		[[nodiscard]] std::vector<RE::Actor*> NearbyActors(RE::Actor* a_anchor, float a_range)
		{
			std::vector<RE::Actor*> out;
			if (!a_anchor || a_range <= 0.0f) {
				return out;
			}
			const auto origin = a_anchor->GetPosition();
			const float rangeSq = a_range * a_range;
			std::unordered_set<RE::Actor*> seen;
			std::vector<std::pair<float, RE::Actor*>> ranked;

			auto consider = [&](RE::Actor* a_actor) {
				if (!a_actor || a_actor == a_anchor) {
					return;
				}
				if (!seen.insert(a_actor).second) {
					return;
				}
				const float distSq = origin.GetSquaredDistance(a_actor->GetPosition());
				if (distSq > rangeSq && !InReach(origin, a_actor, a_range)) {
					return;
				}
				ranked.emplace_back(distSq, a_actor);
			};

			SFCF::ProcessActors::ForEach(SFCF::ProcessActors::kAll, consider);
			if (auto* cell = a_anchor->parentCell) {
				cell->ForEachReferenceInRange(
					RE::NiPoint3A(origin.x, origin.y, origin.z),
					a_range + kMaxMountRadius,
					[&](const RE::NiPointer<RE::TESObjectREFR>& a_ref) {
						if (a_ref) {
							consider(a_ref->As<RE::Actor>());
						}
						return RE::BSContainer::ForEachResult::kContinue;
					});
			}
			std::ranges::sort(ranked, {}, [](const auto& a_pair) { return a_pair.first; });
			out.reserve(ranked.size());
			for (const auto& [dist, actor] : ranked) {
				out.push_back(actor);
			}
			return out;
		}

		[[nodiscard]] float FacingDot(RE::Actor* a_player, RE::Actor* a_actor)
		{
			if (!a_player || !a_actor) {
				return -1.0f;
			}
			const auto to = a_actor->GetPosition() - a_player->GetPosition();
			RE::NiPoint3 flat{ to.x, to.y, 0.0f };
			const float  len = flat.Length();
			if (len < 1.0f) {
				return 1.0f;
			}
			flat *= 1.0f / len;
			const float yaw = a_player->GetAngleZ();
			const RE::NiPoint3 fwd{ std::sin(yaw), std::cos(yaw), 0.0f };
			return flat.Dot(fwd);
		}

		[[nodiscard]] RE::Actor* FindFacingMount(RE::Actor* a_player)
		{
			if (!a_player) {
				return nullptr;
			}
			RE::Actor* facing = nullptr;
			float      best = Cfg().lookDot;
			for (auto* actor : NearbyActors(a_player, Cfg().range)) {
				// Cheap facing test first: CanMount (seat search) only for actors in the look cone.
				const float dot = FacingDot(a_player, actor);
				if (dot >= best && CanMount(actor)) {
					best = dot;
					facing = actor;
				}
			}
			return facing;
		}

		[[nodiscard]] bool PadButtonY()
		{
			XINPUT_STATE state{};
			if (::XInputGetState(0, &state) != ERROR_SUCCESS) {
				return false;
			}
			return (state.Gamepad.wButtons & XINPUT_GAMEPAD_Y) != 0;
		}

		[[nodiscard]] bool PadButtonA()
		{
			XINPUT_STATE state{};
			if (::XInputGetState(0, &state) != ERROR_SUCCESS) {
				return false;
			}
			return (state.Gamepad.wButtons & XINPUT_GAMEPAD_A) != 0;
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
				"PhotoModeMenu",
				"ConsoleMenu",
				"Console",
			};
			for (const auto* name : kMenus) {
				if (ui->IsMenuOpen(RE::BSFixedString{ name })) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] RE::NiPoint3 WishDelta(RE::Actor* a_player, float a_seconds)
		{
			RE::NiPoint3 wish{};
			if (!a_player || a_seconds <= 0.0f || BlockingMenu()) {
				return wish;
			}
			const float yaw = a_player->GetAngleZ();
			const RE::NiPoint3 fwd{ std::sin(yaw), std::cos(yaw), 0.0f };
			const RE::NiPoint3 right{ fwd.y, -fwd.x, 0.0f };
			const auto keyDown = [](int a_vk) {
				return (::GetAsyncKeyState(a_vk) & 0x8000) != 0;
			};
			if (keyDown('W')) {
				wish += fwd;
			}
			if (keyDown('S')) {
				wish -= fwd;
			}
			if (keyDown('D')) {
				wish += right;
			}
			if (keyDown('A')) {
				wish -= right;
			}

			XINPUT_STATE state{};
			if (::XInputGetState(0, &state) == ERROR_SUCCESS) {
				constexpr float kDead = 7849.0f;
				const float     lx = static_cast<float>(state.Gamepad.sThumbLX);
				const float     ly = static_cast<float>(state.Gamepad.sThumbLY);
				if (std::fabs(lx) > kDead || std::fabs(ly) > kDead) {
					wish += fwd * (ly / 32767.0f);
					wish += right * (lx / 32767.0f);
				}
			}

			const float len = wish.Length();
			if (len < 0.05f) {
				return {};
			}
			wish *= ((g_ride.maxSpeed > 0.0f ? g_ride.maxSpeed : Cfg().maxSpeed) * a_seconds) / len;
			return wish;
		}

		void PollHotkey()
		{
			const auto keyDown = [](std::uint32_t a_vk) {
				return a_vk != 0 && (::GetAsyncKeyState(static_cast<int>(a_vk)) & 0x8000) != 0;
			};
			const bool hotDown = keyDown(Cfg().hotkeyVK) || (Cfg().gamepadY && PadButtonY());
			const bool actDown = keyDown(Cfg().activateVK);
			const bool jumpDown =
				Cfg().dismountOnJump &&
				(keyDown(Cfg().jumpVK) || (Cfg().gamepadA && PadButtonA()));
			if (BlockingMenu()) {
				g_hotkeyHeld = hotDown;
				g_activateHeld = actDown;
				g_jumpHeld = jumpDown;
				return;
			}

			if (hotDown && !g_hotkeyHeld) {
				if (IsMounted()) {
					Dismount();
				} else {
					MountNearest();
				}
			}
			g_hotkeyHeld = hotDown;

			if (actDown && !g_activateHeld && !IsMounted()) {
				if (auto* facing = FindFacingMount(Player())) {
					MountActor(facing);
				}
			}
			g_activateHeld = actDown;

			if (jumpDown && !g_jumpHeld && IsMounted()) {
				Dismount();
			}
			g_jumpHeld = jumpDown;
		}

		void MaybePrompt(float a_seconds)
		{
			if (!Cfg().hudNotify || IsMounted()) {
				g_promptCool = 0.0f;
				return;
			}
			g_promptCool = std::max(0.0f, g_promptCool - a_seconds);
			if (g_promptCool > 0.0f) {
				return;
			}
			if (FindFacingMount(Player())) {
				NotifyHud("H or Y to mount.");
				g_promptCool = 5.0f;
			} else {
				// The scan walks every actor and every reference in the cell. Run
				// every frame it was 88% of all mod tick time with seven creatures
				// nearby (TickProfile, 2026-12-04); a prompt does not need more
				// than four looks a second.
				g_promptCool = 0.25f;
			}
		}

		class ActivateSink final : public RE::BSTEventSink<RE::TESActivateEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::TESActivateEvent& a_event,
				RE::BSTEventSource<RE::TESActivateEvent>*) override
			{
				if (!Cfg().enabled || g_activateCool > 0.0f) {
					return RE::BSEventNotifyControl::kContinue;
				}
				auto* source = a_event.source.get();
				auto* target = a_event.target.get();
				auto* player = Player();
				if (!source || !target || source != player) {
					return RE::BSEventNotifyControl::kContinue;
				}
				auto* actor = target->As<RE::Actor>();
				if (!actor) {
					return RE::BSEventNotifyControl::kContinue;
				}
				if (IsMounted()) {
					if (Cfg().dismountOnActivate && actor->GetFormID() == g_ride.mountID) {
						Dismount();
						g_activateCool = 0.45f;
					}
					return RE::BSEventNotifyControl::kContinue;
				}
				if (CanMount(actor)) {
					MountActor(actor);
					g_activateCool = 0.45f;
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		class DeathSink final : public RE::BSTEventSink<RE::TESDeathEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::TESDeathEvent& a_event,
				RE::BSTEventSource<RE::TESDeathEvent>*) override
			{
				if (!Cfg().dismountOnDeath || !IsMounted()) {
					return RE::BSEventNotifyControl::kContinue;
				}
				auto* dying = a_event.actorDying.get();
				if (dying && dying->GetFormID() == g_ride.mountID) {
					Dismount();
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		class CombatSink final : public RE::BSTEventSink<RE::TESCombatEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::TESCombatEvent& a_event,
				RE::BSTEventSource<RE::TESCombatEvent>*) override
			{
				if (!Cfg().pacifyMount || !IsMounted() || a_event.state == RE::ACTOR_COMBAT_STATE::kNone) {
					return RE::BSEventNotifyControl::kContinue;
				}
				auto* player = Player();
				auto* mount = LookupActor(g_ride.mountID);
				auto* src = a_event.source.get();
				auto* tgt = a_event.target.get();
				if (!player || !mount || !src) {
					return RE::BSEventNotifyControl::kContinue;
				}
				const bool involves =
					(src == player && tgt == mount) ||
					(src == mount && tgt == player) ||
					(src == mount && !tgt);
				if (involves) {
					player->StopCombat();
					mount->StopCombat();
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		ActivateSink g_activate;
		DeathSink    g_death;
		CombatSink   g_combat;
	}

    // One bounded update from the shell controller. No retained game pointers.
    // 1 helm, 2 follow, 3 hover, 4 return, 5 set down, 6 set down with pilot.
    int SurfaceStep(RE::Actor* body, RE::TESObjectREFR* deck, RE::TESObjectREFR* home,
                    int mode, float dt)
    {
        const bool chase = (mode & 0x100) != 0;
        mode &= ~0x100;
        auto* p = Player();
        if (!p || !body || !deck || !home || mode < 1 || mode > 12 ||
            !std::isfinite(dt)) return -1;
        if (BlockingMenu()) return 0;
        dt = std::clamp(dt, 0.f, .12f);
        const auto pos = body->GetPosition();
        const auto pilot = p->GetPosition();
        // 10 and 11 are helm ticks with prepaid boost and failed-spend cooldown.
        const bool drive = mode == 12;
        const bool helm = mode == 1 || mode == 10 || mode == 11 || drive;
        if(!Living::SurfaceMotion(body,home,helm,chase && (helm || mode==6 || mode==7))) return -1;
        int guns = 0;
        const bool aboard = helm || mode == 6;
        const bool landing = mode == 5 || mode == 6;
        bool requestBoost = false;
        int lift = 0;
        RE::NiPoint3 step{};
        if (helm || mode == 7) {
            XINPUT_STATE pad{};
            ::XInputGetState(0, &pad);
            const auto held = [&](int key, WORD button) {
                return (::GetAsyncKeyState(key) & 0x8000) != 0 || (pad.Gamepad.wButtons & button) != 0;
            };
            if (helm) {
                if (held(VK_NUMPAD1, XINPUT_GAMEPAD_DPAD_LEFT)) guns = 8;
                else if (held(VK_NUMPAD2, XINPUT_GAMEPAD_DPAD_RIGHT)) guns = 16;
                else if (held(VK_NUMPAD3, XINPUT_GAMEPAD_RIGHT_SHOULDER)) guns = 24;
            }
            lift = int(held('R', XINPUT_GAMEPAD_DPAD_UP)) - int(held('F', XINPUT_GAMEPAD_DPAD_DOWN));
            const bool precision = held('X', XINPUT_GAMEPAD_LEFT_SHOULDER);
            const bool boost = helm && !precision && held(VK_SHIFT, XINPUT_GAMEPAD_LEFT_THUMB);
            step = WishDelta(p, dt);
            const auto length = step.Length();
            if (length > .0001f) {
                const float speed = drive ? (precision ? 3.f : 11.f) : Atmosphere::speed(boost && mode == 10, precision);
                const float thrust = precision ? 1.f : 1.f + .10f * Designer::Bonus(home,2);
                step *= speed * thrust * dt / length;
                requestBoost = boost && mode == 1;
            }
        } else if (mode == 2 || mode == 4 || mode == 8 || mode == 9) {
            // For pursuit the caller supplies its validated hostile target as the waypoint.
            step = (mode == 8 ? deck->GetPosition() : mode == 4 ? home->GetPosition() : pilot) - pos;
            step.z = 0.f;
            const float d = step.Length();
            const float stop = mode == 4 ? 0.f : mode == 8 ? 12.f : 22.f;
            if (mode == 9 && d <= stop + .1f) return 3;
            if (mode == 4 && d < .25f) return 2;
            if (d > stop) step *= std::min(d - stop, 7.f * dt) / d;
            else step = {};
        }
        auto next = pos + step;
        if (drive) {
            // Advance in short footfalls. Reject the entire tick on a cliff or wall.
            const int count = std::max(1, int(std::ceil(step.Length() / .4f)));
            const auto stride = step * (1.f / count);
            next = pos;
            for (int i=0; i<count; ++i) {
                auto from = next;
                from.z += .85f;
                const auto above = from + stride;
                if (stride.Length() > .001f && ARC::WorldRay::CastFor(body,from,above).hit) return guns;
                auto below = above;
                below.z -= 1.8f;
                const auto foot = ARC::WorldRay::CastFor(body,above,below);
                const float rise = .90f - foot.distance;
                if (!foot.hit || !Atmosphere::driveable(rise,foot.normal.z,stride.Length())) return guns;
                next += stride;
                next.z += rise;
            }
            if ((next-pos).Length() > .001f) {
                body->SetPosition(next,true);
                p->SetPosition(pilot+(next-pos),true);
            }
            return guns;
        }
        // Sweep the path as well as checking the destination at boost speed.
        if (step.Length() > .001f && ARC::WorldRay::CastFor(body, pos, next).hit)
            next = pos;
        auto from = next;
        from.z += .35f;
        auto to = from;
        to.z -= Atmosphere::probe;
        const auto floor = ARC::WorldRay::CastFor(body, from, to);
        if (!floor.hit || !std::isfinite(floor.distance) || floor.distance < 0 ||
            floor.distance > Atmosphere::probe) return -2;
        const float clearance = floor.distance - .35f;
        if (landing && !Atmosphere::safeLanding(floor.normal.z)) return -2;
        if (landing && std::abs(clearance - .05f) < .06f) return 1;
        if (!landing && clearance < Atmosphere::hover - .5f) next = pos;
        const int command = helm || mode == 7 || mode == 3 ? lift : -1;
        next.z += Atmosphere::vertical(clearance, command, landing, dt);
        if (next.z > pos.z && ARC::WorldRay::CastFor(body, pos, next).hit) return -2;
        const auto shift = next - pos;
        if (shift.Length() > .001f) {
            body->SetPosition(next, true);
            // Papyrus moves the static deck after this call.
            if (aboard) p->SetPosition(pilot + shift, true);
        }
        return guns + (requestBoost && (next.x != pos.x || next.y != pos.y) ? 4 : 0);
    }

	void Install()
	{
		if (g_installed) {
			return;
		}
        ARC::Input::Watch(0x52); // DIK_NUMPAD0
		SFCF::DynamicAV::Declaration reserve;
		reserve.name = "Arc_DAV_LivingShipBoost";
		reserve.source = "CreatureMount";
		reserve.defaultValue = reserve.maxValue = 100.f;
		reserve.minValue = 0.f;
		reserve.regenRate = 5.f;
		reserve.regenDelay = 3.f;
		std::string error;
		if (!SFCF::DynamicAV::Declare(reserve, &error)) {
			REX::WARN("[CreatureMount] Boost reserve: {}", error);
		}
		if (auto* src = RE::TESActivateEvent::GetEventSource()) {
			src->RegisterSink(&g_activate);
		} else {
			REX::WARN("[CreatureMount] TESActivateEvent source missing; use HotkeyVK or Papyrus.");
		}
		if (auto* src = RE::TESDeathEvent::GetEventSource()) {
			src->RegisterSink(&g_death);
		}
		if (auto* src = RE::TESCombatEvent::GetEventSource()) {
			src->RegisterSink(&g_combat);
		}
		g_installed = true;
		REX::INFO("[CreatureMount] activate/death/combat sinks installed. Mesh tags: FLP:mount=saddle / Mount_Seat.");
	}

	void Clear()
	{
		RestoreRideFlags(Player(), LookupActor(g_ride.mountID));
		RestoreRideCamera();
		g_ride = {};
		g_hotkeyHeld = false;
		g_activateHeld = false;
		g_jumpHeld = false;
		g_activateCool = 0.0f;
		g_promptCool = 0.0f;
		g_seatCache.clear();
	}

	void NoteSkippedFrame()
	{
		auto* player = Player();
		if (player && g_ride.seated) {
			g_ride.lastPlayer = player->GetPosition();
		}
	}

	void Update(float a_seconds)
	{
        static bool held=false;
        const bool down=ARC::Input::Live() && ARC::Input::Held(0x52);
        if((down || held) && (BlockingMenu() || !Living::CastMouth(a_seconds,down && !held,down)))
            ARC::Spells::CancelMouth();
        held=down;
		if (!Cfg().enabled) {
			return;
		}
		if (g_activateCool > 0.0f) {
			g_activateCool = std::max(0.0f, g_activateCool - a_seconds);
		}
		PollHotkey();
		if (!IsMounted()) {
			MaybePrompt(a_seconds);
		}

		auto* player = Player();
		if (!player || !g_ride.seated) {
			return;
		}
		auto* mount = LookupActor(g_ride.mountID);
		if (!mount) {
			FinishDismount(player, nullptr, "lost", false);
			return;
		}
		if (mount->IsDeleted() || mount->IsDisabled() || mount->IsDead()) {
			FinishDismount(player, mount, "lost", true);
			return;
		}
		if (player->IsDead()) {
			FinishDismount(player, mount, "player", false);
			return;
		}
		// Actor::IsJumping has no standalone function on 1.16.244 (CommonLibSF
		// ID 0, the engine inlines it). The engine reads the graph variable
		// bInJumpState through IAnimationGraphManagerHolder slot 0x13 (int
		// getter) and treats non-zero as jumping; do the same.
		static const RE::BSFixedString kInJumpState{ "bInJumpState" };
		std::int32_t                   inJump = 0;
		const auto*                    graph = static_cast<const RE::IAnimationGraphManagerHolder*>(player);
		if (Cfg().dismountOnJump && graph->GetGraphVariableImplInt(kInJumpState, inJump) && inJump != 0) {
			FinishDismount(player, mount, "jump", true);
			return;
		}

		const auto playerPos = player->GetPosition();
		auto       travel = playerPos - g_ride.lastPlayer;
		travel.z = 0.0f;
		const float travelLen = travel.Length();
		if (Cfg().dismountOnTeleport && travelLen > Cfg().teleportDelta) {
			FinishDismount(player, mount, "teleport", false);
			return;
		}
		if (Cfg().dismountOnTeleport && player->parentCell && mount->parentCell &&
		    player->parentCell != mount->parentCell) {
			FinishDismount(player, mount, "cell", false);
			return;
		}

		if (!Root3D(mount)) {
			++g_ride.missing3D;
			if (g_ride.missing3D >= 8) {
				const float r = Cfg().range * 2.0f;
				const bool  close =
					playerPos.GetSquaredDistance(mount->GetPosition()) <= r * r;
				FinishDismount(player, mount, "unloaded", close);
			}
			return;
		}
		g_ride.missing3D = 0;

		if (Cfg().steerFromPlayer && !Living::Bound(mount)) {
			const auto wish = WishDelta(player, a_seconds);
			if (wish.Length() > 0.01f) {
				auto next = mount->GetPosition() + wish;
				mount->SetPosition(next, true);
				mount->data.angle.z = player->GetAngleZ();
			}
		}

		if (Cfg().pacifyMount && mount->IsInCombat()) {
			player->StopCombat();
			mount->StopCombat();
		}

		const auto seat = SeatWorld(mount, g_ride);
		player->SetPosition(seat, true);
		player->data.angle.z = mount->GetAngleZ();
		g_ride.lastPlayer = seat;
	}

	bool Enabled()
	{
		return Cfg().enabled;
	}

	bool IsMounted()
	{
		return g_ride.seated && g_ride.mountID != 0;
	}

	bool IsMountable(RE::Actor* a_actor)
	{
		return Cfg().enabled && Qualifies(a_actor);
	}

	bool CanMount(RE::Actor* a_actor)
	{
		auto* player = Player();
		if (!Cfg().enabled || !player || !a_actor || a_actor == player) {
			return false;
		}
		if (IsMounted()) {
			return false;
		}
		if (ARC::Myconidra::PlayerIsLatched()) {
			return false;
		}
		if (!Cfg().deadOk && a_actor->IsDead()) {
			return false;
		}
		if (Cfg().teammateOnly && !a_actor->boolBits.all(RE::Actor::BOOL_BITS::kPlayerTeammate)) {
			return false;
		}
		if (!Cfg().hostileOk && a_actor->IsHostileToActor(player)) {
			return false;
		}
		if (!InReach(player->GetPosition(), a_actor, Cfg().range)) {
			return false;
		}
		return Qualifies(a_actor);
	}

	RE::Actor* CurrentMount()
	{
		return IsMounted() ? LookupActor(g_ride.mountID) : nullptr;
	}

	bool MountActor(RE::Actor* a_actor)
	{
		auto* player = Player();
		if (!CanMount(a_actor) || !player) {
			return false;
		}
		const auto seat = BestSeat(a_actor, Cfg().requireTag);
		g_ride.mountID = a_actor->GetFormID();
		g_ride.seatName = seat.name;
		g_ride.seatOffsetZ = seat.offsetZ;
		g_ride.dismount = seat.dismount;
		g_ride.maxSpeed = ResolveRideSpeed(a_actor, seat);
		g_ride.seated = true;
		const auto pos = SeatWorld(a_actor, g_ride);
		player->SetPosition(pos, true);
		player->data.angle.z = a_actor->GetAngleZ();
		g_ride.lastPlayer = pos;
		player->NotifyAnimationGraphImpl(RE::BSFixedString("SitStart"));
		ApplyRideFlags(player, a_actor);
		ApplyRideCamera();
		g_jumpHeld = true;
		if (Cfg().verbose) {
			REX::INFO(
				"[CreatureMount] mounted '{}' seat='{}' rank={} speed={:.0f}.",
				a_actor->GetDisplayFullName(),
				g_ride.seatName,
				seat.rank,
				g_ride.maxSpeed);
		}
		NotifyHud("Mounted.");
		return true;
	}

	bool MountNearest()
	{
		auto* player = Player();
		if (!player) {
			return false;
		}
		if (auto* facing = FindFacingMount(player)) {
			return MountActor(facing);
		}
		for (auto* actor : NearbyActors(player, Cfg().range)) {
			if (MountActor(actor)) {
				return true;
			}
		}
		return false;
	}

	void Dismount()
	{
		if (!IsMounted()) {
			return;
		}
		FinishDismount(Player(), LookupActor(g_ride.mountID), "manual", true);
	}

	bool SeatNode(RE::Actor* a_actor, RE::NiPoint3& a_out, std::string* a_name)
	{
		if (!a_actor) {
			return false;
		}
		const auto seat = BestSeat(a_actor, false);
		if (seat.rank <= 0 || seat.name.empty()) {
			return false;
		}
		auto* root = Root3D(a_actor);
		auto* node = root ? FindNamed(root, seat.name) : nullptr;
		if (!node) {
			return false;
		}
		a_out = node->world.translate;
		if (a_name) {
			*a_name = seat.name;
		}
		return true;
	}

	bool NodeWorld(RE::Actor* a_actor, std::string_view a_name, RE::NiPoint3& a_out)
	{
		auto* root = Root3D(a_actor);
		auto* node = root ? FindNamed(root, a_name) : nullptr;
		if (!node) {
			return false;
		}
		a_out = node->world.translate;
		return true;
	}
}
