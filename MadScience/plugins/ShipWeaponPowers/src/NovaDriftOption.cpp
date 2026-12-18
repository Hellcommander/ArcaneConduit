#include "NovaDriftOption.h"

#include "Mutagens.h"

#include "REX/LOG.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <unordered_map>
#include <vector>

#include <nlohmann/json.hpp>

namespace SWP::NovaDriftOption
{
	namespace
	{
		namespace fs = std::filesystem;

		struct ChamberDef
		{
			std::string   id;
			WeaponClass   cls{ WeaponClass::BoltEmitter };
			bool          forceClass{ false };
			float         damageMul{ 1.0f };
			float         radiusMul{ 1.0f };
			float         velMul{ 1.0f };
			float         cooldownMul{ 1.0f };
			float         durationMul{ 1.0f };
			std::uint32_t extraHexes{ 0 };
			std::uint32_t orbitNodes{ 0 };
			std::uint32_t tetherCount{ 0 };
			bool          voidPhase{ false };
			bool          degenerate{ false };
			bool          lodge{ false };
			bool          pierceExit{ false };
			bool          cluster{ false };
			bool          radialDual{ false };
			bool          seeking{ false };
			bool          twinBolt{ false };
			std::string   label;
		};

		std::mutex                                  g_mutex;
		bool                                        g_loaded{ false };
		bool                                        g_enabled{ false };
		bool                                        g_weapons{ true };
		bool                                        g_shields{ true };
		bool                                        g_mods{ true };
		bool                                        g_ships{ false };
		std::string                                 g_defaultChamber{ "lwBlasterChamber" };
		std::unordered_map<std::string, std::string> g_alias;
		std::unordered_map<std::string, Kind>       g_kind;
		std::unordered_map<std::string, ChamberDef>  g_chambers;

		[[nodiscard]] std::string Fold(std::string_view a_value)
		{
			std::string out;
			out.reserve(a_value.size());
			for (unsigned char c : a_value) {
				if (std::isspace(c) != 0 || c == '_' || c == '-') {
					continue;
				}
				out.push_back(static_cast<char>(std::tolower(c)));
			}
			return out;
		}

		[[nodiscard]] bool Has(const std::string& a_folded, std::string_view a_token)
		{
			return a_folded.find(a_token) != std::string::npos;
		}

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
			wchar_t    path[MAX_PATH]{};
			const auto n = ::GetModuleFileNameW(nullptr, path, MAX_PATH);
			if (n == 0 || n >= MAX_PATH) {
				return {};
			}
			return fs::path(std::wstring(path, static_cast<std::size_t>(n))).parent_path();
		}

		void IndexKind(std::string a_id, Kind a_kind)
		{
			if (a_id.empty()) {
				return;
			}
			g_kind[a_id] = a_kind;
			g_kind[Fold(a_id)] = a_kind;
		}

		void IndexAlias(std::string a_from, std::string a_to)
		{
			if (a_from.empty() || a_to.empty()) {
				return;
			}
			g_alias[a_from] = a_to;
			g_alias[Fold(a_from)] = a_to;
		}

		void InstallChambers()
		{
			const auto add = [](ChamberDef a_def) {
				IndexKind(a_def.id, Kind::Chamber);
				g_chambers[a_def.id] = a_def;
			};

			// Identities from ZZZ_CrossModCompatibility living chambers / fire handlers.
			add({ .id = "lwBlasterChamber", .damageMul = 0.70f, .radiusMul = 0.90f, .velMul = 1.05f, .cooldownMul = 1.25f, .durationMul = 0.80f, .degenerate = true, .twinBolt = true, .label = "Arc Pulse" });
			add({ .id = "lwTorrentChamber", .cls = WeaponClass::BarrageSpawner, .forceClass = true, .damageMul = 0.85f, .radiusMul = 1.10f, .velMul = 0.70f, .cooldownMul = 0.50f, .durationMul = 0.70f, .extraHexes = 3, .degenerate = true, .label = "Torrent" });
			add({ .id = "lwThermalLanceModule", .cls = WeaponClass::ConcussiveLance, .forceClass = true, .damageMul = 1.15f, .radiusMul = 0.55f, .velMul = 0.90f, .cooldownMul = 1.20f, .durationMul = 1.80f, .extraHexes = 1, .label = "Thermal Lance" });
			add({ .id = "lwRailgunModule", .cls = WeaponClass::ConcussiveLance, .forceClass = true, .damageMul = 2.20f, .radiusMul = 0.60f, .velMul = 2.50f, .cooldownMul = 2.85f, .durationMul = 0.70f, .extraHexes = 1, .pierceExit = true, .label = "Spine Cannon" });
			add({ .id = "lwBladeChamber", .cls = WeaponClass::TetherGun, .forceClass = true, .damageMul = 1.05f, .radiusMul = 0.85f, .velMul = 1.10f, .cooldownMul = 0.90f, .durationMul = 1.20f, .tetherCount = 4, .label = "Blade" });
			add({ .id = "lwSwordChamber", .cls = WeaponClass::TetherGun, .forceClass = true, .damageMul = 1.20f, .radiusMul = 1.15f, .velMul = 1.05f, .cooldownMul = 1.05f, .durationMul = 1.35f, .tetherCount = 2, .label = "Sword" });
			add({ .id = "lwDartChamber", .cls = WeaponClass::BoltEmitter, .forceClass = true, .damageMul = 0.80f, .radiusMul = 0.75f, .velMul = 1.35f, .cooldownMul = 1.10f, .durationMul = 1.45f, .lodge = true, .label = "Parasitic Spine" });
			add({ .id = "lwFlakChamber", .cls = WeaponClass::BarrageSpawner, .forceClass = true, .damageMul = 0.55f, .radiusMul = 0.85f, .velMul = 0.55f, .cooldownMul = 1.80f, .durationMul = 0.55f, .extraHexes = 8, .degenerate = true, .label = "Shrapnel Burst" });
			add({ .id = "lwPulseChamber", .cls = WeaponClass::FieldProjector, .forceClass = true, .damageMul = 0.90f, .radiusMul = 1.40f, .velMul = 0.90f, .cooldownMul = 1.00f, .durationMul = 1.10f, .extraHexes = 2, .radialDual = true, .label = "Heart Shockwave" });
			add({ .id = "lwVortexChamber", .cls = WeaponClass::OrbLauncher, .forceClass = true, .damageMul = 0.95f, .radiusMul = 1.25f, .velMul = 0.85f, .cooldownMul = 1.15f, .durationMul = 1.50f, .extraHexes = 2, .orbitNodes = 3, .seeking = true, .label = "Vortex" });
			add({ .id = "lwLeviathanWeapon", .cls = WeaponClass::ChaosEmitter, .forceClass = true, .damageMul = 1.20f, .radiusMul = 1.50f, .velMul = 0.90f, .cooldownMul = 1.20f, .durationMul = 1.40f, .extraHexes = 2, .voidPhase = true, .label = "Leviathan" });
		}

		void InstallBuiltinKinds()
		{
			IndexKind("lwFireModule", Kind::FireMod);
			IndexKind("lwShieldModule", Kind::Shield);
			IndexKind("lwSiphonShieldModule", Kind::Shield);
			IndexKind("lwHaloShield", Kind::Shield);
			IndexKind("lwBastionShield", Kind::Shield);
			IndexKind("lwCapacityShield", Kind::Shield);
			IndexKind("lwAbsorbShield", Kind::Shield);
			IndexKind("lwRechargeShield", Kind::Shield);
			IndexKind("lwRegenShield", Kind::Shield);
			IndexKind("lwReflectShield", Kind::Shield);
			IndexKind("lwExplosiveShield", Kind::Shield);
			IndexKind("lwBladeModule", Kind::FireMod);
			IndexKind("lwSwordModule", Kind::FireMod);
			IndexKind("lwTierMod", Kind::WildMod);
			IndexKind("lwWildMod", Kind::WildMod);
			IndexKind("lwESMod", Kind::WildMod);
			IndexKind("lwViperShip", Kind::Ship);
			IndexKind("lwCarrierShip", Kind::Ship);
			IndexKind("lwSentinelShip", Kind::Ship);
			IndexKind("ptLivingBlaster", Kind::Chamber);
			IndexKind("ptLivingTorrent", Kind::Chamber);
			IndexKind("ptLivingThermalSpark", Kind::Chamber);
			IndexKind("ptLivingRailgun", Kind::Chamber);
			IndexKind("ptLivingRailShrapnel", Kind::Chamber);
			IndexKind("ptLivingBlade", Kind::Chamber);
			IndexKind("ptLivingSword", Kind::Chamber);
			IndexKind("ptLivingDart", Kind::Chamber);
			IndexKind("ptLivingBall", Kind::Chamber);
			IndexKind("ptDiscordOrb", Kind::Chamber);
			IndexKind("lwLevelFX", Kind::Chamber);
		}

		[[nodiscard]] nlohmann::json ReadJson(const fs::path& a_path)
		{
			std::ifstream in(a_path);
			if (!in) {
				return {};
			}
			try {
				nlohmann::json doc;
				in >> doc;
				return doc;
			} catch (const nlohmann::json::exception& e) {
				REX::WARN("[NovaDriftOption] parse {}: {}", a_path.string(), e.what());
				return {};
			}
		}

		void LoadAssignments(const fs::path& a_path)
		{
			const auto doc = ReadJson(a_path);
			if (!doc.is_object()) {
				return;
			}
			std::size_t n = 0;
			for (auto it = doc.begin(); it != doc.end(); ++it) {
				if (!it.value().is_string()) {
					continue;
				}
				const auto item = it.key();
				const auto asset = it.value().get<std::string>();
				if (item.empty() || asset.empty()) {
					continue;
				}
				IndexAlias(item, asset);
				if (Has(Fold(item), "ship") || Has(Fold(asset), "ship")) {
					IndexKind(item, Kind::Ship);
					IndexKind(asset, Kind::Ship);
				}
				++n;
			}
			REX::INFO("[NovaDriftOption] {} icon assignments from {}", n, a_path.string());
		}

		void LoadRegistryAssets(const fs::path& a_path)
		{
			const auto doc = ReadJson(a_path);
			if (!doc.is_object()) {
				return;
			}
			if (doc.contains("iconAssignments") && doc["iconAssignments"].is_object()) {
				for (auto it = doc["iconAssignments"].begin(); it != doc["iconAssignments"].end(); ++it) {
					if (!it.value().is_string()) {
						continue;
					}
					IndexAlias(it.key(), it.value().get<std::string>());
				}
			}
			if (!doc.contains("assets") || !doc["assets"].is_array()) {
				return;
			}
			for (const auto& row : doc["assets"]) {
				if (!row.is_object()) {
					continue;
				}
				const auto id = row.value("id", std::string{});
				if (id.empty() || Has(Fold(id), "ship")) {
					continue;
				}
				const auto kind = Fold(row.value("kind", std::string{}));
				if (kind == "chamber" || Has(id, "Chamber") || Has(id, "Weapon") || Has(Fold(id), "ptliving")) {
					IndexKind(id, Kind::Chamber);
				} else if (Has(Fold(id), "shield")) {
					IndexKind(id, Kind::Shield);
				} else if (kind == "icon" && Has(Fold(id), "mod")) {
					IndexKind(id, Kind::WildMod);
				}
			}
		}
	}

	void Load(const NovaDriftOptionConfig& a_cfg)
	{
		std::scoped_lock lock(g_mutex);
		g_loaded = true;
		g_enabled = a_cfg.enabled;
		g_weapons = a_cfg.registerWeapons;
		g_shields = a_cfg.registerShields;
		g_mods = a_cfg.registerMods;
		g_ships = a_cfg.registerShips;
		g_defaultChamber = a_cfg.defaultChamber.empty() ? "lwBlasterChamber" : a_cfg.defaultChamber;
		g_alias.clear();
		g_kind.clear();
		g_chambers.clear();
		InstallChambers();
		InstallBuiltinKinds();

		if (!g_enabled) {
			REX::INFO("[NovaDriftOption] disabled.");
			return;
		}
		if (g_ships) {
			REX::WARN("[NovaDriftOption] bRegisterShips=1 ignored — hulls stay in Transcendence.");
			g_ships = false;
		}

		std::vector<fs::path> roots;
		if (!a_cfg.registryPath.empty()) {
			fs::path p{ a_cfg.registryPath };
			if (p.is_relative()) {
				const auto root = GameRoot();
				p = root.empty() ? p : root / p;
			}
			roots.push_back(p.parent_path());
		}
		const auto plugin = PluginDir();
		if (!plugin.empty()) {
			roots.push_back(plugin / "MadScience" / "NovaDriftOption");
		}
		const auto root = GameRoot();
		if (!root.empty()) {
			fs::path asset{ a_cfg.assetRoot };
			if (asset.is_relative()) {
				asset = root / asset;
			}
			roots.push_back(asset / "registry");
			roots.push_back(root / "ArcaneConduit" / "assets" / "NovaDriftOption" / "registry");
		}

		fs::path chosen;
		for (const auto& dir : roots) {
			if (fs::exists(dir / "weapon_registry.json") || fs::exists(dir / "iconAssignments.json")) {
				chosen = dir;
				break;
			}
		}
		if (chosen.empty()) {
			REX::WARN("[NovaDriftOption] registry missing — using builtin chambers only.");
			return;
		}
		LoadRegistryAssets(chosen / "weapon_registry.json");
		LoadAssignments(chosen / "iconAssignments.json");
		REX::INFO(
			"[NovaDriftOption] biometal kit on (chambers={} aliases={}) from {}",
			g_chambers.size(),
			g_alias.size(),
			chosen.string());
	}

	bool Enabled() noexcept
	{
		return g_enabled;
	}

	std::string ResolveAsset(std::string_view a_id)
	{
		if (a_id.empty()) {
			return {};
		}
		std::string id{ a_id };
		if (const auto it = g_alias.find(id); it != g_alias.end()) {
			return it->second;
		}
		const auto folded = Fold(a_id);
		if (const auto it = g_alias.find(folded); it != g_alias.end()) {
			return it->second;
		}
		return id;
	}

	Kind Classify(std::string_view a_id)
	{
		if (a_id.empty() || !g_enabled) {
			return Kind::Unknown;
		}
		Kind kind = Kind::Unknown;
		const auto asset = ResolveAsset(a_id);
		if (const auto it = g_kind.find(asset); it != g_kind.end()) {
			kind = it->second;
		} else if (const auto it = g_kind.find(Fold(asset)); it != g_kind.end()) {
			kind = it->second;
		} else if (const auto it = g_kind.find(std::string{ a_id }); it != g_kind.end()) {
			kind = it->second;
		}
		if (kind == Kind::Unknown) {
			const auto folded = Fold(a_id);
			if (Has(folded, "ship") || Has(folded, "hull") || Has(folded, "viper") ||
				Has(folded, "carrier") || Has(folded, "sentinel")) {
				kind = Kind::Ship;
			} else if (Has(folded, "shield") || Has(folded, "halo") || Has(folded, "siphon") ||
				Has(folded, "aegis") || Has(folded, "bastion")) {
				kind = Kind::Shield;
			} else if (Has(folded, "chamber") || Has(folded, "torrent") || Has(folded, "flak") ||
				Has(folded, "blaster") || Has(folded, "railgun") || Has(folded, "lance") ||
				Has(folded, "blade") || Has(folded, "sword") || Has(folded, "dart") ||
				Has(folded, "pulse") || Has(folded, "vortex") || Has(folded, "leviathan")) {
				kind = Kind::Chamber;
			} else if (Has(folded, "split") || Has(folded, "pierce") || Has(folded, "ricochet") ||
				Has(folded, "volley") || Has(folded, "rapidfire") || Has(folded, "salvo") ||
				Has(folded, "grenade") || Has(folded, "homing") || Has(folded, "orbit") ||
				Has(folded, "fragment") || Has(folded, "overload") || Has(folded, "barrage") ||
				Has(folded, "spectral") || Has(folded, "warp") || Has(folded, "blastradius")) {
				kind = Kind::FireMod;
			} else if (Has(folded, "wild") || Has(folded, "ites") || Has(folded, "tier") || Has(folded, "mod")) {
				kind = Kind::WildMod;
			}
		}
		if (kind == Kind::Chamber && !g_weapons) {
			return Kind::Unknown;
		}
		if (kind == Kind::Shield && !g_shields) {
			return Kind::Unknown;
		}
		if ((kind == Kind::FireMod || kind == Kind::WildMod) && !g_mods) {
			return Kind::Unknown;
		}
		return kind;
	}

	int MutagenOf(std::string_view a_id)
	{
		const auto folded = Fold(a_id) + Fold(ResolveAsset(a_id));
		if (Has(folded, "siphon")) {
			return MutagenId::WildSiphon;
		}
		if (Has(folded, "halo")) {
			return MutagenId::LivingHaloGland;
		}
		if (Has(folded, "bastion")) {
			return MutagenId::LivingBastionGland;
		}
		if (Has(folded, "capacity")) {
			return MutagenId::LivingCapacityGland;
		}
		if (Has(folded, "absorb")) {
			return MutagenId::LivingAbsorbGland;
		}
		if (Has(folded, "recharge")) {
			return MutagenId::LivingRechargeGland;
		}
		if (Has(folded, "aegis")) {
			return MutagenId::TierAegis;
		}
		if (Has(folded, "engineering")) {
			return MutagenId::TierEngineering;
		}
		if (Has(folded, "regen")) {
			return MutagenId::TierRegeneration;
		}
		if (Has(folded, "adaptivearmor")) {
			return MutagenId::TierAdaptiveArmor;
		}
		if (Has(folded, "agility")) {
			return MutagenId::TierAgility;
		}
		if (Has(folded, "adrenal")) {
			return MutagenId::TierAdrenal;
		}
		if (Has(folded, "berserker")) {
			return MutagenId::TierBerserker;
		}
		if (Has(folded, "momentum") && !Has(folded, "wild")) {
			return MutagenId::TierMomentum;
		}
		if (Has(folded, "bravado")) {
			return MutagenId::WildBravado;
		}
		if (Has(folded, "defiance")) {
			return MutagenId::WildDefiance;
		}
		if (Has(folded, "energized")) {
			return MutagenId::WildEnergized;
		}
		if (Has(folded, "hypermetabol")) {
			return MutagenId::WildHypermetabolism;
		}
		if (Has(folded, "masoch")) {
			return MutagenId::WildMasochism;
		}
		if (Has(folded, "outrage")) {
			return MutagenId::WildOutrage;
		}
		if (Has(folded, "deathblossom") || (Has(folded, "explosive") && Has(folded, "shield"))) {
			return MutagenId::WildDeathBlossom;
		}
		if (Has(folded, "doubletap") || Has(folded, "twinstrike")) {
			return MutagenId::WildDoubleTap;
		}
		if (Has(folded, "ataraxia")) {
			return MutagenId::WildAtaraxia;
		}
		if (Has(folded, "chaoticambition")) {
			return MutagenId::WildChaoticAmbition;
		}
		if (Has(folded, "explosivegrowth")) {
			return MutagenId::WildExplosiveGrowth;
		}
		if (Has(folded, "rampage")) {
			return MutagenId::WildRampage;
		}
		if (Has(folded, "phantom")) {
			return MutagenId::WildPhantomStrike;
		}
		if (Has(folded, "scorching")) {
			return MutagenId::WildScorchingWake;
		}
		if (Has(folded, "quantum")) {
			return MutagenId::WildQuantumDecoherence;
		}
		if (Has(folded, "polar")) {
			return MutagenId::WildPolarInversion;
		}
		if (Has(folded, "grandeur")) {
			return MutagenId::WildGrandeur;
		}
		if (Has(folded, "slipstream")) {
			return MutagenId::WildSlipstream;
		}
		if (Has(folded, "heavycaliber")) {
			return MutagenId::WildHeavyCaliber;
		}
		if (Has(folded, "vampire")) {
			return MutagenId::WildSiphon;
		}
		if (Has(folded, "reflect")) {
			return MutagenId::WildEnergized;
		}
		return -1;
	}

	std::uint32_t FireBitOf(std::string_view a_id)
	{
		const auto folded = Fold(a_id) + Fold(ResolveAsset(a_id));
		if (Has(folded, "split")) {
			return Fire::Split;
		}
		if (Has(folded, "pierce")) {
			return Fire::Pierce;
		}
		if (Has(folded, "ricochet")) {
			return Fire::Ricochet;
		}
		if (Has(folded, "volley")) {
			return Fire::Volley;
		}
		if (Has(folded, "rapidfire")) {
			return Fire::RapidFire;
		}
		if (Has(folded, "salvo")) {
			return Fire::Salvo;
		}
		if (Has(folded, "grenade")) {
			return Fire::Grenade;
		}
		if (Has(folded, "homing")) {
			return Fire::Homing;
		}
		if (Has(folded, "orbit") && !Has(folded, "chamber")) {
			return Fire::Orbit;
		}
		if (Has(folded, "fragment")) {
			return Fire::Fragmentation;
		}
		if (Has(folded, "overload")) {
			return Fire::Overload;
		}
		if (Has(folded, "barrage") && !Has(folded, "chamber")) {
			return Fire::Barrage;
		}
		if (Has(folded, "spectral")) {
			return Fire::Spectral;
		}
		if (Has(folded, "warp")) {
			return Fire::Warp;
		}
		if (Has(folded, "blastradius") || Has(folded, "blastradiusmod")) {
			return Fire::BlastRadius;
		}
		if (Has(folded, "charged")) {
			return Fire::Charged;
		}
		if (Has(folded, "splinter")) {
			return Fire::Splinter;
		}
		if (Has(folded, "payload")) {
			return Fire::Payload;
		}
		if (Has(folded, "rupture")) {
			return Fire::Rupture;
		}
		if (Has(folded, "propulsive")) {
			return Fire::Propulsive;
		}
		if (Has(folded, "bladearc") || Has(folded, "blademulti") || Has(folded, "bladelength") ||
			Has(folded, "bladespeed") || Has(folded, "swordrange") || Has(folded, "swordspeed") ||
			Has(folded, "sworddamage")) {
			return Fire::Split;
		}
		return 0;
	}

	std::string_view DefaultChamber()
	{
		return g_defaultChamber;
	}

	std::string_view ChamberOfMutagen(int a_id)
	{
		using namespace MutagenId;
		switch (a_id) {
		case LivingBlaster:
			return "lwBlasterChamber";
		case LivingTorrent:
			return "lwTorrentChamber";
		case LivingThermalLance:
			return "lwThermalLanceModule";
		case LivingRailgun:
			return "lwRailgunModule";
		case LivingBlade:
			return "lwBladeChamber";
		case LivingSword:
			return "lwSwordChamber";
		case LivingDart:
			return "lwDartChamber";
		case LivingFlak:
			return "lwFlakChamber";
		case LivingPulse:
			return "lwPulseChamber";
		case LivingVortex:
			return "lwVortexChamber";
		case LivingLeviathan:
			return "lwLeviathanWeapon";
		default:
			return {};
		}
	}

	std::string_view ShieldOfMutagen(int a_id)
	{
		using namespace MutagenId;
		switch (a_id) {
		case LivingHaloGland:
			return "lwHaloShield";
		case LivingBastionGland:
			return "lwBastionShield";
		case LivingCapacityGland:
			return "lwCapacityShield";
		case LivingAbsorbGland:
			return "lwAbsorbShield";
		case LivingRechargeGland:
			return "lwRechargeShield";
		case WildSiphon:
			return "lwSiphonShieldModule";
		default:
			return {};
		}
	}

	std::uint32_t FireBitOfMutagen(int a_id)
	{
		using namespace MutagenId;
		switch (a_id) {
		case LivingFireSplit:
			return Fire::Split;
		case LivingFirePierce:
			return Fire::Pierce;
		case LivingFireRicochet:
			return Fire::Ricochet;
		case LivingFireVolley:
			return Fire::Volley;
		case LivingFireRapid:
			return Fire::RapidFire;
		case LivingFireSalvo:
			return Fire::Salvo;
		case LivingFireGrenade:
			return Fire::Grenade;
		case LivingFireHoming:
			return Fire::Homing;
		case LivingFireOrbit:
			return Fire::Orbit;
		case LivingFireFrag:
			return Fire::Fragmentation;
		case LivingFireOverload:
			return Fire::Overload;
		case LivingFireBarrage:
			return Fire::Barrage;
		case LivingFireSpectral:
			return Fire::Spectral;
		case LivingFireWarp:
			return Fire::Warp;
		case LivingFireBlastRadius:
			return Fire::BlastRadius;
		case LivingCharged:
			return Fire::Charged;
		case LivingSplinter:
			return Fire::Splinter;
		case LivingPayload:
			return Fire::Payload;
		case LivingRupture:
			return Fire::Rupture;
		case LivingPropulsive:
			return Fire::Propulsive;
		default:
			return 0;
		}
	}

	void Apply(ShotCompile& a_shot, std::string_view a_chamberId, std::uint32_t a_fireMods)
	{
		Apply(a_shot, a_chamberId, a_fireMods, MantleContext{});
	}

	void Apply(ShotCompile& a_shot, std::string_view a_chamberId, std::uint32_t a_fireMods, const MantleContext& a_ctx)
	{
		if (!g_enabled) {
			return;
		}
		if (g_weapons) {
			auto id = ResolveAsset(a_chamberId);
			if (id.empty()) {
				id = g_defaultChamber;
			}
			if (const auto it = g_chambers.find(id); it != g_chambers.end()) {
				const auto& ch = it->second;
				if (ch.forceClass) {
					a_shot.weaponClass = ch.cls;
				}
				a_shot.damageMul *= ch.damageMul;
				a_shot.radiusMul *= ch.radiusMul;
				a_shot.projectileVelMul *= ch.velMul;
				a_shot.cooldownMul *= ch.cooldownMul;
				a_shot.durationMul *= ch.durationMul;
				a_shot.extraHexes += ch.extraHexes;
				a_shot.orbitNodes = std::max(a_shot.orbitNodes, ch.orbitNodes);
				a_shot.tetherCount = std::max(a_shot.tetherCount, ch.tetherCount);
				a_shot.degenerate = a_shot.degenerate || ch.degenerate;
				a_shot.lodge = a_shot.lodge || ch.lodge;
				a_shot.pierceExit = a_shot.pierceExit || ch.pierceExit;
				a_shot.cluster = a_shot.cluster || ch.cluster;
				a_shot.radialDual = a_shot.radialDual || ch.radialDual;
				a_shot.seeking = a_shot.seeking || ch.seeking;
				a_shot.twinBolt = a_shot.twinBolt || ch.twinBolt;
				if (ch.voidPhase) {
					a_shot.voidPhase = true;
				}
			}
		}

		switch (a_ctx.mantle) {
		case HullMaterial::LiquidIron:
			a_shot.projectileVelMul *= 1.12f;
			a_shot.damageMul *= 1.06f;
			if (a_shot.twinBolt) {
				a_shot.extraHexes += 1;
			}
			break;
		case HullMaterial::ArcaneGel:
			a_shot.durationMul *= 1.22f;
			a_shot.projectileVelMul *= 0.86f;
			a_shot.parasitic = true;
			break;
		case HullMaterial::CryoSlush:
			a_shot.radiusMul *= 1.12f;
			a_shot.projectileVelMul *= 0.82f;
			a_shot.durationMul *= 1.10f;
			break;
		case HullMaterial::RiftTar:
			a_shot.voidPhase = true;
			if (a_shot.seeking) {
				a_shot.extraHexes += 1;
			}
			break;
		case HullMaterial::PlasmaThread:
			a_shot.plasmaTrail = true;
			a_shot.instabilityGain *= 1.18f;
			break;
		default:
			break;
		}

		switch (a_ctx.corruption) {
		case Corruption::Parasitic:
			a_shot.lodge = true;
			a_shot.parasitic = true;
			a_shot.durationMul *= 1.18f;
			break;
		case Corruption::Fractured:
			a_shot.degenerate = true;
			a_shot.extraHexes += 1;
			break;
		case Corruption::Chaotic:
			a_shot.surge = true;
			break;
		case Corruption::VoidTouched:
			a_shot.voidPhase = true;
			break;
		default:
			break;
		}

		if (a_shot.twinBolt) {
			a_shot.extraHexes += 1;
		}
		if (a_shot.lodge) {
			a_shot.parasitic = true;
			a_shot.durationMul *= 1.0f + a_ctx.instability * 0.25f;
		}
		if (a_shot.pierceExit) {
			a_shot.voidPhase = true;
			a_shot.damageMul *= 0.82f + 0.14f * a_ctx.pulseHz;
			a_shot.projectileVelMul *= 0.90f + 0.08f * a_ctx.pulseHz;
			a_shot.extraHexes += 1;
		}
		if (a_shot.radialDual) {
			a_shot.radiusMul *= 1.0f + 0.08f * a_ctx.pressure;
			if (a_fireMods & Fire::BlastRadius) {
				a_shot.damageMul *= 1.25f;
				a_shot.radiusMul *= 1.10f;
			}
		}

		if (g_mods && a_fireMods != 0) {
			if (a_fireMods & Fire::Split) {
				a_shot.extraHexes += 2;
				a_shot.radiusMul *= 1.12f;
				a_shot.degenerate = true;
			}
			if (a_fireMods & Fire::Pierce) {
				a_shot.voidPhase = true;
				a_shot.projectileVelMul *= 1.15f;
			}
			if (a_fireMods & Fire::Ricochet) {
				a_shot.extraHexes += 1;
				a_shot.radiusMul *= 1.05f;
			}
			if (a_fireMods & Fire::Volley) {
				a_shot.extraHexes += 3;
				a_shot.damageMul *= 0.90f;
			}
			if (a_fireMods & Fire::RapidFire) {
				a_shot.cooldownMul *= 0.70f;
				a_shot.damageMul *= 0.90f;
			}
			if (a_fireMods & Fire::Salvo) {
				a_shot.seeking = true;
				const int stock = std::max(1, static_cast<int>(std::floor(a_ctx.salvoStock + 0.001f)));
				a_shot.extraHexes += static_cast<std::uint32_t>(std::max(0, stock - 1));
				a_shot.damageMul *= 0.70f + 0.08f * static_cast<float>(stock);
				a_shot.cooldownMul *= 1.15f;
			}
			if (a_fireMods & Fire::Grenade) {
				a_shot.cluster = true;
				a_shot.seeking = true;
				a_shot.radiusMul *= 1.25f;
				a_shot.surge = true;
				const int motes = 3 + static_cast<int>(std::clamp(a_shot.radiusMul, 1.0f, 4.0f));
				a_shot.extraHexes += static_cast<std::uint32_t>(motes);
			}
			if (a_fireMods & Fire::Homing) {
				a_shot.seeking = true;
				a_shot.extraHexes += 1;
				a_shot.projectileVelMul *= 0.90f;
			}
			if (a_fireMods & Fire::Orbit) {
				a_shot.orbitNodes = std::max(a_shot.orbitNodes, 3u);
				a_shot.weaponClass = WeaponClass::OrbLauncher;
			}
			if (a_fireMods & Fire::Fragmentation) {
				a_shot.extraHexes += 2;
				a_shot.radiusMul *= 1.10f;
			}
			if (a_fireMods & Fire::Overload) {
				a_shot.damageMul *= 1.25f;
				a_shot.instabilityGain *= 1.35f;
				a_shot.surge = true;
			}
			if (a_fireMods & Fire::Barrage) {
				a_shot.extraHexes += 4;
				a_shot.weaponClass = WeaponClass::BarrageSpawner;
				a_shot.damageMul *= 0.80f;
			}
			if (a_fireMods & Fire::Spectral) {
				a_shot.voidPhase = true;
			}
			if (a_fireMods & Fire::Warp) {
				a_shot.voidPhase = true;
				a_shot.extraHexes += 1;
			}
			if (a_fireMods & Fire::BlastRadius) {
				a_shot.radiusMul *= 1.15f;
			}
			if (a_fireMods & Fire::Charged) {
				a_shot.cooldownMul *= 1.35f;
				a_shot.damageMul *= 1.40f;
			}
			if (a_fireMods & Fire::Splinter) {
				a_shot.extraHexes += 2;
				a_shot.damageMul *= 0.92f;
			}
			if (a_fireMods & Fire::Payload) {
				a_shot.radiusMul *= 1.22f;
			}
			if (a_fireMods & Fire::Rupture) {
				if (a_shot.pierceExit || (a_fireMods & Fire::Pierce)) {
					a_shot.damageMul *= 1.25f;
				}
			}
			if (a_fireMods & Fire::Propulsive) {
				a_shot.projectileVelMul *= 1.22f;
			}
		}

		if (a_shot.degenerate) {
			a_shot.lifeScale = std::clamp(1.0f - a_ctx.instability * 0.40f, 0.35f, 1.0f);
			a_shot.damageMul *= 0.70f + 0.30f * a_shot.lifeScale;
			a_shot.durationMul *= a_shot.lifeScale;
		}
	}

	ShieldPatternFx ShieldOf(std::string_view a_shieldId, HullMaterial a_mesh, float a_instability)
	{
		ShieldPatternFx fx{};
		if (!g_enabled || !g_shields || a_shieldId.empty()) {
			return fx;
		}
		const auto folded = Fold(ResolveAsset(a_shieldId)) + Fold(a_shieldId);
		if (Has(folded, "halo")) {
			fx.halo = true;
			fx.auraScale = 0.52f + a_instability * 0.40f;
			fx.instabilitySens *= 1.08f;
			fx.label = "Radiant Arc";
		} else if (Has(folded, "bastion")) {
			fx.maxMul = 1.40f;
			fx.regenMul = 0.85f;
			fx.takenMul = 0.90f;
			fx.label = "Hardened Carapace";
		} else if (Has(folded, "capacity")) {
			fx.maxMul = 1.25f;
			fx.label = "Capacity";
		} else if (Has(folded, "recharge")) {
			fx.regenMul = 1.70f;
			fx.label = "Recharge";
		} else if (Has(folded, "regen")) {
			fx.regenMul = 1.35f;
			fx.label = "Regen";
		} else if (Has(folded, "absorb")) {
			fx.takenMul = 0.80f;
			fx.absorbHeal = 0.10f;
			fx.thermalHeat = true;
			fx.label = "Absorb";
		} else if (Has(folded, "reflect")) {
			fx.takenMul = 0.92f;
			fx.label = "Reflect";
		} else if (Has(folded, "explosive")) {
			fx.explosive = true;
			fx.label = "Explosive";
		} else if (Has(folded, "siphon")) {
			fx.siphon = true;
			fx.label = "Siphon";
		} else if (Has(folded, "aegis")) {
			fx.takenMul = 0.92f;
			fx.label = "Aegis";
		}

		switch (a_mesh) {
		case HullMaterial::LiquidIron:
			fx.maxMul *= 1.10f;
			fx.regenMul *= 0.90f;
			fx.takenMul *= 0.90f;
			break;
		case HullMaterial::ArcaneGel:
			fx.regenMul *= 1.18f;
			fx.maxMul *= 0.95f;
			break;
		case HullMaterial::CryoSlush:
			fx.auraScale *= 1.15f;
			fx.regenMul *= 0.88f;
			break;
		case HullMaterial::RiftTar:
			fx.phaseChance = std::max(fx.phaseChance, 0.16f + a_instability * 0.12f);
			fx.instabilitySens *= 1.22f;
			break;
		case HullMaterial::PlasmaThread:
			fx.instabilitySens *= 1.18f;
			fx.thermalHeat = true;
			break;
		default:
			break;
		}
		return fx;
	}

	std::string Describe(std::string_view a_chamberId, std::uint32_t a_fireMods)
	{
		return DescribeKit(a_chamberId, a_fireMods, {});
	}

	std::string DescribeKit(std::string_view a_chamberId, std::uint32_t a_fireMods, std::string_view a_shieldId)
	{
		std::string chamber{ ResolveAsset(a_chamberId) };
		if (chamber.empty()) {
			chamber = g_defaultChamber;
		}
		if (const auto it = g_chambers.find(chamber); it != g_chambers.end() && !it->second.label.empty()) {
			chamber = it->second.label;
		}
		std::string fire;
		const auto add = [&](std::uint32_t a_bit, std::string_view a_tag) {
			if ((a_fireMods & a_bit) == 0) {
				return;
			}
			if (!fire.empty()) {
				fire += '/';
			}
			fire += a_tag;
		};
		add(Fire::Split, "SPLIT");
		add(Fire::Pierce, "PIERCE");
		add(Fire::Ricochet, "BOUNCE");
		add(Fire::Volley, "VOLLEY");
		add(Fire::RapidFire, "RAPID");
		add(Fire::Salvo, "SALVO");
		add(Fire::Grenade, "GREN");
		add(Fire::Homing, "HOME");
		add(Fire::Orbit, "ORBIT");
		add(Fire::Fragmentation, "FRAG");
		add(Fire::Overload, "OVER");
		add(Fire::Barrage, "BARR");
		add(Fire::Spectral, "SPEC");
		add(Fire::Warp, "WARP");
		add(Fire::BlastRadius, "BLAST");
		add(Fire::Charged, "CHARGE");
		add(Fire::Splinter, "SPLINT");
		add(Fire::Payload, "PAY");
		add(Fire::Rupture, "RUPT");
		add(Fire::Propulsive, "PROP");
		std::string out = chamber;
		if (!fire.empty()) {
			out += " fire=" + fire;
		}
		if (!a_shieldId.empty()) {
			const auto shield = ShieldOf(a_shieldId, HullMaterial::ArcaneGel, 0.0f);
			out += " mesh=";
			out += shield.label.empty() ? a_shieldId : shield.label;
		}
		return out;
	}
}
