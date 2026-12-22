#include "Config.h"

#include "Magitech/Conduit.h"
#include "Magitech/Schools.h"
#include "Organs.h"

#include "Util/FormLookup.h"
#include "Util/Ini.h"

#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <charconv>
#include <cctype>
#include <cstdint>
#include <vector>

namespace SWP
{
	namespace
	{
		constexpr auto kIniName = "ShipWeaponPowers.ini"sv;

		[[nodiscard]] std::string Trim(std::string_view a_text)
		{
			const auto notSpace = [](unsigned char c) { return std::isspace(c) == 0; };
			std::string s{ a_text };
			s.erase(s.begin(), std::find_if(s.begin(), s.end(), notSpace));
			s.erase(std::find_if(s.rbegin(), s.rend(), notSpace).base(), s.end());
			return s;
		}

		[[nodiscard]] std::vector<std::string> SplitList(std::string_view a_text)
		{
			std::vector<std::string> out;
			std::size_t start = 0;
			while (start <= a_text.size()) {
				const auto comma = a_text.find(',', start);
				auto piece = Trim(a_text.substr(start, comma == std::string_view::npos ? std::string_view::npos : comma - start));
				if (!piece.empty()) {
					out.push_back(std::move(piece));
				}
				if (comma == std::string_view::npos) {
					break;
				}
				start = comma + 1;
			}
			return out;
		}

		[[nodiscard]] std::optional<std::uint32_t> ParseFormID(std::string_view a_text)
		{
			const auto s = Trim(a_text);
			if (s.empty()) {
				return std::nullopt;
			}

			int         base = 10;
			std::size_t start = 0;
			if (s.size() > 1 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
				base = 16;
				start = 2;
			}
			std::uint32_t value = 0;
			const auto    res = std::from_chars(s.data() + start, s.data() + s.size(), value, base);
			if (res.ec != std::errc{} || res.ptr != s.data() + s.size()) {
				return std::nullopt;
			}
			return value;
		}

		[[nodiscard]] float ParseFloat(std::string_view a_text, float a_default)
		{
			const auto s = Trim(a_text);
			if (s.empty()) {
				return a_default;
			}
			try {
				return std::stof(s);
			} catch (...) {
				return a_default;
			}
		}

		[[nodiscard]] RE::TESForm* ResolveForm(std::string_view a_token)
		{
			const auto trimmed = Trim(a_token);
			if (trimmed.empty()) {
				return nullptr;
			}
			if (const auto id = ParseFormID(trimmed)) {
				return SFCF::Forms::ByFormID(*id);
			}
			return SFCF::Forms::ByEditorID(trimmed);
		}

		[[nodiscard]] std::string EditorIDOf(RE::TESForm* a_form)
		{
			if (!a_form) {
				return {};
			}
			if (const auto* id = a_form->GetFormEditorID(); id && id[0] != '\0') {
				return id;
			}
			return {};
		}
	}

	Config& Config::Get()
	{
		static Config instance;
		return instance;
	}

	std::optional<WeaponBinding> Config::BindingFor(std::uint32_t a_weaponFormID) const
	{
		const auto it = _bindings.find(a_weaponFormID);
		if (it == _bindings.end()) {
			return std::nullopt;
		}
		return it->second;
	}

	std::optional<std::pair<std::uint32_t, WeaponBinding>> Config::FirstBinding() const
	{
		if (_bindings.empty()) {
			return std::nullopt;
		}
		const auto& entry = *_bindings.begin();
		return std::pair{ entry.first, entry.second };
	}

	void Config::Load()
	{
		const auto ini = SFCF::Ini::FromPluginModule(kIniName);

		_bindings.clear();

		if (!ini.Exists()) {
			_enabled = false;
			REX::WARN("[Config] '{}' not found; ShipWeaponPowers stays disabled.", ini.Path());
			return;
		}

		_enabled = ini.GetBool("General", "EnableWeaponStarbornCasting", false);
		_replaceNormalFire = ini.GetBool("General", "ReplaceNormalFire", false);
		_requireArcaneConduit = ini.GetBool("General", "RequireArcaneConduit", true);
		_drainEssence = ini.GetBool("General", "DrainEssence", true);
		_defaultEssenceCost = ParseFloat(ini.GetString("General", "DefaultEssenceCost", "0"), 0.0f);

		_scaling.baseDamage = static_cast<float>(ini.GetInt("Scaling", "BaseDamage", 100));
		_scaling.baseRadius = static_cast<float>(ini.GetInt("Scaling", "BaseRadius", 50));
		_scaling.baseDuration = static_cast<float>(ini.GetInt("Scaling", "BaseDuration", 5));
		_scaling.pilotLevelDamageScale = ParseFloat(ini.GetString("Scaling", "PilotLevelDamageScale", "2.0"), 2.0f);
		_scaling.gunnerSkillDamageScale = ParseFloat(ini.GetString("Scaling", "GunnerSkillDamageScale", "1.5"), 1.5f);
		_scaling.pilotStarbornRankRadiusScale = ParseFloat(ini.GetString("Scaling", "PilotStarbornRankRadiusScale", "3.0"), 3.0f);
		_scaling.gunnerPerkDurationScale = ParseFloat(ini.GetString("Scaling", "GunnerPerkDurationScale", "1.2"), 1.2f);
		_scaling.shipLevelDamageScale = ParseFloat(ini.GetString("Scaling", "ShipLevelDamageScale", "1.5"), 1.5f);
		_scaling.shipRankRadiusScale = ParseFloat(ini.GetString("Scaling", "ShipRankRadiusScale", "2.0"), 2.0f);
		_scaling.vascularCooldownPerLevel = ParseFloat(ini.GetString("Scaling", "VascularCooldownPerLevel", "0.02"), 0.02f);
		_scaling.mantleCooldownPerLevel = ParseFloat(ini.GetString("Scaling", "MantleCooldownPerLevel", "0.015"), 0.015f);
		_scaling.minCooldownFraction = ParseFloat(ini.GetString("Scaling", "MinCooldownFraction", "0.40"), 0.40f);
		_scaling.baseInstabilityPercent = ParseFloat(ini.GetString("Scaling", "BaseInstabilityPercent", "12.0"), 12.0f);
		_scaling.instabilityCapPerRank = ParseFloat(ini.GetString("Scaling", "InstabilityCapPerRank", "2.5"), 2.5f);

		_lowHullBonusChance = static_cast<float>(ini.GetInt("Chance", "LowHullBonusChance", 0));
		const auto defaultCooldown = ParseFloat(ini.GetString("Chance", "DefaultCooldownSeconds", "5"), 5.0f);
		const auto defaultChance = ParseFloat(ini.GetString("Chance", "BaseChancePercent", "100"), 100.0f);

		_gunnerBonusPerkID = ParseFormID(ini.GetString("Stats", "GunnerBonusPerkID", "0")).value_or(0);
		_gunnerSkillEditorID = ini.GetString("Stats", "GunnerSkillEditorID", "");

		_fireHookSignature = ini.GetString("Hooks", "ShipWeaponFireSignature", "");
		_useWeaponFiredEventFallback = ini.GetBool("Hooks", "UseWeaponFiredEventFallback", true);
		_fireHookProbe = ini.GetBool("Hooks", "FireHookProbe", false);
		_fireHookID = static_cast<std::uint64_t>(ini.GetInt("Hooks", "FireHookID", 105260));

		_requirements.requireStarbornPilot = ini.GetBool("Requirements", "RequireStarbornPilot", true);
		_requirements.requireSeatAbility = ini.GetBool("Requirements", "RequireSeatAbility", true);
		_requirements.starbornKeywordEditorID = ini.GetString("Requirements", "StarbornKeywordEditorID", "");
		_requirements.seatFurnitureKeywords = SplitList(ini.GetString(
			"Requirements", "SeatFurnitureKeywords", "SWP_KW_StarbornPilotSeat,AnimFurnPilotSeatStarborn"));
		_requirements.minStarPowerPercent = ParseFloat(ini.GetString("Requirements", "MinStarPowerPercent", "0"), 0.0f);
		_requirements.defaultStarPowerCost = ParseFloat(ini.GetString("Requirements", "DefaultStarPowerCost", "25"), 25.0f);

		_perkIntegration.enabled = ini.GetBool("PerkIntegration", "Enabled", true);
		_perkIntegration.excludeSummonPowers = ini.GetBool("PerkIntegration", "ExcludeSummonPowers", true);
		_perkIntegration.starbornKeywordFilter = ini.GetString("PerkIntegration", "StarbornKeywordFilter", "Starborn");

		_biometal.requireHull = ini.GetBool("Biometal", "bRequireHull", _biometal.requireHull);
		_biometal.keywordEditorID = ini.GetString("Biometal", "sHullKeyword", _biometal.keywordEditorID);
		_biometal.levelActorValue = ini.GetString("Biometal", "sLevelActorValue", _biometal.levelActorValue);
		_biometal.maxLevel = static_cast<int>(ini.GetUInt("Biometal", "uMaxLevel", static_cast<std::uint64_t>(_biometal.maxLevel)));
		_biometal.levelsPerUnity = static_cast<int>(std::min<std::uint64_t>(10, ini.GetUInt("Biometal", "uLevelsPerUnity", 2)));
		_biometal.xpBonusPerUnity = ini.GetFloat("Biometal", "fXpBonusPerUnity", 0.10f);
		_biometal.growFromCombat = ini.GetBool("Biometal", "bGrowFromCombat", _biometal.growFromCombat);
		_biometal.xpPerLevel = ini.GetFloat("Biometal", "fXpPerLevel", _biometal.xpPerLevel);
		_biometal.xpLevelCurve = ini.GetFloat("Biometal", "fXpLevelCurve", _biometal.xpLevelCurve);
		_biometal.xpCast = ini.GetFloat("Biometal", "fXpCast", _biometal.xpCast);
		_biometal.xpPulseLoad = ini.GetFloat("Biometal", "fXpPulseLoad", _biometal.xpPulseLoad);
		_biometal.xpOverload = ini.GetFloat("Biometal", "fXpOverload", _biometal.xpOverload);
		_biometal.xpDamage = ini.GetFloat("Biometal", "fXpDamage", _biometal.xpDamage);
		_biometal.xpHostileDamage = ini.GetFloat("Biometal", "fXpHostileDamage", _biometal.xpHostileDamage);
		_biometal.xpCapture = ini.GetFloat("Biometal", "fXpCapture", _biometal.xpCapture);
		_biometal.xpDestroy = ini.GetFloat("Biometal", "fXpDestroy", _biometal.xpDestroy);
		_biometal.xpCaptainOff = ini.GetFloat("Biometal", "fXpCaptainOff", _biometal.xpCaptainOff);
		_biometal.huntRange = ini.GetFloat("Biometal", "fHuntRange", _biometal.huntRange);
		_biometal.heartPerLevel = ini.GetFloat("Biometal", "fHeartPerLevel", _biometal.heartPerLevel);
		_biometal.lungsPerLevel = ini.GetFloat("Biometal", "fLungsPerLevel", _biometal.lungsPerLevel);
		_biometal.vascularPerLevel = ini.GetFloat("Biometal", "fVascularPerLevel", _biometal.vascularPerLevel);
		_biometal.mantlePerLevel = ini.GetFloat("Biometal", "fMantlePerLevel", _biometal.mantlePerLevel);
		_biometal.instabilityCapPerLevel = ini.GetFloat("Biometal", "fInstabilityCapPerLevel", _biometal.instabilityCapPerLevel);
		_biometal.glandPerLevel = ini.GetFloat("Biometal", "fGlandPerLevel", _biometal.glandPerLevel);
		{
			const auto ranks = Trim(ini.GetString("Biometal", "sRankAtLevels", "5,10,15,20"));
			std::vector<int> parsed;
			std::size_t start = 0;
			while (start <= ranks.size()) {
				auto end = ranks.find(',', start);
				if (end == std::string::npos) {
					end = ranks.size();
				}
				const int n = static_cast<int>(ParseFloat(ranks.substr(start, end - start), 0.0f));
				if (n > 0) {
					parsed.push_back(n);
				}
				if (end == ranks.size()) {
					break;
				}
				start = end + 1;
			}
			if (!parsed.empty()) {
				_biometal.rankAtLevels = std::move(parsed);
			}
		}

		_organs.enabled = ini.GetBool("Organs", "bEnableRuntime", true);
		_organs.heart = ParseHullMaterial(ini.GetString("Organs", "HeartMaterial", "liquidiron"));
		_organs.lungs = ParseHullMaterial(ini.GetString("Organs", "LungsMaterial", "gel"));
		_organs.mantle = ParseHullMaterial(ini.GetString("Organs", "MantleMaterial", "plasma_thread"));
		_organs.vascular = ParseHullMaterial(ini.GetString("Organs", "VascularMaterial", "liquidiron"));
		_organs.glands = ParseHullMaterial(ini.GetString("Organs", "GlandsMaterial", "gel"));
		_organs.mesh = ParseHullMaterial(ini.GetString("Organs", "MeshMaterial", "gel"));
		_organs.eggChamber = ParseHullMaterial(ini.GetString("Organs", "EggMaterial", "plasma_thread"));
		_organs.pulseHz = ini.GetFloat("Organs", "fPulseHz", _organs.pulseHz);
		_organs.instabilityDecay = ini.GetFloat("Organs", "fInstabilityDecay", _organs.instabilityDecay);
		_organs.castInstability = ini.GetFloat("Organs", "fCastInstability", _organs.castInstability);
		_organs.thrustInstability = ini.GetFloat("Organs", "fThrustInstability", _organs.thrustInstability);
		_organs.damageInstability = ini.GetFloat("Organs", "fDamageInstability", _organs.damageInstability);
		_organs.regenPerPulse = ini.GetFloat("Organs", "fRegenPerPulse", _organs.regenPerPulse);
		_organs.organRegenPerPulse = ini.GetFloat("Organs", "fOrganRegenPerPulse", _organs.organRegenPerPulse);
		_organs.instabilityRepairPerPulse = ini.GetFloat("Organs", "fInstabilityRepairPerPulse", _organs.instabilityRepairPerPulse);
		_organs.overloadHullDamage = ini.GetFloat("Organs", "fOverloadHullDamage", _organs.overloadHullDamage);
		_organs.vascularOverload = ini.GetFloat("Organs", "fVascularOverload", _organs.vascularOverload);
		_organs.mutationAt = ini.GetFloat("Organs", "fMutationAt", _organs.mutationAt);
		_organs.catastropheAt = ini.GetFloat("Organs", "fCatastropheAt", _organs.catastropheAt);
		_organs.meshLerp = ini.GetFloat("Organs", "fMeshLerp", _organs.meshLerp);
		_organs.defaultPressure = ini.GetFloat("Organs", "fDefaultPressure", _organs.defaultPressure);
		_organs.minThrust = ini.GetFloat("Organs", "fMinThrust", _organs.minThrust);
		_organs.maxThrust = ini.GetFloat("Organs", "fMaxThrust", _organs.maxThrust);
		_organs.parasiticLeech = ini.GetFloat("Organs", "fParasiticLeech", _organs.parasiticLeech);
		_organs.havokThrust = ini.GetBool("Organs", "bHavokThrust", _organs.havokThrust);
		_organs.bioMeshInput = ini.GetBool("Organs", "bBioMeshInput", _organs.bioMeshInput);
		_organs.thrustKick = ini.GetFloat("Organs", "fThrustKick", _organs.thrustKick);
		_organs.boostPressure = ini.GetFloat("Organs", "fBoostPressure", _organs.boostPressure);
		_organs.cruisePressure = ini.GetFloat("Organs", "fCruisePressure", _organs.cruisePressure);

		if (_organs.enabled) {
			REX::INFO(
				"[Config] biometal organs on (heart={} mantle={} pulse={:.2f}Hz)",
				HullMaterialName(_organs.heart),
				HullMaterialName(_organs.mantle),
				_organs.pulseHz);
		}

		_aether.enabled = ini.GetBool("Aether", "bEnableAether", _aether.enabled);
		_aether.maxAether = ini.GetFloat("Aether", "fMaxAether", _aether.maxAether);
		_aether.maxPerLevel = ini.GetFloat("Aether", "fMaxPerLevel", _aether.maxPerLevel);
		_aether.maxPerRank = ini.GetFloat("Aether", "fMaxPerRank", _aether.maxPerRank);
		_aether.regenBase = ini.GetFloat("Aether", "fRegenBase", _aether.regenBase);
		_aether.lungOxygenBias = ini.GetFloat("Aether", "fLungOxygenBias", _aether.lungOxygenBias);
		_aether.lungOxygenScale = ini.GetFloat("Aether", "fLungOxygenScale", _aether.lungOxygenScale);
		_aether.glandPassive = ini.GetFloat("Aether", "fGlandPassive", _aether.glandPassive);
		_aether.instabilityFactor = ini.GetFloat("Aether", "fInstabilityFactor", _aether.instabilityFactor);
		_aether.curveLowUntil = ini.GetFloat("Aether", "fCurveLowUntil", _aether.curveLowUntil);
		_aether.curveHighFrom = ini.GetFloat("Aether", "fCurveHighFrom", _aether.curveHighFrom);
		_aether.curveLow = ini.GetFloat("Aether", "fCurveLow", _aether.curveLow);
		_aether.curveMid = ini.GetFloat("Aether", "fCurveMid", _aether.curveMid);
		_aether.curveHigh = ini.GetFloat("Aether", "fCurveHigh", _aether.curveHigh);
		_aether.overdriveInstability = ini.GetFloat("Aether", "fOverdriveInstability", _aether.overdriveInstability);
		_aether.spellCost = ini.GetFloat("Aether", "fSpellCost", _aether.spellCost);
		_aether.spellCostPerHex = ini.GetFloat("Aether", "fSpellCostPerHex", _aether.spellCostPerHex);
		_aether.misfireRefund = ini.GetFloat("Aether", "fMisfireRefund", _aether.misfireRefund);
		_aether.starveShotFrac = ini.GetFloat("Aether", "fStarveShotFrac", _aether.starveShotFrac);
		_aether.instabilityPerSpent = ini.GetFloat("Aether", "fInstabilityPerSpent", _aether.instabilityPerSpent);
		_aether.idleCost = ini.GetFloat("Aether", "fIdleCost", _aether.idleCost);
		_aether.cruiseCost = ini.GetFloat("Aether", "fCruiseCost", _aether.cruiseCost);
		_aether.boostCost = ini.GetFloat("Aether", "fBoostCost", _aether.boostCost);
		_aether.kickCost = ini.GetFloat("Aether", "fKickCost", _aether.kickCost);
		_aether.hopCost = ini.GetFloat("Aether", "fHopCost", _aether.hopCost);
		_aether.riftDiveCost = ini.GetFloat("Aether", "fRiftDiveCost", _aether.riftDiveCost);
		_aether.thrustCostInstability = ini.GetFloat("Aether", "fThrustCostInstability", _aether.thrustCostInstability);
		_aether.starveAt = ini.GetFloat("Aether", "fStarveAt", _aether.starveAt);
		_aether.starveThrustMul = ini.GetFloat("Aether", "fStarveThrustMul", _aether.starveThrustMul);
		_aether.repairCost = ini.GetFloat("Aether", "fRepairCost", _aether.repairCost);
		_aether.repairSkipBelow = ini.GetFloat("Aether", "fRepairSkipBelow", _aether.repairSkipBelow);
		_aether.absorbFraction = ini.GetFloat("Aether", "fAbsorbFraction", _aether.absorbFraction);
		_aether.absorbMaxPerHit = ini.GetFloat("Aether", "fAbsorbMaxPerHit", _aether.absorbMaxPerHit);
		_aether.riftAmbient = ini.GetFloat("Aether", "fRiftAmbient", _aether.riftAmbient);
		_aether.riftRange = ini.GetFloat("Aether", "fRiftRange", _aether.riftRange);
		_aether.bloomCost = ini.GetFloat("Aether", "fBloomCost", _aether.bloomCost);
		_aether.bloomDump = ini.GetFloat("Aether", "fBloomDump", _aether.bloomDump);
		_aether.bloomHeal = ini.GetFloat("Aether", "fBloomHeal", _aether.bloomHeal);
		_aether.bloomCooldown = ini.GetFloat("Aether", "fBloomCooldown", _aether.bloomCooldown);
		_aether.riftVentCost = ini.GetFloat("Aether", "fRiftVentCost", _aether.riftVentCost);
		_aether.riftVentDump = ini.GetFloat("Aether", "fRiftVentDump", _aether.riftVentDump);
		_aether.riftVentCooldown = ini.GetFloat("Aether", "fRiftVentCooldown", _aether.riftVentCooldown);
		_aether.riftVentWound = ini.GetFloat("Aether", "fRiftVentWound", _aether.riftVentWound);
		_aether.ventInput = ini.GetBool("Aether", "bVentInput", _aether.ventInput);
		if (_aether.enabled) {
			REX::INFO(
				"[Config] aether on (max={:.0f} regen={:.1f}/s spell={:.1f} kick={:.1f})",
				_aether.maxAether,
				_aether.regenBase,
				_aether.spellCost,
				_aether.kickCost);
		}

		_compiler.enabled = ini.GetBool("WeaponCompiler", "bEnableCompiler", _compiler.enabled);
		_compiler.damageScale = ini.GetFloat("WeaponCompiler", "fDamageScale", _compiler.damageScale);
		_compiler.rangeScale = ini.GetFloat("WeaponCompiler", "fRangeScale", _compiler.rangeScale);
		_compiler.durationScale = ini.GetFloat("WeaponCompiler", "fDurationScale", _compiler.durationScale);
		_compiler.hexCellMeters = ini.GetFloat("WeaponCompiler", "fHexCellMeters", _compiler.hexCellMeters);
		_compiler.hexCooldown = ini.GetFloat("WeaponCompiler", "fHexCooldown", _compiler.hexCooldown);
		_compiler.diminishPerRepeat = ini.GetFloat("WeaponCompiler", "fDiminishPerRepeat", _compiler.diminishPerRepeat);
		_compiler.activeDecay = ini.GetFloat("WeaponCompiler", "fActiveDecay", _compiler.activeDecay);
		_compiler.baseActiveCap = static_cast<int>(ini.GetInt("WeaponCompiler", "iBaseActiveCap", _compiler.baseActiveCap));
		_compiler.boltAether = ini.GetFloat("WeaponCompiler", "fBoltAether", _compiler.boltAether);
		_compiler.lanceAether = ini.GetFloat("WeaponCompiler", "fLanceAether", _compiler.lanceAether);
		_compiler.orbAether = ini.GetFloat("WeaponCompiler", "fOrbAether", _compiler.orbAether);
		_compiler.barrageAether = ini.GetFloat("WeaponCompiler", "fBarrageAether", _compiler.barrageAether);
		_compiler.riftAether = ini.GetFloat("WeaponCompiler", "fRiftAether", _compiler.riftAether);
		_compiler.fieldAether = ini.GetFloat("WeaponCompiler", "fFieldAether", _compiler.fieldAether);
		_compiler.tetherAether = ini.GetFloat("WeaponCompiler", "fTetherAether", _compiler.tetherAether);
		_compiler.chaosAether = ini.GetFloat("WeaponCompiler", "fChaosAether", _compiler.chaosAether);
		if (_compiler.enabled) {
			REX::INFO(
				"[Config] weapon compiler on (dmg×{:.2f} range×{:.2f} dur×{:.2f})",
				_compiler.damageScale,
				_compiler.rangeScale,
				_compiler.durationScale);
		}

		_transcendence.enabled = ini.GetBool(
			"BiometalRegistry",
			"bEnableRegistry",
			ini.GetBool("Transcendence", "bEnableRegistry", _transcendence.enabled));
		_transcendence.registryPath = ini.GetString(
			"BiometalRegistry",
			"sRegistryPath",
			ini.GetString("Transcendence", "sRegistryPath", _transcendence.registryPath));
		_transcendence.defaultFamily = ini.GetString(
			"BiometalRegistry",
			"sDefaultFamily",
			ini.GetString("Transcendence", "sDefaultFamily", _transcendence.defaultFamily));
		_transcendence.sharkKeyword = ini.GetString(
			"BiometalRegistry",
			"sSharkKeyword",
			ini.GetString("Transcendence", "sSharkKeyword", _transcendence.sharkKeyword));
		_transcendence.voidSharkKeyword = ini.GetString(
			"BiometalRegistry",
			"sVoidSharkKeyword",
			ini.GetString("Transcendence", "sVoidSharkKeyword", _transcendence.voidSharkKeyword));

		_novaDrift.enabled = ini.GetBool("NovaDriftOption", "bEnabled", _novaDrift.enabled);
		_novaDrift.registerWeapons = ini.GetBool("NovaDriftOption", "bRegisterWeapons", _novaDrift.registerWeapons);
		_novaDrift.registerShields = ini.GetBool("NovaDriftOption", "bRegisterShields", _novaDrift.registerShields);
		_novaDrift.registerMods = ini.GetBool("NovaDriftOption", "bRegisterMods", _novaDrift.registerMods);
		_novaDrift.registerShips = ini.GetBool("NovaDriftOption", "bRegisterShips", _novaDrift.registerShips);
		_novaDrift.useDataTextures = ini.GetBool("NovaDriftOption", "bUseDataTextures", _novaDrift.useDataTextures);
		_novaDrift.assetRoot = ini.GetString("NovaDriftOption", "sAssetRoot", _novaDrift.assetRoot);
		_novaDrift.registryPath = ini.GetString("NovaDriftOption", "sRegistryPath", _novaDrift.registryPath);
		_novaDrift.defaultChamber = ini.GetString("NovaDriftOption", "sDefaultChamber", _novaDrift.defaultChamber);
		_novaDrift.registerShips = false;
		if (_novaDrift.enabled) {
			REX::INFO(
				"[Config] Nova Drift option on (weapons={} shields={} mods={} ships=0 chamber={})",
				_novaDrift.registerWeapons,
				_novaDrift.registerShields,
				_novaDrift.registerMods,
				_novaDrift.defaultChamber);
		}

		_eggs.enabled = ini.GetBool("EggChamber", "bEnableEggChamber", _eggs.enabled);
		_eggs.material = ParseHullMaterial(ini.GetString("EggChamber", "EggMaterial", "plasma_thread"));
		_organs.eggChamber = _eggs.material;
		_eggs.rebuildSeconds = ini.GetFloat("EggChamber", "fRebuildSeconds", _eggs.rebuildSeconds);
		_eggs.baseCap = static_cast<int>(ini.GetInt("EggChamber", "iBaseCap", _eggs.baseCap));
		_eggs.capPerRank = static_cast<int>(ini.GetInt("EggChamber", "iCapPerRank", _eggs.capPerRank));
		_eggs.hardCap = static_cast<int>(ini.GetInt("EggChamber", "iHardCap", _eggs.hardCap));
		_eggs.hatchAether = ini.GetFloat("EggChamber", "fHatchAether", _eggs.hatchAether);
		_eggs.barrageSpend = static_cast<int>(ini.GetInt("EggChamber", "iBarrageSpend", _eggs.barrageSpend));
		_eggs.orbSpend = static_cast<int>(ini.GetInt("EggChamber", "iOrbSpend", _eggs.orbSpend));

		_voidSquid.enabled = ini.GetBool("VoidSquid", "bEnableVoidSquid", _voidSquid.enabled);
		_voidSquid.keyword = ini.GetString("VoidSquid", "sKeyword", _voidSquid.keyword);
		_voidSquid.tentacleCount = static_cast<int>(ini.GetInt("VoidSquid", "iTentacleCount", _voidSquid.tentacleCount));
		_voidSquid.jetMul = ini.GetFloat("VoidSquid", "fJetMul", _voidSquid.jetMul);
		_voidSquid.tentacleCooldown = ini.GetFloat("VoidSquid", "fTentacleCooldown", _voidSquid.tentacleCooldown);
		_voidSquid.lashCost = ini.GetFloat("VoidSquid", "fLashCost", _voidSquid.lashCost);
		_voidSquid.whipCost = ini.GetFloat("VoidSquid", "fWhipCost", _voidSquid.whipCost);
		_voidSquid.pulseCost = ini.GetFloat("VoidSquid", "fPulseCost", _voidSquid.pulseCost);
		_voidSquid.grabCost = ini.GetFloat("VoidSquid", "fGrabCost", _voidSquid.grabCost);
		_voidSquid.channelCost = ini.GetFloat("VoidSquid", "fChannelCost", _voidSquid.channelCost);
		_voidSquid.graspCost = ini.GetFloat("VoidSquid", "fGraspCost", _voidSquid.graspCost);
		_voidSquid.graspDuration = ini.GetFloat("VoidSquid", "fGraspDuration", _voidSquid.graspDuration);
		_voidSquid.graspRange = ini.GetFloat("VoidSquid", "fGraspRange", _voidSquid.graspRange);
		_voidSquid.graspCone = ini.GetFloat("VoidSquid", "fGraspCone", _voidSquid.graspCone);
		_voidSquid.graspTentacles = static_cast<int>(ini.GetInt("VoidSquid", "iGraspTentacles", _voidSquid.graspTentacles));
		_voidSquid.beakCost = ini.GetFloat("VoidSquid", "fBeakCost", _voidSquid.beakCost);
		_voidSquid.beakDamage = ini.GetFloat("VoidSquid", "fBeakDamage", _voidSquid.beakDamage);
		_voidSquid.beakMaxInstability = ini.GetFloat("VoidSquid", "fBeakMaxInstability", _voidSquid.beakMaxInstability);
		_voidSquid.beakCooldown = ini.GetFloat("VoidSquid", "fBeakCooldown", _voidSquid.beakCooldown);
		_voidSquid.beakPullImpulse = ini.GetFloat("VoidSquid", "fBeakPullImpulse", _voidSquid.beakPullImpulse);
		_voidSquid.tentacleCount = std::clamp(_voidSquid.tentacleCount, 1, 8);
		_voidSquid.graspTentacles = std::clamp(_voidSquid.graspTentacles, 2, 8);

		_armor.enabled = ini.GetBool("Armor", "bEnableArmor", _armor.enabled);
		_armor.plateCount = static_cast<int>(ini.GetInt("Armor", "iPlateCount", _armor.plateCount));
		_armor.absorbFraction = ini.GetFloat("Armor", "fAbsorbFraction", _armor.absorbFraction);
		_armor.armorRegenPerPulse = ini.GetFloat("Armor", "fArmorRegenPerPulse", _armor.armorRegenPerPulse);
		_armor.ruptureInstability = ini.GetFloat("Armor", "fRuptureInstability", _armor.ruptureInstability);
		_armor.spillInstabilityMul = ini.GetFloat("Armor", "fSpillInstabilityMul", _armor.spillInstabilityMul);
		_armor.spillOrganLoad = ini.GetFloat("Armor", "fSpillOrganLoad", _armor.spillOrganLoad);
		_armor.regenIron = ini.GetFloat("Armor", "fRegenIron", _armor.regenIron);
		_armor.regenGel = ini.GetFloat("Armor", "fRegenGel", _armor.regenGel);
		_armor.regenCryo = ini.GetFloat("Armor", "fRegenCryo", _armor.regenCryo);
		_armor.regenRift = ini.GetFloat("Armor", "fRegenRift", _armor.regenRift);
		_armor.regenPlasma = ini.GetFloat("Armor", "fRegenPlasma", _armor.regenPlasma);
		_armor.absorbIron = ini.GetFloat("Armor", "fAbsorbIron", _armor.absorbIron);
		_armor.absorbGel = ini.GetFloat("Armor", "fAbsorbGel", _armor.absorbGel);
		_armor.absorbCryo = ini.GetFloat("Armor", "fAbsorbCryo", _armor.absorbCryo);
		_armor.absorbRift = ini.GetFloat("Armor", "fAbsorbRift", _armor.absorbRift);
		_armor.absorbPlasma = ini.GetFloat("Armor", "fAbsorbPlasma", _armor.absorbPlasma);
		_armor.cryoHpCap = ini.GetFloat("Armor", "fCryoHpCap", _armor.cryoHpCap);
		_armor.veilAbsorbFraction = ini.GetFloat("Armor", "fVeilAbsorbFraction", _armor.veilAbsorbFraction);
		_armor.plateCount = std::clamp(_armor.plateCount, 1, static_cast<int>(kArmorPlateCount));
		_armor.absorbFraction = std::clamp(_armor.absorbFraction, 0.0f, 1.0f);
		_armor.veilAbsorbFraction = std::clamp(_armor.veilAbsorbFraction, 0.0f, 1.0f);
		_armor.cryoHpCap = std::clamp(_armor.cryoHpCap, 0.20f, 1.0f);

		_mutagen.enabled = ini.GetBool("Mutagen", "bEnableOnset", _mutagen.enabled);
		_mutagen.injectInstability = ini.GetFloat("Mutagen", "fInjectInstability", _mutagen.injectInstability);
		_mutagen.onsetSeconds = ini.GetFloat("Mutagen", "fOnsetSeconds", _mutagen.onsetSeconds);
		_mutagen.burstFx = ini.GetBool("Mutagen", "bBurstFx", _mutagen.burstFx);
		_mutagen.injectInstability = std::clamp(_mutagen.injectInstability, 0.0f, 1.0f);
		_mutagen.onsetSeconds = std::clamp(_mutagen.onsetSeconds, 0.5f, 30.0f);

		_resize.enabled = ini.GetBool("Resize", "bEnableResize", _resize.enabled);
		_resize.scaleOccupants = ini.GetBool("Resize", "bScaleOccupants", _resize.scaleOccupants);
		_resize.minScale = ini.GetFloat("Resize", "fMinScale", _resize.minScale);
		_resize.maxScale = ini.GetFloat("Resize", "fMaxScale", _resize.maxScale);
		_resize.blendPerSecond = ini.GetFloat("Resize", "fBlendPerSecond", _resize.blendPerSecond);
		_resize.growthSurgeMul = ini.GetFloat("Resize", "fGrowthSurgeMul", _resize.growthSurgeMul);
		_resize.growthSurgeSeconds = ini.GetFloat("Resize", "fGrowthSurgeSeconds", _resize.growthSurgeSeconds);
		_resize.minScale = std::clamp(_resize.minScale, 0.40f, 1.0f);
		_resize.maxScale = std::clamp(_resize.maxScale, 1.0f, 4.0f);
		if (_resize.maxScale < _resize.minScale) {
			_resize.maxScale = _resize.minScale;
		}
		_resize.blendPerSecond = std::clamp(_resize.blendPerSecond, 0.10f, 8.0f);
		_resize.growthSurgeMul = std::clamp(_resize.growthSurgeMul, 1.0f, 2.0f);
		_resize.growthSurgeSeconds = std::clamp(_resize.growthSurgeSeconds, 0.5f, 30.0f);

		_shipCast.enabled = ini.GetBool("ShipCast", "bEnableShipCastGate", _shipCast.enabled);
		{
			_shipCast.forbidEditorIDs.clear();
			const auto raw = ini.GetString("ShipCast", "ForbidEditorIDs", "");
			std::size_t start = 0;
			while (start <= raw.size()) {
				const auto comma = raw.find(',', start);
				const auto piece = Trim(std::string_view{ raw }.substr(
					start,
					comma == std::string::npos ? std::string::npos : comma - start));
				if (!piece.empty()) {
					_shipCast.forbidEditorIDs.push_back(piece);
				}
				if (comma == std::string::npos) {
					break;
				}
				start = comma + 1;
			}
		}

		_swallow.enabled = ini.GetBool("Swallow", "bEnableSwallow", _swallow.enabled);
		_swallow.range = ini.GetFloat("Swallow", "fRange", _swallow.range);
		_swallow.digestSeconds = ini.GetFloat("Swallow", "fDigestSeconds", _swallow.digestSeconds);
		_swallow.escapeNeed = ini.GetFloat("Swallow", "fEscapeNeed", _swallow.escapeNeed);
		_swallow.cooldown = ini.GetFloat("Swallow", "fCooldown", _swallow.cooldown);
		_swallow.aetherCost = ini.GetFloat("Swallow", "fAetherCost", _swallow.aetherCost);
		_swallow.aetherGrant = ini.GetFloat("Swallow", "fAetherGrant", _swallow.aetherGrant);
		_swallow.preyWoundPerSecond = ini.GetFloat("Swallow", "fPreyWoundPerSecond", _swallow.preyWoundPerSecond);
		_swallow.pullImpulse = ini.GetFloat("Swallow", "fPullImpulse", _swallow.pullImpulse);
		_swallow.stunSeconds = ini.GetFloat("Swallow", "fStunSeconds", _swallow.stunSeconds);
		_swallow.range = std::clamp(_swallow.range, 200.0f, 4000.0f);
		_swallow.digestSeconds = std::clamp(_swallow.digestSeconds, 2.0f, 30.0f);
		_swallow.escapeNeed = std::clamp(_swallow.escapeNeed, 0.05f, 0.80f);
		_swallow.cooldown = std::clamp(_swallow.cooldown, 2.0f, 60.0f);
		_swallow.stunSeconds = std::clamp(_swallow.stunSeconds, 0.5f, 8.0f);

		_spine.enabled = ini.GetBool("Spine", "bEnableSpine", _spine.enabled);
		_spine.segmentEditorID = ini.GetString("Spine", "sSegmentEditorID", _spine.segmentEditorID);
		_spine.segPerLevel = static_cast<int>(ini.GetInt("Spine", "iSegPerLevel", _spine.segPerLevel));
		_spine.maxSegments = static_cast<int>(ini.GetInt("Spine", "iMaxSegments", _spine.maxSegments));
		_spine.spacing = ini.GetFloat("Spine", "fSpacing", _spine.spacing);
		_spine.headSpacing = ini.GetFloat("Spine", "fHeadSpacing", _spine.headSpacing);
		_spine.segScale = ini.GetFloat("Spine", "fSegScale", _spine.segScale);
		_spine.blendPerSecond = ini.GetFloat("Spine", "fBlendPerSecond", _spine.blendPerSecond);
		_spine.claimRange = ini.GetFloat("Spine", "fClaimRange", _spine.claimRange);
		_spine.segPerLevel = std::clamp(_spine.segPerLevel, 1, 20);
		_spine.maxSegments = std::clamp(_spine.maxSegments, 0, 24);
		_spine.spacing = std::clamp(_spine.spacing, 1.0f, 40.0f);
		_spine.headSpacing = std::clamp(_spine.headSpacing, 1.0f, 40.0f);
		_spine.segScale = std::clamp(_spine.segScale, 0.15f, 1.50f);
		_spine.blendPerSecond = std::clamp(_spine.blendPerSecond, 0.50f, 24.0f);
		_spine.claimRange = std::clamp(_spine.claimRange, 8.0f, 400.0f);

		if (_transcendence.enabled) {
			REX::INFO(
				"[Config] transcendence registry on (family={} sharkKw={} voidSharkKw={})",
				_transcendence.defaultFamily,
				_transcendence.sharkKeyword,
				_transcendence.voidSharkKeyword);
		}
		if (_voidSquid.enabled) {
			REX::INFO(
				"[Config] void squid on (tentacles={} keyword={})",
				_voidSquid.tentacleCount,
				_voidSquid.keyword);
		}
		if (_armor.enabled) {
			REX::INFO(
				"[Config] armor on (plates={} absorb={:.2f} regen={:.3f}/pulse)",
				_armor.plateCount,
				_armor.absorbFraction,
				_armor.armorRegenPerPulse);
		}
		if (_mutagen.enabled) {
			REX::INFO(
				"[Config] mutagen onset on (inject={:.2f} onset={:.1f}s)",
				_mutagen.injectInstability,
				_mutagen.onsetSeconds);
		}
		if (_resize.enabled) {
			REX::INFO(
				"[Config] hull resize on (scale {:.2f}..{:.2f} blend={:.2f}/s occupants={})",
				_resize.minScale,
				_resize.maxScale,
				_resize.blendPerSecond,
				_resize.scaleOccupants ? 1 : 0);
		}
		if (_shipCast.enabled) {
			REX::INFO(
				"[Config] ship-cast gate on (extra forbid ids={})",
				_shipCast.forbidEditorIDs.size());
		}
		if (_swallow.enabled) {
			REX::INFO(
				"[Config] whale swallow on (range={:.0f} digest={:.1f}s)",
				_swallow.range,
				_swallow.digestSeconds);
		}
		if (_spine.enabled) {
			REX::INFO(
				"[Config] leviathan spine on (stat={} per={} max={} gap={:.1f})",
				_spine.segmentEditorID,
				_spine.segPerLevel,
				_spine.maxSegments,
				_spine.spacing);
		}

		_shield.enabled = ini.GetBool("Shield", "bEnableShield", _shield.enabled);
		_shield.healthAV = ini.GetString("Shield", "sHealthAV", _shield.healthAV);
		_shield.maxAV = ini.GetString("Shield", "sMaxAV", _shield.maxAV);
		_shield.regenPerSecond = ini.GetFloat("Shield", "fRegenPerSecond", _shield.regenPerSecond);
		_shield.damageInstability = ini.GetFloat("Shield", "fDamageInstability", _shield.damageInstability);
		_shield.collapseInstability = ini.GetFloat("Shield", "fCollapseInstability", _shield.collapseInstability);
		_shield.collapseHullWound = ini.GetFloat("Shield", "fCollapseHullWound", _shield.collapseHullWound);
		_shield.overloadAt = ini.GetFloat("Shield", "fOverloadAt", _shield.overloadAt);
		_shield.flickerAt = ini.GetFloat("Shield", "fFlickerAt", _shield.flickerAt);
		_shield.catastrophicAt = ini.GetFloat("Shield", "fCatastrophicAt", _shield.catastrophicAt);
		_shield.phaseHealFrac = ini.GetFloat("Shield", "fPhaseHealFrac", _shield.phaseHealFrac);
		_shield.parasiticLeech = ini.GetFloat("Shield", "fParasiticLeech", _shield.parasiticLeech);
		_shield.cryoShatterTaken = ini.GetFloat("Shield", "fCryoShatterTaken", _shield.cryoShatterTaken);
		_shield.armorIronMaxMul = ini.GetFloat("Shield", "fArmorIronMaxMul", _shield.armorIronMaxMul);
		_shield.armorGelRegenMul = ini.GetFloat("Shield", "fArmorGelRegenMul", _shield.armorGelRegenMul);
		_shield.armorCryoRegenMul = ini.GetFloat("Shield", "fArmorCryoRegenMul", _shield.armorCryoRegenMul);
		_shield.armorRiftPhaseMul = ini.GetFloat("Shield", "fArmorRiftPhaseMul", _shield.armorRiftPhaseMul);
		_shield.armorPlasmaSensMul = ini.GetFloat("Shield", "fArmorPlasmaSensMul", _shield.armorPlasmaSensMul);
		_shield.regenIron = ini.GetFloat("Shield", "fRegenIron", _shield.regenIron);
		_shield.regenGel = ini.GetFloat("Shield", "fRegenGel", _shield.regenGel);
		_shield.regenCryo = ini.GetFloat("Shield", "fRegenCryo", _shield.regenCryo);
		_shield.regenRift = ini.GetFloat("Shield", "fRegenRift", _shield.regenRift);
		_shield.regenPlasma = ini.GetFloat("Shield", "fRegenPlasma", _shield.regenPlasma);
		_shield.maxIron = ini.GetFloat("Shield", "fMaxIron", _shield.maxIron);
		_shield.maxGel = ini.GetFloat("Shield", "fMaxGel", _shield.maxGel);
		_shield.maxCryo = ini.GetFloat("Shield", "fMaxCryo", _shield.maxCryo);
		_shield.maxRift = ini.GetFloat("Shield", "fMaxRift", _shield.maxRift);
		_shield.maxPlasma = ini.GetFloat("Shield", "fMaxPlasma", _shield.maxPlasma);
		_shield.overloadAt = std::clamp(_shield.overloadAt, 0.20f, 1.50f);
		_shield.flickerAt = std::clamp(_shield.flickerAt, 0.05f, _shield.overloadAt);
		_shield.catastrophicAt = std::clamp(_shield.catastrophicAt, _shield.overloadAt, 2.0f);
		_shield.phaseHealFrac = std::clamp(_shield.phaseHealFrac, 0.0f, 1.0f);
		if (_shield.enabled) {
			REX::INFO(
				"[Config] shield bio-field on (regen={:.3f}/s av={} maxAv={})",
				_shield.regenPerSecond,
				_shield.healthAV,
				_shield.maxAV);
		}

		// [WeaponPowerMap]: weapon = spell[,chance][,cooldown][,starPowerCost][,shipPowerCost][,school][,essenceCost][,minRank][,material]
		// weapon/spell may be a Form ID or an editor ID (Arc_Spell_Solarlance).
		// material is any Catalog name (ice, flesh, gel…). Omitted uses DefaultMaterialName(school).
		for (const auto& [key, value] : ini.GetSectionPairs("WeaponPowerMap")) {
			WeaponBinding binding{};
			binding.baseChancePercent = defaultChance;
			binding.cooldownSeconds = defaultCooldown;
			bool essenceSpecified = false;

			std::string_view v{ value };
			std::size_t      field = 0;
			std::size_t      start = 0;
			while (start <= v.size()) {
				auto end = v.find(',', start);
				if (end == std::string_view::npos) {
					end = v.size();
				}
				const auto tok = v.substr(start, end - start);
				switch (field) {
				case 0:
					if (const auto id = ParseFormID(tok)) {
						binding.powerFormID = *id;
					} else {
						binding.powerEditorID = Trim(tok);
					}
					break;
				case 1:
					binding.baseChancePercent = ParseFloat(tok, binding.baseChancePercent);
					break;
				case 2:
					binding.cooldownSeconds = ParseFloat(tok, binding.cooldownSeconds);
					break;
				case 3:
					binding.starPowerCost = ParseFloat(tok, binding.starPowerCost);
					break;
				case 4:
					binding.shipPowerCost = ParseFloat(tok, binding.shipPowerCost);
					break;
				case 5:
					binding.school = ParseSchool(tok);
					break;
				case 6:
					binding.essenceCost = ParseFloat(tok, binding.essenceCost);
					essenceSpecified = true;
					break;
				case 7:
					binding.minRank = std::max(1, static_cast<int>(ParseFloat(tok, static_cast<float>(binding.minRank))));
					break;
				case 8:
					binding.material = Trim(tok);
					break;
				default:
					break;
				}
				++field;
				if (end == v.size()) {
					break;
				}
				start = end + 1;
			}

			if (binding.powerFormID == 0 && binding.powerEditorID.empty()) {
				REX::WARN("[Config] weapon '{}' has no spell id -> skipped", key);
				continue;
			}

			auto* weaponForm = ResolveForm(key);
			if (!weaponForm) {
				REX::WARN("[Config] weapon '{}' not found (missing ESP or editor ID typo) -> skipped", key);
				continue;
			}

			auto* powerForm = binding.powerFormID != 0
				? SFCF::Forms::ByFormID(binding.powerFormID)
				: SFCF::Forms::ByEditorID(binding.powerEditorID);
			if (!powerForm) {
				REX::WARN(
					"[Config] spell '{}' for weapon '{}' not found — is {} loaded?",
					binding.powerEditorID.empty() ? key : binding.powerEditorID,
					key,
					Magitech::Conduit::kMasterFile);
				continue;
			}

			binding.powerFormID = powerForm->GetFormID();
			if (binding.powerEditorID.empty()) {
				binding.powerEditorID = EditorIDOf(powerForm);
			}
			if (binding.school == School::Unknown && !binding.powerEditorID.empty()) {
				binding.school = Magitech::SchoolOfEditorID(binding.powerEditorID);
			}
			if (!essenceSpecified && binding.essenceCost <= 0.0f && !binding.powerEditorID.empty()) {
				binding.essenceCost = Magitech::Conduit::EssenceCost(binding.powerEditorID);
			}

			_bindings.emplace(weaponForm->GetFormID(), std::move(binding));
		}

		REX::INFO(
			"[Config] loaded: enabled={}, replaceFire={}, requireConduit={}, drainEssence={}, bindings={}",
			_enabled, _replaceNormalFire, _requireArcaneConduit, _drainEssence, _bindings.size());
	}
}
