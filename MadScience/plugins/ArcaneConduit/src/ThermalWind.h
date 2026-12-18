#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace ARC::ThermalWind
{
	// Positions and radii use Flight's legacy scale. Output is m/s.
	struct Vec { float x{}, y{}, z{}; };
	struct Source { Vec pos; float reach, strength, life; };
	class Field
	{
		static constexpr float duration = 0.32f;
		std::array<Source, 48> drafts{};
		std::array<Source, 24> waves{}, pending{};
		std::size_t nd{}, nw{}, np{};
		static bool Valid(Vec p, float r) noexcept
		{
			return r > 0.f && std::isfinite(r) && std::isfinite(p.x) &&
				std::isfinite(p.y) && std::isfinite(p.z);
		}
	public:
		void Heat(Vec p, float radius, float deltaC) noexcept
		{
			if (!Valid(p,radius) || !std::isfinite(deltaC) || std::abs(deltaC) < 1.f) return;
			// Radius scales with the cube root of volume.
			const float r = std::min(radius, 140.f);
			const float lift = std::clamp(deltaC * r / 3500.f, -3.f, 3.f);
			Source s{p, 70.f + 3.f*r, lift, 0.f};
			if (nd < drafts.size()) drafts[nd++] = s;
			else {
				auto weak = std::min_element(drafts.begin(), drafts.end(),
					[](const Source& a, const Source& b) { return std::abs(a.strength) < std::abs(b.strength); });
				if (std::abs(weak->strength) < std::abs(lift)) *weak = s;
			}
		}

		void Pulse(Vec p, float radius, bool inward) noexcept
		{
			if (!Valid(p,radius) || np == pending.size()) return;
			const float r = std::min(radius,140.f);
			pending[np++] = {p, 70.f + 4.f*r, (inward ? -1.f : 1.f)*std::min(4.f,r/18.f), duration};
		}

		// Commit once after all consumers. Splits never kick later siblings
		// more than earlier ones in the same simulation pass.
		void Advance(float dt) noexcept
		{
			if (!(dt > 0.f) || !std::isfinite(dt)) return;
			nd = 0;
			std::size_t kept = 0;
			for (std::size_t i=0; i<nw; ++i) {
				auto w = waves[i];
				w.life -= dt;
				if (w.life > 0.f) waves[kept++] = w;
			}
			nw = kept;
			for (std::size_t i=0; i<np; ++i) {
				if (nw == waves.size()) {
					std::move(waves.begin()+1,waves.end(),waves.begin());
					--nw;
				}
				waves[nw++] = pending[i];
			}
			np = 0;
		}

		Vec Sample(Vec p, float density) const noexcept
		{
			Vec v{};
			if (!(density > 0.f) || !std::isfinite(density) || !Valid(p,1.f)) return v;
			for (std::size_t i=0; i<nd+nw; ++i) {
				const bool radial = i>=nd;
				const auto& s = radial ? waves[i-nd] : drafts[i];
				const float x=p.x-s.pos.x, y=p.y-s.pos.y, z=p.z-s.pos.z;
				const float d2=x*x+y*y+z*z;
				if (d2 >= s.reach*s.reach || d2 < 1e-6f) continue;
				const float f = 1.f-d2/(s.reach*s.reach);
				if (!radial) v.z += s.strength*f*f;
				else {
					const float a=s.strength*f*f*(s.life/duration)/std::sqrt(d2);
					v.x+=a*x; v.y+=a*y; v.z+=a*z;
				}
			}
			const float scale=std::min(std::clamp(density/1.225f,0.f,1.5f),
				5.f/std::sqrt(std::max(1e-6f,v.x*v.x+v.y*v.y+v.z*v.z)));
			return {v.x*scale,v.y*scale,v.z*scale};
		}
	};
}

