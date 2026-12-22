#include "RatSwarm.h"
#include "Muzzle.h"

#include "Audio.h"
#include "Config.h"
#include "FieldImpact.h"
#include "Construct.h"
#include "EnergyLeach.h"
#include "Kinetics.h"
#include "MaterialFx.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VisualFx.h"
#include "VmBridge.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "Util/FormLookup.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>
#include <vector>

namespace ARC::RatSwarm
{
	namespace
	{

		struct Rat
		{
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			RE::NiPoint3               pos;
			RE::NiPoint3               dir;
			float                      speed{ 6.0f };  // m/s
			float                      radius{ 0.15f };  // metres
			float                      remaining{ 6.0f };
			float                      life0{ 6.0f };
			float                      biteCd{ 0.0f };
			float                      mass{ 4.0f };
			Construct::Charge          charge{};
			std::uint32_t              loopSound{ 0 };
		};

		std::vector<Rat> g_live;

		[[nodiscard]] RE::TESFormID HazardFor(RE::SpellItem* a_spell)
		{
			static std::unordered_map<RE::TESFormID, RE::TESFormID> cache;
			if (!a_spell) {
				return 0;
			}
			const auto key = a_spell->GetFormID();
			if (const auto it = cache.find(key); it != cache.end()) {
				return it->second;
			}
			RE::TESFormID resolved = 0;
			for (const auto& form : Config::Get().Forms()) {
				if (form.hazardEditorID.empty()) {
					continue;
				}
				auto* candidate = SFCF::Forms::ByEditorID(form.spellEditorID);
				if (!candidate || candidate->GetFormID() != key) {
					continue;
				}
				if (auto* hazard = SFCF::Forms::ByEditorID(form.hazardEditorID)) {
					resolved = hazard->GetFormID();
				}
				break;
			}
			cache.emplace(key, resolved);
			return resolved;
		}

		[[nodiscard]] RE::NiPoint3 AimFrom(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto aim = target->GetPosition();
				aim.z += Config::Get().RatSwarmLaunchHeight();
				auto dir = aim - a_origin;
				if (dir.Unitize() > 0.0f) {
					return dir;
				}
			}
			const float yaw = a_caster->GetAngleZ();
			const float pitch = a_caster->GetAngleX();
			const float flat = std::cos(pitch);
			return Muzzle::Converge(a_caster, a_origin, RE::NiPoint3{ std::sin(yaw) * flat, std::cos(yaw) * flat, -std::sin(pitch) });
		}

		[[nodiscard]] std::uint32_t BaseCount(const std::string& a_mode)
		{
			const auto& cfg = Config::Get();
			if (a_mode == "stream" || a_mode == "focused") {
				return cfg.RatSwarmStreamCount();
			}
			if (a_mode == "spray") {
				return cfg.RatSwarmSprayCount();
			}
			return cfg.RatSwarmConeCount();
		}

		[[nodiscard]] float SpreadFor(const std::string& a_mode)
		{
			const auto& cfg = Config::Get();
			if (a_mode == "stream" || a_mode == "focused") {
				return cfg.RatSwarmStreamSpread();
			}
			if (a_mode == "spray") {
				return cfg.RatSwarmSpraySpread();
			}
			return cfg.RatSwarmConeSpread();
		}

		void ApplyPayloads(RE::Actor* a_caster, const Rat& a_rat, RE::Actor* a_victim)
		{
			if (!a_caster || !a_victim) {
				return;
			}
			if (auto* spell = a_rat.spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_rat.spell) : nullptr) {
				(void)VmBridge::CastSpell(a_caster, spell, a_victim);
			}
			for (const auto id : a_rat.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
		}

		void KillRat(Rat& a_rat, RE::Actor* a_caster, bool a_dump)
		{
			Audio::Stop(a_rat.loopSound);
			a_rat.loopSound = 0;
			Audio::Play("ratswarm_death", a_rat.pos, false);
			VisualFx::OverlayBurst(a_rat.pos, a_rat.charge.material, 0.22f);
			if (a_dump && a_caster) {
				const float leftover = a_rat.charge.arcane * 0.35f + a_rat.charge.potential * 0.25f;
				if (leftover > 1.0f && Config::Get().RatSwarmDeathBurst()) {
					Construct::Dump(a_caster, a_rat.pos, leftover * 0.5f, leftover * 0.5f);
				}
			}
		}

		void DropOldest()
		{
			if (g_live.empty()) {
				return;
			}
			auto* caster = g_live.front().caster ?
				RE::TESForm::LookupByID<RE::Actor>(g_live.front().caster) :
				nullptr;
			KillRat(g_live.front(), caster, true);
			g_live.erase(g_live.begin());
		}

		void Steer(Rat& a_rat, RE::Actor* a_caster, float a_seconds)
		{
			const auto& cfg = Config::Get();
			RE::Actor*  target = Targeting::CombatTarget(a_caster);
			if (!target) {
				const auto nearby = Targeting::ActorsNearPoint(
					a_caster,
					a_rat.pos,
					cfg.RatSwarmSeekRange(),
					a_caster);
				for (auto* candidate : nearby) {
					if (candidate && candidate->IsHostileToActor(a_caster)) {
						target = candidate;
						break;
					}
				}
			}
			if (!target) {
				return;
			}

			auto wanted = target->GetPosition() - a_rat.pos;
			wanted.z += cfg.RatSwarmLaunchHeight() * 0.25f;
			if (wanted.Unitize() <= 0.0f) {
				return;
			}

			float turn = cfg.RatSwarmTurnRate();
			const auto& mode = cfg.RatSwarmCastMode();
			if (mode == "stream" || mode == "focused") {
				turn *= 1.35f;
			}
			const float step = std::clamp(turn * a_seconds, 0.0f, 1.0f);
			auto        blended = a_rat.dir + ((wanted - a_rat.dir) * step);
			if (blended.Unitize() > 0.0f) {
				a_rat.dir = blended;
			}
		}

		void Separate(Rat& a_rat, std::size_t a_self, float a_seconds)
		{
			const float sep = Config::Get().RatSwarmSeparation();
			if (sep <= 0.015f || g_live.size() < 2) {  // metres
				return;
			}
			RE::NiPoint3 push{ 0.0f, 0.0f, 0.0f };
			std::uint32_t n = 0;
			for (std::size_t i = 0; i < g_live.size(); ++i) {
				if (i == a_self) {
					continue;
				}
				auto delta = a_rat.pos - g_live[i].pos;
				const float d = delta.Unitize();
				if (d > 0.0f && d < sep) {
					push = push + (delta * ((sep - d) / sep));
					++n;
				}
			}
			if (n == 0) {
				return;
			}
			push = push * (1.0f / static_cast<float>(n));
			a_rat.pos = a_rat.pos + (push * (a_rat.speed * a_seconds * 0.35f));
		}

		void Bite(Rat& a_rat, RE::Actor* a_caster, RE::Actor* a_victim)
		{
			if (!a_victim || a_rat.biteCd > 0.0f) {
				return;
			}
			const auto& cfg = Config::Get();
			a_rat.biteCd = cfg.RatSwarmBiteCooldown();
			const float damage = cfg.RatSwarmBiteDamage();
			MaterialFx::Wound(a_victim, damage, a_rat.charge.material);
			MaterialFx::Soak(
				a_victim,
				a_rat.charge.material,
				damage,
				MaterialFx::WantsDetach(a_rat.charge.material));
			if (a_caster && a_victim->IsHostileToActor(a_caster)) {
				ApplyPayloads(a_caster, a_rat, a_victim);
				Kinetics::Track(a_victim, a_caster);
			}
			if (a_rat.charge.energyLeach || EnergyLeach::Live()) {
				(void)EnergyLeach::OnHit(a_caster, a_victim, a_rat.pos, 0.0f, &a_rat.charge);
			}
			Audio::Play("ratswarm_bite", a_rat.pos, false);
			VisualFx::OverlayBurst(a_rat.pos, a_rat.charge.material, 0.14f);
			if (a_rat.spell) Triggers::ReportImpact();
		}
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		const FieldDelivery::Impact*       impact)
	{
		if (!a_caster || !a_spell) {
			return false;
		}
		const auto& cfg = Config::Get();
		if (!cfg.RatSwarmEnabled()) {
			return false;
		}

		const std::uint32_t emitters = std::max<std::uint32_t>(1, a_projectiles);
		const auto&         mode = cfg.RatSwarmCastMode();
		const float         fatten = std::sqrt(static_cast<float>(emitters));
		const std::uint32_t requested = std::max<std::uint32_t>(
			1u,
			static_cast<std::uint32_t>(std::lround(static_cast<float>(BaseCount(mode)) * fatten)));
		if (!cfg.RatSwarmMaxLive()) return false;
		const auto count=std::clamp<std::uint32_t>(impact ?
			static_cast<std::uint32_t>(std::lround(requested*impact->traits.tuning.extent)) : requested,
			1u,static_cast<std::uint32_t>(cfg.RatSwarmMaxLive()));
		const float share = (impact ? impact->traits.impactCost : Construct::LastCost()) / static_cast<float>(count);

		while (g_live.size() + count > cfg.RatSwarmMaxLive()) {
			DropOldest();
		}

		auto       origin = a_caster->GetPosition();
		origin.z += cfg.RatSwarmLaunchHeight();
		origin = impact ? impact->point + RE::NiPoint3{0,0,.15f} : Muzzle::From(a_caster, origin);
		const auto heading = AimFrom(a_caster, origin);
		const float spread = SpreadFor(mode);
		const float speed = cfg.RatSwarmSpeed() *
			((mode == "stream" || mode == "focused") ? 1.20f : 1.0f);
		const float radius = cfg.RatSwarmRadius();
		const float life = impact ? cfg.RatSwarmLife()*impact->traits.tuning.secondary : cfg.FormLifeSeconds(a_spell) >= 0.25f ?
			cfg.FormLifeSeconds(a_spell) :
			cfg.RatSwarmLife();
		const float mass = cfg.RatSwarmMass();

		if (const auto hazard = HazardFor(a_spell)) {
			(void)VmBridge::PlaceHazardAt(hazard, a_caster, origin);
		}
		Audio::Play("ratswarm_spawn", origin, false);
		VisualFx::OverlayBurst(origin, impact ? impact->material : Construct::LastMaterial(), 0.55f);

		for (std::uint32_t i = 0; i < count; ++i) {
			Rat rat;
			rat.caster = a_caster->GetFormID();
			rat.spell = impact ? 0u : a_spell->GetFormID(); // Bites never relaunch the carrier.
			rat.pos = origin;
			rat.dir = heading;
			rat.speed = speed;
			rat.radius = radius;
			rat.remaining = life;
			rat.life0 = life;
			rat.mass = mass;
			rat.charge = impact ? FieldDelivery::Charge(share,mass,impact->material) : Construct::Make(share, mass);
			if (a_payloads) {
				for (auto* payload : *a_payloads) {
					if (payload && payload != a_spell) {
						rat.payloads.push_back(payload->GetFormID());
						if (EnergyLeach::SpellHasEnergyLeach(payload)) {
							rat.charge.energyLeach = true;
						}
					}
				}
			}
			if (!impact && EnergyLeach::Active()) {
				rat.charge.energyLeach = true;
			}

			if (count > 1) {
				const float angle = (6.2831853f * static_cast<float>(i)) / static_cast<float>(count);
				RE::NiPoint3 right{ -heading.y, heading.x, 0.0f };
				if (right.Unitize() <= 0.0f) {
					right = { 1.0f, 0.0f, 0.0f };
				}
				auto dir = heading + (right * (std::cos(angle) * spread));
				dir.z += std::sin(angle) * spread * 0.35f;
				if (dir.Unitize() > 0.0f) {
					rat.dir = dir;
				}
				rat.pos = origin + (rat.dir * (0.11f + static_cast<float>(i % 5) * 0.036f));  // metres
			}

			g_live.push_back(std::move(rat));
			auto& live = g_live.back();
			live.loopSound = Audio::Play("ratswarm_scuttle", live.pos, true);
		}

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[RatSwarm] {} rats from '{}' share={:.2f} mode={} emitters={}.",
				count,
				a_spell->GetFullName(),
				share,
				mode,
				emitters);
		}
		return true;
	}

	void Update(float a_seconds)
	{
		if (g_live.empty() || a_seconds <= 0.0f) {
			return;
		}
		const auto& cfg = Config::Get();

		for (std::size_t i = 0; i < g_live.size();) {
			auto& rat = g_live[i];
			rat.remaining -= a_seconds;
			if (rat.biteCd > 0.0f) {
				rat.biteCd = std::max(0.0f, rat.biteCd - a_seconds);
			}
			Construct::TickLife(rat.charge, a_seconds, std::max(rat.remaining, 0.0f));

			auto* caster = rat.caster ? RE::TESForm::LookupByID<RE::Actor>(rat.caster) : nullptr;
			if (!caster || rat.remaining <= 0.0f) {
				KillRat(rat, caster, true);
				g_live.erase(g_live.begin() + static_cast<std::ptrdiff_t>(i));
				continue;
			}

			Steer(rat, caster, a_seconds);
			rat.pos = rat.pos + (rat.dir * (rat.speed * a_seconds));
			Separate(rat, i, a_seconds);
			Audio::Move(rat.loopSound, rat.pos);

			const auto nearby = Targeting::ActorsNearPoint(
				caster,
				rat.pos,
				rat.radius,
				cfg.RatSwarmHurtsCaster() ? nullptr : caster);
			for (auto* victim : nearby) {
				if (victim && !victim->IsDead() && victim->IsHostileToActor(caster)) {
					Bite(rat, caster, victim);
					break;
				}
			}
			++i;
		}
	}

	std::size_t Count()
	{
		return g_live.size();
	}

	float TotalPotential()
	{
		float total = 0.0f;
		for (const auto& rat : g_live) {
			total += rat.charge.potential + rat.charge.arcane;
		}
		return total;
	}

	float DrainPotential(float a_fraction)
	{
		if (g_live.empty() || a_fraction <= 0.0f) {
			return 0.0f;
		}
		const float frac = std::clamp(a_fraction, 0.0f, 1.0f);
		float       took = 0.0f;
		for (auto& rat : g_live) {
			took += Construct::TakePotential(rat.charge, frac);
		}
		return took;
	}

	void Collapse()
	{
		for (auto& rat : g_live) {
			auto* caster = rat.caster ? RE::TESForm::LookupByID<RE::Actor>(rat.caster) : nullptr;
			KillRat(rat, caster, true);
		}
		g_live.clear();
	}

	void Clear()
	{
		for (auto& rat : g_live) {
			Audio::Stop(rat.loopSound);
			rat.loopSound = 0;
		}
		g_live.clear();
	}
}
