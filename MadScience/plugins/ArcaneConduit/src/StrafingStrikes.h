#pragma once

#include <cstdint>

namespace RE
{
	class TESObjectREFR;
}

namespace ARC::StrafingStrikes
{
	// STRAFING STRIKES (save key StrafingStrikes, title STRAFING STRIKES).
	// Equipped: no manual mantle fire. While A/D (or D-pad) is held in
	// space, auto-fire splits the volley across left/right hex offsets.
	// Constructs stay on TickSecondaries. DualCast unused. No HUD.

	using HasFn = bool (*)(RE::TESObjectREFR* a_ship);
	using FireFn = float (*)(RE::TESObjectREFR* a_ship);

	struct Knobs
	{
		std::uint32_t added{ 2 };
		std::uint32_t cap{ 12 };
		float         broadside{ 2.5f };
		float         spread{ 0.08f };
		float         rofAuto{ 0.35f };
		float         rofCharged{ 0.25f };
		float         autoPeriod{ 0.55f };
		float         chargedPeriod{ 1.15f };
		float         range{ 0.0f };
	};

	void SetHas(HasFn a_fn);
	void SetFire(FireFn a_fn);

	[[nodiscard]] bool Equipped() noexcept;
	[[nodiscard]] bool BlocksManual(RE::TESObjectREFR* a_ship);
	[[nodiscard]] Knobs Settings();

	void Update(float a_seconds);
	void Clear();
}
