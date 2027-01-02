#pragma once
#include <algorithm>
#include <cstdint>
#include <map>
#include <set>
#include <vector>

namespace ARC::ConduitClone::Refit
{
	using ID = std::uint32_t;
	using Bill = std::map<ID, std::uint32_t>;
	struct Part {
		ID id, point;
		std::vector<ID> provides;
	};
	struct Plan {
		std::vector<ID> keep, refund;
	};
	inline bool Arrange(std::set<ID> points, const std::vector<Part>& mods, Plan& out)
	{
		out = {};
		std::set<ID> remaining, used;
		for (const auto& m : mods)
			if (!m.id || !m.point || !remaining.insert(m.id).second) return false;
		// A barrel, rail, etc. may itself supply another attachment point.
		for (;;) {
			const auto before = remaining.size();
			for (const auto& m : mods) {
				if (!remaining.contains(m.id) || !points.contains(m.point)) continue;
				if (!used.insert(m.point).second) return false;
				points.insert(m.provides.begin(), m.provides.end());
				out.keep.push_back(m.id);
				remaining.erase(m.id);
			}
			if (remaining.size() == before) break;
		}
		out.refund.assign(remaining.begin(), remaining.end());
		return true;
	}

	inline bool Add(Bill& out, ID id, std::uint32_t count)
	{
		if (!id || !count || count > 1000000 || out[id] > 1000000 - count) return false;
		out[id] += count;
		return true;
	}

    // Reserve exact item requirements first. Only component demands may
    // draw from interchangeable stacks. Keep the original bill on failure.
    template<class Count>
    ID AllocateResources(Bill& due, const std::map<ID, std::vector<ID>>& sources, Count count)
    {
        Bill actual;
        for (auto [id,n] : due) if (!sources.contains(id)) actual.emplace(id,n);
        for (auto [component,need] : due) {
            auto it=sources.find(component);
            if (it==sources.end()) continue;
            for (ID item:it->second) {
                auto have=count(item);
                auto reserved=actual.contains(item) ? actual.at(item) : 0u;
                if (have<=reserved) continue;
                auto take=static_cast<ID>(std::min<std::uint64_t>(need,have-reserved));
                if (!Add(actual,item,take)) return component;
                need-=take;
                if (!need) break;
            }
            if (need) return component;
        }
        due=std::move(actual);
        return 0;
    }

	// The source inventory alone confers credit. A saved reference is
	// only a request to install a part and never evidence of ownership.
	template <class Quote>
	bool Purchases(const std::set<ID>& source, const std::vector<ID>& requested, Quote price, Bill& due)
	{
		Bill total;
		std::set<ID> seen;
		for (auto id : requested) {
			if (!id || !seen.insert(id).second) return false;
			if (source.contains(id)) continue;
			Bill part;
			if (!price(id, part) || part.empty()) return false;
			for (const auto& [item, amount] : part)
				if (!Add(total, item, amount)) return false;
		}
		due = std::move(total);
		return true;
	}

	// Retry only a confirmed partial credit. An unchanged or unexpected
	// count can also mean delayed inventory updates, so never replay it.
	template <class Count, class Give>
	bool Credit(std::uint32_t amount, Count count, Give give)
	{
		auto before = count();
		for (unsigned attempt = 0; attempt < 2 && amount; ++attempt) {
			give(amount);
			const auto after = count();
			if (after <= before || after - before > amount) return false;
			amount -= static_cast<std::uint32_t>(after - before);
			before = after;
		}
		return !amount;
	}

	enum class Settlement { cancelled, complete, unverified };

	template <class Consume, class Pay>
	Settlement Settle(const Bill& refunds, Consume consume, Pay pay)
	{
		if (!consume()) return Settlement::cancelled;
		bool verified = true;
		for (const auto& [id, count] : refunds) verified &= pay(id, count);
		return verified ? Settlement::complete : Settlement::unverified;
	}

	inline bool Rejected(Plan& plan, ID id, Bill& accumulated, const Bill& cost)
	{
		if (cost.empty() || std::ranges::count(plan.keep, id) != 1) return false;
		auto next = accumulated;
		for (auto [item, amount] : cost) if (!Add(next, item, amount)) return false;
		std::erase(plan.keep, id);
		plan.refund.push_back(id);
		accumulated = std::move(next);
		return true;
	}

	inline bool Verified(const Plan& plan, const std::vector<ID>& installed)
	{
		if (installed.size() != plan.keep.size()) return false;
		for (auto id : plan.keep) if (std::ranges::count(installed, id) != 1) return false;
		for (auto id : plan.refund) if (std::ranges::find(installed, id) != installed.end()) return false;
		return true;
	}
}
