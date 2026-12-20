#pragma once

#include <algorithm>
#include <cmath>
#include <string_view>

namespace ARC::Wave::Delivery
{
	enum class Kind { None, Beam, Push, Pull, Pulse };

	[[nodiscard]] constexpr Kind Resolve(std::string_view key)
	{
		if (key == "Beam") return Kind::Beam;
		if (key == "Push") return Kind::Push;
		if (key == "Pull") return Kind::Pull;
		if (key == "Pulse") return Kind::Pulse;
		return Kind::None;
	}

	// Pull runs back along the incoming path. The other lines start at the hit.
	[[nodiscard]] constexpr float Reach(Kind kind, float reach, float shooterDistance)
	{
		return kind == Kind::Pull ? std::min(reach, shooterDistance) : reach;
	}

	template<class Point>
	[[nodiscard]] Point Direction(Point velocity, Point fallback)
	{
		auto normalize = [](Point& p) {
			const float n = std::sqrt(p.x*p.x + p.y*p.y + p.z*p.z);
			if (!std::isfinite(n) || n < .0001f) return false;
			p.x /= n;
			p.y /= n;
			p.z /= n;
			return true;
		};
		if (normalize(velocity)) return velocity;
		if (normalize(fallback)) return fallback;
		return {0.f,0.f,1.f};
	}

	// Sweep the core on frame one. startRadius controls dilution, not an
	// empty inner sphere that would exclude the actor struck by the shot.
	[[nodiscard]] constexpr float Sweep(float previous, float startRadius, float speed, float seconds, float limit)
	{
		return std::min(limit, std::max(previous, startRadius) + speed * seconds);
	}
}
