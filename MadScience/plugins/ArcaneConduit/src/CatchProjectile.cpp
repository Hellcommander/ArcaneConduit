#include "CatchProjectile.h"
#include "FieldImpact.h"
#include "SpellCraft.h"
#include "SpellForms.h"

#include "ArcPath.h"
#include "Audio.h"
#include "Config.h"
#include "Construct.h"
#include "DimRift.h"
#include "EnergyLeach.h"
#include "Essence.h"
#include "Flight.h"
#include "GravityMatrix.h"
#include "Havok.h"
#include "HostOfChains.h"
#include "LiveProjectile.h"
#include "Overheat.h"
#include "Spells.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VisualFx.h"

#include "RE/A/Actor.h"
#include "RE/B/BSContainer.h"
#include "RE/B/BSPointerHandle.h"
#include "RE/N/NiPoint.h"
#include "RE/P/Projectile.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectCELL.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace ARC::CatchProjectile
{
	namespace
	{

		enum class Release : std::uint8_t
		{
			kAbsorb,
			kReflect,
			kStore,
			kDetonate
		};

		enum class Kind : std::uint8_t
		{
			kFlight,
			kTes
		};

		struct Held
		{
			Kind                  kind{ Kind::kFlight };
			Flight::CaughtRound   flight;
			RE::TESFormID         tesId{ 0 };
			RE::NiPoint3          pos;
			RE::NiPoint3          dir;
			float                 speed{ 0.0f };
			float                 mass{ 8.0f };
			float                 hold{ 0.0f };
			std::uint32_t         material{ 0 };
		};

		struct Field
		{
			RE::TESFormID              caster{ 0 };
			std::vector<RE::TESFormID> payloads;
			RE::NiPoint3               pos;
			float                      radius{ 2.5f };         // metres
			float                      remaining{ 1.5f };
			float                      holdDur{ 1.5f };
			float                      maxMass{ 40.0f };
			float                      momentumLimit{ 400.0f }; // kg*m/s
			float                      convert{ 0.35f };
			Release                    release{ Release::kAbsorb };
			bool                       overloadDetonate{ false };
			Construct::Charge          charge{};
			std::vector<Held>          held;
			std::unordered_set<RE::TESFormID> immune;
			std::uint32_t              loopSound{ 0 };
			std::uint32_t              maxHeld{ 4 };
		};

		std::vector<Field> g_fields;
		RE::NiPoint3       g_lastImpact{};
		bool               g_haveImpact{ false };

		[[nodiscard]] bool ContainsI(std::string_view a_hay, std::string_view a_needle)
		{
			if (a_needle.empty() || a_hay.size() < a_needle.size()) {
				return false;
			}
			auto fold = [](unsigned char a_c) {
				return static_cast<char>(std::tolower(a_c));
			};
			for (std::size_t i = 0; i + a_needle.size() <= a_hay.size(); ++i) {
				bool hit = true;
				for (std::size_t j = 0; j < a_needle.size(); ++j) {
					if (fold(static_cast<unsigned char>(a_hay[i + j])) !=
					    fold(static_cast<unsigned char>(a_needle[j]))) {
						hit = false;
						break;
					}
				}
				if (hit) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] bool Enabled()
		{
			return Config::Get().CatchProjectileEnabled();
		}

		[[nodiscard]] Release ParseRelease(std::string_view a_text, std::string_view a_hint)
		{
			if (ContainsI(a_hint, "OnReflect") || ContainsI(a_hint, "reflect")) {
				return Release::kReflect;
			}
			if (ContainsI(a_hint, "OnStore") || ContainsI(a_hint, "store")) {
				return Release::kStore;
			}
			if (ContainsI(a_hint, "OnAbsorb") || ContainsI(a_hint, "absorb")) {
				return Release::kAbsorb;
			}
			if (ContainsI(a_hint, "detonate")) {
				return Release::kDetonate;
			}
			std::string mode{ a_text };
			for (auto& c : mode) {
				c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			}
			if (mode == "reflect") {
				return Release::kReflect;
			}
			if (mode == "store") {
				return Release::kStore;
			}
			if (mode == "detonate") {
				return Release::kDetonate;
			}
			return Release::kAbsorb;
		}

		[[nodiscard]] float LengthOf(const RE::NiPoint3& a_v)
		{
			return std::sqrt(a_v.SqrLength());
		}

		[[nodiscard]] RE::TESObjectREFR* ResolveRefrHandle(std::uint32_t a_raw)
		{
			if (a_raw == 0) {
				return nullptr;
			}
			RE::BSPointerHandle<RE::TESObjectREFR> handle{};
			static_assert(sizeof(handle) == sizeof(RE::BSUntypedPointerHandle<>));
			reinterpret_cast<RE::BSUntypedPointerHandle<>&>(handle) =
				RE::BSUntypedPointerHandle<>{ a_raw };
			return RE::BSPointerHandleManagerInterface<RE::TESObjectREFR>::GetSmartPointer(handle).get();
		}

		void Remember(const RE::NiPoint3& a_pos)
		{
			g_lastImpact = a_pos;
			g_haveImpact = true;
			Triggers::RememberHit(a_pos);
		}

		void Convert(
			Field&              a_field,
			RE::Actor*          a_caster,
			const RE::NiPoint3& a_pos,
			float               a_mass,
			float               a_speed,
			float               a_arcane)
		{
			const float kinetic = 0.5f * a_mass * a_speed * a_speed *
				Config::Get().EnergyLeachKineticToPE();
			const float pe = (kinetic + std::max(0.0f, a_arcane)) *
				std::clamp(a_field.convert, 0.10f, 0.70f);
			if (pe > 0.05f) {
				Construct::AddPotential(a_field.charge, pe);
				Construct::StoreEnergy(pe);
			}
			if (EnergyLeach::Live()) {
				(void)EnergyLeach::HarvestAt(
					a_caster, a_pos, a_speed, a_arcane, &a_field.charge);
			}
			VisualFx::OverlayBurst(a_pos, a_field.charge.material, 0.42f);
			if (a_caster) {
				ArcPath::Spec spec;
				spec.from = a_pos;
				spec.to = a_caster->GetPosition();
				spec.material = a_field.charge.material;
				spec.intensity = 0.34f;
				spec.segments = 5;
				spec.instability = Overheat::Fraction();
				(void)ArcPath::DrawBolt(spec);
			}
		}

		void DetonateHeld(Field&, RE::Actor* a_caster, Held& a_held)
		{
			Construct::Dump(
				a_caster,
				a_held.pos,
				a_held.flight.arcane,
				0.5f * a_held.mass * a_held.speed * a_held.speed);
			VisualFx::OverlayBurst(a_held.pos, a_held.material, 0.55f);
			Audio::Play("rift_collapse", a_held.pos, false);
		}

		void ReleaseHeld(Field& a_field, RE::Actor* a_caster, Held& a_held, Release a_mode)
		{
			auto mode = a_mode;
			if (mode == Release::kStore) {
				mode = Release::kAbsorb;
			}
			if (a_held.kind == Kind::kTes) {
				auto* proj = a_held.tesId ?
					RE::TESForm::LookupByID<RE::Projectile>(a_held.tesId) :
					nullptr;
				if (mode == Release::kReflect && proj && !proj->IsDisabled()) {
					auto back = a_held.dir * (-1.0f);
					if (back.Unitize() <= 0.0f) {
						back = RE::NiPoint3{ 0.0f, -1.0f, 0.0f };
					}
					const float spd = std::max(1.15f, a_held.speed); // m/s
					proj->velocity = back * spd;
					proj->movementDirection = back;
					(void)Havok::Drive(proj, back * spd);
					a_field.immune.insert(a_held.tesId);
					Audio::Play("field_burst", a_held.pos, false);
				} else if (mode == Release::kDetonate) {
					if (proj && !proj->IsDisabled()) {
						(void)proj->TurnOff(a_caster, true);
					}
					DetonateHeld(a_field, a_caster, a_held);
				} else {
					if (proj && !proj->IsDisabled()) {
						(void)proj->TurnOff(a_caster, true);
					}
					Convert(
						a_field, a_caster, a_held.pos, a_held.mass, a_held.speed, 0.0f);
					Audio::Play("field_burst", a_held.pos, false);
				}
				return;
			}

			if (mode == Release::kReflect) {
				auto back = a_held.dir * (-1.0f);
				if (DimRift::Count() > 0) {
					RE::NiPoint3 rift;
					if (DimRift::LastImpact(rift)) {
						back = rift - a_held.pos;
					}
				}
				if (back.Unitize() <= 0.0f) {
					back = a_held.flight.dir * (-1.0f);
					(void)back.Unitize();
				}
				if (Flight::Relaunch(a_held.flight, a_caster, back)) {
					Audio::Play("field_burst", a_held.pos, false);
				}
				return;
			}
			if (mode == Release::kDetonate) {
				DetonateHeld(a_field, a_caster, a_held);
				return;
			}
			Convert(
				a_field,
				a_caster,
				a_held.pos,
				a_held.mass,
				a_held.speed,
				a_held.flight.arcane);
			Audio::Play("field_burst", a_held.pos, false);
		}

		void PinTes(Held& a_held)
		{
			auto* proj = a_held.tesId ?
				RE::TESForm::LookupByID<RE::Projectile>(a_held.tesId) :
				nullptr;
			if (!proj || proj->IsDisabled() || proj->IsDeleted()) {
				a_held.tesId = 0;
				return;
			}
			a_held.pos = proj->GetPosition();
			proj->velocity = {};
			proj->movementDirection = {};
			(void)Havok::Drive(proj, {});
		}

		void CaptureFlight(Field& a_field, Flight::CaughtRound&& a_shot)
		{
			if (a_field.held.size() >= a_field.maxHeld) {
				return;
			}
			Held held;
			held.kind = Kind::kFlight;
			held.flight = std::move(a_shot);
			held.pos = held.flight.pos;
			held.dir = held.flight.dir;
			held.speed = held.flight.speed;
			held.mass = held.flight.mass;
			held.hold = a_field.holdDur;
			held.material = held.flight.material ? held.flight.material : a_field.charge.material;
			Remember(held.pos);
			VisualFx::OverlayBurst(held.pos, held.material, 0.38f);
			if (auto* caster = a_field.caster ?
				RE::TESForm::LookupByID<RE::Actor>(a_field.caster) :
				nullptr) {
				ArcPath::Spec spec;
				spec.from = held.pos;
				spec.to = caster->GetPosition();
				spec.material = held.material;
				spec.intensity = 0.28f;
				spec.segments = 4;
				spec.instability = Overheat::Fraction();
				(void)ArcPath::DrawBolt(spec);
			}
			Audio::Play("field_open", held.pos, false);
			a_field.held.push_back(std::move(held));
		}

		void CaptureTes(Field& a_field, RE::Projectile* a_proj, float a_speed, float a_mass)
		{
			if (!a_proj || a_field.held.size() >= a_field.maxHeld) {
				return;
			}
			const auto id = a_proj->GetFormID();
			if (!id || a_field.immune.contains(id)) {
				return;
			}
			Held held;
			held.kind = Kind::kTes;
			held.tesId = id;
			held.pos = a_proj->GetPosition();
			held.dir = a_proj->velocity;
			if (held.dir.Unitize() <= 0.0f) {
				held.dir = a_proj->movementDirection;
				(void)held.dir.Unitize();
			}
			held.speed = a_speed;
			held.mass = a_mass;
			held.hold = a_field.holdDur;
			held.material = a_field.charge.material;
			PinTes(held);
			Remember(held.pos);
			VisualFx::OverlayBurst(held.pos, held.material, 0.38f);
			Audio::Play("field_open", held.pos, false);
			a_field.held.push_back(std::move(held));
		}

		void SampleTes(Field& a_field, RE::Actor* a_caster)
		{
			if (!a_caster) {
				return;
			}
			auto* cell = a_caster->parentCell;
			if (!cell) {
				return;
			}
			cell->ForEachReferenceInRange(
				RE::NiPoint3A(a_field.pos.x, a_field.pos.y, a_field.pos.z),
				a_field.radius,
				[&](const RE::NiPointer<RE::TESObjectREFR>& a_ref) {
					if (!a_ref || a_field.held.size() >= a_field.maxHeld) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					auto* proj = a_ref->As<RE::Projectile>();
					if (!proj || proj->IsDisabled() || proj->IsDeleted()) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					if (LiveProjectile::Ours(proj)) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					if (auto* shooter = ResolveRefrHandle(proj->shooterHandle)) {
						if (shooter->GetFormID() == a_field.caster) {
							return RE::BSContainer::ForEachResult::kContinue;
						}
					}
					const auto id = proj->GetFormID();
					if (a_field.immune.contains(id)) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					for (const auto& held : a_field.held) {
						if (held.tesId == id) {
							return RE::BSContainer::ForEachResult::kContinue;
						}
					}
					float speed = LengthOf(proj->velocity);
					if (speed <= 0.015f) { // m/s
						speed = LengthOf(proj->movementDirection);
					}
					const float mass = 6.0f;
					if (mass > a_field.maxMass) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					const float mom = mass * speed;
					if (mom > a_field.momentumLimit) {
						if (a_field.overloadDetonate) {
							const auto pos = proj->GetPosition();
							(void)proj->TurnOff(a_caster, true);
							Construct::Dump(a_caster, pos, 0.0f, 0.5f * mass * speed * speed);
							Audio::Play("rift_collapse", pos, false);
						}
						return RE::BSContainer::ForEachResult::kContinue;
					}
					CaptureTes(a_field, proj, speed, mass);
					return RE::BSContainer::ForEachResult::kContinue;
				});
		}

		void TickField(Field& a_field, float a_seconds)
		{
			auto* caster = a_field.caster ?
				RE::TESForm::LookupByID<RE::Actor>(a_field.caster) :
				nullptr;

			std::vector<Flight::CaughtRound> plucked;
			(void)Flight::PluckNear(
				a_field.pos,
				a_field.radius,
				a_field.maxMass,
				a_field.momentumLimit,
				a_field.caster,
				plucked);
			for (auto& shot : plucked) {
				CaptureFlight(a_field, std::move(shot));
			}
			SampleTes(a_field, caster);

			for (auto it = a_field.held.begin(); it != a_field.held.end();) {
				it->hold -= a_seconds;
				if (it->kind == Kind::kTes) {
					PinTes(*it);
				}
				VisualFx::OverlayBurst(it->pos, it->material, 0.08f);
				if (it->hold > 0.0f) {
					++it;
					continue;
				}
				ReleaseHeld(a_field, caster, *it, a_field.release);
				it = a_field.held.erase(it);
			}
		}

		void CloseField(Field& a_field)
		{
			auto* caster = a_field.caster ?
				RE::TESForm::LookupByID<RE::Actor>(a_field.caster) :
				nullptr;
			for (auto& held : a_field.held) {
				ReleaseHeld(a_field, caster, held, a_field.release);
			}
			a_field.held.clear();
			Audio::Release(a_field.loopSound);
			a_field.loopSound = 0;
			Construct::Dump(
				caster,
				a_field.pos,
				a_field.charge.arcane,
				a_field.charge.potential);
		}
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		std::string_view                   a_hint,
		const RE::NiPoint3*                a_origin,
		const FieldDelivery::Impact* impact)
	{
		if (!a_caster || !a_spell) {
			return false;
		}
		if (!Enabled()) {
			return false;
		}
		if (!impact && !Spells::TriggerBranch()) {
			REX::WARN(
				"[CatchProjectile] '{}' is a spell trigger: it only fires from a hanging branch, not a root tap.",
				a_spell->GetFullName());
			return false;
		}

		const auto& cfg = Config::Get();
		const auto  emitters = std::max<std::uint32_t>(1, a_projectiles);
		const float fatten = std::sqrt(static_cast<float>(emitters));

		while (g_fields.size() >= cfg.CatchProjectileMaxLive()) {
			CloseField(g_fields.front());
			g_fields.erase(g_fields.begin());
		}

		auto origin = a_caster->GetPosition();
		origin.z += 0.4f; // metres
		if (a_origin) {
			origin = *a_origin;
			origin.z += 0.17f; // metres
		} else {
			RE::NiPoint3 hit;
			if (Triggers::LastHit(hit)) {
				origin = hit;
				origin.z += 0.17f; // metres
			}
		}

		float radius = cfg.CatchProjectileRadius() * fatten * SpellForms::TuningFor(a_spell, 'Z').extent;
		if (GravityMatrix::Encloses(origin)) {
			radius *= 1.25f;
		}
		float hold = cfg.CatchProjectileHoldDuration() * SpellForms::TuningFor(a_spell, 'Z').secondary;
		if (HostOfChains::Count() > 0) {
			hold *= 1.15f;
		}

		Field field;
		field.caster = a_caster->GetFormID();
		field.pos = origin;
		field.radius = std::clamp(radius, 0.5f, 6.0f);
		field.holdDur = std::clamp(hold, 0.20f, 5.0f);
		field.remaining = impact ? field.holdDur + 0.6f : std::max(field.holdDur, cfg.FormLifeSeconds(a_spell));
		if (field.remaining < 0.25f) {
			field.remaining = field.holdDur + 0.6f;
		}
		field.maxMass = cfg.CatchProjectileMaxMass();
		field.momentumLimit = cfg.CatchProjectileMomentumLimit();
		field.convert = cfg.CatchProjectileConversion();
		field.release = ParseRelease(cfg.CatchProjectileRelease(), a_hint);
		field.overloadDetonate =
			ContainsI(a_hint, "OnOverload") ||
			ContainsI(cfg.CatchProjectileOverload(), "detonate");
		field.maxHeld = cfg.CatchProjectileMaxCaught();
		const float cost = impact ? impact->traits.impactCost : Construct::LastCost();
		field.charge = impact ? FieldDelivery::Charge(cost, 8.f, impact->material) : Construct::Make(cost, 8.0f * fatten);
		if (a_payloads) {
			for (auto* payload : *a_payloads) {
				if (payload && payload != a_spell) {
					field.payloads.push_back(payload->GetFormID());
				}
			}
		}

		const float o2 = cfg.CatchProjectileOxygenCost() *
			(field.radius / 2.5f);
		if (o2 > 0.0f) {
			Essence::DrainOxygen(a_caster, o2);
		}
		(void)Overheat::Add(
			std::max(1.0f, cost * 0.05f),
			1.0f + cfg.CatchProjectileInstabilityGain(),
			false);

		g_fields.push_back(std::move(field));
		auto& live = g_fields.back();
		live.loopSound = Audio::Play("field_loop", live.pos, true);
		Audio::Play("field_open", live.pos, false);
		VisualFx::OverlayBurst(live.pos, live.charge.material, 0.50f);
		Remember(live.pos);

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[CatchProjectile] field r={:.2f}m hold={:.2f}s release={} ({} emitter(s)).",
				live.radius,
				live.holdDur,
				static_cast<int>(live.release),
				emitters);
		}
		return true;
	}

	bool LastImpact(RE::NiPoint3& a_out)
	{
		if (!g_haveImpact) {
			return false;
		}
		a_out = g_lastImpact;
		return true;
	}

	void Update(float a_seconds)
	{
		if (g_fields.empty() || a_seconds <= 0.0f) {
			return;
		}
		for (auto it = g_fields.begin(); it != g_fields.end();) {
			it->remaining -= a_seconds;
			TickField(*it, a_seconds);
			if (it->remaining <= 0.0f) {
				CloseField(*it);
				it = g_fields.erase(it);
				continue;
			}
			++it;
		}
	}

	std::size_t Count()
	{
		return g_fields.size();
	}

	std::size_t HeldCount()
	{
		std::size_t n = 0;
		for (const auto& field : g_fields) {
			n += field.held.size();
		}
		return n;
	}

	void Collapse()
	{
		for (auto& field : g_fields) {
			CloseField(field);
		}
		g_fields.clear();
	}

	void Clear()
	{
		Collapse();
		g_haveImpact = false;
	}
}
