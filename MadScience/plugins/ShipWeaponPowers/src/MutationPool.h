#pragma once

#include "Mutagens.h"
#include "NovaDriftOption.h"

#include <algorithm>
#include <cstdint>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace SWP::MutationPool
{
	enum class Tier : std::uint8_t
	{
		Minor = 1,
		Organ = 2,
		Structural = 3,
		Wild = 4,
		Apex = 5
	};

	[[nodiscard]] constexpr int CapacityForLevel(int a_level) noexcept
	{
		if (a_level >= 21) {
			return 25;
		}
		if (a_level >= 16) {
			return 20;
		}
		if (a_level >= 11) {
			return 15;
		}
		if (a_level >= 6) {
			return 10;
		}
		return 5;
	}

	[[nodiscard]] constexpr Tier MaxTierUnlocked(int a_level) noexcept
	{
		if (a_level >= 21) {
			return Tier::Apex;
		}
		if (a_level >= 16) {
			return Tier::Wild;
		}
		if (a_level >= 11) {
			return Tier::Structural;
		}
		if (a_level >= 6) {
			return Tier::Organ;
		}
		return Tier::Minor;
	}

	[[nodiscard]] constexpr int AbilitySlotsForLevel(int a_level) noexcept
	{
		return std::clamp(1 + (std::max(1, a_level) - 1) / 5, 1, 5);
	}

	[[nodiscard]] int CostOfMutagen(int a_mutagenId) noexcept;
	[[nodiscard]] Tier TierOfMutagen(int a_mutagenId) noexcept;
	[[nodiscard]] int CostOfFireBit(std::uint32_t a_bit) noexcept;
	[[nodiscard]] int CostOfChamber(std::string_view a_chamberId) noexcept;
	[[nodiscard]] int CostOfShield(std::string_view a_shieldId) noexcept;

	[[nodiscard]] int LoadOf(
		std::string_view a_chamberId,
		std::uint32_t    a_fireMods,
		std::string_view a_shieldId,
		std::uint64_t    a_wildTissue,
		bool             a_dyingStarUnlocked,
		bool             a_maelstromUnlocked) noexcept;

	[[nodiscard]] float OverloadInstabilityPerSec(int a_load, int a_capacity) noexcept;

	// Body-kit bias for ND BODY niches as biometal fauna (scFauna* heads).
	enum class BodyKit : std::uint8_t
	{
		None = 0,
		Standard,
		Assault,
		Architect,
		Engineer,
		Research,
		Courser,
		Stealth,
		Viper,
		Firefly,
		Hullbreaker,
		Spectre,
		Sentinel,
		Carrier,
		Battery,
		Leviathan,
		Count
	};

	[[nodiscard]] constexpr std::string_view BodyKitName(BodyKit a_kit) noexcept
	{
		switch (a_kit) {
		case BodyKit::Standard:
			return "Standard";
		case BodyKit::Assault:
			return "Assault";
		case BodyKit::Architect:
			return "Architect";
		case BodyKit::Engineer:
			return "Engineer";
		case BodyKit::Research:
			return "Research";
		case BodyKit::Courser:
			return "Courser";
		case BodyKit::Stealth:
			return "Stealth";
		case BodyKit::Viper:
			return "Viper";
		case BodyKit::Firefly:
			return "Firefly";
		case BodyKit::Hullbreaker:
			return "Hullbreaker";
		case BodyKit::Spectre:
			return "Spectre";
		case BodyKit::Sentinel:
			return "Sentinel";
		case BodyKit::Carrier:
			return "Carrier";
		case BodyKit::Battery:
			return "Battery";
		case BodyKit::Leviathan:
			return "Leviathan";
		default:
			return "none";
		}
	}

	// Registry familyLine for a body kit (faunaViper → scFaunaViper via ResolveId).
	// Leviathan stamps the existing TX serpent family, not a new scFauna* head.
	[[nodiscard]] constexpr std::string_view FaunaFamilyOf(BodyKit a_kit) noexcept
	{
		switch (a_kit) {
		case BodyKit::Standard:
			return "faunaStandard";
		case BodyKit::Assault:
			return "faunaAssault";
		case BodyKit::Architect:
			return "faunaArchitect";
		case BodyKit::Engineer:
			return "faunaEngineer";
		case BodyKit::Research:
			return "faunaResearch";
		case BodyKit::Courser:
			return "faunaCourser";
		case BodyKit::Stealth:
			return "faunaStealth";
		case BodyKit::Viper:
			return "faunaViper";
		case BodyKit::Firefly:
			return "faunaFirefly";
		case BodyKit::Hullbreaker:
			return "faunaHullbreaker";
		case BodyKit::Spectre:
			return "faunaSpectre";
		case BodyKit::Sentinel:
			return "faunaSentinel";
		case BodyKit::Carrier:
			return "faunaCarrier";
		case BodyKit::Battery:
			return "faunaBattery";
		case BodyKit::Leviathan:
			return "leviathan";
		default:
			return {};
		}
	}

	[[nodiscard]] BodyKit ParseBodyKit(std::string_view a_name) noexcept;

	struct BodyKitBias
	{
		float thrustMul{ 1.0f };
		float extraHexChance{ 0.0f };
		float mutagenFreq{ 1.0f };
		float cloakBias{ 1.0f };
		float constructBias{ 1.0f };
	};

	[[nodiscard]] BodyKitBias BiasOf(BodyKit a_kit) noexcept;

	// Weight for a pool candidate. Family ndKit + Mesh MaterialID + corruption +
	// bodyKit bias. Zero means skip.
	[[nodiscard]] int WeightOf(
		int              a_mutagenId,
		std::string_view a_ndKit,
		HullMaterial     a_mesh,
		Corruption       a_corruption,
		BodyKit          a_kit) noexcept;

	// 2–4 unlocked-tier candidates, excluding already-expressed IDs.
	[[nodiscard]] std::vector<int> RollCandidates(
		int                  a_level,
		std::string_view    a_ndKit,
		HullMaterial         a_mesh,
		Corruption           a_corruption,
		BodyKit              a_kit,
		std::span<const int> a_expressed,
		std::mt19937&        a_rng);

	[[nodiscard]] int PickWeighted(
		std::span<const int> a_candidates,
		std::string_view     a_ndKit,
		HullMaterial          a_mesh,
		Corruption            a_corruption,
		BodyKit               a_kit,
		std::mt19937&         a_rng);
}
