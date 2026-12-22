#include "ChainTether.h"

#include "Config.h"
#include "FieldImpact.h"
#include "Kinetics.h"
#include "Motion.h"
#include "Targeting.h"
#include "Tether.h"
#include "Triggers.h"
#include "VmBridge.h"

#include "RE/A/Actor.h"
#include "RE/S/SpellItem.h"

#include "REX/LOG.h"

#include <algorithm>
#include <vector>

namespace ARC::ChainTether
{
	namespace
	{
		// Newton's third law: the tether pulls both ends. The anchor receives an
		// equal and opposite impulse, so its own velocity change is J / m_anchor
		// -- chaining something heavy to something light drags the light one.
		void ApplyReaction(RE::Actor* a_anchor, RE::Actor* a_victim, float a_impulse)
		{
			const auto& cfg = Config::Get();
			if (!cfg.ChainNewtonReaction() || a_impulse <= 0.0f) {
				return;
			}

			const float anchorMass = Kinetics::MassOf(a_anchor);
			if (anchorMass <= 0.0f) {
				return;
			}

			(void)Motion::Yank(a_anchor, a_victim, a_impulse);

			const float anchorSpeed = a_impulse / anchorMass;
			const float anchorEnergy = 0.5f * anchorMass * anchorSpeed * anchorSpeed;
			Kinetics::ApplyDamage(
				a_anchor,
				anchorEnergy * cfg.ChainEnergyToDamage() * cfg.ChainLaunchShare());
			Kinetics::Track(a_anchor, nullptr);
		}
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		const FieldDelivery::Impact*       impact,
		RE::Actor*                         struck)
	{
		if (!a_caster || !a_spell) {
			return false;
		}

		const auto& cfg = Config::Get();
		const auto  chains = std::max<std::uint32_t>(1, a_projectiles);
		// Extra projectiles reach further as well as pulling harder, so a
		// multi-chain cast is wider *and* stronger rather than one or the other.
		const auto maxLinks = impact ?
			std::clamp(static_cast<unsigned>(cfg.ChainMaxLinks()*impact->traits.tuning.secondary+.5f),1u,12u) :
			std::max<std::uint32_t>(1, cfg.ChainMaxLinks()) + (chains - 1);

		std::vector<RE::Actor*> chain;
		chain.reserve(maxLinks);

		// Prefer the thing the player is already shooting, then the nearest body.
		const float reach = impact ? FromLegacyUnits(cfg.ChainJumpRange())*impact->traits.tuning.extent : cfg.ChainJumpRange();
		if (impact) {
			if (struck && struck!=a_caster && !struck->IsDead() && struck->IsHostileToActor(a_caster))
				chain.push_back(struck);
			else {
				const auto nearby = Targeting::HostilesNearPoint(a_caster,impact->point,reach);
				if (nearby.empty()) return false;
				chain.push_back(nearby.front());
			}
		} else if (auto* combat = Targeting::CombatTarget(a_caster)) {
			const float dist = a_caster->GetPosition().GetDistance(combat->GetPosition());
			if (dist <= cfg.ChainHookRange() && combat->IsHostileToActor(a_caster) && !combat->IsDead()) {
				chain.push_back(combat);
			}
		}
		if (chain.empty()) {
			if (auto* first = Targeting::NearestHostile(a_caster, cfg.ChainHookRange())) {
				chain.push_back(first);
			}
		}
		if (chain.empty()) {
			if (cfg.Verbose()) {
				REX::DEBUG("[Chain] no hostile in hook range.");
			}
			return false;
		}

		while (chain.size() < maxLinks) {
			RE::Actor* next = nullptr;
			if (impact) {
				for (auto* actor : Targeting::HostilesNearPoint(a_caster,chain.back()->GetPosition(),reach)) {
					if (std::find(chain.begin(),chain.end(),actor)==chain.end()) { next=actor; break; }
				}
			} else next = Targeting::NearestHostile(chain.back(),reach,&chain);
			if (!next) {
				break;
			}
			chain.push_back(next);
		}

		bool any = false;
		for (std::size_t i = 0; i < chain.size(); ++i) {
			auto* victim = chain[i];
			if ((impact && victim==struck) || VmBridge::CastSpell(a_caster, a_spell, victim)) {
				any = true;
			}

			// A mutation's element lands on every link, not just the first, so
			// the whole chain carries it. Failures are ignored on purpose: a
			// payload that will not apply should cost the chain a burn, not the
			// hook it already landed.
			if (a_payloads) {
				for (auto* payload : *a_payloads) {
					if (payload && payload != a_spell) {
						(void)VmBridge::CastSpell(a_caster, payload, victim);
					}
				}
			}

			if (i == 0) {
				continue;  // the first link is the anchor; nothing pulls it yet
			}

			auto* anchor = chain[i - 1];

			// Solve the tether before moving anything, so the impulse Havok gets
			// and the damage the victim takes come from the same numbers.
			const float stretch = victim->GetPosition().GetDistance(anchor->GetPosition());
			const auto  yank = Kinetics::Solve(
                Kinetics::MassOf(victim),
                stretch,
                cfg.ChainStiffness(),
                cfg.ChainMaxSpeed(),
                chains);
			if (yank.impulse <= 0.0f) {
				continue;
			}

			(void)Motion::Yank(victim, anchor, yank.impulse);
			Triggers::SampleTension(yank.speed);

			// Only part of the energy is billed to the wrench itself. The rest
			// is left for whatever the body hits, which Kinetics measures, so
			// the same kinetic energy is never charged twice.
			Kinetics::ApplyDamage(victim, yank.damage * cfg.ChainLaunchShare());
			Kinetics::Track(victim, a_caster);
			ApplyReaction(anchor, victim, yank.impulse);

			if (cfg.Verbose()) {
				REX::DEBUG(
					"[Chain] link {}: stretch {:.0f}u, mass {:.1f}, x{:.1f} chains, "
					"v {:.1f}, J {:.0f}, E {:.0f} -> {:.1f} launch damage.",
					i + 1,
					stretch,
					yank.mass,
					yank.stack,
					yank.speed,
					yank.impulse,
					yank.energy,
					yank.damage * cfg.ChainLaunchShare());
			}
		}

		// The hooks outlive the cast: this is what makes the chain a two-stage
		// weapon rather than a one-shot shove.
		Tether::Attach(a_caster, chain, chains);
		if (!impact) Triggers::ReportImpact();

		if (cfg.Verbose()) {
			REX::DEBUG("[Chain] hooked {} target(s) with {} chain(s).", chain.size(), chains);
		}
		return any;
	}
}
