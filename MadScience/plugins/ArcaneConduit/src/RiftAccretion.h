#pragma once
#include <algorithm>

namespace ARC::DimRift
{
	// Riftcaller ACC table. Five D2 frames at 25 Hz. Keep state local to
	// the intake, and bound the extra lifetime even under sustained fire.
	struct RiftAccretion
	{
		unsigned mass{};
		float elapsed{};
		bool extended{};

		void Cross(bool actor) { mass = std::min(100u, mass + (actor ? 10u : 3u)); }
		void Tick(float dt)
		{
			elapsed += std::clamp(dt, 0.0f, 10.0f);
			while (elapsed >= 0.2f) {
				elapsed -= 0.2f;
				mass -= mass * 8u / 100u;
			}
		}
		float Reach(float radius) const { return radius * (1.0f + std::min(4u, mass / 10u) / 6.0f); }
		float Extend()
		{
			if (extended) return 0.0f;
			extended = true;
			return (mass / 10u) * 0.2f;
		}
	};
}
