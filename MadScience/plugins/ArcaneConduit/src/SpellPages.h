#pragma once

#include <cstdint>

namespace ARC::SpellPages
{
	// Combat stances over DualCast banks. Not the hex Grid, not a TriggerKind,
	// and not a cooldown.
	//
	// Tap fire still casts whatever is live. Hold the DualCast modifier and tap
	// a direction to address another page. That rebinds the next shot without
	// CollapseWorld. Each real address spends player oxygen — the limiter on
	// rapid chaining. Z-switch still dumps leftover and also pays the tax.
	//
	// A page tap suppresses fusion until the modifier is released.

	enum class Breath : std::uint8_t
	{
		Optimal,
		Strained,
		Hypoxic,
		Critical
	};

	void Init();
	void Update(float a_seconds);
	void Reset();

	[[nodiscard]] bool SuppressFusion();
	[[nodiscard]] bool SwapLocked();
	[[nodiscard]] bool CastBlocked();
	[[nodiscard]] Breath Band();
	[[nodiscard]] float ExtraInstability();
	[[nodiscard]] float ExtraCastDelay();
	[[nodiscard]] float EssenceMul();

	// Called after a bank actually changes. a_address is WASD (can be rapid);
	// dump swaps (Z / Select) skip the rapid surcharge.
	void NotifySwap(bool a_address);
}
