#include "Sway.h"
#include "SpellCraft.h"
#include "SpellForms.h"

#include "Config.h"
#include "Spells.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VmBridge.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValues.h"
#include "RE/E/EffectItem.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace ARC::Sway
{
	namespace
	{
		struct Hold
		{
			RE::TESFormID actor{ 0 };
			float         aggDelta{ 0.0f };
			float         assistDelta{ 0.0f };
			float         remaining{ 0.0f };
			bool          frenzy{ false };
            std::uint64_t mind{};
		};

		std::vector<Hold> g_holds;

		[[nodiscard]] float EffectMagnitude(RE::SpellItem* a_spell)
		{
			if (!a_spell || a_spell->listOfEffects.empty() || !a_spell->listOfEffects.front()) {
				return 0.0f;
			}
			return a_spell->listOfEffects.front()->data.magnitude;
		}

		[[nodiscard]] float EffectDuration(RE::SpellItem* a_spell)
		{
			if (!a_spell || a_spell->listOfEffects.empty() || !a_spell->listOfEffects.front()) {
				return 8.0f;
			}
			return std::max(0.1f, static_cast<float>(a_spell->listOfEffects.front()->data.duration));
		}

		[[nodiscard]] float EffectArea(RE::SpellItem* a_spell)
		{
			if (!a_spell || a_spell->listOfEffects.empty() || !a_spell->listOfEffects.front()) {
				return Config::Get().HostileRange();
			}
			const float area = a_spell->listOfEffects.front()->data.area;
			if (area > 0.0f) {
				return area;
			}
			return Config::Get().HostileRange();
		}

		void Restore(const Hold& a_hold)
		{
			auto* actor = a_hold.actor ? RE::TESForm::LookupByID<RE::Actor>(a_hold.actor) : nullptr;
			auto* av = RE::ActorValue::GetSingleton();
			if (!actor || !av) {
				return;
			}
			if (a_hold.aggDelta != 0.0f && av->aggression) {
				actor->ModActorValue(
					RE::ACTOR_VALUE_MODIFIER::kTemporary,
					*av->aggression,
					-a_hold.aggDelta);
			}
			if (a_hold.assistDelta != 0.0f && av->assistance) {
				actor->ModActorValue(
					RE::ACTOR_VALUE_MODIFIER::kTemporary,
					*av->assistance,
					-a_hold.assistDelta);
			}
		}

		void Drop(RE::TESFormID a_id)
		{
			for (auto it = g_holds.begin(); it != g_holds.end();) {
				if (it->actor == a_id) {
					Restore(*it);
					it = g_holds.erase(it);
				} else {
					++it;
				}
			}
		}

		bool ApplyFrenzy(RE::Actor* a_actor, float a_magnitude, float a_duration)
		{
			auto* av = RE::ActorValue::GetSingleton();
			if (!a_actor || !av || !av->aggression || !av->assistance) {
				return false;
			}

			Drop(a_actor->GetFormID());

			const float wantAgg = std::clamp(a_magnitude < 1.0f ? 3.0f : a_magnitude, 1.0f, 3.0f);
			const float dAgg = wantAgg - a_actor->GetActorValue(*av->aggression);
			const float dAssist = 0.0f - a_actor->GetActorValue(*av->assistance);

			if (dAgg != 0.0f) {
				a_actor->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kTemporary, *av->aggression, dAgg);
			}
			if (dAssist != 0.0f) {
				a_actor->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kTemporary, *av->assistance, dAssist);
			}

			g_holds.push_back({ a_actor->GetFormID(), dAgg, dAssist, a_duration, true });
			return true;
		}

		bool ApplyCalm(RE::Actor* a_actor, float a_magnitude, float a_duration)
		{
			auto* av = RE::ActorValue::GetSingleton();
			if (!a_actor || !av || !av->aggression) {
				return false;
			}

			Drop(a_actor->GetFormID());

			const float wantAgg = std::max(0.0f, a_magnitude);
			const float dAgg = wantAgg - a_actor->GetActorValue(*av->aggression);

			if (dAgg != 0.0f) {
				a_actor->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kTemporary, *av->aggression, dAgg);
			}

			a_actor->StopCombat();

			g_holds.push_back({ a_actor->GetFormID(), dAgg, 0.0f, a_duration, false });
			return true;
		}

		[[nodiscard]] RE::NiPoint3 Origin(RE::Actor* a_caster)
		{
			RE::NiPoint3 hit;
			if (Spells::TriggerBranch() && Triggers::LastHit(hit)) {
				return hit;
			}
			if (auto* combat = Targeting::CombatTarget(a_caster)) {
				return combat->GetPosition();
			}
			return a_caster->GetPosition();
		}

		std::uint32_t ApplyCrowd(const std::vector<RE::Actor*>& caught, bool frenzy, float mag, float duration)
		{
			std::uint32_t landed = 0;
			for (auto* victim : caught) {
				if (!victim || victim->IsPlayerRef()) {
					continue;
				}
				if (frenzy ? ApplyFrenzy(victim, mag, duration) : ApplyCalm(victim, mag, duration)) {
					++landed;
				}
			}
			return landed;
		}

		void RidePayloads(
			RE::Actor*                         a_caster,
			const std::vector<RE::Actor*>&     a_victims,
			const std::vector<RE::SpellItem*>* a_payloads)
		{
			if (!a_payloads) {
				return;
			}
			for (auto* victim : a_victims) {
				if (!victim) {
					continue;
				}
				for (auto* payload : *a_payloads) {
					if (!payload || Targeting::IsSwaySpell(payload)) {
						continue;
					}
					(void)VmBridge::CastSpell(a_caster, payload, victim);
				}
			}
		}
	}

    bool BindMind(RE::Actor* actor, std::uint64_t cast, float duration)
    {
        if (!cast || !actor || actor->IsDead() || actor->IsPlayerRef() || !ApplyCalm(actor,0.f,duration)) return false;
        g_holds.back().mind=cast;
        return true;
    }
    bool MindBound(std::uint32_t actor, std::uint64_t cast)
    {
        return cast && std::any_of(g_holds.begin(),g_holds.end(),[&](auto& h){ return h.actor==actor && h.mind==cast; });
    }
    void ReleaseMind(std::uint32_t actor, std::uint64_t cast)
    {
        if (MindBound(actor,cast)) Drop(actor);
    }

	bool ImpactAt(RE::Actor* caster, const RE::NiPoint3& point, Delivery::Kind kind,
		float extent, float secondary)
	{
		if (!caster || kind == Delivery::Kind::None) return false;
		const auto settings = Delivery::Tune(kind, extent, secondary);
		const auto caught = Targeting::ActorsNearPoint(caster, point, FromLegacyUnits(settings.radiusUnits), caster);
		return ApplyCrowd(caught, kind == Delivery::Kind::Frenzy, settings.aggression, settings.duration) != 0;
	}

	bool SpellTargetsOpen()
	{
		for (const auto& hold : g_holds) {
			if (hold.frenzy) {
				return true;
			}
		}
		return false;
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads)
	{
		if (!a_caster || !a_spell) {
			return false;
		}

		const bool frenzy = Targeting::IsFrenzySpell(a_spell);
		const bool calm = Targeting::IsCalmSpell(a_spell);
		if (!frenzy && !calm) {
			return false;
		}

		if (frenzy && !Spells::TriggerBranch()) {
			REX::WARN(
				"[Sway] '{}' is frenzy: it only fires from a spell trigger, not a root tap.",
				a_spell->GetFullName());
			return false;
		}

		const float emitters = static_cast<float>(std::max<std::uint32_t>(1, a_projectiles));
		const float radius = EffectArea(a_spell) * SpellForms::TuningFor(a_spell, 'Z').extent * std::sqrt(emitters);
		const float mag = EffectMagnitude(a_spell);
		const float duration = EffectDuration(a_spell) * SpellForms::TuningFor(a_spell, 'Z').secondary;
		const auto  origin = Origin(a_caster);
		const auto  caught = Targeting::ActorsNearPoint(a_caster, origin, radius, a_caster);

		const auto landed = ApplyCrowd(caught, frenzy, mag, duration);
		if (landed == 0) {
			if (Config::Get().Verbose()) {
				REX::DEBUG(
					"[Sway] '{}' caught nobody in r={:.0f}.",
					a_spell->GetFullName(),
					radius);
			}
			return false;
		}

		RidePayloads(a_caster, caught, a_payloads);

		if (Config::Get().Verbose()) {
			REX::DEBUG(
				"[Sway] {} {} on {} body(ies) r={:.0f} for {:.1f}s ({} emitter(s)).",
				a_spell->GetFullName(),
				frenzy ? "frenzy" : "calm",
				landed,
				radius,
				duration,
				a_projectiles);
		}
		return true;
	}

	void Update(float a_seconds)
	{
		for (auto it = g_holds.begin(); it != g_holds.end();) {
			it->remaining -= a_seconds;
			auto* actor = it->actor ? RE::TESForm::LookupByID<RE::Actor>(it->actor) : nullptr;
			if (it->remaining <= 0.0f || !actor || actor->IsDead()) {
				Restore(*it);
				it = g_holds.erase(it);
				continue;
			}
			++it;
		}
	}

	std::size_t Count()
	{
		return g_holds.size();
	}

	void Collapse()
	{
		for (const auto& hold : g_holds) {
			Restore(hold);
		}
		g_holds.clear();
	}

	void Clear()
	{
		g_holds.clear();
	}
}
