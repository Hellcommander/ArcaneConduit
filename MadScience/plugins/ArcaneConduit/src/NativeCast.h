#pragma once

namespace RE
{
	class Actor;
	class SpellItem;
	class TESObjectREFR;
}

// Native spell application (spell DB design, step 3, 2026-12-15).
//
// Every Conduit spell used to go through Papyrus: VmBridge::CastSpell ->
// arc_conduitcast.CastSpellFromCaster -> Actor.DoCombatSpellApply. That native
// is a three-instruction thunk (1.16.244 rva 0x1FC5750) into the engine's
// Actor::DoCombatSpellApply(actor, spell, target), ID 101675 / rva 0x1982750,
// which packs the request and hands it to the engine's magic manager
// (0x18C3600) rather than applying anything inline. Calling it here does the
// same thing without the VM round trip, and works for runtime-created spells
// that Papyrus scripts have never seen.
//
// ArcaneConduit.ini [SpellDB] bNativeCast (default 1). The prologue bytes are
// checked once; on a mismatch or with the switch off, Apply() returns false
// and the caller keeps its Papyrus path.
namespace ARC::NativeCast
{
	// Reads the switch and checks the engine function. Called from Config::Load.
	void Configure(bool a_enabled);

	[[nodiscard]] bool Available() noexcept;

	// Same contract as arc_conduitcast.CastSpellFromCaster after VmBridge's
	// target checks: applies a_spell from a_caster to a_target. Main thread.
	// False when the native path is off or unavailable (nothing was done).
	bool Apply(RE::Actor* a_caster, RE::SpellItem* a_spell, RE::TESObjectREFR* a_target);
}
