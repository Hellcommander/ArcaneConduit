#pragma once

#include <string>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
	class TESObjectREFR;
}

namespace ARC::TriggerPower
{
	// What a trigger branch actually delivers.
	//
	// Triggers already spend a share of the live potential reservoir when their
	// condition fires (TriggerDef::consumePercent, Construct::ConsumePotential),
	// with a set-damage fallback for roots that store no potential
	// (P% of the root's magnitude). That share was only remembered for the
	// physics modules; the TES payload the branch applied kept its full
	// authored magnitude. This module closes the gap:
	//
	//   damage share = taken energy x [Construct] potential-to-damage
	//   scale        = damage share / the payload's own total magnitude
	//
	// and every catalog spell the branch applies while its scope is open (or
	// within fWindowSeconds after, for modules that apply on later frames) is
	// cast as a SpellForms runtime copy at that scale. Nothing new is authored:
	// a scaled copy is a pooled DynamicForms SPEL keyed "<rune>#x<percent>".
	//
	// School-aware effect: ArcaneConduit.ini [TriggerSchoolFx] maps
	//   <trigger display name, lower case>.<school, lower case> = EXPL EditorID
	//   *.<school> = EXPL EditorID          (any trigger)
	// and the explosion is placed on each body the scaled payload lands on, so
	// "tension + Pyrolysis" can read as a plasma burst and "tension + Cryonics"
	// as a freeze pulse with one table row each.
	//
	// [TriggerPower] bEnabled=1, fWindowSeconds=3, fMinScale=0.05, fMaxScale=3,
	// bEcho=1 (a trigger wired to nothing re-casts its parent's primary at its
	// share instead of doing nothing; read by the grid compiler).

	void Init();

	[[nodiscard]] bool EchoEnabled();

	// Opens a power scope for one trigger branch while it fires. a_taken is
	// the energy the trigger consumed; a_spells the branch's spells; a_trigger
	// and a_school pick the [TriggerSchoolFx] row.
	class Scope
	{
	public:
		Scope(float a_taken, const std::vector<RE::SpellItem*>& a_spells, const std::string& a_trigger,
			const std::string& a_school);
		~Scope();
		Scope(const Scope&) = delete;
		Scope& operator=(const Scope&) = delete;

		[[nodiscard]] float Scale() const noexcept { return _scale; }

	private:
		float _scale{ 1.0f };
		bool  _open{ false };
	};

	// Magnitude scale for a spell about to be applied: the open scope's, or a
	// recent scope's within the window, else 1.
	[[nodiscard]] float ScaleFor(const RE::SpellItem* a_spell);

	// A spell of a scaled trigger branch landed on a_target: place the
	// school effect, if the table has one.
	void OnApply(RE::Actor* a_caster, const RE::SpellItem* a_spell, RE::TESObjectREFR* a_target);

	void Reset();
}
