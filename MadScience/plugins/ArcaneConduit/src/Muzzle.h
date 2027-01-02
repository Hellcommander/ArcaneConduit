#pragma once

#include "RE/N/NiPoint.h"

namespace RE
{
	class Actor;
	class NiAVObject;
}

namespace ARC::Muzzle
{
    struct Fork {
        RE::NiPoint3 nock, shoe[2], forward, lateral;
    };
    bool SlingFork(RE::Actor* player,bool left,Fork& result);
    bool Mouth(RE::Actor*, RE::NiPoint3& origin, RE::NiPoint3& direction);
	[[nodiscard]] RE::NiAVObject* ViewModel(RE::Actor* player);

	// Where a cast leaves the caster's gun: the world position of the
	// ProjectileNode of the weapon in the caster's hand (the "Weapon" node).
	// For the player in first person it reads the first-person model (the gun
	// you see), otherwise the body. A holstered gun hangs off another node and
	// is ignored. Returns a_fallback when there is no drawn gun, the node is
	// missing, or it sits implausibly far from the caster.
	[[nodiscard]] RE::NiPoint3 From(RE::Actor* a_caster, const RE::NiPoint3& a_fallback);

	// The player's aim from a_origin (usually the muzzle): toward the point the
	// camera is looking at (world ray hit, else a point far down the view), so a
	// shot leaving the gun still lands on the crosshair. Non-players, third
	// person, or no camera: a_fallback unchanged.
	[[nodiscard]] RE::NiPoint3 Converge(RE::Actor* a_caster, const RE::NiPoint3& a_origin, const RE::NiPoint3& a_fallback);
}
