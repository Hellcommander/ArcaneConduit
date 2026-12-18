#pragma once

#include "PowerTypes.h"

namespace SWP::ResourceDrain
{
	// Resolves the star-power cost for this shot (binding override or global default).
	[[nodiscard]] float ResolveCost(const WeaponBinding& a_binding, const RequirementsConfig& a_req);

	// Catalog / binding / default Arcane Essence cost for this shot.
	[[nodiscard]] float ResolveEssenceCost(const WeaponBinding& a_binding);

	// True when this binding spends Arcane Essence on a crafted Conduit spell.
	// Starborn ship weapons (Star Power only) return false.
	[[nodiscard]] bool UsesArcaneResource(const WeaponBinding& a_binding);

	// Returns true if the pilot has enough meter for this cost.
	[[nodiscard]] bool CanAfford(const FireEvent& a_event, float a_cost, const RequirementsConfig& a_req);

	[[nodiscard]] bool CanAffordEssence(const FireEvent& a_event, const WeaponBinding& a_binding);

	// Drains Star Power then Arcane Essence. Returns false if either drain failed.
	bool Apply(const FireEvent& a_event, const WeaponBinding& a_binding, const RequirementsConfig& a_req);
}
