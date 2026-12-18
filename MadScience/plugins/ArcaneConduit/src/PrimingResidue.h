#pragma once

namespace RE
{
	class Actor;
	class SpellItem;
	class TESObjectREFR;
}

namespace ARC::Grid
{
	struct CompiledSpell;
}

namespace ARC::PrimingResidue
{
	// Dual-cast priming residue (user rule, 2026-12-15): when a spell is the
	// *secondary* of a fusion -- the stored loadout mixed into the live one --
	// the fused shot also leaves a weaker version of that secondary's priming
	// effect where it ends. The priming effect is the secondary form's own
	// hazard ([Spells] hazard column); the weaker version is a runtime copy of
	// that hazard with radius and lifetime x scale (SpellForms::HazardVariant).
	//
	//   first hit of the fused shot     residue at the target,  scale x fHitFactor
	//   no hit before the shot's life   residue where it was aimed, full scale
	//
	// Not when the secondary *is* the fused delivery (its full behaviour is
	// already running), and at most uMaxPerCaster within the residue's life.
	//
	// ArcaneConduit.ini [PrimingResidue] (all optional): bEnabled=1,
	// fScale=0.45, fHitFactor=0.75, fWindow=4 (s, shot life when the form has
	// none), uMaxPerCaster=3, fResidueLife=8 (s, for the cap).

	void Init();

	// Spells.cpp, right before a cast is dispatched.
	void Arm(const Grid::CompiledSpell& a_compiled, bool a_fused, RE::Actor* a_caster);

	// VmBridge::CastSpell: a spell landed on a_target.
	void OnApply(RE::Actor* a_caster, const RE::SpellItem* a_spell, RE::TESObjectREFR* a_target);
}
