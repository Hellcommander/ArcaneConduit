#pragma once

#include "RE/N/NiPoint.h"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::MiniTwister
{
	// Micro-vortex spell trigger. Socket on OnImpact / OnBreak / OnTimer /
	// OnCast / OnDistance; a root tap no-ops. Dual-cast hangs on any live
	// delivery (IsTriggerSpell / HangsAsPayload). Not Spiral Cold, not Gravity
	// Matrix, not a Flight shape. Not an OnKill package — the column opens
	// wherever the hanging branch fires.
	//
	// Localized 3-layer wind (not global weather): tangent spin (1/r, stronger
	// at the core), axial lift, inward pull, plus a small turbulence kick.
	// Motion::Push every tick; shear damage stays on fHitCooldown.
	// The column is meshless — no AntiGrav swirl HAZD. Art is faint air
	// wisps + VisualFx warp. HorizontalSpin uses caster facing as the axis.
	// Hung Charged Runes overcharge inside the radius; Wildmagic spikes turb.
	// Spirally helix drops trail micros (uTrailMax, not uMaxLive). Trail
	// columns cannot nest further trails.

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr,
		std::string_view                   a_hint = {},
		const RE::NiPoint3*                a_origin = nullptr);

	// In-flight helix drops. a_stepped is metres travelled this tick. a_acc is
	// per-round travel leftover. Does nothing unless a Mini Twister SPEL is
	// in a_payloads. Oldest trail evicts first; mains are never touched.
	void TrailAlong(
		RE::Actor*                          a_caster,
		const std::vector<RE::TESFormID>&   a_payloads,
		const RE::NiPoint3&                 a_pos,
		float                               a_stepped,
		float&                              a_acc,
		float                               a_potential);

	[[nodiscard]] bool LastImpact(RE::NiPoint3& a_out);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	[[nodiscard]] float TotalPotential();
	float               DrainPotential(float a_fraction);

	void Collapse();
	void Clear();
}
