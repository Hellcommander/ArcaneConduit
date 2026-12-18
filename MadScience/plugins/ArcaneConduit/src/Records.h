#pragma once

#include <cstddef>

namespace ARC::Records
{
	// Runtime tuning of the mod's own PROJ and HAZD records.
	//
	// Projectile and hazard data is one of the few parts of a record whose
	// layout CommonLibSF actually names -- BGSProjectileData has speed, range,
	// gravity and force as real fields rather than unknown bytes -- so the
	// plugin can write them directly once the load order has settled. No
	// address, no script, no ESM rebuild to change a number.
	//
	// This is deliberately narrow. Two things keep it safe:
	//
	//   The writes land on the *loaded form*, which every consumer in the
	//   running game shares. There is no per-instance copy to edit, so tuning
	//   a record retunes it for everything that uses it. Only Editor IDs
	//   beginning with [Records] sPrefix are touched, so a typo cannot reach
	//   into the base game.
	//
	//   Only fields the INI actually names are written. A record has no "unset"
	//   value to compare against, so anything unnamed has to be left exactly
	//   as the ESM authored it rather than round-tripped through a default.
	//
	// Explosion and destructible data are *not* here. BGSExplosionData's
	// damage and radius are still unknown offsets in this SDK, and
	// DestructibleObjectData has no published layout at all, so both stay
	// authored in the ESM where their values are at least verifiable.

	// Applies every [ProjectileTuning] and [HazardTuning] entry. Call after
	// kPostDataLoad, once the records exist and Config has been loaded.
	//
	// Safe to call more than once: the original values are snapshotted the
	// first time a record is touched and restored before each re-apply, so a
	// second call reapplies the INI rather than compounding on itself.
	void Apply();

	// Records successfully retuned by the last Apply().
	[[nodiscard]] std::size_t Count();

	// Puts every touched record back the way the ESM authored it.
	void Restore();
}
