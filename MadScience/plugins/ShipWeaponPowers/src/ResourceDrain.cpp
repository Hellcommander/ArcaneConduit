#include "ResourceDrain.h"

#include "ActorBridge.h"
#include "Config.h"

#include "Magitech/Conduit.h"

#include "REX/LOG.h"

namespace SWP::ResourceDrain
{
	float ResolveCost(const WeaponBinding& a_binding, const RequirementsConfig& a_req)
	{
		return a_binding.starPowerCost > 0.0f ? a_binding.starPowerCost : a_req.defaultStarPowerCost;
	}

	float ResolveEssenceCost(const WeaponBinding& a_binding)
	{
		if (a_binding.essenceCost > 0.0f) {
			return a_binding.essenceCost;
		}
		if (!a_binding.powerEditorID.empty()) {
			if (const auto catalog = Magitech::Conduit::EssenceCost(a_binding.powerEditorID); catalog > 0.0f) {
				return catalog;
			}
		}
		return Config::Get().DefaultEssenceCost();
	}

	bool UsesArcaneResource(const WeaponBinding& a_binding)
	{
		if (!Config::Get().DrainEssence()) {
			return false;
		}
		if (a_binding.essenceCost > 0.0f) {
			return true;
		}
		if (!a_binding.powerEditorID.empty()) {
			if (Magitech::Conduit::EssenceCost(a_binding.powerEditorID) > 0.0f) {
				return true;
			}
		}
		return false;
	}

	bool CanAfford(const FireEvent& a_event, float a_cost, const RequirementsConfig& a_req)
	{
		const auto minPercent = a_req.minStarPowerPercent / 100.0f;
		if (a_event.pilotStarPowerPercent < minPercent) {
			return false;
		}
		return a_event.pilotStarPowerPercent * 100.0f >= a_cost;
	}

	bool CanAffordEssence(const FireEvent& a_event, const WeaponBinding& a_binding)
	{
		if (!Config::Get().DrainEssence()) {
			return true;
		}

		const auto cost = ResolveEssenceCost(a_binding);
		if (cost <= 0.0f) {
			return true;
		}
		if (!a_event.pilot) {
			return false;
		}
		return Magitech::Conduit::EssenceOf(a_event.pilot) >= cost;
	}

	bool Apply(const FireEvent& a_event, const WeaponBinding& a_binding, const RequirementsConfig& a_req)
	{
		const auto starCost = ResolveCost(a_binding, a_req);
		if (!CanAfford(a_event, starCost, a_req)) {
			return false;
		}
		if (!CanAffordEssence(a_event, a_binding)) {
			return false;
		}
		if (!a_event.pilot) {
			return false;
		}

		const auto essenceCost = Config::Get().DrainEssence() ? ResolveEssenceCost(a_binding) : 0.0f;

		if (!ActorBridge::DrainStarPower(a_event.pilot, starCost)) {
			return false;
		}

		if (essenceCost > 0.0f && !Magitech::Conduit::SpendEssence(a_event.pilot, essenceCost)) {
			REX::WARN("[ResourceDrain] essence spend failed after Star Power drain.");
			return false;
		}

		if (a_binding.shipPowerCost > 0.0f) {
			REX::DEBUG("[ResourceDrain] ship power cost {:.1f} not yet wired.", a_binding.shipPowerCost);
		}

		if (essenceCost > 0.0f) {
			REX::INFO(
				"[ResourceDrain] drained {:.1f}% Star Power and {:.1f} Essence from pilot.",
				starCost, essenceCost);
		} else {
			REX::INFO("[ResourceDrain] drained {:.1f}% Star Power from pilot.", starCost);
		}
		return true;
	}
}
