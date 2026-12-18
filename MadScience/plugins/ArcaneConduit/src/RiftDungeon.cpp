#include "RiftDungeon.h"

#include "Anchorage.h"
#include "Essence.h"
#include "PlanetContext.h"
#include "VmBridge.h"

#include "Magitech/Masters.h"
#include "Util/FormLookup.h"
#include "Util/Ini.h"
#include "Util/Jobs.h"
#include "Util/RefrSidecar.h"
#include "SaveSidecar.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValueInfo.h"
#include "RE/B/BGSKeyword.h"
#include "RE/B/BGSListForm.h"
#include "RE/N/NiAVObject.h"
#include "RE/N/NiPoint.h"
#include "RE/N/NiTransform.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"
#include "RE/T/TESObjectCELL.h"
#include "RE/G/GameVM.h"
#include "RE/B/BSScriptUtil.h"

#include "REX/LOG.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <mutex>
#include <random>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <nlohmann/json.hpp>

#ifndef NOMINMAX
#	define NOMINMAX
#endif
#include <Windows.h>

namespace ARC::RiftDungeon
{
	namespace
	{
		namespace fs = std::filesystem;

		bool        g_enabled{ true };
		int         g_bloomEvery{ 5 };
		int         g_bossEvery{ 10 };
		float       g_diffPerFloor{ 0.12f };
		float       g_diffPerCorruption{ 1.0f };
		float       g_bossDifficulty{ 2.5f };
		float       g_diffCap{ 8.0f };
		float       g_damageShare{ 0.5f };
		float       g_lootPerFloor{ 0.04f };
		float       g_lootPerCorruption{ 0.35f };
		float       g_lootBossBonus{ 0.30f };
		float       g_lootSpread{ 0.18f };
		int         g_lootCountEvery{ 5 };
		int         g_bossLootBonus{ 2 };
		std::string g_seedRotation{ "run" };
		std::string g_healthAV{ "Health" };
		std::string g_damageAV{ "AttackDamageMult" };
		float       g_boardCost{ 15.0f };
		float       g_advanceCost{ 8.0f };
		float       g_corruptionPerFloor{ 0.08f };
		float       g_driftRate{ 0.85f };
		float       g_orbitRadius{ 980.0f };
		float       g_orbitZ{ 120.0f };
		float       g_orbitOffset{ 3.35f };
		float       g_phaseDriftSeconds{ 90.0f };
		bool        g_requireAnchorage{ true };
		bool        g_requireDSE{ true };
		std::string g_corePlugin{ "Venworks-Core.esm" };
		std::string g_dsePlugin{ "Venworks-DynamicScenesEngine.esm" };
		std::string g_spineEditorID{ "Arc_REFR_RiftSpine" };
		std::string g_anchorEditorID{ "Arc_REFR_RiftAnchor" };
		std::string g_spawnEditorID{ "Arc_REFR_RiftFloorSpawn" };
		std::string g_cellKeyword{ "KW_InfiniteRift" };
		std::string g_rewardListEditorID{ "Arc_FLST_RiftRewards" };
		std::string g_sourceListEditorID{ "Arc_FLST_AnchorageSource" };
		// DSE forms — EditorID refs only (DSE is a medium overlay; cannot master).
		std::string g_dseManagerEdid{ "DSE_Manager_CellOnLoad" };
		std::string g_dseSpaceKwEdid{ "DSE_EncounterType_Story_Space" };
		std::string g_dseCenterEdid{ "DSE_Marker_Center" };
		std::string g_dseBossEdid{ "DSE_Marker_SceneA_Bosses" };
		std::string g_dseMinionEdid{ "DSE_Marker_SceneA_Minions" };
		std::string g_dseChestEdid{ "DSE_Marker_SceneA_Chests" };

		constexpr std::string_view kThemes[] = {
			"Shardglass Drift",
			"Aether Bloom Pocket",
			"Veil Spine Hollow",
			"Corrupted Nursery",
			"Song-Quiet Vault",
			"Leviathan Ribs",
		};

		bool         g_runActive{ false };
		bool         g_boarded{ false };
		std::int32_t g_floor{ 0 };
		std::uint32_t g_seed{ 0 };
		float        g_corruption{ 0.0f };
		float        g_mapStability{ 1.0f };
		float        g_driftTimer{ 0.0f };
		bool         g_bloomClaimed{ false };
		std::uint32_t g_claims{ 0 };
		// Unscaled base AVs per pad actor, persisted so reloads never compound.
		std::unordered_map<std::uint32_t, float> g_baseHealth;
		std::unordered_map<std::uint32_t, float> g_baseDamage;
		Encounter    g_encounter{ Encounter::kNone };
		Feature      g_feature{ Feature::kNone };
		float        g_floorGravity{ 0.55f };
		std::string  g_theme{ "Rift Quiet" };

		// --- Veil Mire cave + level cells (ArcaneConduit_Rift.esm) -----------
		// RiftBind.json (build_rift_plugin.py) names everything by EditorID:
		// the companion small master cannot be a master of ArcaneConduit.esm,
		// so the cave, its entrance and the level cells are bound here. While
		// the bind is loaded ("cave mode") the Rift is entered from the Veil
		// Mire cave: no Anchorage, spine drift or DSE requirement.
		struct Level
		{
			std::string                  stem;
			std::string                  name;
			std::string                  theme;
			std::string                  cell;
			float                        gravity{ 1.0f };
			std::string                  spawnEdid;
			std::string                  gateEdid;
			std::string                  exitEdid;
			std::string                  beaconEdid;
			std::string                  bloomEdid;
			std::string                  portalEdid;   // ring at the gate: stepping in = gate
			std::vector<std::string>     tileEdids;    // piece pool (stage 1): 36 floor tiles,
			std::vector<std::string>     stairEdids;   // 4 stair pieces,
			std::vector<std::string>     lightEdids;   // 8 lights - re-placed per floor
			std::vector<std::string>     veinEdids;    // stage 2: 8 breakable ore veins
			std::vector<std::string>     padEdids;
			SFCF::RefrSidecar::BoundRefr spawn;
		};

		// Stage 4: hand-built rest stops (RiftBind.json "hubs"). After every
		// g_hubEvery-th floor the gate leads to a hub instead of the next
		// floor; the hub's own gate goes on. A hub is never re-laid, holds no
		// enemies and costs nothing to leave.
		struct Hub
		{
			std::string                  stem;
			std::string                  name;
			std::string                  cell;
			std::string                  arriveEdid;
			std::string                  gateEdid;
			std::string                  portalEdid;
			SFCF::RefrSidecar::BoundRefr arrive;
		};
		std::vector<Hub> g_hubs;
		std::int32_t     g_hub{ -1 };       // hub the run is stopped at, -1 = on a floor
		std::int32_t     g_hubEvery{ 5 };

		bool                                             g_caveMode{ false };
		std::string                                      g_caveCell;
		std::string                                      g_oldCaveCell;
		std::string                                      g_caveArriveEdid;
		std::string                                      g_entranceEdid;
		SFCF::RefrSidecar::BoundRefr                     g_caveArrive;
		std::vector<Level>                               g_levels;
		std::vector<std::pair<std::string, std::string>> g_relocate;   // ArcaneConduit.esm ref -> cave slot
		std::int32_t                                     g_level{ -1 };
		float                                            g_bindTick{ 0.0f };
		RE::TESObjectCELL*                               g_gravityCell{ nullptr };
		std::string                                      g_surfacePlanet;     // PNDT EditorID
		std::string                                      g_mouthEdid;         // ACTI placed beside the player there
		RE::NiPoint3                                     g_mouthOffset{ 6.0f, 0.0f, 0.0f };
		bool                                             g_mouthPlaced{ false };
		float                                            g_mouthWait{ 0.0f };
		std::string                                      g_cavePortalEdid;    // ring beside the cave entrance
		bool                                             g_ringArmed{ false }; // player has been outside the ring
		std::int32_t                                     g_spawnedFloor{ -1 }; // floor whose enemies are placed
		std::uint32_t                                    g_layoutSeed{ 0 };    // seed of the current floor's piece layout
		bool                                             g_layoutPending{ false }; // re-place after a game load
		std::uint32_t                                    g_veinMask{ 0 };      // bit i = vein i of this floor is mined
		std::size_t                                      g_veinCount{ 0 };     // veins this floor's layout uses
		float                                            g_veinSettle{ 0.0f }; // no mined-check until the pool settled
		float                                            g_veinTick{ 0.0f };
		float                                            g_hostileTick{ 0.0f };
		std::int32_t                                     g_hostilesAlive{ 0 };
		constexpr float                                  kLevelReach = 400.0f; // metres: whole level cell
		float                                            g_ringCooldown{ 0.0f };
		// The old ArcaneConduit.esm Veil Mire cell has no geometry (white void);
		// anyone who lands there (coc, an old marker) is sent on to the cave.
		RE::TESObjectCELL*                               g_redirCell{ nullptr };
		float                                            g_redirWait{ 0.0f };
		constexpr float                                  kRingRadius = 2.6f;   // metres, horizontal
		constexpr float                                  kRingHeight = 4.0f;

		SFCF::RefrSidecar::BoundRefr g_spine;
		SFCF::RefrSidecar::BoundRefr g_anchor;
		SFCF::RefrSidecar::BoundRefr g_spawn;
		SFCF::RefrSidecar::BoundRefr g_gate;
		SFCF::RefrSidecar::BoundRefr g_beacon;
		SFCF::RefrSidecar::BoundRefr g_bloom;
		SFCF::RefrSidecar::BoundRefr g_pads[5];
		SFCF::RefrSidecar::BoundRefr g_featMist;
		SFCF::RefrSidecar::BoundRefr g_featCrush;
		SFCF::RefrSidecar::BoundRefr g_featTeeth;
		RE::BGSKeyword*             g_riftKeyword{ nullptr };
		RE::BGSKeyword*             g_dseSpaceKeyword{ nullptr };
		RE::TESForm*                g_dseManager{ nullptr };
		RE::TESForm*                g_dseCenterMarker{ nullptr };
		RE::TESForm*                g_dseBossMarker{ nullptr };
		RE::TESForm*                g_dseMinionMarker{ nullptr };
		RE::TESForm*                g_dseChestMarker{ nullptr };
		RE::BGSListForm*            g_rewardList{ nullptr };
		RE::BGSListForm*            g_sourceList{ nullptr };
		std::mt19937                g_rng{ std::random_device{}() };

		// --- Dynamic encounters through Venworks Dynamic Scenes Engine --------
		// Optional (user 2026-12-12). On a DSE floor the DLL stages a DSE
		// CellOnLoad manager plus Scene A markers in the next level cell before
		// the player arrives (arc_riftbind.StageDseScene: PlaceAtMe + SetLinkedRef
		// with DSE's keywords, all by EditorID, no master link). DSE spawns the
		// scene when the cell loads; if nothing hostile shows up within
		// g_dseWaitSeconds the floor gets its own Rift pack instead. The floor
		// being left is cleared (scene refs and leftover actors) on the way out.
		bool             g_dseEncounters{ true };
		float            g_dseShare{ 0.5f };        // share of ordinary floors that are DSE floors
		float            g_dseWaitSeconds{ 10.0f };
		bool             g_dseReady{ false };       // DSE loaded and every form resolved
		RE::BGSKeyword*  g_dseKwCenter{ nullptr };
		RE::BGSKeyword*  g_dseKwMap{ nullptr };
		RE::BGSKeyword*  g_dseKwBoss{ nullptr };
		RE::BGSKeyword*  g_dseKwMinion{ nullptr };
		RE::BGSKeyword*  g_dseKwChest{ nullptr };
		RE::TESForm*     g_xmarker{ nullptr };
		bool             g_dseFloor{ false };        // this floor's encounter is a DSE scene
		bool             g_dseStagePending{ false }; // stage it on the next tick
		bool             g_dseLeavePending{ false }; // clear the floor being left on the next tick
		bool             g_dseStaged{ false };       // staged for g_floor
		float            g_dseWaitLeft{ 0.0f };      // seconds left to wait for DSE to spawn
		bool             g_dseWaiting{ false };      // on a DSE floor, nothing hostile seen yet

		[[nodiscard]] bool DepsOk()
		{
			if (g_caveMode || !g_requireDSE) {
				return true;
			}
			return Magitech::PluginLoaded(g_corePlugin) && Magitech::PluginLoaded(g_dsePlugin);
		}

		[[nodiscard]] fs::path StatePath()
		{
			if (const char* local = std::getenv("LOCALAPPDATA")) {
				return fs::path(local) / "ArcaneConduit" / "infinite_rift.json";
			}
			return fs::path("ArcaneConduit") / "infinite_rift.json";
		}

		// The run state lives in the shared per-save store (SFCF::SaveSidecar,
		// section "Rift"): every save carries its own copy, and loading a save
		// that has none resets the run. SaveState() only refreshes the snapshot
		// the store collects at the next save; the store may read it off the
		// main thread, hence the lock.
		std::mutex     g_stateLock;
		nlohmann::json g_stateSnapshot;

		void SaveState()
		{
			nlohmann::json doc;
			doc["v"] = 3;
			doc["claims"] = g_claims;
			{
				auto& bh = doc["baseHealth"];
				bh = nlohmann::json::object();
				for (const auto& [id, v] : g_baseHealth) {
					bh[std::format("{:08X}", id)] = v;
				}
				auto& bd = doc["baseDamage"];
				bd = nlohmann::json::object();
				for (const auto& [id, v] : g_baseDamage) {
					bd[std::format("{:08X}", id)] = v;
				}
			}
			doc["active"] = g_runActive;
			doc["boarded"] = g_boarded;
			doc["floor"] = g_floor;
			doc["seed"] = g_seed;
			doc["corruption"] = g_corruption;
			doc["mapStability"] = g_mapStability;
			doc["bloomClaimed"] = g_bloomClaimed;
			doc["encounter"] = static_cast<int>(g_encounter);
			doc["feature"] = static_cast<int>(g_feature);
			doc["gravity"] = g_floorGravity;
			doc["theme"] = g_theme;
			doc["level"] = g_level;
			doc["layoutSeed"] = g_layoutSeed;
			doc["veinMask"] = g_veinMask;
			doc["hub"] = g_hub;
			std::scoped_lock lock(g_stateLock);
			g_stateSnapshot = std::move(doc);
		}

		void ApplyState(const nlohmann::json& doc)
		{
			// A loaded floor keeps whatever the save holds; nothing DSE is pending.
			g_dseFloor = g_dseStaged = g_dseWaiting = g_dseStagePending = g_dseLeavePending = false;
			g_dseWaitLeft = 0.0f;
			try {
				g_runActive = doc.value("active", false);
				g_boarded = doc.value("boarded", false);
				g_floor = doc.value("floor", 0);
				g_seed = doc.value("seed", 0u);
				g_corruption = doc.value("corruption", 0.0f);
				g_mapStability = doc.value("mapStability", 1.0f);
				g_bloomClaimed = doc.value("bloomClaimed", false);
				g_encounter = static_cast<Encounter>(doc.value("encounter", 0));
				g_feature = static_cast<Feature>(doc.value("feature", 0));
				g_floorGravity = doc.value("gravity", 0.55f);
				g_theme = doc.value("theme", std::string{ "Rift Quiet" });
				g_claims = doc.value("claims", 0u);
				g_level = doc.value("level", -1);
				g_layoutSeed = doc.value("layoutSeed", 0u);
				g_veinMask = doc.value("veinMask", 0u);
				g_hub = doc.value("hub", -1);
				if (g_hub >= static_cast<std::int32_t>(g_hubs.size())) {
					g_hub = -1;
				}
				g_layoutPending = true;
				auto readMap = [&](const char* a_key, std::unordered_map<std::uint32_t, float>& a_out) {
					a_out.clear();
					if (!doc.contains(a_key) || !doc[a_key].is_object()) {
						return;
					}
					for (const auto& [key, val] : doc[a_key].items()) {
						if (val.is_number()) {
							a_out[static_cast<std::uint32_t>(std::stoul(key, nullptr, 16))] = val.get<float>();
						}
					}
				};
				readMap("baseHealth", g_baseHealth);
				readMap("baseDamage", g_baseDamage);
			} catch (const nlohmann::json::exception& e) {
				REX::WARN("[RiftDungeon] state parse failed: {}", e.what());
			}
			g_spawnedFloor = -1;
			g_hostilesAlive = 0;
			g_gravityCell = nullptr;
		}

		// The loaded save knows nothing of the Rift: no run, nothing mined.
		void ResetState()
		{
			g_dseFloor = g_dseStaged = g_dseWaiting = g_dseStagePending = g_dseLeavePending = false;
			g_dseWaitLeft = 0.0f;
			g_runActive = false;
			g_boarded = false;
			g_floor = 0;
			g_seed = 0;
			g_corruption = 0.0f;
			g_mapStability = 1.0f;
			g_bloomClaimed = false;
			g_encounter = static_cast<Encounter>(0);
			g_feature = static_cast<Feature>(0);
			g_floorGravity = 0.55f;
			g_theme = "Rift Quiet";
			g_claims = 0;
			g_level = -1;
			g_layoutSeed = 0;
			g_veinMask = 0;
			g_hub = -1;
			g_layoutPending = false;
			g_baseHealth.clear();
			g_baseDamage.clear();
			g_spawnedFloor = -1;
			g_hostilesAlive = 0;
			g_gravityCell = nullptr;
		}

		// Runs on the main thread after every game load (can repeat for one
		// load). a_data = this save's "Rift" section, nullptr when it has none.
		void OnSaveLoaded(const nlohmann::json* a_data)
		{
			if (a_data && a_data->is_object()) {
				ApplyState(*a_data);
				REX::INFO("[RiftDungeon] state from this save: active {} floor {} level {} seed {:08X} veins {:02X}",
					g_runActive, g_floor, g_level, g_layoutSeed, g_veinMask);
			} else {
				ResetState();
				// One-time carry-over of the old global file (before 2026-12-11
				// the state was not per save): the first save loaded gets it.
				std::error_code ec;
				const auto      legacy = StatePath();
				if (fs::exists(legacy, ec)) {
					try {
						std::ifstream  in(legacy);
						nlohmann::json doc;
						in >> doc;
						in.close();
						ApplyState(doc);
						REX::INFO("[RiftDungeon] old global state taken over by this save (floor {}).", g_floor);
					} catch (const std::exception& e) {
						REX::WARN("[RiftDungeon] old global state unreadable: {}", e.what());
					}
					auto done = legacy;
					done.replace_extension(".migrated.json");
					fs::remove(done, ec);
					fs::rename(legacy, done, ec);
				} else {
					REX::INFO("[RiftDungeon] this save has no Rift state: run reset.");
				}
			}
			SaveState();
		}

		[[nodiscard]] std::uint32_t MixSeed(std::uint32_t a_seed, std::int32_t a_floor, std::uint32_t a_salt)
		{
			std::uint32_t x = a_seed ^ (static_cast<std::uint32_t>(a_floor) * 0x9E3779B9u) ^ a_salt;
			x ^= x >> 16;
			x *= 0x7FEB352Du;
			x ^= x >> 15;
			x *= 0x846CA68Bu;
			x ^= x >> 16;
			return x;
		}

		void MoveRef(RE::TESObjectREFR* a_ref, const RE::NiPoint3& a_pos)
		{
			if (!a_ref) {
				return;
			}
			const auto cur = a_ref->GetPosition();
			if ((cur - a_pos).Length() < 2.0f) {
				return;
			}
			a_ref->data.location = a_pos;
			RE::NiAVObject* root = nullptr;
			{
				const auto  lock = a_ref->loadedData.LockRead();
				const auto* data = *lock;
				root = data ? data->data3D.get() : nullptr;
			}
			if (!root) {
				return;
			}
			if (auto* parent = root->parent) {
				RE::NiTransform world = root->world;
				world.translate = a_pos;
				root->local = parent->world.Inverse() * world;
			} else {
				root->local.translate = a_pos;
			}
			root->world.translate = a_pos;
			a_ref->Set3DUpdateFlag(1u);
		}

		[[nodiscard]] const char* FeatureName(Feature a_feat) noexcept
		{
			switch (a_feat) {
			case Feature::kLowGravMist:
				return "Low-Grav Mist";
			case Feature::kCrushRift:
				return "Crush Rift";
			case Feature::kSongQuiet:
				return "Song-Quiet";
			case Feature::kTeethPull:
				return "Rift Teeth";
			default:
				return "Stable";
			}
		}

		void PickFeatureFromTheme(std::mt19937& a_rng)
		{
			if (g_encounter == Encounter::kBloomFloor) {
				g_feature = Feature::kLowGravMist;
				g_floorGravity = 0.28f;
				return;
			}
			if (g_theme == "Song-Quiet Vault") {
				g_feature = Feature::kSongQuiet;
				g_floorGravity = 0.55f;
				return;
			}
			if (g_theme == "Shardglass Drift" || g_theme == "Leviathan Ribs") {
				g_feature = Feature::kCrushRift;
				g_floorGravity = 1.35f;
				return;
			}
			if (g_theme == "Veil Spine Hollow") {
				g_feature = Feature::kTeethPull;
				g_floorGravity = 0.38f;
				return;
			}
			// Aether Bloom / Corrupted Nursery / fallback — roll mist vs teeth.
			std::uniform_int_distribution<int> roll(0, 1);
			if (roll(a_rng) == 0) {
				g_feature = Feature::kLowGravMist;
				g_floorGravity = 0.22f;
			} else {
				g_feature = Feature::kTeethPull;
				g_floorGravity = 0.42f;
			}
		}

		[[nodiscard]] std::uint32_t MixSeed(std::uint32_t a_seed, std::int32_t a_floor, std::uint32_t a_salt);
		void MoveRef(RE::TESObjectREFR* a_ref, const RE::NiPoint3& a_pos);

		void ApplyKitLayout();   // defined below, after the bind helpers

		void ApplyFloorLayout()
		{
			if (g_caveMode) {
				// Level cells are authored in metres (rift_level_build.py): gate,
				// beacon and cache stand where the level's walk test put them, so
				// nothing is jittered. Gravity is applied once the player is in
				// the level cell (Update), not here: the caller MoveTo's after.
				g_gravityCell = nullptr;
				ApplyKitLayout();
				return;
			}
			const auto mixed = MixSeed(g_seed, g_floor, 0xF1007u);
			std::mt19937 local{ mixed };
			std::uniform_real_distribution<float> jitter(-90.0f, 90.0f);
			std::uniform_real_distribution<float> depth(-20.0f, 40.0f);

			// Soft reshape: gate / beacon / bloom walk the corridor each floor.
			if (g_floor > 0) {
				MoveRef(g_gate.Get(), { 380.0f + jitter(local), jitter(local) * 0.35f, 24.0f });
				MoveRef(g_beacon.Get(), { -120.0f + jitter(local) * 0.4f, 100.0f + jitter(local) * 0.3f, 24.0f });
				MoveRef(g_bloom.Get(), { 250.0f + jitter(local) * 0.5f, 150.0f + jitter(local) * 0.4f, 24.0f });
			} else {
				MoveRef(g_gate.Get(), { 420.0f, 0.0f, 24.0f });
				MoveRef(g_beacon.Get(), { -160.0f, 120.0f, 24.0f });
				MoveRef(g_bloom.Get(), { 280.0f, 180.0f, 24.0f });
			}

			// Encounter pads scatter so matching fauna do not sit in the same pocket.
			const RE::NiPoint3 basePads[] = {
				{ 220.0f, -80.0f, 0.0f },
				{ 260.0f, 60.0f, 0.0f },
				{ 320.0f, -40.0f, 0.0f },
				{ 360.0f, 100.0f, 0.0f },
				{ 480.0f, 40.0f, 0.0f },
			};
			for (std::size_t i = 0; i < std::size(g_pads); ++i) {
				const float ox = (g_floor > 0) ? jitter(local) * 0.55f : 0.0f;
				const float oy = (g_floor > 0) ? jitter(local) * 0.55f : 0.0f;
				MoveRef(g_pads[i].Get(), { basePads[i].x + ox, basePads[i].y + oy, basePads[i].z + depth(local) * 0.05f });
			}

			// Feature HAZD pads hug the active feature zone.
			MoveRef(g_featMist.Get(), { 200.0f + jitter(local) * 0.2f, 20.0f, 8.0f });
			MoveRef(g_featCrush.Get(), { 400.0f + jitter(local) * 0.15f, -10.0f, 8.0f });
			MoveRef(g_featTeeth.Get(), { 300.0f + jitter(local) * 0.25f, 80.0f, 8.0f });

			if (auto* player = Essence::PlayerActor()) {
				if (auto* cell = player->parentCell) {
					(void)VmBridge::SetCellGravity(cell, g_floorGravity);
				}
			}
		}

		[[nodiscard]] bool IsBloomFloorIndex(std::int32_t a_floor)
		{
			if (a_floor <= 0 || g_bloomEvery < 1) {
				return false;
			}
			return (a_floor % g_bloomEvery) == 0;
		}

		[[nodiscard]] bool IsBossFloorIndex(std::int32_t a_floor)
		{
			if (a_floor <= 0 || g_bossEvery < 1) {
				return false;
			}
			return (a_floor % g_bossEvery) == 0;
		}

		// 0 at floor 1 / no corruption, 1 at floor ~21 or full corruption.
		[[nodiscard]] float Depth()
		{
			const float f = static_cast<float>(std::max(0, g_floor - 1)) / 20.0f;
			return std::clamp(f + g_corruption * 0.5f, 0.0f, 1.0f);
		}

		// Shallow floors favour wisps; deep / corrupted floors favour
		// riftlings and the leviathan.
		[[nodiscard]] Encounter RollEncounter(std::mt19937& a_rng)
		{
			const float t = Depth();
			std::discrete_distribution<int> pick({
				4.0 * (1.0 - t) + 0.5,  // wisp swarm
				3.0,                    // shardback pack
				1.0 + 3.0 * t,          // riftling ambush
				0.3 + 2.5 * t,          // corrupted leviathan
			});
			return static_cast<Encounter>(pick(a_rng) + 1);
		}

		[[nodiscard]] std::uint32_t RotationSeed()
		{
			using namespace std::chrono;
			const auto days = duration_cast<duration<std::int64_t, std::ratio<86400>>>(
				system_clock::now().time_since_epoch()).count();
			if (g_seedRotation == "daily") {
				return MixSeed(0xDA11u, static_cast<std::int32_t>(days), 0x5EEDu) | 1u;
			}
			if (g_seedRotation == "weekly") {
				return MixSeed(0x3EEC1u, static_cast<std::int32_t>(days / 7), 0x5EEDu) | 1u;
			}
			std::uint32_t s = g_rng();
			return s == 0 ? 1u : s;
		}

		// Scales one pad actor from its stored unscaled base. The first time
		// an actor is seen its current base is recorded as the unscaled value.
		void ScaleActor(RE::Actor* a_actor, float a_difficulty)
		{
			if (!a_actor) {
				return;
			}
			const auto id = a_actor->GetFormID();
			if (auto* hp = SFCF::Forms::ByEditorID<RE::ActorValueInfo>(g_healthAV)) {
				auto [it, fresh] = g_baseHealth.try_emplace(id, a_actor->GetBaseActorValue(*hp));
				if (it->second > 0.0f) {
					a_actor->SetBaseActorValue(*hp, it->second * a_difficulty);
					if (!a_actor->IsDead()) {
						a_actor->RestoreActorValue(*hp, it->second * a_difficulty);
					}
				}
			}
			if (g_damageAV.empty() || g_damageShare <= 0.0f) {
				return;
			}
			if (auto* dmg = SFCF::Forms::ByEditorID<RE::ActorValueInfo>(g_damageAV)) {
				auto [it, fresh] = g_baseDamage.try_emplace(id, a_actor->GetBaseActorValue(*dmg));
				const float base = it->second > 0.0f ? it->second : 1.0f;
				a_actor->SetBaseActorValue(*dmg, base * (1.0f + (a_difficulty - 1.0f) * g_damageShare));
			}
		}

		void ScalePads()
		{
			const float d = Difficulty();
			for (auto& pad : g_pads) {
				if (auto* ref = pad.Get()) {
					ScaleActor(ref->As<RE::Actor>(), d);
				}
			}
		}

		void RollFloor(std::uint32_t a_salt)
		{
			const auto mixed = MixSeed(g_seed, g_floor, a_salt);
			std::mt19937 local{ mixed };

			if (IsBossFloorIndex(g_floor)) {
				g_encounter = Encounter::kBoss;
				g_theme = "Leviathan Ribs";
				g_bloomClaimed = false;
			} else if (IsBloomFloorIndex(g_floor)) {
				g_encounter = Encounter::kBloomFloor;
				g_theme = "Bloom Floor";
				g_bloomClaimed = false;
			} else {
				g_encounter = RollEncounter(local);
				std::uniform_int_distribution<std::size_t> theme(0, std::size(kThemes) - 1);
				g_theme = std::string{ kThemes[theme(local)] };
			}
			if (g_caveMode && !g_levels.empty()) {
				// One level cell per floor, never the same one twice in a row.
				const auto n = static_cast<std::int32_t>(g_levels.size());
				std::uniform_int_distribution<std::int32_t> pick(0, n - 1);
				auto next = pick(local);
				if (n > 1 && next == g_level) {
					next = (next + 1 + pick(local) % (n - 1)) % n;
				}
				g_level = next;
				const auto& lv = g_levels[static_cast<std::size_t>(g_level)];
				if (g_encounter != Encounter::kBoss && g_encounter != Encounter::kBloomFloor) {
					g_theme = lv.name;
				}
			}
			if (g_caveMode) {
				g_layoutSeed = mixed ^ 0x51EC7A11u;
				g_veinMask = 0;        // a new floor has all its veins
				g_spawnedFloor = -1;   // a regenerated floor gets a fresh pack
				// DSE floor: an ordinary floor, picked by its own salt so the
				// encounter roll above is unchanged.
				const bool ordinary = g_encounter != Encounter::kBoss && g_encounter != Encounter::kBloomFloor &&
				                      g_encounter != Encounter::kNone;
				g_dseFloor = g_dseEncounters && g_dseReady && ordinary && g_level >= 0 &&
				             (MixSeed(g_seed, g_floor, a_salt ^ 0xD5E5u) % 1000u) < static_cast<std::uint32_t>(g_dseShare * 1000.0f);
				g_dseStaged = false;
			}
			PickFeatureFromTheme(local);
			if (g_caveMode && g_level >= 0 && g_level < static_cast<std::int32_t>(g_levels.size())) {
				// The level's own gravity, nudged by the floor feature.
				g_floorGravity = std::clamp(g_levels[static_cast<std::size_t>(g_level)].gravity * (0.5f + g_floorGravity), 0.2f, 1.6f);
			}
			ScalePads();

			// Phase Drift: maps rot unless a Song Beacon held stability.
			if (g_mapStability < 0.55f) {
				g_mapStability = std::clamp(g_mapStability + 0.15f, 0.0f, 1.0f);
			} else {
				g_mapStability = std::clamp(g_mapStability - 0.20f, 0.05f, 1.0f);
			}
			ApplyFloorLayout();
			SaveState();
		}

		[[nodiscard]] RE::NiPoint3 SpinePos()
		{
			// Orbit relative to Anchorage warp origin (0,0,512-ish space).
			RE::NiPoint3 origin{ 0.0f, 0.0f, 512.0f };
			if (auto* warp = Anchorage::WarpMarker()) {
				origin = warp->GetPosition();
			}
			const float days = [&]() {
				// Reuse Anchorage phase clock via HUD seconds as a soft driver;
				// fall back to corruption timer salt so motion never freezes.
				return static_cast<float>(g_floor) * 0.05f + g_driftTimer * 0.01f + static_cast<float>(g_seed % 97) * 0.02f;
			}();
			const float ang = days * g_driftRate + g_orbitOffset;
			return {
				origin.x + g_orbitRadius * std::cos(ang),
				origin.y + g_orbitRadius * std::sin(ang),
				origin.z + g_orbitZ + 40.0f * std::sin(ang * 0.5f)
			};
		}

		void DriftSpine()
		{
			if (g_caveMode || !Anchorage::PlayerInSystem()) {
				return;
			}
			MoveRef(g_spine.Get(), SpinePos());
		}

		[[nodiscard]] bool SpendGate(float a_cost)
		{
			if (a_cost <= 0.0f) {
				return true;
			}
			return Essence::Spend(Essence::PlayerActor(), a_cost);
		}

		[[nodiscard]] const char* EncounterName(Encounter a_enc) noexcept
		{
			switch (a_enc) {
			case Encounter::kWispSwarm:
				return "Wisp Swarm";
			case Encounter::kShardbackPack:
				return "Shardback Pack";
			case Encounter::kRiftlingAmbush:
				return "Riftling Ambush";
			case Encounter::kCorruptedLeviathan:
				return "Corrupted Leviathan";
			case Encounter::kBloomFloor:
				return "Bloom Floor";
			case Encounter::kBoss:
				return "Leviathan Warden";
			default:
				return "Quiet";
			}
		}

		void Notify()
		{
			const auto line = DescribeHud();
			if (!line.empty()) {
				(void)VmBridge::NotifyHud(line.c_str());
			}
		}

		// ---- cave mode ------------------------------------------------------

		[[nodiscard]] fs::path BindPath()
		{
			wchar_t    path[MAX_PATH]{};
			const auto n = ::GetModuleFileNameW(nullptr, path, MAX_PATH);
			if (n == 0 || n >= MAX_PATH) {
				return {};
			}
			return fs::path(std::wstring(path, n)).parent_path() / "Data" / "SFSE" / "Plugins" / "ArcaneConduit" / "RiftBind.json";
		}

		// EditorIDs compared with underscores ignored (the CK saved
		// ArcaneConduit.esm's cells as ArcCELL..., the generator wrote Arc_CELL_...).
		[[nodiscard]] bool SameEdid(std::string_view a_a, std::string_view a_b)
		{
			std::size_t i = 0, j = 0;
			while (true) {
				while (i < a_a.size() && a_a[i] == '_') {
					++i;
				}
				while (j < a_b.size() && a_b[j] == '_') {
					++j;
				}
				if (i == a_a.size() || j == a_b.size()) {
					return i == a_a.size() && j == a_b.size();
				}
				if (std::tolower(static_cast<unsigned char>(a_a[i])) != std::tolower(static_cast<unsigned char>(a_b[j]))) {
					return false;
				}
				++i;
				++j;
			}
		}

		[[nodiscard]] const char* CellEdid(const RE::TESObjectREFR* a_ref)
		{
			if (!a_ref || !a_ref->parentCell) {
				return nullptr;
			}
			return a_ref->parentCell->GetFormEditorID();
		}

		[[nodiscard]] bool RefInCell(const RE::TESObjectREFR* a_ref, std::string_view a_cell)
		{
			const char* edid = CellEdid(a_ref);
			return edid && !a_cell.empty() && SameEdid(edid, a_cell);
		}

		void LoadBind()
		{
			g_caveMode = false;
			g_levels.clear();
			g_hubs.clear();
			g_relocate.clear();
			const auto    file = BindPath();
			std::ifstream in(file);
			if (!in) {
				REX::INFO("[RiftDungeon] no RiftBind.json: the Rift stays the Anchorage spine encounter.");
				return;
			}
			try {
				nlohmann::json doc;
				in >> doc;
				const auto cave = doc.value("cave", nlohmann::json::object());
				g_caveCell = cave.value("cell", std::string{});
				g_oldCaveCell = cave.value("old_cell", std::string{ "ArcCELLVeilMire" });
				g_caveArriveEdid = cave.value("arrive", std::string{});
				g_entranceEdid = cave.value("entrance", std::string{});
				g_cavePortalEdid = cave.value("portal", std::string{ "Arc_REFR_RiftEntrancePortal" });
				const auto surface = doc.value("surface", nlohmann::json::object());
				g_surfacePlanet = surface.value("planet", std::string{});
				g_mouthEdid = surface.value("mouth", std::string{});
				if (const auto off = surface.value("offset", nlohmann::json::array()); off.is_array() && off.size() == 3) {
					g_mouthOffset = { off[0].get<float>(), off[1].get<float>(), off[2].get<float>() };
				}
				for (const auto& [src, dst] : doc.value("relocate", nlohmann::json::object()).items()) {
					if (dst.is_string()) {
						g_relocate.emplace_back(src, dst.get<std::string>());
					}
				}
				for (const auto& lv : doc.value("levels", nlohmann::json::array())) {
					Level l;
					l.stem = lv.value("stem", std::string{});
					l.name = lv.value("name", l.stem);
					l.theme = lv.value("theme", std::string{});
					l.cell = lv.value("cell", std::string{});
					l.gravity = lv.value("gravity", 1.0f);
					l.spawnEdid = lv.value("spawn", std::string{});
					l.gateEdid = lv.value("gate", std::string{});
					l.exitEdid = lv.value("exit", std::string{});
					l.beaconEdid = lv.value("beacon", std::string{});
					l.bloomEdid = lv.value("bloom", std::string{});
					l.portalEdid = lv.value("portal", "Arc_REFR_RiftGatePortal_" + l.stem);
					for (const auto& [key, list] : { std::pair{ "tiles", &l.tileEdids }, std::pair{ "stairs", &l.stairEdids },
							 std::pair{ "lights", &l.lightEdids }, std::pair{ "veins", &l.veinEdids } }) {
						for (const auto& e : lv.value(key, nlohmann::json::array())) {
							if (e.is_string()) {
								list->push_back(e.get<std::string>());
							}
						}
					}
					for (const auto& p : lv.value("pads", nlohmann::json::array())) {
						if (p.is_string()) {
							l.padEdids.push_back(p.get<std::string>());
						}
					}
					if (!l.spawnEdid.empty()) {
						g_levels.push_back(std::move(l));
					}
				}
				for (const auto& hb : doc.value("hubs", nlohmann::json::array())) {
					Hub h;
					h.stem = hb.value("stem", std::string{});
					h.name = hb.value("name", h.stem);
					h.cell = hb.value("cell", std::string{});
					h.arriveEdid = hb.value("arrive", std::string{});
					h.gateEdid = hb.value("gate", std::string{});
					h.portalEdid = hb.value("portal", std::string{});
					if (!h.arriveEdid.empty() && !h.cell.empty()) {
						g_hubs.push_back(std::move(h));
					}
				}
				g_hubEvery = doc.value("hub_every", g_hubEvery);
				g_caveMode = !g_entranceEdid.empty() && !g_caveArriveEdid.empty() && !g_levels.empty();
				REX::INFO("[RiftDungeon] RiftBind.json: cave mode {} ({} level(s), {} hub(s) every {} floor(s), {} relocation(s), plugin {})",
					g_caveMode, g_levels.size(), g_hubs.size(), g_hubEvery, g_relocate.size(), doc.value("plugin", std::string{ "?" }));
			} catch (const nlohmann::json::exception& e) {
				REX::WARN("[RiftDungeon] RiftBind.json parse failed: {}", e.what());
			}
		}

		[[nodiscard]] Level* CurrentLevel()
		{
			if (g_level < 0 || g_level >= static_cast<std::int32_t>(g_levels.size())) {
				return nullptr;
			}
			return &g_levels[static_cast<std::size_t>(g_level)];
		}

		[[nodiscard]] Hub* CurrentHub()
		{
			if (g_hub < 0 || g_hub >= static_cast<std::int32_t>(g_hubs.size())) {
				return nullptr;
			}
			return &g_hubs[static_cast<std::size_t>(g_hub)];
		}

		[[nodiscard]] bool PlayerInLevelCell()
		{
			const auto* player = Essence::PlayerActor();
			for (const auto& lv : g_levels) {
				if (RefInCell(player, lv.cell)) {
					return true;
				}
			}
			return false;
		}



		// ---- stage 1: levels generated out of map pieces ---------------------
		// Each level cell owns a fixed pool of persistent refs (RiftBind.json:
		// tiles / stairs / lights). A floor's layout is drawn from g_layoutSeed:
		// arrival room (tiles 0-8, never moved) -> bridge or stair flight ->
		// room B -> ... -> room C -> ... -> gate platform. No ids are created;
		// the same refs are re-placed. tools/rift_layout.py mirrors this
		// generator (same hash) to draw layouts offline: keep the two in step.
		struct KitSpot
		{
			const std::string* edid;
			RE::NiPoint3       pos;
		};

		struct KitRng
		{
			std::uint32_t seed;
			std::uint32_t n{ 0 };
			[[nodiscard]] std::uint32_t Next(std::uint32_t a_mod)
			{
				std::uint32_t x = seed ^ (++n * 0x9E3779B9u);
				x ^= x >> 16;
				x *= 0x7FEB352Du;
				x ^= x >> 15;
				x *= 0x846CA68Bu;
				x ^= x >> 16;
				return a_mod ? x % a_mod : x;
			}
		};

		constexpr float kTile = 4.0f;
		constexpr float kFlightRun = 6.0f;     // BKit_Stairs4x4_01: 6 m long,
		constexpr float kFlightRise = 5.12f;   // rises 5.12 m along +x, 2 m wide
		constexpr std::size_t kFixedTiles = 9; // 3x3 arrival room around the origin

		[[nodiscard]] std::vector<KitSpot> BuildKitLayout(
			const Level& a_lv, std::uint32_t a_seed, RE::NiPoint3& a_gate, int& a_flights, std::size_t& a_veins)
		{
			std::vector<RE::NiPoint3> bridgeHead;    // first tile of each bridge
			std::vector<RE::NiPoint3> roomTiles;     // tiles of rooms B and C
			std::vector<KitSpot> out;
			KitRng               rng{ a_seed };
			const std::size_t    total = a_lv.tileEdids.size();
			std::size_t          used = std::min(kFixedTiles, total);
			std::size_t          stairs = 0;
			float                x = 6.0f, cy = 0.0f, z = 0.0f;
			RE::NiPoint3         centre[4] = { { 0.0f, 0.0f, 0.0f }, {}, {}, {} };
			RE::NiPoint3         joint[3] = {};
			a_flights = 0;

			auto tile = [&](float a_x, float a_y, float a_z) {
				if (used < total) {
					out.push_back({ &a_lv.tileEdids[used++], { a_x, a_y, a_z } });
				}
			};
			for (int r = 0; r < 3; ++r) {
				const std::size_t futureMin = static_cast<std::size_t>(3 - r) * 6;   // rooms still to come, 2x3 each
				const std::size_t spare = total > used + futureMin ? total - used - futureMin : 0;
				const bool        canStairs = stairs + 2 <= a_lv.stairEdids.size();
				bool              wantStairs = canStairs && (rng.Next(100) < 55 || (r == 2 && a_flights == 0) || spare == 0);
				joint[r] = { x + 2.0f, cy, z + 3.0f };
				if (wantStairs) {
					out.push_back({ &a_lv.stairEdids[stairs++], { x, cy - 2.0f, z } });
					out.push_back({ &a_lv.stairEdids[stairs++], { x, cy, z } });
					x += kFlightRun;
					z += kFlightRise;
					++a_flights;
				} else {
					const std::size_t len = std::min<std::size_t>(1 + rng.Next(2), std::max<std::size_t>(spare, 1));
					for (std::size_t k = 0; k < len; ++k) {
						tile(x + 2.0f + kTile * static_cast<float>(k), cy, z);
					}
					bridgeHead.push_back({ x + 2.0f, cy, z });
					x += kTile * static_cast<float>(len);
				}
				const std::size_t left = total > used ? total - used : 0;
				const std::size_t later = static_cast<std::size_t>(2 - r) * 6;
				std::size_t       w = 2;
				if (r < 2 && rng.Next(2) == 1 && left >= later + 9) {
					w = 3;
				}
				const float rcy = cy + (static_cast<float>(rng.Next(3)) - 1.0f) * kTile;
				for (std::size_t i = 0; i < w; ++i) {
					for (int j = -1; j <= 1; ++j) {
						tile(x + 2.0f + kTile * static_cast<float>(i), rcy + kTile * static_cast<float>(j), z);
						// Side rows only: not the centre row (the way out) nor the row the way in arrives on.
						if (r < 2 && j != 0 && std::fabs(rcy + kTile * static_cast<float>(j) - cy) > 0.1f) {
							roomTiles.push_back({ x + 2.0f + kTile * static_cast<float>(i), rcy + kTile * static_cast<float>(j), z });
						}
					}
				}
				centre[r + 1] = { x + 2.0f * static_cast<float>(w), rcy, z };
				x += kTile * static_cast<float>(w);
				cy = rcy;
			}
			// Spare pieces: tiles tucked under the arrival room, stairs far below.
			for (std::size_t k = 0; used < total; ++k) {
				tile(0.0f, 0.0f, -0.6f - 0.1f * static_cast<float>(k));
			}
			while (stairs < a_lv.stairEdids.size()) {
				out.push_back({ &a_lv.stairEdids[stairs++], { 0.0f, -1.0f, -400.0f } });
			}

			const auto& b = centre[1];
			const auto& c = centre[2];
			const auto& g = centre[3];
			a_gate = g;
			out.push_back({ &a_lv.portalEdid, { g.x + 1.5f, g.y, g.z + 0.2f } });
			out.push_back({ &a_lv.gateEdid, { g.x - 1.5f, g.y + 3.5f, g.z } });
			out.push_back({ &a_lv.bloomEdid, { c.x, c.y + 3.0f, c.z } });
			const RE::NiPoint3 pads[] = {
				{ b.x - 2.0f, b.y - 3.0f, b.z }, { b.x + 2.0f, b.y + 3.0f, b.z }, { c.x - 2.0f, c.y - 3.0f, c.z },
				{ c.x + 2.0f, c.y + 2.0f, c.z }, { g.x - 3.0f, g.y - 3.0f, g.z }
			};
			for (std::size_t i = 0; i < a_lv.padEdids.size() && i < std::size(pads); ++i) {
				out.push_back({ &a_lv.padEdids[i], pads[i] });
			}
			const RE::NiPoint3 lights[] = {
				{ 0.0f, 0.0f, 7.0f }, { b.x, b.y, b.z + 7.0f }, { c.x, c.y, c.z + 7.0f }, { g.x, g.y, g.z + 7.0f },
				joint[0], joint[1], joint[2], { b.x, b.y + 4.0f, b.z + 3.0f }
			};
			for (std::size_t i = 0; i < a_lv.lightEdids.size() && i < std::size(lights); ++i) {
				out.push_back({ &a_lv.lightEdids[i], lights[i] });
			}

			// Stage 2, ore veins (a 4 m rock chunk on one tile). A vein on a
			// bridge is a wall to break through; veins in rooms B and C are
			// side deposits: one per tile column at most, never on a tile
			// that holds a pad or the cache, so a room is never sealed.
			std::vector<RE::NiPoint3> veins;
			for (const auto& head : bridgeHead) {
				if (rng.Next(100) < 60) {
					veins.push_back(head);
				}
			}
			auto taken = [&](const RE::NiPoint3& a_p) {
				auto closeTo = [&](const RE::NiPoint3& a_q) {
					return std::fabs(a_p.x - a_q.x) < 2.6f && std::fabs(a_p.y - a_q.y) < 2.6f && std::fabs(a_p.z - a_q.z) < 1.0f;
				};
				for (const auto& q : pads) {
					if (closeTo(q)) {
						return true;
					}
				}
				if (closeTo({ c.x, c.y + 3.0f, c.z })) {
					return true;
				}
				for (const auto& v : veins) {
					if (std::fabs(v.x - a_p.x) < 0.1f && std::fabs(v.z - a_p.z) < 1.0f) {
						return true;   // column already has one
					}
				}
				return false;
			};
			const std::size_t extra = 2 + rng.Next(3);
			for (std::size_t tries = 0, added = 0; tries < 12 && added < extra && !roomTiles.empty(); ++tries) {
				const auto& cand = roomTiles[rng.Next(static_cast<std::uint32_t>(roomTiles.size()))];
				if (!taken(cand)) {
					veins.push_back(cand);
					++added;
				}
			}
			a_veins = std::min(veins.size(), a_lv.veinEdids.size());
			for (std::size_t i = 0; i < a_lv.veinEdids.size(); ++i) {
				out.push_back({ &a_lv.veinEdids[i],
					i < a_veins ? veins[i] : RE::NiPoint3{ 4.0f * static_cast<float>(i), 0.0f, -400.0f } });
			}
			return out;
		}

		bool DispatchPlace(RE::TESObjectREFR* a_ref, const RE::NiPoint3& a_pos)
		{
			const auto game = RE::GameVM::GetSingleton();
			auto*      vm = game ? game->GetVM() : nullptr;
			if (!vm || !a_ref) {
				return false;
			}
			const RE::BSFixedString script{ "arc_riftbind" };
			const RE::BSFixedString fn{ "Place" };
			return vm->DispatchStaticCall(
				script, fn,
				[&](RE::BSScrapArray<RE::BSScript::Variable>& a_out) {
					a_out.clear();
					RE::BSScript::Variable r, x, y, z;
					RE::BSScript::PackVariable(r, a_ref);
					RE::BSScript::PackVariable(x, a_pos.x);
					RE::BSScript::PackVariable(y, a_pos.y);
					RE::BSScript::PackVariable(z, a_pos.z);
					a_out.push_back(r);
					a_out.push_back(x);
					a_out.push_back(y);
					a_out.push_back(z);
					return true;
				},
				nullptr, 0);
		}

		bool DispatchSetOn(RE::TESObjectREFR* a_ref, bool a_on)
		{
			const auto game = RE::GameVM::GetSingleton();
			auto*      vm = game ? game->GetVM() : nullptr;
			if (!vm || !a_ref) {
				return false;
			}
			const RE::BSFixedString script{ "arc_riftbind" };
			const RE::BSFixedString fn{ "SetOn" };
			return vm->DispatchStaticCall(
				script, fn,
				[&](RE::BSScrapArray<RE::BSScript::Variable>& a_out) {
					a_out.clear();
					RE::BSScript::Variable r, on;
					RE::BSScript::PackVariable(r, a_ref);
					RE::BSScript::PackVariable(on, a_on);
					a_out.push_back(r);
					a_out.push_back(on);
					return true;
				},
				nullptr, 0);
		}

		bool DispatchGive(RE::TESObjectREFR* a_who, RE::TESForm* a_item, std::int32_t a_count)
		{
			const auto game = RE::GameVM::GetSingleton();
			auto*      vm = game ? game->GetVM() : nullptr;
			if (!vm || !a_who || !a_item) {
				return false;
			}
			const RE::BSFixedString script{ "arc_riftbind" };
			const RE::BSFixedString fn{ "Give" };
			return vm->DispatchStaticCall(
				script, fn,
				[&](RE::BSScrapArray<RE::BSScript::Variable>& a_out) {
					a_out.clear();
					RE::BSScript::Variable w, i, n;
					RE::BSScript::PackVariable(w, a_who);
					RE::BSScript::PackVariable(i, a_item);
					RE::BSScript::PackVariable(n, a_count);
					a_out.push_back(w);
					a_out.push_back(i);
					a_out.push_back(n);
					return true;
				},
				nullptr, 0);
		}

		// Ore by depth: vanilla resources by EditorID (Starfield.esm).
		struct Ore
		{
			const char* edid;
			const char* name;
		};
		constexpr Ore kOreCommon[] = { { "InorgCommonIron", "Iron" }, { "InorgCommonAluminum", "Aluminum" },
			{ "InorgCommonCopper", "Copper" }, { "InorgCommonNickel", "Nickel" }, { "InorgCommonLead", "Lead" } };
		constexpr Ore kOreUncommon[] = { { "InorgUncommonSilver", "Silver" }, { "InorgUncommonTungsten", "Tungsten" },
			{ "InorgUncommonCobalt", "Cobalt" }, { "InorgUncommonBeryllium", "Beryllium" } };
		constexpr Ore kOreRare[] = { { "InorgRareTitanium", "Titanium" }, { "InorgRareGold", "Gold" },
			{ "InorgRarePlatinum", "Platinum" }, { "InorgRareLithium", "Lithium" } };
		constexpr Ore kOreExotic[] = { { "InorgExoticPalladium", "Palladium" }, { "InorgExoticDysprosium", "Dysprosium" },
			{ "InorgExoticEuropium", "Europium" } };

		void PayVein(RE::Actor* a_player, std::size_t a_index)
		{
			KitRng rng{ g_layoutSeed ^ (0xA5A5u + static_cast<std::uint32_t>(a_index) * 0x1F123BB5u) };
			// Deeper floors shift the odds toward better ore.
			const auto roll = rng.Next(100) + static_cast<std::uint32_t>(std::clamp(g_floor, 0, 30)) * 3;
			const Ore* table = kOreCommon;
			std::size_t n = std::size(kOreCommon);
			if (roll >= 150) {
				table = kOreExotic;
				n = std::size(kOreExotic);
			} else if (roll >= 110) {
				table = kOreRare;
				n = std::size(kOreRare);
			} else if (roll >= 70) {
				table = kOreUncommon;
				n = std::size(kOreUncommon);
			}
			const auto& ore = table[rng.Next(static_cast<std::uint32_t>(n))];
			const auto  count = static_cast<std::int32_t>(3 + rng.Next(4) + static_cast<std::uint32_t>(std::clamp(g_floor, 0, 18)) / 3);
			auto*       form = SFCF::Forms::ByEditorID<RE::TESForm>(ore.edid);
			const bool  sent = DispatchGive(a_player, form, count);
			REX::INFO("[RiftDungeon] vein {} mined on floor {}: {} x{} ({})", a_index, g_floor, ore.edid, count, sent ? "given" : "NOT given");
			if (sent) {
				(void)VmBridge::NotifyHud(std::format("Ore vein broken: {} x{}", ore.name, count).c_str());
			}
		}

		// A vein the player used is disabled by its own script; the first
		// time that is seen it is paid out and remembered for this floor.
		void VeinTick(RE::Actor* a_player, const Level& a_lv, float a_seconds)
		{
			if (g_veinSettle > 0.0f) {
				g_veinSettle -= a_seconds;
				return;
			}
			g_veinTick -= a_seconds;
			if (g_veinTick > 0.0f) {
				return;
			}
			g_veinTick = 0.5f;
			for (std::size_t i = 0; i < g_veinCount && i < a_lv.veinEdids.size() && i < 32; ++i) {
				if (g_veinMask & (1u << i)) {
					continue;
				}
				auto* ref = SFCF::Forms::ByEditorID<RE::TESObjectREFR>(a_lv.veinEdids[i]);
				if (ref && ref->IsDisabled()) {
					g_veinMask |= 1u << i;
					PayVein(a_player, i);
					SaveState();
				}
			}
		}

		// A ref with no 3D (its cell is not loaded, or it is a marker) takes
		// the new position directly; a drawn one goes through Papyrus
		// (Disable / SetPosition / Enable) so its collision moves with it.
		void ApplyKitLayout()
		{
			auto* lv = CurrentLevel();
			if (!g_caveMode || !lv || lv->tileEdids.empty()) {
				return;
			}
			RE::NiPoint3 gate{};
			int          flights = 0;
			std::size_t  veins = 0;
			const auto   spots = BuildKitLayout(*lv, g_layoutSeed, gate, flights, veins);
			int          direct = 0, scripted = 0, missing = 0, kept = 0;
			for (const auto& spot : spots) {
				auto* ref = spot.edid->empty() ? nullptr : SFCF::Forms::ByEditorID<RE::TESObjectREFR>(*spot.edid);
				if (!ref) {
					++missing;
					continue;
				}
				if ((ref->GetPosition() - spot.pos).Length() < 0.02f) {
					++kept;
					continue;
				}
				bool drawn = false;
				{
					const auto  lock = ref->loadedData.LockRead();
					const auto* data = *lock;
					drawn = data && data->data3D.get();
				}
				if (drawn && DispatchPlace(ref, spot.pos)) {
					++scripted;
				} else {
					ref->data.location = spot.pos;
					++direct;
				}
			}
			// Veins: whole ones shown, mined and spare ones hidden.
			g_veinCount = veins;
			g_veinSettle = 6.0f;
			for (std::size_t i = 0; i < lv->veinEdids.size() && i < 32; ++i) {
				auto* ref = SFCF::Forms::ByEditorID<RE::TESObjectREFR>(lv->veinEdids[i]);
				const bool on = i < veins && !(g_veinMask & (1u << i));
				if (ref && ref->IsDisabled() == on) {
					(void)DispatchSetOn(ref, on);
				}
			}
			g_layoutPending = false;
			REX::INFO("[RiftDungeon] layout floor {} in {} seed {:08X}: {} flight(s), {} vein(s) (mined mask {:02X}), gate at ({:.1f}, {:.1f}, {:.1f}); {} placed, {} via script, {} unchanged, {} missing",
				g_floor, lv->stem, g_layoutSeed, flights, veins, g_veinMask, gate.x, gate.y, gate.z, direct, scripted, kept, missing);
		}

		// ---- floor enemies (cave mode) -----------------------------------
		// ArcaneConduit.esm creature lists by EditorID (no master link). Each
		// pad of the level gets one entry; a pad slot past the list wraps.
		[[nodiscard]] std::vector<const char*> EncounterLists(Encounter a_enc)
		{
			switch (a_enc) {
			case Encounter::kWispSwarm:
				return { "Arc_LVLN_FogWisp", "Arc_LVLN_FogWisp", "Arc_LVLN_SporeFlier", "Arc_LVLN_FogWisp", "Arc_LVLN_SporeFlier" };
			case Encounter::kShardbackPack:
				return { "Arc_LVLN_Silicaraptor", "Arc_LVLN_IronShell", "Arc_LVLN_Silicaraptor", "Arc_LVLN_IronShell", "Arc_LVLN_Silicaraptor" };
			case Encounter::kRiftlingAmbush:
				return { "Arc_LVLN_MagitechMechs", "Arc_LVLN_AmmoniaWraith", "Arc_LVLN_MagitechMechs", "Arc_LVLN_AmmoniaWraith" };
			case Encounter::kCorruptedLeviathan:
				return { "Arc_LVLN_Cryoleviathan", "Arc_LVLN_CeramicSentinel", "Arc_LVLN_CeramicSentinel" };
			case Encounter::kBoss:
				return { "Arc_LVLN_Cryoleviathan", "Arc_LVLN_MagitechMechs", "Arc_LVLN_CeramicSentinel", "Arc_LVLN_MagitechMechs", "Arc_LVLN_CeramicSentinel" };
			default:
				return {};
			}
		}

		[[nodiscard]] bool IsRiftEnemy(RE::TESObjectREFR* a_ref)
		{
			auto* actor = a_ref ? a_ref->As<RE::Actor>() : nullptr;
			if (!actor || actor->IsPlayerRef()) {
				return false;
			}
			auto base = actor->GetBaseObject();
			const char* id = base ? base->GetFormEditorID() : nullptr;
			return id && std::string_view{ id }.starts_with("Arc_NPC_");
		}

		template <class F>
		void ForEachEnemy(RE::TESObjectREFR* a_center, F&& a_fn)
		{
			if (!a_center || !a_center->parentCell) {
				return;
			}
			const auto c = a_center->GetPosition();
			a_center->parentCell->ForEachReferenceInRange(
				RE::NiPoint3A(c.x, c.y, c.z), kLevelReach,
				[&](const RE::NiPointer<RE::TESObjectREFR>& a_ref) {
					if (a_ref && IsRiftEnemy(a_ref.get())) {
						a_fn(a_ref.get());
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
		}

		bool DispatchRef(const char* a_fn, RE::TESObjectREFR* a_ref, RE::TESForm* a_form)
		{
			const auto game = RE::GameVM::GetSingleton();
			auto*      vm = game ? game->GetVM() : nullptr;
			if (!vm || !a_ref) {
				return false;
			}
			const RE::BSFixedString script{ "arc_riftbind" };
			const RE::BSFixedString fn{ a_fn };
			return vm->DispatchStaticCall(
				script, fn,
				[&](RE::BSScrapArray<RE::BSScript::Variable>& a_out) {
					a_out.clear();
					RE::BSScript::Variable a;
					RE::BSScript::PackVariable(a, a_ref);
					a_out.push_back(a);
					if (a_form) {
						RE::BSScript::Variable b;
						RE::BSScript::PackVariable(b, a_form);
						a_out.push_back(b);
					}
					return true;
				},
				nullptr, 0);
		}

		// This floor's own Rift pack: one leveled-list entry per pad.
		std::int32_t PlacePack(const Level& a_lv)
		{
			const auto lists = EncounterLists(g_encounter);
			std::int32_t placed = 0;
			if (!lists.empty()) {
				for (std::size_t i = 0; i < a_lv.padEdids.size(); ++i) {
					auto* pad = SFCF::Forms::ByEditorID<RE::TESObjectREFR>(a_lv.padEdids[i]);
					auto* form = SFCF::Forms::ByEditorID<RE::TESForm>(lists[i % lists.size()]);
					if (pad && form && i < lists.size() + 1) {
						placed += DispatchRef("SpawnAt", pad, form) ? 1 : 0;
					}
				}
			}
			return placed;
		}

		// Once per floor, after the player stands in the level cell: clear
		// what an earlier visit left there, then place this floor's pack
		// (or wait for the DSE scene staged before arrival).
		void SpawnFloor(RE::Actor* a_player, const Level& a_lv)
		{
			std::int32_t removed = 0;
			ForEachEnemy(a_player, [&](RE::TESObjectREFR* a_ref) {
				removed += DispatchRef("Remove", a_ref, nullptr) ? 1 : 0;
			});
			if (g_dseFloor && g_dseStaged) {
				g_dseWaitLeft = std::max(1.0f, g_dseWaitSeconds);
				g_dseWaiting = true;
				g_hostilesAlive = 1;   // gate shut while the scene comes in
				g_hostileTick = 1.0f;
				REX::INFO("[RiftDungeon] floor {}: DSE scene staged, waiting up to {:.0f} s for it ({} leftover removed)",
					g_floor, g_dseWaitLeft, removed);
				return;
			}
			g_dseWaitLeft = 0.0f;
			g_dseWaiting = false;
			const auto placed = PlacePack(a_lv);
			g_hostilesAlive = placed;
			g_hostileTick = 3.0f;
			REX::INFO("[RiftDungeon] floor {} encounter '{}': {} enemy(ies) placed, {} leftover removed",
				g_floor, EncounterName(g_encounter), placed, removed);
		}

		[[nodiscard]] bool IsFloorHostile(RE::Actor* a_actor, RE::Actor* a_player)
		{
			if (!a_actor || a_actor->IsPlayerRef() || a_actor->IsDead() || a_actor->IsDisabled()) {
				return false;
			}
			if (a_actor->boolBits.all(RE::Actor::BOOL_BITS::kPlayerTeammate)) {
				return false;
			}
			return IsRiftEnemy(a_actor) || (a_player && a_actor->IsHostileToActor(a_player));
		}

		// Our pack and whatever DSE spawned: every live actor of the level
		// cell that is hostile to the player.
		std::int32_t CountFloorHostiles(RE::Actor* a_player)
		{
			std::int32_t alive = 0;
			if (!a_player || !a_player->parentCell) {
				return 0;
			}
			const auto c = a_player->GetPosition();
			a_player->parentCell->ForEachReferenceInRange(
				RE::NiPoint3A(c.x, c.y, c.z), kLevelReach,
				[&](const RE::NiPointer<RE::TESObjectREFR>& a_ref) {
					if (a_ref && IsFloorHostile(a_ref->As<RE::Actor>(), a_player)) {
						++alive;
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
			return alive;
		}

		// arc_riftbind.<fn>(args...): each pointer packed as its own Papyrus
		// type (ObjectReference, Keyword, Form). Refuses a null argument.
		template <class... Args>
		bool DispatchForms(const char* a_fn, Args*... a_args)
		{
			const auto game = RE::GameVM::GetSingleton();
			auto*      vm = game ? game->GetVM() : nullptr;
			if (!vm || ((a_args == nullptr) || ...)) {
				return false;
			}
			const RE::BSFixedString script{ "arc_riftbind" };
			const RE::BSFixedString fn{ a_fn };
			return vm->DispatchStaticCall(
				script, fn,
				[&](RE::BSScrapArray<RE::BSScript::Variable>& a_out) {
					a_out.clear();
					(
						[&] {
							RE::BSScript::Variable v;
							RE::BSScript::PackVariable(v, a_args);
							a_out.push_back(v);
						}(),
						...);
					return true;
				},
				nullptr, 0);
		}

		// Leaving a floor: its DSE refs (manager, markers) and every actor that
		// is not the player or a teammate go, dead or alive.
		void ClearLeftFloor(RE::Actor* a_player)
		{
			if (!a_player || !a_player->parentCell || !PlayerInLevelCell()) {
				return;
			}
			std::vector<RE::TESObjectREFR*> doomed;
			const auto c = a_player->GetPosition();
			a_player->parentCell->ForEachReferenceInRange(
				RE::NiPoint3A(c.x, c.y, c.z), kLevelReach,
				[&](const RE::NiPointer<RE::TESObjectREFR>& a_ref) {
					auto* ref = a_ref.get();
					if (!ref || ref->IsPlayerRef()) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					if (auto* actor = ref->As<RE::Actor>()) {
						if (!actor->boolBits.all(RE::Actor::BOOL_BITS::kPlayerTeammate)) {
							doomed.push_back(ref);
						}
						return RE::BSContainer::ForEachResult::kContinue;
					}
					auto        base = ref->GetBaseObject();
					const char* id = base ? base->GetFormEditorID() : nullptr;
					if (id && std::string_view{ id }.starts_with("DSE_")) {
						doomed.push_back(ref);
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
			std::int32_t removed = 0;
			for (auto* ref : doomed) {
				removed += DispatchRef("Remove", ref, nullptr) ? 1 : 0;
			}
			if (removed) {
				REX::INFO("[RiftDungeon] left floor: {} actor(s) / DSE ref(s) removed", removed);
			}
		}

		// Before arrival: a DSE CellOnLoad manager and Scene A markers in the
		// rolled level cell. Pad 0 = boss, pads 1-4 = minions, bloom = chest.
		void StageDseScene(RE::Actor* a_player)
		{
			auto* lv = CurrentLevel();
			if (!lv || !g_dseFloor) {
				return;
			}
			if (RefInCell(a_player, lv->cell)) {
				// Already standing in it: no cell load will fire the manager.
				g_dseFloor = false;
				REX::INFO("[RiftDungeon] floor {}: already in {}, own pack instead of a DSE scene", g_floor, lv->stem);
				return;
			}
			auto* center = lv->spawn.Get();
			auto* boss = lv->padEdids.empty() ? nullptr : SFCF::Forms::ByEditorID<RE::TESObjectREFR>(lv->padEdids[0]);
			RE::TESObjectREFR* minion[4]{};
			for (std::size_t i = 0; i < 4; ++i) {
				const auto pad = 1 + (i % std::max<std::size_t>(1, lv->padEdids.size() - 1));
				minion[i] = pad < lv->padEdids.size() ? SFCF::Forms::ByEditorID<RE::TESObjectREFR>(lv->padEdids[pad]) : boss;
			}
			auto* chest = lv->bloomEdid.empty() ? nullptr : SFCF::Forms::ByEditorID<RE::TESObjectREFR>(lv->bloomEdid);
			if (!chest) {
				chest = boss;
			}
			const bool ok = DispatchForms("StageDseScene",
				center, boss, minion[0], minion[1], minion[2], minion[3], chest,
				g_dseManager, g_dseCenterMarker, g_xmarker, g_dseBossMarker, g_dseMinionMarker, g_dseChestMarker,
				g_dseKwCenter, g_dseKwMap, g_dseKwBoss, g_dseKwMinion, g_dseKwChest);
			g_dseStaged = ok;
			if (!ok) {
				g_dseFloor = false;
			}
			REX::INFO("[RiftDungeon] floor {}: DSE scene {} in {}", g_floor, ok ? "staged" : "NOT staged (missing ref)", lv->stem);
		}

		// A new floor was rolled and the player is about to be moved to it.
		void QueueFloorTravel()
		{
			g_dseLeavePending = true;
			g_dseStagePending = g_dseFloor;
		}

		void CountHostiles(RE::Actor* a_player, float a_seconds)
		{
			g_hostileTick -= a_seconds;
			if (g_dseWaitLeft > 0.0f) {
				g_dseWaitLeft -= a_seconds;
			}
			if (g_hostileTick > 0.0f) {
				return;
			}
			g_hostileTick = 1.0f;
			const std::int32_t alive = CountFloorHostiles(a_player);
			if (g_dseWaiting) {
				if (alive > 0) {
					g_dseWaiting = false;
					REX::INFO("[RiftDungeon] floor {}: DSE scene spawned, {} hostile(s)", g_floor, alive);
				} else if (g_dseWaitLeft > 0.0f) {
					return;   // still coming in; the gate stays shut
				} else {
					g_dseWaiting = false;
					const auto* lv = CurrentLevel();
					const auto placed = lv ? PlacePack(*lv) : 0;
					g_dseFloor = false;
					g_hostilesAlive = placed;
					g_hostileTick = 3.0f;
					REX::WARN("[RiftDungeon] floor {}: DSE scene did not spawn in {:.0f} s; own pack '{}' placed ({})",
						g_floor, g_dseWaitSeconds, EncounterName(g_encounter), placed);
					return;
				}
			}
			if (alive == 0 && g_hostilesAlive > 0) {
				REX::INFO("[RiftDungeon] floor {} cleared", g_floor);
				(void)VmBridge::NotifyHud("Rift floor cleared - the gate ring is open.");
			}
			g_hostilesAlive = alive;
		}

		// arc_riftbind.ActivateBy(target, by): Papyrus Activate, so the console's
		// own arc_riftdungeon script runs (cost, messages, fade) as if clicked.
		bool DispatchActivate(RE::TESObjectREFR* a_target, RE::TESObjectREFR* a_by)
		{
			const auto game = RE::GameVM::GetSingleton();
			auto*      vm = game ? game->GetVM() : nullptr;
			if (!vm || !a_target || !a_by) {
				return false;
			}
			const RE::BSFixedString script{ "arc_riftbind" };
			const RE::BSFixedString fn{ "ActivateBy" };
			return vm->DispatchStaticCall(
				script, fn,
				[&](RE::BSScrapArray<RE::BSScript::Variable>& a_out) {
					a_out.clear();
					RE::BSScript::Variable a, b;
					RE::BSScript::PackVariable(a, a_target);
					RE::BSScript::PackVariable(b, a_by);
					a_out.push_back(a);
					a_out.push_back(b);
					return true;
				},
				nullptr, 0);
		}

		// The rings are the doors: walking into the cave ring enters the Rift,
		// walking into a floor's gate ring goes to the next floor. The player
		// must first have stood outside the ring (no re-trigger on arrival),
		// and a short cooldown covers the load.
		void RingStep(RE::Actor* a_player, Level* a_lv, float a_seconds)
		{
			g_ringCooldown = std::max(0.0f, g_ringCooldown - a_seconds);
			if (!a_player || !a_player->parentCell) {
				return;
			}
			std::string_view ringEdid, consoleEdid;
			if (RefInCell(a_player, g_caveCell)) {
				ringEdid = g_cavePortalEdid;
				consoleEdid = g_entranceEdid;
			} else if (const auto* hub = CurrentHub(); hub && RefInCell(a_player, hub->cell)) {
				ringEdid = hub->portalEdid;
				consoleEdid = hub->gateEdid;
			} else if (a_lv && RefInCell(a_player, a_lv->cell)) {
				ringEdid = a_lv->portalEdid;
				consoleEdid = a_lv->gateEdid;
			} else {
				g_ringArmed = false;
				return;
			}
			auto* ring = SFCF::Forms::ByEditorID<RE::TESObjectREFR>(ringEdid);
			auto* console = SFCF::Forms::ByEditorID<RE::TESObjectREFR>(consoleEdid);
			if (!ring || !console || ring->parentCell != a_player->parentCell) {
				return;
			}
			const auto p = a_player->GetPosition();
			const auto r = ring->GetPosition();
			const float dx = p.x - r.x, dy = p.y - r.y, dz = p.z - r.z;
			const bool  inside = dx * dx + dy * dy <= kRingRadius * kRingRadius && std::fabs(dz) <= kRingHeight;
			if (!inside) {
				g_ringArmed = true;
				return;
			}
			if (!g_ringArmed || g_ringCooldown > 0.0f) {
				return;
			}
			g_ringArmed = false;
			g_ringCooldown = 4.0f;
			const bool sent = DispatchActivate(console, a_player);
			REX::INFO("[RiftDungeon] stepped into ring '{}' -> activate '{}': {}", ringEdid, consoleEdid, sent);
		}

		// arc_riftbind.MoveRefTo(ref, dest): Papyrus MoveTo, so persistent refs
		// change cell the way the engine expects.
		bool DispatchMoveRef(RE::TESObjectREFR* a_ref, RE::TESObjectREFR* a_dest)
		{
			const auto game = RE::GameVM::GetSingleton();
			auto*      vm = game ? game->GetVM() : nullptr;
			if (!vm || !a_ref || !a_dest) {
				return false;
			}
			const RE::BSFixedString script{ "arc_riftbind" };
			const RE::BSFixedString fn{ "MoveRefTo" };
			return vm->DispatchStaticCall(
				script, fn,
				[&](RE::BSScrapArray<RE::BSScript::Variable>& a_out) {
					a_out.clear();
					RE::BSScript::Variable a, b;
					RE::BSScript::PackVariable(a, a_ref);
					RE::BSScript::PackVariable(b, a_dest);
					a_out.push_back(a);
					a_out.push_back(b);
					return true;
				},
				nullptr, 0);
		}

		// On Veil Nursery (planet context, true ~10 s after arrival) put the
		// cave mouth beside the player once per visit. A temporary PlaceAtMe
		// (arc_conduitcast.PlaceOverlayProp): the landing worlds belong to
		// ArcaneConduit.esm, which cannot name this plugin's activator.
		void SurfaceMouth(float a_seconds)
		{
			if (g_surfacePlanet.empty() || g_mouthEdid.empty()) {
				return;
			}
			auto* player = Essence::PlayerActor();
			const bool onPlanet = player && player->parentCell && player->parentCell->GetWorldSpace() &&
			                      SameEdid(PlanetContext::PlanetEditorID(), g_surfacePlanet);
			if (!onPlanet) {
				g_mouthPlaced = false;
				g_mouthWait = 4.0f;   // let the arrival settle before placing
				return;
			}
			if (g_mouthPlaced) {
				return;
			}
			g_mouthWait -= a_seconds;
			if (g_mouthWait > 0.0f) {
				return;
			}
			auto* mouth = SFCF::Forms::ByEditorID(g_mouthEdid);
			if (!mouth) {
				g_mouthPlaced = true;
				REX::WARN("[RiftDungeon] cave mouth '{}' not found (is ArcaneConduit_Rift.esm enabled?)", g_mouthEdid);
				return;
			}
			const auto p = player->GetPosition();
			g_mouthPlaced = VmBridge::PlaceOverlayProp(mouth->GetFormID(), player,
				p.x + g_mouthOffset.x, p.y + g_mouthOffset.y, p.z + g_mouthOffset.z, 270.0f);
			REX::INFO("[RiftDungeon] Veil Mire cave mouth placed: {} at ({:.1f}, {:.1f}, {:.1f})",
				g_mouthPlaced, p.x + g_mouthOffset.x, p.y + g_mouthOffset.y, p.z + g_mouthOffset.z);
		}

		// The old cave cell (ArcaneConduit.esm) has no geometry; its persistent
		// refs are moved once into their slots in the new cave. A ref already in
		// the new cave is left alone, so this is safe to run every pass.
		void RelocateOnce()
		{
			std::size_t moved = 0, missing = 0;
			for (const auto& [src, dst] : g_relocate) {
				auto* ref = SFCF::Forms::ByEditorID<RE::TESObjectREFR>(src);
				auto* slot = SFCF::Forms::ByEditorID<RE::TESObjectREFR>(dst);
				if (!ref || !slot) {
					++missing;
					continue;
				}
				if (RefInCell(ref, g_caveCell) || !RefInCell(ref, g_oldCaveCell)) {
					continue;
				}
				if (DispatchMoveRef(ref, slot)) {
					++moved;
				}
			}
			if (moved || missing) {
				REX::INFO("[RiftDungeon] cave relocation: {} moved, {} not found", moved, missing);
			}
		}
	}

	void Load()
	{
		const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
		if (ini.Exists()) {
			g_enabled = ini.GetBool("InfiniteRift", "bEnabled", g_enabled);
			g_bloomEvery = static_cast<int>(ini.GetUInt("InfiniteRift", "uBloomEvery", static_cast<std::uint32_t>(g_bloomEvery)));
			g_boardCost = ini.GetFloat("InfiniteRift", "fBoardCost", g_boardCost);
			g_advanceCost = ini.GetFloat("InfiniteRift", "fAdvanceCost", g_advanceCost);
			g_corruptionPerFloor = ini.GetFloat("InfiniteRift", "fCorruptionPerFloor", g_corruptionPerFloor);
			g_driftRate = ini.GetFloat("InfiniteRift", "fSpineDrift", g_driftRate);
			g_orbitRadius = ini.GetFloat("InfiniteRift", "fSpineOrbitRadius", g_orbitRadius);
			g_orbitZ = ini.GetFloat("InfiniteRift", "fSpineOrbitZ", g_orbitZ);
			g_orbitOffset = ini.GetFloat("InfiniteRift", "fSpineOrbitOffset", g_orbitOffset);
			g_phaseDriftSeconds = ini.GetFloat("InfiniteRift", "fPhaseDriftSeconds", g_phaseDriftSeconds);
			g_requireAnchorage = ini.GetBool("InfiniteRift", "bRequireAnchorage", g_requireAnchorage);
			g_requireDSE = ini.GetBool("InfiniteRift", "bRequireDSE", g_requireDSE);
			g_corePlugin = ini.GetString("InfiniteRift", "sVenworksCorePlugin", g_corePlugin);
			g_dsePlugin = ini.GetString("InfiniteRift", "sDSEPlugin", g_dsePlugin);
			g_dseEncounters = ini.GetBool("InfiniteRift", "bDseEncounters", g_dseEncounters);
			g_dseShare = std::clamp(ini.GetFloat("InfiniteRift", "fDseShare", g_dseShare), 0.0f, 1.0f);
			g_dseWaitSeconds = ini.GetFloat("InfiniteRift", "fDseWaitSeconds", g_dseWaitSeconds);
			g_spineEditorID = ini.GetString("InfiniteRift", "sSpineMarker", g_spineEditorID);
			g_anchorEditorID = ini.GetString("InfiniteRift", "sAnchorMarker", g_anchorEditorID);
			g_spawnEditorID = ini.GetString("InfiniteRift", "sFloorSpawnMarker", g_spawnEditorID);
			g_cellKeyword = ini.GetString("InfiniteRift", "sRiftKeyword", g_cellKeyword);
			g_rewardListEditorID = ini.GetString("InfiniteRift", "sRewardList", g_rewardListEditorID);
			g_sourceListEditorID = ini.GetString("InfiniteRift", "sSourceList", g_sourceListEditorID);
			g_dseManagerEdid = ini.GetString("InfiniteRift", "sDSEManager", g_dseManagerEdid);
			g_dseSpaceKwEdid = ini.GetString("InfiniteRift", "sDSESpaceKeyword", g_dseSpaceKwEdid);
			g_dseCenterEdid = ini.GetString("InfiniteRift", "sDSECenterMarker", g_dseCenterEdid);
			g_dseBossEdid = ini.GetString("InfiniteRift", "sDSEBossMarker", g_dseBossEdid);
			g_dseMinionEdid = ini.GetString("InfiniteRift", "sDSEMinionMarker", g_dseMinionEdid);
			g_dseChestEdid = ini.GetString("InfiniteRift", "sDSEChestMarker", g_dseChestEdid);
			g_bossEvery = static_cast<int>(ini.GetUInt("InfiniteRift", "uBossEvery", static_cast<std::uint32_t>(g_bossEvery)));
			g_diffPerFloor = ini.GetFloat("InfiniteRift", "fDifficultyPerFloor", g_diffPerFloor);
			g_diffPerCorruption = ini.GetFloat("InfiniteRift", "fDifficultyPerCorruption", g_diffPerCorruption);
			g_bossDifficulty = ini.GetFloat("InfiniteRift", "fBossDifficulty", g_bossDifficulty);
			g_diffCap = ini.GetFloat("InfiniteRift", "fDifficultyCap", g_diffCap);
			g_damageShare = ini.GetFloat("InfiniteRift", "fDamageShare", g_damageShare);
			g_lootPerFloor = ini.GetFloat("InfiniteRift", "fLootTierPerFloor", g_lootPerFloor);
			g_lootPerCorruption = ini.GetFloat("InfiniteRift", "fLootTierPerCorruption", g_lootPerCorruption);
			g_lootBossBonus = ini.GetFloat("InfiniteRift", "fLootTierBossBonus", g_lootBossBonus);
			g_lootSpread = ini.GetFloat("InfiniteRift", "fLootTierSpread", g_lootSpread);
			g_lootCountEvery = static_cast<int>(ini.GetUInt("InfiniteRift", "uLootCountEvery", static_cast<std::uint32_t>(g_lootCountEvery)));
			g_bossLootBonus = static_cast<int>(ini.GetUInt("InfiniteRift", "uBossLootBonus", static_cast<std::uint32_t>(g_bossLootBonus)));
			g_seedRotation = ini.GetString("InfiniteRift", "sSeedRotation", g_seedRotation);
			g_healthAV = ini.GetString("InfiniteRift", "sHealthAV", g_healthAV);
			g_damageAV = ini.GetString("InfiniteRift", "sDamageAV", g_damageAV);
		}

		for (auto& c : g_seedRotation) {
			c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
		}
		if (g_seedRotation != "daily" && g_seedRotation != "weekly") {
			g_seedRotation = "run";
		}
		g_bossEvery = std::max(0, g_bossEvery);
		g_diffPerFloor = std::max(0.0f, g_diffPerFloor);
		g_diffPerCorruption = std::max(0.0f, g_diffPerCorruption);
		g_bossDifficulty = std::max(1.0f, g_bossDifficulty);
		g_diffCap = std::max(1.0f, g_diffCap);
		g_damageShare = std::clamp(g_damageShare, 0.0f, 2.0f);
		g_lootSpread = std::clamp(g_lootSpread, 0.01f, 1.0f);
		g_lootCountEvery = std::max(0, g_lootCountEvery);
		g_bossLootBonus = std::max(0, g_bossLootBonus);

		if (g_bloomEvery < 1) {
			g_bloomEvery = 1;
		}
		g_boardCost = std::max(0.0f, g_boardCost);
		g_advanceCost = std::max(0.0f, g_advanceCost);
		g_corruptionPerFloor = std::clamp(g_corruptionPerFloor, 0.0f, 1.0f);
		g_driftRate = std::max(0.0f, g_driftRate);
		g_orbitRadius = std::max(200.0f, g_orbitRadius);
		g_phaseDriftSeconds = std::max(15.0f, g_phaseDriftSeconds);

		SaveState();
		SFCF::SaveSidecar::Register(
			"Rift",
			[] {
				std::scoped_lock lock(g_stateLock);
				return g_stateSnapshot;
			},
			OnSaveLoaded);
		LoadBind();
	}

	void Init()
	{
		if (g_caveMode) {
			// Entrance in the Veil Mire cave; "anchor" (return) = the cave's
			// arrival marker; the floor spawn follows the rolled level.
			g_spineEditorID = g_entranceEdid;
			g_anchorEditorID = g_caveArriveEdid;
			g_caveArrive.Bind(SFCF::Forms::ByEditorID<RE::TESObjectREFR>(g_caveArriveEdid));
			std::size_t bound = 0;
			for (auto& lv : g_levels) {
				lv.spawn.Bind(SFCF::Forms::ByEditorID<RE::TESObjectREFR>(lv.spawnEdid));
				if (lv.spawn) {
					++bound;
				} else {
					REX::WARN("[RiftDungeon] level {}: spawn '{}' not found (is ArcaneConduit_Rift.esm enabled?)", lv.stem, lv.spawnEdid);
				}
			}
			if (g_level >= static_cast<std::int32_t>(g_levels.size())) {
				g_level = -1;
			}
			std::size_t hubsBound = 0;
			for (auto& hub : g_hubs) {
				hub.arrive.Bind(SFCF::Forms::ByEditorID<RE::TESObjectREFR>(hub.arriveEdid));
				if (hub.arrive) {
					++hubsBound;
				} else {
					REX::WARN("[RiftDungeon] hub {}: arrive '{}' not found", hub.stem, hub.arriveEdid);
				}
			}
			REX::INFO("[RiftDungeon] {}/{} hub(s) bound", hubsBound, g_hubs.size());
			REX::INFO("[RiftDungeon] cave mode: entrance '{}' {}, arrive '{}' {}, {}/{} level spawn(s) bound",
				g_entranceEdid, SFCF::Forms::ByEditorID<RE::TESObjectREFR>(g_entranceEdid) != nullptr,
				g_caveArriveEdid, static_cast<bool>(g_caveArrive), bound, g_levels.size());
		}
		g_spine.Bind(SFCF::Forms::ByEditorID<RE::TESObjectREFR>(g_spineEditorID));
		g_anchor.Bind(SFCF::Forms::ByEditorID<RE::TESObjectREFR>(g_anchorEditorID));
		g_spawn.Bind(SFCF::Forms::ByEditorID<RE::TESObjectREFR>(g_spawnEditorID));
		g_gate.Bind(SFCF::Forms::ByEditorID<RE::TESObjectREFR>("Arc_REFR_RiftGate"));
		g_beacon.Bind(SFCF::Forms::ByEditorID<RE::TESObjectREFR>("Arc_REFR_SongBeacon"));
		g_bloom.Bind(SFCF::Forms::ByEditorID<RE::TESObjectREFR>("Arc_REFR_RiftBloomChest"));
		g_featMist.Bind(SFCF::Forms::ByEditorID<RE::TESObjectREFR>("Arc_REFR_RiftFeatMist"));
		g_featCrush.Bind(SFCF::Forms::ByEditorID<RE::TESObjectREFR>("Arc_REFR_RiftFeatCrush"));
		g_featTeeth.Bind(SFCF::Forms::ByEditorID<RE::TESObjectREFR>("Arc_REFR_RiftFeatTeeth"));
		constexpr const char* kPadEdids[] = {
			"Arc_ACHR_RiftWisp01",
			"Arc_ACHR_RiftWisp02",
			"Arc_ACHR_RiftShard01",
			"Arc_ACHR_Riftling01",
			"Arc_ACHR_RiftLeviathan01",
		};
		for (std::size_t i = 0; i < std::size(g_pads); ++i) {
			g_pads[i].Bind(SFCF::Forms::ByEditorID<RE::TESObjectREFR>(kPadEdids[i]));
		}
		g_riftKeyword = SFCF::Forms::ByEditorID<RE::BGSKeyword>(g_cellKeyword);
		g_rewardList = SFCF::Forms::ByEditorID<RE::BGSListForm>(g_rewardListEditorID);
		g_sourceList = SFCF::Forms::ByEditorID<RE::BGSListForm>(g_sourceListEditorID);

		const bool coreOk = Magitech::PluginLoaded(g_corePlugin);
		const bool dseOk = Magitech::PluginLoaded(g_dsePlugin);
		if (!coreOk) {
			REX::WARN("[RiftDungeon] required plugin '{}' not loaded.", g_corePlugin);
		}
		if (!dseOk) {
			REX::WARN("[RiftDungeon] required plugin '{}' not loaded.", g_dsePlugin);
		}

		// Soft EditorID refs into DSE — only valid when the overlay is active.
		if (dseOk) {
			g_dseManager = SFCF::Forms::ByEditorID(g_dseManagerEdid);
			g_dseSpaceKeyword = SFCF::Forms::ByEditorID<RE::BGSKeyword>(g_dseSpaceKwEdid);
			g_dseCenterMarker = SFCF::Forms::ByEditorID(g_dseCenterEdid);
			g_dseBossMarker = SFCF::Forms::ByEditorID(g_dseBossEdid);
			g_dseMinionMarker = SFCF::Forms::ByEditorID(g_dseMinionEdid);
			g_dseChestMarker = SFCF::Forms::ByEditorID(g_dseChestEdid);
			if (!g_dseManager || !g_dseSpaceKeyword) {
				REX::WARN(
					"[RiftDungeon] DSE loaded but EditorID refs missing (manager={} spaceKW={}).",
					g_dseManager != nullptr, g_dseSpaceKeyword != nullptr);
			} else {
				REX::INFO(
					"[RiftDungeon] DSE refs ok — manager={:#x} spaceKW={:#x} center={:#x}",
					g_dseManager->GetFormID(),
					g_dseSpaceKeyword->GetFormID(),
					g_dseCenterMarker ? g_dseCenterMarker->GetFormID() : 0u);
			}
			g_dseKwCenter = SFCF::Forms::ByEditorID<RE::BGSKeyword>("DSE_LinkedRef_Marker_Center");
			g_dseKwMap = SFCF::Forms::ByEditorID<RE::BGSKeyword>("DSE_LinkedRef_Marker_Map");
			g_dseKwBoss = SFCF::Forms::ByEditorID<RE::BGSKeyword>("DSE_LinkedRef_Marker_SceneA_Bosses");
			g_dseKwMinion = SFCF::Forms::ByEditorID<RE::BGSKeyword>("DSE_LinkedRef_Marker_SceneA_Minions");
			g_dseKwChest = SFCF::Forms::ByEditorID<RE::BGSKeyword>("DSE_LinkedRef_Marker_SceneA_Chests");
		}
		g_xmarker = RE::TESForm::LookupByID<RE::TESForm>(0x0000003B);   // XMarker (Starfield.esm): DSE's map-marker slot
		g_dseReady = dseOk && g_dseManager && g_dseCenterMarker && g_dseBossMarker && g_dseMinionMarker &&
		             g_dseChestMarker && g_dseKwCenter && g_dseKwMap && g_dseKwBoss && g_dseKwMinion &&
		             g_dseKwChest && g_xmarker;
		if (g_caveMode) {
			REX::INFO("[RiftDungeon] DSE encounters: {} (plugin {}, forms {}, share {:.2f}, wait {:.0f} s)",
				g_dseEncounters && g_dseReady ? "on" : "off", dseOk ? "loaded" : "not loaded",
				g_dseReady ? "ok" : "missing", g_dseShare, g_dseWaitSeconds);
		}

		if (!g_spine) {
			REX::WARN("[RiftDungeon] spine '{}' missing — space encounter will not drift.", g_spineEditorID);
		}
		if (!g_anchor) {
			REX::WARN("[RiftDungeon] anchor '{}' missing — return-to-start MoveTo will fail.", g_anchorEditorID);
		}
		if (!g_spawn) {
			REX::WARN("[RiftDungeon] floor spawn '{}' missing — board/advance MoveTo will fail.", g_spawnEditorID);
		}

		REX::INFO(
			"[RiftDungeon] enabled={} requireDSE={} core={} dse={} bloomEvery={} boardCost={:.1f}",
			g_enabled, g_requireDSE, coreOk, dseOk, g_bloomEvery, g_boardCost);
	}

	void Update(float a_seconds)
	{
		if (!g_enabled) {
			return;
		}
		g_driftTimer += std::max(0.0f, a_seconds);
		DriftSpine();

		if (g_caveMode) {
			SurfaceMouth(a_seconds);
			if (auto* p = Essence::PlayerActor(); p && p->parentCell != g_redirCell) {
				g_redirCell = p->parentCell;
				g_redirWait = RefInCell(p, g_oldCaveCell) ? 1.5f : 0.0f;   // let the load finish first
			}
			if (g_redirWait > 0.0f) {
				g_redirWait -= a_seconds;
				auto* p = Essence::PlayerActor();
				auto* arrive = g_caveArrive.Get();
				if (g_redirWait <= 0.0f && p && arrive && RefInCell(p, g_oldCaveCell)) {
					const bool ok = DispatchForms("MoveRefTo", static_cast<RE::TESObjectREFR*>(p), arrive);
					REX::INFO("[RiftDungeon] player is in the old empty cell {}: {} the Veil Mire cave ({})",
						g_oldCaveCell, ok ? "sent on to" : "could NOT send them to", g_caveCell);
				}
			}
			g_bindTick -= a_seconds;
			if (g_bindTick <= 0.0f) {
				g_bindTick = 5.0f;
				auto* player = Essence::PlayerActor();
				if (RefInCell(player, g_caveCell)) {
					RelocateOnce();
				}
			}
			// Floor gravity, once the player stands in the rolled level cell.
			auto* player = Essence::PlayerActor();
			auto* lv = CurrentLevel();
			// Travel was just decided (the player is still where they were):
			// clear the floor being left, then stage the next one's DSE scene.
			if (g_dseLeavePending) {
				g_dseLeavePending = false;
				if (!lv || !RefInCell(player, lv->cell)) {
					ClearLeftFloor(player);
				}
			}
			if (g_dseStagePending) {
				g_dseStagePending = false;
				StageDseScene(player);
			}
			if (player && lv && g_boarded && player->parentCell && player->parentCell != g_gravityCell &&
				RefInCell(player, lv->cell)) {
				g_gravityCell = player->parentCell;
				(void)VmBridge::SetCellGravity(g_gravityCell, g_floorGravity);
				REX::INFO("[RiftDungeon] floor {} in {} ({}), gravity {:.2f}", g_floor, lv->stem, lv->cell, g_floorGravity);
			}
			if (player && lv && g_boarded && RefInCell(player, lv->cell)) {
				if (g_spawnedFloor != g_floor) {
					g_spawnedFloor = g_floor;
					g_veinSettle = std::max(g_veinSettle, 4.0f);
					SpawnFloor(player, *lv);
				} else {
					CountHostiles(player, a_seconds);
					VeinTick(player, *lv, a_seconds);
				}
			}
			if (g_layoutPending && g_runActive && lv) {
				ApplyKitLayout();   // positions written at run time are not in the save
			}
			RingStep(player, lv, a_seconds);
		}

		if (!g_runActive || !PlayerInRift()) {
			return;
		}

		// Prolonged presence raises corruption; Phase Drift can force regen.
		g_corruption = std::clamp(g_corruption + a_seconds * 0.0025f, 0.0f, 1.0f);
		g_mapStability = std::clamp(g_mapStability - a_seconds * 0.004f, 0.0f, 1.0f);
		if (g_mapStability <= 0.02f && g_phaseDriftSeconds > 0.0f) {
			g_mapStability = 0.35f;
			RollFloor(0xD1F7u);
			Notify();
		}
	}

	bool Enabled()
	{
		return g_enabled;
	}

	bool DependenciesLoaded()
	{
		return DepsOk();
	}

	bool RunActive()
	{
		return g_runActive;
	}

	bool PlayerInRift()
	{
		if (g_caveMode) {
			return g_enabled && g_runActive && g_boarded && PlayerInLevelCell();
		}
		return g_enabled && g_runActive && g_boarded;
	}

	bool IsBloomFloor()
	{
		return g_encounter == Encounter::kBloomFloor;
	}

	std::int32_t FloorIndex()
	{
		return g_floor;
	}

	std::uint32_t RunSeed()
	{
		return g_seed;
	}

	float Corruption()
	{
		return g_corruption;
	}

	float MapStability()
	{
		return g_mapStability;
	}

	Encounter CurrentEncounter()
	{
		return g_encounter;
	}

	Feature CurrentFeature()
	{
		return g_feature;
	}

	float FloorGravity()
	{
		return g_floorGravity;
	}

	std::string ThemeName()
	{
		return g_theme;
	}

	std::string DescribeHud()
	{
		if (!g_enabled) {
			return {};
		}
		if (!DepsOk()) {
			return "Rift Spine sealed · enable Venworks-Core + Dynamic Scenes Engine";
		}
		if (!g_runActive) {
			if (g_caveMode) {
				return std::format("Infinite Rift · Veil Mire · entry cost {:.0f} essence", g_boardCost);
			}
			return std::format("Rift Spine · drifting in Anchorage · board cost {:.0f}", g_boardCost);
		}
		if (const auto* hub = CurrentHub()) {
			return std::format("Infinite Rift · hub {} · floor {} cleared · next floor through the gate", hub->name, g_floor);
		}
		return std::format(
			"Infinite Rift F{} · {} · {} · {} · g{:.2f} · threat x{:.1f} · corr {:.0f}% · map {:.0f}%{}",
			g_floor,
			g_theme,
			EncounterName(g_encounter),
			FeatureName(g_feature),
			g_floorGravity,
			Difficulty(),
			g_corruption * 100.0f,
			g_mapStability * 100.0f,
			IsBloomFloor() ? " · BLOOM" : (IsBossFloor() ? " · BOSS" : ""));
	}

	bool IsBossFloor()
	{
		return g_encounter == Encounter::kBoss;
	}

	float Difficulty()
	{
		if (g_floor <= 0) {
			return 1.0f;
		}
		float d = 1.0f + static_cast<float>(g_floor - 1) * g_diffPerFloor +
		          g_corruption * g_diffPerCorruption;
		if (IsBossFloor()) {
			d *= g_bossDifficulty;
		}
		return std::clamp(d, 1.0f, g_diffCap);
	}

	std::int32_t RewardCount()
	{
		std::int32_t n = 1;
		if (g_lootCountEvery > 0 && g_floor > 0) {
			n += g_floor / g_lootCountEvery;
		}
		if (IsBossFloor()) {
			n += g_bossLootBonus;
		}
		return n;
	}

	float GateCost()
	{
		return g_runActive ? g_advanceCost : g_boardCost;
	}

	bool CanBoard()
	{
		if (!g_enabled || !DepsOk()) {
			return false;
		}
		if (!g_caveMode && g_requireAnchorage && !Anchorage::PlayerInSystem() && !g_runActive) {
			return false;
		}
		if (!g_caveMode && Anchorage::CurrentPhase() == Anchorage::Phase::kLockdown && !g_runActive) {
			return false;
		}
		if (g_caveMode && g_levels.empty()) {
			return false;
		}
		return Essence::Get(Essence::PlayerActor()) >= GateCost();
	}

	bool CanAdvance()
	{
		if (g_caveMode && CurrentHub()) {
			return g_enabled && g_runActive;   // a hub's gate is free and never locked
		}
		if (g_caveMode && g_hostilesAlive > 0 && g_spawnedFloor == g_floor) {
			return false;   // the floor's pack must be down first
		}
		return g_enabled && DepsOk() && g_runActive && Essence::Get(Essence::PlayerActor()) >= g_advanceCost;
	}

	bool CanClaimBloom()
	{
		if (!g_enabled || !g_runActive || g_bloomClaimed) {
			return false;
		}
		if (IsBloomFloor()) {
			return true;
		}
		if (!IsBossFloor()) {
			return false;
		}
		// Boss cache opens once the Riftling + Leviathan pads are down.
		for (const std::size_t i : { std::size_t{ 3 }, std::size_t{ 4 } }) {
			auto* ref = g_pads[i].Get();
			auto* actor = ref ? ref->As<RE::Actor>() : nullptr;
			if (actor && !actor->IsDead()) {
				return false;
			}
		}
		return true;
	}

	bool TryBoard()
	{
		if (!CanBoard()) {
			return false;
		}
		if (!SpendGate(g_boardCost)) {
			return false;
		}
		if (!g_runActive) {
			g_seed = RotationSeed();
			g_claims = 0;
			g_floor = 1;
			g_corruption = 0.0f;
			g_mapStability = 1.0f;
			g_runActive = true;
			RollFloor(0xB0ADu);
			g_dseStagePending = g_dseFloor;
		} else if (g_floor <= 0 || (g_caveMode && !CurrentLevel())) {
			g_floor = std::max(g_floor, 1);
			RollFloor(0xB0ADu);
			g_dseStagePending = g_dseFloor;
		}
		g_boarded = true;
		ApplyFloorLayout();
		SaveState();
		Notify();
		return true;
	}

	bool TryAdvance()
	{
		if (!CanAdvance()) {
			return false;
		}
		if (g_caveMode && CurrentHub()) {
			// Leaving a hub: on to the next floor (paid for on the way in).
			g_hub = -1;
		} else {
			if (!SpendGate(g_advanceCost)) {
				return false;
			}
			if (g_caveMode && g_hubEvery > 0 && !g_hubs.empty() && g_floor > 0 && g_floor % g_hubEvery == 0) {
				// Every g_hubEvery-th floor ends in a rest stop; hubs take turns.
				const auto n = static_cast<std::int32_t>(g_hubs.size());
				g_hub = (g_floor / g_hubEvery - 1) % n;
				if (!g_hubs[static_cast<std::size_t>(g_hub)].arrive) {
					g_hub = -1;   // hub cell missing (old plugin): carry on to the next floor
				} else {
					REX::INFO("[RiftDungeon] floor {} cleared -> hub {} ({})", g_floor, g_hub, g_hubs[static_cast<std::size_t>(g_hub)].stem);
					VmBridge::NotifyHud(std::format("Rift hub: {}", g_hubs[static_cast<std::size_t>(g_hub)].name).c_str());
					g_dseLeavePending = true;   // clear the floor behind
					SaveState();
					Notify();
					return true;
				}
			}
		}
		++g_floor;
		g_corruption = std::clamp(g_corruption + g_corruptionPerFloor, 0.0f, 1.0f);
		RollFloor(0xAD01u);
		QueueFloorTravel();
		Notify();
		return true;
	}

	bool RegenerateFloor()
	{
		if (!g_enabled || !g_runActive || g_floor <= 0) {
			return false;
		}
		g_mapStability = 0.75f;
		RollFloor(static_cast<std::uint32_t>(g_driftTimer * 1000.0f) ^ 0x51FEu);
		QueueFloorTravel();
		Notify();
		return true;
	}

	bool ReturnToStart()
	{
		if (!g_enabled || !g_runActive) {
			return false;
		}
		if (g_caveMode) {
			// Back to the cave mouth; the run and its floor stay, re-entering resumes.
			g_boarded = false;
			SaveState();
			Notify();
			return true;
		}
		g_floor = 0;
		g_encounter = Encounter::kNone;
		g_feature = Feature::kSongQuiet;
		g_floorGravity = 0.55f;
		g_theme = "Anchor Hub";
		g_mapStability = 1.0f;
		g_bloomClaimed = false;
		ApplyFloorLayout();
		SaveState();
		Notify();
		return true;
	}

	bool ExitToSpine()
	{
		if (!g_enabled) {
			return false;
		}
		// Leaving the pocket keeps the run seed so re-boarding resumes.
		g_boarded = false;
		SaveState();
		Notify();
		return true;
	}

	bool ClaimBloom()
	{
		if (!CanClaimBloom()) {
			return false;
		}
		// Loot / hatchling imprint is applied script-side from PickRewardItem
		// and optional Anchorage seed claim — do not burn Midwife gift here.
		g_bloomClaimed = true;
		SaveState();
		Notify();
		return true;
	}

	RE::TESObjectREFR* SpineMarker()
	{
		return g_spine.Get();
	}

	RE::TESObjectREFR* AnchorMarker()
	{
		return g_anchor.Get();
	}

	RE::TESObjectREFR* FloorSpawnMarker()
	{
		if (g_caveMode) {
			if (auto* hub = CurrentHub(); hub && hub->arrive) {
				return hub->arrive.Get();
			}
			auto* lv = CurrentLevel();
			return lv ? lv->spawn.Get() : nullptr;
		}
		return g_spawn.Get();
	}

	bool CaveMode()
	{
		return g_caveMode;
	}

	RE::TESObjectREFR* CaveArriveMarker()
	{
		return g_caveMode ? g_caveArrive.Get() : nullptr;
	}

	std::string CaveCellEditorID()
	{
		return g_caveMode ? g_caveCell : std::string{};
	}

	RE::TESForm* PickRewardItem()
	{
		auto pickTiered = [](RE::BGSListForm* a_list) -> RE::TESForm* {
			if (!a_list) {
				return nullptr;
			}
			std::vector<RE::TESForm*> live;
			for (auto* form : a_list->arrayOfForms) {
				if (form) {
					live.push_back(form);
				}
			}
			if (live.empty()) {
				return nullptr;
			}
			// Tier centre 0..1 along the weakest-first list.
			float centre = static_cast<float>(std::max(0, g_floor - 1)) * g_lootPerFloor +
			               g_corruption * g_lootPerCorruption;
			if (IsBossFloor()) {
				centre += g_lootBossBonus;
			}
			centre = std::clamp(centre, 0.0f, 1.0f);
			std::mt19937 local{ MixSeed(g_seed, g_floor, 0x1007u + g_claims * 0x9Fu) };
			std::normal_distribution<float> spread(centre, g_lootSpread);
			const float t = std::clamp(spread(local), 0.0f, 1.0f);
			const auto idx = static_cast<std::size_t>(
				std::lround(t * static_cast<float>(live.size() - 1)));
			return live[std::min(idx, live.size() - 1)];
		};
		++g_claims;
		SaveState();
		if (auto* item = pickTiered(g_rewardList)) {
			return item;
		}
		return pickTiered(g_sourceList);
	}
}
