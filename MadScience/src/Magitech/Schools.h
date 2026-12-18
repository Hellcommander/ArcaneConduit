#pragma once

#include <cstdint>
#include <string_view>

using namespace std::string_view_literals;

namespace Magitech
{
	// Engineering disciplines from Arcane Conduit. These are the collection's
	// spell schools — invented for this setting, not imported from Skyrim.
	enum class School : std::uint8_t
	{
		Unknown = 0,
		Atmospherics,
		Bindings,
		Cryonics,
		Entropy,
		Gravitics,
		Kinetics,
		Osmotics,
		Phasics,
		Photonics,
		Pyrolysis,
		Synthetics,
		Vitalics,
		Voltaics,
		Abyssal,
		Celestial
	};

	[[nodiscard]] constexpr std::string_view SchoolName(School a_school) noexcept
	{
		switch (a_school) {
		case School::Atmospherics:
			return "Atmospherics"sv;
		case School::Bindings:
			return "Bindings"sv;
		case School::Cryonics:
			return "Cryonics"sv;
		case School::Entropy:
			return "Entropy"sv;
		case School::Gravitics:
			return "Gravitics"sv;
		case School::Kinetics:
			return "Kinetics"sv;
		case School::Osmotics:
			return "Osmotics"sv;
		case School::Phasics:
			return "Phasics"sv;
		case School::Photonics:
			return "Photonics"sv;
		case School::Pyrolysis:
			return "Pyrolysis"sv;
		case School::Synthetics:
			return "Synthetics"sv;
		case School::Vitalics:
			return "Vitalics"sv;
		case School::Voltaics:
			return "Voltaics"sv;
		case School::Abyssal:
			return "Abyssal"sv;
		case School::Celestial:
			return "Celestial"sv;
		default:
			return "Unknown"sv;
		}
	}

	[[nodiscard]] School ParseSchool(std::string_view a_name) noexcept;

	// Maps an Arcane Conduit spell editor ID (Arc_Spell_Solarlance, Solarlance,
	// …) onto its catalog school. Unknown when the id is not a catalog rune.
	[[nodiscard]] School SchoolOfEditorID(std::string_view a_editorID) noexcept;

	// School default when a ship binding omits a material name. Solids and
	// tissue are valid — this is not a fluid-only table.
	[[nodiscard]] constexpr std::string_view DefaultMaterialName(School a_school) noexcept
	{
		switch (a_school) {
		case School::Atmospherics:
			return "mist"sv;
		case School::Bindings:
			return "metal"sv;
		case School::Cryonics:
			return "ice"sv;
		case School::Entropy:
			return "flesh"sv;
		case School::Gravitics:
			return "metal"sv;
		case School::Kinetics:
			return "metal"sv;
		case School::Osmotics:
			return "sludge"sv;
		case School::Phasics:
			return "glass"sv;
		case School::Photonics:
			return "glass"sv;
		case School::Pyrolysis:
			return "lava"sv;
		case School::Synthetics:
			return "plastic"sv;
		case School::Vitalics:
			return "blood"sv;
		case School::Voltaics:
			return "copper"sv;
		case School::Abyssal:
			return "flesh"sv;
		case School::Celestial:
			return "gold"sv;
		default:
			return "gel"sv;
		}
	}
}
