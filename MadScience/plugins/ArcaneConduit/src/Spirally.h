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

namespace ARC::Spirally
{
	// Payload tag. Dual-cast / socket Arc_Behavior_Spirally so any ranged
	// shot rides a helix around its centerline:
	//   P(t) = C(t) + R(t)·[cos(ωt) u + sin(ωt) v]
	// C advances along a_dir (Seeking / gravity may bend the axis). Distinct
	// from Arc_Behavior_Spiral (Travel::Spin heading wobble) and from Spiral
	// Cold (ice delivery). Distinct from Orbit (caster ring) and Gravity
	// Matrix (field overlay). Mild life / size bump while armed (fLifeAdd /
	// fLifeScale). Filter tints the parent clip — no spiral_* bank, no HAZD.

	enum class Mode : std::uint8_t
	{
		Constant,
		Tighten,
		Unwind,
		Orbital,
		Guided
	};

	struct Helix
	{
		bool         live{ false };
		RE::NiPoint3 center{};
		RE::NiPoint3 axisU{};
		RE::NiPoint3 axisV{};
		float        phase{ 0.0f };
		float        age{ 0.0f };
		float        radius0{ 0.0f };
		float        pathAcc{ 0.0f };
		float        pulseWait{ 0.0f };
		std::vector<std::pair<RE::TESFormID, float>> grazed;
	};

	void Init();
	void Update(float a_seconds);

	[[nodiscard]] bool SpellHasSpirally(RE::SpellItem* a_spell);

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
	[[nodiscard]] Mode LiveMode();

	[[nodiscard]] float ExtraInstability();
	[[nodiscard]] float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells);

	// Extra form-life seconds while the tag is hanging. 0 when idle.
	[[nodiscard]] float ExtraLife();

	// Seed the local frame. Extra emitters pass a phase offset so a volley
	// is a bouquet, not a stack.
	void Begin(
		Helix&              a_state,
		const RE::NiPoint3& a_pos,
		const RE::NiPoint3& a_dir,
		float               a_phase = 0.0f);

	void OffsetPhase(Helix& a_state, float a_radians);

	// Copy frame; bump phase so splitter/fork children do not overlap.
	void Inherit(Helix& a_child, const Helix& a_parent, float a_phaseOffset = 0.0f);

	// Advance the helix (optional guided/orbital steer on the centerline).
	// Call after Seeking / Magma gravity have updated a_dir. Returns
	// metres travelled this tick (helix path, not centerline).
	float Tick(
		RE::Actor*    a_caster,
		RE::NiPoint3& a_pos,
		RE::NiPoint3& a_dir,
		float         a_speed,
		float         a_dt,
		Helix&        a_state,
		float*        a_arcane,
		float         a_mass,
		bool          a_wild);

	void Clear();
}
