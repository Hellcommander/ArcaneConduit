#include "Ward.h"
#include "SpellForms.h"
#include "SpellCraft.h"

#include "Config.h"
#include "Construct.h"
#include "Essence.h"
#include "Kinetics.h"
#include "Motion.h"
#include "Overheat.h"
#include "Targeting.h"
#include "Tether.h"
#include "Triggers.h"
#include "VmBridge.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValues.h"
#include "RE/E/EffectItem.h"
#include "RE/P/PlayerCamera.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "Util/FormLookup.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace ARC::Ward
{
	namespace
	{
		struct Plate
		{
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;

			float budget{ 0.0f };
			float captured{ 0.0f };
			float remaining{ 0.0f };
			float lastHealth{ 0.0f };
			float sincePayload{ 0.0f };
			bool  sampled{ false };
			bool  shaderOn{ false };
			std::string returnEffects;
			bool  openingOnly{ false };
			std::uint32_t stack{ 1 };
		};

		Plate g_plate;
		bool  g_live{ false };

		[[nodiscard]] bool IronSights()
		{
			auto* camera = RE::PlayerCamera::GetSingleton();
			if (!camera || !camera->currentState) {
				return false;
			}
			return camera->QCameraEquals(RE::CameraState::kIronSights);
		}

		[[nodiscard]] float HealthOf(RE::Actor* a_actor)
		{
			const auto av = RE::ActorValue::GetSingleton();
			if (!a_actor || !av || !av->health) {
				return 0.0f;
			}
			return a_actor->GetActorValue(*av->health);
		}

		void RestoreHealth(RE::Actor* a_actor, float a_amount)
		{
			if (!a_actor || a_amount <= 0.0f) {
				return;
			}
			const auto av = RE::ActorValue::GetSingleton();
			if (!av || !av->health) {
				return;
			}
			a_actor->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, *av->health, a_amount);
		}

		[[nodiscard]] float SpellMagnitude(RE::SpellItem* a_spell)
		{
			if (!a_spell || a_spell->listOfEffects.empty() || !a_spell->listOfEffects.front()) {
				return 0.0f;
			}
			return std::max(0.0f, a_spell->listOfEffects.front()->data.magnitude);
		}

		[[nodiscard]] float SpellDuration(RE::SpellItem* a_spell)
		{
			if (!a_spell || a_spell->listOfEffects.empty() || !a_spell->listOfEffects.front()) {
				return 0.0f;
			}
			return std::max(0.0f, static_cast<float>(a_spell->listOfEffects.front()->data.duration));
		}

		[[nodiscard]] RE::TESFormID ShaderID()
		{
			static bool          tried = false;
			static RE::TESFormID id = 0;
			if (tried) {
				return id;
			}
			tried = true;
			const auto& name = Config::Get().WardShader();
			if (name.empty()) {
				return 0;
			}
			if (auto* form = SFCF::Forms::ByEditorID(name)) {
				id = form->GetFormID();
			} else {
				REX::WARN("[Ward] effect shader '{}' not found; the plate will be invisible.", name);
			}
			return id;
		}

		void StopFx(RE::Actor* a_caster)
		{
			if (!g_plate.shaderOn) {
				return;
			}
			g_plate.shaderOn = false;
			if (const auto shader = ShaderID(); shader && a_caster) {
				(void)VmBridge::StopShader(shader, a_caster);
			}
		}

		void PlayFx(RE::Actor* a_caster, float a_duration)
		{
			if (g_plate.shaderOn || !a_caster) {
				return;
			}
			const auto shader = ShaderID();
			if (!shader) {
				return;
			}
			g_plate.shaderOn = VmBridge::PlayShader(shader, a_caster, std::max(a_duration, 1.0f));
		}

		[[nodiscard]] RE::Actor* ReturnTarget(RE::Actor* a_caster)
		{
			if (auto* combat = Targeting::CombatTarget(a_caster)) {
				return combat;
			}
			return Targeting::NearestHostile(a_caster, Config::Get().WardReturnRange());
		}

		void Redirect(RE::Actor* a_caster, RE::Actor* a_victim, float a_energy)
		{
			if (!a_caster || !a_victim || a_victim == a_caster || a_victim->IsDead() || a_energy <= 0.0f) {
				return;
			}

			const auto& cfg = Config::Get();
			const float returned = std::min(a_energy * cfg.WardRedirect(), cfg.WardMaxReturn());
			if (returned > 0.0f) {
				Kinetics::ApplyDamage(a_victim, returned);
				if (g_plate.returnEffects.empty()) Triggers::ReportImpact();
			}

			const float shove = std::clamp(returned * cfg.WardShovePerDamage(), 0.0f, 20.0f);
			if (shove >= 1.0f) {
				(void)Motion::Shove(a_caster, a_victim, shove);
			}

			if (g_plate.sincePayload < cfg.WardPayloadCooldown()) {
				return;
			}
			g_plate.sincePayload = 0.0f;

			if (!g_plate.returnEffects.empty()) {
				auto* hit = SpellForms::Craft(g_plate.returnEffects, 0, a_caster);
				if (hit && hit->hostileCount > 0)
					(void)VmBridge::CastSpell(a_caster, hit, a_victim);
				return;
			}
			if (auto* spell = g_plate.spell ?
					RE::TESForm::LookupByID<RE::SpellItem>(g_plate.spell) :
					nullptr) {
				if (spell->hostileCount > 0) {
					(void)VmBridge::CastSpell(a_caster, spell, a_victim);
				}
			}
			for (const auto id : g_plate.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
		}

		void DumpBank(RE::Actor* a_caster)
		{
			if (!a_caster || g_plate.captured <= 0.0f) {
				return;
			}
			if (auto* victim = ReturnTarget(a_caster)) {
				if (Config::Get().Verbose()) {
					REX::DEBUG(
						"[Ward] dumping {:.0f} stored energy into '{}'.",
						g_plate.captured,
						victim->GetDisplayFullName());
				}
				Redirect(a_caster, victim, g_plate.captured);
			}
			g_plate.captured = 0.0f;
		}

		void Drop(const char* a_why)
		{
			if (!g_live) {
				return;
			}
			auto* caster = g_plate.caster ? RE::TESForm::LookupByID<RE::Actor>(g_plate.caster) : nullptr;
			DumpBank(caster);
			const float leftover = g_plate.budget;
			StopFx(caster);
			if (g_plate.returnEffects.empty() && leftover > 0.0f) {
				const auto pos = caster ? caster->GetPosition() : RE::NiPoint3{};
				Construct::Dump(caster, pos, leftover, 0.0f);
			}
			if (Config::Get().Verbose()) {
				REX::DEBUG("[Ward] closed ({}); budget {:.0f} left.", a_why, leftover);
			}
			g_live = false;
			g_plate = {};
		}

		void Silence()
		{
			if (!g_live) {
				return;
			}
			auto* caster = g_plate.caster ? RE::TESForm::LookupByID<RE::Actor>(g_plate.caster) : nullptr;
			StopFx(caster);
			g_live = false;
			g_plate = {};
		}
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads)
	{
		if (!a_caster || !a_spell || !Config::Get().WardEnabled()) {
			return false;
		}

		const auto& cfg = Config::Get();

		if (!Tether::SelfTicking()) {
			REX::WARN(
				"[Ward] refused '{}': timed warding needs the SFSE frame tick. "
				"Papyrus cannot parry in time.",
				a_spell->GetFullName());
			return false;
		}

		if (g_live) {
			Drop("replaced");
		}

		const float emitters = static_cast<float>(std::max<std::uint32_t>(1, a_projectiles));
		const auto traits = SpellForms::TraitsFor(a_spell);
		const bool paired = traits.paired.tuning.variant == "Ward";
		const bool impact = paired || (traits.tuning.projectileImpact && traits.tuning.variant == "Ward");
		const float mag = impact ? 0.f : SpellMagnitude(a_spell);
		const float magScale = mag > 0.0f ? (mag / std::max(1.0f, cfg.WardMagnitudeRef())) : 1.0f;

		float window = impact ? cfg.WardWindow() : SpellDuration(a_spell);
		if (window <= 0.0f) {
			window = cfg.WardWindow();
		}
		const auto tuning = paired ? traits.paired.tuning : SpellForms::TuningFor(a_spell, 'W');
		window = std::clamp(window * tuning.secondary, cfg.WardWindowMin(), cfg.WardWindowMax());
		window *= std::sqrt(emitters);

		g_plate = {};
		g_plate.caster = a_caster->GetFormID();
		g_plate.spell = impact ? 0u : a_spell->GetFormID();
		if (impact) g_plate.returnEffects = traits.piercePayload;
		g_plate.budget = cfg.WardAbsorb() * tuning.extent * magScale * emitters;
		g_plate.remaining = window;
		g_plate.stack = std::max<std::uint32_t>(1, a_projectiles);
		g_plate.lastHealth = HealthOf(a_caster);
		g_plate.sampled = true;
		g_plate.sincePayload = cfg.WardPayloadCooldown();

		if (a_payloads) {
			for (auto* payload : *a_payloads) {
				if (payload && payload != a_spell) {
					g_plate.payloads.push_back(payload->GetFormID());
				}
			}
		}

		g_live = true;
		PlayFx(a_caster, window);

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[Ward] window '{:.2f}s' absorb={:.0f} on '{}' ({} emitter(s)).",
				window,
				g_plate.budget,
				a_spell->GetFullName(),
				a_projectiles);
		}

		if (!impact) Construct::Spawn(a_caster, window);
		return true;
	}

	void OpenShieldWindow(RE::Actor* a_caster, RE::SpellItem* a_spell, std::uint32_t a_projectiles)
	{
		// Do not consume a separately cast ward or apply the cloak payload a second time.
		if (!g_live && Fire(a_caster, a_spell, a_projectiles, nullptr)) {
			g_plate.openingOnly = true;
		}
	}

	void Update(float a_seconds)
	{
		if (!g_live || a_seconds <= 0.0f) {
			return;
		}

		const auto& cfg = Config::Get();
		auto*       caster = g_plate.caster ? RE::TESForm::LookupByID<RE::Actor>(g_plate.caster) : nullptr;
		if (!caster || caster->IsDead()) {
			Drop("caster gone");
			return;
		}

		g_plate.sincePayload += a_seconds;

		const bool holding = g_plate.returnEffects.empty() && !g_plate.openingOnly && cfg.WardHoldOnIronSights() && IronSights();
		if (holding) {
			const float cost = cfg.WardHoldEssencePerSecond() * a_seconds;
			if (cost > 0.0f && Essence::Get(caster) >= cost) {
				Essence::Drain(caster, cost);
			} else {
				Drop("hold starved");
				return;
			}
		} else {
			g_plate.remaining -= a_seconds;
			if (g_plate.remaining <= 0.0f) {
				Drop("window closed");
				return;
			}
		}

		const float health = HealthOf(caster);
		if (!g_plate.sampled) {
			g_plate.lastHealth = health;
			g_plate.sampled = true;
			return;
		}

		const float drop = g_plate.lastHealth - health;
		if (drop <= 0.05f) {
			g_plate.lastHealth = health;
			return;
		}

		if (Overheat::Searing()) {
			g_plate.lastHealth = health;
			return;
		}

		const float caught = std::min(drop, g_plate.budget);
		if (caught <= 0.0f) {
			Drop("saturated");
			return;
		}

		RestoreHealth(caster, caught);
		g_plate.budget -= caught;
		g_plate.lastHealth = HealthOf(caster);

		if (auto* victim = ReturnTarget(caster)) {
			Redirect(caster, victim, caught);
			if (cfg.Verbose()) {
				REX::DEBUG(
					"[Ward] redirected {:.1f} into '{}' ({:.0f} budget left, {:.2f}s).",
					caught,
					victim->GetDisplayFullName(),
					g_plate.budget,
					g_plate.remaining);
			}
		} else {
			g_plate.captured += caught;
			if (cfg.Verbose()) {
				REX::DEBUG(
					"[Ward] banked {:.1f} with nobody to return it to ({:.0f} stored).",
					caught,
					g_plate.captured);
			}
		}

		if (g_plate.budget <= 0.0f) {
			Drop("saturated");
		}
	}

	std::size_t Count()
	{
		return g_live ? 1 : 0;
	}

	void Clear()
	{
		Silence();
	}

	void Collapse()
	{
		Drop("loadout swap");
	}
}
