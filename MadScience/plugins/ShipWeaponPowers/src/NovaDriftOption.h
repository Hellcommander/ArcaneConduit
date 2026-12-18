#pragma once

#include "Organs.h"
#include "PowerTypes.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace SWP::NovaDriftOption
{
	enum class Kind : std::uint8_t
	{
		Unknown = 0,
		Chamber,
		Shield,
		FireMod,
		WildMod,
		Ship
	};

	namespace Fire
	{
		constexpr std::uint32_t Split = 1u << 0;
		constexpr std::uint32_t Pierce = 1u << 1;
		constexpr std::uint32_t Ricochet = 1u << 2;
		constexpr std::uint32_t Volley = 1u << 3;
		constexpr std::uint32_t RapidFire = 1u << 4;
		constexpr std::uint32_t Salvo = 1u << 5;
		constexpr std::uint32_t Grenade = 1u << 6;
		constexpr std::uint32_t Homing = 1u << 7;
		constexpr std::uint32_t Orbit = 1u << 8;
		constexpr std::uint32_t Fragmentation = 1u << 9;
		constexpr std::uint32_t Overload = 1u << 10;
		constexpr std::uint32_t Barrage = 1u << 11;
		constexpr std::uint32_t Spectral = 1u << 12;
		constexpr std::uint32_t Warp = 1u << 13;
		constexpr std::uint32_t BlastRadius = 1u << 14;
		constexpr std::uint32_t Charged = 1u << 15;
		constexpr std::uint32_t Splinter = 1u << 16;
		constexpr std::uint32_t Payload = 1u << 17;
		constexpr std::uint32_t Rupture = 1u << 18;
		constexpr std::uint32_t Propulsive = 1u << 19;
	}

	struct MantleContext
	{
		HullMaterial mantle{ HullMaterial::PlasmaThread };
		HullMaterial heart{ HullMaterial::LiquidIron };
		Corruption   corruption{ Corruption::None };
		float        pulseHz{ 1.15f };
		float        instability{ 0.0f };
		float        pressure{ 0.55f };
		int          rank{ 1 };
		float        salvoStock{ 0.0f };
	};

	struct ShieldPatternFx
	{
		float            maxMul{ 1.0f };
		float            regenMul{ 1.0f };
		float            takenMul{ 1.0f };
		float            phaseChance{ 0.0f };
		float            instabilitySens{ 1.0f };
		float            auraScale{ 0.0f };
		float            absorbHeal{ 0.0f };
		bool             thermalHeat{ false };
		bool             siphon{ false };
		bool             halo{ false };
		bool             explosive{ false };
		std::string_view label{};
	};

	void Load(const NovaDriftOptionConfig& a_cfg);

	[[nodiscard]] bool Enabled() noexcept;

	[[nodiscard]] std::string ResolveAsset(std::string_view a_id);
	[[nodiscard]] Kind       Classify(std::string_view a_id);
	[[nodiscard]] int        MutagenOf(std::string_view a_id);
	[[nodiscard]] std::uint32_t FireBitOf(std::string_view a_id);

	[[nodiscard]] std::string_view DefaultChamber();
	[[nodiscard]] std::string_view ChamberOfMutagen(int a_id);
	[[nodiscard]] std::string_view ShieldOfMutagen(int a_id);
	[[nodiscard]] std::uint32_t   FireBitOfMutagen(int a_id);

	void Apply(ShotCompile& a_shot, std::string_view a_chamberId, std::uint32_t a_fireMods);
	void Apply(ShotCompile& a_shot, std::string_view a_chamberId, std::uint32_t a_fireMods, const MantleContext& a_ctx);

	[[nodiscard]] ShieldPatternFx ShieldOf(
		std::string_view a_shieldId,
		HullMaterial      a_mesh,
		float             a_instability);

	[[nodiscard]] std::string Describe(std::string_view a_chamberId, std::uint32_t a_fireMods);
	[[nodiscard]] std::string DescribeKit(
		std::string_view a_chamberId,
		std::uint32_t    a_fireMods,
		std::string_view a_shieldId);
}
