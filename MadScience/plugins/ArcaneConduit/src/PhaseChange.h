#pragma once
#include "MaterialHeat.h"

namespace ARC::MaterialThermal
{
	// Signed latent energy per unit mass. Positive for boiling, negative
	// for hardening. Copy unchanged when partitioning the parent mass.
	struct Transition
	{
		std::uint32_t material;
		float temperatureC;
		float stored;
	};


	// Called after resolving reversible fusion. Partial conversions stay at
	// the threshold; opposite heat flow first undoes the stored energy.
	template <typename Lookup>
	inline Transition OneWay(std::uint32_t id, float temp, bool reversible,
		Lookup lookup) noexcept
	{
		using namespace FLP::Catalog;
		const Transition same{id, temp, 0.f};
		if (id >= kMaxSlots || !std::isfinite(temp)) return same;
		const auto& d = lookup(id);
		if (!d.defined || d.gas || d.solid || id == iceId) return same;
		const float freeze = d.freezeC < kNoTemp ? d.freezeC : d.meltC;
		const bool cool = !reversible && d.becomeSolid && freeze < kNoTemp && temp < freeze;
		const bool boil = d.becomeGas && d.vaporizeC < kNoTemp && temp > d.vaporizeC;
		if (cool == boil) return same;
		const auto target = cool ? d.becomeSolid : d.becomeGas;
		if (!target || target == id || target >= kMaxSlots) return same;
		const auto& product = lookup(target);
		if (!product.defined || product.gas != boil) return same;
		const float threshold = cool ? freeze : d.vaporizeC;
		if (!std::isfinite(threshold) || threshold < -273.15f) return same;
		// OpenStax Physics table 11.3 (water, J/g). Other authored
		// transitions use effective game values until the catalog supplies them.
		const float cost = cool ? -100.f : (id == waterId ? 2256.f : 1000.f);
		const float energy = (temp - threshold) * SpecificHeat(id);
		if (std::abs(energy) < std::abs(cost))
			return {id, threshold, energy};
		return {target, threshold + (energy - cost) / SpecificHeat(target), 0.f};
	}
}

