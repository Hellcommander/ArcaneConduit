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

namespace ARC::GravityMatrix
{
	// Payload tag, not a delivery. Dual-cast / socket Arc_Behavior_GravityMatrix.
	// Overlays a programmable gravity field on a spell instance: attract, repel,
	// nullify, spin, or shear. Distinct from ARC::Gravity (cell-wide scale,
	// Arc_Behavior_CellG) and from Field Well (pull toward the nearest body).
	// Allies are never yanked unless Risk Mode is on. Audio/visual are filters
	// plus existing field_* / rift_* events — no gravity_* bank, no unique HAZD.

	enum class Condition : std::uint8_t
	{
		Impact,
		Break,
		Overcharge,
		Kill
	};

	enum class Mode : std::uint8_t
	{
		Attract,
		Repel,
		Nullify,
		Spin,
		Shear
	};

	enum class Pattern : std::uint8_t
	{
		Pulse,
		Sustained,
		Ring,
		Decay
	};

	void Init();
	void Update(float a_seconds);

	[[nodiscard]] bool SpellHasGravityMatrix(RE::SpellItem* a_spell);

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
	// Last CastScope volley id. Stays until the next tagged Fire. Pass the
	// charge's gravityVolley into Follow / OpenField — do not re-read this
	// after a later shot, or the first field would skip the second volley.
	[[nodiscard]] std::uint32_t Volley();
	[[nodiscard]] bool RiskMode();
	[[nodiscard]] bool Wants(Condition a_condition);
	[[nodiscard]] Mode LiveMode();
	[[nodiscard]] Pattern LivePattern();

	[[nodiscard]] float ExtraInstability();
	[[nodiscard]] float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells);

	[[nodiscard]] std::size_t Count();
	[[nodiscard]] bool Encloses(const RE::NiPoint3& a_pos);
	[[nodiscard]] bool Nullifying(const RE::NiPoint3& a_pos);
	[[nodiscard]] bool NearestCore(
		const RE::NiPoint3& a_pos,
		RE::NiPoint3&       a_out,
		float&              a_radius);

	void Announce(const RE::NiPoint3& a_pos);

	[[nodiscard]] bool OpenField(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		float               a_arcane,
		float               a_potential,
		Condition           a_condition,
		std::uint32_t       a_material = 0,
		bool                a_follow = false,
		std::uint32_t       a_volley = 0);

	// Rider: move (or spawn) a follow-tagged field with the live shot.
	void Follow(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		float               a_arcane,
		float               a_potential,
		std::uint32_t       a_material,
		std::uint32_t       a_volley = 0);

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
		float               a_potential,
		std::uint32_t       a_volley = 0);

	void NotifyKill(RE::Actor* a_caster, RE::Actor* a_victim);

	void Clear();
}
