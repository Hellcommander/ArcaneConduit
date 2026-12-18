#include "Scaling.h"

#include "Config.h"

#include <algorithm>

namespace SWP::Scaling
{
	PowerParams Compute(const StatProfile& a_profile, const ScalingConfig& a_config, bool a_arcane)
	{
		PowerParams out{};

		out.damage = a_config.baseDamage +
		             static_cast<float>(a_profile.pilotLevel) * a_config.pilotLevelDamageScale +
		             static_cast<float>(a_profile.gunnerSkillRank) * a_config.gunnerSkillDamageScale;

		out.radius = a_config.baseRadius +
		             static_cast<float>(a_profile.pilotStarbornRank) * a_config.pilotStarbornRankRadiusScale;

		out.duration = a_config.baseDuration *
		               (a_profile.gunnerHasBonusPerk ? a_config.gunnerPerkDurationScale : 1.0f);

		if (a_arcane) {
			out.damage += static_cast<float>(a_profile.shipLevel) * a_config.shipLevelDamageScale;
			out.radius += static_cast<float>(a_profile.shipRank) * a_config.shipRankRadiusScale;
		}

		return out;
	}

	float CooldownSeconds(
		float                a_base,
		const StatProfile&   a_profile,
		const ScalingConfig& a_config,
		bool                 a_arcane)
	{
		if (!a_arcane || a_base <= 0.0f) {
			return a_base;
		}
		const float frac = 1.0f
			- static_cast<float>(a_profile.shipLevel) * a_config.vascularCooldownPerLevel
			- static_cast<float>(a_profile.shipRank) * a_config.mantleCooldownPerLevel;
		return a_base * std::max(a_config.minCooldownFraction, frac);
	}

	float InstabilityFailPercent(
		const StatProfile&   a_profile,
		const ScalingConfig& a_config,
		bool                 a_arcane)
	{
		if (!a_arcane) {
			return 0.0f;
		}
		const float raw = a_config.baseInstabilityPercent
			- static_cast<float>(a_profile.shipRank) * a_config.instabilityCapPerRank;
		return std::clamp(raw, 0.0f, 100.0f);
	}
}
