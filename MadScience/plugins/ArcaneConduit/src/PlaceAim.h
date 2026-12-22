#pragma once

#include "RE/N/NiPoint.h"

namespace RE
{
	class Actor;
}

namespace ARC::PlaceAim
{
    // Valid only during dispatch of the living ship's confirmed placement.
    inline thread_local const RE::NiPoint3* mouthPoint{};
	// Two-pull placement for "place" spells (user's idea, 2026-12-07;
	// ArcaneConduit/tools/CONDUIT_WEAPON_TYPE.md stage 3):
	//   1st trigger pull: no cast, the fuse cell is refunded, and a marker shows
	//      where the player aims (WorldRay::AimPoint, re-aimed every frame,
	//      drawn as a small VisualFx burst).
	//   2nd pull: the spell is cast and the place modules put it at the marker
	//      (TakePoint): Glyph, Watch Rune, Lattice, Field/Well, Portal, Device
	//      (not drones), Frost Wall (root cast), Flux field/summon/bloom.
	// Cancelled by holstering, docking a spell that is not "place", or the
	// timeout. INI [PlaceAim]. While enabled, place spells fire on press
	// (Behaviour::EngineCharges), not on release.

	void Update(float a_seconds);

	// Triggers PollFire, before the cast. True = this pull only raised the
	// marker; do not cast.
	[[nodiscard]] bool OnPull(RE::Actor* a_player);

	// After the cast of a confirming pull.
	void AfterCast(bool a_cast);

	// Place modules: the marker point while a confirming cast is running.
	[[nodiscard]] bool TakePoint(RE::NiPoint3& a_out);

	[[nodiscard]] bool Aiming();
	void RefundCell(RE::Actor* a_player);
	void Cancel(const char* a_why);
}
