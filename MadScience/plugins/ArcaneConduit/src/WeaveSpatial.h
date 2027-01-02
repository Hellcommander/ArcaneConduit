#pragma once

#include <algorithm>
#include <cmath>

namespace ARC::WeaveSpatial
{
	struct Point
	{
		double x{}, y{}, z{};
		Point operator+(Point b) const { return { x+b.x, y+b.y, z+b.z }; }
		Point operator-(Point b) const { return { x-b.x, y-b.y, z-b.z }; }
		Point operator*(double k) const { return { x*k, y*k, z*k }; }
		double Dot(Point b) const { return x*b.x + y*b.y + z*b.z; }
	};

	struct Sphere { Point center; double radius{}; };
	struct Track { Sphere start, end; };
	enum class Result { Unknown, Clear, Contact };
	struct Interval
	{
		Result result{};
		double enter{}, leave{};
		bool Hit() const { return result == Result::Contact; }
	};

	// Linear interpolation of both evaluated centres and radii on a shared clock.
	// Fractions are relative to the full step even for a clipped active window.
	inline Interval Sweep(Track a, Track b, double begin = 0, double end = 1)
	{
		if (!(0 <= begin && begin <= end && end <= 1)) return {};
		for (auto r : { a.start.radius, a.end.radius, b.start.radius, b.end.radius })
			if (!(r >= 0 && std::isfinite(r))) return {};
		const Point p = a.start.center - b.start.center;
		const Point v = a.end.center - b.end.center - p;
		const double r = a.start.radius + b.start.radius;
		const double dr = a.end.radius + b.end.radius - r;
		// |p + vt|² - (r + dr t)² <= 0. Nonnegative radii guarantee a
		// single connected overlap, including when growth outruns translation.
		const double A = v.Dot(v) - dr*dr;
		const double B = p.Dot(v) - r*dr;
		const double C = p.Dot(p) - r*r;
		const double disc = std::fma(-A, C, B*B);
		if (!std::isfinite(disc)) return {};
		constexpr Interval miss{ Result::Clear };
		if (A == 0) {
			if (B == 0 && C > 0) return miss;
			if (B > 0) end = std::min(end, -C/(2*B));
			if (B < 0) begin = std::max(begin, -C/(2*B));
		} else if (disc < 0) {
			if (A > 0) return miss;
		} else {
			const double q = -B - std::copysign(std::sqrt(disc), B);
			const double x = q/A, y = q == 0 ? x : C/q;
			const double lo = std::min(x,y), hi = std::max(x,y);
			if (A > 0) {
				begin = std::max(begin, lo);
				end = std::min(end, hi);
			} else if (dr > 0) {
				begin = std::max(begin, hi);
			} else {
				end = std::min(end, lo);
			}
		}
		return begin <= end ? Interval{ Result::Contact, begin, end } : miss;
	}

	// Same coarse centre as LiveProjectile::SweepFlight, in metres.
	// Expand broad-phase queries by this amount when collecting by actor origin.
	constexpr float torsoOffset = 0.85f;
	template<class Vec>
	Vec Torso(Vec origin)
	{
		origin.z += torsoOffset;
		return origin;
	}

	enum class Check { Unknown, ValidHit, ValidMiss, Phantom, Missed, WrongTime };

	// Diagnostic only. Independently find the closest point, then bisect the
	// descending distance curve rather than reusing the sweep quadratic.
	template<class Vec>
	Check Validate(const Vec& point, const Vec& from, const Vec& to, double r, Interval event)
	{
		if (event.result == Result::Unknown || !(r >= 0 && std::isfinite(r))) return Check::Unknown;
		const auto a = Point{from.x,from.y,from.z} - Point{point.x,point.y,point.z};
		const auto v = Point{to.x,to.y,to.z} - Point{from.x,from.y,from.z};
		const double vv = v.Dot(v);
		if (!std::isfinite(vv) || !std::isfinite(a.Dot(a))) return Check::Unknown;
		double lo = 0, hi = vv ? std::clamp(-a.Dot(v)/vv, 0.0, 1.0) : 0;
		auto distance = [&](double t) {
			const auto p = a + v*t;
			return std::hypot(p.x,p.y,p.z);
		};
		if (distance(hi) > r+1e-8) return event.Hit() ? Check::Phantom : Check::ValidMiss;
		if (!event.Hit()) return distance(hi) < r-1e-8 ? Check::Missed : Check::Unknown;
		for (int i=0; i<24; ++i) {
			const double mid = (lo+hi)*0.5;
			if (distance(mid) <= r) hi = mid;
			else lo = mid;
		}
		return std::abs(hi-event.enter) <= 1e-6 ? Check::ValidHit : Check::WrongTime;
	}

	template<class Vec>
	Interval AgainstPoint(const Vec& p, const Vec& from, const Vec& to, double r0, double r1)
	{
		const Sphere target{ { p.x, p.y, p.z }, 0 };
		return Sweep({ { { from.x, from.y, from.z }, r0 }, { { to.x, to.y, to.z }, r1 } },
			{ target, target });
	}

	// Segment index + local entry orders a jagged path without assuming equal
	// segment lengths. Only the first occupied segment can spend a hit.
	template<class Vec, class Path>
	double PathEntry(const Vec& p, const Path& path, double radius)
	{
		for (std::size_t i = 1; i < path.size(); ++i) {
			const auto w = AgainstPoint(p, path[i-1], path[i], radius, radius);
			if (w.result == Result::Unknown) return -1;
			if (w.Hit()) return static_cast<double>(i-1) + w.enter;
		}
		return -1;
	}

	// A forward cone moving along its own axis. Clip by radial range,
	// then by the axial distance required to include the lateral offset.
	template<class Vec>
	Interval Cone(const Vec& p, const Vec& from, const Vec& to, const Vec& axis,
		double range, double cosine, double finalRange = -1)
	{
		const auto radial = AgainstPoint(p, from, to, range, finalRange<0 ? range : finalRange);
		if (!radial.Hit()) return radial;
		const Point d{ axis.x, axis.y, axis.z };
		const double length = std::sqrt(d.Dot(d));
		if (!(length > 0 && std::isfinite(length) && cosine > -1 && cosine < 1)) return {};
		const auto unit = d*(1/length);
		const auto v = Point{p.x,p.y,p.z} - Point{from.x,from.y,from.z};
		const double axial = v.Dot(unit);
		const auto side = v - unit*axial;
		const double minimum = cosine*std::sqrt(side.Dot(side)/(1-cosine*cosine));
		const auto span = Point{to.x,to.y,to.z} - Point{from.x,from.y,from.z};
		const double travel = span.Dot(unit);
		if (travel < 0) return {};
		if (axial < minimum) return { Result::Clear };
		const double stop = travel > 0 ? std::min(radial.leave, (axial-minimum)/travel) : radial.leave;
		return stop > radial.enter ? Interval{ Result::Contact, radial.enter, stop } : Interval{ Result::Clear };
	}

	// Only hold form IDs between candidate collection and ordered effect delivery.
	struct Contact
	{
		double time;
		unsigned int id;
		bool operator<(const Contact& other) const
		{
			return time == other.time ? id < other.id : time < other.time;
		}
	};
}
