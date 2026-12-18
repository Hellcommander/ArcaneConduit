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

namespace ARC::FusionLook
{
	// Makes a dual-cast mutation visible.
	//
	// DualCast::Mutate grafts the stored loadout's delivery onto the live
	// loadout's element. Mechanically the element rides along as a payload
	// spell on whatever the delivery reaches; visually nothing changed, so a
	// fire-into-chain fusion looked like a plain chain. This module puts the
	// element's look on the mutated spell:
	//
	//   * the Conduit round of a fused bolt wears the element spell's bolt
	//     mesh (BoltLooks), while keeping the delivery's flight;
	//   * every body a fused payload lands on gets the element material's
	//     effect shader for a few seconds, plus an optional per-material
	//     explosion ([FusionLook] expl.<material>=EXPL EditorID).
	//
	// Settings live in ArcaneConduit.ini [FusionLook]; all optional:
	//   bEnabled=1, fWindowSeconds=6, fHitShaderSeconds=3, fHitInterval=0.4,
	//   shader.<material>=EFSH EditorID (overrides [ConduitVisuals] mat.*),
	//   expl.<material>=EXPL EditorID,
	//   sTestPair=<delivery SPEL>+<element SPEL> (logs the look at load).

	// Reads the settings. Call after data load.
	void Init();

	// Arms the look for a fused compile, before it is dispatched. Unfused
	// compiles disarm it.
	void Arm(const Grid::CompiledSpell& a_compiled, bool a_fused);

	// The element spell whose look a fused delivery wears, or nullptr when
	// a_delivery is not the armed fused delivery.
	[[nodiscard]] RE::SpellItem* DonorFor(const RE::SpellItem* a_delivery);

	// The fusion the player is about to fire (modifier held) rather than one
	// already armed: its delivery and the donor whose look it wears. False
	// when no fusion is pending or it has no donor. Used to load the round's
	// model before the cast is seen.
	bool Pending(RE::SpellItem*& a_delivery, RE::SpellItem*& a_donor);

	// A spell from the armed fusion was applied to a_target: show it.
	void OnApply(RE::Actor* a_caster, const RE::SpellItem* a_spell, RE::TESObjectREFR* a_target);

	void Reset();
}
