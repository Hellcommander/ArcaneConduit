#pragma once

#include "RE/N/NiPoint.h"
#include "RE/T/TESForm.h"

#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::Hydra
{
	// Payload tag, not a delivery. Dual-cast / socket Arc_Behavior_Hydra
	// grows extra *heads of the same delivery* — same mesh, material, and
	// hit/break audio as the shot it modified. Heads are mini-turrets: they
	// fire the parent spell. Arc_Hazd_Hydra is the turret shell (new
	// geometry), not a reskin of the bolt. Visual/audio filters still ride
	// the parent MaterialID. Not Cluster. uMaxGeneration stops loops.

	enum class Pattern : std::uint8_t
	{
		Fork,
		Radial,
		Chain,
		Cascade
	};

	enum class Condition : std::uint8_t
	{
		Impact,
		Break,
		Kill,
		Overcharge,
		Threshold
	};

	void Init();
	void Update(float a_seconds);

	[[nodiscard]] bool SpellHasHydra(RE::SpellItem* a_spell);

	struct CastScope
	{
		explicit CastScope(const std::vector<RE::SpellItem*>& a_spells);
		~CastScope();

		CastScope(const CastScope&) = delete;
		CastScope& operator=(const CastScope&) = delete;

	private:
		bool _hydra{ false };
	};

	[[nodiscard]] bool Active();
	// True after a hydra weave until Clear / a later non-hydra CastScope.
	// OnKill / Overcharge / Threshold fire after CastScope has ended.
	[[nodiscard]] bool Armed();

	[[nodiscard]] float ExtraInstability();
	[[nodiscard]] float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells);

	[[nodiscard]] bool CanGrow(std::uint32_t a_generation);

	[[nodiscard]] bool PayGrow(
		RE::Actor*    a_caster,
		float         a_parentArcane,
		std::uint32_t a_heads,
		std::uint32_t a_generation = 1);
	[[nodiscard]] bool PayFlightGrow(
		RE::Actor* a_caster, float a_parentArcane, std::uint32_t a_heads,
		std::uint32_t a_generation, float a_headMass);

	// Debris + Radial EmitAt trails, then hydra_split + HAZD.
	void Announce(const RE::NiPoint3& a_pos);

	// Per-head spawn: parent-material overlay + short EmitAt trail + debris.
	// Not a hydra_* mesh. The HAZD at Announce is the turret shell.
	void Crackle(
		const RE::NiPoint3& a_pos,
		const RE::NiPoint3& a_dir,
		std::uint32_t       a_material);

	[[nodiscard]] std::uint32_t HeadCount();
	[[nodiscard]] float         HeadStrength();
	[[nodiscard]] float         Spread();
	[[nodiscard]] std::uint32_t MaxGeneration();
	[[nodiscard]] std::size_t   MaxLiveHeads();
	[[nodiscard]] float         SeekRange();
	[[nodiscard]] Pattern       ConfigPattern();
	[[nodiscard]] Pattern       ResolvePattern(Condition a_condition);
	// Pattern Flight::ForkHeads should use for the current spawn.
	[[nodiscard]] Pattern       SpawnPattern();

	void FillHeadDirs(
		RE::Actor*                a_caster,
		const RE::NiPoint3&       a_origin,
		const RE::NiPoint3&       a_parentDir,
		std::uint32_t             a_heads,
		Pattern                   a_pattern,
		std::vector<RE::NiPoint3>& a_out);

	// Per-head mutation. Deterministic in (material, index, generation).
	// ElementalDrift walks the spell-fluid ring (gel/volatile/slush/mist/
	// plasma/ember/acid/ice) or a MixOf product. Velocity / durability /
	// radius jitter, optional Latch (this head homes), InstabilitySpike.
	struct HeadMods
	{
		std::uint32_t material{ 0 };
		float         speedMul{ 1.0f };
		float         radiusMul{ 1.0f };
		float         durabilityMul{ 1.0f };
		float         instability{ 0.0f };
		bool          seek{ false };
	};

	[[nodiscard]] HeadMods MutateHead(
		std::uint32_t a_parentMaterial,
		std::uint32_t a_headIndex,
		std::uint32_t a_generation);

	[[nodiscard]] float FriendlyScale(RE::Actor* a_caster, RE::Actor* a_victim);

	[[nodiscard]] RE::SpellItem* LastSpell();
	[[nodiscard]] const std::vector<RE::TESFormID>& LastPayloads();

	// Flight / gun projectile / construct Dump: pays, maybe delays
	// (Cascade), then ForkHeads. True if heads were queued or spawned.
	[[nodiscard]] bool GrowFlight(
		RE::Actor*                        a_caster,
		RE::SpellItem*                    a_spell,
		const std::vector<RE::TESFormID>& a_payloads,
		const RE::NiPoint3&               a_pos,
		const RE::NiPoint3&               a_dir,
		float                             a_arcane,
		float                             a_potential,
		float                             a_durability,
		std::uint32_t                    a_material,
		float                             a_mass,
		float                             a_speed,
		float                             a_radius,
		float                             a_remaining,
		std::uint32_t                    a_parentGeneration,
		Condition                         a_condition,
		bool                              a_seeking = false);

	// Live gun projectile FormIDs (no Round). Generation 1 on Claim.
	void Attach(RE::TESFormID a_id, std::uint32_t a_generation);
	[[nodiscard]] bool Has(RE::TESFormID a_id);
	void OnProjectileImpact(
		RE::TESFormID       a_id,
		RE::Actor*          a_caster,
		RE::SpellItem*      a_spell,
		const RE::NiPoint3& a_pos,
		const RE::NiPoint3& a_dir);

	[[nodiscard]] bool OnBreak(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		float               a_arcane,
		float               a_potential);

	void NotifyKill(RE::Actor* a_caster, RE::Actor* a_victim);

	void Clear();
}
