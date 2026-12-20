#include "Boost.h"
#include "WorldRay.h"
#include "FieldImpact.h"
#include "SpellCraft.h"
#include "SpellForms.h"

#include "Config.h"
#include "Construct.h"
#include "Essence.h"
#include "Kinetics.h"
#include "PlanetContext.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VmBridge.h"

#include "Util/FormLookup.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValueInfo.h"
#include "RE/A/ActorValues.h"
#include "RE/N/NiPoint.h"
#include "RE/P/PlayerCamera.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace ARC::Boost
{
	namespace
	{
		struct Burst
		{
			bool impact{};
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;

			RE::NiPoint3 dir;
			float        remaining{ 0.0f };
			float        life0{ 0.0f };
			float        energy{ 0.0f };
			float        wakeRadius{ 0.0f };
			float        beamRange{ 0.0f };
			float        beamRadius{ 0.0f };
			float        sinceTick{ 0.0f };
			float        startZ{ 0.0f };
			float        lastZ{ 0.0f };
			std::uint32_t stack{ 1 };
			bool          hovering{ false };
			bool          dashed{ false };
		};

		Burst g_burst;
		bool  g_live{ false };

		RE::ActorValueInfo* g_fuel{ nullptr };
		RE::ActorValueInfo* g_active{ nullptr };
		RE::ActorValueInfo* g_highG{ nullptr };
		RE::ActorValueInfo* g_lowG{ nullptr };
		RE::ActorValueInfo* g_thrust{ nullptr };

		[[nodiscard]] bool IronSights()
		{
			auto* camera = RE::PlayerCamera::GetSingleton();
			if (!camera || !camera->currentState) {
				return false;
			}
			return camera->QCameraEquals(RE::CameraState::kIronSights);
		}

		[[nodiscard]] RE::NiPoint3 Aim(RE::Actor* a_caster)
		{
			const float yaw = a_caster->GetAngleZ();
			const float pitch = a_caster->GetAngleX();
			const float flat = std::cos(pitch);
			RE::NiPoint3 dir{ std::sin(yaw) * flat, std::cos(yaw) * flat, -std::sin(pitch) };
			if (dir.Unitize() <= 0.0f) {
				return RE::NiPoint3{ 0.0f, 1.0f, 0.0f };
			}
			return dir;
		}

		[[nodiscard]] float AvOr(RE::Actor* a_actor, RE::ActorValueInfo* a_info, float a_fallback)
		{
			if (!a_actor || !a_info) {
				return a_fallback;
			}
			const float v = a_actor->GetActorValue(*a_info);
			return v > 0.01f ? v : a_fallback;
		}

		[[nodiscard]] float GravityDampen(RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();
			const float g = PlanetContext::LocalGravity();
			if (g > 1.05f) {
				return std::clamp(AvOr(a_caster, g_highG, cfg.BoostHighGDamp()), 0.2f, 1.5f);
			}
			if (g < 0.95f) {
				return std::clamp(AvOr(a_caster, g_lowG, cfg.BoostLowGDamp()), 0.2f, 1.5f);
			}
			return 1.0f;
		}

		void SetBoosting(RE::Actor* a_actor, bool a_on)
		{
			if (!a_actor || !g_active) {
				return;
			}
			a_actor->SetActorValue(*g_active, a_on ? 1.0f : 0.0f);
		}

		void DrainFuel(RE::Actor* a_actor, float a_seconds)
		{
			const auto& cfg = Config::Get();
			if (!a_actor || !g_fuel || cfg.BoostFuelPerSecond() <= 0.0f || a_seconds <= 0.0f) {
				return;
			}
			const float have = a_actor->GetActorValue(*g_fuel);
			if (have <= 0.0f) {
				return;
			}
			const float take = std::min(have, cfg.BoostFuelPerSecond() * a_seconds);
			a_actor->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, *g_fuel, -take);
		}

		void ApplyPayloads(RE::Actor* a_caster, RE::Actor* a_victim)
		{
			if (!a_victim || a_victim->IsDead() || a_victim == a_caster) {
				return;
			}
			for (const auto id : g_burst.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
		}

		void TickWake(RE::Actor* a_caster)
		{
			const auto hostiles = Targeting::HostilesInRange(a_caster, g_burst.wakeRadius);
			if (hostiles.empty()) {
				return;
			}

			Triggers::ReportImpact();
			const float damage = std::min(
				g_burst.energy * Config::Get().BoostEnergyToDamage(),
				Config::Get().BoostMaxDamage());

			for (auto* victim : hostiles) {
				if (!victim || victim->IsDead()) {
					continue;
				}
				if (damage > 0.0f) {
					Kinetics::ApplyDamage(victim, damage);
				}
				ApplyPayloads(a_caster, victim);
			}
		}

		void TickBeam(RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();
			const auto  origin = a_caster->GetPosition();
			const auto  dir = Aim(a_caster);
			const auto  tip = origin + dir * g_burst.beamRange;
			const auto  hostiles = Targeting::HostilesInRange(
				a_caster,
				g_burst.beamRange + g_burst.beamRadius);
			if (hostiles.empty()) {
				return;
			}

			Triggers::ReportImpact();
			const float damage = std::min(
				g_burst.energy * cfg.BoostEnergyToDamage(),
				cfg.BoostMaxDamage());

			for (auto* victim : hostiles) {
				if (!victim || victim->IsDead()) {
					continue;
				}
				const auto  pos = victim->GetPosition();
				const auto  span = tip - origin;
				const float lenSq = span.SqrLength();
				float       t = 0.0f;
				if (lenSq > 0.0001f) {
					t = std::clamp((pos - origin).Dot(span) / lenSq, 0.0f, 1.0f);
				}
				const auto closest = origin + span * t;
				if (pos.GetDistance(closest) > g_burst.beamRadius) {
					continue;
				}
				if (damage > 0.0f) {
					Kinetics::ApplyDamage(victim, damage);
				}
				ApplyPayloads(a_caster, victim);
			}
		}

		void Slam(RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();
			const float height = g_burst.impact ? FromLegacyUnits(cfg.BoostSlamHeight()) : cfg.BoostSlamHeight();
			if (!a_caster || height <= 0.0f || !g_burst.dashed) {
				return;
			}
			const float drop = g_burst.startZ - a_caster->GetPosition().z;
			if (drop < height) {
				return;
			}

			const float scale = std::clamp(drop / height, 1.0f, 3.0f);
			const float damage = std::min(
				g_burst.energy * cfg.BoostEnergyToDamage() * scale,
				cfg.BoostMaxDamage() * scale);
			const auto hostiles = Targeting::HostilesInRange(a_caster, (g_burst.impact ? FromLegacyUnits(cfg.BoostSlamRadius()) : cfg.BoostSlamRadius()));
			Triggers::ReportImpact();
			for (auto* victim : hostiles) {
				if (!victim || victim->IsDead()) {
					continue;
				}
				if (damage > 0.0f) {
					Kinetics::ApplyDamage(victim, damage);
				}
				ApplyPayloads(a_caster, victim);
			}
			if (cfg.Verbose()) {
				REX::DEBUG("[Boost] slam drop={:.0f} dmg={:.1f} n={}", drop, damage, hostiles.size());
			}
		}

		void Dump(RE::Actor* a_caster)
		{
			if (!g_live) {
				return;
			}
			if (a_caster) {
				VmBridge::StopDash(a_caster);
				Slam(a_caster);
				SetBoosting(a_caster, false);
				const auto leftover = g_burst.energy * std::max(g_burst.remaining, 0.0f);
				if (!g_burst.impact) Construct::Dump(a_caster, a_caster->GetPosition(), 0.0f, leftover);
			}
			g_live = false;
			g_burst = {};
		}

		void LaunchDash(RE::Actor* a_caster, const FieldDelivery::Impact* impact)
		{
			const auto& cfg = Config::Get();
			const auto  origin = a_caster->GetPosition();
			g_burst.dir = Aim(a_caster);
			const float damp = GravityDampen(a_caster);
			const float thrust = AvOr(a_caster, g_thrust, 1.0f);
			float speed = std::max(
				1.0f,
				cfg.BoostThrust() * thrust * damp * static_cast<float>(g_burst.stack));
			float range = PlanetContext::Range(cfg.BoostDashRange()) * damp *
				std::sqrt(static_cast<float>(g_burst.stack));
			if (impact) {
				g_burst.dir = impact->point - origin;
				const float distance = g_burst.dir.Unitize();
				range = std::min(FromLegacyUnits(range), distance - .65f);
				if (!(range > .05f)) return;
				const auto chest = origin + RE::NiPoint3{0.f, 0.f, .9f};
				const auto wall = WorldRay::CastFor(a_caster, chest, chest + g_burst.dir * range);
				if (wall.hit) range = std::min(range, wall.distance - .65f);
				if (!(range > .05f)) return;
				speed = FromLegacyUnits(speed);
			}
			const auto dest = origin + g_burst.dir * range;
			if (VmBridge::DashCaster(a_caster, dest, speed)) {
				g_burst.dashed = true;
			}
			if (cfg.Verbose()) {
				REX::DEBUG(
					"[Boost] dash g={:.2f} damp={:.2f} speed={:.0f} range={:.0f}",
					PlanetContext::LocalGravity(),
					damp,
					speed,
					range);
			}
		}
	}

	void Init()
	{
		g_fuel = SFCF::Forms::ByEditorID<RE::ActorValueInfo>("BoostpackFuel");
		g_active = SFCF::Forms::ByEditorID<RE::ActorValueInfo>("BoostpackActive");
		g_highG = SFCF::Forms::ByEditorID<RE::ActorValueInfo>("BoostpackHighGravityDampeningMult");
		g_lowG = SFCF::Forms::ByEditorID<RE::ActorValueInfo>("BoostpackLowGravityDampeningMult");
		g_thrust = SFCF::Forms::ByEditorID<RE::ActorValueInfo>("BoostpackThrustInitial");
		REX::INFO(
			"[Boost] AVs fuel={} active={} highG={} lowG={} thrust={}",
			g_fuel ? g_fuel->formID : 0,
			g_active ? g_active->formID : 0,
			g_highG ? g_highG->formID : 0,
			g_lowG ? g_lowG->formID : 0,
			g_thrust ? g_thrust->formID : 0);
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		const FieldDelivery::Impact* impact)
	{
		if (!a_caster || !a_spell) {
			return false;
		}

		const auto& cfg = Config::Get();
		if (!cfg.BoostEnabled()) {
			return false;
		}

		if (g_live) {
			auto* previous = g_burst.caster ?
				RE::TESForm::LookupByID<RE::Actor>(g_burst.caster) :
				nullptr;
			Dump(previous);
		}

		const float emitters = static_cast<float>(std::max<std::uint32_t>(1, a_projectiles));
		g_burst.caster = a_caster->GetFormID();
		g_burst.impact = impact != nullptr;
		g_burst.spell = impact ? 0u : a_spell->GetFormID();
		g_burst.stack = std::max<std::uint32_t>(1, a_projectiles);
		g_burst.energy = cfg.BoostPower() * emitters;
		g_burst.wakeRadius = cfg.BoostWakeRadius() * SpellForms::TuningFor(a_spell, 'K').extent * std::sqrt(emitters);
		if (impact) g_burst.wakeRadius = FromLegacyUnits(g_burst.wakeRadius);
		g_burst.beamRange = PlanetContext::Range(cfg.BoostBeamRange()) * std::sqrt(emitters);
		g_burst.beamRadius = cfg.BoostBeamRadius() * SpellForms::TuningFor(a_spell, 'K').extent;
		g_burst.remaining = cfg.BoostDuration() * SpellForms::TuningFor(a_spell, 'K').secondary;
		g_burst.life0 = g_burst.remaining;
		g_burst.sinceTick = 0.0f;
		g_burst.startZ = a_caster->GetPosition().z;
		g_burst.lastZ = g_burst.startZ;
		g_burst.hovering = false;
		g_burst.dashed = false;
		g_burst.payloads.clear();
		if (a_payloads) {
			for (auto* payload : *a_payloads) {
				if (payload && payload != a_spell) {
					g_burst.payloads.push_back(payload->GetFormID());
				}
			}
		}
		g_live = true;

		if (!g_burst.impact) (void)VmBridge::CastSpell(a_caster, a_spell, a_caster);
		SetBoosting(a_caster, true);

		if (!g_burst.impact && cfg.BoostHoldOnIronSights() && IronSights() && a_caster->IsPlayerRef()) {
			g_burst.hovering = true;
			TickBeam(a_caster);
		} else {
			LaunchDash(a_caster, impact);
			TickWake(a_caster);
		}

		if (!g_burst.impact) Construct::Spawn(a_caster, g_burst.life0);
		return true;
	}

	void Update(float a_seconds)
	{
		if (!g_live || a_seconds <= 0.0f) {
			return;
		}

		const auto& cfg = Config::Get();
		auto*       caster = g_burst.caster ?
			RE::TESForm::LookupByID<RE::Actor>(g_burst.caster) :
			nullptr;
		if (!caster) {
			g_live = false;
			g_burst = {};
			return;
		}

		const float tax = cfg.BoostEssencePerSecond() * a_seconds;
		if (tax > 0.0f && !Essence::Spend(caster, tax)) {
			if (cfg.Verbose()) {
				REX::DEBUG("[Boost] starved; collapsing.");
			}
			if (!g_burst.impact) Construct::Wound(cfg.ConstructTriggerStress());
			Dump(caster);
			return;
		}

		DrainFuel(caster, a_seconds);
		g_burst.lastZ = caster->GetPosition().z;

		const bool holding = !g_burst.impact && cfg.BoostHoldOnIronSights() && IronSights() && caster->IsPlayerRef();
		if (holding) {
			const float holdTax = cfg.BoostHoldEssencePerSecond() * a_seconds;
			if (holdTax > 0.0f && !Essence::Spend(caster, holdTax)) {
				Dump(caster);
				return;
			}
			if (!g_burst.hovering) {
				VmBridge::StopDash(caster);
				g_burst.hovering = true;
			}
		} else {
			if (g_burst.hovering) {
				g_burst.hovering = false;
			}
			g_burst.remaining -= a_seconds;
			if (g_burst.remaining <= 0.0f) {
				Dump(caster);
				return;
			}
		}

		g_burst.sinceTick += a_seconds;
		const float interval = std::max(0.05f, cfg.BoostTickInterval());
		if (g_burst.sinceTick >= interval) {
			if (g_burst.hovering) {
				TickBeam(caster);
			} else {
				TickWake(caster);
			}
			g_burst.sinceTick = 0.0f;
		}
	}

	std::size_t Count()
	{
		return g_live ? 1 : 0;
	}

	void Clear()
	{
		auto* caster = g_burst.caster ? RE::TESForm::LookupByID<RE::Actor>(g_burst.caster) : nullptr;
		if (caster) {
			VmBridge::StopDash(caster);
			SetBoosting(caster, false);
		}
		g_live = false;
		g_burst = {};
	}

	void Collapse()
	{
		auto* caster = g_burst.caster ? RE::TESForm::LookupByID<RE::Actor>(g_burst.caster) : nullptr;
		Dump(caster);
	}
}
