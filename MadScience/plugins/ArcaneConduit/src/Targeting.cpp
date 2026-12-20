#include "Targeting.h"

#include "Config.h"
#include "FrameBudget.h"
#include "NonLethal.h"
#include "Spells.h"
#include "SpellForms.h"
#include "SpellCraft.h"
#include "Disaster.h"
#include "Sway.h"
#include "Util/ProcessActors.h"

#include "RE/A/Actor.h"
#include "RE/B/BSContainer.h"
#include "RE/B/BSPointerHandle.h"
#include "RE/N/NiPoint.h"
#include "RE/P/ProcessLists.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESObjectCELL.h"
#include "RE/T/TESObjectREFR.h"

#include <algorithm>
#include <string_view>
#include <unordered_set>

namespace ARC::Targeting
{
	namespace
	{
		std::vector<RE::Actor*> g_processSnap;
		bool                    g_processReady{ false };
		std::uint64_t           g_snapFrame{ 0 };

		void EnsureProcessSnap()
		{
			const auto frame = FrameBudget::FrameSerial();
			if (g_processReady && g_snapFrame == frame && frame != 0) {
				return;
			}
			g_processReady = true;
			g_snapFrame = frame;
			g_processSnap.clear();
			g_processSnap.reserve(64);
			SFCF::ProcessActors::ForEach(SFCF::ProcessActors::kAll, [](RE::Actor* a_actor) {
				g_processSnap.push_back(a_actor);
			});
		}

		[[nodiscard]] RE::TESObjectREFR* ResolveRefrHandle(std::uint32_t a_raw)
		{
			// Live combat-target handle on the actor, not a persist key.
			// Save/load identity goes through Util/RefrSidecar (FormID).
			if (a_raw == 0) {
				return nullptr;
			}
			RE::BSPointerHandle<RE::TESObjectREFR> handle{};
			static_assert(sizeof(handle) == sizeof(RE::BSUntypedPointerHandle<>));
			reinterpret_cast<RE::BSUntypedPointerHandle<>&>(handle) =
				RE::BSUntypedPointerHandle<>{ a_raw };
			return RE::BSPointerHandleManagerInterface<RE::TESObjectREFR>::GetSmartPointer(handle).get();
		}

		[[nodiscard]] bool IsLivingHostile(RE::Actor* a_actor, RE::Actor* a_caster)
		{
			if (!a_actor || !a_caster || a_actor == a_caster) {
				return false;
			}
			if (a_actor->IsDead()) {
				return false;
			}
			if (NonLethal::IsDown(a_actor)) {
				return false;
			}
			if (Sway::SpellTargetsOpen() && Spells::TriggerBranch()) {
				return true;
			}
			return a_actor->IsHostileToActor(a_caster);
		}

		[[nodiscard]] bool Excluded(RE::Actor* a_actor, const std::vector<RE::Actor*>* a_exclude)
		{
			if (!a_exclude) {
				return false;
			}
			return std::ranges::find(*a_exclude, a_actor) != a_exclude->end();
		}

		// Walks every actor the game currently simulates near a_origin and
		// returns those a_accept keeps, nearest first.
		//
		// Two passes are needed because neither source is complete on its own:
		// the process lists hold the actors the engine is actively updating,
		// while the cell walk catches quiet interiors where those lists are
		// thin. The seen set makes the overlap harmless.
		//
		// The search point is separate from a_anchor because a detonation or a
		// bolt in flight has a position but is not a reference; a_anchor only
		// supplies the cell to walk.
		template <class Accept>
		[[nodiscard]] std::vector<RE::Actor*> Collect(
			RE::TESObjectREFR*  a_anchor,
			const RE::NiPoint3& a_origin,
			float               a_range,
			Accept&&            a_accept)
		{
			std::vector<RE::Actor*> out;
			if (!a_anchor || a_range <= 0.0f) {
				return out;
			}

			const float                               rangeSq = a_range * a_range;
			const auto&                               origin = a_origin;
			std::unordered_set<RE::Actor*>            seen;
			std::vector<std::pair<float, RE::Actor*>> ranked;
			ranked.reserve(16);

			const auto consider = [&](RE::Actor* a_actor) {
				if (!a_actor || !a_accept(a_actor)) {
					return;
				}
				if (!seen.insert(a_actor).second) {
					return;
				}
				const float distSq = origin.GetSquaredDistance(a_actor->GetPosition());
				if (distSq > rangeSq) {
					return;
				}
				ranked.emplace_back(distSq, a_actor);
			};

			EnsureProcessSnap();
			for (auto* actor : g_processSnap) {
				consider(actor);
			}

			if (auto* cell = a_anchor->parentCell) {
				cell->ForEachReferenceInRange(
					RE::NiPoint3A(origin.x, origin.y, origin.z),
					a_range,
					[&](const RE::NiPointer<RE::TESObjectREFR>& a_ref) {
						if (a_ref) {
							consider(a_ref->As<RE::Actor>());
						}
						return RE::BSContainer::ForEachResult::kContinue;
					});
			}

			std::ranges::sort(ranked, {}, [](const auto& a_pair) { return a_pair.first; });
			out.reserve(ranked.size());
			for (const auto& [dist, actor] : ranked) {
				out.push_back(actor);
			}
			return out;
		}
	}

	bool IsSelfSpell(RE::SpellItem* a_spell)
	{
		return a_spell && a_spell->HasKeywordString(kSelfKeyword);
	}

	bool IsChainSpell(RE::SpellItem* a_spell)
	{
		return a_spell && a_spell->HasKeywordString(kChainKeyword);
	}

bool IsBloomSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kBloomKeyword);
}

bool IsWellSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kWellKeyword);
}

bool IsFieldSpell(RE::SpellItem* a_spell)
{
	// A well is a field with a pull, so it answers yes here as well -- the
	// dispatch only needs to know that Field owns it.
	return a_spell && (a_spell->HasKeywordString(kFieldKeyword) || IsWellSpell(a_spell));
}

bool IsVoltspikeSpell(RE::SpellItem* a_spell)
{
	if (!a_spell) {
		return false;
	}
	if (a_spell->HasKeywordString(kVoltspikeKeyword)) {
		return true;
	}
	const char* id = a_spell->GetFormEditorID();
	return id && Config::Get().IsVoltspikeEditorID(id);
}

bool IsArcingBoltSpell(RE::SpellItem* a_spell)
{
	if (!a_spell) {
		return false;
	}
	if (a_spell->HasKeywordString(kArcingBoltKeyword)) {
		return true;
	}
	const char* id = a_spell->GetFormEditorID();
	return id && Config::Get().IsArcingBoltEditorID(id);
}

bool IsFrostwallSpell(RE::SpellItem* a_spell)
{
	if (!a_spell) {
		return false;
	}
	if (a_spell->HasKeywordString(kFrostwallKeyword)) {
		return true;
	}
	const char* id = a_spell->GetFormEditorID();
	return id && Config::Get().IsFrostwallEditorID(id);
}

bool IsFlightSpell(RE::SpellItem* a_spell)
{
	// Voltspike may temporarily carry Pierce in CK; claim it before Flight.
	if (IsVoltspikeSpell(a_spell) || IsArcingBoltSpell(a_spell) || IsFluxSpell(a_spell)) {
		return false;
	}
	return a_spell &&
	       (a_spell->HasKeywordString(kSpiralKeyword) ||
	        a_spell->HasKeywordString(kHomingKeyword) ||
	        a_spell->HasKeywordString(kOrbitKeyword) ||
	        a_spell->HasKeywordString(kPierceKeyword) ||
	        a_spell->HasKeywordString(kBounceKeyword) ||
	        a_spell->HasKeywordString(kClusterKeyword) ||
	        a_spell->HasKeywordString(kSpirallyKeyword));
}

bool IsConductorStreamSpell(RE::SpellItem* a_spell)
{
	if (!a_spell) {
		return false;
	}
	if (a_spell->HasKeywordString(kConductorStreamKeyword)) {
		return true;
	}
	const char* id = a_spell->GetFormEditorID();
	return id && Config::Get().IsConductorStreamEditorID(id);
}

bool IsWaveSpell(RE::SpellItem* a_spell)
{
	// Conductor Stream may carry Beam in CK until its own KW exists; keep
	// Wave from claiming those SPELs.
	if (IsConductorStreamSpell(a_spell)) {
		return false;
	}
	return a_spell &&
	       (a_spell->HasKeywordString(kBeamKeyword) ||
	        a_spell->HasKeywordString(kPulseKeyword) ||
	        a_spell->HasKeywordString(kPullKeyword) ||
	        a_spell->HasKeywordString(kPushKeyword));
}

bool IsWardSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kWardKeyword);
}

bool IsCloakSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kCloakKeyword);
}

bool IsSlowTimeSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kSlowTimeKeyword);
}

bool IsBoostSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kDashKeyword);
}

bool IsCellGSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kCellGKeyword);
}

bool IsAirSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kAirKeyword);
}

bool IsFrenzySpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kFrenzyKeyword);
}

bool IsCalmSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kCalmKeyword);
}

bool IsSwaySpell(RE::SpellItem* a_spell)
{
	return IsFrenzySpell(a_spell) || IsCalmSpell(a_spell);
}

bool IsFloraSpell(RE::SpellItem* a_spell)
{
	return a_spell &&
	       (a_spell->HasKeywordString(kRegrowKeyword) ||
	        a_spell->HasKeywordString(kExtractKeyword));
}

bool IsHorrorSpell(RE::SpellItem* a_spell)
{
	return a_spell &&
	       (a_spell->HasKeywordString(kTendrilKeyword) ||
	        a_spell->HasKeywordString(kMawKeyword) ||
	        a_spell->HasKeywordString(kEyeKeyword) ||
	        a_spell->HasKeywordString(kMassKeyword) ||
	        a_spell->HasKeywordString(kWeaveKeyword) ||
	        a_spell->HasKeywordString(kWraithKeyword) ||
	        a_spell->HasKeywordString(kSeedKeyword) ||
	        a_spell->HasKeywordString(kFleshKeyword) ||
	        a_spell->HasKeywordString(kRiftKeyword) ||
	        a_spell->HasKeywordString(kParasiteKeyword) ||
	        a_spell->HasKeywordString(kFlytrapKeyword));
}

bool IsTelekinesisSpell(RE::SpellItem* a_spell)
{
	return a_spell &&
	       (a_spell->HasKeywordString(kLiftKeyword) ||
	        a_spell->HasKeywordString(kCrushKeyword) ||
	        a_spell->HasKeywordString(kThrowKeyword) ||
	        a_spell->HasKeywordString(kSlamKeyword) ||
	        a_spell->HasKeywordString(kGyreKeyword) ||
	        a_spell->HasKeywordString(kPlateKeyword) ||
	        a_spell->HasKeywordString(kScatterKeyword) ||
	        a_spell->HasKeywordString(kRestrainKeyword));
}

bool IsDeviceSpell(RE::SpellItem* a_spell)
{
	return a_spell &&
	       (a_spell->HasKeywordString(kMineKeyword) ||
	        a_spell->HasKeywordString(kTurretKeyword) ||
	        a_spell->HasKeywordString(kDroneKeyword));
}

bool IsImbueSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kImbueKeyword);
}

bool IsSawSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kSawKeyword);
}

bool IsAngelSpell(RE::SpellItem* a_spell)
{
	return a_spell &&
	       (a_spell->HasKeywordString(kAngelSeraphKeyword) ||
	        a_spell->HasKeywordString(kAngelCherubKeyword) ||
	        a_spell->HasKeywordString(kAngelOphanimKeyword));
}

bool IsChaosBallSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kChaosBallsKeyword);
}

bool IsLightningOrbSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kLightningOrbKeyword);
}

bool IsMeteoriteSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kMeteoriteKeyword);
}

bool IsSpiralColdSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kColdSpiralKeyword);
}

bool IsDimRiftSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kDimRiftKeyword);
}

bool IsRepairSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kRepairKeyword);
}

bool IsLiquidSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kLiquidKeyword);
}

bool IsHydroSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kHydroKeyword);
}

bool IsMortarSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kMortarKeyword);
}

bool IsHostSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kHostKeyword);
}

bool IsAmalgamSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kAmalgamKeyword);
}

bool IsVineOrbSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kVineOrbKeyword);
}

bool IsDragonBreathSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kDragonBreathKeyword);
}

bool IsFlameLanceSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kFlameLanceKeyword);
}

bool IsFluxSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kFluxKeyword);
}

bool IsMagitechSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kMagitechKeyword);
}

bool IsMagmaOrbSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kMagmaOrbKeyword);
}

bool IsElectricOrbSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kElectricOrbKeyword);
}

bool IsMiniTwisterSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kMiniTwisterKeyword);
}

bool IsStormSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kStormKeyword);
}

bool IsCatchProjectileSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kCatchProjectileKeyword);
}

bool IsReflectEnergySpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kReflectEnergyKeyword);
}

bool IsBurgeoningGrowthSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kBurgeoningGrowthKeyword);
}

bool IsHostOfChainsSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kHostOfChainsKeyword);
}

bool IsRatSwarmSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kRatSwarmKeyword);
}

bool IsShadowVortexSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kShadowVortexKeyword);
}

bool IsElectricChargeSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kElectricChargeKeyword);
}

bool IsNeedleShowerSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kNeedleShowerKeyword);
}

bool IsMagneticTwisterSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kMagneticTwisterKeyword);
}

bool IsShrinkwarpSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kShrinkwarpKeyword);
}


bool IsHorologySpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kHorologyKeyword);
}

bool IsSteamConeSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kSteamConeKeyword);
}

bool IsRatchetSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kRatchetKeyword);
}

bool IsCograilSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kCograilKeyword);
}

bool IsGlyphSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kGlyphKeyword);
}

bool IsWatchRuneSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kWatchRuneKeyword);
}

bool IsLaneSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kLaneKeyword);
}

bool IsStarSpikeSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kStarSpikeKeyword);
}

bool IsUmbraSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kUmbraKeyword);
}

bool IsStakeSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kStakeKeyword);
}

bool IsPrismSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kPrismKeyword);
}

bool IsCryoCrustSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kCryoCrustKeyword);
}

bool IsTacticsDashSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kTacticsDashKeyword);
}

bool IsBreachMarkSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kBreachMarkKeyword);
}

bool IsTracerNetSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kTracerNetKeyword);
}

bool IsPilotSealSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kPilotSealKeyword);
}

bool IsGravTetherSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kGravTetherKeyword);
}

bool IsLatticeSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kLatticeKeyword);
}

ShipCastPolicy ShipCastOf(RE::SpellItem* a_spell)
{
	if (!a_spell) {
		return ShipCastPolicy::kOk;
	}

	// Pilot-as-caster desync: self auras, cell verbs, cockpit Device plants,
	// suit thrust, portals, imbue, flora/sway/telekinesis, tendril ring,
	// and Shrinkwarp (scales the actor, not the hull group).
	if (IsShrinkwarpSpell(a_spell) ||
	    IsHorologySpell(a_spell) ||
	    IsRatchetSpell(a_spell) ||
	    IsGlyphSpell(a_spell) ||
	    IsWatchRuneSpell(a_spell) ||
	    IsUmbraSpell(a_spell) ||
	    IsStakeSpell(a_spell) ||
	    IsPrismSpell(a_spell) ||
	    IsTacticsDashSpell(a_spell) ||
	    IsPilotSealSpell(a_spell) ||
	    IsLatticeSpell(a_spell) ||
	    IsBoostSpell(a_spell) ||
	    IsCloakSpell(a_spell) ||
	    IsWardSpell(a_spell) ||
	    IsSlowTimeSpell(a_spell) ||
	    IsCellGSpell(a_spell) ||
	    IsAirSpell(a_spell) ||
	    IsImbueSpell(a_spell) ||
	    IsFloraSpell(a_spell) ||
	    IsTelekinesisSpell(a_spell) ||
	    IsSwaySpell(a_spell) ||
	    IsPortalSpell(a_spell) ||
	    IsDeviceSpell(a_spell) ||
	    (a_spell->HasKeywordString(kTendrilKeyword))) {
		return ShipCastPolicy::kForbid;
	}

	// Editor-ID fallback when behavior keywords are not yet bound.
	if (const char* edid = a_spell->GetFormEditorID(); edid && edid[0]) {
		const std::string_view id{ edid };
		const auto has = [&](std::string_view token) {
			if (token.empty() || id.size() < token.size()) {
				return false;
			}
			for (std::size_t i = 0; i + token.size() <= id.size(); ++i) {
				bool hit = true;
				for (std::size_t j = 0; j < token.size(); ++j) {
					const auto a = static_cast<unsigned char>(id[i + j]);
					const auto b = static_cast<unsigned char>(token[j]);
					if ((a | 32) != (b | 32)) {
						hit = false;
						break;
					}
				}
				if (hit) {
					return true;
				}
			}
			return false;
		};
		if (has("Shrinkwarp")) {
			return ShipCastPolicy::kForbid;
		}
	}

	return ShipCastPolicy::kOk;
}

bool IsPayloadTagSpell(RE::SpellItem* a_spell)
{
	if (!a_spell) {
		return false;
	}
	return a_spell->HasKeywordString(kStunKeyword) ||
	       a_spell->HasKeywordString(kHorologyKeyword) ||
	       a_spell->HasKeywordString(kBreachMarkKeyword) ||
	       a_spell->HasKeywordString(kTracerNetKeyword) ||
	       a_spell->HasKeywordString(kCryoCrustKeyword) ||
	       a_spell->HasKeywordString(kPilotSealKeyword) ||
	       a_spell->HasKeywordString(kIrradiateKeyword) ||
	       a_spell->HasKeywordString(kChargedRunesKeyword) ||
	       a_spell->HasKeywordString(kWildmagicKeyword) ||
	       a_spell->HasKeywordString(kMagitechKeyword) ||
	       a_spell->HasKeywordString(kHydraKeyword) ||
	       a_spell->HasKeywordString(kClusterBombKeyword) ||
	       a_spell->HasKeywordString(kPiercingKeyword) ||
	       a_spell->HasKeywordString(kForkingKeyword) ||
	       a_spell->HasKeywordString(kSplitterKeyword) ||
	       a_spell->HasKeywordString(kDevouringChaosKeyword) ||
	       a_spell->HasKeywordString(kSeekingKeyword) ||
	       a_spell->HasKeywordString(kGravityMatrixKeyword) ||
	       a_spell->HasKeywordString(kTwiningKeyword) ||
	       a_spell->HasKeywordString(kLobbingGrenadeKeyword) ||
	       a_spell->HasKeywordString(kEnergyLeachKeyword) ||
	       a_spell->HasKeywordString(kGroundburstKeyword) ||
	       a_spell->HasKeywordString(kShadowphaseKeyword) ||
	       a_spell->HasKeywordString(kMagitechKeyword);
}

bool IsTriggerSpell(RE::SpellItem* a_spell)
{
    if (IsStormSpell(a_spell)) {
        const auto variant=SpellForms::TuningFor(a_spell,'v').variant;
        if (variant=="Hailstorm" || Disaster::Find(variant)) return false;
    }
	return IsElectricOrbSpell(a_spell) ||
	       IsMiniTwisterSpell(a_spell) ||
	       (IsStormSpell(a_spell) &&
            !IsFieldSpell(a_spell) && !IsLiquidSpell(a_spell) && !IsLaneSpell(a_spell)) ||
	       IsCatchProjectileSpell(a_spell) ||
	       IsReflectEnergySpell(a_spell) ||
	       IsBurgeoningGrowthSpell(a_spell) ||
	       IsFrenzySpell(a_spell);
}

bool IsTravelForceSpell(RE::SpellItem* a_spell)
{
	if (!a_spell) {
		return false;
	}
	return a_spell->HasKeywordString(kSpiralKeyword) ||
	       a_spell->HasKeywordString(kHomingKeyword) ||
	       a_spell->HasKeywordString(kOrbitKeyword) ||
	       a_spell->HasKeywordString(kPierceKeyword) ||
	       a_spell->HasKeywordString(kBounceKeyword) ||
	       a_spell->HasKeywordString(kClusterKeyword) ||
	       a_spell->HasKeywordString(kSpirallyKeyword);
}

bool IsMeteoriteFlavorSpell(RE::SpellItem* a_spell)
{
	if (!a_spell) {
		return false;
	}
	return a_spell->HasKeywordString(kBloomKeyword) ||
	       a_spell->HasKeywordString(kWellKeyword) ||
	       a_spell->HasKeywordString(kFieldKeyword) ||
	       a_spell->HasKeywordString(kPullKeyword);
}

bool HangsAsPayload(RE::SpellItem* a_live, RE::SpellItem* a_incoming)
{
	if (!a_incoming || a_incoming == a_live) {
		return false;
	}

	// Generic: community Arc_Spell_* primaries included — a_live is not tested.
	if (IsTriggerSpell(a_incoming) ||
	    IsHostOfChainsSpell(a_incoming) ||
	    IsShadowVortexSpell(a_incoming) ||
	    IsElectricChargeSpell(a_incoming) ||
	    IsNeedleShowerSpell(a_incoming) ||
	    IsMagneticTwisterSpell(a_incoming) ||
	    IsShrinkwarpSpell(a_incoming) ||
	    IsPayloadTagSpell(a_incoming) ||
	    IsTravelForceSpell(a_incoming)) {
		return true;
	}

	// Special: Magma-family delivery rescales (Bloom nova stays a shape on
	// anything else).
	if (IsMeteoriteFlavorSpell(a_incoming) &&
	    (IsMeteoriteSpell(a_live) ||
	     IsSpiralColdSpell(a_live) ||
	     IsDimRiftSpell(a_live) ||
	     IsMagmaOrbSpell(a_live))) {
		return true;
	}

	// Special: two Saws stack; a Flight keyword on Saw is already generic
	// travel-force, but a second Saw is not.
	if (IsSawSpell(a_live) && IsSawSpell(a_incoming)) {
		return true;
	}

	// Special: Dim Rift keeps the hole and hangs companion shapes.
	if (IsDimRiftSpell(a_live) &&
	    (IsPortalSpell(a_incoming) ||
	     IsChainSpell(a_incoming) ||
	     IsLightningOrbSpell(a_incoming) ||
	     IsHorrorSpell(a_incoming))) {
		return true;
	}

	return false;
}

bool IsPortalSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kPortalKeyword);
}

bool IsDeliverySpell(RE::SpellItem* a_spell)
{
	// Kept as an explicit disjunction of the behaviours that actually have a
	// delivery module behind them, rather than "has any Arc_Behavior_ keyword".
	// A keyword nobody dispatches on is not a shape, and grafting one would
	// produce a fusion that silently does nothing.
	return IsHorologySpell(a_spell) || IsSteamConeSpell(a_spell) || IsRatchetSpell(a_spell) ||
	       IsCograilSpell(a_spell) || IsGlyphSpell(a_spell) || IsWatchRuneSpell(a_spell) ||
	       IsLaneSpell(a_spell) || IsStarSpikeSpell(a_spell) || IsUmbraSpell(a_spell) ||
	       IsStakeSpell(a_spell) || IsPrismSpell(a_spell) || IsCryoCrustSpell(a_spell) ||
	       IsTacticsDashSpell(a_spell) || IsBreachMarkSpell(a_spell) || IsTracerNetSpell(a_spell) ||
	       IsPilotSealSpell(a_spell) || IsGravTetherSpell(a_spell) || IsLatticeSpell(a_spell) ||
	       IsChainSpell(a_spell) || IsBloomSpell(a_spell) || IsFieldSpell(a_spell) ||
	       IsFlailSpell(a_spell) || IsVoltspikeSpell(a_spell) || IsArcingBoltSpell(a_spell) || IsFlightSpell(a_spell) ||
	       IsConductorStreamSpell(a_spell) || IsWaveSpell(a_spell) ||
	       IsWardSpell(a_spell) || IsCloakSpell(a_spell) || IsSlowTimeSpell(a_spell) || IsBoostSpell(a_spell) || IsCellGSpell(a_spell) || IsAirSpell(a_spell) || IsSwaySpell(a_spell) || IsFloraSpell(a_spell) || IsHorrorSpell(a_spell) || IsTelekinesisSpell(a_spell) ||
	       IsDeviceSpell(a_spell) || IsImbueSpell(a_spell) || IsSawSpell(a_spell) ||
	       IsPortalSpell(a_spell) || IsAngelSpell(a_spell) || IsChaosBallSpell(a_spell) ||
	       IsLightningOrbSpell(a_spell) || IsMeteoriteSpell(a_spell) ||
	       IsFrostwallSpell(a_spell) ||
	       IsSpiralColdSpell(a_spell) || IsDimRiftSpell(a_spell) || IsRepairSpell(a_spell) ||
	       IsLiquidSpell(a_spell) || IsHydroSpell(a_spell) || IsMortarSpell(a_spell) || IsHostSpell(a_spell) || IsAmalgamSpell(a_spell) || IsVineOrbSpell(a_spell) ||
	       IsDragonBreathSpell(a_spell) || IsFlameLanceSpell(a_spell) || IsFluxSpell(a_spell) ||
	       IsMagmaOrbSpell(a_spell) ||
	       IsElectricOrbSpell(a_spell) || IsMiniTwisterSpell(a_spell) ||
	       IsStormSpell(a_spell) ||
	       IsCatchProjectileSpell(a_spell) ||
	       IsReflectEnergySpell(a_spell) ||
	       IsBurgeoningGrowthSpell(a_spell) || IsHostOfChainsSpell(a_spell) ||
	       IsRatSwarmSpell(a_spell) ||
	       IsShadowVortexSpell(a_spell) || IsElectricChargeSpell(a_spell) ||
	       IsNeedleShowerSpell(a_spell) || IsMagneticTwisterSpell(a_spell) ||
	       IsShrinkwarpSpell(a_spell);
}

bool IsFlailSpell(RE::SpellItem* a_spell)
{
	return a_spell && a_spell->HasKeywordString(kFlailKeyword);
}

	RE::Actor* CombatTarget(RE::Actor* a_caster)
	{
		if (!a_caster) {
			return nullptr;
		}
		auto* refr = ResolveRefrHandle(a_caster->currentCombatTarget);
		if (!refr) {
			return nullptr;
		}
		auto* actor = refr->As<RE::Actor>();
		if (!actor || actor->IsDead() || actor == a_caster || NonLethal::IsDown(actor)) {
			return nullptr;
		}
		return actor;
	}

	std::vector<RE::Actor*> HostilesNearPoint(RE::Actor* caster, const RE::NiPoint3& center, float range)
	{
		if (!caster) return {};
		return Collect(caster, center, range, [&](RE::Actor* actor) {
			return IsLivingHostile(actor, caster);
		});
	}

	std::vector<RE::Actor*> HostilesInRange(
		RE::Actor*                     a_caster,
		float                          a_range,
		const std::vector<RE::Actor*>* a_exclude)
	{
		if (!a_caster) {
			return {};
		}
		return Collect(a_caster, a_caster->GetPosition(), a_range, [&](RE::Actor* a_actor) {
			return IsLivingHostile(a_actor, a_caster) && !Excluded(a_actor, a_exclude);
		});
	}

	std::vector<RE::Actor*> ActorsInRange(RE::Actor* a_origin, float a_range)
	{
		if (!a_origin) {
			return {};
		}
		return Collect(a_origin, a_origin->GetPosition(), a_range, [&](RE::Actor* a_actor) {
			return a_actor != a_origin && !a_actor->IsDead() && !NonLethal::IsDown(a_actor);
		});
	}

	std::vector<RE::Actor*> ActorsNearPoint(
		RE::TESObjectREFR*  a_anchor,
		const RE::NiPoint3& a_point,
		float               a_range,
		RE::Actor*          a_exclude)
	{
		return Collect(a_anchor, a_point, a_range, [&](RE::Actor* a_actor) {
			return a_actor != a_exclude && !a_actor->IsDead() && !NonLethal::IsDown(a_actor);
		});
	}

	std::vector<RE::Actor*> CorpsesNearPoint(
		RE::TESObjectREFR*  a_anchor,
		const RE::NiPoint3& a_point,
		float               a_range)
	{
		return Collect(a_anchor, a_point, a_range, [](RE::Actor* a_actor) {
			return a_actor && a_actor->IsDead() && !a_actor->IsPlayerRef();
		});
	}

	RE::Actor* NearestHostile(
		RE::Actor*                     a_caster,
		float                          a_range,
		const std::vector<RE::Actor*>* a_exclude)
	{
		const auto found = HostilesInRange(a_caster, a_range, a_exclude);
		return found.empty() ? nullptr : found.front();
	}

	void BeginFrame()
	{
		g_processReady = false;
		g_processSnap.clear();
	}

	RE::Actor* PickSpellTarget(RE::Actor* a_caster, RE::SpellItem* a_spell)
	{
		if (!a_caster) {
			return nullptr;
		}
		if (IsSelfSpell(a_spell)) {
			return a_caster;
		}

		const float range = Config::Get().HostileRange();
		if (auto* combat = CombatTarget(a_caster)) {
			const float distSq = a_caster->GetPosition().GetSquaredDistance(combat->GetPosition());
			if (distSq <= range * range && IsLivingHostile(combat, a_caster)) {
				return combat;
			}
		}
		return NearestHostile(a_caster, range);
	}
}
