#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

namespace SWP::WhaleGrazing
{
	// Starfield.esm MSTTs with a real asteroid SODA drop, the ten drop
	// containers, and loose inorganic resources. Exclude NoLoot and test art.
	constexpr int MineralKind(std::uint32_t id)
	{
		if ((id >= 0x1E1762 && id <= 0x1E177E) || (id >= 0x21A80C && id <= 0x21A811) ||
			(id >= 0x230945 && id <= 0x230951) || id == 0x230953 || id == 0x230955) return 1;
		if (id == 0x18E00 || id == 0x1258BC || id == 0x1258BD || (id >= 0x1258C1 && id <= 0x1258C4) ||
			id == 0x1C2B9B || id == 0x2268B0 || id == 0x2268B1) return 2;
		if ((id >= 0x5568 && id <= 0x556B) || (id >= 0x556D && id <= 0x5580) ||
			(id >= 0x5585 && id <= 0x558C) || id == 0x558E || id == 0x5591 ||
			id == 0x57D9 || id == 0x57DD || id == 0x57DF || id == 0x57E1 ||
			(id >= 0x5DEC && id <= 0x5DEF) || id == 0x4BA37 || id == 0x788D6 ||
			id == 0x27C4A1 || id == 0x29D022 || id == 0x28DF) return 3;
		return 0;
	}

	// Positions can change while the cell is being scanned. Compare only
	// captured distances and keep the reference alive until selection ends.
	template <class Ref>
	struct Scan
	{
		struct Candidate { float distanceSquared; Ref ref; };
		std::vector<Candidate> candidates;

		void Add(float distanceSquared, const Ref& ref)
		{
			if (distanceSquared >= 0.0f && distanceSquared <= 300.0f * 300.0f)
				candidates.push_back({ distanceSquared, ref });
		}

		void Nearest()
		{
			const auto count = std::min<std::size_t>(96, candidates.size());
			std::partial_sort(candidates.begin(), candidates.begin() + count, candidates.end(),
				[](const Candidate& a, const Candidate& b) { return a.distanceSquared < b.distanceSquared; });
			candidates.resize(count);
		}
	};

	struct Pass
	{
		int token{ 0 };
		float left{ 0.0f };

		void Tick(float dt) { left = std::max(0.0f, left - std::max(0.0f, dt)); }
		bool Active(int key) const { return left > 0.0f && token == key; }

		// -1 is a status probe. A final callback closes the pass even when empty.
		bool Check(int key, bool valid, int units)
		{
			if (!Active(key)) return false;
			if (!valid || units >= 0) left = 0.0f;
			return valid && (units == -1 || units > 0);
		}

		static constexpr int RewardUnits(int units) { return std::clamp(units, 0, 10); }
	};
}
