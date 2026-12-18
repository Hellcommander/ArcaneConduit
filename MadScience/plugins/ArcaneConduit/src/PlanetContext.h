#pragma once

#include <string>
#include <string_view>

namespace RE
{
	class TESForm;
	class TESObjectREFR;
}

namespace ARC::PlanetContext
{
	// Starfield-only spell scaling. Casting types are still Skyrim's; this
	// wraps the world they land in: local g, planet pressure, temperature,
	// and atmosphere type. No new MGEF archetype.
	//
	// Gravity is sampled every physics tick from TESObjectREFR::GetGravityScale
	// (virtual, includes ship artificial g). Climate comes from Papyrus
	// Planet.GetPressure / GetTemperature / GetAtmosphereType, because those
	// natives are not in this CommonLibSF. Shirt-sleeve interiors that do not
	// match the planet's g (a ship in orbit) ignore outdoor climate.

	void Init();
	void Update(float a_seconds);

	// Papyrus climate sample. afPlanetGravity is Planet.GetGravity(); the
	// others are GetPressure, GetTemperature, GetAtmosphereType. A null
	// atmosphere and ~0 pressure means space / no planet.
	void SetClimate(
		float        a_planetGravity,
		float        a_pressure,
		float        a_temperature,
		RE::TESForm* a_atmosphere);

	// Flora abundance from Planet keyword types 42/47. akPlanet is
	// GetCurrentPlanet(); if that form is PNDT, resourceCreationSpeed is
	// read here. Unknown speed leaves the multiplier at 1.
	void SetFlora(float a_abundance, RE::TESForm* a_planet);

	[[nodiscard]] bool  Enabled();
	[[nodiscard]] float LocalGravity();
	[[nodiscard]] float PlanetGravity();
	[[nodiscard]] float Pressure();
	[[nodiscard]] float AirDensity(); // approximate kg/m^3, zero in vacuum
	[[nodiscard]] float TemperatureC();
	[[nodiscard]] const std::string& Atmosphere();
	[[nodiscard]] const std::string& PlanetEditorID();
	// Ship / station cabin: treated as 1 atm O2 at Earth temperature.
	[[nodiscard]] bool ShirtSleeve();

	// Authored 1g / 1atm values go in; planet-scaled values come out.
	[[nodiscard]] float Impulse(float a_authored);  // wells, yanks
	[[nodiscard]] float Radius(float a_authored);   // blooms, fields, pulses
	[[nodiscard]] float Range(float a_authored);    // beams, flight distance
	[[nodiscard]] float Drag(float a_authored);     // thrown bodies, flight rounds
	[[nodiscard]] float Damage(float a_authored);   // Kinetics::ApplyDamage
	[[nodiscard]] float DamageFor(std::string_view a_school, float a_authored);

	[[nodiscard]] float GravityAccel(float a_authored);  // Motion integrator
	[[nodiscard]] float LocalGravityOf(RE::TESObjectREFR* a_ref);

	// 1 at empty keywords / unknown speed. Rich biomes widen Harvestbloom
	// and lengthen Veinlance. Clamped like the other planet scales.
	[[nodiscard]] float FloraScale();
	[[nodiscard]] float FloraAbundance();
	[[nodiscard]] float ResourceSpeed();

	[[nodiscard]] std::string Describe();
}
