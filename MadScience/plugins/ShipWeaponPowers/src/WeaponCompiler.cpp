#include "WeaponCompiler.h"

#include "SpellGrid.h"
#include "Targeting.h"

#include "Util/FormLookup.h"

#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <format>

namespace SWP::WeaponCompiler
{
	namespace
	{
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

		[[nodiscard]] float AetherMulOf(WeaponClass a_cls, const WeaponCompilerConfig& a_cfg)
		{
			switch (a_cls) {
			case WeaponClass::BoltEmitter:
				return a_cfg.boltAether;
			case WeaponClass::ConcussiveLance:
				return a_cfg.lanceAether;
			case WeaponClass::OrbLauncher:
				return a_cfg.orbAether;
			case WeaponClass::BarrageSpawner:
				return a_cfg.barrageAether;
			case WeaponClass::RiftProjector:
				return a_cfg.riftAether;
			case WeaponClass::FieldProjector:
				return a_cfg.fieldAether;
			case WeaponClass::TetherGun:
				return a_cfg.tetherAether;
			case WeaponClass::ChaosEmitter:
				return a_cfg.chaosAether;
			default:
				return 1.0f;
			}
		}

		[[nodiscard]] std::uint32_t MapTrigger(ARC::TriggerKind a_kind) noexcept
		{
			using ARC::TriggerKind;
			switch (a_kind) {
			case TriggerKind::kImpact:
				return static_cast<std::uint32_t>(ShipTrigger::OnHullImpact);
			case TriggerKind::kOnBroken:
				return static_cast<std::uint32_t>(ShipTrigger::OnShieldBreak);
			case TriggerKind::kOnKill:
				return static_cast<std::uint32_t>(ShipTrigger::OnDroneHit);
			case TriggerKind::kOnDistance:
			case TriggerKind::kOnCast:
				return static_cast<std::uint32_t>(ShipTrigger::OnRiftTransit);
			case TriggerKind::kPeriodic:
				return static_cast<std::uint32_t>(ShipTrigger::OnHullImpact) |
					static_cast<std::uint32_t>(ShipTrigger::OnDroneHit);
			default:
				return 0;
			}
		}

		[[nodiscard]] WeaponClass FromEditorID(std::string_view a_editorID, School a_school)
		{
			const auto id = Fold(a_editorID);
			if (Has(id, "chaos") || Has(id, "wild") || Has(id, "unmake") || Has(id, "devour")) {
				return WeaponClass::ChaosEmitter;
			}
			if (Has(id, "rift") || Has(id, "portal") || Has(id, "foldstep") || Has(id, "voidmaw")) {
				return WeaponClass::RiftProjector;
			}
			if (Has(id, "chain") || Has(id, "tether") || Has(id, "twining") || Has(id, "lash") ||
				Has(id, "anchor") || Has(id, "manacle") || Has(id, "flytrap")) {
				return WeaponClass::TetherGun;
			}
			if (Has(id, "orb") || Has(id, "seed") || Has(id, "mote") || Has(id, "pod")) {
				return WeaponClass::OrbLauncher;
			}
			if (Has(id, "lance") || Has(id, "beam") || Has(id, "pierce") || Has(id, "spike") ||
				Has(id, "edge") || Has(id, "linearc") || Has(id, "sustained")) {
				return WeaponClass::ConcussiveLance;
			}
			if (Has(id, "swarm") || Has(id, "cluster") || Has(id, "shrapnel") || Has(id, "barrage") ||
				Has(id, "burst") || Has(id, "fork") || Has(id, "needles")) {
				return WeaponClass::BarrageSpawner;
			}
			if (Has(id, "field") || Has(id, "well") || Has(id, "bloom") || Has(id, "matrix") ||
				Has(id, "cloud") || Has(id, "storm") || Has(id, "mend") || Has(id, "growth")) {
				return WeaponClass::FieldProjector;
			}
			if (Has(id, "bolt") || Has(id, "arc") || Has(id, "volt") || Has(id, "spark")) {
				return WeaponClass::BoltEmitter;
			}

			switch (a_school) {
			case School::Bindings:
				return WeaponClass::TetherGun;
			case School::Gravitics:
			case School::Vitalics:
			case School::Synthetics:
				return WeaponClass::FieldProjector;
			case School::Photonics:
			case School::Pyrolysis:
				return WeaponClass::ConcussiveLance;
			case School::Phasics:
			case School::Abyssal:
				return WeaponClass::RiftProjector;
			case School::Entropy:
				return WeaponClass::ChaosEmitter;
			case School::Kinetics:
			case School::Cryonics:
				return WeaponClass::BarrageSpawner;
			case School::Voltaics:
			default:
				return WeaponClass::BoltEmitter;
			}
		}

		[[nodiscard]] WeaponClass FromSpell(RE::SpellItem* a_spell, WeaponClass a_fallback)
		{
			if (!a_spell) {
				return a_fallback;
			}
			if (ARC::Targeting::IsChaosBallSpell(a_spell) ||
				a_spell->HasKeywordString(ARC::Targeting::kWildmagicKeyword) ||
				a_spell->HasKeywordString(ARC::Targeting::kDevouringChaosKeyword)) {
				return WeaponClass::ChaosEmitter;
			}
			if (ARC::Targeting::IsDimRiftSpell(a_spell) || ARC::Targeting::IsPortalSpell(a_spell) ||
				a_spell->HasKeywordString(ARC::Targeting::kRiftKeyword)) {
				return WeaponClass::RiftProjector;
			}
			if (ARC::Targeting::IsHostOfChainsSpell(a_spell) || ARC::Targeting::IsChainSpell(a_spell) ||
				a_spell->HasKeywordString(ARC::Targeting::kTwiningKeyword) ||
				a_spell->HasKeywordString(ARC::Targeting::kRestrainKeyword)) {
				return WeaponClass::TetherGun;
			}
			if (ARC::Targeting::IsLightningOrbSpell(a_spell) || ARC::Targeting::IsMagmaOrbSpell(a_spell) ||
				ARC::Targeting::IsElectricOrbSpell(a_spell) || ARC::Targeting::IsVineOrbSpell(a_spell) ||
				a_spell->HasKeywordString(ARC::Targeting::kSeedKeyword) ||
				a_spell->HasKeywordString(ARC::Targeting::kOrbitKeyword) ||
				a_spell->HasKeywordString(ARC::Targeting::kGyreKeyword)) {
				return WeaponClass::OrbLauncher;
			}
			if (ARC::Targeting::IsWaveSpell(a_spell) ||
				a_spell->HasKeywordString(ARC::Targeting::kBeamKeyword) ||
				a_spell->HasKeywordString(ARC::Targeting::kPierceKeyword) ||
				a_spell->HasKeywordString(ARC::Targeting::kPiercingKeyword)) {
				return WeaponClass::ConcussiveLance;
			}
			if (a_spell->HasKeywordString(ARC::Targeting::kClusterKeyword) ||
				a_spell->HasKeywordString(ARC::Targeting::kClusterBombKeyword) ||
				a_spell->HasKeywordString(ARC::Targeting::kHydraKeyword) ||
				a_spell->HasKeywordString(ARC::Targeting::kForkingKeyword) ||
				a_spell->HasKeywordString(ARC::Targeting::kScatterKeyword)) {
				return WeaponClass::BarrageSpawner;
			}
			if (ARC::Targeting::IsFieldSpell(a_spell) || ARC::Targeting::IsWellSpell(a_spell) ||
				ARC::Targeting::IsBloomSpell(a_spell) || ARC::Targeting::IsBurgeoningGrowthSpell(a_spell) ||
				a_spell->HasKeywordString(ARC::Targeting::kGravityMatrixKeyword)) {
				return WeaponClass::FieldProjector;
			}
			if (ARC::Targeting::IsVoltspikeSpell(a_spell) || ARC::Targeting::IsConductorStreamSpell(a_spell)) {
				return WeaponClass::BoltEmitter;
			}
			return a_fallback;
		}
	}

	std::string_view ClassName(WeaponClass a_cls) noexcept
	{
		switch (a_cls) {
		case WeaponClass::ConcussiveLance:
			return "Concussive Lance";
		case WeaponClass::OrbLauncher:
			return "Orb Launcher";
		case WeaponClass::BarrageSpawner:
			return "Barrage Spawner";
		case WeaponClass::RiftProjector:
			return "Rift Projector";
		case WeaponClass::FieldProjector:
			return "Field Projector";
		case WeaponClass::TetherGun:
			return "Tether Gun";
		case WeaponClass::ChaosEmitter:
			return "Chaos Emitter";
		default:
			return "Bolt Emitter";
		}
	}

	std::string_view PatternName(HexPattern a_pattern) noexcept
	{
		switch (a_pattern) {
		case HexPattern::Line:
			return "line";
		case HexPattern::Spread:
			return "spread";
		case HexPattern::Ring:
			return "ring";
		default:
			return "focus";
		}
	}

	std::uint32_t HashSpell(std::string_view a_editorID) noexcept
	{
		std::uint32_t hash = 2166136261u;
		for (unsigned char c : a_editorID) {
			hash ^= static_cast<std::uint32_t>(std::tolower(c));
			hash *= 16777619u;
		}
		return hash;
	}

	HexOffset ResolveHex(std::uint32_t a_index, const WeaponCompilerConfig& a_cfg)
	{
		HexOffset out{};
		out.index = std::min(a_index, 24u);
		const int col = static_cast<int>(out.index % 5u);
		const int row = static_cast<int>(out.index / 5u);
		const float cell = std::max(40.0f, a_cfg.hexCellMeters);
		out.x = static_cast<float>(col - 2) * cell;
		out.y = static_cast<float>(row - 2) * cell;
		const bool corner = (col == 0 || col == 4) && (row == 0 || row == 4);
		const bool cardinal = (col == 2) != (row == 2) && (col == 2 || row == 2);
		if (out.index == 12) {
			out.pattern = HexPattern::Focus;
		} else if (corner) {
			out.pattern = HexPattern::Spread;
		} else if (cardinal) {
			out.pattern = HexPattern::Line;
		} else {
			out.pattern = HexPattern::Ring;
		}
		return out;
	}

	WeaponClass Classify(
		std::string_view a_editorID,
		School           a_school,
		RE::SpellItem*   a_spell,
		const GridHints& a_grid,
		int              a_rank)
	{
		auto cls = FromSpell(a_spell, FromEditorID(a_editorID, a_school));
		if (a_grid.orbit && cls == WeaponClass::BoltEmitter) {
			cls = WeaponClass::OrbLauncher;
		}
		if (a_grid.twining && (cls == WeaponClass::BoltEmitter || cls == WeaponClass::BarrageSpawner)) {
			cls = WeaponClass::TetherGun;
		}
		if (a_grid.extraProjectiles >= 3 && cls == WeaponClass::BoltEmitter) {
			cls = WeaponClass::BarrageSpawner;
		}
		if (cls == WeaponClass::RiftProjector && a_rank < 3) {
			cls = WeaponClass::ConcussiveLance;
		}
		if (cls == WeaponClass::ChaosEmitter && a_rank < 4) {
			cls = WeaponClass::BarrageSpawner;
		}
		return cls;
	}

	GridHints ReadLiveGrid()
	{
		GridHints hints{};
		const auto compiled = ARC::Grid::Compile();
		if (compiled.valid) {
			hints.instability = compiled.instability;
			if (!compiled.branches.empty()) {
				hints.extraProjectiles = std::max(1u, compiled.branches[0].projectiles);
			}
		}

		const auto width = ARC::Grid::Width();
		const auto height = ARC::Grid::Height();
		if (width == 0 || height == 0) {
			return hints;
		}
		const auto& cfg = ARC::Config::Get();
		for (std::uint32_t y = 0; y < height; ++y) {
			for (std::uint32_t x = 0; x < width; ++x) {
				const auto cell = ARC::Grid::GetCell(static_cast<std::int32_t>(x), static_cast<std::int32_t>(y));
				if (cell.type == ARC::Grid::RuneType::kModifier &&
					cell.index >= 0 &&
					static_cast<std::size_t>(cell.index) < cfg.Modifiers().size()) {
					const auto& mod = cfg.Modifiers()[static_cast<std::size_t>(cell.index)];
					const auto name = Fold(mod.displayName);
					if (Has(name, "orbit") && !Has(name, "orbiting")) {
						hints.orbit = true;
					}
					if (Has(name, "twin") || Has(name, "twine") || Has(name, "chain")) {
						hints.twining = true;
					}
				} else if (cell.type == ARC::Grid::RuneType::kTrigger &&
					cell.index >= 0 &&
					static_cast<std::size_t>(cell.index) < cfg.Triggers().size()) {
					hints.triggerMask |= MapTrigger(cfg.Triggers()[static_cast<std::size_t>(cell.index)].kind);
				}
			}
		}
		return hints;
	}

	Blueprint Compile(const Input& a_in, const WeaponCompilerConfig& a_cfg)
	{
		Blueprint bp{};
		if (!a_cfg.enabled) {
			bp.label = "uncompiled";
			return bp;
		}

		RE::SpellItem* spell = nullptr;
		if (a_in.powerFormID != 0) {
			if (auto* form = SFCF::Forms::ByFormID(a_in.powerFormID)) {
				spell = form->As<RE::SpellItem>();
			}
		}
		if (!spell && !a_in.editorID.empty()) {
			spell = SFCF::Forms::ByEditorID<RE::SpellItem>(a_in.editorID);
		}

		if (spell &&
			ARC::Targeting::ShipCastOf(spell) == ARC::Targeting::ShipCastPolicy::kForbid) {
			bp.forbidden = true;
			bp.cls = WeaponClass::BoltEmitter;
			bp.label = std::format(
				"{} (handheld only)",
				a_in.editorID.empty() ? "spell" : std::string(a_in.editorID));
			return bp;
		}

		bp.cls = Classify(a_in.editorID, a_in.school, spell, a_in.grid, a_in.rank);
		bp.hex = ResolveHex(a_in.hexIndex, a_cfg);
		bp.triggerMask = a_in.grid.triggerMask;
		bp.aetherMul = AetherMulOf(bp.cls, a_cfg);
		bp.damageMul = a_cfg.damageScale;
		bp.radiusMul = a_cfg.rangeScale;
		bp.durationMul = a_cfg.durationScale;

		switch (bp.cls) {
		case WeaponClass::BoltEmitter:
			bp.damageMul *= 0.72f;
			bp.radiusMul *= 0.80f;
			bp.durationMul *= 0.55f;
			bp.cooldownMul = 0.55f;
			bp.velMul = 1.28f;
			bp.instabilityMul = 0.70f;
			break;
		case WeaponClass::ConcussiveLance:
			bp.damageMul *= 1.45f;
			bp.radiusMul *= 0.55f;
			bp.durationMul *= 1.35f;
			bp.cooldownMul = 1.35f;
			bp.velMul = 1.60f;
			bp.instabilityMul = 1.10f;
			break;
		case WeaponClass::OrbLauncher:
			bp.damageMul *= 0.90f;
			bp.radiusMul *= 1.35f;
			bp.durationMul *= 1.55f;
			bp.cooldownMul = 1.15f;
			bp.orbitNodes = a_in.grid.orbit ? 3u : 2u;
			bp.extraHexes = bp.orbitNodes;
			bp.instabilityMul = 1.05f;
			break;
		case WeaponClass::BarrageSpawner:
			bp.damageMul *= 0.75f;
			bp.radiusMul *= 1.22f;
			bp.durationMul *= 0.70f;
			bp.cooldownMul = 0.70f;
			bp.extraHexes = std::max(1u, a_in.grid.extraProjectiles);
			bp.instabilityMul = 0.90f;
			break;
		case WeaponClass::RiftProjector:
			bp.damageMul *= 0.85f;
			bp.radiusMul *= 1.50f;
			bp.durationMul *= 1.80f;
			bp.cooldownMul = 1.45f;
			bp.instabilityMul = 1.85f;
			bp.voidPhase = true;
			bp.extraHexes = 1;
			break;
		case WeaponClass::FieldProjector:
			bp.damageMul *= 0.60f;
			bp.radiusMul *= 1.80f;
			bp.durationMul *= 2.00f;
			bp.cooldownMul = 1.25f;
			bp.instabilityMul = 1.15f;
			bp.extraHexes = 1;
			break;
		case WeaponClass::TetherGun:
			bp.damageMul *= 0.80f;
			bp.radiusMul *= 1.10f;
			bp.durationMul *= 1.60f;
			bp.cooldownMul = 1.10f;
			bp.tetherCount = std::max(1u, a_in.grid.extraProjectiles);
			bp.extraHexes = bp.tetherCount > 1 ? bp.tetherCount - 1 : 0;
			bp.instabilityMul = 1.05f;
			break;
		case WeaponClass::ChaosEmitter:
			bp.damageMul *= 1.10f;
			bp.radiusMul *= 1.15f;
			bp.durationMul *= 0.90f;
			bp.cooldownMul = 0.90f;
			bp.instabilityMul = 1.55f;
			bp.surge = true;
			bp.extraHexes = 1;
			break;
		default:
			break;
		}

		if (bp.triggerMask & static_cast<std::uint32_t>(ShipTrigger::OnHullImpact)) {
			bp.extraHexes += 1;
		}
		if (bp.triggerMask & static_cast<std::uint32_t>(ShipTrigger::OnShieldBreak)) {
			bp.radiusMul *= 1.20f;
		}
		if (bp.triggerMask & static_cast<std::uint32_t>(ShipTrigger::OnDroneHit)) {
			bp.extraHexes += 1;
			bp.damageMul *= 0.92f;
		}
		if (bp.triggerMask & static_cast<std::uint32_t>(ShipTrigger::OnRiftTransit)) {
			bp.voidPhase = true;
			bp.instabilityMul *= 1.15f;
		}

		switch (bp.hex.pattern) {
		case HexPattern::Focus:
			bp.damageMul *= 1.12f;
			bp.radiusMul *= 0.85f;
			break;
		case HexPattern::Line:
			bp.extraHexes += 1;
			bp.radiusMul *= 1.05f;
			break;
		case HexPattern::Spread:
			bp.extraHexes += 2;
			bp.radiusMul *= 1.25f;
			bp.damageMul *= 0.88f;
			break;
		case HexPattern::Ring:
			if (bp.cls == WeaponClass::OrbLauncher) {
				bp.orbitNodes = std::max(bp.orbitNodes, 3u);
				bp.extraHexes = std::max(bp.extraHexes, bp.orbitNodes);
			} else {
				bp.extraHexes += 1;
			}
			break;
		}

		if (a_in.grid.orbit) {
			bp.orbitNodes = std::max(bp.orbitNodes, 3u);
			if (bp.cls == WeaponClass::OrbLauncher) {
				bp.extraHexes = std::max(bp.extraHexes, bp.orbitNodes);
			}
		}
		if (a_in.grid.twining) {
			bp.tetherCount = std::max(bp.tetherCount, 2u);
		}

		const auto hash = HashSpell(a_in.editorID);
		if (hash != 0 && hash == a_in.lastSpellHash && a_in.sameStreak > 0) {
			const float streak = std::min(8.0f, static_cast<float>(a_in.sameStreak));
			bp.damageMul /= (1.0f + streak * a_cfg.diminishPerRepeat);
			bp.instabilityMul *= (1.0f + streak * a_cfg.diminishPerRepeat * 0.65f);
			bp.aetherMul *= (1.0f + streak * 0.06f);
		}

		const float cap = static_cast<float>(a_cfg.baseActiveCap + std::max(1, a_in.rank));
		if (a_in.activeCompiles > cap) {
			bp.cooldownMul *= 1.35f;
			bp.instabilityMul *= 1.20f;
			bp.aetherMul *= 1.15f;
		}

		bp.instabilityMul *= 1.0f + a_in.grid.instability * 0.35f;
		bp.label = std::format(
			"{} [{} {}] hex={} trig={:#x}",
			ClassName(bp.cls),
			PatternName(bp.hex.pattern),
			a_in.editorID.empty() ? "—" : std::string(a_in.editorID),
			bp.hex.index,
			bp.triggerMask);
		return bp;
	}

	void Apply(ShotCompile& a_shot, const Blueprint& a_bp)
	{
		if (a_bp.forbidden) {
			a_shot.misfire = true;
			a_shot.weaponClass = a_bp.cls;
			return;
		}
		a_shot.weaponClass = a_bp.cls;
		a_shot.hexIndex = a_bp.hex.index;
		a_shot.hexOffsetX = a_bp.hex.x;
		a_shot.hexOffsetY = a_bp.hex.y;
		a_shot.hexPattern = a_bp.hex.pattern;
		a_shot.triggerMask = a_bp.triggerMask;
		a_shot.orbitNodes = a_bp.orbitNodes;
		a_shot.tetherCount = a_bp.tetherCount;
		a_shot.aetherMul = a_bp.aetherMul;
		a_shot.damageMul *= a_bp.damageMul;
		a_shot.radiusMul *= a_bp.radiusMul;
		a_shot.durationMul *= a_bp.durationMul;
		a_shot.cooldownMul *= a_bp.cooldownMul;
		a_shot.projectileVelMul *= a_bp.velMul;
		a_shot.instabilityGain *= a_bp.instabilityMul;
		a_shot.extraHexes += a_bp.extraHexes;
		if (a_bp.voidPhase) {
			a_shot.voidPhase = true;
		}
		if (a_bp.surge) {
			a_shot.surge = true;
		}
	}
}
