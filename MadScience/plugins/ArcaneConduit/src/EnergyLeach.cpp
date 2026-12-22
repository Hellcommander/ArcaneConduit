#include "EnergyLeach.h"
#include "ModifierImpact.h"

#include "ArcPath.h"
#include "BodyMaterial.h"
#include "Config.h"
#include "Construct.h"
#include "ElectricOrb.h"
#include "ElectricCharge.h"
#include "NeedleShower.h"
#include "MagneticTwister.h"
#include "Shrinkwarp.h"
#include "Storm.h"
#include "Essence.h"
#include "GravityMatrix.h"
#include "HostOfChains.h"
#include "Kinetics.h"
#include "ShadowVortex.h"
#include "Motion.h"
#include "Overheat.h"
#include "Spirally.h"
#include "Targeting.h"
#include "Triggers.h"
#include "Twining.h"
#include "VisualFx.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValues.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include "EmitQueue.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ARC::EnergyLeach
{
	namespace
	{
		int           g_depth{ 0 };
		int           g_tagDepth{ 0 };
		bool          g_inited{ false };
		bool          g_armed{ false };
		float         g_bank{ 0.0f };
		std::uint32_t g_hitsThisCast{ 0 };

		std::unordered_set<RE::TESFormID> g_live;

		struct Cool
		{
			float remaining{ 0.0f };
			std::uint32_t hits{ 0 };
		};
		std::unordered_map<RE::TESFormID, Cool> g_cool;

		struct Sample
		{
			RE::NiPoint3 lastPos{};
			bool         have{ false };
		};

		struct Debuff
		{
			float original{ 100.0f };
			bool  applied{ false };
		};

		struct Field
		{
			RE::TESFormID caster{ 0 };
			RE::NiPoint3  pos{};
			float         radius{ 2.5f }; // metres
			float         keep{ 0.45f };
			float         remaining{ 1.2f };
			std::uint32_t material{ 14 };
			std::unordered_map<RE::TESFormID, Sample> samples;
			std::unordered_map<RE::TESFormID, Debuff> debuffs;
		};
		std::vector<Field> g_fields;

		[[nodiscard]] bool Enabled()
		{
			return Config::Get().EnergyLeachEnabled();
		}

		[[nodiscard]] float ClampRadius(float a_metres)
		{
			return std::clamp(a_metres, 0.5f, 6.0f); // metres
		}

		[[nodiscard]] float KeepMul()
		{
			return std::clamp(Config::Get().EnergyLeachSlowStrength(), 0.20f, 0.90f);
		}

		[[nodiscard]] float FieldRadius()
		{
			return ClampRadius(Config::Get().EnergyLeachSlowRadius());
		}

		[[nodiscard]] float FieldLife()
		{
			return std::clamp(Config::Get().EnergyLeachDecayTime(), 0.30f, 4.0f);
		}

		[[nodiscard]] float FeedbackCap()
		{
			return std::clamp(Config::Get().EnergyLeachFeedbackCap(), 5.0f, 200.0f);
		}

		[[nodiscard]] std::size_t MaxFields()
		{
			return std::max<std::size_t>(1, Config::Get().EnergyLeachMaxLive());
		}

		[[nodiscard]] bool HostileTo(RE::Actor* a_caster, RE::Actor* a_actor)
		{
			if (!a_caster || !a_actor || a_actor == a_caster) {
				return false;
			}
			return a_actor->IsHostileToActor(a_caster);
		}

		[[nodiscard]] bool MayAffect(RE::Actor* a_caster, RE::Actor* a_actor)
		{
			if (!a_caster || !a_actor) {
				return false;
			}
			if (a_actor == a_caster) {
				return Config::Get().EnergyLeachHurtsCaster();
			}
			if (HostileTo(a_caster, a_actor)) {
				return true;
			}
			return Config::Get().EnergyLeachRiskMode();
		}

		[[nodiscard]] float EnergyAv(RE::Actor* a_actor)
		{
			if (!a_actor) {
				return 0.0f;
			}
			const auto av = RE::ActorValue::GetSingleton();
			if (!av || !av->energy) {
				return 0.0f;
			}
			return std::max(0.0f, a_actor->GetActorValue(*av->energy));
		}

		[[nodiscard]] float WardAv(RE::Actor* a_actor)
		{
			if (!a_actor) {
				return 0.0f;
			}
			const auto av = RE::ActorValue::GetSingleton();
			if (!av || !av->wardPower) {
				return 0.0f;
			}
			return std::max(0.0f, a_actor->GetActorValue(*av->wardPower));
		}

		[[nodiscard]] bool Insulated(RE::Actor* a_actor)
		{
			if (!a_actor) {
				return false;
			}
			if (WardAv(a_actor) > 1.0f) {
				return true;
			}
			if (const auto mat = BodyMaterial::Of(a_actor)) {
				using M = FLP::Emit::Material;
				const auto id = *mat;
				return id == static_cast<std::uint32_t>(M::Metal) ||
					id == static_cast<std::uint32_t>(M::Iron) ||
					id == static_cast<std::uint32_t>(M::Alloy) ||
					id == static_cast<std::uint32_t>(M::Ceramic);
			}
			return false;
		}

		[[nodiscard]] float Efficiency()
		{
			const float heat = Overheat::Fraction();
			const float o2 = Essence::OxygenFraction();
			// Higher heat converts more; thin O2 also pushes conversion (and
			// costs more DrainOxygen at credit time).
			return std::clamp(1.0f + (heat * 0.45f) + ((1.0f - o2) * 0.20f), 0.70f, 1.85f);
		}

		void RestoreDebuff(Field& a_field, RE::TESFormID a_id)
		{
			auto it = a_field.debuffs.find(a_id);
			if (it == a_field.debuffs.end() || !it->second.applied) {
				return;
			}
			auto* actor = RE::TESForm::LookupByID<RE::Actor>(a_id);
			auto* av = RE::ActorValue::GetSingleton();
			if (actor && av && av->speedMult) {
				actor->SetActorValue(*av->speedMult, it->second.original);
			}
			it->second.applied = false;
		}

		void RestoreAll(Field& a_field)
		{
			for (auto& [id, _] : a_field.debuffs) {
				RestoreDebuff(a_field, id);
			}
			a_field.debuffs.clear();
			a_field.samples.clear();
		}

		void OpenField(RE::Actor* a_caster, const RE::NiPoint3& a_pos, std::uint32_t a_mat,
			const FieldDelivery::Impact* hit = nullptr)
		{
			if (g_fields.size() >= MaxFields()) {
				RestoreAll(g_fields.front());
				g_fields.erase(g_fields.begin());
			}
			Field field;
			field.caster = a_caster ? a_caster->GetFormID() : 0;
			field.pos = a_pos;
			field.radius = FieldRadius() * (hit ? hit->traits.tuning.extent : 1.f);
			field.keep = KeepMul();
			field.remaining = FieldLife() * (hit ? hit->traits.tuning.secondary : 1.f);
			field.material = (hit || a_mat) ? a_mat : Construct::LastMaterial();
			g_fields.push_back(std::move(field));
		}

		void TickField(Field& a_field, float a_seconds)
		{
			auto* caster = a_field.caster ?
				RE::TESForm::LookupByID<RE::Actor>(a_field.caster) :
				Essence::PlayerActor();
			if (!caster || a_seconds <= 0.0f) {
				return;
			}

			const auto bodies = Targeting::ActorsNearPoint(caster, a_field.pos, a_field.radius, nullptr);
			std::unordered_set<RE::TESFormID> inside;
			auto* av = RE::ActorValue::GetSingleton();

			for (auto* actor : bodies) {
				if (!MayAffect(caster, actor) || actor->IsDead()) {
					continue;
				}
				const auto id = actor->GetFormID();
				inside.insert(id);

				auto& sample = a_field.samples[id];
				const auto pos = actor->GetPosition();
				if (sample.have) {
					auto travel = pos - sample.lastPos;
					const float dist = std::sqrt(travel.SqrLength());
					if (dist > Config::Get().ImpactTeleportDistance()) {
						sample.lastPos = pos;
						continue;
					}
					if (dist > 0.001f && travel.Unitize() > 0.0f) { // metres
						const float speed = dist / a_seconds;
						const float drop = speed * (1.0f - a_field.keep);
						if (drop > 0.06f) { // m/s
							const auto brake = travel * (-drop);
							(void)Motion::Push(actor, brake);
							Kinetics::Track(actor, caster);
						}
					}
				}
				sample.lastPos = pos;
				sample.have = true;

				if (av && av->speedMult) {
					auto& debuff = a_field.debuffs[id];
					if (!debuff.applied) {
						debuff.original = actor->GetActorValue(*av->speedMult);
						if (debuff.original <= 1.0f) {
							debuff.original = 100.0f;
						}
						actor->SetActorValue(*av->speedMult, debuff.original * a_field.keep);
						debuff.applied = true;
					}
				}
			}

			std::vector<RE::TESFormID> left;
			for (const auto& [id, _] : a_field.debuffs) {
				if (!inside.contains(id)) {
					left.push_back(id);
				}
			}
			for (const auto id : left) {
				RestoreDebuff(a_field, id);
				a_field.debuffs.erase(id);
				a_field.samples.erase(id);
			}
		}

		[[nodiscard]] float KineticSample(RE::Actor* a_victim, float a_impactSpeed, const RE::NiPoint3& a_pos)
		{
			const float mass = Kinetics::MassOf(a_victim);
			float speed = std::max(0.0f, a_impactSpeed);
			speed = std::max(speed, Kinetics::SpeedOf(a_victim));
			if (GravityMatrix::Encloses(a_pos)) {
				speed *= 1.22f;
			}
			if (Spirally::Active() || Spirally::Armed() || Twining::Active() || Twining::Armed()) {
				speed *= 1.10f;
			}
			if (HostOfChains::Count() > 0) {
				speed *= 1.08f;
			}
			if (ShadowVortex::Encloses(a_pos)) {
				speed *= 1.10f;
			}
			if (ElectricCharge::Encloses(a_pos)) {
				speed *= 1.12f;
			}
			if (NeedleShower::Encloses(a_pos)) {
				speed *= 1.08f;
			}
			if (MagneticTwister::Encloses(a_pos)) {
				speed *= 1.12f;
			}
			if (Shrinkwarp::Encloses(a_pos)) {
				speed *= 1.10f;
			}
			if (Storm::Encloses(a_pos)) {
				speed *= 0.82f;
			}
			const float raw = 0.5f * mass * speed * speed;
			return raw * Config::Get().EnergyLeachKineticToPE();
		}

		[[nodiscard]] float ArcaneSample(
			RE::Actor*          a_caster,
			RE::Actor*          a_victim,
			const RE::NiPoint3& a_pos,
			float               a_fallback,
			Construct::Charge*  a_charge)
		{
			float residue = std::max(0.0f, a_fallback);
			if (a_charge) {
				residue += a_charge->arcane * 0.08f;
				residue += a_charge->potential * 0.05f;
			}
			if (a_victim) {
				residue += EnergyAv(a_victim) * 0.12f;
				if (a_victim->IsDead()) {
					residue += 12.0f + EnergyAv(a_victim) * 0.20f;
				}
			}
			if (ElectricOrb::Count() > 0) {
				residue += ElectricOrb::TotalPotential() * 0.18f;
			}
			if (ElectricCharge::Count() > 0) {
				residue += ElectricCharge::TotalPotential() * 0.16f;
			}
			if (NeedleShower::Count() > 0) {
				residue += NeedleShower::TotalPotential() * 0.14f;
			}
			if (MagneticTwister::Count() > 0) {
				residue += MagneticTwister::TotalPotential() * 0.16f;
			}
			if (Shrinkwarp::Count() > 0) {
				residue += Shrinkwarp::TotalPotential() * 0.18f;
			}
			if (a_caster) {
				const auto corpses = Targeting::CorpsesNearPoint(a_caster, a_pos, FieldRadius());
				residue += static_cast<float>(corpses.size()) * 9.0f;
			}
			if (Insulated(a_victim)) {
				residue *= 0.22f;
			}
			return residue;
		}

		[[nodiscard]] float Diminish(RE::TESFormID a_id)
		{
			if (!a_id) {
				return 1.0f;
			}
			const auto it = g_cool.find(a_id);
			if (it == g_cool.end()) {
				return 1.0f;
			}
			const float k = std::clamp(Config::Get().EnergyLeachDiminish(), 0.15f, 0.80f);
			return 1.0f / (1.0f + k * static_cast<float>(it->second.hits));
		}

		[[nodiscard]] bool Cooling(RE::TESFormID a_id)
		{
			if (!a_id) {
				return false;
			}
			const auto it = g_cool.find(a_id);
			return it != g_cool.end() && it->second.remaining > 0.0f;
		}

		void NoteHit(RE::TESFormID a_id)
		{
			if (!a_id) {
				return;
			}
			auto& cool = g_cool[a_id];
			cool.remaining = std::clamp(Config::Get().EnergyLeachCooldown(), 0.10f, 2.50f);
			++cool.hits;
		}

		void Credit(Construct::Charge* a_charge, float a_pe, RE::Actor* a_caster, bool missile = false)
		{
			if (a_pe <= 0.0f) {
				return;
			}
			g_bank += a_pe;
			if (!missile) ++g_hitsThisCast;
			if (a_charge) {
				Construct::AddPotential(*a_charge, a_pe);
			} else {
				Construct::StoreEnergy(a_pe);
			}
			if (ElectricOrb::Count() > 0) {
				(void)ElectricOrb::DrainPotential(0.10f);
			}
			if (ElectricCharge::Count() > 0) {
				(void)ElectricCharge::DrainPotential(0.08f);
			}
			if (NeedleShower::Count() > 0) {
				(void)NeedleShower::DrainPotential(0.08f);
			}
			if (MagneticTwister::Count() > 0) {
				(void)MagneticTwister::DrainPotential(0.08f);
			}
			if (Shrinkwarp::Count() > 0) {
				(void)Shrinkwarp::DrainPotential(0.10f);
			}
			if (Storm::Count() > 0) {
				(void)Storm::DrainPotential(0.08f);
			}
			const float gain = std::max(0.0f, Config::Get().EnergyLeachInstabilityGain());
			(void)Overheat::Add(std::max(1.0f, a_pe * 0.08f), 1.0f + gain, false);
			const float o2 = Config::Get().EnergyLeachOxygenCost() * Efficiency();
			if (a_caster && o2 > 0.0f) {
				Essence::DrainOxygen(a_caster, o2);
			}
		}

		void Announce(const RE::NiPoint3& a_pos, std::uint32_t a_mat)
		{
			Triggers::RememberHit(a_pos);
			VisualFx::OverlayBurst(a_pos, a_mat ? a_mat : Construct::LastMaterial(), 0.48f);
		}

		void DrawSiphon(RE::Actor* a_caster, const RE::NiPoint3& a_from, std::uint32_t a_mat)
		{
			if (!a_caster) {
				return;
			}
			ArcPath::Spec spec;
			spec.from = a_from;
			spec.to = a_caster->GetPosition();
			spec.material = a_mat ? a_mat : Construct::LastMaterial();
			spec.intensity = 0.38f;
			spec.instability = Overheat::Fraction();
			spec.segments = 5;
			(void)ArcPath::DrawBolt(spec);
		}
	}

	void Init()
	{
		g_inited = true;
		(void)g_inited;
	}

	void Update(float a_seconds)
	{
		if (a_seconds <= 0.0f) {
			return;
		}
		for (auto it = g_cool.begin(); it != g_cool.end();) {
			it->second.remaining -= a_seconds;
			if (it->second.remaining <= 0.0f && it->second.hits == 0) {
				it = g_cool.erase(it);
			} else {
				if (it->second.remaining < 0.0f) {
					it->second.remaining = 0.0f;
				}
				++it;
			}
		}
		for (auto it = g_fields.begin(); it != g_fields.end();) {
			it->remaining -= a_seconds;
			if (it->remaining <= 0.0f) {
				RestoreAll(*it);
				it = g_fields.erase(it);
			} else {
				TickField(*it, a_seconds);
				++it;
			}
		}
	}

	bool SpellHasEnergyLeach(RE::SpellItem* a_spell)
	{
		return a_spell && a_spell->HasKeywordString(Targeting::kEnergyLeachKeyword);
	}

	CastScope::CastScope(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (Enabled()) {
			for (auto* spell : a_spells) {
				if (SpellHasEnergyLeach(spell)) {
					_tag = true;
					break;
				}
			}
		}
		++g_depth;
		if (_tag) {
			++g_tagDepth;
			g_armed = true;
			g_bank = 0.0f;
			g_hitsThisCast = 0;
		} else if (g_tagDepth == 0) {
			g_armed = false;
		}
	}

	CastScope::~CastScope()
	{
		if (_tag && g_tagDepth > 0) {
			--g_tagDepth;
		}
		if (g_depth > 0) {
			--g_depth;
		}
	}

	bool Active()
	{
		return Enabled() && g_tagDepth > 0;
	}

	bool Armed()
	{
		return Enabled() && g_armed;
	}

	bool Live()
	{
		return Active() || Armed();
	}

	bool RiskMode()
	{
		return Config::Get().EnergyLeachRiskMode();
	}

	float ExtraInstability()
	{
		if (!Live()) {
			return 0.0f;
		}
		const float gain = std::max(0.0f, Config::Get().EnergyLeachInstabilityGain());
		return gain * (1.0f + static_cast<float>(g_hitsThisCast) * 0.12f);
	}

	float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (!Enabled()) {
			return 0.0f;
		}
		for (auto* spell : a_spells) {
			if (SpellHasEnergyLeach(spell)) {
				return std::max(0.0f, Config::Get().EnergyLeachInstabilityGain());
			}
		}
		return 0.0f;
	}

	float Bank()
	{
		return g_bank;
	}

	std::size_t FieldCount()
	{
		return g_fields.size();
	}

	void Attach(RE::TESFormID a_id)
	{
		if (a_id) {
			g_live.insert(a_id);
		}
	}

	bool Has(RE::TESFormID a_id)
	{
		return a_id && g_live.contains(a_id);
	}

	float OnHit(
		RE::Actor*          a_caster,
		RE::Actor*          a_victim,
		const RE::NiPoint3& a_pos,
		float               a_impactSpeed,
		Construct::Charge*  a_charge)
	{
		if (!Enabled() || (!Live() && !(a_charge && a_charge->energyLeach))) {
			return 0.0f;
		}
		if (!a_caster) {
			a_caster = Essence::PlayerActor();
		}
		if (!a_caster) {
			return 0.0f;
		}
		if (g_hitsThisCast >= Config::Get().EnergyLeachMaxHits()) {
			return 0.0f;
		}

		const auto victimId = a_victim ? a_victim->GetFormID() : 0;
		if (victimId && Cooling(victimId)) {
			return 0.0f;
		}
		if (a_victim && !MayAffect(a_caster, a_victim) && !a_victim->IsDead()) {
			return 0.0f;
		}

		const float minSpeed = Config::Get().EnergyLeachMinSpeed();
		const float kPct = std::clamp(Config::Get().EnergyLeachHarvestKinetic(), 0.05f, 0.60f);
		const float aPct = std::clamp(Config::Get().EnergyLeachHarvestArcane(), 0.10f, 0.80f);

		float kinetic = 0.0f;
		if (a_impactSpeed >= minSpeed || Kinetics::SpeedOf(a_victim) >= minSpeed) {
			kinetic = KineticSample(a_victim, a_impactSpeed, a_pos);
		}
		const float arcane = ArcaneSample(a_caster, a_victim, a_pos, 0.0f, a_charge);
		const float converted = (kinetic * kPct + arcane * aPct) * Efficiency() * Diminish(victimId);
		const float pe = std::min(FeedbackCap(), converted);
		if (pe <= 0.05f) {
			return 0.0f;
		}

		NoteHit(victimId);
		Credit(a_charge, pe, a_caster);
		OpenField(a_caster, a_pos, a_charge ? a_charge->material : Construct::LastMaterial());
		Announce(a_pos, a_charge ? a_charge->material : 0);
		DrawSiphon(a_caster, a_pos, a_charge ? a_charge->material : 0);

		if (Config::Get().Verbose()) {
			REX::DEBUG(
				"[EnergyLeach] hit PE {:.1f} (k {:.1f} a {:.1f} bank {:.1f})",
				pe,
				kinetic * kPct,
				arcane * aPct,
				g_bank);
		}
		return pe;
	}

	void ImpactAt(RE::Actor* caster, RE::Actor* victim, float speed, const FieldDelivery::Impact& hit)
	{
		if (!Enabled() || !caster || !Config::Get().EnergyLeachMaxHits()) return;
		if (!victim) {
			for (auto* actor : Targeting::ActorsNearPoint(caster, hit.point,
				FieldRadius() * hit.traits.tuning.extent, caster)) {
				if (actor && (MayAffect(caster, actor) || actor->IsDead())) {
					victim = actor;
					break;
				}
			}
		}
		if (victim && (victim == caster || (!MayAffect(caster, victim) && !victim->IsDead()))) return;
		const auto id = victim ? victim->GetFormID() : 0u;
		if (id && Cooling(id)) return;
		const auto& cfg = Config::Get();
		const float kinetic = victim && std::max(speed, Kinetics::SpeedOf(victim)) >= cfg.EnergyLeachMinSpeed() ?
			KineticSample(victim, speed, hit.point) : 0.f;
		const float arcane = ArcaneSample(caster, victim, hit.point, hit.traits.impactCost, nullptr);
		const float gain = kinetic * std::clamp(cfg.EnergyLeachHarvestKinetic(), .05f, .60f) +
			arcane * std::clamp(cfg.EnergyLeachHarvestArcane(), .10f, .80f);
		const float pe = std::min(FeedbackCap(), gain * Efficiency() * Diminish(id));
		if (pe <= .05f) return;
		if (id) NoteHit(id);
		Credit(nullptr, pe, caster, true);
		OpenField(caster, hit.point, hit.material, &hit);
		Announce(hit.point, hit.material);
		DrawSiphon(caster, hit.point, hit.material);
	}

	float HarvestAt(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		float               a_impactSpeed,
		float               a_fallbackArcane,
		Construct::Charge*  a_charge)
	{
		if (!Enabled() || (!Live() && !(a_charge && a_charge->energyLeach))) {
			return 0.0f;
		}
		if (!a_caster) {
			a_caster = Essence::PlayerActor();
		}
		if (!a_caster) {
			return 0.0f;
		}

		RE::Actor* victim = nullptr;
		const auto nearby = Targeting::ActorsNearPoint(a_caster, a_pos, FieldRadius(), nullptr);
		for (auto* actor : nearby) {
			if (MayAffect(a_caster, actor) || actor->IsDead()) {
				victim = actor;
				break;
			}
		}
		if (victim) {
			return OnHit(a_caster, victim, a_pos, a_impactSpeed, a_charge);
		}

		if (g_hitsThisCast >= Config::Get().EnergyLeachMaxHits()) {
			return 0.0f;
		}
		const float aPct = std::clamp(Config::Get().EnergyLeachHarvestArcane(), 0.10f, 0.80f);
		const float arcane = ArcaneSample(a_caster, nullptr, a_pos, a_fallbackArcane, a_charge);
		const float pe = std::min(FeedbackCap(), arcane * aPct * Efficiency());
		if (pe <= 0.05f) {
			return 0.0f;
		}
		Credit(a_charge, pe, a_caster);
		OpenField(a_caster, a_pos, a_charge ? a_charge->material : Construct::LastMaterial());
		Announce(a_pos, a_charge ? a_charge->material : 0);
		DrawSiphon(a_caster, a_pos, a_charge ? a_charge->material : 0);
		return pe;
	}

	void OnProjectileImpact(
		RE::TESFormID       a_id,
		RE::Actor*          a_caster,
		RE::Actor*          a_victim,
		const RE::NiPoint3& a_pos,
		float               a_impactSpeed)
	{
		const bool tagged = Has(a_id) || Live();
		if (a_id) {
			g_live.erase(a_id);
		}
		if (!tagged) {
			return;
		}
		if (a_victim) {
			(void)OnHit(a_caster, a_victim, a_pos, a_impactSpeed, nullptr);
		} else {
			(void)HarvestAt(a_caster, a_pos, a_impactSpeed, 0.0f, nullptr);
		}
	}

	bool OnBreak(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		float               a_arcane,
		float               a_potential)
	{
		if (!Enabled() || !Live()) {
			return false;
		}
		const float pe = HarvestAt(a_caster, a_pos, 0.0f, a_arcane + a_potential * 0.35f, nullptr);
		return pe > 0.0f;
	}

	void Clear()
	{
		for (auto& field : g_fields) {
			RestoreAll(field);
		}
		g_depth = 0;
		g_tagDepth = 0;
		g_armed = false;
		g_bank = 0.0f;
		g_hitsThisCast = 0;
		g_live.clear();
		g_cool.clear();
		g_fields.clear();
	}
}
