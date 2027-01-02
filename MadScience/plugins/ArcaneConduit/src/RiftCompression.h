#pragma once
#include <algorithm>

namespace ARC::RiftCompression
{
	// Riftcaller PRESS: 100 frames at 25 Hz, pulse every ten frames.
	constexpr float duration = 4.0f;
	constexpr float interval = 0.4f;
    // Count elapsed 0.4 s boundaries. Clamp at expiry even on a long frame.
    constexpr int Pulses(float lifetime, float remaining)
    {
        return static_cast<int>((std::clamp(lifetime-remaining,0.f,lifetime)+.00001f)/interval);
    }
    constexpr float Damage(float pressure, bool resisted)
    {
        return 2.f * pressure * (resisted ? 2.f : 1.f);
    }
	constexpr float Radius(float start, float remaining)
	{
		return start * (0.5f + 0.5f * std::clamp(remaining / duration, 0.0f, 1.0f));
	}
	constexpr float Pull(float distance, float radius)
	{
		return distance > radius * 0.6f && distance <= radius ?
			(distance - radius * 0.5f) / interval : 0.0f;
	}
	// Preserve fractional burst strength without rolling for additional hits.
	constexpr float Pressure(unsigned enemies, float start, float radius)
	{
		if (!enemies || radius <= 0.0f || start <= 0.0f) return 0.0f;
		return std::min(6.0f, (1.0f + 0.1f * enemies) * start / radius);
	}
}
