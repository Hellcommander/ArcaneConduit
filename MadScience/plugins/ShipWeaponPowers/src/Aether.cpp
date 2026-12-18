#include "Aether.h"

#include <algorithm>
#include <cmath>

namespace SWP::Aether
{
	float MaxOf(int a_level, int a_rank, const AetherConfig& a_cfg)
	{
		const int level = std::max(1, a_level);
		const int rank = std::clamp(a_rank, 1, 5);
		return std::max(
			1.0f,
			a_cfg.maxAether +
				static_cast<float>(level - 1) * a_cfg.maxPerLevel +
				static_cast<float>(rank - 1) * a_cfg.maxPerRank);
	}

	float Fill(float a_aether, float a_max) noexcept
	{
		if (a_max <= 0.0f) {
			return 1.0f;
		}
		return std::clamp(a_aether / a_max, 0.0f, 1.0f);
	}

	float CurveMul(float a_fill, const AetherConfig& a_cfg) noexcept
	{
		const float fill = std::clamp(a_fill, 0.0f, 1.0f);
		if (fill < a_cfg.curveLowUntil) {
			return a_cfg.curveLow;
		}
		if (fill > a_cfg.curveHighFrom) {
			return a_cfg.curveHigh;
		}
		return a_cfg.curveMid;
	}

	std::string_view BandName(float a_fill, const AetherConfig& a_cfg) noexcept
	{
		const float fill = std::clamp(a_fill, 0.0f, 1.0f);
		if (fill < a_cfg.curveLowUntil) {
			return "overdrive";
		}
		if (fill > a_cfg.curveHighFrom) {
			return "saturated";
		}
		return "optimal";
	}

	float HeartPulse(float a_pulseHz, float a_heartHealth, float a_heartGrowth) noexcept
	{
		const float health = std::clamp(a_heartHealth, 0.05f, 1.0f);
		const float growth = std::max(0.25f, a_heartGrowth);
		return std::max(0.0f, a_pulseHz) * health * growth;
	}

	float LungOxygen(float a_pressure, float a_lungHealth, const AetherConfig& a_cfg) noexcept
	{
		const float lungs = std::clamp(a_lungHealth, 0.05f, 1.0f);
		const float pressure = std::clamp(a_pressure, 0.05f, 1.0f);
		return std::max(0.05f, a_cfg.lungOxygenBias + a_cfg.lungOxygenScale * pressure * lungs);
	}

	float RegenPerSecond(
		float               a_pulseHz,
		float               a_heartHealth,
		float               a_heartGrowth,
		float               a_pressure,
		float               a_lungHealth,
		float               a_glandHealth,
		float               a_glandGrowth,
		float               a_instability,
		float               a_fill,
		float               a_ambientMul,
		const AetherConfig& a_cfg)
	{
		const float inst = std::clamp(a_instability, 0.0f, 1.5f);
		const float instFactor = std::clamp(inst * a_cfg.instabilityFactor, 0.0f, 0.92f);
		const float heart = HeartPulse(a_pulseHz, a_heartHealth, a_heartGrowth);
		const float lungs = LungOxygen(a_pressure, a_lungHealth, a_cfg);
		const float gland = a_cfg.glandPassive *
			std::clamp(a_glandHealth, 0.05f, 1.0f) *
			std::max(0.25f, a_glandGrowth) *
			(1.0f - inst * 0.55f);
		const float core = a_cfg.regenBase * heart * lungs * (1.0f - instFactor) + std::max(0.0f, gland);
		return std::max(0.0f, core * CurveMul(a_fill, a_cfg) * std::max(0.25f, a_ambientMul));
	}

	float SpellCost(std::uint32_t a_extraHexes, bool a_misfire, const AetherConfig& a_cfg)
	{
		const float cost = a_cfg.spellCost + static_cast<float>(a_extraHexes) * a_cfg.spellCostPerHex;
		return std::max(0.0f, a_misfire ? cost * a_cfg.misfireRefund : cost);
	}

	float ThrustCost(SpendKind a_kind, float a_seconds, float a_instability, const AetherConfig& a_cfg)
	{
		float rate = 0.0f;
		switch (a_kind) {
		case SpendKind::Idle:
			rate = a_cfg.idleCost;
			break;
		case SpendKind::Cruise:
			rate = a_cfg.cruiseCost;
			break;
		case SpendKind::Boost:
			rate = a_cfg.boostCost;
			break;
		case SpendKind::Kick:
			rate = a_cfg.kickCost;
			break;
		case SpendKind::Hop:
			rate = a_cfg.hopCost;
			break;
		case SpendKind::RiftDive:
			rate = a_cfg.riftDiveCost;
			break;
		case SpendKind::Repair:
			rate = a_cfg.repairCost;
			break;
		case SpendKind::Spell:
			rate = a_cfg.spellCost;
			break;
		}
		const float seconds = std::max(0.0f, a_seconds);
		const float instMul = 1.0f + std::max(0.0f, a_instability) * a_cfg.thrustCostInstability;
		return std::max(0.0f, rate * seconds * instMul);
	}

	float Absorb(float a_hullTaken, float a_maxAether, const AetherConfig& a_cfg)
	{
		if (a_hullTaken <= 0.0f || a_maxAether <= 0.0f) {
			return 0.0f;
		}
		const float raw = a_hullTaken * a_maxAether * a_cfg.absorbFraction;
		return std::clamp(raw, 0.0f, std::max(0.0f, a_cfg.absorbMaxPerHit));
	}

	float AmbientMul(bool a_nearRift, bool a_riftOrgan, const AetherConfig& a_cfg) noexcept
	{
		if (!a_nearRift && !a_riftOrgan) {
			return 1.0f;
		}
		return std::max(1.0f, a_cfg.riftAmbient);
	}

	float ThrustStarveMul(float a_fill, const AetherConfig& a_cfg) noexcept
	{
		const float fill = std::clamp(a_fill, 0.0f, 1.0f);
		const float starveAt = std::max(0.01f, a_cfg.starveAt);
		if (fill >= starveAt) {
			return 1.0f;
		}
		const float t = fill / starveAt;
		return std::clamp(
			a_cfg.starveThrustMul + (1.0f - a_cfg.starveThrustMul) * t,
			0.05f,
			1.0f);
	}
}
