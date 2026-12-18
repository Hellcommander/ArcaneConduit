#include "Intercept.h"

#include <limits>

#include "Config.h"
#include "Detonation.h"
#include "GameRefs.h"
#include "Homing.h"
#include "InterceptQueue.h"
#include "OrbSpawner.h"
#include "ThreatScan.h"

#include "RE/M/MissileProjectile.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

namespace EI::Intercept
{
	namespace
	{
		// A Papyrus cast takes a frame or two to produce its projectile. Wait at
		// least this long before deciding an intercept failed and re-engaging.
		constexpr float kReengageGapSeconds = 2.0f;

		[[nodiscard]] bool IsOrb(RE::MissileProjectile* a_projectile, const ResolvedForms& a_forms)
		{
			const auto base = a_projectile->GetBaseObject();
			return base && a_forms.orbProjectile &&
			       base->GetFormID() == a_forms.orbProjectile->GetFormID();
		}

		// Prefers the target the engine gave the orb at cast time, then falls
		// back to the nearest threat no other orb has taken.
		[[nodiscard]] std::uint32_t AcquireTarget(RE::MissileProjectile* a_orb, std::uint32_t a_orbFormID)
		{
			if (auto* desired = GameRefs::AsMissile(GameRefs::ResolveHandle(a_orb->desiredTargetHandle))) {
				const auto desiredID = static_cast<std::uint32_t>(desired->GetFormID());
				if (InterceptQueue::Claim(a_orbFormID, desiredID)) {
					return desiredID;
				}
			}

			std::uint32_t best = 0;
			float         bestDistance = std::numeric_limits<float>::max();
			for (const auto missileFormID : InterceptQueue::UnclaimedMissiles()) {
				auto* missile = GameRefs::AsMissile(GameRefs::ResolveFormID(missileFormID));
				if (!missile) {
					continue;
				}
				const float distance = GameRefs::DistanceBetween(a_orb, missile);
				if (distance < bestDistance) {
					bestDistance = distance;
					best = missileFormID;
				}
			}

			return best != 0 && InterceptQueue::Claim(a_orbFormID, best) ? best : 0;
		}

		void TickOrb(RE::MissileProjectile* a_orb, const InterceptConfig& a_cfg)
		{
			const auto orbFormID = static_cast<std::uint32_t>(a_orb->GetFormID());

			if (a_cfg.orbLifetime > 0.0f && a_orb->age > a_cfg.orbLifetime) {
				InterceptQueue::RetireOrb(orbFormID);
				Detonation::ExpireOrb(a_orb);
				return;
			}

			auto targetFormID = InterceptQueue::TargetOf(orbFormID);
			if (targetFormID == 0) {
				targetFormID = AcquireTarget(a_orb, orbFormID);
			}
			if (targetFormID == 0) {
				// Nothing left worth chasing; do not leave a stray orb flying.
				Detonation::ExpireOrb(a_orb);
				return;
			}

			auto* missile = GameRefs::AsMissile(GameRefs::ResolveFormID(targetFormID));
			if (!missile) {
				InterceptQueue::Retire(targetFormID);
				InterceptQueue::RetireOrb(orbFormID);
				Detonation::ExpireOrb(a_orb);
				return;
			}

			Homing::Steer(a_orb, missile, a_cfg);

			if (Detonation::TryResolve(a_orb, missile, a_cfg)) {
				InterceptQueue::Retire(targetFormID);
			}
		}

		void TickThreat(
			RE::MissileProjectile* a_missile,
			const InterceptConfig& a_cfg,
			const ResolvedForms&   a_forms,
			RE::TESObjectREFR*     a_playerShip)
		{
			const auto missileFormID = static_cast<std::uint32_t>(a_missile->GetFormID());

			// Already committed and still policy-blocked: nothing to do, and no
			// reason to pay for the qualification checks again.
			if (InterceptQueue::IsTracked(missileFormID) && a_cfg.onePulsePerMissile) {
				return;
			}

			InterceptQueue::PruneDead();
			if (InterceptQueue::ActiveCount() >= a_cfg.maxConcurrentIntercepts &&
				!InterceptQueue::IsTracked(missileFormID)) {
				return;
			}

			ThreatInfo threat{};
			if (!ThreatScan::Qualify(a_missile, a_playerShip, a_cfg, threat)) {
				return;
			}

			if (!InterceptQueue::TryBeginEngagement(
					missileFormID, a_missile->age, a_cfg.onePulsePerMissile, kReengageGapSeconds)) {
				return;
			}

			if (!OrbSpawner::Conjure(a_cfg, a_forms, threat, a_missile, a_playerShip)) {
				// The cast failed, so drop the commitment rather than blocking
				// this missile from ever being engaged again.
				InterceptQueue::Retire(missileFormID);
			}
		}
	}

	void Reset()
	{
		InterceptQueue::Reset();
	}

	void OnMissileTick(RE::MissileProjectile* a_missile)
	{
		if (!a_missile) {
			return;
		}

		const auto& config = Config::Get();
		const auto& cfg = config.Settings();
		const auto& forms = config.Forms();
		if (!cfg.enabled || !forms.Complete()) {
			return;
		}

		auto* playerShip = GameRefs::GetPlayerShip();
		if (!playerShip) {
			if (cfg.requirePlayerPiloting && InterceptQueue::ActiveCount() != 0) {
				InterceptQueue::Reset();
			}
			if (cfg.requirePlayerPiloting) {
				return;
			}
		}

		if (IsOrb(a_missile, forms)) {
			TickOrb(a_missile, cfg);
		} else if (playerShip) {
			TickThreat(a_missile, cfg, forms, playerShip);
		}
	}
}
