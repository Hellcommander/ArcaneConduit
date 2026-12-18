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

namespace ARC::Splitter
{
	// Payload tag, not a delivery. Dual-cast / socket Arc_Behavior_Splitter
	// so a live shot *cleaves* at distance into equal children of the same
	// spell (mesh, material, hit sounds). Mitosis, not a volley: default
	// two halves on a mirrored plane, or four on an orthogonal lattice.
	// Parent is consumed; E_child = 1/N (EnergyShare is only a tax cap).
	// Not Forking (timer/proximity cone, HeadStrength × EnergyRetention,
	// speed 1/√N). Not Cluster Bomb (impact scatter, parent can remain).
	// Not Twining (pair from launch). Not Hydra (pays extra heads).
	// Cone / fan / radial remap to mirrored / orthogonal. Extra emitters
	// do not mint a third child. Audio/visual are filters — no splitter_* bank.

	enum class Pattern : std::uint8_t
	{
		Cone,
		Fan,
		Radial,
		Mirrored,
		Orthogonal,
		Seek
	};

	enum class Condition : std::uint8_t
	{
		Timer,
		Impact,
		Distance,
		Proximity,
		Release
	};

	void Init();
	void Update(float a_seconds);

	[[nodiscard]] bool SpellHasSplitter(RE::SpellItem* a_spell);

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

	[[nodiscard]] std::uint32_t SplitCount();
	[[nodiscard]] float         EnergyShare();
	[[nodiscard]] float         VelocityRetention();
	[[nodiscard]] float         SplitDelay();
	[[nodiscard]] float         SplitDistance();
	[[nodiscard]] float         ProximityRange();
	[[nodiscard]] float         Spread();
	[[nodiscard]] std::uint32_t MaxGeneration();
	[[nodiscard]] std::size_t   MaxLiveChildren();
	[[nodiscard]] float         SeekRange();
	[[nodiscard]] Pattern       ConfigPattern();
	[[nodiscard]] Pattern       ResolvePattern(Condition a_condition);
	[[nodiscard]] Pattern       SpawnPattern();
	[[nodiscard]] bool          RiskMode();
	[[nodiscard]] bool          ChildPierce();
	[[nodiscard]] bool          ChildSeek();
	[[nodiscard]] bool          SplitBurst();

	void FillChildDirs(
		RE::Actor*                 a_caster,
		const RE::NiPoint3&        a_origin,
		const RE::NiPoint3&        a_parentDir,
		std::uint32_t              a_count,
		Pattern                    a_pattern,
		std::vector<RE::NiPoint3>& a_out);

	[[nodiscard]] float FriendlyScale(RE::Actor* a_caster, RE::Actor* a_victim);

	[[nodiscard]] bool HostileNear(RE::Actor* a_caster, const RE::NiPoint3& a_pos);

	[[nodiscard]] bool PickMidair(
		float               a_elapsed,
		std::uint32_t       a_generation,
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		float               a_traveled,
		Condition&          a_out);

	struct NativeShare
	{
		std::vector<RE::NiPoint3> dirs;
		float                     even{ 1.0f };
		float                     strength{ 1.0f };
		float                     speedShare{ 1.0f };
	};

	// Tax, dirs, and equal energy shares for a native-delivery child volley.
	// Parent is consumed; hydra/cluster/forking gens stay 0 on children.
	[[nodiscard]] bool PrepareNativeSplit(
		RE::Actor*           a_caster,
		const RE::NiPoint3&  a_pos,
		const RE::NiPoint3&  a_dir,
		std::uint32_t        a_parentGeneration,
		Condition            a_condition,
		NativeShare&         a_out);

	[[nodiscard]] RE::SpellItem* LastSpell();
	[[nodiscard]] const std::vector<RE::TESFormID>& LastPayloads();

	[[nodiscard]] bool SplitFlight(
		RE::Actor*                        a_caster,
		RE::SpellItem*                    a_spell,
		const std::vector<RE::TESFormID>& a_payloads,
		const RE::NiPoint3&               a_pos,
		const RE::NiPoint3&               a_dir,
		float                             a_arcane,
		float                             a_potential,
		float                             a_durability,
		std::uint32_t                     a_material,
		float                             a_mass,
		float                             a_speed,
		float                             a_radius,
		float                             a_remaining,
		std::uint32_t                     a_parentGeneration,
		Condition                         a_condition,
		bool                              a_piercing = false,
		bool                              a_seeking = false);

	void Attach(RE::TESFormID a_id, std::uint32_t a_generation, const RE::NiPoint3& a_origin);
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
