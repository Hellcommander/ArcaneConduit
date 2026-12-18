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

namespace ARC::ClusterBomb
{
	// Payload tag, not a delivery. The base spell is still the base spell;
	// this keyword only changes how that shot spends itself. Dual-cast /
	// socket Arc_Behavior_ClusterBomb ruptures the parent into N copies
	// that *divide* one paid budget (PE / AR / durability). Children keep
	// the parent's mesh, material, and hit/break audio. Not Hydra (pays
	// again). Not Arc_Behavior_Cluster (simple Flight fracture shape).
	// uMaxGeneration stops explode→split→explode loops.

	enum class Pattern : std::uint8_t
	{
		ForwardCone,
		Radial,
		UpwardBloom,
		Seek
	};

	enum class Condition : std::uint8_t
	{
		Impact,
		Break,
		Detonate,
		Overpressure,
		Kill
	};

	void Init();
	void Update(float a_seconds);

	[[nodiscard]] bool SpellHasClusterBomb(RE::SpellItem* a_spell);

	struct CastScope
	{
		explicit CastScope(const std::vector<RE::SpellItem*>& a_spells);
		~CastScope();

		CastScope(const CastScope&) = delete;
		CastScope& operator=(const CastScope&) = delete;

	private:
		bool _tag{ false };
	};

	[[nodiscard]] bool Active();
	[[nodiscard]] bool Armed();

	[[nodiscard]] float ExtraInstability();
	[[nodiscard]] float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells);

	[[nodiscard]] bool CanSplit(std::uint32_t a_generation);

	void Announce(const RE::NiPoint3& a_pos);

	[[nodiscard]] std::uint32_t SubCount();
	[[nodiscard]] float         SubStrength();
	[[nodiscard]] float         ScatterImpulse();
	[[nodiscard]] float         Spread();
	[[nodiscard]] std::uint32_t MaxGeneration();
	[[nodiscard]] std::size_t   MaxLiveSubs();
	[[nodiscard]] float         SeekRange();
	[[nodiscard]] Pattern       ConfigPattern();
	[[nodiscard]] Pattern       ResolvePattern(Condition a_condition);
	[[nodiscard]] Pattern       SpawnPattern();

	void FillSubDirs(
		RE::Actor*                 a_caster,
		const RE::NiPoint3&        a_origin,
		const RE::NiPoint3&        a_parentDir,
		std::uint32_t              a_subs,
		Pattern                    a_pattern,
		std::vector<RE::NiPoint3>& a_out);

	[[nodiscard]] float FriendlyScale(RE::Actor* a_caster, RE::Actor* a_victim);

	[[nodiscard]] RE::SpellItem* LastSpell();
	[[nodiscard]] const std::vector<RE::TESFormID>& LastPayloads();

	// Divides parent budget into Flight subs. True if munitions spawned.
	[[nodiscard]] bool SplitFlight(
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

	// Armed Kill credit — Seek pattern divide.
	void NotifyKill(RE::Actor* a_caster, RE::Actor* a_victim);

	void Clear();
}
