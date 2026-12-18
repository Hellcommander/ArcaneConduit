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

namespace ARC::Forking
{
	// Payload tag, not a delivery. Dual-cast / socket Arc_Behavior_Forking
	// so a live shot splits into children of the *same* spell (mesh, material,
	// hit sounds). Parent budget is divided (HeadStrength cap × EnergyRetention),
	// not paid again like Hydra, and not Cluster Bomb's impact-only rupture.
	// Mid-flight timer / proximity are the signature; impact is optional.
	// Audio/visual are filters on the parent clip — no forking_* bank or HAZD.

	enum class Pattern : std::uint8_t
	{
		Cone,
		Radial,
		Fan,
		Seek
	};

	enum class Condition : std::uint8_t
	{
		Timer,
		Impact,
		Proximity,
		Threshold,
		Release
	};

	void Init();
	void Update(float a_seconds);

	[[nodiscard]] bool SpellHasForking(RE::SpellItem* a_spell);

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
	[[nodiscard]] bool Wants(Condition a_condition);

	void Announce(const RE::NiPoint3& a_pos, const RE::NiPoint3& a_dir);

	[[nodiscard]] std::uint32_t HeadCount();
	[[nodiscard]] float         HeadStrength();
	[[nodiscard]] float         EnergyRetention();
	[[nodiscard]] float         SplitDelay();
	[[nodiscard]] float         ProximityRange();
	[[nodiscard]] float         Spread();
	[[nodiscard]] std::uint32_t MaxGeneration();
	[[nodiscard]] std::size_t   MaxLiveHeads();
	[[nodiscard]] float         SeekRange();
	[[nodiscard]] Pattern       ConfigPattern();
	[[nodiscard]] Pattern       ResolvePattern(Condition a_condition);
	[[nodiscard]] Pattern       SpawnPattern();
	[[nodiscard]] bool          RiskMode();

	void FillHeadDirs(
		RE::Actor*                 a_caster,
		const RE::NiPoint3&        a_origin,
		const RE::NiPoint3&        a_parentDir,
		std::uint32_t              a_heads,
		Pattern                    a_pattern,
		std::vector<RE::NiPoint3>& a_out);

	[[nodiscard]] float FriendlyScale(RE::Actor* a_caster, RE::Actor* a_victim);

	[[nodiscard]] bool HostileNear(RE::Actor* a_caster, const RE::NiPoint3& a_pos);

	[[nodiscard]] bool PickMidair(
		float              a_elapsed,
		std::uint32_t      a_generation,
		RE::Actor*         a_caster,
		const RE::NiPoint3& a_pos,
		Condition&         a_out);

	struct NativeShare
	{
		std::vector<RE::NiPoint3> dirs;
		float                     even{ 1.0f };
		float                     strength{ 1.0f };
		float                     speedShare{ 1.0f };
	};

	// Tax, dirs, and energy shares for a native-delivery child volley.
	// Parent is consumed; hydra/cluster gens must stay 0 on children.
	[[nodiscard]] bool PrepareNativeSplit(
		RE::Actor*           a_caster,
		const RE::NiPoint3&  a_pos,
		const RE::NiPoint3&  a_dir,
		std::uint32_t        a_parentGeneration,
		Condition            a_condition,
		NativeShare&         a_out);

	[[nodiscard]] RE::SpellItem* LastSpell();
	[[nodiscard]] const std::vector<RE::TESFormID>& LastPayloads();

	// Divides parent budget into Flight children. True if heads spawned.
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
		bool                              a_piercing = false,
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

	void Clear();
}
