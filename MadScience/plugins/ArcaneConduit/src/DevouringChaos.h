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

namespace ARC::DevouringChaos
{
	// Payload tag, not a delivery. Dual-cast / socket Arc_Behavior_DevouringChaos.
	// When a trigger condition fires, the live shot becomes a consumption field
	// that pulls hostiles, eats other plugin rounds, converts them into
	// ChaosCharge, mutates through Hungry → Voracious → Monstrous, then
	// collapses. Distinct from Wildmagic (Dump mutation), DimRift (aperture),
	// Field Well (pull without eat), Cluster Bomb (divide on rupture).
	// Allies are never pulled or consumed. Audio/visual are filters plus the
	// existing rift_* events — no devouring_* bank, no unique HAZD.

	enum class Condition : std::uint8_t
	{
		Impact,
		Break,
		Overcharge,
		Kill,
		Absorb
	};

	enum class Stage : std::uint8_t
	{
		Hungry,
		Voracious,
		Monstrous,
		Collapse
	};

	void Init();
	void Update(float a_seconds);

	[[nodiscard]] bool SpellHasDevouringChaos(RE::SpellItem* a_spell);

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
	[[nodiscard]] bool RiskMode();
	[[nodiscard]] bool Wants(Condition a_condition);

	[[nodiscard]] float ExtraInstability();
	[[nodiscard]] float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells);

	[[nodiscard]] float FriendlyScale(RE::Actor* a_caster, RE::Actor* a_victim);

	void Announce(const RE::NiPoint3& a_pos);

	[[nodiscard]] bool OpenField(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		float               a_arcane,
		float               a_potential,
		Condition           a_condition,
		std::uint32_t       a_material = 0,
		bool                a_node = false);

	void Attach(RE::TESFormID a_id);
	[[nodiscard]] bool Has(RE::TESFormID a_id);
	void OnProjectileImpact(
		RE::TESFormID       a_id,
		RE::Actor*          a_caster,
		RE::SpellItem*      a_spell,
		const RE::NiPoint3& a_pos);

	[[nodiscard]] bool OnBreak(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		float               a_arcane,
		float               a_potential);

	void NotifyKill(RE::Actor* a_caster, RE::Actor* a_victim);

	void Clear();
}
