#pragma once
#include <cmath>
#include <cstdint>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace SFCF::DynamicForms::Lifetime
{
	// Walk from survivors, not from zero incoming counts. Unused cycles
	// can retire together while shared descendants of live roots survive.
	struct Dependencies
	{
		using ID = std::uint32_t;
		using Set = std::unordered_set<ID>;
		std::unordered_map<ID, std::vector<ID>> edges;

		void Protect(Set& roots) const
		{
			std::vector<ID> pending(roots.begin(), roots.end());
			while (!pending.empty()) {
				const auto id = pending.back();
				pending.pop_back();
				const auto it = edges.find(id);
				if (it == edges.end()) continue;
				for (const auto child : it->second) {
					if (roots.insert(child).second) pending.push_back(child);
				}
			}
		}
	};

	enum class ConduitAction { keep, revert, retire };

	// Ownership is independent of reachability. A stored gun stays
	// reachable even after the player has been away for months.
	inline ConduitAction Conduit(float& away, float day, float grace, bool carried,
		bool reachable, bool equipped, bool reverted)
	{
		if (carried) {
			away = -1;
			return ConduitAction::keep;
		}
		if (!reachable && !equipped) return ConduitAction::retire;
		if (reverted || !std::isfinite(day) || day < 0) return ConduitAction::keep;
		if (!std::isfinite(away) || away < 0 || day < away) away = day;
		return !equipped && day - away >= grace ? ConduitAction::revert : ConduitAction::keep;
	}

	// Only count successful, current save scans. A missing or rewound clock
	// starts a fresh observation window, never a negative or inherited age.
	inline bool Observe(float& last, std::uint32_t& misses, float now, float days, bool held, bool temporary = false)
	{
		if (held || !std::isfinite(now) || now < 0 || !std::isfinite(last) || last < 0 || now < last) {
			last = std::isfinite(now) && now >= 0 ? now : -1.0f;
			misses = 0;
			return false;
		}
		if (misses < UINT32_MAX) ++misses;
		return !temporary && misses >= 2 && now - last >= days;
	}

	template <class Record>
	bool Compatible(const Record& old, const Record& next)
	{
		if (old.owner != next.owner || old.formType != next.formType || old.factory != next.factory) return false;
		if (next.factory) return !next.key.empty() && old.key == next.key && old.data == next.data;
		return old.baseID == next.baseID && old.baseEdid == next.baseEdid;
	}
}
