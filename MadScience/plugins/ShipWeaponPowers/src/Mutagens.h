#pragma once

#include "Organs.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace SWP
{
	// Diegetic class for a living-ship edit. Not a crafting catalog.
	enum class MutagenEditKind : std::uint8_t
	{
		None = 0,
		Material,
		Organ,
		Corruption,
		Structural,
		Lineage,
		Scale,
		Wild,
		Count
	};

	[[nodiscard]] constexpr std::string_view MutagenEditKindName(MutagenEditKind a_kind) noexcept
	{
		switch (a_kind) {
		case MutagenEditKind::Material:
			return "material";
		case MutagenEditKind::Organ:
			return "organ";
		case MutagenEditKind::Corruption:
			return "corruption";
		case MutagenEditKind::Structural:
			return "structural";
		case MutagenEditKind::Lineage:
			return "lineage";
		case MutagenEditKind::Scale:
			return "scale";
		case MutagenEditKind::Wild:
			return "wild";
		default:
			return "none";
		}
	}

	[[nodiscard]] inline MutagenEditKind ParseMutagenEditKind(std::string_view a_name) noexcept
	{
		if (a_name == "material") {
			return MutagenEditKind::Material;
		}
		if (a_name == "organ") {
			return MutagenEditKind::Organ;
		}
		if (a_name == "corruption") {
			return MutagenEditKind::Corruption;
		}
		if (a_name == "structural") {
			return MutagenEditKind::Structural;
		}
		if (a_name == "lineage") {
			return MutagenEditKind::Lineage;
		}
		if (a_name == "scale") {
			return MutagenEditKind::Scale;
		}
		if (a_name == "wild") {
			return MutagenEditKind::Wild;
		}
		return MutagenEditKind::None;
	}

	// Debug ApplyMutagen IDs — route to the same writers as player edits.
	namespace MutagenId
	{
		constexpr int MeshIron = 0;
		constexpr int MeshGel = 1;
		constexpr int MeshCryo = 2;
		constexpr int MeshRift = 3;
		constexpr int MeshPlasma = 4;
		constexpr int MantleFractured = 5;
		constexpr int MeshParasitic = 6;
		constexpr int MantleChaotic = 7;
		constexpr int LungsVoidTouched = 8;
		constexpr int LineageVoidShark = 9;
		constexpr int LineageSpaceShark = 10;
		constexpr int StructuralReseed = 11;
		constexpr int ScaleStreamlined = 12;
		constexpr int ScaleLeviathan = 13;
		constexpr int ScaleAgileHunter = 14;
		constexpr int ScaleTitan = 15;
		constexpr int ScaleAdaptive = 16;
		constexpr int ScaleGrowthSurge = 17;
		constexpr int ScaleReset = 18;
		constexpr int WildBravado = 19;
		constexpr int WildDefiance = 20;
		constexpr int WildEnergized = 21;
		constexpr int WildHypermetabolism = 22;
		constexpr int WildMasochism = 23;
		constexpr int WildOutrage = 24;
		constexpr int WildDeathBlossom = 25;
		constexpr int WildDoubleTap = 26;
		constexpr int WildHalo = 27;
		constexpr int WildSiphon = 28;
		constexpr int WildClear = 29;
		constexpr int WildAtaraxia = 30;
		constexpr int TierAgility = 31;
		constexpr int TierEngineering = 32;
		constexpr int TierAdaptiveArmor = 33;
		constexpr int TierAbsorption = 34;
		constexpr int TierAdrenal = 35;
		constexpr int TierAegis = 36;
		constexpr int TierRegeneration = 37;
		constexpr int TierMomentum = 38;
		constexpr int TierBerserker = 39;
		constexpr int WildChaoticAmbition = 40;
		constexpr int WildExplosiveGrowth = 41;
		constexpr int WildRampage = 42;
		constexpr int WildPhantomStrike = 43;
		constexpr int WildScorchingWake = 44;
		constexpr int WildQuantumDecoherence = 45;
		constexpr int WildPolarInversion = 46;
		constexpr int WildGrandeur = 47;
		constexpr int WildSlipstream = 48;
		constexpr int WildHeavyCaliber = 49;
		constexpr int LivingBlaster = 50;
		constexpr int LivingTorrent = 51;
		constexpr int LivingThermalLance = 52;
		constexpr int LivingRailgun = 53;
		constexpr int LivingBlade = 54;
		constexpr int LivingSword = 55;
		constexpr int LivingDart = 56;
		constexpr int LivingFlak = 57;
		constexpr int LivingPulse = 58;
		constexpr int LivingVortex = 59;
		constexpr int LivingLeviathan = 60;
		constexpr int LivingFireSplit = 61;
		constexpr int LivingFirePierce = 62;
		constexpr int LivingFireRicochet = 63;
		constexpr int LivingFireVolley = 64;
		constexpr int LivingFireRapid = 65;
		constexpr int LivingFireSalvo = 66;
		constexpr int LivingFireGrenade = 67;
		constexpr int LivingFireHoming = 68;
		constexpr int LivingFireOrbit = 69;
		constexpr int LivingFireFrag = 70;
		constexpr int LivingFireOverload = 71;
		constexpr int LivingFireBarrage = 72;
		constexpr int LivingFireSpectral = 73;
		constexpr int LivingFireWarp = 74;
		constexpr int LivingFireBlastRadius = 75;
		constexpr int LivingFireClear = 76;
		constexpr int LivingHaloGland = 77;
		constexpr int LivingBastionGland = 78;
		constexpr int LivingCapacityGland = 79;
		constexpr int LivingAbsorbGland = 80;
		constexpr int LivingRechargeGland = 81;
		constexpr int LivingCharged = 82;
		constexpr int LivingSplinter = 83;
		constexpr int LivingPayload = 84;
		constexpr int LivingRupture = 85;
		constexpr int LivingBlink = 86;
		constexpr int LivingPropulsive = 87;
		constexpr int LivingStreamline = 88;
		constexpr int LivingNanotech = 89;
		constexpr int LivingSpontaneous = 90;
		constexpr int BodyKitStandard = 91;
		constexpr int BodyKitAssault = 92;
		constexpr int BodyKitArchitect = 93;
		constexpr int BodyKitEngineer = 94;
		constexpr int BodyKitResearch = 95;
		constexpr int BodyKitCourser = 96;
		constexpr int BodyKitStealth = 97;
		constexpr int AbilityDyingStar = 98;   // Apex ability node (toggle)
		constexpr int AbilityMaelstrom = 99;   // Wild ability node (shield vortex)
		constexpr int BodyKitViper = 100;      // Parasitic fauna niche (scFaunaViper)
		constexpr int BodyKitFirefly = 101;    // Burn fauna niche (scFaunaFirefly)
		constexpr int ResearchBroodHp = 102;
		constexpr int ResearchBroodDmg = 103;
		constexpr int ResearchExtraSlot = 104;
		constexpr int ResearchPromoteTrait = 105; // lock last spawn minor traits
		constexpr int AbilityIncubationField = 106;
		constexpr int AbilityAccelerateStudy = 107;
		constexpr int AbilityDroneRecall = 108;
		constexpr int AbilityMutagenSynthesis = 109;
		constexpr int BodyKitHullbreaker = 110; // ND ram niche — not spaceShark
		constexpr int BodyKitSpectre = 111;     // ND phase niche — not voidShark
		constexpr int BodyKitSentinel = 112;    // ND field niche — not spaceManta
		constexpr int BodyKitCarrier = 113;     // ND brood niche — not horn
		constexpr int BodyKitBattery = 114;     // ND charge niche — not biometalDragon
		constexpr int BodyKitLeviathan = 115;   // stamps TX leviathan (ND segmented serpent)
		constexpr int WildFarSight = 116;
		constexpr int WildTwinStrike = 117;
		constexpr int WildRevelation = 118;
		constexpr int WildObsession = 119;
		constexpr int WildDiscord = 120;
		constexpr int WildSolarHeart = 121;
		constexpr int WildEvolutionaryNiche = 122;
		constexpr int WildGalvanicOutburst = 123;
		constexpr int WildAllySpecialist = 124;
		constexpr int WildDroneSpecialist = 125;
		constexpr int WildMineSpecialist = 126;
		constexpr int WildTurretSpecialist = 127;
		constexpr int WildRicochet = 128;
	}

	// Nova Drift wild-mod *habits* absorbed into tissue — not an item shop.
	namespace WildTissue
	{
		constexpr std::uint64_t Bravado = 1ull << 0;
		constexpr std::uint64_t Defiance = 1ull << 1;
		constexpr std::uint64_t Energized = 1ull << 2;
		constexpr std::uint64_t Hypermetabolism = 1ull << 3;
		constexpr std::uint64_t Masochism = 1ull << 4;
		constexpr std::uint64_t Outrage = 1ull << 5;
		constexpr std::uint64_t DeathBlossom = 1ull << 6;
		constexpr std::uint64_t DoubleTap = 1ull << 7;
		constexpr std::uint64_t Halo = 1ull << 8;
		constexpr std::uint64_t Siphon = 1ull << 9;
		constexpr std::uint64_t Ataraxia = 1ull << 10;
		constexpr std::uint64_t Agility = 1ull << 11;
		constexpr std::uint64_t Engineering = 1ull << 12;
		constexpr std::uint64_t AdaptiveArmor = 1ull << 13;
		constexpr std::uint64_t Absorption = 1ull << 14;
		constexpr std::uint64_t Adrenal = 1ull << 15;
		constexpr std::uint64_t Aegis = 1ull << 16;
		constexpr std::uint64_t Regeneration = 1ull << 17;
		constexpr std::uint64_t Momentum = 1ull << 18;
		constexpr std::uint64_t Berserker = 1ull << 19;
		constexpr std::uint64_t ChaoticAmbition = 1ull << 20;
		constexpr std::uint64_t ExplosiveGrowth = 1ull << 21;
		constexpr std::uint64_t Rampage = 1ull << 22;
		constexpr std::uint64_t PhantomStrike = 1ull << 23;
		constexpr std::uint64_t ScorchingWake = 1ull << 24;
		constexpr std::uint64_t QuantumDecoherence = 1ull << 25;
		constexpr std::uint64_t PolarInversion = 1ull << 26;
		constexpr std::uint64_t Grandeur = 1ull << 27;
		constexpr std::uint64_t Slipstream = 1ull << 28;
		constexpr std::uint64_t HeavyCaliber = 1ull << 29;
		constexpr std::uint64_t FarSight = 1ull << 30;
		constexpr std::uint64_t TwinStrike = 1ull << 31;
		constexpr std::uint64_t Revelation = 1ull << 32;
		constexpr std::uint64_t Obsession = 1ull << 33;
		constexpr std::uint64_t Discord = 1ull << 34;
		constexpr std::uint64_t SolarHeart = 1ull << 35;
		constexpr std::uint64_t EvolutionaryNiche = 1ull << 36;
		constexpr std::uint64_t GalvanicOutburst = 1ull << 37;
		constexpr std::uint64_t AllySpecialist = 1ull << 38;
		constexpr std::uint64_t DroneSpecialist = 1ull << 39;
		constexpr std::uint64_t MineSpecialist = 1ull << 40;
		constexpr std::uint64_t TurretSpecialist = 1ull << 41;
		constexpr std::uint64_t Ricochet = 1ull << 42;
	}

	[[nodiscard]] constexpr bool HasWild(std::uint64_t a_bits, std::uint64_t a_flag) noexcept
	{
		return (a_bits & a_flag) != 0;
	}

	[[nodiscard]] constexpr std::uint64_t WildBitOf(int a_id) noexcept
	{
		switch (a_id) {
		case MutagenId::WildBravado:
			return WildTissue::Bravado;
		case MutagenId::WildDefiance:
			return WildTissue::Defiance;
		case MutagenId::WildEnergized:
			return WildTissue::Energized;
		case MutagenId::WildHypermetabolism:
			return WildTissue::Hypermetabolism;
		case MutagenId::WildMasochism:
			return WildTissue::Masochism;
		case MutagenId::WildOutrage:
			return WildTissue::Outrage;
		case MutagenId::WildDeathBlossom:
			return WildTissue::DeathBlossom;
		case MutagenId::WildDoubleTap:
			return WildTissue::DoubleTap;
		case MutagenId::WildHalo:
			return WildTissue::Halo;
		case MutagenId::WildSiphon:
			return WildTissue::Siphon;
		case MutagenId::WildAtaraxia:
			return WildTissue::Ataraxia;
		case MutagenId::TierAgility:
			return WildTissue::Agility;
		case MutagenId::TierEngineering:
			return WildTissue::Engineering;
		case MutagenId::TierAdaptiveArmor:
			return WildTissue::AdaptiveArmor;
		case MutagenId::TierAbsorption:
			return WildTissue::Absorption;
		case MutagenId::TierAdrenal:
			return WildTissue::Adrenal;
		case MutagenId::TierAegis:
			return WildTissue::Aegis;
		case MutagenId::TierRegeneration:
			return WildTissue::Regeneration;
		case MutagenId::TierMomentum:
			return WildTissue::Momentum;
		case MutagenId::TierBerserker:
			return WildTissue::Berserker;
		case MutagenId::WildChaoticAmbition:
			return WildTissue::ChaoticAmbition;
		case MutagenId::WildExplosiveGrowth:
			return WildTissue::ExplosiveGrowth;
		case MutagenId::WildRampage:
			return WildTissue::Rampage;
		case MutagenId::WildPhantomStrike:
			return WildTissue::PhantomStrike;
		case MutagenId::WildScorchingWake:
			return WildTissue::ScorchingWake;
		case MutagenId::WildQuantumDecoherence:
			return WildTissue::QuantumDecoherence;
		case MutagenId::WildPolarInversion:
			return WildTissue::PolarInversion;
		case MutagenId::WildGrandeur:
			return WildTissue::Grandeur;
		case MutagenId::WildSlipstream:
			return WildTissue::Slipstream;
		case MutagenId::WildHeavyCaliber:
			return WildTissue::HeavyCaliber;
		case MutagenId::WildFarSight:
			return WildTissue::FarSight;
		case MutagenId::WildTwinStrike:
			return WildTissue::TwinStrike;
		case MutagenId::WildRevelation:
			return WildTissue::Revelation;
		case MutagenId::WildObsession:
			return WildTissue::Obsession;
		case MutagenId::WildDiscord:
			return WildTissue::Discord;
		case MutagenId::WildSolarHeart:
			return WildTissue::SolarHeart;
		case MutagenId::WildEvolutionaryNiche:
			return WildTissue::EvolutionaryNiche;
		case MutagenId::WildGalvanicOutburst:
			return WildTissue::GalvanicOutburst;
		case MutagenId::WildAllySpecialist:
			return WildTissue::AllySpecialist;
		case MutagenId::WildDroneSpecialist:
			return WildTissue::DroneSpecialist;
		case MutagenId::WildMineSpecialist:
			return WildTissue::MineSpecialist;
		case MutagenId::WildTurretSpecialist:
			return WildTissue::TurretSpecialist;
		case MutagenId::WildRicochet:
			return WildTissue::Ricochet;
		default:
			return 0;
		}
	}

	[[nodiscard]] constexpr int WildCount(std::uint64_t a_bits) noexcept
	{
		int n = 0;
		while (a_bits != 0) {
			n += static_cast<int>(a_bits & 1ull);
			a_bits >>= 1;
		}
		return n;
	}

	// Lifetime combat XP → unlocked wild-tissue slots (ND living-weapon XP).
	[[nodiscard]] constexpr int WeaponSlotsFromXp(float a_xp) noexcept
	{
		constexpr float kNeed[] = { 0.f, 80.f, 200.f, 400.f, 700.f, 1100.f, 1600.f, 2200.f, 3000.f };
		int slots = 1;
		for (int i = 1; i < 9; ++i) {
			if (a_xp + 0.001f >= kNeed[i]) {
				slots = i + 1;
			}
		}
		return slots;
	}

	[[nodiscard]] inline std::string WildTagString(std::uint64_t a_bits)
	{
		std::string out;
		const auto add = [&](std::uint64_t a_flag, std::string_view a_tag) {
			if (!HasWild(a_bits, a_flag)) {
				return;
			}
			if (!out.empty()) {
				out += '/';
			}
			out += a_tag;
		};
		add(WildTissue::Bravado, "BRAV");
		add(WildTissue::Defiance, "DEF");
		add(WildTissue::Energized, "NRG");
		add(WildTissue::Hypermetabolism, "META");
		add(WildTissue::Masochism, "MASO");
		add(WildTissue::Outrage, "OUTR");
		add(WildTissue::DeathBlossom, "BLOSS");
		add(WildTissue::DoubleTap, "TAP");
		add(WildTissue::Halo, "HALO");
		add(WildTissue::Siphon, "SIPH");
		add(WildTissue::Ataraxia, "ATAR");
		add(WildTissue::Agility, "AGIL");
		add(WildTissue::Engineering, "ENG");
		add(WildTissue::AdaptiveArmor, "ADPT");
		add(WildTissue::Absorption, "ABSR");
		add(WildTissue::Adrenal, "ADRN");
		add(WildTissue::Aegis, "AEGIS");
		add(WildTissue::Regeneration, "REGN");
		add(WildTissue::Momentum, "MOM");
		add(WildTissue::Berserker, "BERS");
		add(WildTissue::ChaoticAmbition, "CHAOT");
		add(WildTissue::ExplosiveGrowth, "GROW");
		add(WildTissue::Rampage, "RAMP");
		add(WildTissue::PhantomStrike, "PHAN");
		add(WildTissue::ScorchingWake, "WAKE");
		add(WildTissue::QuantumDecoherence, "QNTM");
		add(WildTissue::PolarInversion, "POLAR");
		add(WildTissue::Grandeur, "GRND");
		add(WildTissue::Slipstream, "SLIP");
		add(WildTissue::HeavyCaliber, "CAL");
		add(WildTissue::FarSight, "FAR");
		add(WildTissue::TwinStrike, "TWIN");
		add(WildTissue::Revelation, "REV");
		add(WildTissue::Obsession, "OBSE");
		add(WildTissue::Discord, "DISC");
		add(WildTissue::SolarHeart, "SOL");
		add(WildTissue::EvolutionaryNiche, "NICHE");
		add(WildTissue::GalvanicOutburst, "GALV");
		add(WildTissue::AllySpecialist, "ALLY");
		add(WildTissue::DroneSpecialist, "DRONE");
		add(WildTissue::MineSpecialist, "MINE");
		add(WildTissue::TurretSpecialist, "TURR");
		add(WildTissue::Ricochet, "RICO");
		return out;
	}
}
