#pragma once

#include <cmath>
#include <initializer_list>
#include <numbers>
#include <cstdint>
#include <string_view>

namespace ARC::Telekinesis::Delivery
{
	enum class Kind : std::uint8_t
	{
		kNone,
		kLift,
		kCrush,
		kThrow,
		kSlam,
		kGyre,
		kPlate,
		kScatter,
		kRestrain
	};

	[[nodiscard]] constexpr Kind Resolve(std::string_view key)
	{
		if (key == "Lift") return Kind::kLift;
		if (key == "Crush") return Kind::kCrush;
		if (key == "Throw") return Kind::kThrow;
		if (key == "Slam") return Kind::kSlam;
		if (key == "Gyre") return Kind::kGyre;
		if (key == "Plate") return Kind::kPlate;
		if (key == "Scatter") return Kind::kScatter;
		if (key == "Restrain") return Kind::kRestrain;
		return Kind::kNone;
	}

	// The collision may already have stopped the projectile. Fall back to the
	// caster-to-impact direction once, never to a later crosshair target.
	template <class Point>
	[[nodiscard]] Point Direction(Point velocity, Point fallback)
	{
		for (auto v : {velocity, fallback}) {
			const float n = std::sqrt(v.x*v.x + v.y*v.y + v.z*v.z);
			if (std::isfinite(n) && n > 0.0001f) return {v.x/n,v.y/n,v.z/n};
		}
		return {0.f,1.f,0.f};
	}

	// All offsets are metres. Actors and props share one formation.
	template <class Point>
	[[nodiscard]] Point Hold(Kind kind, Point center, Point aim, Point pin, float lift,
		float orbit, float phase, std::uint32_t index, std::uint32_t count)
	{
		if (kind == Kind::kRestrain) return pin;
		if (kind == Kind::kCrush) return center;
		if (kind == Kind::kSlam) {
			pin.z -= 1.f;
			return pin;
		}
		center.z += lift;
		if (kind == Kind::kGyre || kind == Kind::kScatter) {
			const float fraction = count ? static_cast<float>(index) / static_cast<float>(count) : 0.f;
			const bool spin = kind == Kind::kGyre;
			const float angle = (spin ? phase : 0.f) + 2.f * std::numbers::pi_v<float> * fraction;
			const float radius = spin ? orbit : 1.f;
			center.x += radius * std::cos(angle);
			center.y += radius * std::sin(angle);
		} else if (kind == Kind::kPlate) {
			auto right = Direction(Point{-aim.y,aim.x,0.f}, Point{1.f,0.f,0.f});
			const float offset = 2.f * static_cast<float>(index) - (static_cast<float>(count) - 1.f);
			center.x += right.x * offset;
			center.y += right.y * offset;
		}
		return center;
	}
}
