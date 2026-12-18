#pragma once

// Runtime material table.
//
// Builtins (Emit::Material, currently 0–37): data is compiled into the DLL
// (constexpr GPU tables + SeedBuiltins). That is the fast path. Do not
// renumber them — mods may hard-code those IDs. First-party may still
// append new enum values at Count (same DLL-resident tables).
//
// Extras (Count–2047): user/mod materials without a DLL rebuild. Drop
// Data/SFSE/Plugins/MadScience/Materials/*.ini. Look up by name
// (Catalog::Lookup / MaterialID) so a later builtin append does not break
// scripts. GPU still gets a copied profile table at load; CPU flags and
// reactions for extras go through this catalog instead of constexpr.
//
// When Def grows (new fields), every slot has those properties. Distinct
// substances (steel vs generic metal, silicon vs sand, exotic vs plasma)
// are compiled IDs: WorldId 256–279, ElementId 280–397, AnomalyId 398–411,
// ResourceId 412–458 (Starfield wiki compounds / unique ores / organics).
// Base=/Template= only copies another Def and writes listed keys — close
// variants, not a new fluid. Composite=name:w,name:w blends 2–4 parent
// Defs into this slot (weighted properties, OR'd damage, voted death/phase)
// and Mix=1 (default for two parents) makes GPU A+B particles become this ID.
// New packs should claim 459+ (1024+ if crowded)
// so they do not collide with compiled bands or already-shipped 64–255 extras.
// 0–37 stay frozen.
//
// Spell-library names (ARCANE_FLUID_01, …) are aliases on builtins 14–26
// plus first-party extras in arcane_fluids.ini. Mods should pick unused
// IDs (459+, or 1024+ if that band is crowded).

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace FLP::Catalog
{
	// 2048 unique IDs; N² GPU reaction table is 16 MB. WorldId 256–279,
	// ElementId 280–397, AnomalyId 398–411, and ResourceId 412–458 are compiled.
	// Composite= blends parent Defs into a new ID. Base=/Template= only adjusts
	// values already on Def.
	constexpr std::uint32_t kMaxSlots = 2048;
	constexpr std::uint8_t  kMaxParents = 4;
	constexpr float         kNoTemp = 9999.0f;
	constexpr float         kNoThreshold = -1.0f;

	// First-party world-science IDs. Not Emit::Material::Count — 0–37 stay
	// frozen and 38–51 stay Conduit INI extras. These are compiled Defs
	// (properties + GPU/CPU reactions) for distinct substances. Close
	// variants still use Base=/Template= on INI extras above ResourceId::Last.
	namespace WorldId
	{
		constexpr std::uint32_t First = 256;
		constexpr std::uint32_t Steel = 256;
		constexpr std::uint32_t Stainless = 257;
		constexpr std::uint32_t Aluminum = 258;
		constexpr std::uint32_t Titanium = 259;
		constexpr std::uint32_t Tungsten = 260;
		constexpr std::uint32_t Lead = 261;
		constexpr std::uint32_t Tin = 262;
		constexpr std::uint32_t Nickel = 263;
		constexpr std::uint32_t Zinc = 264;
		constexpr std::uint32_t Bronze = 265;
		constexpr std::uint32_t Granite = 266;
		constexpr std::uint32_t Marble = 267;
		constexpr std::uint32_t Concrete = 268;
		constexpr std::uint32_t Limestone = 269;
		constexpr std::uint32_t Dirt = 270;
		constexpr std::uint32_t Rubber = 271;
		constexpr std::uint32_t Leather = 272;
		constexpr std::uint32_t Cloth = 273;
		constexpr std::uint32_t CarbonFiber = 274;
		constexpr std::uint32_t Seawater = 275;
		constexpr std::uint32_t Ethanol = 276;
		constexpr std::uint32_t Honey = 277;
		constexpr std::uint32_t Glycerol = 278;
		constexpr std::uint32_t Snow = 279;
		constexpr std::uint32_t Last = 279;
	}

	// IUPAC Z=1–118. Slot = 280 + (Z-1). Names already claimed by builtins
	// 0–37 or WorldId (iron, mercury, aluminum, …) stay on those IDs;
	// the element slot is still a distinct substance (element_fe vs iron 25).
	namespace ElementId
	{
		constexpr std::uint32_t First = 280;
		constexpr std::uint32_t Last = 397;
		constexpr std::uint32_t Count = 118;

		[[nodiscard]] constexpr std::uint32_t Slot(std::uint32_t a_z) noexcept
		{
			return (a_z >= 1 && a_z <= Count) ? First + (a_z - 1) : 0;
		}

		[[nodiscard]] constexpr std::uint32_t Z(std::uint32_t a_id) noexcept
		{
			return (a_id >= First && a_id <= Last) ? (a_id - First + 1) : 0;
		}
	}

	// Exotic / energy-matter stand-ins (Shattered Space Vortex physics, not
	// DLC loot clones). Cannot be Base= overlays on plasma 20, mist 18,
	// slime 23, or aether_ichor 38. UnstableVortex / DarkCyst / GlowCyst
	// are composites (blended parent properties + GPU mix → this ID).
	namespace AnomalyId
	{
		constexpr std::uint32_t First = 398;
		constexpr std::uint32_t ExoticMatter = 398;
		constexpr std::uint32_t EnergyMatter = 399;
		constexpr std::uint32_t VortexMist = 400;
		constexpr std::uint32_t PhasingVapor = 401;
		constexpr std::uint32_t BindingVortex = 402;
		constexpr std::uint32_t UnstableVortex = 403;
		constexpr std::uint32_t VortexShard = 404;
		constexpr std::uint32_t VortexCyst = 405;
		constexpr std::uint32_t DarkCyst = 406;
		constexpr std::uint32_t GlowCyst = 407;
		constexpr std::uint32_t Gravium = 408;
		constexpr std::uint32_t RiftDust = 409;
		constexpr std::uint32_t AnaskoGlass = 410;
		constexpr std::uint32_t NullVacuum = 411;
		constexpr std::uint32_t Last = 411;
	}

	// Starfield wiki resources that are not a bare element (compounds,
	// unique minerals, harvest organics, a few manufactured fluids).
	// Elements on the wiki map to ElementId / WorldId / emit IDs via aliases
	// (MaterialID("helium-3"), MaterialID("h2o")). Harvest variants
	// (adhesive_bone, …) are aliases on the base organic, not new IDs.
	// https://starfieldwiki.net/wiki/Starfield:Resources
	namespace ResourceId
	{
		constexpr std::uint32_t First = 412;
		constexpr std::uint32_t Alkanes = 412;
		constexpr std::uint32_t Benzene = 413;
		constexpr std::uint32_t CarboxylicAcids = 414;
		constexpr std::uint32_t Chlorosilanes = 415;
		constexpr std::uint32_t Tetrafluorides = 416;
		constexpr std::uint32_t IonicLiquids = 417;
		constexpr std::uint32_t Aldumite = 418;
		constexpr std::uint32_t Indicite = 419;
		constexpr std::uint32_t Rothicite = 420;
		constexpr std::uint32_t Tasine = 421;
		constexpr std::uint32_t Veryl = 422;
		constexpr std::uint32_t Vytinium = 423;
		constexpr std::uint32_t Caelumite = 424;
		constexpr std::uint32_t AqueousHematite = 425;
		constexpr std::uint32_t Adhesive = 426;
		constexpr std::uint32_t AminoAcids = 427;
		constexpr std::uint32_t Analgesic = 428;
		constexpr std::uint32_t Antimicrobial = 429;
		constexpr std::uint32_t Aromatic = 430;
		constexpr std::uint32_t Biosuppressant = 431;
		constexpr std::uint32_t Cosmetic = 432;
		constexpr std::uint32_t Fiber = 433;
		constexpr std::uint32_t Hallucinogen = 434;
		constexpr std::uint32_t Hypercatalyst = 435;
		constexpr std::uint32_t Immunostimulant = 436;
		constexpr std::uint32_t Lubricant = 437;
		constexpr std::uint32_t LuxuryTextile = 438;
		constexpr std::uint32_t Membrane = 439;
		constexpr std::uint32_t MemorySubstrate = 440;
		constexpr std::uint32_t MetabolicAgent = 441;
		constexpr std::uint32_t Neurologic = 442;
		constexpr std::uint32_t Nutrient = 443;
		constexpr std::uint32_t Ornamental = 444;
		constexpr std::uint32_t Pigment = 445;
		constexpr std::uint32_t Polymer = 446;
		constexpr std::uint32_t Sealant = 447;
		constexpr std::uint32_t Sedative = 448;
		constexpr std::uint32_t Solvent = 449;
		constexpr std::uint32_t Spice = 450;
		constexpr std::uint32_t Stimulant = 451;
		constexpr std::uint32_t Structural = 452;
		constexpr std::uint32_t Toxin = 453;
		constexpr std::uint32_t Spidroin = 454;
		constexpr std::uint32_t GastronomicDelight = 455;
		constexpr std::uint32_t QuarkTissues = 456;
		constexpr std::uint32_t IsotopicCoolant = 457;
		constexpr std::uint32_t Monopropellant = 458;
		constexpr std::uint32_t Last = 458;
	}

	namespace Dmg
	{
		constexpr std::uint32_t Arcane = 1u << 0;
		constexpr std::uint32_t Impact = 1u << 1;
		constexpr std::uint32_t Frost = 1u << 2;
		constexpr std::uint32_t Shock = 1u << 3;
		constexpr std::uint32_t Fire = 1u << 4;
		constexpr std::uint32_t Void = 1u << 5;
		constexpr std::uint32_t Plasma = 1u << 6;
		constexpr std::uint32_t Metal = 1u << 7;
		constexpr std::uint32_t Blunt = 1u << 8;
		constexpr std::uint32_t Chill = 1u << 9;
		constexpr std::uint32_t Corruption = 1u << 10;
	}

	enum class DeathKind : std::uint8_t
	{
		Motes = 0,
		Residue,
		Flash,
		Implode,
		Sparks,
		Solidify,
		Crystal,
		Collapse,
		Char,
		Web
	};

	enum class PhaseAction : std::uint8_t
	{
		None = 0,
		PhaseFluid,
		Solidify,
		Ignite,
		Crystallize,
		ChainLink,
		ArcBurst,
		FlameJet,
		LavaBurst,
		PhaseOut,
		Teleport,
		Harden,
		Condense
	};

	struct ContactEffect
	{
		float healthPerSecond{ 0.0f };  // positive heals, negative damages
		float linger{ 0.0f };
		float interval{ 1.0f };
		bool reactObjects{ false };
		std::string spell;  // self-delivery SPEL editor ID
	};

	struct Def
	{
		std::string   name;
		float         speed{ 2.8f };
		float         spread{ 1.0f };
		float         hp{ 40.0f };
		float         impulse{ 2.0f };
		std::uint32_t debris{ 128 };
		float         gravMul{ 1.0f };
		float         bounceMul{ 1.0f };
		float         slide{ 1.0f };
		float         air{ 1.0f };
		bool          hide{ false };
		bool          sparks{ false };
		bool          shatter{ false };
		bool          emitLiquid{ true };
		bool          solid{ false };
		bool          gas{ false };
		bool          granular{ false };
		bool          tissue{ false };
		bool          phaseFluid{ false };
		bool          builtin{ false };
		bool          defined{ false };
		float         albedoR{ 0.40f };
		float         albedoG{ 0.55f };
		float         albedoB{ 0.50f };

		// Spell-physics profile. GPU integrate still reads grav/bounce/slide/air;
		// these drive split / merge / phase / conductivity on the CPU.
		float         density{ 1.0f };
		float         viscosity{ 0.40f };
		float         surfaceTension{ 0.20f };
		float         conductivity{ 0.50f };
		float         magneticAffinity{ 0.0f };
		float         freezeC{ kNoTemp };
		float         meltC{ kNoTemp };
		float         vaporizeC{ kNoTemp };
		float         igniteC{ kNoTemp };
		float         condenseC{ kNoTemp };
		float         phaseInstability{ kNoThreshold };
		float         phaseAether{ kNoThreshold };
		float         phaseMagnetic{ kNoThreshold };
		std::uint32_t damageMask{ Dmg::Arcane };
		std::uint8_t  splitMin{ 4 };
		std::uint8_t  splitMax{ 8 };
		float         splitVelInherit{ 0.40f };
		float         mergeDamage{ 0.10f };
		float         mergeInstability{ 0.05f };
		float         residueSeconds{ 0.0f };
		// HDR glow strength for the splat (molten rock/metal). < 0 = automatic:
		// non-solid materials with MeltC >= 500 glow at 3. INI key Glow=.
		float         glow{ -1.0f };
		// Bead look, < 0 = automatic from the material. INI GrainSize= (m),
		// GrainShape= round|cube|shard|flake|grain or 0-4.
		float         grainSize{ -1.0f };
		float         grainShape{ -1.0f };
		// Hardened form when it cools exposed to air (lava -> pumice); the
		// resting body uses becomeSolid (lava -> obsidian). 0 = none.
		std::uint32_t becomeAirSolid{ 0 };
		// What it turns into when its life runs out (acid -> fumes, blood ->
		// dried blood, ember -> ash, oil -> tar). 0 = use phase siblings.
		// INI DecayTo= (name or ID).
		std::uint32_t decayTo{ 0 };
		// Always magic (conjured): every particle clears up when its time is
		// up. INI MagicBorn=1. Arcane fluids and plasma by default.
		bool          magicBorn{ false };
		// Flame of this material when it burns. FlameC = flame temperature in
		// C (< 0 = automatic: 1100 if it ignites, else none); FlameColor = the
		// emission colour of its chemistry (copper green, sodium yellow) and
		// FlameTint 0-1 how much of the flame it colours vs plain heat glow.
		float         flameC{ -1.0f };
		float         flameR{ 1.0f };
		float         flameG{ 1.0f };
		float         flameB{ 1.0f };
		float         flameTint{ 0.0f };
		DeathKind     death{ DeathKind::Motes };
		PhaseAction   phaseAction{ PhaseAction::None };
		std::uint8_t  parentCount{ 0 };
		std::uint32_t parents[kMaxParents]{};
		float         parentW[kMaxParents]{};
		// Phase siblings (distinct IDs of the same substance). 0 = unset.
		// Contact edges use BecomeWith= → ParticleReact; no temperature sim.
		std::uint32_t becomeSolid{ 0 };
		std::uint32_t becomeLiquid{ 0 };
		std::uint32_t becomeGas{ 0 };
		ContactEffect contact;
	};

	struct GpuProfile
	{
		float gravMul;
		float bounceMul;
		float slide;
		float air;
		float density;
		float viscosity;
		float surfaceTension;
		float kind; // 0 liquid, 1 solid, 2 gas, 3 granular
		float albedoR;
		float albedoG;
		float albedoB;
		float albedoA;  // > 1 = glowing melt, glow strength albedoA - 1
		// Grain look for the bead splat (granular, solid debris, gas): world
		// size in metres and shape 0 round, 1 cube, 2 shard, 3 flake, 4 grain.
		float grainSize;
		float grainShape;
		float pad0;
		float pad1;
		// Flame when this material burns: emission tint x strength (line
		// colour of its chemistry) and flame temperature in C (0 = does not
		// burn). Flames carry their fuel's id, so the tint follows the fuel.
		float flameR;
		float flameG;
		float flameB;
		float flameC;
	};

	// Value deltas on a copied Def. has* fields are the only writes; Overlay
	// cannot add a new property kind — that goes on Def, then every slot.
	struct Overlay
	{
		bool hasSpeed{ false };
		bool hasSpread{ false };
		bool hasHp{ false };
		bool hasImpulse{ false };
		bool hasDebris{ false };
		bool hasGravMul{ false };
		bool hasBounceMul{ false };
		bool hasSlide{ false };
		bool hasAir{ false };
		bool hasHide{ false };
		bool hasDensity{ false };
		bool hasViscosity{ false };
		bool hasSurfaceTension{ false };
		bool hasConductivity{ false };
		bool hasMagneticAffinity{ false };
		bool hasDamageMask{ false };
		bool hasSplitMin{ false };
		bool hasSplitMax{ false };
		bool hasSplitVel{ false };
		bool hasMergeDamage{ false };
		bool hasMergeInstability{ false };
		bool hasResidueSeconds{ false };
		bool hasPhase{ false };
		bool hasDeath{ false };
		bool hasPhaseAction{ false };

		float         speed{ 2.8f };
		float         spread{ 1.0f };
		float         hp{ 40.0f };
		float         impulse{ 2.0f };
		std::uint32_t debris{ 128 };
		float         gravMul{ 1.0f };
		float         bounceMul{ 1.0f };
		float         slide{ 1.0f };
		float         air{ 1.0f };
		bool          hide{ false };
		float         density{ 1.0f };
		float         viscosity{ 0.40f };
		float         surfaceTension{ 0.20f };
		float         conductivity{ 0.50f };
		float         magneticAffinity{ 0.0f };
		std::uint32_t damageMask{ Dmg::Arcane };
		std::uint8_t  splitMin{ 4 };
		std::uint8_t  splitMax{ 8 };
		float         splitVelInherit{ 0.40f };
		float         mergeDamage{ 0.10f };
		float         mergeInstability{ 0.05f };
		float         residueSeconds{ 0.0f };
		std::string   phase;
		DeathKind     death{ DeathKind::Motes };
		PhaseAction   phaseAction{ PhaseAction::None };
	};

	void Load();

	[[nodiscard]] const Def& Get(std::uint32_t a_id) noexcept;
	// Copy of the catalog template for a_id (clamp; empty/default if OOB).
	[[nodiscard]] Def Resolve(std::uint32_t a_id);
	// Apply Overlay value deltas onto dst in memory (does not invent fields).
	void ApplyOverlay(Def& a_dst, const Overlay& a_overlay) noexcept;

	[[nodiscard]] std::optional<std::uint32_t> Lookup(std::string_view a_name);
	[[nodiscard]] std::uint32_t Clamp(std::uint32_t a_id) noexcept;
	[[nodiscard]] std::uint32_t ExtraCount() noexcept;
	[[nodiscard]] std::optional<float> TryReaction(std::uint32_t a_a, std::uint32_t a_b) noexcept;
	// GPU mix product when a and b touch (undirected). None if no composite.
	[[nodiscard]] std::optional<std::uint32_t> MixOf(std::uint32_t a_a, std::uint32_t a_b) noexcept;
	// Directed ParticleReact / builtin GPU cell (self vs other). None if keep.
	// Value may be kReactDie. Same table flasks, Morph::ReactRadius, and GPU use.
	[[nodiscard]] std::optional<std::uint32_t> ProductOf(std::uint32_t a_self, std::uint32_t a_other) noexcept;
	[[nodiscard]] std::uint8_t ParentCount(std::uint32_t a_id) noexcept;
	[[nodiscard]] std::uint32_t ParentAt(std::uint32_t a_id, std::uint32_t a_index) noexcept;
	[[nodiscard]] float ParentWeight(std::uint32_t a_id, std::uint32_t a_index) noexcept;

	[[nodiscard]] float Speed(std::uint32_t a_id) noexcept;
	[[nodiscard]] float Spread(std::uint32_t a_id) noexcept;
	[[nodiscard]] float BreakHP(std::uint32_t a_id) noexcept;
	[[nodiscard]] float BreakImpulse(std::uint32_t a_id) noexcept;
	[[nodiscard]] std::uint32_t BreakDebris(std::uint32_t a_id) noexcept;
	[[nodiscard]] bool PreferHide(std::uint32_t a_id) noexcept;
	[[nodiscard]] bool IsSolid(std::uint32_t a_id) noexcept;
	[[nodiscard]] bool IsGas(std::uint32_t a_id) noexcept;
	[[nodiscard]] bool IsGranular(std::uint32_t a_id) noexcept;
	[[nodiscard]] bool IsTissue(std::uint32_t a_id) noexcept;
	[[nodiscard]] bool IsLiquid(std::uint32_t a_id) noexcept;
	[[nodiscard]] bool IsPhaseFluid(std::uint32_t a_id) noexcept;

	[[nodiscard]] float Density(std::uint32_t a_id) noexcept;
	[[nodiscard]] float Viscosity(std::uint32_t a_id) noexcept;
	[[nodiscard]] float SurfaceTension(std::uint32_t a_id) noexcept;
	[[nodiscard]] float Conductivity(std::uint32_t a_id) noexcept;
	[[nodiscard]] float MagneticAffinity(std::uint32_t a_id) noexcept;
	[[nodiscard]] std::uint32_t DamageMask(std::uint32_t a_id) noexcept;
	[[nodiscard]] std::uint8_t SplitMin(std::uint32_t a_id) noexcept;
	[[nodiscard]] std::uint8_t SplitMax(std::uint32_t a_id) noexcept;
	[[nodiscard]] float SplitVelInherit(std::uint32_t a_id) noexcept;
	[[nodiscard]] float MergeDamage(std::uint32_t a_id) noexcept;
	[[nodiscard]] float MergeInstability(std::uint32_t a_id) noexcept;
	[[nodiscard]] float ResidueSeconds(std::uint32_t a_id) noexcept;
	// True when a material with no explicit lifetime should stay until cleaned
	// up (it has no natural successor and is not magic or a gas).
	[[nodiscard]] bool PersistsByDefault(std::uint32_t a_id) noexcept;
	[[nodiscard]] bool MagicBorn(std::uint32_t a_id) noexcept;
	[[nodiscard]] DeathKind DeathOf(std::uint32_t a_id) noexcept;
	[[nodiscard]] PhaseAction PhaseOf(std::uint32_t a_id) noexcept;
	[[nodiscard]] std::string_view PhaseName(std::uint32_t a_id) noexcept;
	[[nodiscard]] std::string DamageName(std::uint32_t a_id);

	// Phase siblings: BecomeSolid=/BecomeLiquid=/BecomeGas= on the Def.
	// Returns 0 if unset. asPhase is liquid|solid|gas|vapor|mist.
	[[nodiscard]] std::uint32_t BecomeSolid(std::uint32_t a_id) noexcept;
	[[nodiscard]] std::uint32_t BecomeLiquid(std::uint32_t a_id) noexcept;
	[[nodiscard]] std::uint32_t BecomeGas(std::uint32_t a_id) noexcept;
	[[nodiscard]] std::uint32_t PhaseSibling(std::uint32_t a_id, std::string_view a_phase) noexcept;

	void FillGpuProfiles(GpuProfile* a_out, std::uint32_t a_count) noexcept;

	constexpr std::uint32_t kReactNone = 0xFFFFFFFFu;
	constexpr std::uint32_t kReactDie = 0xFFFFFFFEu;
	constexpr std::uint32_t kReactCells = kMaxSlots * kMaxSlots;

	// N×N directed table: self*kMaxSlots+other → new material, kReactDie, or kReactNone.
	void FillGpuReactions(std::uint32_t* a_out, std::uint32_t a_count) noexcept;
}
