#include "Transcendence.h"

#include "REX/LOG.h"

#include <Windows.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <unordered_map>
#include <vector>

#include <nlohmann/json.hpp>

namespace SWP::Transcendence
{
	namespace
	{
		namespace fs = std::filesystem;

		std::mutex                              g_mutex;
		std::unordered_map<std::string, HullDef> g_hulls;
		std::unordered_map<std::string, ArmorLayoutDef> g_armorLayouts;
		bool                                    g_loaded{ false };

		[[nodiscard]] fs::path PluginDir()
		{
			HMODULE   mod{ nullptr };
			wchar_t   buffer[MAX_PATH]{};
			const auto flags =
				GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT;
			static int anchor = 0;
			if (::GetModuleHandleExW(flags, reinterpret_cast<LPCWSTR>(&anchor), &mod) && mod) {
				const auto len = ::GetModuleFileNameW(mod, buffer, MAX_PATH);
				if (len > 0 && len < MAX_PATH) {
					return fs::path(std::wstring(buffer, static_cast<std::size_t>(len))).parent_path();
				}
			}
			return {};
		}

		[[nodiscard]] fs::path GameRoot()
		{
			wchar_t path[MAX_PATH]{};
			const auto n = ::GetModuleFileNameW(nullptr, path, MAX_PATH);
			if (n == 0 || n >= MAX_PATH) {
				return {};
			}
			return fs::path(std::wstring(path, static_cast<std::size_t>(n))).parent_path();
		}

		[[nodiscard]] bool KitHas(const nlohmann::json& a_ship, std::initializer_list<const char*> a_tokens)
		{
			if (!a_ship.contains("combatKit") || !a_ship["combatKit"].is_array()) {
				return false;
			}
			for (const auto& key : a_ship["combatKit"]) {
				if (!key.is_string()) {
					continue;
				}
				const auto s = key.get<std::string>();
				for (const auto* token : a_tokens) {
					if (s == token) {
						return true;
					}
				}
			}
			return false;
		}

		[[nodiscard]] std::string OrganString(const nlohmann::json& a_organs, const char* a_key, const char* a_field)
		{
			if (!a_organs.contains(a_key) || !a_organs[a_key].is_object()) {
				return {};
			}
			return a_organs[a_key].value(a_field, std::string{});
		}

		[[nodiscard]] int OrganInt(const nlohmann::json& a_organs, const char* a_key, const char* a_field, int a_fallback)
		{
			if (!a_organs.contains(a_key) || !a_organs[a_key].is_object()) {
				return a_fallback;
			}
			return a_organs[a_key].value(a_field, a_fallback);
		}

		void ParseShip(const nlohmann::json& a_ship)
		{
			const auto id = a_ship.value("id", std::string{});
			if (id.empty()) {
				return;
			}

			HullDef hull{};
			hull.id = id;
			hull.family = a_ship.value("family", std::string{});
			hull.variant = a_ship.value("variant", std::string{});
			hull.weaponDamageMult = a_ship.value("weaponDamageMult", 1.0f);

			const auto organs = a_ship.contains("organs") && a_ship["organs"].is_object() ?
				a_ship["organs"] :
				nlohmann::json::object();
			hull.droneId = OrganString(organs, "eggChamber", "droneId");
			if (hull.droneId.empty()) {
				hull.droneId = OrganString(organs, "cargoMaw", "droneId");
			}
			if (hull.droneId.empty()) {
				hull.droneId = OrganString(organs, "broodPouch", "droneId");
			}
			if (hull.droneId.empty()) {
				hull.droneId = OrganString(organs, "broodPockets", "droneId");
			}

			hull.eggCapacity = OrganInt(organs, "eggChamber", "capacity", 0);
			if (hull.eggCapacity <= 0) {
				hull.eggCapacity = OrganInt(organs, "cargoMaw", "capacity", 0);
			}
			if (hull.eggCapacity <= 0) {
				hull.eggCapacity = OrganInt(organs, "broodPouch", "capacity", 0);
			}
			if (hull.eggCapacity <= 0) {
				hull.eggCapacity = OrganInt(organs, "broodPockets", "capacity", 0);
			}

			if (a_ship.contains("swarm") && a_ship["swarm"].is_object()) {
				const auto& swarm = a_ship["swarm"];
				if (hull.droneId.empty()) {
					hull.droneId = swarm.value("droneId", std::string{});
				}
				hull.maxActive = swarm.value("maxActive", 0);
				const float ticks = swarm.value("rebuildIntervalTicks", 120.0f);
				hull.rebuildSeconds = (std::max)(0.35f, ticks / 60.0f);
			}

			if (a_ship.contains("physics") && a_ship["physics"].is_object()) {
				const auto& phys = a_ship["physics"];
				hull.mass = phys.value("mass", hull.mass);
				hull.thrustRatio = phys.value("thrustRatio", hull.thrustRatio);
				hull.maxSpeed = phys.value("maxSpeed", hull.maxSpeed);
				hull.crashOutMult = phys.value("crashOutMult", hull.crashOutMult);
				if (hull.maxActive <= 0) {
					hull.maxActive = phys.value("maxDrones", 0);
				}
			}

			if (hull.eggCapacity <= 0 && hull.maxActive > 0) {
				hull.eggCapacity = hull.maxActive;
			}
			if (hull.maxActive <= 0) {
				hull.maxActive = 8;
			}

			hull.scaleLaunchers = KitHas(
				a_ship,
				{ "scaleLaunchers", "eggChamberSwarm", "cargoMawDeploy", "broodSpit", "wingScales",
				  "technoOrganicSwarm", "eyeSpore" }) ||
				hull.maxActive > 0;
			hull.camouflage = KitHas(a_ship, { "camouflageDrift", "arcaneVeil" }) ||
				hull.variant == "scout" || hull.variant == "wraith";

			g_hulls.insert_or_assign(id, std::move(hull));
		}

		[[nodiscard]] ArmorLayoutDef LayoutFromPlates(const nlohmann::json& a_entry)
		{
			ArmorLayoutDef layout{};
			if (!a_entry.contains("plates") || !a_entry["plates"].is_array()) {
				return layout;
			}
			for (const auto& plate : a_entry["plates"]) {
				if (!plate.is_string()) {
					continue;
				}
				if (const auto edge = ParseArmorEdgeName(plate.get<std::string>())) {
					layout.live[static_cast<std::size_t>(*edge)] = true;
				}
			}
			layout.veilWrap = a_entry.value("veilWrap", false);
			return layout;
		}

		void InstallBuiltinArmorLayouts()
		{
			g_armorLayouts["default"] = DefaultArmorLayout();
			g_armorLayouts["biometalDragon"] = DefaultArmorLayout();
			g_armorLayouts["spaceWhale"] = DefaultArmorLayout();
			g_armorLayouts["leviathan"] = DefaultArmorLayout();

			ArmorLayoutDef shark{};
			shark.live[static_cast<std::size_t>(ArmorEdge::Front)] = true;
			shark.live[static_cast<std::size_t>(ArmorEdge::Rear)] = true;
			shark.live[static_cast<std::size_t>(ArmorEdge::Port)] = true;
			shark.live[static_cast<std::size_t>(ArmorEdge::Starboard)] = true;
			shark.live[static_cast<std::size_t>(ArmorEdge::Dorsal)] = true;
			g_armorLayouts["spaceShark"] = shark;

			auto voidShark = shark;
			voidShark.live[static_cast<std::size_t>(ArmorEdge::Veil)] = true;
			voidShark.veilWrap = true;
			g_armorLayouts["voidShark"] = voidShark;

			ArmorLayoutDef manta{};
			manta.live[static_cast<std::size_t>(ArmorEdge::Rear)] = true;
			manta.live[static_cast<std::size_t>(ArmorEdge::Port)] = true;
			manta.live[static_cast<std::size_t>(ArmorEdge::Starboard)] = true;
			manta.live[static_cast<std::size_t>(ArmorEdge::Ventral)] = true;
			manta.live[static_cast<std::size_t>(ArmorEdge::Dorsal)] = true;
			g_armorLayouts["spaceManta"] = manta;

			g_armorLayouts["horn"] = shark;
		}

		void ParseArmorLayouts(const nlohmann::json& a_root)
		{
			InstallBuiltinArmorLayouts();
			if (!a_root.contains("armorLayouts") || !a_root["armorLayouts"].is_object()) {
				return;
			}
			std::unordered_map<std::string, nlohmann::json> pending;
			for (auto it = a_root["armorLayouts"].begin(); it != a_root["armorLayouts"].end(); ++it) {
				if (!it.value().is_object()) {
					continue;
				}
				if (it.value().contains("inherit")) {
					pending[it.key()] = it.value();
					continue;
				}
				g_armorLayouts[it.key()] = LayoutFromPlates(it.value());
			}
			for (const auto& [key, entry] : pending) {
				const auto parent = entry.value("inherit", std::string{ "default" });
				auto         base = g_armorLayouts.contains(parent) ? g_armorLayouts[parent] : DefaultArmorLayout();
				if (entry.contains("plates") && entry["plates"].is_array()) {
					base = LayoutFromPlates(entry);
				}
				if (entry.contains("veilWrap")) {
					base.veilWrap = entry.value("veilWrap", base.veilWrap);
				}
				g_armorLayouts[key] = base;
			}
		}
	}

	void Load(const TranscendenceConfig& a_cfg)
	{
		std::scoped_lock lock(g_mutex);
		if (g_loaded && !g_hulls.empty()) {
			return;
		}
		g_hulls.clear();
		g_armorLayouts.clear();
		if (!a_cfg.enabled) {
			g_loaded = true;
			InstallBuiltinArmorLayouts();
			REX::INFO("[Transcendence] registry disabled.");
			return;
		}

		std::vector<fs::path> candidates;
		if (!a_cfg.registryPath.empty()) {
			fs::path p{ a_cfg.registryPath };
			if (p.is_relative()) {
				const auto root = GameRoot();
				p = root.empty() ? p : root / p;
			}
			candidates.push_back(std::move(p));
		}
		const auto plugin = PluginDir();
		if (!plugin.empty()) {
			candidates.push_back(plugin / "MadScience" / "Biometal" / "ship_registry.json");
			candidates.push_back(plugin / "MadScience" / "Transcendence" / "ship_registry.json");
		}
		const auto root = GameRoot();
		if (!root.empty()) {
			candidates.push_back(
				root / "ArcaneConduit" / "Assets" / "Transcendence" / "ship_registry.json");
		}

		fs::path chosen;
		for (const auto& path : candidates) {
			std::error_code ec;
			if (fs::is_regular_file(path, ec)) {
				chosen = path;
				break;
			}
		}
		if (chosen.empty()) {
			g_loaded = true;
			InstallBuiltinArmorLayouts();
			REX::WARN("[Transcendence] ship_registry.json not found; family bind uses INI defaults.");
			return;
		}

		std::ifstream in(chosen);
		if (!in) {
			g_loaded = true;
			InstallBuiltinArmorLayouts();
			REX::WARN("[Transcendence] could not read {}", chosen.string());
			return;
		}
		nlohmann::json rootJson;
		try {
			in >> rootJson;
		} catch (...) {
			g_loaded = true;
			InstallBuiltinArmorLayouts();
			REX::WARN("[Transcendence] failed to parse {}", chosen.string());
			return;
		}
		if (!rootJson.contains("ships") || !rootJson["ships"].is_array()) {
			g_loaded = true;
			InstallBuiltinArmorLayouts();
			REX::WARN("[Transcendence] {} has no ships array.", chosen.string());
			return;
		}
		for (const auto& ship : rootJson["ships"]) {
			if (ship.is_object()) {
				ParseShip(ship);
			}
		}
		ParseArmorLayouts(rootJson);
		g_loaded = true;
		REX::INFO(
			"[Transcendence] loaded {} hull(s), {} armor layout(s) from {}",
			g_hulls.size(),
			g_armorLayouts.size(),
			chosen.string());
	}

	const HullDef* Find(std::string_view a_id)
	{
		std::scoped_lock lock(g_mutex);
		const auto it = g_hulls.find(std::string{ a_id });
		return it == g_hulls.end() ? nullptr : &it->second;
	}

	std::size_t Count() noexcept
	{
		std::scoped_lock lock(g_mutex);
		return g_hulls.size();
	}

	bool IsSharkLine(std::string_view a_id)
	{
		return a_id == "spaceShark" || a_id == "scSpaceShark" || a_id == "scSpaceSharkScout" ||
			a_id == "scSpaceSharkApex";
	}

	bool IsVoidSharkLine(std::string_view a_id)
	{
		return a_id == "voidShark" || a_id == "scVoidShark" || a_id == "scVoidSharkWraith" ||
			a_id == "scVoidSharkOracle";
	}

	bool IsMantaLine(std::string_view a_id)
	{
		return a_id == "spaceManta" || a_id == "scSpaceManta" || a_id == "scSpaceMantaScout" ||
			a_id == "scSpaceMantaGuardian" || a_id == "scSpaceMantaRift";
	}

	bool IsHornLine(std::string_view a_id)
	{
		return a_id == "horn" || a_id == "scCeratotitan" || a_id == "scHornRam" || a_id == "scHornScythe";
	}

	bool IsLeviathanLine(std::string_view a_id)
	{
		return a_id == "leviathan" || a_id == "scLeviathanBase";
	}

	[[nodiscard]] bool FamilyHas(std::string_view a_id, std::string_view a_token)
	{
		return a_id.find(a_token) != std::string_view::npos;
	}

	std::string ArmorFamilyKey(std::string_view a_familyLine, std::string_view a_familyId)
	{
		const std::string_view fam = a_familyLine.empty() ? a_familyId : a_familyLine;
		// ND fauna heads first so scFaunaLeviathan is not swallowed by the TX leviathan family.
		constexpr std::string_view kScFauna = "scFauna";
		if (fam.size() > kScFauna.size() && fam.substr(0, kScFauna.size()) == kScFauna) {
			return "fauna" + std::string(fam.substr(kScFauna.size()));
		}
		if (fam.size() >= 5 && (fam.substr(0, 5) == "fauna" || fam.substr(0, 5) == "Fauna")) {
			std::string key{ fam };
			key[0] = 'f';
			return key;
		}
		if (IsVoidSharkLine(fam) || FamilyHas(fam, "voidShark") || FamilyHas(fam, "VoidShark")) {
			return "voidShark";
		}
		if (IsSharkLine(fam) || FamilyHas(fam, "spaceShark") || FamilyHas(fam, "SpaceShark")) {
			return "spaceShark";
		}
		if (IsMantaLine(fam) || FamilyHas(fam, "spaceManta") || FamilyHas(fam, "Manta")) {
			return "spaceManta";
		}
		if (IsHornLine(fam) || FamilyHas(fam, "horn") || FamilyHas(fam, "Ceratotitan")) {
			return "horn";
		}
		if (FamilyHas(fam, "spaceWhale") || FamilyHas(fam, "Whale")) {
			return "spaceWhale";
		}
		if (FamilyHas(fam, "biometalDragon") || FamilyHas(fam, "Dragon")) {
			return "biometalDragon";
		}
		if (FamilyHas(fam, "leviathan") || FamilyHas(fam, "Leviathan")) {
			return "leviathan";
		}
		return fam.empty() ? "default" : std::string{ fam };
	}

	ArmorLayoutDef ArmorLayoutFor(std::string_view a_familyKey)
	{
		std::scoped_lock lock(g_mutex);
		if (g_armorLayouts.empty()) {
			InstallBuiltinArmorLayouts();
		}
		const std::string key{ a_familyKey };
		if (const auto it = g_armorLayouts.find(key); it != g_armorLayouts.end()) {
			return it->second;
		}
		return DefaultArmorLayout();
	}

	FamilyDrift DriftTraitsOf(std::string_view a_familyKey)
	{
		FamilyDrift d{};
		if (a_familyKey == "voidShark") {
			d.ndKit = "VoidShark";
			d.shieldMaxMul = 0.90f;
			d.shieldRegenMul = 0.95f;
			d.cloakDmgMul = 1.45f;
			d.ramMul = 0.90f;
			d.resizeMin = 0.72f;
			d.resizeMax = 1.35f;
			d.xpMul = 1.10f;
			return d;
		}
		if (a_familyKey == "spaceShark") {
			// Unique predator line (Scout → Hunter → Apex). Not ND Hullbreaker.
			d.ndKit = "SpaceShark";
			d.shieldMaxMul = 0.88f;
			d.shieldRegenMul = 0.92f;
			d.ramMul = 1.35f;
			d.venomOnSpill = 0.45f;
			d.collapseBlast = 1.10f;
			d.extraHexChance = 0.08f;
			d.resizeMin = 0.70f;
			d.resizeMax = 1.40f;
			d.xpMul = 1.10f;
			return d;
		}
		if (a_familyKey == "spaceManta") {
			d.ndKit = "SpaceManta";
			d.shieldMaxMul = 1.12f;
			d.shieldRegenMul = 1.28f;
			d.collapseBlast = 0.85f;
			d.resizeMin = 0.75f;
			d.resizeMax = 1.45f;
			d.xpMul = 1.10f;
			return d;
		}
		if (a_familyKey == "horn") {
			d.ndKit = "Horn";
			d.broodHealsShield = true;
			d.shieldRegenMul = 1.08f;
			d.resizeMin = 0.80f;
			d.resizeMax = 1.60f;
			d.xpMul = 1.10f;
			return d;
		}
		if (a_familyKey == "spaceWhale") {
			d.ndKit = "SpaceWhale";
			d.broodHealsShield = true;
			d.shieldMaxMul = 1.18f;
			d.shieldRegenMul = 1.12f;
			d.ramMul = 1.20f;
			d.resizeMin = 0.60f;
			d.resizeMax = 2.50f;
			d.scalePerLevel = 0.02f;
			d.xpMul = 1.10f;
			return d;
		}
		if (a_familyKey == "leviathan") {
			d.ndKit = "Leviathan";
			d.ramMul = 1.15f;
			d.extraHexChance = 0.18f;
			d.shieldMaxMul = 1.08f;
			d.resizeMin = 0.75f;
			d.resizeMax = 1.80f;
			d.scalePerLevel = 0.02f;
			d.xpMul = 1.10f;
			return d;
		}
		if (a_familyKey == "biometalDragon") {
			d.ndKit = "Dragon";
			d.extraHexChance = 0.32f;
			d.energizedAt = 0.50f;
			d.energizedDmg = 1.22f;
			d.shieldMaxMul = 1.10f;
			d.resizeMin = 0.80f;
			d.resizeMax = 1.70f;
			d.xpMul = 1.10f;
			return d;
		}
		// Body-kit fauna niches (scFauna*) — unique silhouettes, not shop ships.
		if (a_familyKey == "faunaHullbreaker") {
			d.ndKit = "Hullbreaker";
			d.shieldMaxMul = 0.82f;
			d.shieldRegenMul = 0.88f;
			d.ramMul = 1.50f;
			d.collapseBlast = 1.20f;
			d.xpMul = 1.05f;
			return d;
		}
		if (a_familyKey == "faunaSpectre") {
			d.ndKit = "Spectre";
			d.cloakDmgMul = 1.55f;
			d.shieldMaxMul = 0.88f;
			d.shieldRegenMul = 0.92f;
			d.ramMul = 0.85f;
			d.xpMul = 1.08f;
			return d;
		}
		if (a_familyKey == "faunaSentinel") {
			d.ndKit = "Sentinel";
			d.shieldMaxMul = 1.20f;
			d.shieldRegenMul = 1.35f;
			d.collapseBlast = 0.80f;
			d.xpMul = 1.05f;
			return d;
		}
		if (a_familyKey == "faunaCarrier") {
			d.ndKit = "Carrier";
			d.broodHealsShield = true;
			d.shieldRegenMul = 1.12f;
			d.xpMul = 1.08f;
			return d;
		}
		if (a_familyKey == "faunaBattery") {
			d.ndKit = "Battery";
			d.extraHexChance = 0.28f;
			d.energizedAt = 0.50f;
			d.energizedDmg = 1.20f;
			d.shieldMaxMul = 1.08f;
			d.xpMul = 1.05f;
			return d;
		}
		if (a_familyKey == "faunaLeviathan") {
			d.ndKit = "Leviathan";
			d.ramMul = 1.22f;
			d.extraHexChance = 0.22f;
			d.shieldMaxMul = 1.12f;
			d.resizeMin = 0.80f;
			d.resizeMax = 2.00f;
			d.scalePerLevel = 0.015f;
			d.xpMul = 1.05f;
			return d;
		}
		if (a_familyKey == "faunaViper") {
			d.ndKit = "Viper";
			d.venomOnSpill = 0.60f;
			d.shieldMaxMul = 0.88f;
			d.ramMul = 0.95f;
			d.xpMul = 1.05f;
			return d;
		}
		if (a_familyKey == "faunaAssault") {
			d.ndKit = "Assault";
			d.extraHexChance = 0.12f;
			d.ramMul = 1.15f;
			d.collapseBlast = 1.10f;
			d.xpMul = 1.05f;
			return d;
		}
		if (a_familyKey == "faunaStealth") {
			d.ndKit = "Stealth";
			d.cloakDmgMul = 1.55f;
			d.shieldMaxMul = 0.92f;
			d.shieldRegenMul = 0.95f;
			d.ramMul = 0.85f;
			d.xpMul = 1.08f;
			return d;
		}
		if (a_familyKey == "faunaCourser") {
			d.ndKit = "Courser";
			d.extraHexChance = 0.14f;
			d.ramMul = 0.90f;
			d.xpMul = 1.05f;
			return d;
		}
		if (a_familyKey == "faunaArchitect") {
			d.ndKit = "Architect";
			d.broodHealsShield = true;
			d.shieldRegenMul = 1.10f;
			d.xpMul = 1.08f;
			return d;
		}
		if (a_familyKey == "faunaEngineer") {
			d.ndKit = "Engineer";
			d.broodHealsShield = true;
			d.extraHexChance = 0.08f;
			d.xpMul = 1.05f;
			return d;
		}
		if (a_familyKey == "faunaFirefly") {
			d.ndKit = "Firefly";
			d.extraHexChance = 0.16f;
			d.collapseBlast = 1.12f;
			d.xpMul = 1.05f;
			return d;
		}
		if (a_familyKey == "faunaResearch") {
			d.ndKit = "Research";
			d.extraHexChance = 0.10f;
			d.xpMul = 1.15f;
			return d;
		}
		if (a_familyKey == "faunaStandard") {
			d.ndKit = "Standard";
			d.xpMul = 1.05f;
			return d;
		}
		d.ndKit = "none";
		return d;
	}

	std::string ResolveId(std::string_view a_requested, int a_level, const std::vector<int>& a_rankAtLevels)
	{
		const int level = (std::max)(1, a_level);
		const int scoutUntil = a_rankAtLevels.empty() ? 5 : a_rankAtLevels.front();
		const int apexFrom = a_rankAtLevels.size() >= 3 ? a_rankAtLevels[2] : 15;

		if (IsVoidSharkLine(a_requested)) {
			if (level < scoutUntil) {
				return "scVoidSharkWraith";
			}
			if (level < apexFrom) {
				return "scVoidShark";
			}
			return "scVoidSharkOracle";
		}

		if (IsSharkLine(a_requested)) {
			if (level < scoutUntil) {
				return "scSpaceSharkScout";
			}
			if (level < apexFrom) {
				return "scSpaceShark";
			}
			return "scSpaceSharkApex";
		}

		// Fauna niche heads: familyLine faunaX or id scFaunaX → single head.
		struct FaunaMap
		{
			std::string_view family;
			std::string_view id;
		};
		constexpr FaunaMap kFauna[] = {
			{ "faunaHullbreaker", "scFaunaHullbreaker" },
			{ "faunaSpectre", "scFaunaSpectre" },
			{ "faunaSentinel", "scFaunaSentinel" },
			{ "faunaCarrier", "scFaunaCarrier" },
			{ "faunaBattery", "scFaunaBattery" },
			{ "faunaLeviathan", "scFaunaLeviathan" },
			{ "faunaViper", "scFaunaViper" },
			{ "faunaAssault", "scFaunaAssault" },
			{ "faunaStealth", "scFaunaStealth" },
			{ "faunaCourser", "scFaunaCourser" },
			{ "faunaArchitect", "scFaunaArchitect" },
			{ "faunaEngineer", "scFaunaEngineer" },
			{ "faunaFirefly", "scFaunaFirefly" },
			{ "faunaResearch", "scFaunaResearch" },
			{ "faunaStandard", "scFaunaStandard" },
		};
		for (const auto& row : kFauna) {
			if (a_requested == row.family || a_requested == row.id) {
				return std::string{ row.id };
			}
		}

		return std::string{ a_requested };
	}
}
