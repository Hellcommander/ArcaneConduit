#pragma once

namespace ARC::Discovery
{
	// Walks every loaded SPEL and registers those that opt in as Conduit runes.
	// DualCast hangs payload tags, trigger SPELs, and travel forces on these
	// the same way it hangs them on Magma — no per-rune C++ list. Named
	// Magma/DimRift extras stay opt-in in Targeting::HangsAsPayload.
	//
	// Two independent opt-in paths, so community mods can extend this without
	// a recompile and, if they want, without taking ArcaneConduit.esm as a
	// master:
	//
	//   Keyword  - add Arc_Rune / Arc_Element / Arc_Modifier to the SPEL.
	//              Requires this ESM in the load order so the keyword exists.
	//   Prefix   - name the SPEL Arc_Spell_*, Arc_Elem_* or Arc_Mod_*.
	//              No master required; the plugin matches Editor IDs at load.
	//
	// Already-listed INI entries win, so discovery never duplicates a cost
	// the user has already tuned. Call after Config::Load and before
	// Grid::ResolveRunes.
	void Scan();
}
