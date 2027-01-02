#pragma once

// Perk calls the engine makes itself, verified by Address Library ID and
// prologue bytes on first use (1.16.244, 2026-12-15; spell DB design §32).
// CommonLibSF's BGSEntryPoint::HandleEntryPoint ID is unmapped (0) on this
// version and its Actor has no AddPerk, hence these.
//
//   HandleEntryPoint  ID 67378 (0xC94060): variadic (ep, perkOwner, args...);
//                     the core 67377 (0xC93CF0) reads the tab count and output
//                     count from the entry-point table at 0x590E7F0 (0x20 each).
//                     The active-effect setup 0x1741BD0 calls it as
//                     (0x1E ModSpellDuration / 0x1D ModSpellMagnitude, caster,
//                      &spell, &target, &effect->duration / ->magnitude).
//   Actor::AddPerk    ID 101220 (0x1954810): (actor, perk, 0, 5, 1), as the
//                     Papyrus native Actor.AddPerk (0x1FC48E0) calls it.

#include <cstdint>

namespace RE
{
	class Actor;
	class BGSPerk;
	class TESForm;
	class TESObjectREFR;
}

namespace ARC::NativePerks
{
	inline constexpr std::uint32_t kModSpellMagnitude = 0x1D;
	inline constexpr std::uint32_t kModSpellDuration = 0x1E;

	// Whether both functions were found and verified.
	[[nodiscard]] bool Available();

	// Gives a_actor the perk (rank 1), like Papyrus Actor.AddPerk.
	bool AddPerk(RE::Actor* a_actor, RE::BGSPerk* a_perk);

	// Native oxygen use passes one positive meter delta at a time.
	[[nodiscard]] float ModOxygenUse(RE::Actor* a_owner, float a_value);

	// a_value run through a spell entry point (ModSpellDuration/Magnitude) of
	// a_owner's perks for a_spell cast on a_target, as the engine does when an
	// effect is applied. Returns a_value unchanged when unavailable.
	[[nodiscard]] float SpellEntryPoint(std::uint32_t a_entryPoint, RE::Actor* a_owner, RE::TESForm* a_spell,
		RE::TESObjectREFR* a_target, float a_value);
}
