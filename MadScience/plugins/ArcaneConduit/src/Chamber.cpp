#include "Chamber.h"

#include "Config.h"

#include <algorithm>
#include <cmath>

namespace ARC::Chamber
{
	namespace
	{
		constexpr float kPi = 3.14159265f;

		[[nodiscard]] float FitPackedRadius(
			std::uint32_t a_count,
			float         a_bore,
			float         a_wallClear,
			float         a_gap) noexcept
		{
			const float budget = std::max(4.0f, a_bore - a_wallClear);
			if (a_count <= 1) {
				// Wide single still has to fit the bore with wall clearance.
				return budget * 0.92f;
			}
			const float s = std::sin(kPi / static_cast<float>(a_count));
			if (s <= 1e-4f) {
				return budget * 0.5f;
			}
			// packRing = (r + gap/2) / sin(π/n)
			// packRing + r <= budget
			const float numer = budget - (a_gap * 0.5f) / s;
			const float denom = (1.0f / s) + 1.0f;
			return std::clamp(numer / denom, 3.0f, budget * 0.92f);
		}
	}

	bool Needed(std::uint32_t a_count, float a_sizeMult) noexcept
	{
		if (!Config::Get().ChamberEnabled()) {
			return false;
		}
		return a_count > 1 || a_sizeMult > Config::Get().ChamberWideThreshold();
	}

	Plan Make(std::uint32_t a_count, float a_sizeMult, float a_baseRadius) noexcept
	{
		Plan plan;
		const auto& cfg = Config::Get();
		const std::uint32_t n = std::max<std::uint32_t>(1, a_count);
		const float sizeM = std::max(0.2f, a_sizeMult);
		if (!Needed(n, sizeM)) {
			plan.fullRadius = a_baseRadius * sizeM;
			plan.packedRadius = plan.fullRadius;
			plan.fullScale = sizeM;
			plan.startScale = sizeM;
			return plan;
		}

		plan.active = true;
		plan.boreRadius = std::max(8.0f, cfg.ChamberBoreRadius());
		plan.fullRadius = std::max(4.0f, a_baseRadius * sizeM);
		plan.growDistance = std::max(40.0f, cfg.ChamberGrowDistance());
		plan.fullScale = sizeM;

		const float wall = std::max(1.0f, cfg.ChamberWallClearance());
		const float gap = std::max(1.0f, cfg.ChamberGap());
		plan.packedRadius = FitPackedRadius(n, plan.boreRadius, wall, gap);
		// Never leave the chamber larger than the exit size.
		plan.packedRadius = std::min(plan.packedRadius, plan.fullRadius);

		if (n <= 1) {
			plan.packRing = 0.0f;
		} else {
			const float s = std::sin(kPi / static_cast<float>(n));
			plan.packRing = (plan.packedRadius + gap * 0.5f) / std::max(s, 1e-4f);
			const float maxRing = plan.boreRadius - wall - plan.packedRadius;
			plan.packRing = std::min(plan.packRing, std::max(0.0f, maxRing));
		}

		// Visual scale for gun PROJs: packed / full, floored so they stay visible.
		const float ratio = plan.fullRadius > 1e-3f ?
			(plan.packedRadius / plan.fullRadius) :
			cfg.ChamberMinScale();
		plan.startScale = std::clamp(
			sizeM * ratio,
			cfg.ChamberMinScale(),
			sizeM);

		return plan;
	}

	RE::NiPoint3 PackOffset(
		std::uint32_t       a_index,
		std::uint32_t       a_count,
		float               a_packRing,
		const RE::NiPoint3& a_axisU,
		const RE::NiPoint3& a_axisV) noexcept
	{
		if (a_count <= 1 || a_packRing <= 1e-4f) {
			return {};
		}
		const float angle =
			(kPi * 2.0f * static_cast<float>(a_index)) / static_cast<float>(a_count);
		return (a_axisU * std::cos(angle) + a_axisV * std::sin(angle)) * a_packRing;
	}

	float Grow01(float a_travelled, float a_growDistance) noexcept
	{
		if (a_growDistance <= 1e-3f) {
			return 1.0f;
		}
		return std::clamp(a_travelled / a_growDistance, 0.0f, 1.0f);
	}

	float Lerp(float a_a, float a_b, float a_t) noexcept
	{
		return a_a + (a_b - a_a) * std::clamp(a_t, 0.0f, 1.0f);
	}

	void Axes(const RE::NiPoint3& a_dir, RE::NiPoint3& a_u, RE::NiPoint3& a_v) noexcept
	{
		const RE::NiPoint3 worldUp{ 0.0f, 0.0f, 1.0f };
		a_u = RE::NiPoint3{
			(a_dir.y * worldUp.z) - (a_dir.z * worldUp.y),
			(a_dir.z * worldUp.x) - (a_dir.x * worldUp.z),
			(a_dir.x * worldUp.y) - (a_dir.y * worldUp.x)
		};
		if (a_u.Unitize() <= 0.0f) {
			const RE::NiPoint3 worldX{ 1.0f, 0.0f, 0.0f };
			a_u = RE::NiPoint3{
				(a_dir.y * worldX.z) - (a_dir.z * worldX.y),
				(a_dir.z * worldX.x) - (a_dir.x * worldX.z),
				(a_dir.x * worldX.y) - (a_dir.y * worldX.x)
			};
			(void)a_u.Unitize();
		}
		a_v = RE::NiPoint3{
			(a_dir.y * a_u.z) - (a_dir.z * a_u.y),
			(a_dir.z * a_u.x) - (a_dir.x * a_u.z),
			(a_dir.x * a_u.y) - (a_dir.y * a_u.x)
		};
		(void)a_v.Unitize();
	}
}
