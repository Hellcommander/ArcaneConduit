#pragma once
#include "WeaveSpatial.h"
#include <array>
#include <cstdint>

namespace ARC::WeaveMesh
{
	using namespace WeaveSpatial;
	using Face = std::array<unsigned,3>;
	inline Point Cross(Point a, Point b)
	{
		return { a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x };
	}

	// A closed, convex surface with stable correspondence between samples.
	// The centre must be strictly inside. Normals may be wound either way.
	template<std::size_t N>
	struct Hull
	{
		Point center;
		std::array<Point,N> vertices;
	};

	// Clip the moving sample against each triangle's supporting half-space.
	// Exact for linearly translating faces with fixed normals, including
	// uniform growth. A rotating/deforming face needs another narrow phase.
	template<std::size_t N, std::size_t F>
	Interval Clip(const Hull<N>& a, const Hull<N>& b, const std::array<Face,F>& faces,
		Track sample, double limit = 1)
	{
		if (!(limit >= 0 && limit <= 1) || sample.start.radius != 0 || sample.end.radius != 0 ||
			F < 4 || N < 4) return {};
		double enter = 0, leave = limit;
		for (auto face : faces) {
			const auto [i,j,k] = face;
			if (i >= N || j >= N || k >= N) return {};
			const auto& v = a.vertices;
			const auto& w = b.vertices;
			auto normal = Cross(v[j]-v[i], v[k]-v[i]);
			const double len = std::sqrt(normal.Dot(normal));
			if (!(len > 1e-10 && std::isfinite(len))) return {};
			normal = normal*(1/len);
			if (normal.Dot(a.center-v[i]) > 0) normal = normal*(-1);
			const auto next = Cross(w[j]-w[i],w[k]-w[i]);
			if (!(std::abs(normal.Dot(next)) > 1e-10 &&
				std::abs(normal.Dot(w[j]-w[i])) < 1e-8 && std::abs(normal.Dot(w[k]-w[i])) < 1e-8 &&
				normal.Dot(a.center-v[i]) < 0 && normal.Dot(b.center-w[i]) < 0)) return {};
			const double x = normal.Dot(sample.start.center-v[i]);
			const double y = normal.Dot(sample.end.center-w[i]);
			if (!std::isfinite(x) || !std::isfinite(y)) return {};
			if (x > 0 && y > 0) enter = 2;
			else if (x > 0) enter = std::max(enter,x/(x-y));
			else if (y > 0) leave = std::min(leave,x/(x-y));
		}
		return enter <= leave ? Interval{Result::Contact,enter,leave} : Interval{Result::Clear};
	}

	// Two pointed ends and a four-vertex girdle. The emitting and colliding
	// parts of the flame consume exactly the same six evaluated positions.
	inline constexpr std::array<Face,8> flameFaces{{
		{0,2,3},{0,3,4},{0,4,5},{0,5,2},
		{1,3,2},{1,4,3},{1,5,4},{1,2,5}
	}};
	struct Basis
	{
		Point forward, right, up;
		Hull<6> Evaluate(Sphere lobe) const
		{
			const auto c = lobe.center;
			const auto r = right*lobe.radius, u = up*lobe.radius, f = forward*lobe.radius;
			return {c,{c+f*1.5,c-f*2.5,c+r,c+u,c-r,c-u}};
		}
	};
	struct Lobe
	{
		Hull<6> before, after;
		Interval Contact(Track sample, double until) const
		{
			return Clip(before,after,flameFaces,sample,until);
		}
	};
}
