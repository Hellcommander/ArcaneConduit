#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::AnchorSwing
{
	// Arcane Anchor Swing: a spectral anchor on a short arcane chain, held and
	// swung like a melee weapon. Not the Flail (a graviton ball wound up with
	// iron sights) and not Anchorchain (a tether round).
	//
	// Trigger pulls drive it. The first pull manifests the anchor at the hand;
	// every later pull while it is held is a swing:
	//   - level or raised aim: a horizontal arc in front of the caster;
	//   - aim pitched down past fSlamPitch: an overhead slam onto the ground
	//     in front, with a radial shock;
	//   - the charge-weapon hold (ChargeMode::CastPower) makes the swing
	//     heavier (mass x power).
	// Damage is the anchor's kinetic energy, 1/2 m v^2 x fEnergyToDamage
	// (clamped by fMaxDamage), plus the carrier spell and any fused payloads
	// on each body hit, once per body per swing. Knockback scales with the
	// same energy.
	//
	// Dual-cast / extra projectiles: two smaller anchors (half mass each)
	// swing mirrored arcs. Each swing adds Overcharge heat from its energy;
	// the anchor fades after fIdleSeconds without a swing or on a loadout swap.
	// Meshless for now, like Flail: debris of its material along the arc.
	//
	// Registered as a built-in form rune ("Arcane Anchor Swing", carrier
	// Arc_Spell_ImpactRam), appended after the INI/DB forms by Config.
	//
	// ArcaneConduit.ini [AnchorSwing] (all optional): fMass=8, fChain=1.8,
	// fArc=200 (deg), fSwingSeconds=0.35, fSlamPitch=25 (deg), fHitRadius=0.8,
	// fEnergyToDamage=0.03, fMaxDamage=150, fShove=6, fSlamRadius=2.5,
	// fIdleSeconds=20, fHeatPerKJ=1.5, sMaterial=iron.

	inline constexpr const char* kFormName = "Arcane Anchor Swing";
	inline constexpr const char* kCarrier = "Arc_Spell_ImpactRam";

	// Starts its own frame tick (MainThread). Call after data load.
	void Init();

	// A branch carrying the anchor fired: manifest it, or swing the one held.
	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();
	[[nodiscard]] float       ConsumeTravel();

	void Collapse();
	void Clear();
}
