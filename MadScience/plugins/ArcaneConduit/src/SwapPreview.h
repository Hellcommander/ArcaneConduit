#pragma once

#include <algorithm>
#include <cstddef>
#include <format>
#include <string>
#include <string_view>

namespace ARC::Construct
{
	[[nodiscard]] std::string SwapWarning(bool a_pending);
}

namespace ARC::Preview
{
	// Read only on the game thread. Never retain pointers into a delivery queue.
	[[nodiscard]] std::string Round(std::size_t a_index);
	[[nodiscard]] std::string Bolt(std::size_t a_index);
	[[nodiscard]] std::string Field(std::size_t a_index);
	[[nodiscard]] std::string Trigger(std::size_t a_cursor);

	template <class Charge>
	[[nodiscard]] std::string Describe(std::string_view a_name, const Charge& a_charge)
	{
		std::string line{ a_name };
		if (a_charge.maxDurability > 0.0f) {
			const float hp = std::clamp(a_charge.durability / a_charge.maxDurability, 0.0f, 1.0f);
			line += std::format(" {:.0f}% durability", hp * 100.0f);
		}
		return line + std::format(" {:.1f} essence {:.1f} PE", a_charge.arcane, a_charge.potential);
	}
}
