#pragma once

#include <string>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
	class TESObjectREFR;
}

namespace ARC::VolatileCorpse
{
	// "Volatile Corpse" modifier rune: explode on death.
	//
	// A body hit by a spell from a branch carrying the rune is primed. If it
	// dies while primed, the corpse holds the spell's leftover energy and,
	// after a short fuse, detonates. Matter is not destroyed, only converted:
	// the blast is the spell's energy plus a mass term, so a bigger body makes
	// a bigger blast.
	//
	//   size factor  = mass / fHumanMass, banded: < 0.5 -> 0.4, < 1.6 -> 1.0,
	//                  < 3 -> 2.0, else 3.0 (capped at fMaxSize)
	//   damage       = (fBaseDamage + spell magnitude * fEnergyShare) * size
	//   radius (m)   = fBaseRadius * sqrt(size)
	//
	// Friendly corpses never prime (not hostile to the caster). A corpse blast
	// can prime the bodies it kills, up to uMaxChain generations.
	//
	// The rune is built in (Config adds it to [Modifiers] when the INI has no
	// row of that name); ArcaneConduit.ini [VolatileCorpse] tunes it:
	//   bEnabled=1, fPrimeSeconds=8, fFuse=0.6, fBaseDamage=25,
	//   fEnergyShare=0.5, fHumanMass=<[Chain] default mass>, fMaxSize=4,
	//   fBaseRadius=3.0, uMaxChain=2, sExplosion=Arc_Expl_Fireburst (the
	//   visual; damage is applied here), expl.<material>=EXPL per material.

	inline constexpr const char* kRuneName = "Volatile Corpse";

	void Init();

	// A branch carrying the rune is firing: its spells prime what they hit
	// for the next fPrimeSeconds.
	void Arm(const std::vector<RE::SpellItem*>& a_spells, const std::string& a_material, RE::Actor* a_caster);

	// A spell was applied to a_target (VmBridge::CastSpell).
	void OnApply(RE::Actor* a_caster, const RE::SpellItem* a_spell, RE::TESObjectREFR* a_target);

	void Reset();
}
