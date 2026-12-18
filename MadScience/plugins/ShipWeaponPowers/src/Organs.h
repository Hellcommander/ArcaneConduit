#pragma once

#include <array>
#include <cctype>
#include <cstdint>
#include <optional>
#include <string_view>

namespace SWP
{
	// Living-hull organ index. Order is the update sequence: heart pulse
	// drives everything else.
	enum class OrganId : std::uint8_t
	{
		Heart = 0,     // Aether Heart — pulse, spell energy, instability
		Lungs = 1,     // Flux Lungs — pressure, stealth, projectile velocity
		Mantle = 2,    // Synaptic Mantle — spell → ship-weapon compile
		Vascular = 3,  // Vascular Rails — routing, cooldown, overload
		Glands = 4,    // Glandular Nodes — hull / organ / instability regen
		Mesh = 5,      // Bio-Mesh Interface — input smoothing, spell shaping
		EggChamber = 6,  // Scale / brood / cargo bay. Append only — do not insert.
		Count
	};

	inline constexpr std::size_t kOrganCount = static_cast<std::size_t>(OrganId::Count);

	[[nodiscard]] constexpr std::string_view OrganName(OrganId a_id) noexcept
	{
		switch (a_id) {
		case OrganId::Heart:
			return "Heart";
		case OrganId::Lungs:
			return "Lungs";
		case OrganId::Mantle:
			return "Mantle";
		case OrganId::Vascular:
			return "Vascular";
		case OrganId::Glands:
			return "Glands";
		case OrganId::Mesh:
			return "Mesh";
		case OrganId::EggChamber:
			return "EggChamber";
		default:
			return "Unknown";
		}
	}

	// Catalog aliases (FLP builtins): liquidiron 25, gel 14, cryo_slush 17,
	// rift_tar 24, plasma_thread 20. Per-organ overrides are allowed.
	enum class HullMaterial : std::uint8_t
	{
		LiquidIron = 0,
		ArcaneGel,
		CryoSlush,
		RiftTar,
		PlasmaThread,
		Count
	};

	[[nodiscard]] constexpr std::string_view HullMaterialName(HullMaterial a_mat) noexcept
	{
		switch (a_mat) {
		case HullMaterial::LiquidIron:
			return "liquidiron";
		case HullMaterial::ArcaneGel:
			return "gel";
		case HullMaterial::CryoSlush:
			return "cryo_slush";
		case HullMaterial::RiftTar:
			return "rift_tar";
		case HullMaterial::PlasmaThread:
			return "plasma_thread";
		default:
			return "gel";
		}
	}

	[[nodiscard]] constexpr std::string_view HullMaterialLabel(HullMaterial a_mat) noexcept
	{
		switch (a_mat) {
		case HullMaterial::LiquidIron:
			return "Liquid Iron";
		case HullMaterial::ArcaneGel:
			return "Arcane Gel";
		case HullMaterial::CryoSlush:
			return "Cryo Slush";
		case HullMaterial::RiftTar:
			return "Rift Tar";
		case HullMaterial::PlasmaThread:
			return "Plasma Thread";
		default:
			return "Unknown";
		}
	}

	enum class Corruption : std::uint8_t
	{
		None = 0,
		Fractured,     // unstable, multi-pulse firing
		Parasitic,     // drain target to heal hull
		Chaotic,       // unpredictable extra hexes / overlays
		VoidTouched,   // phase projectiles, hop thrust
		Count
	};

	[[nodiscard]] constexpr std::string_view CorruptionName(Corruption a_kind) noexcept
	{
		switch (a_kind) {
		case Corruption::Fractured:
			return "Fractured";
		case Corruption::Parasitic:
			return "Parasitic";
		case Corruption::Chaotic:
			return "Chaotic";
		case Corruption::VoidTouched:
			return "Void-Touched";
		default:
			return "None";
		}
	}

	// Scalar table for a hull fluid. Multipliers stack per-organ then as a
	// ship-wide blend (heart/lungs dominate thrust; mantle dominates weapons).
	struct MaterialProfile
	{
		float thrust{ 1.0f };
		float arcDamage{ 1.0f };
		float stealth{ 1.0f };
		float regen{ 1.0f };
		float conductivity{ 1.0f };
		float frost{ 1.0f };
		float voidFx{ 1.0f };
		float plasma{ 1.0f };
		float projectileVel{ 1.0f };
	};

	[[nodiscard]] constexpr MaterialProfile ProfileOf(HullMaterial a_mat) noexcept
	{
		switch (a_mat) {
		case HullMaterial::LiquidIron:
			return { 1.05f, 1.35f, 0.70f, 0.85f, 1.40f, 0.80f, 0.70f, 1.10f, 1.10f };
		case HullMaterial::ArcaneGel:
			return { 0.88f, 0.90f, 1.30f, 1.45f, 0.80f, 1.00f, 0.90f, 0.85f, 0.90f };
		case HullMaterial::CryoSlush:
			return { 0.78f, 0.82f, 1.12f, 0.70f, 0.60f, 1.50f, 0.80f, 0.70f, 0.85f };
		case HullMaterial::RiftTar:
			return { 0.96f, 1.00f, 1.18f, 0.90f, 0.90f, 0.90f, 1.50f, 0.80f, 1.22f };
		case HullMaterial::PlasmaThread:
			return { 1.22f, 1.18f, 0.58f, 0.80f, 1.25f, 0.70f, 1.10f, 1.45f, 1.35f };
		default:
			return {};
		}
	}

	// Stacks when several organs share a corruption. CompileShot and pulse
	// thrust both read this instead of ad-hoc if-chains.
	struct CorruptionFx
	{
		std::uint32_t extraHexes{ 0 };
		float         instabilityMul{ 1.0f };
		float         damageMul{ 1.0f };
		float         cooldownMul{ 1.0f };
		float         velMul{ 1.0f };
		float         hopChance{ 0.0f };
		float         hopMeters{ 0.0f };
		bool          parasitic{ false };
		bool          chaotic{ false };
		bool          voidPhase{ false };
	};

	[[nodiscard]] constexpr CorruptionFx MutateOf(Corruption a_kind) noexcept
	{
		switch (a_kind) {
		case Corruption::Fractured:
			return { 2, 1.40f, 1.00f, 0.85f, 1.00f, 0.00f, 0.0f, false, false, false };
		case Corruption::Parasitic:
			return { 0, 1.05f, 1.05f, 1.00f, 1.00f, 0.00f, 0.0f, true, false, false };
		case Corruption::Chaotic:
			return { 1, 1.20f, 1.00f, 1.00f, 1.00f, 0.12f, 8.0f, false, true, false };
		case Corruption::VoidTouched:
			return { 0, 1.15f, 1.00f, 0.95f, 1.15f, 0.35f, 42.0f, false, false, true };
		default:
			return {};
		}
	}

	[[nodiscard]] constexpr CorruptionFx StackMutate(CorruptionFx a_a, const CorruptionFx& a_b) noexcept
	{
		a_a.extraHexes += a_b.extraHexes;
		a_a.instabilityMul *= a_b.instabilityMul;
		a_a.damageMul *= a_b.damageMul;
		a_a.cooldownMul *= a_b.cooldownMul;
		a_a.velMul *= a_b.velMul;
		a_a.hopChance = a_a.hopChance > a_b.hopChance ? a_a.hopChance : a_b.hopChance;
		a_a.hopMeters = a_a.hopMeters > a_b.hopMeters ? a_a.hopMeters : a_b.hopMeters;
		a_a.parasitic = a_a.parasitic || a_b.parasitic;
		a_a.chaotic = a_a.chaotic || a_b.chaotic;
		a_a.voidPhase = a_a.voidPhase || a_b.voidPhase;
		return a_a;
	}

	// Per-organ MaterialID overlay on top of ProfileOf. Heart iron beats
	// harder; gel lungs hide; plasma mantle hexes; gel glands mend.
	struct OrganFx
	{
		float pulseHz{ 1.0f };
		float stealth{ 1.0f };
		float regen{ 1.0f };
		float conductivity{ 1.0f };
		float extraHexChance{ 0.0f };
	};

	[[nodiscard]] constexpr OrganFx OrganMaterialFx(OrganId a_id, HullMaterial a_mat) noexcept
	{
		const auto p = ProfileOf(a_mat);
		OrganFx fx{};
		switch (a_id) {
		case OrganId::Heart:
			fx.pulseHz = 0.88f + p.thrust * 0.12f;
			break;
		case OrganId::Lungs:
			fx.stealth = p.stealth;
			break;
		case OrganId::Mantle:
			fx.extraHexChance = (a_mat == HullMaterial::PlasmaThread) ? 0.18f :
				(a_mat == HullMaterial::LiquidIron) ? 0.08f : 0.0f;
			break;
		case OrganId::Vascular:
			fx.conductivity = p.conductivity;
			break;
		case OrganId::Glands:
			fx.regen = p.regen;
			break;
		case OrganId::Mesh:
			fx.stealth = 0.85f + p.stealth * 0.15f;
			break;
		case OrganId::EggChamber:
			fx.extraHexChance = (a_mat == HullMaterial::PlasmaThread) ? 0.10f : 0.04f;
			fx.regen = p.regen * 0.50f;
			break;
		default:
			break;
		}
		return fx;
	}

	struct OrganState
	{
		HullMaterial material{ HullMaterial::ArcaneGel };
		Corruption   corruption{ Corruption::None };
		float        health{ 1.0f };  // 0..1
		float        load{ 0.0f };    // 0..1 vascular / heart charge
		float        cooldown{ 0.0f };
	};

	// Logical armor edges (Transcendence-readable). Not CK parts.
	enum class ArmorEdge : std::uint8_t
	{
		Front = 0,
		Rear,
		Port,
		Starboard,
		Ventral,
		Dorsal,
		Veil,  // Void Shark wrap — absorbs before edge plates; not a bearing
		Count
	};

	inline constexpr std::size_t kArmorPlateCount = static_cast<std::size_t>(ArmorEdge::Count);

	[[nodiscard]] constexpr std::string_view ArmorEdgeName(ArmorEdge a_edge) noexcept
	{
		switch (a_edge) {
		case ArmorEdge::Front:
			return "Front";
		case ArmorEdge::Rear:
			return "Rear";
		case ArmorEdge::Port:
			return "Port";
		case ArmorEdge::Starboard:
			return "Starboard";
		case ArmorEdge::Ventral:
			return "Ventral";
		case ArmorEdge::Dorsal:
			return "Dorsal";
		case ArmorEdge::Veil:
			return "Veil";
		default:
			return "Unknown";
		}
	}

	// Which logical plates are live for this hull family (not rank).
	struct ArmorLayoutDef
	{
		std::array<bool, kArmorPlateCount> live{};
		bool                               veilWrap{ false };
	};

	[[nodiscard]] inline ArmorLayoutDef DefaultArmorLayout() noexcept
	{
		ArmorLayoutDef layout{};
		layout.live[static_cast<std::size_t>(ArmorEdge::Front)] = true;
		layout.live[static_cast<std::size_t>(ArmorEdge::Rear)] = true;
		layout.live[static_cast<std::size_t>(ArmorEdge::Port)] = true;
		layout.live[static_cast<std::size_t>(ArmorEdge::Starboard)] = true;
		layout.live[static_cast<std::size_t>(ArmorEdge::Ventral)] = true;
		layout.live[static_cast<std::size_t>(ArmorEdge::Dorsal)] = true;
		return layout;
	}

	[[nodiscard]] inline std::optional<ArmorEdge> ParseArmorEdgeName(std::string_view a_name) noexcept
	{
		auto eq = [](std::string_view a, std::string_view b) {
			if (a.size() != b.size()) {
				return false;
			}
			for (std::size_t i = 0; i < a.size(); ++i) {
				const auto ca = static_cast<unsigned char>(a[i]);
				const auto cb = static_cast<unsigned char>(b[i]);
				if (std::tolower(ca) != std::tolower(cb)) {
					return false;
				}
			}
			return true;
		};
		if (eq(a_name, "front") || eq(a_name, "horn") || eq(a_name, "snout")) {
			return ArmorEdge::Front;
		}
		if (eq(a_name, "rear") || eq(a_name, "aft") || eq(a_name, "tail")) {
			return ArmorEdge::Rear;
		}
		if (eq(a_name, "port") || eq(a_name, "left")) {
			return ArmorEdge::Port;
		}
		if (eq(a_name, "starboard") || eq(a_name, "right")) {
			return ArmorEdge::Starboard;
		}
		if (eq(a_name, "ventral") || eq(a_name, "belly")) {
			return ArmorEdge::Ventral;
		}
		if (eq(a_name, "dorsal") || eq(a_name, "disc")) {
			return ArmorEdge::Dorsal;
		}
		if (eq(a_name, "veil") || eq(a_name, "wrap")) {
			return ArmorEdge::Veil;
		}
		return std::nullopt;
	}

	[[nodiscard]] inline int LiveArmorPlateCount(const ArmorLayoutDef& a_layout) noexcept
	{
		int count = 0;
		for (bool live : a_layout.live) {
			if (live) {
				++count;
			}
		}
		return count;
	}

	// Carapace plate. hp is 0..1 of hpMax. Rupture spills to hull; plates
	// do not break off.
	struct ArmorPlate
	{
		HullMaterial material{ HullMaterial::LiquidIron };
		Corruption   corruption{ Corruption::None };
		float        hp{ 1.0f };
		float        hpMax{ 1.0f };
		float        load{ 0.0f };
	};

	// Spell compiled as a ship-weapon archetype, not a personal one-shot.
	enum class WeaponClass : std::uint8_t
	{
		BoltEmitter = 0,
		ConcussiveLance,
		OrbLauncher,
		BarrageSpawner,
		RiftProjector,
		FieldProjector,
		TetherGun,
		ChaosEmitter,
		Count
	};

	enum class ShipTrigger : std::uint32_t
	{
		None = 0,
		OnHullImpact = 1u << 0,
		OnShieldBreak = 1u << 1,
		OnDroneHit = 1u << 2,
		OnRiftTransit = 1u << 3
	};

	enum class HexPattern : std::uint8_t
	{
		Focus = 0,
		Line,
		Spread,
		Ring
	};

	// Spell-compile result from the mantle + the other five organs.
	struct ShotCompile
	{
		float         damageMul{ 1.0f };
		float         radiusMul{ 1.0f };
		float         durationMul{ 1.0f };
		float         cooldownMul{ 1.0f };
		float         projectileVelMul{ 1.0f };
		float         instabilityGain{ 0.06f };
		std::uint32_t material{ 0 };
		std::uint32_t overlayMat{ 0 };
		std::uint32_t extraHexes{ 0 };
		bool          misfire{ false };
		bool          surge{ false };
		bool          parasitic{ false };
		bool          voidPhase{ false };
		bool          phaseWrap{ false };
		bool          plasmaTrail{ false };
		float         aetherCost{ 0.0f };
		WeaponClass   weaponClass{ WeaponClass::BoltEmitter };
		std::uint32_t hexIndex{ 12 };
		float         hexOffsetX{ 0.0f };
		float         hexOffsetY{ 0.0f };
		HexPattern    hexPattern{ HexPattern::Focus };
		std::uint32_t triggerMask{ 0 };
		std::uint32_t orbitNodes{ 0 };
		std::uint32_t tetherCount{ 0 };
		float         aetherMul{ 1.0f };
		bool          degenerate{ false };
		bool          lodge{ false };
		bool          pierceExit{ false };
		bool          cluster{ false };
		bool          radialDual{ false };
		bool          seeking{ false };
		bool          twinBolt{ false };
		float         lifeScale{ 1.0f };
	};

	struct OrganRuntimeConfig
	{
		bool enabled{ true };

		HullMaterial heart{ HullMaterial::LiquidIron };
		HullMaterial lungs{ HullMaterial::ArcaneGel };
		HullMaterial mantle{ HullMaterial::PlasmaThread };
		HullMaterial vascular{ HullMaterial::LiquidIron };
		HullMaterial glands{ HullMaterial::ArcaneGel };
		HullMaterial mesh{ HullMaterial::ArcaneGel };
		HullMaterial eggChamber{ HullMaterial::PlasmaThread };

		float pulseHz{ 1.15f };
		float instabilityDecay{ 0.08f };
		float castInstability{ 0.06f };
		float thrustInstability{ 0.03f };
		float damageInstability{ 0.20f };
		float regenPerPulse{ 0.035f };
		float organRegenPerPulse{ 0.04f };
		float instabilityRepairPerPulse{ 0.05f };
		float overloadHullDamage{ 0.08f };
		float vascularOverload{ 0.92f };
		float mutationAt{ 0.45f };
		float catastropheAt{ 1.00f };
		float meshLerp{ 2.4f };
		float defaultPressure{ 0.55f };
		float minThrust{ 0.25f };
		float maxThrust{ 2.10f };
		float parasiticLeech{ 0.08f };
		bool  havokThrust{ true };
		bool  bioMeshInput{ true };
		float thrustKick{ 28.0f };
		float boostPressure{ 0.92f };
		float cruisePressure{ 0.70f };
	};

	[[nodiscard]] constexpr HullMaterial DefaultMaterialOf(OrganId a_id, const OrganRuntimeConfig& a_cfg) noexcept
	{
		switch (a_id) {
		case OrganId::Heart:
			return a_cfg.heart;
		case OrganId::Lungs:
			return a_cfg.lungs;
		case OrganId::Mantle:
			return a_cfg.mantle;
		case OrganId::Vascular:
			return a_cfg.vascular;
		case OrganId::Glands:
			return a_cfg.glands;
		case OrganId::Mesh:
			return a_cfg.mesh;
		case OrganId::EggChamber:
			return a_cfg.eggChamber;
		default:
			return HullMaterial::ArcaneGel;
		}
	}

	[[nodiscard]] inline HullMaterial ParseHullMaterial(std::string_view a_name) noexcept
	{
		if (a_name.empty()) {
			return HullMaterial::ArcaneGel;
		}
		auto eq = [](std::string_view a, std::string_view b) {
			if (a.size() != b.size()) {
				return false;
			}
			for (std::size_t i = 0; i < a.size(); ++i) {
				const auto ca = static_cast<unsigned char>(a[i]);
				const auto cb = static_cast<unsigned char>(b[i]);
				if (std::tolower(ca) != std::tolower(cb)) {
					return false;
				}
			}
			return true;
		};
		if (eq(a_name, "liquidiron") || eq(a_name, "liquid_iron") || eq(a_name, "liquid iron") ||
			eq(a_name, "iron")) {
			return HullMaterial::LiquidIron;
		}
		if (eq(a_name, "gel") || eq(a_name, "arcane_gel") || eq(a_name, "arcane gel") ||
			eq(a_name, "base_arcane_gel")) {
			return HullMaterial::ArcaneGel;
		}
		if (eq(a_name, "cryo_slush") || eq(a_name, "slush") || eq(a_name, "cryo") ||
			eq(a_name, "cryo slush")) {
			return HullMaterial::CryoSlush;
		}
		if (eq(a_name, "rift_tar") || eq(a_name, "tar") || eq(a_name, "rift") ||
			eq(a_name, "rift tar")) {
			return HullMaterial::RiftTar;
		}
		if (eq(a_name, "plasma_thread") || eq(a_name, "plasma") || eq(a_name, "thread") ||
			eq(a_name, "plasma thread")) {
			return HullMaterial::PlasmaThread;
		}
		return HullMaterial::ArcaneGel;
	}

	[[nodiscard]] inline Corruption ParseCorruption(std::string_view a_name) noexcept
	{
		auto eq = [](std::string_view a, std::string_view b) {
			if (a.size() != b.size()) {
				return false;
			}
			for (std::size_t i = 0; i < a.size(); ++i) {
				const auto ca = static_cast<unsigned char>(a[i]);
				const auto cb = static_cast<unsigned char>(b[i]);
				if (std::tolower(ca) != std::tolower(cb)) {
					return false;
				}
			}
			return true;
		};
		if (eq(a_name, "fractured") || eq(a_name, "fracture")) {
			return Corruption::Fractured;
		}
		if (eq(a_name, "parasitic") || eq(a_name, "parasite")) {
			return Corruption::Parasitic;
		}
		if (eq(a_name, "chaotic") || eq(a_name, "chaos")) {
			return Corruption::Chaotic;
		}
		if (eq(a_name, "void") || eq(a_name, "void-touched") || eq(a_name, "voidtouched") ||
			eq(a_name, "void_touched")) {
			return Corruption::VoidTouched;
		}
		return Corruption::None;
	}
}
