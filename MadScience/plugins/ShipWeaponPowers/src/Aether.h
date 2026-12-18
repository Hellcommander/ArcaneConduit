#pragma once

#include "PowerTypes.h"

#include <cstdint>
#include <string_view>

namespace SWP::Aether
{
	enum class SpendKind : std::uint8_t
	{
		Spell = 0,
		Idle,
		Cruise,
		Boost,
		Kick,
		Hop,
		RiftDive,
		Repair
	};

	[[nodiscard]] float MaxOf(int a_level, int a_rank, const AetherConfig& a_cfg);

	[[nodiscard]] float Fill(float a_aether, float a_max) noexcept;

	[[nodiscard]] float CurveMul(float a_fill, const AetherConfig& a_cfg) noexcept;

	[[nodiscard]] std::string_view BandName(float a_fill, const AetherConfig& a_cfg) noexcept;

	[[nodiscard]] float HeartPulse(float a_pulseHz, float a_heartHealth, float a_heartGrowth) noexcept;

	[[nodiscard]] float LungOxygen(float a_pressure, float a_lungHealth, const AetherConfig& a_cfg) noexcept;

	// HeartPulse * LungOxygen * (1 - InstabilityFactor) + gland, then curve * ambient.
	[[nodiscard]] float RegenPerSecond(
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
		const AetherConfig& a_cfg);

	[[nodiscard]] float SpellCost(std::uint32_t a_extraHexes, bool a_misfire, const AetherConfig& a_cfg);

	// a_seconds is 1 for one-shot spends (kick / hop / spell / repair).
	[[nodiscard]] float ThrustCost(
		SpendKind           a_kind,
		float               a_seconds,
		float               a_instability,
		const AetherConfig& a_cfg);

	[[nodiscard]] float Absorb(float a_hullTaken, float a_maxAether, const AetherConfig& a_cfg);

	[[nodiscard]] float AmbientMul(bool a_nearRift, bool a_riftOrgan, const AetherConfig& a_cfg) noexcept;

	[[nodiscard]] float ThrustStarveMul(float a_fill, const AetherConfig& a_cfg) noexcept;
}
