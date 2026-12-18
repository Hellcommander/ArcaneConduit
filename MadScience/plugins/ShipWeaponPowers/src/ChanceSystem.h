#pragma once

#include <cstdint>

namespace SWP
{
	// Random rolls + per-(ship,power) cooldowns. Thread-safe.
	class ChanceSystem
	{
	public:
		static ChanceSystem& Get();

		// Rolls a_percent (0..100). Returns true on success.
		[[nodiscard]] bool Roll(float a_percent);

		// Cooldown keyed by the ship refr form id and the power form id.
		[[nodiscard]] bool IsOffCooldown(std::uint32_t a_shipID, std::uint32_t a_powerID) const;
		void               SetCooldown(std::uint32_t a_shipID, std::uint32_t a_powerID, float a_seconds);

		// Current monotonic time in seconds (steady clock).
		[[nodiscard]] static double NowSeconds();

	private:
		ChanceSystem();

		struct Impl;
		Impl* _impl;
	};
}
