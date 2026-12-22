#pragma once

#include "Magitech/Schools.h"
#include "Organs.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace RE
{
	class Actor;
	class TESObjectREFR;
	class TESForm;
}

namespace SWP
{
	// Arcane Conduit engineering disciplines. Skyrim schools are not used.
	using Magitech::ParseSchool;
	using Magitech::School;
	using Magitech::SchoolName;

	// Scaled parameters handed to PowersBridge when casting.
	struct PowerParams
	{
		float         damage{ 0.0f };
		float         radius{ 0.0f };
		float         duration{ 0.0f };
		std::uint32_t material{ 0 };
		std::uint32_t overlayMat{ 0 };
		float         instability{ 0.0f };
		float         projectileVelMul{ 1.0f };
		bool          voidPhase{ false };
		bool          seeking{ false };
		bool          twinBolt{ false };
		bool          radialDual{ false };
		float         hexOffsetX{ 0.0f };
		float         hexOffsetY{ 0.0f };
		float         lifeScale{ 1.0f };
		std::uint32_t extraHexes{ 0 };
		std::uint32_t sphereCharges{ 1 };
		bool          surge{ false };
		bool          parasitic{ false };
		bool          gravityField{ false };
		bool          deploySphere{ false };
		bool          deployMine{ false };
		bool          deployAlly{ false };
		bool          deployTurret{ false };
		bool          deployBrood{ false };
		bool          broodAssault{ false };
		bool          broodGuard{ false };
		bool          broodPredator{ false };
		bool          broodPulse{ false };
		bool          broodRocket{ false };
		bool          mineImpactOnly{ false };
		bool          mineSticky{ false };
		bool          allyInterceptor{ false };
		bool          allyGuardian{ false };
		bool          turretMissile{ false };
		bool          turretPoint{ false };
		bool          turretIntercept{ false };
	};

	// Snapshot of the crew stats that drive scaling.
	struct StatProfile
	{
		int  pilotLevel{ 0 };
		int  pilotStarbornRank{ 0 };
		int  gunnerSkillRank{ 0 };
		bool gunnerHasBonusPerk{ false };
		int  shipLevel{ 1 };
		int  shipRank{ 1 };
	};

	// Coefficients used by Scaling::Compute. All are read from [Scaling].
	struct ScalingConfig
	{
		float baseDamage{ 100.0f };
		float baseRadius{ 50.0f };
		float baseDuration{ 5.0f };

		float pilotLevelDamageScale{ 2.0f };
		float gunnerSkillDamageScale{ 1.5f };
		float pilotStarbornRankRadiusScale{ 3.0f };
		float gunnerPerkDurationScale{ 1.2f };

		float shipLevelDamageScale{ 1.5f };
		float shipRankRadiusScale{ 2.0f };
		float vascularCooldownPerLevel{ 0.02f };
		float mantleCooldownPerLevel{ 0.015f };
		float minCooldownFraction{ 0.40f };
		float baseInstabilityPercent{ 12.0f };
		float instabilityCapPerRank{ 2.5f };
	};

	// Living-hull growth for *crafted Conduit* ship weapons (Arcane Essence).
	// Starborn ship weapons still fire from any hull and ignore this gate.
	// Level is continuous growth; rank is an evolutionary milestone.
	struct BiometalConfig
	{
		bool        requireHull{ true };
		std::string keywordEditorID{ "KW_BiometalHull" };
		std::string levelActorValue{ "Arc_AV_BiometalLevel" };
		std::vector<int> rankAtLevels{ 5, 10, 15, 20 };
		int         maxLevel{ 20 };
		int         levelsPerUnity{ 2 };
		float       xpBonusPerUnity{ 0.10f };

		bool  growFromCombat{ true };
		float xpPerLevel{ 120.0f };
		float xpLevelCurve{ 0.18f };
		float xpCast{ 12.0f };
		float xpPulseLoad{ 0.40f };
		float xpOverload{ 40.0f };
		float xpDamage{ 30.0f };
		float xpHostileDamage{ 45.0f };
		float xpCapture{ 90.0f };
		float xpDestroy{ 75.0f };
		float xpCaptainOff{ 55.0f };
		float huntRange{ 12000.0f };

		float heartPerLevel{ 0.040f };
		float lungsPerLevel{ 0.030f };
		float vascularPerLevel{ 0.035f };
		float mantlePerLevel{ 0.030f };
		float instabilityCapPerLevel{ 0.020f };
		float glandPerLevel{ 0.040f };
	};

	// Living-hull bloodstream. One pool fuels compiled weapons, bio-thrust,
	// and glandular repair. Pilot Essence is a different meter (handheld).
	struct AetherConfig
	{
		bool  enabled{ true };
		float maxAether{ 100.0f };
		float maxPerLevel{ 8.0f };
		float maxPerRank{ 12.0f };

		float regenBase{ 5.5f };
		float lungOxygenBias{ 0.40f };
		float lungOxygenScale{ 0.60f };
		float glandPassive{ 1.20f };
		float instabilityFactor{ 0.70f };

		float curveLowUntil{ 0.22f };
		float curveHighFrom{ 0.78f };
		float curveLow{ 1.55f };
		float curveMid{ 1.00f };
		float curveHigh{ 0.40f };
		float overdriveInstability{ 0.10f };

		float spellCost{ 12.0f };
		float spellCostPerHex{ 4.0f };
		float misfireRefund{ 0.35f };
		float starveShotFrac{ 0.35f };
		float instabilityPerSpent{ 0.0040f };

		float idleCost{ 0.0f };
		float cruiseCost{ 2.5f };
		float boostCost{ 8.0f };
		float kickCost{ 6.0f };
		float hopCost{ 22.0f };
		float riftDiveCost{ 38.0f };
		float thrustCostInstability{ 0.80f };

		float starveAt{ 0.12f };
		float starveThrustMul{ 0.45f };

		float repairCost{ 3.5f };
		float repairSkipBelow{ 0.08f };

		float absorbFraction{ 0.35f };
		float absorbMaxPerHit{ 18.0f };

		float riftAmbient{ 1.35f };
		float riftRange{ 8000.0f };

		float bloomCost{ 18.0f };
		float bloomDump{ 0.40f };
		float bloomHeal{ 0.055f };
		float bloomCooldown{ 7.5f };
		float riftVentCost{ 42.0f };
		float riftVentDump{ 0.72f };
		float riftVentCooldown{ 12.0f };
		float riftVentWound{ 0.08f };
		bool  ventInput{ true };
	};

	// Weapon-as-compiler: personal spells become ship-scale archetypes.
	struct WeaponCompilerConfig
	{
		bool  enabled{ true };
		float damageScale{ 1.0f };
		float rangeScale{ 1.0f };
		float durationScale{ 0.50f };
		float hexCellMeters{ 400.0f };
		float hexCooldown{ 2.50f };
		float diminishPerRepeat{ 0.12f };
		float activeDecay{ 0.35f };
		int   baseActiveCap{ 2 };
		float boltAether{ 0.55f };
		float lanceAether{ 1.45f };
		float orbAether{ 1.10f };
		float barrageAether{ 0.85f };
		float riftAether{ 1.80f };
		float fieldAether{ 1.25f };
		float tetherAether{ 1.20f };
		float chaosAether{ 1.35f };
	};

	// Transcendence pack registry (organs / swarm / physics). Interiors and
	// damage-state art are separate; hulls are functional without them.
	struct TranscendenceConfig
	{
		bool        enabled{ true };
		std::string registryPath;
		std::string defaultFamily{ "scBiometalDragon" };
		std::string sharkKeyword{ "KW_BiometalShark" };
		std::string voidSharkKeyword{ "KW_BiometalVoidShark" };
	};

	// Living weapons / shields / fire mods for biometal ships. Ships and
	// hull lines stay in the Transcendence registry — this pack never
	// registers lwViper / Carrier / Sentinel.
	struct NovaDriftOptionConfig
	{
		bool        enabled{ false };
		bool        registerWeapons{ true };
		bool        registerShields{ true };
		bool        registerMods{ true };
		bool        registerShips{ false };
		bool        useDataTextures{ true };
		std::string assetRoot{ "ArcaneConduit/assets/NovaDriftOption" };
		std::string registryPath;
		std::string defaultChamber{ "lwBlasterChamber" };
	};

	// Scale / brood / cargo bay. Stock rebuilds from glands + Aether; launches
	// are extra compile hexes (OverlayBurst), not independent Havok drones.
	struct EggChamberConfig
	{
		bool         enabled{ true };
		HullMaterial material{ HullMaterial::PlasmaThread };
		float        rebuildSeconds{ 0.0f };  // 0 = registry ticks/60
		int          baseCap{ 8 };
		int          capPerRank{ 8 };
		int          hardCap{ 48 };
		float        hatchAether{ 4.5f };
		int          barrageSpend{ 3 };
		int          orbSpend{ 1 };
	};

	// SFSE-only creature / mount hybrid. Tentacles are data slots — not Havok
	// sub-actors and not a Transcendence player hull.
	struct VoidSquidConfig
	{
		bool        enabled{ true };
		std::string keyword{ "KW_BiometalVoidSquid" };
		int         tentacleCount{ 6 };
		float       jetMul{ 1.35f };
		float       tentacleCooldown{ 2.8f };
		float       lashCost{ 8.0f };
		float       whipCost{ 22.0f };
		float       pulseCost{ 28.0f };
		float       grabCost{ 18.0f };
		float       channelCost{ 14.0f };
		float       graspCost{ 24.0f };
		float       graspDuration{ 4.5f };
		float       graspRange{ 1800.0f };
		float       graspCone{ 0.50f };  // min forward dot
		int         graspTentacles{ 3 };
		float       beakCost{ 20.0f };
		float       beakDamage{ 85.0f };
		float       beakMaxInstability{ 0.72f };
		float       beakCooldown{ 5.0f };
		float       beakPullImpulse{ 36.0f };
	};

	// Transcendence-style edge plates on living ships. Vanilla already
	// applies the full hit to health AV; armor heals the absorbed share
	// back so net hull only takes spill.
	struct ArmorConfig
	{
		bool  enabled{ true };
		int   plateCount{ 6 };
		float absorbFraction{ 0.85f };
		float armorRegenPerPulse{ 0.060f };
		float ruptureInstability{ 0.12f };
		float spillInstabilityMul{ 1.15f };
		float spillOrganLoad{ 0.18f };
		float regenIron{ 0.80f };
		float regenGel{ 1.25f };
		float regenCryo{ 0.70f };
		float regenRift{ 0.85f };
		float regenPlasma{ 0.90f };
		float absorbIron{ 1.20f };
		float absorbGel{ 0.75f };
		float absorbCryo{ 0.90f };
		float absorbRift{ 0.95f };
		float absorbPlasma{ 0.90f };
		float cryoHpCap{ 0.88f };
		float veilAbsorbFraction{ 0.30f };
	};

	// Lore onset when a living hull is edited (family / organ / armor).
	// Not a crafting catalog — see SPEC-BiometalMutagen.md.
	struct MutagenConfig
	{
		bool  enabled{ true };
		float injectInstability{ 0.12f };
		float onsetSeconds{ 4.0f };
		bool  burstFx{ true };
	};

	// Visual + combat size. One committed mul, optional short pulse, family
	// clamp. Not a TX modifier shop — see SPEC-BiometalDrift.md.
	struct ResizeConfig
	{
		bool  enabled{ true };
		bool  scaleOccupants{ true };  // same-cell GetSpaceship() refs + swallow prey
		float minScale{ 0.60f };
		float maxScale{ 2.50f };
		float blendPerSecond{ 1.20f };
		float growthSurgeMul{ 1.20f };
		float growthSurgeSeconds{ 5.0f };
	};

	// Ship-weapon Conduit gate. Keyword policy lives in ARC::Targeting::ShipCastOf;
	// this list adds extra EditorIDs (Arc_Spell_* or bare id) that must not fire
	// from a ship mapping / mantle compile.
	struct ShipCastConfig
	{
		bool                     enabled{ true };
		std::vector<std::string> forbidEditorIDs;
	};

	// Space Whale ingest — pull + digest ticks + escape-from-inside stand-in.
	// Not TX swallow XML / resize colliders.
	struct SwallowConfig
	{
		bool  enabled{ true };
		float range{ 1100.0f };
		float digestSeconds{ 8.0f };
		float escapeNeed{ 0.18f };
		float cooldown{ 12.0f };
		float aetherCost{ 18.0f };
		float aetherGrant{ 24.0f };
		float preyWoundPerSecond{ 0.04f };
		float pullImpulse{ 22.0f };
		float stunSeconds{ 2.0f };
	};

	// Leviathan snake tail. STAT vertebrae chained aft-to-aft from ship
	// level (not player level). Not independent Havok bodies.
	struct SpineConfig
	{
		bool        enabled{ true };
		std::string segmentEditorID{ "Arc_STAT_scLeviathanSegment" };
		int         segPerLevel{ 5 };
		int         maxSegments{ 12 };
		float       spacing{ 2.8f };
		float       headSpacing{ 5.5f };
		float       segScale{ 1.0f };
		float       blendPerSecond{ 8.0f };
		float       claimRange{ 48.0f };
	};

	// Mesh-driven bio-field over vanilla SpaceshipShieldHealth. MaterialID /
	// corruption / instability vary regen and flicker; no new organ ID.
	struct ShieldConfig
	{
		bool        enabled{ true };
		std::string healthAV{ "SpaceshipShieldHealth" };
		std::string maxAV{ "ShieldMaxHealth" };
		float       regenPerSecond{ 0.035f };
		float       damageInstability{ 0.16f };
		float       collapseInstability{ 0.22f };
		float       collapseHullWound{ 0.04f };
		float       overloadAt{ 0.85f };
		float       flickerAt{ 0.40f };
		float       catastrophicAt{ 0.95f };
		float       phaseHealFrac{ 0.35f };
		float       parasiticLeech{ 0.04f };
		float       cryoShatterTaken{ 0.12f };
		float       armorIronMaxMul{ 1.15f };
		float       armorGelRegenMul{ 1.25f };
		float       armorCryoRegenMul{ 0.70f };
		float       armorRiftPhaseMul{ 1.35f };
		float       armorPlasmaSensMul{ 1.20f };
		float       regenIron{ 0.75f };
		float       regenGel{ 1.40f };
		float       regenCryo{ 0.65f };
		float       regenRift{ 0.90f };
		float       regenPlasma{ 0.85f };
		float       maxIron{ 1.25f };
		float       maxGel{ 0.80f };
		float       maxCryo{ 0.95f };
		float       maxRift{ 1.00f };
		float       maxPlasma{ 0.90f };
	};

	// One weapon -> Conduit rune binding (Starborn Ship Arsenal entry).
	struct WeaponBinding
	{
		std::uint32_t powerFormID{ 0 };
		std::string   powerEditorID;
		float         baseChancePercent{ 100.0f };
		float         cooldownSeconds{ 0.0f };
		float         starPowerCost{ 0.0f };  // pilot meter drain (0 = use global default)
		float         shipPowerCost{ 0.0f };  // optional hybrid reactor load
		float         essenceCost{ 0.0f };    // Arcane Essence (0 = catalog / DefaultEssenceCost)
		School        school{ School::Unknown };
		std::string   material;  // Catalog name (ice, flesh, gel…). Empty = school default.
		int           minRank{ 1 };
	};

	// Gating rules from the cockpit-seat / Starborn-pilot design.
	struct RequirementsConfig
	{
		bool        requireStarbornPilot{ true };
		bool        requireSeatAbility{ true };
		std::string starbornKeywordEditorID;    // e.g. Starborn trait keyword
		std::vector<std::string> seatFurnitureKeywords;  // the seat object the pilot sits in must carry one
		float       minStarPowerPercent{ 0.0f };    // global floor (0..100 of max meter)
		float       defaultStarPowerCost{ 25.0f };  // per-shot drain if binding omits cost
	};

	// Perk-mod integration (keyword-driven, no hardcoded mod names).
	struct PerkIntegrationConfig
	{
		bool        enabled{ true };
		bool        excludeSummonPowers{ true };
		std::string starbornKeywordFilter;  // comma-separated editor ids / substrings
	};

	// A single ship-weapon fire event, resolved into the actors/forms we need.
	struct FireEvent
	{
		RE::TESObjectREFR* shipRef{ nullptr };
		RE::TESForm*       weaponForm{ nullptr };
		RE::Actor*         pilot{ nullptr };
		RE::Actor*         gunner{ nullptr };
		RE::TESObjectREFR* target{ nullptr };
		float              shipHullPercent{ 1.0f };
		float              pilotStarPowerPercent{ 1.0f };  // current meter / max (0..1)
		bool               pilotInStarbornSeat{ false };
	};
}
