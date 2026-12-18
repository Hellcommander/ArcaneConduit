#pragma once
#include <algorithm>
#include <string_view>

namespace ARC::SummonMotion
{
	// Elin's accuracy bonus increases bolt hit tolerance only on the marked foe.
	constexpr float BoltRadius(float radius, bool guided)
	{
		return (radius + .57f) * (guided ? 1.2f : 1.f);
	}
	template<class Point>
	float ClosestFraction(const Point& start, const Point& span, const Point& center)
	{
		const float length2 = span.SqrLength();
		return length2 > .0001f ? std::clamp((center-start).Dot(span)/length2, 0.f, 1.f) : 0.f;
	}

	constexpr bool IsDeployment(std::string_view id)
	{
		return id == "Arc_Spell_ElinDeployTurret";
	}

	// Gather above the marker before selecting prey. Stagger a group by
	// up to 180 ms, independent of the size of the volley.
	constexpr float Gather(unsigned i, unsigned count)
	{
		return .32f + (count > 1 ? .18f * float(i) / float(count - 1) : 0.f);
	}
	constexpr float Step(float distance, float speed, float dt)
	{
		return std::min(distance, speed * std::max(0.f, dt));
	}
}
