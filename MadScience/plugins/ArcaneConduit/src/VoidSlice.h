#pragma once

#include <cstdint>

namespace RE
{
	class TESObjectREFR;
}

namespace ARC::VoidSlice
{
	// VOID SLICE (Displacement). Replaces Strafe / Blink taps with a charged
	// teleport-cut: capsule sweep along the hop, blast then percent of
	// remaining hull, one hit per target. Charges regen on a timer. DualCast
	// unused. No HUD, no path preview.

	inline constexpr std::uint32_t kParasitic = 2u;

	using HasFn = bool (*)(RE::TESObjectREFR* a_ship);
	using MutFn = std::uint32_t (*)(RE::TESObjectREFR* a_ship);
	using LeechFn = void (*)(RE::TESObjectREFR* a_ship, float a_amount);

	void SetHas(HasFn a_fn);
	void SetMut(MutFn a_fn);
	void SetLeech(LeechFn a_fn);

	[[nodiscard]] bool Equipped() noexcept;

	void Update(float a_seconds);
	void Clear();
}
