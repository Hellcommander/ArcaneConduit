#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace ARC::Horror::Delivery
{
	enum class Kind : std::uint8_t
	{
		kNone,
		kTendril,
		kMaw,
		kEye,
		kMass,
		kWeave,
		kWraith,
		kSeed,
		kFlesh,
		kRift,
		kParasite,
		kFlytrap
	};

	[[nodiscard]] constexpr Kind Resolve(std::string_view key)
	{
		if (key == "Tendril") return Kind::kTendril;
		if (key == "Maw") return Kind::kMaw;
		if (key == "Eye") return Kind::kEye;
		if (key == "Mass") return Kind::kMass;
		if (key == "Weave") return Kind::kWeave;
		if (key == "Wraith") return Kind::kWraith;
		if (key == "Seed") return Kind::kSeed;
		if (key == "Flesh") return Kind::kFlesh;
		if (key == "Rift") return Kind::kRift;
		if (key == "Parasite") return Kind::kParasite;
		if (key == "Flytrap") return Kind::kFlytrap;
		return Kind::kNone;
	}

	// End the trail at the collision. A stopped or vertical shot uses the
	// horizontal caster-to-hit vector instead of querying the current aim.
	template <class Point>
	[[nodiscard]] Point TrailStart(Point hit, Point velocity, Point caster, float length)
	{
		float n = std::hypot(velocity.x, velocity.y);
		if (!std::isfinite(n) || n < .001f) {
			velocity.x = hit.x - caster.x;
			velocity.y = hit.y - caster.y;
			n = std::hypot(velocity.x, velocity.y);
		}
		if (!std::isfinite(n) || n < .001f) return {hit.x,hit.y-length,hit.z};
		return {hit.x-velocity.x/n*length, hit.y-velocity.y/n*length, hit.z};
	}

	// Reserve the final tenth of short casts for the post-digest hold.
	[[nodiscard]] constexpr float PhaseRate(float duration, float phases)
	{
		return duration > 0.f ? std::max(1.f, phases / (.9f * duration)) : 1.f;
	}

	[[nodiscard]] constexpr float Advance(float distance, float speed, float seconds)
	{
		return std::min(distance, speed * seconds);
	}
}
