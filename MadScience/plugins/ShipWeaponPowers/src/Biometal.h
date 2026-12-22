#pragma once

#include "PowerTypes.h"
#include "LivingVitals.h"

#include <cstdint>
#include <string_view>
#include <vector>

namespace RE
{
	class TESObjectREFR;
}

namespace SWP::Biometal
{
	[[nodiscard]] Animal::Progression ProgressionOf(const BiometalConfig& cfg);
	// Living-hull growth. Level is the continuous AV; rank is an evolutionary
	// milestone at the configured thresholds (default 5 / 10 / 15 / 20).
	// Organ runtime (pulse, lungs, mantle compile, regen) lives in ShipEntity.

	inline constexpr std::string_view RankName(int a_rank) noexcept
	{
		switch (a_rank) {
		case 2:
			return "Juvenile";
		case 3:
			return "Mature";
		case 4:
			return "Elder";
		case 5:
			return "Ancient";
		default:
			return "Hatchling";
		}
	}

	// Per-level organ metabolism + rank subsystem unlocks.
	struct GrowthFx
	{
		float         heart{ 1.0f };
		float         lungs{ 1.0f };
		float         vascular{ 1.0f };
		float         mantle{ 1.0f };
		float         instabilityCap{ 1.0f };
		float         gland{ 1.0f };
		std::uint32_t extraHexCap{ 1 };
		bool          multiMod{ false };
		bool          riftWeapons{ false };
		bool          chaosWeave{ false };
		bool          shipScale{ false };
	};

	[[nodiscard]] int RankFromLevel(int a_level, const std::vector<int>& a_thresholds);

	[[nodiscard]] int ReadLevel(RE::TESObjectREFR* a_ship, const BiometalConfig& a_cfg);

	[[nodiscard]] int ReadRank(RE::TESObjectREFR* a_ship, const BiometalConfig& a_cfg);

	bool WriteLevel(RE::TESObjectREFR* a_ship, int a_level, const BiometalConfig& a_cfg);

	[[nodiscard]] float XpToNext(int a_level, const BiometalConfig& a_cfg);

	[[nodiscard]] GrowthFx GrowthOf(int a_level, int a_rank, const BiometalConfig& a_cfg);

	// True when the keyword is missing from the load order (gate cannot run).
	[[nodiscard]] bool KeywordResolved(const BiometalConfig& a_cfg);

	[[nodiscard]] bool IsBiometalHull(RE::TESObjectREFR* a_ship, const BiometalConfig& a_cfg);
}
