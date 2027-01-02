#include "Cloak.h"
#include "FieldContact.h"
#include "SpellForms.h"
#include "SpellCraft.h"

#include "Config.h"
#include "Construct.h"
#include "Essence.h"
#include "Kinetics.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VmBridge.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/P/PlayerCamera.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace ARC::Cloak
{
	namespace
	{
		struct Shroud
		{
			SpellForms::FieldContact contact;
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;

			float radius{ 0.0f };
			float remaining{ 0.0f };
			float life0{ 0.0f };
			float energy{ 0.0f };
			float sinceTick{ 0.0f };
			std::uint32_t stack{ 1 };
		};

		Shroud g_shroud;
		bool   g_live{ false };

		[[nodiscard]] bool IronSights()
		{
			auto* camera = RE::PlayerCamera::GetSingleton();
			if (!camera || !camera->currentState) {
				return false;
			}
			return camera->QCameraEquals(RE::CameraState::kIronSights);
		}

		[[nodiscard]] float Leftover()
		{
			if (!g_live) {
				return 0.0f;
			}
			return g_shroud.energy * std::max(g_shroud.remaining, 0.0f);
		}

		void Dump(RE::Actor* a_caster)
		{
			if (!g_live) {
				return;
			}
			const auto leftover = Leftover();
			const auto pos = a_caster ? a_caster->GetPosition() : RE::NiPoint3{};
			if (!g_shroud.contact.Bound()) Construct::Dump(a_caster, pos, 0.0f, leftover);
			g_live = false;
			g_shroud = {};
		}

		void TickPayloads(RE::Actor* a_caster, float a_elapsed)
		{
			const auto& cfg = Config::Get();
			const auto  hostiles = Targeting::HostilesInRange(a_caster, g_shroud.radius);
			if (hostiles.empty()) {
				return;
			}

			if (!g_shroud.contact.Bound()) Triggers::ReportImpact();

			const float raw = g_shroud.energy * cfg.CloakEnergyToDamage() * a_elapsed;
			const float damage = std::min(raw, cfg.CloakMaxDamage());

			auto* spell = g_shroud.spell ?
				RE::TESForm::LookupByID<RE::SpellItem>(g_shroud.spell) :
				nullptr;

			for (auto* victim : hostiles) {
				if (!victim || victim->IsDead()) {
					continue;
				}
				if (damage > 0.0f) {
					Kinetics::ApplyDamage(victim, damage);
				}
				if (g_shroud.contact.Bound()) {
					g_shroud.contact.Apply(a_caster, victim);
				} else if (spell) {
					(void)VmBridge::CastSpell(a_caster, spell, victim);
				}
				for (const auto id : g_shroud.payloads) {
					if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
						(void)VmBridge::CastSpell(a_caster, payload, victim);
					}
				}
			}
		}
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

		const auto& cfg = Config::Get();
		if (!cfg.CloakEnabled()) {
			return false;
		}

		if (g_live) {
			auto* previous = g_shroud.caster ?
				RE::TESForm::LookupByID<RE::Actor>(g_shroud.caster) :
				nullptr;
			Dump(previous);
		}

		const float emitters = static_cast<float>(std::max<std::uint32_t>(1, a_projectiles));
		g_shroud.caster = a_caster->GetFormID();
		const auto traits = SpellForms::TraitsFor(a_spell);
		const bool paired = traits.paired.tuning.variant == "Cloak";
		const bool impact = paired || (traits.tuning.projectileImpact && traits.tuning.variant == "Cloak");
		g_shroud.spell = impact ? 0u : a_spell->GetFormID();
		g_shroud.stack = std::max<std::uint32_t>(1, a_projectiles);
		const auto tuning = paired ? traits.paired.tuning : SpellForms::TuningFor(a_spell, 'C');
		g_shroud.radius = cfg.CloakRadius() * tuning.extent * std::sqrt(emitters);
		g_shroud.energy = cfg.CloakPower() * emitters;
		g_shroud.remaining = cfg.CloakDuration() * tuning.secondary;
		g_shroud.life0 = g_shroud.remaining;
		if (impact) {
			g_shroud.radius = FromLegacyUnits(g_shroud.radius);
			g_shroud.contact.BindActorEffects(traits.piercePayload);
			g_shroud.contact.Prepare(g_shroud.life0, cfg.CloakTickInterval());
		}
		g_shroud.sinceTick = 0.0f;
		g_shroud.payloads.clear();
		if (a_payloads) {
			for (auto* payload : *a_payloads) {
				if (payload && payload != a_spell) {
					g_shroud.payloads.push_back(payload->GetFormID());
				}
			}
		}
		g_live = true;

		TickPayloads(a_caster, cfg.CloakTickInterval());
		if (!g_shroud.contact.Bound()) Construct::Spawn(a_caster, g_shroud.life0);

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[Cloak] shroud up: r={:.0f} {:.1f}s x{} emitter(s).",
				g_shroud.radius,
				g_shroud.remaining,
				g_shroud.stack);
		}
		return true;
	}

	void Update(float a_seconds)
	{
		if (!g_live || a_seconds <= 0.0f) {
			return;
		}

		const auto& cfg = Config::Get();
		auto*       caster = g_shroud.caster ?
			RE::TESForm::LookupByID<RE::Actor>(g_shroud.caster) :
			nullptr;
		if (!caster) {
			g_live = false;
			g_shroud = {};
			return;
		}

		const float tax = cfg.CloakEssencePerSecond() * a_seconds;
		if (tax > 0.0f && !Essence::Spend(caster, tax)) {
			if (cfg.Verbose()) {
				REX::DEBUG("[Cloak] starved; collapsing.");
			}
			if (!g_shroud.contact.Bound()) Construct::Wound(cfg.ConstructTriggerStress());
			g_live = false;
			g_shroud = {};
			return;
		}

		const bool holding = !g_shroud.contact.Bound() && cfg.CloakHoldOnIronSights() && IronSights() && caster->IsPlayerRef();
		if (holding) {
			const float holdTax = cfg.CloakHoldEssencePerSecond() * a_seconds;
			if (holdTax > 0.0f && !Essence::Spend(caster, holdTax)) {
				Dump(caster);
				return;
			}
		} else {
			g_shroud.remaining -= a_seconds;
			if (g_shroud.remaining <= 0.0f) {
				Dump(caster);
				return;
			}
		}

		g_shroud.sinceTick += a_seconds;
		const float interval = std::max(0.05f, cfg.CloakTickInterval());
		if (g_shroud.sinceTick >= interval) {
			TickPayloads(caster, g_shroud.sinceTick);
			g_shroud.sinceTick = 0.0f;
		}
	}

	std::size_t Count()
	{
		return g_live ? 1 : 0;
	}

	void Clear()
	{
		g_live = false;
		g_shroud = {};
	}

	void Collapse()
	{
		auto* caster = g_shroud.caster ? RE::TESForm::LookupByID<RE::Actor>(g_shroud.caster) : nullptr;
		Dump(caster);
	}
}
