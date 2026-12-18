#pragma once
#include "MaterialThermalCore.h"
#include "../../FluidProbe/src/MaterialCatalog.h"
#include "../../FluidProbe/src/EmitQueue.h"

namespace ARC::MaterialThermal
{
	inline constexpr auto iceId = static_cast<std::uint32_t>(FLP::Emit::Material::Ice);
	inline constexpr auto waterId = static_cast<std::uint32_t>(FLP::Emit::Material::Water);

	// OpenStax Chemistry 2e Table 5.1, J/(g K). Flight mass is relative:
	// one mass unit behaves as one gram for heat exchange, not Havok mass.
	inline constexpr float SpecificHeat(std::uint32_t id) noexcept
	{
		using M = FLP::Emit::Material;
		using namespace FLP::Catalog;
		switch (id) {
		case waterId: return 4.184f;
		case static_cast<std::uint32_t>(M::Mist): return 1.864f;
		case iceId: case WorldId::Snow: return 2.093f;
		case WorldId::Ethanol: return 2.376f;
		case WorldId::Aluminum: case ElementId::Slot(13): return 0.897f;
		case WorldId::Lead: case ElementId::Slot(82): return 0.130f;
		case static_cast<std::uint32_t>(M::Iron): case ElementId::Slot(26): return 0.449f;
		case static_cast<std::uint32_t>(M::Copper): case ElementId::Slot(29): return 0.385f;
		case static_cast<std::uint32_t>(M::Gold): case ElementId::Slot(79): return 0.129f;
		case ElementId::Slot(14): return 0.712f;
		default: return 0.75f; // legacy coefficient for uncharacterized materials
		}
	}

	inline float LaunchTemperature(std::uint32_t id, const FLP::Catalog::Def& d, float ambient) noexcept
	{
		if (d.meltC >= FLP::Catalog::kNoTemp || !std::isfinite(d.meltC)) return ambient;
		if (id == iceId || (d.solid && d.becomeLiquid)) return std::min(ambient, d.meltC - 10.f);
		return !d.solid && !d.gas ? std::max(ambient, d.meltC) : ambient;
	}

	// Only the explicit ice/water pair can use liquid ID zero. Ice is
	// granular in the particle catalog, but thermodynamically solid.
	inline bool Reversible(std::uint32_t solid, std::uint32_t liquid,
		const FLP::Catalog::Def& sd, const FLP::Catalog::Def& ld) noexcept
	{
		const bool waterPair = solid == iceId && liquid == waterId;
		return solid && solid != liquid && (waterPair || (liquid && sd.solid)) &&
			!sd.gas && !ld.solid && !ld.gas && sd.becomeLiquid == liquid &&
			ld.becomeSolid == solid && sd.meltC < FLP::Catalog::kNoTemp && std::isfinite(sd.meltC);
	}

	inline Profile FlightProfile(float mass, std::uint32_t material, std::uint32_t solid,
		std::uint32_t liquid, float meltC) noexcept
	{
		const float m = std::max(0.0001f, mass);
		// OpenStax College Physics, latent heat of fusion of ice = 334 J/g.
		const float fusion = solid == iceId && liquid == waterId ? 334.f : 100.f;
		return { m * SpecificHeat(solid ? solid : material), m * fusion, meltC,
			solid != 0, solid ? m * SpecificHeat(liquid) : 0.f };
	}
}
