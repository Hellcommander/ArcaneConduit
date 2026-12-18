#pragma once

#include "PowerTypes.h"

namespace SWP::PowersBridge
{
	// Resolves the power form and activates it in the ship-combat context with
	// the scaled parameters. Returns true if activation was dispatched.
	//
	// IMPLEMENTATION NOTE (for the RE pass):
	// Two viable paths, abstracted here so callers never change:
	//   1) Papyrus bridge  - expose a native and call an existing power-cast
	//      Papyrus function (safer, version-tolerant).
	//   2) Native activation - call the engine's magic caster / instant-cast
	//      path directly with the pilot as caster (faster, brittle).
	bool CastWeaponPower(const FireEvent& a_event, const WeaponBinding& a_binding, const PowerParams& a_params);
}
