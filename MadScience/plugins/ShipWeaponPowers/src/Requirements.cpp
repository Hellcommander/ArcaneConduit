#include "Requirements.h"

#include "ActorBridge.h"
#include "Biometal.h"
#include "Config.h"
#include "ResourceDrain.h"

#include "Targeting.h"

#include "Util/FormLookup.h"

#include "RE/S/SpellItem.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cctype>
#include <string>

namespace SWP::Requirements
{
	namespace
	{
		[[nodiscard]] std::string FoldEditorID(std::string_view a_value)
		{
			std::string out;
			out.reserve(a_value.size());
			for (unsigned char c : a_value) {
				if (std::isspace(c) != 0 || c == '_' || c == '-') {
					continue;
				}
				out.push_back(static_cast<char>(std::tolower(c)));
			}
			return out;
		}

		[[nodiscard]] bool EditorIDForbidden(std::string_view a_editorID, const ShipCastConfig& a_shipCast)
		{
			if (a_editorID.empty() || a_shipCast.forbidEditorIDs.empty()) {
				return false;
			}
			const auto folded = FoldEditorID(a_editorID);
			for (const auto& raw : a_shipCast.forbidEditorIDs) {
				const auto rule = FoldEditorID(raw);
				if (rule.empty()) {
					continue;
				}
				if (folded == rule ||
					folded == FoldEditorID(std::string{ "Arc_Spell_" } + raw) ||
					folded.find(rule) != std::string::npos) {
					return true;
				}
			}
			return false;
		}
	}

	FailReason Check(
		const FireEvent& a_event,
		const WeaponBinding& a_binding,
		const RequirementsConfig& a_req,
		const PerkIntegrationConfig& a_perk,
		const BiometalConfig& a_biometal,
		const ShipCastConfig& a_shipCast)
	{
		if (!a_event.pilot) {
			return FailReason::NoPilot;
		}

		if (a_req.requireStarbornPilot && !ActorBridge::HasKeyword(a_event.pilot, a_req.starbornKeywordEditorID)) {
			if (!a_req.starbornKeywordEditorID.empty()) {
				return FailReason::NotStarborn;
			}
			if (ActorBridge::GetStarbornRank(a_event.pilot, a_perk.starbornKeywordFilter) <= 0) {
				return FailReason::NotStarborn;
			}
		}

		if (a_req.requireSeatAbility && !a_event.pilotInStarbornSeat) {
			return FailReason::MissingSeatAbility;
		}

		const auto cost = a_binding.starPowerCost > 0.0f ? a_binding.starPowerCost : a_req.defaultStarPowerCost;
		const auto minPercent = a_req.minStarPowerPercent / 100.0f;
		if (a_event.pilotStarPowerPercent < minPercent || a_event.pilotStarPowerPercent * 100.0f < cost) {
			return FailReason::InsufficientStarPower;
		}

		if (!ResourceDrain::CanAffordEssence(a_event, a_binding)) {
			return FailReason::InsufficientEssence;
		}

		if (a_perk.enabled && a_perk.excludeSummonPowers) {
			auto* power = SFCF::Forms::ByFormID(a_binding.powerFormID);
			if (ActorBridge::PowerIsSummon(power)) {
				return FailReason::SummonPowerExcluded;
			}
		}

		if (a_shipCast.enabled) {
			if (EditorIDForbidden(a_binding.powerEditorID, a_shipCast)) {
				return FailReason::SpellForbiddenOnShip;
			}
			RE::SpellItem* spell = nullptr;
			if (auto* power = SFCF::Forms::ByFormID(a_binding.powerFormID)) {
				spell = power->As<RE::SpellItem>();
			}
			if (!spell && !a_binding.powerEditorID.empty()) {
				spell = SFCF::Forms::ByEditorID<RE::SpellItem>(a_binding.powerEditorID);
			}
			if (spell &&
				ARC::Targeting::ShipCastOf(spell) == ARC::Targeting::ShipCastPolicy::kForbid) {
				return FailReason::SpellForbiddenOnShip;
			}
		}

		if (ResourceDrain::UsesArcaneResource(a_binding) && a_biometal.requireHull) {
			if (!Biometal::KeywordResolved(a_biometal)) {
				static bool warned{ false };
				if (!warned) {
					REX::WARN(
						"[Requirements] '{}' missing from load order — biometal hull gate skipped.",
						a_biometal.keywordEditorID);
					warned = true;
				}
			} else if (!Biometal::IsBiometalHull(a_event.shipRef, a_biometal)) {
				return FailReason::NotBiometalHull;
			} else if (Biometal::ReadRank(a_event.shipRef, a_biometal) < a_binding.minRank) {
				return FailReason::ShipRankTooLow;
			}
		}

		return FailReason::None;
	}
}
