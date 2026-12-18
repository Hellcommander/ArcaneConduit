#pragma once

#include "PowerTypes.h"

namespace SWP::Stats
{
	// Builds a StatProfile from the pilot/gunner actors.
	//
	// IMPLEMENTATION NOTE (for the RE pass):
	// The accessors below are deliberately isolated so the exact engine calls
	// can be filled in one place. Wire these to:
	//   - Actor level            -> Actor::GetLevel() (or the AV that backs it)
	//   - Starborn rank          -> a global/quest stage or a custom AV
	//   - Gunner skill rank      -> ActorValueOwner::GetActorValue(<skill AVIF>)
	//   - Gunner perk presence   -> Actor::HasPerk(<perk>)
	// Until wired, they return neutral values so scaling falls back to bases.
		StatProfile Build(RE::Actor* a_pilot, RE::Actor* a_gunner, RE::TESObjectREFR* a_ship = nullptr);
}
