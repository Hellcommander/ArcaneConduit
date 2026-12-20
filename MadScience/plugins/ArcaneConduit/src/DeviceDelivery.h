#pragma once

#include <algorithm>
#include <cmath>
#include <string_view>

namespace ARC::Device::Delivery
{
	enum class Kind { None, Cograil, StarSpike, Turret, Mine, Drone };

	[[nodiscard]] constexpr Kind Resolve(std::string_view key)
	{
		if (key == "Cograil") return Kind::Cograil;
		if (key == "StarSpike") return Kind::StarSpike;
		if (key == "Turret") return Kind::Turret;
		if (key == "Mine") return Kind::Mine;
		if (key == "Drone") return Kind::Drone;
		return Kind::None;
	}

	[[nodiscard]] constexpr bool InFlight(Kind kind)
	{
		return kind == Kind::Cograil || kind == Kind::StarSpike;
	}

	// Fraction of this segment inside a target sphere. A missile may cross
	// the entire sphere between updates. Integrate only time spent inside.
	[[nodiscard]] inline float Exposure(float length, float along, float perpendicularSq, float radius)
	{
		if (!(length > 0.f) || !(radius > 0.f) || perpendicularSq >= radius*radius) return 0.f;
		const float half = std::sqrt(radius*radius - std::max(0.f, perpendicularSq));
		const float enter = std::max(0.f, along-half);
		const float leave = std::min(length, along+half);
		return std::max(0.f, leave-enter)/length;
	}

	[[nodiscard]] constexpr float Falloff(float distance, float radius)
	{
		return radius > 0.f ? std::clamp(1.f-distance/radius,0.f,1.f) : 0.f;
	}
}
