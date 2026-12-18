#pragma once

#include "PowerTypes.h"

namespace SWP::Requirements
{
	// Why a fire was blocked (for logging / future UI).
	enum class FailReason
	{
		None,
		NoPilot,
		NotStarborn,
		MissingSeatAbility,
		InsufficientStarPower,
		InsufficientEssence,
		SummonPowerExcluded,
		SpellForbiddenOnShip,
		NotBiometalHull,
		ShipRankTooLow,
	};

	[[nodiscard]] constexpr std::string_view ReasonText(FailReason a_reason) noexcept
	{
		switch (a_reason) {
		case FailReason::NoPilot:
			return "no pilot"sv;
		case FailReason::NotStarborn:
			return "pilot is not Starborn"sv;
		case FailReason::MissingSeatAbility:
			return "pilot not in Starborn seat"sv;
		case FailReason::InsufficientStarPower:
			return "insufficient Star Power"sv;
		case FailReason::InsufficientEssence:
			return "insufficient Arcane Essence"sv;
		case FailReason::SummonPowerExcluded:
			return "summon power excluded"sv;
		case FailReason::SpellForbiddenOnShip:
			return "spell forbidden on ship cast"sv;
		case FailReason::NotBiometalHull:
			return "crafted spell weapons need a biometal hull"sv;
		case FailReason::ShipRankTooLow:
			return "biometal rank too low for this spell weapon"sv;
		default:
			return ""sv;
		}
	}

	// Returns true if all configured gates pass for this fire event + binding.
	[[nodiscard]] FailReason Check(
		const FireEvent& a_event,
		const WeaponBinding& a_binding,
		const RequirementsConfig& a_req,
		const PerkIntegrationConfig& a_perk,
		const BiometalConfig& a_biometal,
		const ShipCastConfig& a_shipCast = {});
}
