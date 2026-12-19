#pragma once
#include <algorithm>
#include <cstdint>

namespace ARC::DeliveryReferences
{
	// These records outlive the initial cast. Read the live collections so
	// cancellation, impact and load automatically release their references.
	template <class Instances>
	[[nodiscard]] bool UsesSpell(const Instances& live, std::uint32_t id)
	{
		if (!id) return false;
		for (const auto& instance : live) {
			if (instance.spell == id ||
			    std::find(instance.payloads.begin(), instance.payloads.end(), id) != instance.payloads.end())
				return true;
		}
		return false;
	}
}
