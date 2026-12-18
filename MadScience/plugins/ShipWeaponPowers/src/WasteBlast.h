#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace SWP::WasteBlast
{
	struct Meter
	{
		int percent{};
		float remaining{};
		float retry{};
		float pending{};
		int ticket{};
		bool warned{};
		bool needsAim{};
		bool notifyAim{};

		// References and pending VM requests are only valid in the flight
		// in which they were selected. Keep the energy, never the old shot.
		bool Interrupted(bool tracking) const
		{
			return Full() && (needsAim || tracking || remaining <= 0 || pending > 0 || retry > 0);
		}
		void Interrupt(bool tracking)
		{
			if (!Interrupted(tracking)) return;
			needsAim = true;
			notifyAim = true;
			pending = retry = 0;
			ticket = 0;
		}
		void Retarget()
		{
			needsAim = notifyAim = warned = false;
			pending = retry = 0;
			ticket = 0;
		}

		bool Full() const { return percent == 100; }
		void Feed(int points)
		{
			if (Full() || points <= 0) return;
			percent = std::min(100, percent + points);
			if (Full()) remaining = 10.0f;
		}
		void Restore(int value, float time, bool interrupted = false)
		{
			*this = {};
			percent = std::clamp(value, 0, 100);
			if (Full()) {
				remaining = std::isfinite(time) ? std::clamp(time, 0.0f, 10.0f) : 0.0f;
				Interrupt(interrupted);
			}
		}
		bool Tick(float seconds, bool manual)
		{
			if (!Full() || needsAim) return false;
			remaining = std::max(0.0f, remaining - seconds);
			pending = std::max(0.0f, pending - seconds);
			retry = std::max(0.0f, retry - seconds);
			return pending == 0.0f && (manual || (remaining == 0.0f && retry == 0.0f));
		}
		void Request(int key) { ticket = key; pending = 2.0f; }
		bool Matches(int key) const { return Full() && !needsAim && pending > 0 && key == ticket; }
		void Hold() { pending = 0; retry = 0.75f; }
		void Fire() { *this = {}; }
	};

	constexpr float Range = 2500.0f;
	constexpr float Splash = 120.0f;
	struct Point
	{
		float x, y, z;
		Point operator-(Point b) const { return { x-b.x, y-b.y, z-b.z }; }
		Point operator+(Point b) const { return { x+b.x, y+b.y, z+b.z }; }
		Point operator*(float t) const { return { x*t, y*t, z*t }; }
		float Dot(Point b) const { return x*b.x + y*b.y + z*b.z; }
		float Square() const { return Dot(*this); }
		bool Finite() const { return std::isfinite(x) && std::isfinite(y) && std::isfinite(z); }
	};
	struct Contact
	{
		Point position;
		bool hostile;
		std::uint32_t id{};
	};
	struct Solution
	{
		bool safe{};
		Point impact{};
		std::uint32_t target{};
	};

	// Once a shot has been held, track its intended victim instead of
	// silently switching to the next ship crossing the reticle.
	inline Solution Aim(Point origin, Point eye, Point direction, const std::vector<Contact>& contacts,
		std::uint32_t locked = 0)
	{
		if (!origin.Finite() || !eye.Finite() || !direction.Finite() ||
			std::abs(direction.Square()-1.0f) > 0.01f) return {};
		const Point cameraOffset = eye - origin;
		const float forward = cameraOffset.Dot(direction);
		const float lateral2 = (cameraOffset - direction * forward).Square();
		if (lateral2 >= Range * Range) return {};
		// The limit is measured from the hull even in third-person view.
		float closest = std::sqrt(Range * Range - lateral2) - forward;
		if (!(closest > 0)) return {};
		Point impact = eye + direction * closest;
		std::uint32_t target = 0;
		for (const auto& c : contacts) {
			if (!c.position.Finite()) return {};
			if (!c.hostile) continue;
			if (locked) {
				if (c.id != locked) continue;
				const auto delta = c.position - origin;
				const float depth = delta.Dot(direction);
				// Never swing a delayed shot behind the pilot or across the sky.
				if (depth <= 0 || depth*depth < 0.75f * delta.Square() ||
					delta.Square() > Range*Range) return {};
				target = locked;
				impact = c.position;
				continue;
			}
			const Point relative = c.position - eye;
			const float depth = relative.Dot(direction);
			if (depth <= 0.0f || depth > closest) continue;
			const float tolerance = 35.0f + depth * 0.008f;
			if ((relative - direction * depth).Square() <= tolerance * tolerance) {
				closest = depth;
				impact = eye + direction * depth;
				target = c.id;
			}
		}
		if (locked && !target) return {};
		const auto path = impact - origin;
		if (path.Square() < Splash*Splash || path.Dot(direction) <= 0) return {};
		for (const auto& c : contacts) {
			if (c.hostile) continue;
			const auto offset = c.position - origin;
			const float along = std::clamp(offset.Dot(path) / path.Square(), 0.0f, 1.0f);
			if ((offset - path * along).Square() <= 90.0f * 90.0f ||
				(c.position - impact).Square() <= (Splash + 80.0f) * (Splash + 80.0f))
				return { false, impact, target };
		}
		return { true, impact, target };
	}

	inline bool Obstructed(float distance, float hitDistance)
	{
		// Allow the target hull itself to occupy the last 65 metres.
		return !std::isfinite(hitDistance) || hitDistance < 0 || hitDistance + 65.0f < distance;
	}
}
