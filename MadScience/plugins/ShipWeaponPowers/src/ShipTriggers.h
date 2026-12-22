#pragma once

#include <cstdint>

namespace RE
{
	class TESObjectREFR;
}

namespace SWP
{
	struct FireEvent;
}

namespace SWP::ShipTriggers
{
	// Resolves the ship-weapon-fire hook signature and installs the detour.
	// Returns true only if a hook was actually installed.
	bool Install();

	bool OnShipWeaponFire(const FireEvent& a_event, bool prepaid = false);

	// Construct secondaries keep firing at the last hostile while you fly.
	void TickSecondaries();

	// PHASE CRASH empowered shot. One (or two, Fractured) mantle cast that
	// skips ChanceSystem cooldown and does not SetCooldown. Does not spend
	// extra hexes, secondaries, or Warp Strike wrap.
	void FireIgnoringCooldown(
		RE::TESObjectREFR* a_ship,
		RE::TESObjectREFR* a_target,
		float               a_damageMul,
		bool                a_voidPhase,
		std::uint32_t       a_shots);

	// STRAFING STRIKES auto-volley. Splits left/right hex offsets. No
	// ChanceSystem cooldown, no construct volley. Returns seconds until
	// the next volley, or a short retry if the shot did not go out.
	[[nodiscard]] float FireBroadside(RE::TESObjectREFR* a_ship);
}
