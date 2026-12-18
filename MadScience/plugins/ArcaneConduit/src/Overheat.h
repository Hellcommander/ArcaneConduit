#pragma once

namespace ARC::Overheat
{
	// The Conduit's thermal budget: what makes fusion a decision rather than a
	// free upgrade.
	//
	// Heat is charged against capacity used rather than per cast, so the
	// punishment tracks how much spell was forced through the emitter array.
	// A fused pair of heavy loadouts cooks the weapon; two light ones barely
	// warm it. That keeps the drawback proportional to the thing being abused
	// instead of being a flat tax that stops mattering once you can afford it.
	//
	//   heat        += capacityUsed * fHeatPerCapacity * drawbackMultiplier
	//   decay        = fDecayPerSecond, after fDecayDelay of not casting
	//   trip         at fMaxHeat -> locked out, one-off damage
	//   restart      when cooled to fRestartFraction * fMaxHeat
	//   sear         above fSearFraction * fMaxHeat, damage per second
	//
	// The decay delay is what lets heat actually accumulate: without it, a
	// player firing at any realistic rate would bleed it off between shots and
	// never see an overheat.

	// Advances decay, the lockout, and the burn the player takes from a hot
	// casing. a_seconds must be real elapsed time.
	void Update(float a_seconds);

	// Charges a cast. a_capacity is the capacity it occupied, a_multiplier the
	// compounded drawback multiplier from its runes, and a_fused whether it was
	// a fusion -- an unfused cast pays only fNormalHeatFraction of the total,
	// which is zero by default.
	//
	// Returns true if this cast tripped the Conduit, so the caller can say so
	// rather than leaving the player guessing why the weapon stopped.
	bool Add(float a_capacity, float a_multiplier, bool a_fused);

	// Flat heat on the same bar. Magi-Tech launcher fire is not a Conduit
	// fusion, so it must not go through fNormalHeatFraction (0 by default).
	// Returns true if this tick tripped the lockout.
	bool AddHeat(float a_heat);

	// Removes flat heat (brewed Vent Heat). Does not lift a lockout early;
	// the normal restart threshold still applies.
	void Vent(float a_heat);

	[[nodiscard]] float Heat();

	// Heat as a fraction of the ceiling, 0..1. What a HUD bar would show.
	[[nodiscard]] float Fraction();

	// True while the Conduit is locked out and refusing to cast. Clears on its
	// own once it has cooled to the restart line.
	[[nodiscard]] bool ShutDown();

	// True when the casing is hot enough to be burning the player.
	[[nodiscard]] bool Searing();

	// Rolls for a misfire.
	//
	// a_load is capacity used over capacity available, so 1.0 is a loadout
	// packed exactly to the limit. Note this is deliberately not the raw
	// "load as a percentage" chance: read literally that makes a legal,
	// fully-packed loadout misfire every single time, which would make the top
	// of the budget unusable rather than risky. Instead nothing happens below
	// fInstabilityThreshold and the chance ramps from there to
	// fInstabilityAtCapacity at full load.
	//
	// a_extraInstability is added on top, and is where drawback runes that
	// destabilise the channel land.
	[[nodiscard]] bool Misfires(float a_load, float a_extraInstability);

	// Forgets all heat. For a load, or for the console.
	void Clear();
}
