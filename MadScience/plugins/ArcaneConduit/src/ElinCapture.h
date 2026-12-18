#pragma once

#include <cstdint>
#include <vector>

namespace ARC::ElinCapture
{
	// Summoned Elin creatures as Xeno Master (G231_XenoMaster.esm) catches.
	//
	// Xeno Master's own capture devices do the catching: its effect script rolls the chance,
	// kills the caught actor and copies it (race, scale, our species list: skin) onto one of its
	// persistent slot actors, which is the companion the player keeps. Its box size, the three
	// deployed slots and the optional capture capacity apply as for any creature.
	//
	// This module only makes the Elin NPCs known to Xeno Master. The records live in the small
	// master ElinSummons_XenoMaster.esm (built by ArcaneConduit/tools/elin_xm_capture.py; it masters
	// only Starfield.esm) and are tied to ElinSummons.esm and Xeno Master here, by EditorID, from
	// SFSE/Plugins/MadScience/Binds/ElinSummons_XenoMaster.json ("xenomaster" section):
	//   - each Arc_FLST_XM_Elin<Name> is filled as [species kw, skin, empty, empty, empty, empty];
	//   - the species keyword goes on Arc_NPC_Elin<Name>; the pair is registered through
	//     XenoMaster::Inject (which also adds the aaXMCustom_* creature keywords);
	//   - Arc_Spell_XM_ElinDebugCatch's effect is pointed at Xeno Master's top-tier catch effect
	//     (bot tests cast it with Spell.Cast; arc_elincapture.psc).
	// Nothing happens when ElinSummons.esm, Xeno Master or the bind file is missing.
	//
	// A capture device hitting a live summon gives that summon 10 s more, once (ElinRuntime
	// drains TakeCaptureHits each tick), so a failed throw can be retried before the timer ends.

	void Init();     // after data load
	void Install();  // TESHitEvent sink

	// Actors hit by a Xeno Master capture device since the last call.
	[[nodiscard]] std::vector<std::uint32_t> TakeCaptureHits();
}
