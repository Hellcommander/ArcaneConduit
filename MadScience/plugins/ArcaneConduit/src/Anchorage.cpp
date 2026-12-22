#include "Anchorage.h"

#include "Audio.h"
#include "Config.h"
#include "Essence.h"
#include "VmBridge.h"
#include "Wetness.h"

#include "Util/FormLookup.h"
#include "Util/GalaxyStar.h"
#include "Util/Ini.h"
#include "Util/Jobs.h"
#include "Util/RefrSidecar.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValueInfo.h"
#include "RE/B/BGSInventoryItem.h"
#include "RE/B/BGSKeyword.h"
#include "RE/B/BGSListForm.h"
#include "RE/B/BGSLocation.h"
#include "RE/C/Calendar.h"
#include "RE/N/NiAVObject.h"
#include "RE/N/NiTransform.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESBoundObject.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <limits>
#include <random>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <nlohmann/json.hpp>

namespace ARC::Anchorage
{
	namespace
	{
		namespace fs = std::filesystem;

		bool        g_enabled{ true };
		float       g_daysPerPhase{ 1.0f };
		float       g_warpCost{ 25.0f };
		float       g_warpCostLockdown{ 80.0f };
		bool        g_warpDuringLockdown{ false };
		bool        g_requireStarborn{ true };
		std::string g_starbornKeyword{};
		std::string g_starbornPerkFilter{ "Starborn" };
		float       g_bloomRegen{ 1.6f };
		float       g_chaosRegen{ 2.2f };
		float       g_chaosInstability{ 18.0f };
		int         g_seedsPerBloom{ 2 };
		std::string g_keywordEditorID{ "KW_ChaosAnchorage" };
		std::string g_hullKeywordEditorID{ "KW_BiometalHull" };
		std::string g_levelAV{ "Arc_AV_BiometalLevel" };
		std::string g_markerEditorID{ "Arc_REFR_AnchorageWarp" };
		float       g_hatchlingLevel{ 1.0f };
		float       g_edgeInner{ 2800.0f };
		float       g_edgeOuter{ 3800.0f };
		float       g_edgeSwirl{ 1.8f };
		float       g_edgeTimeScale{ 0.55f };
		float       g_edgePull{ 14.0f };
		float       g_teethRadius{ 1400.0f };
		float       g_teethWidth{ 280.0f };
		float       g_teethPull{ 18.0f };
		int         g_teethCount{ 6 };
		int         g_salvagePerCycle{ 2 };
		int         g_auctionsPerCycle{ 1 };
		int         g_auctionCredits{ 2500 };
		float       g_choirHoldDays{ 0.25f };
		float       g_nodeDrift{ 0.55f };
		std::string g_salvageEditorID{ "Arc_REFR_SalvageWreck" };
		std::string g_seedEditorID{ "Arc_REFR_RiftSeed" };
		std::string g_auctionEditorID{ "Arc_REFR_AuctionBazaar" };
		std::string g_choirEditorID{ "Arc_REFR_ChoirVeins" };
		std::string g_sourceListEditorID{ "Arc_FLST_AnchorageSource" };

		constexpr RE::TESFormID kCreditsFormID{ 0x0000000F };
		std::mt19937 g_rng{ std::random_device{}() };

		RE::NiPoint3  g_lastShipPos{};
		bool          g_haveLastShip{ false };
		std::uint32_t g_edgeLoop{ 0 };

		int   g_harvestedThisBloom{ 0 };
		int   g_salvagedThisCycle{ 0 };
		int   g_auctionsThisCycle{ 0 };
		int   g_bloomGeneration{ -1 };
		bool  g_giftTaken{ false };
		bool  g_choirSungThisBloom{ false };
		float g_holdUntilDays{ 0.0f };
		std::unordered_set<std::uint32_t>        g_claimed;
		std::unordered_map<std::uint32_t, float> g_bonds;

		SFCF::RefrSidecar::BoundRefr g_salvage;
		SFCF::RefrSidecar::BoundRefr g_seed;
		SFCF::RefrSidecar::BoundRefr g_auction;
		SFCF::RefrSidecar::BoundRefr g_choir;

		Phase g_lastHudPhase{ static_cast<Phase>(-1) };
		bool  g_wasInSystem{ false };

		SFCF::RefrSidecar::BoundRefr g_marker;
		RE::BGSKeyword*              g_systemKeyword{ nullptr };
		RE::BGSKeyword*              g_hullKeyword{ nullptr };
		RE::ActorValueInfo*          g_levelInfo{ nullptr };
		RE::BGSListForm*             g_sourceList{ nullptr };

		bool g_loggedMissingCalendar{ false };

		// Star-map wander (see UpdateWander).
		constexpr int kNoGeneration = std::numeric_limits<int>::min();
		bool          g_wander{ true };
		float         g_wanderMin{ 0.0f };  // parsecs from Sol; 0 = default navigation band
		float         g_wanderMax{ 0.0f };
		std::string   g_starEditorID{ "Arc_Star_ChaosAnchorage" };
		std::uint32_t g_starFormID{ 0 };
		SFCF::Galaxy::StarLocation g_starLocation;
		bool          g_haveAuthored{ false };
		int           g_wanderGeneration{ kNoGeneration };
		std::chrono::steady_clock::time_point g_wanderRetryAt{};

		[[nodiscard]] fs::path StatePath()
		{
			if (const char* local = std::getenv("LOCALAPPDATA")) {
				return fs::path(local) / "ArcaneConduit" / "anchorage.json";
			}
			return fs::path("ArcaneConduit") / "anchorage.json";
		}

		void SaveState()
		{
			nlohmann::json doc;
			doc["v"] = 3;
			doc["giftTaken"] = g_giftTaken;
			doc["harvested"] = g_harvestedThisBloom;
			doc["salvaged"] = g_salvagedThisCycle;
			doc["auctions"] = g_auctionsThisCycle;
			doc["choirSung"] = g_choirSungThisBloom;
			doc["holdUntil"] = g_holdUntilDays;
			doc["bloomGen"] = g_bloomGeneration;
			doc["claimed"] = nlohmann::json::array();
			for (const auto id : g_claimed) {
				doc["claimed"].push_back(SFCF::RefrSidecar::ToHex(id));
			}
			doc["bonds"] = nlohmann::json::object();
			for (const auto& [id, bond] : g_bonds) {
				doc["bonds"][SFCF::RefrSidecar::ToHex(id)] = bond;
			}

			const auto path = StatePath();
			SFCF::Jobs::WriteText(path.string(), doc.dump(2));
		}

		void LoadState()
		{
			const auto path = StatePath();
			std::ifstream in(path);
			if (!in) {
				return;
			}
			try {
				nlohmann::json doc;
				in >> doc;
				g_giftTaken = doc.value("giftTaken", false);
				g_harvestedThisBloom = doc.value("harvested", 0);
				g_salvagedThisCycle = doc.value("salvaged", 0);
				g_auctionsThisCycle = doc.value("auctions", 0);
				g_choirSungThisBloom = doc.value("choirSung", false);
				g_holdUntilDays = doc.value("holdUntil", 0.0f);
				g_bloomGeneration = doc.value("bloomGen", -1);
				g_claimed.clear();
				if (doc.contains("claimed") && doc["claimed"].is_array()) {
					for (const auto& id : doc["claimed"]) {
						if (const auto formID = SFCF::RefrSidecar::FromJson(id); formID != 0) {
							g_claimed.insert(formID);
						}
					}
				}
				g_bonds.clear();
				if (doc.contains("bonds") && doc["bonds"].is_object()) {
					for (auto it = doc["bonds"].begin(); it != doc["bonds"].end(); ++it) {
						if (const auto formID = SFCF::RefrSidecar::Parse(it.key()); formID != 0) {
							g_bonds[formID] = it.value().get<float>();
						}
					}
				}
			} catch (const nlohmann::json::exception& e) {
				REX::WARN("[Anchorage] state parse failed: {}", e.what());
			}
		}

		[[nodiscard]] float DaysPassed()
		{
			if (auto* cal = RE::Calendar::GetSingleton()) {
				return cal->GetDaysPassedExact();
			}
			if (!g_loggedMissingCalendar) {
				g_loggedMissingCalendar = true;
				REX::WARN("[Anchorage] Calendar singleton missing; phases stay on Safe.");
			}
			return 0.0f;
		}

		[[nodiscard]] int BloomGeneration(float a_days)
		{
			const auto span = std::max(0.05f, g_daysPerPhase) * 4.0f;
			return static_cast<int>(std::floor(a_days / span));
		}

		void SyncBloomWindow()
		{
			const auto gen = BloomGeneration(DaysPassed());
			if (gen != g_bloomGeneration) {
				g_bloomGeneration = gen;
				g_harvestedThisBloom = 0;
				g_salvagedThisCycle = 0;
				g_auctionsThisCycle = 0;
				g_choirSungThisBloom = false;
				g_holdUntilDays = 0.0f;
				SaveState();
			}
		}

		[[nodiscard]] RE::TESObjectREFR* PlayerShip()
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player) {
				return nullptr;
			}
			if (auto* ship = player->GetSpaceship()) {
				return ship;
			}
			return player;
		}

		[[nodiscard]] RE::NiPoint3 Origin()
		{
			if (auto* marker = WarpMarker()) {
				return marker->GetPosition();
			}
			return { 0.0f, 0.0f, 512.0f };
		}

		[[nodiscard]] float PhaseSwirl()
		{
			switch (CurrentPhase()) {
			case Phase::kChaos:
				return g_edgeSwirl * 1.6f;
			case Phase::kLockdown:
				return g_edgeSwirl * 2.2f;
			case Phase::kBloom:
				return g_edgeSwirl * 1.15f;
			default:
				return g_edgeSwirl;
			}
		}

		[[nodiscard]] float TeethStrength()
		{
			switch (CurrentPhase()) {
			case Phase::kBloom:
				return 0.40f;
			case Phase::kChaos:
				return 1.00f;
			case Phase::kLockdown:
				return 1.35f;
			default:
				return 0.0f;
			}
		}

		void SnapBody(RE::TESObjectREFR* a_body, const RE::NiPoint3& a_pos)
		{
			if (!a_body) {
				return;
			}
			if (auto* actor = a_body->As<RE::Actor>()) {
				actor->SetPosition(a_pos, true);
			}
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (player && player != a_body && player->GetSpaceship() == a_body) {
				player->SetPosition(a_pos, true);
			}
		}

		void StopEdgeAudio()
		{
			Audio::Release(g_edgeLoop);
		}

		[[nodiscard]] RE::TESBoundObject* CreditsForm()
		{
			return SFCF::Forms::BoundByID(kCreditsFormID);
		}

		[[nodiscard]] int CountCredits(RE::TESObjectREFR* a_container)
		{
			auto* credits = CreditsForm();
			if (!a_container || !credits) {
				return 0;
			}
			int total = 0;
			a_container->ForEachInventoryItem([&](const RE::BGSInventoryItem& a_item) {
				if (a_item.object == credits || (a_item.object && a_item.object->IsCredits())) {
					for (const auto& stack : a_item.stacks) {
						total += static_cast<int>(stack.count);
					}
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return total;
		}

		bool SpendCredits(RE::TESObjectREFR* a_container, int a_count)
		{
			auto* credits = CreditsForm();
			if (!a_container || !credits || a_count <= 0) {
				return a_count <= 0;
			}
			if (CountCredits(a_container) < a_count) {
				return false;
			}
			std::uint32_t         handle = 0;
			RE::RemoveItemRequest req;
			req.object = credits;
			req.count = a_count;
			req.reason = RE::ITEM_TRANSFER_REASON::kScriptRemoveItem;
			a_container->RemoveItem(handle, req);
			return true;
		}

		[[nodiscard]] float BondForMode(int a_mode)
		{
			switch (a_mode) {
			case kClaimSalvage:
				return std::clamp(0.85f - 0.15f * static_cast<float>(g_salvagedThisCycle), 0.40f, 1.0f);
			case kClaimSeed:
				return std::clamp(0.55f + 0.40f * SeedQuality(), 0.40f, 1.0f);
			case kClaimGift:
				return 0.70f;
			case kClaimAuction:
				return 0.75f;
			default:
				return 0.70f;
			}
		}

		bool StampHatchling(RE::TESObjectREFR* a_ship, float a_bond)
		{
			if (!a_ship) {
				return false;
			}

			if (g_levelInfo) {
				a_ship->SetActorValue(*g_levelInfo, g_hatchlingLevel);
			}

			const auto id = static_cast<std::uint32_t>(a_ship->GetFormID());
			g_claimed.insert(id);
			g_bonds[id] = std::clamp(a_bond, 0.0f, 1.0f);
			SaveState();
			REX::INFO(
				"[Anchorage] hatchling claimed on {:#x} (rank Hatchling, level {:.0f}, bond {:.2f})",
				a_ship->GetFormID(),
				g_hatchlingLevel,
				a_bond);
			return true;
		}

		[[nodiscard]] float RemainPhaseDays()
		{
			const auto days = DaysPassed();
			if (g_holdUntilDays > days) {
				return g_holdUntilDays - days;
			}
			const auto span = std::max(0.05f, g_daysPerPhase);
			return span - std::fmod(days, span);
		}

		void MoveClaimRef(RE::TESObjectREFR* a_ref, const RE::NiPoint3& a_pos)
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

		[[nodiscard]] RE::NiPoint3 Polar(float a_radius, float a_offset, float a_z)
		{
			const auto  origin = Origin();
			const float ang = DaysPassed() * g_nodeDrift + a_offset;
			return {
				origin.x + a_radius * std::cos(ang),
				origin.y + a_radius * std::sin(ang),
				origin.z + a_z
			};
		}

		void DriftNodes()
		{
			if (g_nodeDrift <= 0.0f) {
				return;
			}
			MoveClaimRef(g_salvage.Get(), Polar(480.0f, 0.40f, 40.0f));
			MoveClaimRef(g_seed.Get(), Polar(400.0f, 2.10f, 80.0f));
			MoveClaimRef(g_auction.Get(), Polar(640.0f, 4.00f, 24.0f));
			MoveClaimRef(g_choir.Get(), Polar(720.0f, 1.20f, 60.0f));
		}

		void BindMarker(SFCF::RefrSidecar::BoundRefr& a_slot, const std::string& a_edid)
		{
			if (auto* ref = SFCF::Forms::ByEditorID<RE::TESObjectREFR>(a_edid)) {
				a_slot.Bind(ref);
			}
		}

		void NotifyPhaseHud()
		{
			const auto line = DescribeHud();
			if (!line.empty()) {
				(void)VmBridge::NotifyHud(line.c_str());
			}
		}

		// ---- Star-map wander ------------------------------------------------
		// The system does not stay put: each time a Lockdown ends (one full
		// four-phase cycle) it reappears somewhere else on the star map. The spot
		// is a pure function of the cycle number, so nothing is saved and every
		// load of the same save shows the same place. Planets, locations and
		// landing worlds hang off the system ID, not the position, and follow.

		[[nodiscard]] std::uint64_t Mix(std::uint64_t a_value) noexcept
		{
			a_value += 0x9E3779B97F4A7C15ull;
			a_value = (a_value ^ (a_value >> 30)) * 0xBF58476D1CE4E5B9ull;
			a_value = (a_value ^ (a_value >> 27)) * 0x94D049BB133111EBull;
			return a_value ^ (a_value >> 31);
		}

		[[nodiscard]] float Unit(std::uint64_t& a_state) noexcept
		{
			a_state = Mix(a_state);
			return static_cast<float>(a_state >> 40) / static_cast<float>(1ull << 24);
		}

		// Where the system sits during cycle `a_generation`, in parsecs from Sol.
		[[nodiscard]] RE::NiPoint3 WanderSpot(int a_generation)
		{
			// Alternate between separated bearings above Sol's plane. Each
			// segment is checked against Starfield.esm by check_anchorage_nav.py.
			const float lo = std::clamp(g_wanderMin > 0 ? g_wanderMin : 1.85f, 1.6f, 2.5f);
			const float hi = std::clamp(g_wanderMax > 0 ? g_wanderMax : 2.45f, lo, 2.5f);
			auto state = Mix(static_cast<std::uint64_t>(a_generation) ^ 0xC4A05A9C0FA61ull);
			constexpr float bearings[]{ 0.f, 135.f, 45.f, 225.f };
			const float angle = bearings[static_cast<unsigned>(a_generation) % 4] * .01745329252f;
			const float radius = lo + (hi - lo) * Unit(state);
			const float horizontal = radius * .894427191f;
			return { horizontal * std::cos(angle), horizontal * std::sin(angle), radius * .4472135955f };
		}

		void UpdateWander()
		{
			if (!g_starFormID) {
				return;
			}
			if (!g_starLocation.Ready()) {
				// Not found yet, or the game rebuilt its galaxy data: a rebuilt
				// component holds the authored position again.
				g_haveAuthored = false;
				g_wanderGeneration = kNoGeneration;
				const auto now = std::chrono::steady_clock::now();
				if (!g_starLocation.Searching() && now >= g_wanderRetryAt) {
					// The component appears a little after data load; keep trying, then back off.
					g_wanderRetryAt = now + std::chrono::seconds(g_starLocation.Misses() < 6 ? 5 : 120);
					g_starLocation.Find(g_starFormID);
				}
				return;
			}
			if (!g_haveAuthored) {
				const auto authored = g_starLocation.Get();
				if (!authored) {
					return;
				}
				g_haveAuthored = true;
				REX::INFO(
					"[Anchorage] star-map position as authored: ({:.1f}, {:.1f}, {:.1f}) parsecs, {:.1f} from Sol",
					authored->x, authored->y, authored->z, authored->Length());
			}

			const int generation = g_wander ? BloomGeneration(DaysPassed()) : 0;
			if (generation == g_wanderGeneration) {
				return;
			}
			const auto spot = g_wander ? WanderSpot(generation) : RE::NiPoint3{ 1.8f, 0.f, 1.f };
			if (!g_starLocation.Set(spot)) {
				return;
			}
			const bool first = g_wanderGeneration == kNoGeneration;
			g_wanderGeneration = generation;
			REX::INFO(
				"[Anchorage] cycle {}: system moved to ({:.1f}, {:.1f}, {:.1f}) parsecs, {:.1f} from Sol",
				generation, spot.x, spot.y, spot.z, spot.Length());
			if (!first && g_wasInSystem) {
				(void)VmBridge::NotifyHud("The Anchorage has slipped its moorings. The stars outside are not the ones you arrived under.");
			}
		}
	}

	void Load()
	{
		const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
		if (!ini.Exists()) {
			return;
		}

		g_enabled = ini.GetBool("Anchorage", "bEnabled", g_enabled);
		g_daysPerPhase = ini.GetFloat("Anchorage", "fDaysPerPhase", g_daysPerPhase);
		g_warpCost = ini.GetFloat("Anchorage", "fWarpCost", g_warpCost);
		g_warpCostLockdown = ini.GetFloat("Anchorage", "fWarpCostLockdown", g_warpCostLockdown);
		g_warpDuringLockdown = ini.GetBool("Anchorage", "bWarpDuringLockdown", g_warpDuringLockdown);
		g_requireStarborn = ini.GetBool("Anchorage", "bRequireStarborn", g_requireStarborn);
		g_starbornKeyword = ini.GetString("Anchorage", "sStarbornKeyword", g_starbornKeyword);
		g_starbornPerkFilter = ini.GetString("Anchorage", "sStarbornPerkFilter", g_starbornPerkFilter);
		g_bloomRegen = ini.GetFloat("Anchorage", "fBloomRegenMult", g_bloomRegen);
		g_chaosRegen = ini.GetFloat("Anchorage", "fChaosRegenMult", g_chaosRegen);
		g_chaosInstability = ini.GetFloat("Anchorage", "fChaosInstabilityPercent", g_chaosInstability);
		g_seedsPerBloom = static_cast<int>(ini.GetUInt("Anchorage", "uSeedsPerBloom", static_cast<std::uint32_t>(g_seedsPerBloom)));
		g_keywordEditorID = ini.GetString("Anchorage", "sSystemKeyword", g_keywordEditorID);
		g_hullKeywordEditorID = ini.GetString("Anchorage", "sHullKeyword", g_hullKeywordEditorID);
		g_levelAV = ini.GetString("Anchorage", "sLevelActorValue", g_levelAV);
		g_markerEditorID = ini.GetString("Anchorage", "sWarpMarker", g_markerEditorID);
		g_hatchlingLevel = ini.GetFloat("Anchorage", "fHatchlingLevel", g_hatchlingLevel);
		g_edgeInner = ini.GetFloat("Anchorage", "fEdgeInnerRadius", g_edgeInner);
		g_edgeOuter = ini.GetFloat("Anchorage", "fEdgeOuterRadius", g_edgeOuter);
		g_edgeSwirl = ini.GetFloat("Anchorage", "fEdgeSwirl", g_edgeSwirl);
		g_edgeTimeScale = ini.GetFloat("Anchorage", "fEdgeTimeScale", g_edgeTimeScale);
		g_edgePull = ini.GetFloat("Anchorage", "fEdgePull", g_edgePull);
		g_teethRadius = ini.GetFloat("Anchorage", "fTeethRadius", g_teethRadius);
		g_teethWidth = ini.GetFloat("Anchorage", "fTeethWidth", g_teethWidth);
		g_teethPull = ini.GetFloat("Anchorage", "fTeethPull", g_teethPull);
		g_teethCount = static_cast<int>(ini.GetUInt("Anchorage", "uTeethCount", static_cast<std::uint32_t>(g_teethCount)));
		g_salvagePerCycle = static_cast<int>(ini.GetUInt("Anchorage", "uSalvagePerCycle", static_cast<std::uint32_t>(g_salvagePerCycle)));
		g_auctionsPerCycle = static_cast<int>(ini.GetUInt("Anchorage", "uAuctionsPerCycle", static_cast<std::uint32_t>(g_auctionsPerCycle)));
		g_auctionCredits = static_cast<int>(ini.GetUInt("Anchorage", "uAuctionCredits", static_cast<std::uint32_t>(g_auctionCredits)));
		g_choirHoldDays = ini.GetFloat("Anchorage", "fChoirHoldDays", g_choirHoldDays);
		g_nodeDrift = ini.GetFloat("Anchorage", "fNodeDrift", g_nodeDrift);
		g_salvageEditorID = ini.GetString("Anchorage", "sSalvageMarker", g_salvageEditorID);
		g_seedEditorID = ini.GetString("Anchorage", "sSeedMarker", g_seedEditorID);
		g_auctionEditorID = ini.GetString("Anchorage", "sAuctionMarker", g_auctionEditorID);
		g_choirEditorID = ini.GetString("Anchorage", "sChoirMarker", g_choirEditorID);
		g_sourceListEditorID = ini.GetString("Anchorage", "sSourceList", g_sourceListEditorID);
		g_wander = ini.GetBool("Anchorage", "bWander", g_wander);
		g_wanderMin = std::max(0.0f, ini.GetFloat("Anchorage", "fWanderMinParsecs", g_wanderMin));
		g_wanderMax = std::max(0.0f, ini.GetFloat("Anchorage", "fWanderMaxParsecs", g_wanderMax));
		g_starEditorID = ini.GetString("Anchorage", "sStar", g_starEditorID);

		g_daysPerPhase = std::max(0.05f, g_daysPerPhase);
		g_warpCost = std::max(0.0f, g_warpCost);
		g_warpCostLockdown = std::max(g_warpCost, g_warpCostLockdown);
		g_bloomRegen = std::max(0.0f, g_bloomRegen);
		g_chaosRegen = std::max(0.0f, g_chaosRegen);
		g_chaosInstability = std::max(0.0f, g_chaosInstability);
		if (g_seedsPerBloom < 1) {
			g_seedsPerBloom = 1;
		}
		g_hatchlingLevel = std::max(1.0f, g_hatchlingLevel);
		g_edgeInner = std::max(400.0f, g_edgeInner);
		g_edgeOuter = std::max(g_edgeInner + 200.0f, g_edgeOuter);
		g_edgeSwirl = std::max(0.0f, g_edgeSwirl);
		g_edgeTimeScale = std::clamp(g_edgeTimeScale, 0.15f, 1.0f);
		g_edgePull = std::max(0.0f, g_edgePull);
		g_teethRadius = std::max(200.0f, g_teethRadius);
		g_teethWidth = std::max(40.0f, g_teethWidth);
		g_teethPull = std::max(0.0f, g_teethPull);
		if (g_teethCount < 3) {
			g_teethCount = 3;
		}
		if (g_salvagePerCycle < 1) {
			g_salvagePerCycle = 1;
		}
		if (g_auctionsPerCycle < 1) {
			g_auctionsPerCycle = 1;
		}
		if (g_auctionCredits < 0) {
			g_auctionCredits = 0;
		}
		g_choirHoldDays = std::clamp(g_choirHoldDays, 0.0f, g_daysPerPhase);
		g_nodeDrift = std::max(0.0f, g_nodeDrift);

		LoadState();
	}

	void Init()
	{
		g_marker.Bind(SFCF::Forms::ByEditorID<RE::TESObjectREFR>(g_markerEditorID));
		g_systemKeyword = SFCF::Forms::ByEditorID<RE::BGSKeyword>(g_keywordEditorID);
		g_hullKeyword = SFCF::Forms::ByEditorID<RE::BGSKeyword>(g_hullKeywordEditorID);
		g_levelInfo = SFCF::Forms::ByEditorID<RE::ActorValueInfo>(g_levelAV);
		g_sourceList = SFCF::Forms::ByEditorID<RE::BGSListForm>(g_sourceListEditorID);
		BindMarker(g_salvage, g_salvageEditorID);
		BindMarker(g_seed, g_seedEditorID);
		BindMarker(g_auction, g_auctionEditorID);
		BindMarker(g_choir, g_choirEditorID);

		if (!g_marker) {
			REX::WARN("[Anchorage] warp marker '{}' missing — rift warp MoveTo will fail.", g_markerEditorID);
		}
		if (!g_systemKeyword) {
			REX::WARN("[Anchorage] system keyword '{}' missing — in-system checks stay false.", g_keywordEditorID);
		}
		if (!g_hullKeyword) {
			REX::WARN("[Anchorage] hull keyword '{}' missing — imprint still records a claim.", g_hullKeywordEditorID);
		}
		if (!g_sourceList) {
			REX::WARN("[Anchorage] source catalog '{}' missing — salvage/auction loot stays empty.", g_sourceListEditorID);
		}
		if (auto* star = SFCF::Forms::ByEditorID(g_starEditorID)) {
			g_starFormID = star->GetFormID();
		} else if (g_wander) {
			REX::WARN("[Anchorage] star '{}' missing — the system stays where it was authored.", g_starEditorID);
		}

		REX::INFO(
			"[Anchorage] enabled={} days/phase={:.2f} warpCost={:.1f} edge={:.0f}-{:.0f} teeth={:.0f}",
			g_enabled, g_daysPerPhase, g_warpCost, g_edgeInner, g_edgeOuter, g_teethRadius);
	}

	// The edge curtain and the Gravity Teeth are laid out in the coordinates of
	// the system's space cell (the one the warp marker stands in). The planets'
	// locations carry the system keyword too, so PlayerInSystem() is also true
	// on a planet surface, whose coordinates are unrelated: a player who arrived
	// on Foldwake 4 km from that world's origin was "outside the outer wall" and
	// got folded 900 m sideways and 100 m up within seconds (bot run
	// pad_check_20261205-000323). Space-only effects ask this instead.
	static bool PlayerInSystemSpace()
	{
		if (!PlayerInSystem()) {
			return false;
		}
		auto* marker = WarpMarker();
		if (!marker || !marker->parentCell) {
			return true;  // no marker to compare with: behave as before
		}
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player) {
			return false;
		}
		if (player->parentCell == marker->parentCell) {
			return true;
		}
		auto* ship = player->GetSpaceship();
		return ship && ship->parentCell == marker->parentCell;
	}

	void Update(float a_seconds)
	{
		if (!g_enabled) {
			StopEdgeAudio();
			g_wasInSystem = false;
			return;
		}
		SyncBloomWindow();
		UpdateWander();

		const bool inSystem = PlayerInSystem();
		if (inSystem && !PlayerInSystemSpace()) {
			// On a planet or inside a station of the system: phase HUD only.
			const auto phase = CurrentPhase();
			if (!g_wasInSystem || phase != g_lastHudPhase) {
				NotifyPhaseHud();
				g_lastHudPhase = phase;
			}
			g_wasInSystem = true;
			g_haveLastShip = false;
			StopEdgeAudio();
			return;
		}
		if (a_seconds <= 0.0f || !inSystem) {
			g_haveLastShip = false;
			g_wasInSystem = false;
			StopEdgeAudio();
			return;
		}

		DriftNodes();

		const auto phase = CurrentPhase();
		if (!g_wasInSystem || phase != g_lastHudPhase) {
			NotifyPhaseHud();
			g_lastHudPhase = phase;
		}
		g_wasInSystem = true;

		auto* body = PlayerShip();
		if (!body) {
			return;
		}

		auto         pos = body->GetPosition();
		RE::NiPoint3 dir{ 0.0f, 0.0f, 0.0f };
		float        speed = 0.0f;
		if (g_haveLastShip) {
			dir = pos - g_lastShipPos;
			const float dist = dir.Length();
			speed = dist / std::max(a_seconds, 0.0001f);
			if (dist > 0.01f) {
				dir = dir * (1.0f / dist);
			}
		}

		const float intensity = EdgeIntensity(pos);
		const float teeth = TeethIntensity(pos);
		TeethWarp(pos, dir, speed, a_seconds);
		const bool folded = EdgeWarp(pos, dir, speed, a_seconds);
		if (!folded && (intensity > 0.0f || teeth > 0.0f) && speed > 0.01f) {
			pos = pos + (dir * (speed * a_seconds));
		}

		if (folded || intensity > 0.0f || teeth > 0.0f) {
			SnapBody(body, pos);
		}

		if (intensity > 0.05f) {
			if (!g_edgeLoop) {
				g_edgeLoop = Audio::Play("rift_loop", pos, true);
			} else {
				Audio::Move(g_edgeLoop, pos);
			}
		} else {
			StopEdgeAudio();
		}

		g_lastShipPos = pos;
		g_haveLastShip = true;
	}

	bool Enabled()
	{
		return g_enabled && Config::Get().Enabled();
	}

	Phase CurrentPhase()
	{
		SyncBloomWindow();
		if (g_holdUntilDays > DaysPassed()) {
			return Phase::kBloom;
		}
		const auto span = std::max(0.05f, g_daysPerPhase);
		const auto slot = static_cast<int>(std::floor(std::fmod(DaysPassed() / span, 4.0f)));
		switch (slot) {
		case 1:
			return Phase::kBloom;
		case 2:
			return Phase::kChaos;
		case 3:
			return Phase::kLockdown;
		default:
			return Phase::kSafe;
		}
	}

	float SecondsUntilNextPhase()
	{
		float scale = 1.0f;
		if (auto* cal = RE::Calendar::GetSingleton()) {
			scale = std::max(0.01f, cal->GetTimeScale());
		}
		return RemainPhaseDays() * 24.0f * 3600.0f / scale;
	}

	bool PlayerInSystem()
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player || !g_systemKeyword) {
			return false;
		}
		if (auto* loc = player->GetCurrentLocation()) {
			if (loc->HasKeyword(g_systemKeyword)) {
				return true;
			}
		}
		if (auto* ship = player->GetSpaceship()) {
			if (auto* loc = ship->GetCurrentLocation()) {
				return loc->HasKeyword(g_systemKeyword);
			}
		}
		return false;
	}

	float RegenBonus()
	{
		if (!Enabled() || !PlayerInSystem()) {
			return 1.0f;
		}
		switch (CurrentPhase()) {
		case Phase::kBloom:
			return g_bloomRegen;
		case Phase::kChaos:
			return g_chaosRegen;
		case Phase::kLockdown:
			return 0.35f;
		default:
			return 1.0f;
		}
	}

	float InstabilityExtra()
	{
		if (!Enabled() || !PlayerInSystem()) {
			return 0.0f;
		}
		if (CurrentPhase() == Phase::kChaos) {
			return g_chaosInstability;
		}
		if (CurrentPhase() == Phase::kLockdown) {
			return g_chaosInstability * 0.5f;
		}
		return 0.0f;
	}

	bool IsStarborn(RE::Actor* a_actor)
	{
		if (!a_actor) {
			return false;
		}
		if (!g_requireStarborn) {
			return true;
		}
		// New universes need no matching perk name. First-universe power
		// ranks are ArtifactPower_*_Rank, not NPC_Starborn_*.
		if (auto* times = RE::TESForm::LookupByID<RE::ActorValueInfo>(0x219529);
		    times && a_actor->GetActorValue(*times) >= 1.f) {
			return true;
		}
		if (!g_starbornKeyword.empty()) {
			if (auto* kw = SFCF::Forms::ByEditorID<RE::BGSKeyword>(g_starbornKeyword);
			    kw && a_actor->HasKeyword(kw)) {
				return true;
			}
		}
		// Same rule ShipWeaponPowers uses for its Starborn pilot gate: any
		// perk whose EDID contains one of the comma-separated filter words.
		if (!a_actor->perks || !a_actor->perks->perkRanks) {
			return false;
		}
		auto fold = [](std::string_view a_s) {
			std::string out{ a_s };
			for (auto& c : out) {
				c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			}
			return out;
		};
		std::vector<std::string> words;
		for (std::size_t start = 0; start <= g_starbornPerkFilter.size();) {
			const auto comma = g_starbornPerkFilter.find(',', start);
			const auto end = comma == std::string::npos ? g_starbornPerkFilter.size() : comma;
			auto word = fold(std::string_view{ g_starbornPerkFilter }.substr(start, end - start));
			std::erase_if(word, [](unsigned char c) { return std::isspace(c) != 0; });
			if (!word.empty()) {
				words.push_back(std::move(word));
			}
			start = end + 1;
		}
		for (const auto& entry : *a_actor->perks->perkRanks) {
			if (entry.perk && entry.perk->GetFormID() == 0x25E19C) {
				return true;  // Anti-Gravity Field, even when EditorIDs are stripped
			}
			const char* edid = entry.perk ? entry.perk->GetFormEditorID() : nullptr;
			if (!edid || !edid[0]) {
				continue;
			}
			const auto folded = fold(edid);
			if (folded.starts_with("artifactpower_") && folded.ends_with("_rank")) {
				return true;
			}
			for (const auto& word : words) {
				if (folded.find(word) != std::string::npos) {
					return true;
				}
			}
		}
		return false;
	}

	bool CanRiftWarp()
	{
		if (!Enabled()) {
			return false;
		}
		if (!PlayerInSystem() && !IsStarborn(RE::PlayerCharacter::GetSingleton())) {
			return false;
		}
		if (CurrentPhase() == Phase::kLockdown && !g_warpDuringLockdown && !PlayerInSystem()) {
			return false;
		}
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player) {
			return false;
		}
		return Essence::Get(player) >= WarpCost();
	}

	float WarpCost()
	{
		if (CurrentPhase() == Phase::kLockdown && !PlayerInSystem()) {
			return g_warpCostLockdown;
		}
		return g_warpCost;
	}

	bool TryRiftWarp()
	{
		if (!WarpMarker() || !CanRiftWarp()) {
			return false;
		}
		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player || !Essence::Spend(player, WarpCost())) {
			return false;
		}
		REX::INFO("[Anchorage] rift warp spent {:.1f} essence (phase {})", WarpCost(), PhaseName(CurrentPhase()));
		return true;
	}

	RE::TESObjectREFR* WarpMarker()
	{
		if (auto* marker = g_marker.Get()) {
			return marker;
		}
		g_marker.Bind(SFCF::Forms::ByEditorID<RE::TESObjectREFR>(g_markerEditorID));
		return g_marker.Get();
	}

	bool CanChoirSing()
	{
		if (!Enabled() || !PlayerInSystem()) {
			return false;
		}
		SyncBloomWindow();
		return CurrentPhase() == Phase::kBloom && !g_choirSungThisBloom;
	}

	bool TryChoirSing()
	{
		if (!CanChoirSing()) {
			return false;
		}
		g_choirSungThisBloom = true;
		g_holdUntilDays = DaysPassed() + g_choirHoldDays;
		if (g_harvestedThisBloom > 0) {
			--g_harvestedThisBloom;
		}
		SaveState();
		NotifyPhaseHud();
		REX::INFO("[Anchorage] Choir of Veins held Bloom for {:.2f} days", g_choirHoldDays);
		return true;
	}

	bool CanClaim(int a_mode)
	{
		if (a_mode == kClaimChoir) {
			return CanChoirSing();
		}
		if (!Enabled() || !PlayerInSystem()) {
			return false;
		}
		if (CurrentPhase() == Phase::kLockdown) {
			return false;
		}
		SyncBloomWindow();
		switch (a_mode) {
		case kClaimSalvage:
			return (CurrentPhase() == Phase::kSafe || CurrentPhase() == Phase::kBloom) &&
			       g_salvagedThisCycle < g_salvagePerCycle;
		case kClaimSeed:
			return CurrentPhase() == Phase::kBloom && g_harvestedThisBloom < g_seedsPerBloom;
		case kClaimGift:
			return !g_giftTaken;
		case kClaimAuction:
			return g_auctionsThisCycle < g_auctionsPerCycle;
		default:
			return false;
		}
	}

	bool ClaimHatchling(int a_mode)
	{
		if (a_mode == kClaimChoir) {
			return TryChoirSing();
		}
		if (!CanClaim(a_mode)) {
			return false;
		}
		if (a_mode == kClaimAuction) {
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player || !SpendCredits(player, AuctionCost())) {
				return false;
			}
		}
		const float bond = BondForMode(a_mode);
		auto*       ship = PlayerShip();
		if (!StampHatchling(ship, bond)) {
			return false;
		}
		if (a_mode == kClaimSeed) {
			++g_harvestedThisBloom;
		} else if (a_mode == kClaimGift) {
			g_giftTaken = true;
		} else if (a_mode == kClaimSalvage) {
			++g_salvagedThisCycle;
		} else if (a_mode == kClaimAuction) {
			++g_auctionsThisCycle;
		}
		SaveState();
		return true;
	}

	bool IsClaimed(RE::TESObjectREFR* a_ship)
	{
		if (!a_ship) {
			return false;
		}
		return g_claimed.contains(static_cast<std::uint32_t>(a_ship->GetFormID()));
	}

	RE::BGSKeyword* HullKeyword()
	{
		if (!g_hullKeyword) {
			g_hullKeyword = SFCF::Forms::ByEditorID<RE::BGSKeyword>(g_hullKeywordEditorID);
		}
		return g_hullKeyword;
	}

	int SeedsLeftThisBloom()
	{
		SyncBloomWindow();
		return std::max(0, g_seedsPerBloom - g_harvestedThisBloom);
	}

	float SeedQuality()
	{
		if (CurrentPhase() != Phase::kBloom) {
			return 0.0f;
		}
		const auto left = static_cast<float>(SeedsLeftThisBloom());
		const auto total = static_cast<float>(std::max(1, g_seedsPerBloom));
		const auto timeLeft = std::clamp(RemainPhaseDays() / std::max(0.05f, g_daysPerPhase), 0.0f, 1.0f);
		return (left / total) * (0.45f + 0.55f * timeLeft);
	}

	float Bonding()
	{
		auto* ship = PlayerShip();
		if (!ship) {
			return 0.0f;
		}
		const auto id = static_cast<std::uint32_t>(ship->GetFormID());
		if (const auto it = g_bonds.find(id); it != g_bonds.end()) {
			return it->second;
		}
		return IsClaimed(ship) ? 0.70f : 0.0f;
	}

	int AuctionCost()
	{
		return g_auctionCredits * (1 + g_auctionsThisCycle);
	}

	int PlayerCredits()
	{
		auto* player = RE::PlayerCharacter::GetSingleton();
		return player ? CountCredits(player) : 0;
	}

	std::string DescribeHud()
	{
		if (!Enabled()) {
			return {};
		}
		const auto hours = RemainPhaseDays() * 24.0f;
		auto line = std::format(
			"Anchorage: {} · {:.0f}h left · seeds {}/{} · bond {:.0f}%",
			PhaseName(CurrentPhase()),
			hours,
			SeedsLeftThisBloom(),
			g_seedsPerBloom,
			Bonding() * 100.0f);
		if (const float wet = Wetness::Of(Essence::PlayerActor()); wet > 0.08f) {
			line += std::format(" · wet {:.0f}%", wet * 100.0f);
		}
		if (auto spot = g_starLocation.Get(); spot && g_wanderGeneration != kNoGeneration) {
			line += std::format(" | {:.1f} ly from Sol | cycle {}", spot->Length() * 3.26156f, g_wanderGeneration);
		}
		return line;
	}

	RE::TESForm* PickSourceItem()
	{
		if (!g_sourceList) {
			g_sourceList = SFCF::Forms::ByEditorID<RE::BGSListForm>(g_sourceListEditorID);
		}
		if (!g_sourceList || g_sourceList->arrayOfForms.empty()) {
			return nullptr;
		}
		std::vector<RE::TESForm*> live;
		live.reserve(g_sourceList->arrayOfForms.size());
		for (auto* form : g_sourceList->arrayOfForms) {
			if (form) {
				live.push_back(form);
			}
		}
		if (live.empty()) {
			return nullptr;
		}
		std::uniform_int_distribution<std::size_t> pick(0, live.size() - 1);
		return live[pick(g_rng)];
	}

	float EdgeIntensity(const RE::NiPoint3& a_pos)
	{
		if (!Enabled() || !PlayerInSystemSpace()) {
			return 0.0f;
		}
		const auto  origin = Origin();
		const float r = (a_pos - origin).Length();
		if (r <= g_edgeInner) {
			return 0.0f;
		}
		const float span = std::max(1.0f, g_edgeOuter - g_edgeInner);
		return std::clamp((r - g_edgeInner) / span, 0.0f, 1.0f);
	}

	bool EdgeWarp(RE::NiPoint3& a_pos, RE::NiPoint3& a_dir, float& a_speed, float a_seconds)
	{
		if (!Enabled() || !PlayerInSystemSpace() || a_seconds <= 0.0f) {
			return false;
		}

		const auto  origin = Origin();
		auto        radial = a_pos - origin;
		const float r = radial.Length();
		if (r <= g_edgeInner) {
			return false;
		}

		if (r > 0.01f) {
			radial = radial * (1.0f / r);
		} else {
			radial = { 1.0f, 0.0f, 0.0f };
		}

		const float intensity = std::clamp((r - g_edgeInner) / std::max(1.0f, g_edgeOuter - g_edgeInner), 0.0f, 1.2f);
		const float swirl = PhaseSwirl() * intensity;

		RE::NiPoint3 tangent{ -radial.y, radial.x, 0.0f };
		if (tangent.Unitize() <= 0.0f) {
			tangent = { 0.0f, 1.0f, 0.0f };
		}

		a_speed *= std::lerp(1.0f, g_edgeTimeScale, std::min(intensity, 1.0f));

		RE::NiPoint3 vel = a_dir * a_speed;
		const float  outbound = vel.x * radial.x + vel.y * radial.y + vel.z * radial.z;
		if (outbound > 0.0f) {
			vel = vel - (radial * (outbound * (0.55f + 0.45f * std::min(intensity, 1.0f))));
		}
		vel = vel + (tangent * (swirl * 180.0f * a_seconds));
		vel = vel - (radial * (g_edgePull * intensity * a_seconds * 40.0f));

		a_speed = vel.Length();
		if (a_speed > 0.01f) {
			a_dir = vel * (1.0f / a_speed);
		}

		if (r >= g_edgeOuter) {
			a_pos = origin + (radial * (g_edgeInner + (g_edgeOuter - g_edgeInner) * 0.35f));
			if (outbound > 0.0f) {
				a_dir = a_dir - (radial * 2.0f * std::max(0.0f, a_dir.x * radial.x + a_dir.y * radial.y + a_dir.z * radial.z));
				if (a_dir.Unitize() <= 0.0f) {
					a_dir = tangent;
				}
			}
			return true;
		}
		return false;
	}

	float TeethIntensity(const RE::NiPoint3& a_pos)
	{
		if (!Enabled() || !PlayerInSystemSpace() || TeethStrength() <= 0.0f) {
			return 0.0f;
		}
		const auto  origin = Origin();
		const float dx = a_pos.x - origin.x;
		const float dy = a_pos.y - origin.y;
		const float r = std::sqrt(dx * dx + dy * dy);
		const float dist = std::abs(r - g_teethRadius);
		if (dist >= g_teethWidth) {
			return 0.0f;
		}
		return (1.0f - dist / g_teethWidth) * TeethStrength();
	}

	void TeethWarp(RE::NiPoint3& a_pos, RE::NiPoint3& a_dir, float& a_speed, float a_seconds)
	{
		if (!Enabled() || !PlayerInSystemSpace() || a_seconds <= 0.0f) {
			return;
		}
		const float strength = TeethStrength();
		if (strength <= 0.0f) {
			return;
		}

		const auto  origin = Origin();
		const float dx = a_pos.x - origin.x;
		const float dy = a_pos.y - origin.y;
		const float r = std::sqrt(dx * dx + dy * dy);
		if (r < 1.0f) {
			return;
		}
		const float dist = std::abs(r - g_teethRadius);
		if (dist >= g_teethWidth) {
			return;
		}

		const float band = 1.0f - dist / g_teethWidth;
		const float slice = 6.2831853f / static_cast<float>(g_teethCount);
		const float ang = std::atan2(dy, dx);
		const float wellAng = std::round(ang / slice) * slice;
		RE::NiPoint3 well{
			origin.x + std::cos(wellAng) * g_teethRadius,
			origin.y + std::sin(wellAng) * g_teethRadius,
			a_pos.z
		};

		auto pull = well - a_pos;
		if (pull.Unitize() <= 0.0f) {
			return;
		}

		RE::NiPoint3 vel = a_dir * a_speed;
		vel = vel + (pull * (g_teethPull * strength * band * a_seconds * 40.0f));
		RE::NiPoint3 tangent{ -pull.y, pull.x, 0.0f };
		if (tangent.Unitize() > 0.0f) {
			vel = vel + (tangent * (g_teethPull * strength * band * a_seconds * 12.0f));
		}

		a_speed = vel.Length();
		if (a_speed > 0.01f) {
			a_dir = vel * (1.0f / a_speed);
		}
	}
}
