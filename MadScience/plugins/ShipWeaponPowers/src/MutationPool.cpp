#include "MutationPool.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace SWP::MutationPool
{
	int CostOfMutagen(int a_mutagenId) noexcept
	{
		using namespace MutagenId;
		switch (a_mutagenId) {
		case ScaleStreamlined:
		case ScaleReset:
			return 1;
		case MeshIron:
		case MeshGel:
		case MeshCryo:
		case MeshRift:
		case MeshPlasma:
		case MantleFractured:
		case MeshParasitic:
		case MantleChaotic:
		case LungsVoidTouched:
		case ScaleLeviathan:
		case ScaleAgileHunter:
		case ScaleTitan:
		case ScaleAdaptive:
		case ScaleGrowthSurge:
			return 2;
		case LivingFireSplit:
		case LivingFirePierce:
		case LivingFireRicochet:
		case LivingFireVolley:
		case LivingFireRapid:
		case LivingFireHoming:
		case LivingFireOrbit:
		case LivingFireFrag:
		case LivingFireBarrage:
		case LivingFireBlastRadius:
		case LivingCharged:
		case LivingSplinter:
		case LivingPayload:
		case LivingRupture:
		case LivingPropulsive:
		case LivingBlink:
		case LivingStreamline:
		case LivingNanotech:
			return 3;
		case LivingFireSalvo:
		case LivingFireGrenade:
		case LivingFireOverload:
		case LivingFireSpectral:
		case LivingFireWarp:
		case LivingBlaster:
		case LivingTorrent:
		case LivingThermalLance:
		case LivingBlade:
		case LivingSword:
		case LivingDart:
		case LivingFlak:
		case LivingPulse:
		case LivingVortex:
		case LivingCapacityGland:
		case LivingRechargeGland:
		case LivingAbsorbGland:
		case StructuralReseed:
		case LineageVoidShark:
		case LineageSpaceShark:
			return 4;
		case LivingRailgun:
		case LivingLeviathan:
		case LivingBastionGland:
		case LivingHaloGland:
			return 5;
		case WildBravado:
		case WildDefiance:
		case WildEnergized:
		case WildHypermetabolism:
		case WildMasochism:
		case WildOutrage:
		case WildDeathBlossom:
		case WildDoubleTap:
		case WildHalo:
		case WildSiphon:
		case WildAtaraxia:
		case TierAgility:
		case TierEngineering:
		case TierAdaptiveArmor:
		case TierAbsorption:
		case TierAdrenal:
		case TierAegis:
		case TierRegeneration:
		case TierMomentum:
		case TierBerserker:
		case LivingSpontaneous:
			return 6;
		case AbilityMaelstrom:
			return 7;
		case AbilityDyingStar:
			return 11;
		case BodyKitStandard:
		case BodyKitAssault:
		case BodyKitArchitect:
		case BodyKitEngineer:
		case BodyKitResearch:
		case BodyKitCourser:
		case BodyKitStealth:
		case BodyKitViper:
		case BodyKitFirefly:
		case BodyKitHullbreaker:
		case BodyKitSpectre:
		case BodyKitSentinel:
		case BodyKitCarrier:
		case BodyKitBattery:
		case BodyKitLeviathan:
			return 2;
		case ResearchBroodHp:
			return 2;
		case ResearchBroodDmg:
			return 3;
		case ResearchExtraSlot:
			return 4;
		case ResearchPromoteTrait:
			return 6;
		case AbilityDroneRecall:
			return 3;
		case AbilityAccelerateStudy:
			return 5;
		case AbilityIncubationField:
			return 6;
		case AbilityMutagenSynthesis:
			return 7;
		case WildChaoticAmbition:
		case WildExplosiveGrowth:
		case WildRampage:
		case WildPhantomStrike:
		case WildScorchingWake:
		case WildQuantumDecoherence:
		case WildPolarInversion:
		case WildGrandeur:
		case WildSlipstream:
		case WildHeavyCaliber:
		case WildFarSight:
		case WildTwinStrike:
		case WildRevelation:
		case WildObsession:
		case WildDiscord:
		case WildSolarHeart:
		case WildEvolutionaryNiche:
		case WildGalvanicOutburst:
		case WildAllySpecialist:
		case WildDroneSpecialist:
		case WildMineSpecialist:
		case WildTurretSpecialist:
		case WildRicochet:
			return 7;
		default:
			if (a_mutagenId >= LivingBlaster && a_mutagenId <= LivingSpontaneous) {
				return 4;
			}
			return 2;
		}
	}

	Tier TierOfMutagen(int a_mutagenId) noexcept
	{
		if (a_mutagenId == MutagenId::AbilityDyingStar) {
			return Tier::Apex;
		}
		if (a_mutagenId == MutagenId::AbilityMaelstrom) {
			return Tier::Wild;
		}
		const int c = CostOfMutagen(a_mutagenId);
		if (c >= 10) {
			return Tier::Apex;
		}
		if (c >= 6) {
			return Tier::Wild;
		}
		if (c >= 4) {
			return Tier::Structural;
		}
		if (c >= 2) {
			return Tier::Organ;
		}
		return Tier::Minor;
	}

	int CostOfFireBit(std::uint32_t a_bit) noexcept
	{
		using namespace NovaDriftOption::Fire;
		if (a_bit & (Salvo | Grenade | Overload | Spectral | Warp)) {
			return 4;
		}
		if (a_bit & (Charged | Splinter | Payload | Rupture | Propulsive | Barrage)) {
			return 3;
		}
		if (a_bit != 0) {
			return 3;
		}
		return 0;
	}

	int CostOfChamber(std::string_view a_chamberId) noexcept
	{
		if (a_chamberId.empty()) {
			return 0;
		}
		const auto folded = std::string{ a_chamberId };
		if (folded.find("Railgun") != std::string::npos || folded.find("Leviathan") != std::string::npos) {
			return 5;
		}
		if (folded.find("Blaster") != std::string::npos) {
			return 3;
		}
		return 4;
	}

	int CostOfShield(std::string_view a_shieldId) noexcept
	{
		if (a_shieldId.empty()) {
			return 0;
		}
		const auto folded = std::string{ a_shieldId };
		if (folded.find("Halo") != std::string::npos || folded.find("Bastion") != std::string::npos ||
			folded.find("Siphon") != std::string::npos) {
			return 5;
		}
		return 4;
	}

	int LoadOf(
		std::string_view a_chamberId,
		std::uint32_t    a_fireMods,
		std::string_view a_shieldId,
		std::uint64_t    a_wildTissue,
		bool             a_dyingStarUnlocked,
		bool             a_maelstromUnlocked) noexcept
	{
		int load = CostOfChamber(a_chamberId) + CostOfShield(a_shieldId);
		for (std::uint32_t bit = 1u; bit != 0u; bit <<= 1) {
			if (a_fireMods & bit) {
				load += CostOfFireBit(bit);
			}
			if (bit == (1u << 31)) {
				break;
			}
		}
		for (std::uint64_t bit = 1ull; bit != 0ull; bit <<= 1) {
			if (a_wildTissue & bit) {
				load += 6;
			}
		}
		if (a_dyingStarUnlocked) {
			load += 11;
		}
		if (a_maelstromUnlocked) {
			load += 7;
		}
		return load;
	}

	float OverloadInstabilityPerSec(int a_load, int a_capacity) noexcept
	{
		if (a_load <= a_capacity || a_capacity <= 0) {
			return 0.0f;
		}
		const float over = static_cast<float>(a_load - a_capacity);
		return 0.04f + 0.02f * over;
	}

	BodyKit ParseBodyKit(std::string_view a_name) noexcept
	{
		if (a_name == "Standard" || a_name == "standard") {
			return BodyKit::Standard;
		}
		if (a_name == "Assault" || a_name == "assault") {
			return BodyKit::Assault;
		}
		if (a_name == "Architect" || a_name == "architect") {
			return BodyKit::Architect;
		}
		if (a_name == "Engineer" || a_name == "engineer") {
			return BodyKit::Engineer;
		}
		if (a_name == "Research" || a_name == "research") {
			return BodyKit::Research;
		}
		if (a_name == "Courser" || a_name == "courser") {
			return BodyKit::Courser;
		}
		if (a_name == "Stealth" || a_name == "stealth") {
			return BodyKit::Stealth;
		}
		if (a_name == "Viper" || a_name == "viper") {
			return BodyKit::Viper;
		}
		if (a_name == "Firefly" || a_name == "firefly") {
			return BodyKit::Firefly;
		}
		if (a_name == "Hullbreaker" || a_name == "hullbreaker") {
			return BodyKit::Hullbreaker;
		}
		if (a_name == "Spectre" || a_name == "spectre") {
			return BodyKit::Spectre;
		}
		if (a_name == "Sentinel" || a_name == "sentinel") {
			return BodyKit::Sentinel;
		}
		if (a_name == "Carrier" || a_name == "carrier") {
			return BodyKit::Carrier;
		}
		if (a_name == "Battery" || a_name == "battery") {
			return BodyKit::Battery;
		}
		if (a_name == "Leviathan" || a_name == "leviathan") {
			return BodyKit::Leviathan;
		}
		return BodyKit::None;
	}

	BodyKitBias BiasOf(BodyKit a_kit) noexcept
	{
		BodyKitBias b{};
		switch (a_kit) {
		case BodyKit::Assault:
			b.thrustMul = 1.12f;
			b.extraHexChance = 0.08f;
			b.mutagenFreq = 1.10f;
			break;
		case BodyKit::Architect:
			b.constructBias = 1.45f;
			b.mutagenFreq = 1.05f;
			break;
		case BodyKit::Engineer:
			b.constructBias = 1.30f;
			b.extraHexChance = 0.05f;
			break;
		case BodyKit::Research:
			b.mutagenFreq = 1.35f;
			break;
		case BodyKit::Courser:
			b.thrustMul = 1.25f;
			b.extraHexChance = 0.12f;
			break;
		case BodyKit::Stealth:
			b.cloakBias = 1.40f;
			b.thrustMul = 1.05f;
			break;
		case BodyKit::Viper:
			b.extraHexChance = 0.10f;
			b.mutagenFreq = 1.08f;
			break;
		case BodyKit::Firefly:
			b.extraHexChance = 0.14f;
			b.mutagenFreq = 1.05f;
			break;
		case BodyKit::Hullbreaker:
			b.thrustMul = 1.08f;
			b.extraHexChance = 0.06f;
			b.mutagenFreq = 1.05f;
			break;
		case BodyKit::Spectre:
			b.cloakBias = 1.45f;
			b.thrustMul = 1.05f;
			break;
		case BodyKit::Sentinel:
			b.mutagenFreq = 1.05f;
			break;
		case BodyKit::Carrier:
			b.constructBias = 1.40f;
			break;
		case BodyKit::Battery:
			b.extraHexChance = 0.18f;
			b.mutagenFreq = 1.08f;
			break;
		case BodyKit::Leviathan:
			b.extraHexChance = 0.12f;
			break;
		case BodyKit::Standard:
		default:
			break;
		}
		return b;
	}

	namespace
	{
		constexpr int kCatalog[] = {
			MutagenId::MeshIron,
			MutagenId::MeshGel,
			MutagenId::MeshCryo,
			MutagenId::MeshRift,
			MutagenId::MeshPlasma,
			MutagenId::MantleFractured,
			MutagenId::MeshParasitic,
			MutagenId::MantleChaotic,
			MutagenId::LungsVoidTouched,
			MutagenId::LivingBlaster,
			MutagenId::LivingTorrent,
			MutagenId::LivingThermalLance,
			MutagenId::LivingRailgun,
			MutagenId::LivingDart,
			MutagenId::LivingFlak,
			MutagenId::LivingPulse,
			MutagenId::LivingVortex,
			MutagenId::LivingFireSplit,
			MutagenId::LivingFirePierce,
			MutagenId::LivingFireSalvo,
			MutagenId::LivingFireGrenade,
			MutagenId::LivingFireHoming,
			MutagenId::LivingFireBlastRadius,
			MutagenId::LivingFireBarrage,
			MutagenId::LivingFireOverload,
			MutagenId::LivingFireWarp,
			MutagenId::LivingFireSpectral,
			MutagenId::LivingCharged,
			MutagenId::LivingSplinter,
			MutagenId::LivingPayload,
			MutagenId::LivingRupture,
			MutagenId::LivingHaloGland,
			MutagenId::LivingBastionGland,
			MutagenId::LivingCapacityGland,
			MutagenId::LivingAbsorbGland,
			MutagenId::LivingRechargeGland,
			MutagenId::LivingBlink,
			MutagenId::LivingPropulsive,
			MutagenId::LivingStreamline,
			MutagenId::LivingNanotech,
			MutagenId::LivingSpontaneous,
			MutagenId::BodyKitAssault,
			MutagenId::BodyKitArchitect,
			MutagenId::BodyKitEngineer,
			MutagenId::BodyKitResearch,
			MutagenId::BodyKitCourser,
			MutagenId::BodyKitStealth,
			MutagenId::BodyKitViper,
			MutagenId::BodyKitFirefly,
			MutagenId::BodyKitHullbreaker,
			MutagenId::BodyKitSpectre,
			MutagenId::BodyKitSentinel,
			MutagenId::BodyKitCarrier,
			MutagenId::BodyKitBattery,
			MutagenId::BodyKitLeviathan,
			MutagenId::ResearchBroodHp,
			MutagenId::ResearchBroodDmg,
			MutagenId::ResearchExtraSlot,
			MutagenId::ResearchPromoteTrait,
			MutagenId::AbilityIncubationField,
			MutagenId::AbilityAccelerateStudy,
			MutagenId::AbilityDroneRecall,
			MutagenId::AbilityMutagenSynthesis,
			MutagenId::WildBravado,
			MutagenId::WildDefiance,
			MutagenId::WildEnergized,
			MutagenId::WildHypermetabolism,
			MutagenId::WildHalo,
			MutagenId::WildSiphon,
			MutagenId::WildChaoticAmbition,
			MutagenId::WildExplosiveGrowth,
			MutagenId::WildRampage,
			MutagenId::WildPhantomStrike,
			MutagenId::WildScorchingWake,
			MutagenId::WildSlipstream,
			MutagenId::WildFarSight,
			MutagenId::WildTwinStrike,
			MutagenId::WildRevelation,
			MutagenId::WildObsession,
			MutagenId::WildDiscord,
			MutagenId::WildSolarHeart,
			MutagenId::WildEvolutionaryNiche,
			MutagenId::WildGalvanicOutburst,
			MutagenId::WildAllySpecialist,
			MutagenId::WildDroneSpecialist,
			MutagenId::WildMineSpecialist,
			MutagenId::WildTurretSpecialist,
			MutagenId::WildRicochet,
			MutagenId::TierEngineering,
			MutagenId::TierAdaptiveArmor,
			MutagenId::TierAbsorption,
			MutagenId::TierAegis,
			MutagenId::TierRegeneration,
			MutagenId::TierAdrenal,
			MutagenId::TierBerserker,
			MutagenId::AbilityMaelstrom,
			MutagenId::AbilityDyingStar,
		};

		[[nodiscard]] bool AlreadyExpressed(std::span<const int> a_expressed, int a_id) noexcept
		{
			return std::find(a_expressed.begin(), a_expressed.end(), a_id) != a_expressed.end();
		}

		[[nodiscard]] bool KitHas(std::string_view a_ndKit, std::string_view a_token) noexcept
		{
			return a_ndKit.find(a_token) != std::string_view::npos;
		}
	}

	int WeightOf(
		int              a_mutagenId,
		std::string_view a_ndKit,
		HullMaterial     a_mesh,
		Corruption       a_corruption,
		BodyKit          a_kit) noexcept
	{
		using namespace MutagenId;
		int w = 10;
		const auto bias = BiasOf(a_kit);

		switch (a_mutagenId) {
		case LivingSpontaneous:
		case WildExplosiveGrowth:
		case TierEngineering:
			w = static_cast<int>(static_cast<float>(w) * bias.constructBias);
			if (KitHas(a_ndKit, "Carrier") || KitHas(a_ndKit, "Horn") ||
				a_kit == BodyKit::Architect || a_kit == BodyKit::Engineer ||
				a_kit == BodyKit::Carrier) {
				w += 18;
			}
			break;
		case LivingCharged:
		case LivingFireBarrage:
		case LivingTorrent:
		case LivingFireSalvo:
		case TierBerserker:
		case TierAdrenal:
			if (KitHas(a_ndKit, "SpaceShark") || KitHas(a_ndKit, "Hullbreaker") ||
				a_kit == BodyKit::Assault || a_kit == BodyKit::Hullbreaker) {
				w += 16;
			}
			break;
		case LivingBlink:
		case LivingFireWarp:
		case LivingFireSpectral:
		case LungsVoidTouched:
		case WildPhantomStrike:
		case WildSlipstream:
			if (KitHas(a_ndKit, "Spectre") || KitHas(a_ndKit, "VoidShark") ||
				a_kit == BodyKit::Stealth || a_kit == BodyKit::Courser ||
				a_kit == BodyKit::Spectre) {
				w += 18;
			}
			break;
		case LivingHaloGland:
		case LivingBastionGland:
		case LivingCapacityGland:
		case LivingRechargeGland:
		case LivingAbsorbGland:
		case WildHalo:
		case WildSiphon:
		case TierAegis:
		case TierRegeneration:
			if (KitHas(a_ndKit, "Sentinel") || KitHas(a_ndKit, "SpaceManta") ||
				a_kit == BodyKit::Sentinel) {
				w += 16;
			}
			break;
		case LivingRailgun:
		case LivingPulse:
		case LivingFireBlastRadius:
		case WildEnergized:
		case LivingFireOverload:
			if (KitHas(a_ndKit, "Battery") || KitHas(a_ndKit, "Dragon") ||
				a_kit == BodyKit::Battery) {
				w += 14;
			}
			break;
		case LivingThermalLance:
		case WildScorchingWake:
		case MeshPlasma:
			if (KitHas(a_ndKit, "Firefly")) {
				w += 14;
			}
			break;
		case LivingDart:
		case LivingRupture:
			if (KitHas(a_ndKit, "SpaceShark") || KitHas(a_ndKit, "Hullbreaker") ||
				a_kit == BodyKit::Hullbreaker) {
				w += 12;
			}
			break;
		case MeshParasitic:
			if (KitHas(a_ndKit, "Viper") || a_kit == BodyKit::Viper) {
				w += 14;
			}
			break;
		case WildChaoticAmbition:
		case MantleChaotic:
		case LivingFlak:
		case LivingFireSplit:
			if (a_kit == BodyKit::Research) {
				w += 8;
			}
			break;
		case AbilityDyingStar:
			w += 4;
			if (KitHas(a_ndKit, "Firefly") || a_kit == BodyKit::Firefly ||
				a_mesh == HullMaterial::PlasmaThread) {
				w += 10;
			}
			break;
		case AbilityMaelstrom:
			w += 6;
			if (KitHas(a_ndKit, "Sentinel") || KitHas(a_ndKit, "Carrier") ||
				KitHas(a_ndKit, "SpaceManta") || KitHas(a_ndKit, "Horn") ||
				a_kit == BodyKit::Sentinel || a_kit == BodyKit::Carrier) {
				w += 10;
			}
			break;
		case ResearchBroodHp:
		case ResearchBroodDmg:
		case ResearchExtraSlot:
		case ResearchPromoteTrait:
		case AbilityIncubationField:
		case AbilityAccelerateStudy:
		case AbilityDroneRecall:
		case AbilityMutagenSynthesis:
			if (a_kit == BodyKit::Research || KitHas(a_ndKit, "Research")) {
				w += 20;
			} else {
				w = 0;
			}
			break;
		default:
			break;
		}

		switch (a_mesh) {
		case HullMaterial::ArcaneGel:
			if (a_mutagenId == MeshGel || a_mutagenId == LivingRechargeGland || a_mutagenId == LivingDart) {
				w += 10;
			}
			break;
		case HullMaterial::PlasmaThread:
			if (a_mutagenId == MeshPlasma || a_mutagenId == LivingThermalLance || a_mutagenId == WildScorchingWake) {
				w += 10;
			}
			break;
		case HullMaterial::RiftTar:
			if (a_mutagenId == MeshRift || a_mutagenId == LivingBlink || a_mutagenId == LivingFireWarp) {
				w += 12;
			}
			break;
		case HullMaterial::CryoSlush:
			if (a_mutagenId == MeshCryo || a_mutagenId == LivingFlak || a_mutagenId == LivingPulse) {
				w += 8;
			}
			break;
		case HullMaterial::LiquidIron:
			if (a_mutagenId == MeshIron || a_mutagenId == LivingBlaster || a_mutagenId == LivingBastionGland) {
				w += 8;
			}
			break;
		default:
			break;
		}

		switch (a_corruption) {
		case Corruption::Parasitic:
			if (a_mutagenId == MeshParasitic || a_mutagenId == LivingDart || a_mutagenId == WildSiphon) {
				w += 14;
			}
			break;
		case Corruption::Fractured:
			if (a_mutagenId == MantleFractured || a_mutagenId == LivingFlak || a_mutagenId == LivingFireSplit) {
				w += 14;
			}
			break;
		case Corruption::Chaotic:
			if (a_mutagenId == MantleChaotic || a_mutagenId == WildChaoticAmbition || a_mutagenId == LivingVortex) {
				w += 14;
			}
			break;
		case Corruption::VoidTouched:
			if (a_mutagenId == LungsVoidTouched || a_mutagenId == LivingBlink || a_mutagenId == LivingFireWarp) {
				w += 14;
			}
			break;
		default:
			break;
		}

		if (a_kit == BodyKit::Research && TierOfMutagen(a_mutagenId) >= Tier::Wild) {
			w = static_cast<int>(static_cast<float>(w) * bias.mutagenFreq);
		}
		return std::max(0, w);
	}

	std::vector<int> RollCandidates(
		int                  a_level,
		std::string_view    a_ndKit,
		HullMaterial         a_mesh,
		Corruption           a_corruption,
		BodyKit              a_kit,
		std::span<const int> a_expressed,
		std::mt19937&        a_rng)
	{
		const auto maxTier = MaxTierUnlocked(a_level);
		std::vector<int> pool;
		pool.reserve(std::size(kCatalog));
		for (const int id : kCatalog) {
			if (TierOfMutagen(id) > maxTier) {
				continue;
			}
			if (AlreadyExpressed(a_expressed, id)) {
				continue;
			}
			if (WeightOf(id, a_ndKit, a_mesh, a_corruption, a_kit) <= 0) {
				continue;
			}
			pool.push_back(id);
		}
		if (pool.empty()) {
			for (const int id : kCatalog) {
				if (TierOfMutagen(id) <= maxTier) {
					pool.push_back(id);
				}
			}
		}

		const int want = 2 + static_cast<int>(a_rng() % 3); // 2–4
		std::vector<int> out;
		out.reserve(static_cast<std::size_t>(want));
		while (!pool.empty() && static_cast<int>(out.size()) < want) {
			const int pick = PickWeighted(pool, a_ndKit, a_mesh, a_corruption, a_kit, a_rng);
			if (pick < 0) {
				break;
			}
			out.push_back(pick);
			pool.erase(std::remove(pool.begin(), pool.end(), pick), pool.end());
		}
		return out;
	}

	int PickWeighted(
		std::span<const int> a_candidates,
		std::string_view     a_ndKit,
		HullMaterial          a_mesh,
		Corruption            a_corruption,
		BodyKit               a_kit,
		std::mt19937&         a_rng)
	{
		int total = 0;
		for (const int id : a_candidates) {
			total += std::max(1, WeightOf(id, a_ndKit, a_mesh, a_corruption, a_kit));
		}
		if (total <= 0 || a_candidates.empty()) {
			return a_candidates.empty() ? -1 : a_candidates.front();
		}
		int roll = static_cast<int>(a_rng() % static_cast<unsigned>(total));
		for (const int id : a_candidates) {
			roll -= std::max(1, WeightOf(id, a_ndKit, a_mesh, a_corruption, a_kit));
			if (roll < 0) {
				return id;
			}
		}
		return a_candidates.back();
	}
}
