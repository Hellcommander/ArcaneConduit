#pragma once

#include "PowerTypes.h"

namespace SWP::ResourceDrain
{
    void InstallShipPower();
    void ClearParts();
    bool IsSurfaceBond(RE::TESObjectREFR* ship);
    bool SpendShipPower(RE::TESObjectREFR* ship, float cost);
    void RefundShipPower(RE::TESObjectREFR* ship, float cost);
    bool RegisterPart(RE::TESObjectREFR* ship, RE::TESObjectREFR* part);
    enum class MountMatch { Unregistered, Owned, Other };
    MountMatch MatchPart(RE::TESObjectREFR* ship, const void* module, std::uint32_t& reference);
    float SurfaceShot(RE::TESObjectREFR* ship, RE::TESForm* weapon, int group=0, RE::TESObjectREFR* target=nullptr);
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
