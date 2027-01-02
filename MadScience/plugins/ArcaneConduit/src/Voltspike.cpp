#include "Voltspike.h"
#include "Muzzle.h"

#include "ArcPath.h"
#include "AstralRuntime.h"
#include "WeaveGrowth.h"
#include "WeaveSpatial.h"
#include "WorldRay.h"
#include "Audio.h"
#include "Config.h"
#include "Construct.h"
#include "Havok.h"
#include "EnergyLeach.h"
#include "Kinetics.h"
#include "MaterialFx.h"
#include "Overheat.h"
#include "PlanetContext.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VisualFx.h"
#include "VmBridge.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace ARC::Voltspike
{
	namespace
	{
		constexpr std::uint32_t kPlasma = 20;

		struct Immune
		{
			RE::TESFormID id{ 0 };
			float         remaining{ 0.0f };
		};

		struct Bolt
		{
			std::uint64_t serial{};
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;

			RE::NiPoint3 pos;
			RE::NiPoint3 dir;
			float        spawnZ{ 0.0f };

			float mass{ 8.0f };
			float speed{ 2800.0f };
			float radius{ 22.0f };
			float remaining{ 2.2f };

			std::uint32_t piercesLeft{ 1 };
			std::vector<Immune> immune;
		};

		std::vector<Bolt> g_bolts;
		std::vector<Bolt> g_pending;
		std::uint64_t nextSerial{};
		struct Relay {
			Bolt payload{};
			WeaveGrowth::Leader leader{};
			std::vector<std::uint32_t> lit;
			unsigned material{}, maxHops{};
			float damage{}, instability{}, reach{};
		};
		std::vector<Relay> relays;

		[[nodiscard]] float Energy(const Bolt& a_bolt)
		{
			return 0.5f * a_bolt.mass * a_bolt.speed * a_bolt.speed;
		}

		[[nodiscard]] bool IsImmune(const Bolt& a_bolt, RE::TESFormID a_id)
		{
			return std::any_of(
				a_bolt.immune.begin(),
				a_bolt.immune.end(),
				[a_id](const Immune& a_entry) {
					return a_entry.id == a_id && a_entry.remaining > 0.0f;
				});
		}

		void MakeImmune(Bolt& a_bolt, RE::TESFormID a_id, float a_seconds)
		{
			for (auto& entry : a_bolt.immune) {
				if (entry.id == a_id) {
					entry.remaining = std::max(entry.remaining, a_seconds);
					return;
				}
			}
			a_bolt.immune.push_back({ a_id, a_seconds });
		}

		[[nodiscard]] RE::NiPoint3 AimFrom(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto aim = target->GetPosition();
				aim.z += FromLegacyUnits(80.0f);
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

		void ApplyPayloads(RE::Actor* a_caster, const Bolt& a_bolt, RE::Actor* a_victim)
		{
			if (!a_caster || !a_victim || !a_victim->IsHostileToActor(a_caster)) {
				return;
			}
			if (auto* spell = a_bolt.spell ?
					RE::TESForm::LookupByID<RE::SpellItem>(a_bolt.spell) :
					nullptr) {
				(void)VmBridge::CastSpell(a_caster, spell, a_victim);
			}
			for (const auto id : a_bolt.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
		}

		// A relay outlives its initiating bolt. Keep IDs and the cast payload,
		// never actor pointers or references into the projectile vector.
		void ChainFrom(const Bolt& bolt, RE::Actor* victim, float damage, unsigned mat, float instability)
		{
			if (relays.size() >= 24 || ArcPath::BelowConductivityGate(mat)) return;
			const auto& cfg = Config::Get();
			const auto mul = ArcPath::HopMul(mat);
			Relay r;
			r.maxHops = unsigned(std::clamp(cfg.VoltspikeMaxHops()*mul+.01f,0.f,6.f));
			r.damage = damage * cfg.VoltspikeHopDamage();
			if (!r.maxHops || r.damage <= .5f) return;
			r.reach = PlanetContext::Range(FromLegacyUnits(cfg.VoltspikeHopReach())) * mul;
			r.material = mat;
			r.instability = instability;
			r.payload.serial = bolt.serial;
			r.payload.caster = bolt.caster;
			r.payload.spell = bolt.spell;
			r.payload.payloads = bolt.payloads;
			r.lit.push_back(victim->GetFormID());
			relays.push_back(std::move(r));
		}

		bool Advance(Relay& r, float seconds)
		{
			const auto& cfg = Config::Get();
			auto* caster = RE::TESForm::LookupByID<RE::Actor>(r.payload.caster);
			auto* root = RE::TESForm::LookupByID<RE::Actor>(r.lit.back());
			if (!caster || caster->IsDead() || !caster->parentCell || !root ||
				root->parentCell != caster->parentCell) return false;
			const auto source = WeaveSpatial::Torso(root->GetPosition());
			auto* next = r.leader.tip.target ? RE::TESForm::LookupByID<RE::Actor>(r.leader.tip.target) :
				ArcPath::SelectTarget(caster,source,r.reach,cfg.VoltspikeHurtsCaster() ? nullptr : caster,&r.lit);
			if (!next || next->IsDead()) return false;
			const auto hop = r.lit.size()-1;
			if (!AstralFire::GrowOrb(r.leader,caster,next,source,r.reach,seconds,r.material,
				.75f-float(hop)*.1f,std::max(12.f,2*r.reach))) return r.leader.tip.target != 0;
			const auto id = next->GetFormID();
			for (auto& bolt : g_bolts) if (bolt.serial == r.payload.serial) {
				if (IsImmune(bolt,id)) return false;
				MakeImmune(bolt,id,cfg.VoltspikeHitCooldown());
			}
			r.lit.push_back(id);
			MaterialFx::Wound(next,r.damage*ArcPath::DamageMul(r.material,r.instability),r.material);
			ApplyPayloads(caster,r.payload,next);
			Kinetics::Track(next,caster);
			Audio::Play("lightning_arc",next->GetPosition(),false);
			r.damage *= cfg.VoltspikeHopFalloff();
			return r.lit.size() <= r.maxHops && r.damage > .5f;
		}

		void Strike(Bolt& a_bolt, RE::Actor* a_caster, RE::Actor* a_victim)
		{
			const auto& cfg = Config::Get();
			const float energy = Energy(a_bolt);
			const std::uint32_t mat = ArcPath::ActiveMaterial();
			const float instability = Overheat::Fraction();
			const float damage = std::min(
				energy * cfg.VoltspikeEnergyToDamage() * ArcPath::DamageMul(mat, instability),
				cfg.VoltspikeMaxDamage());

			MaterialFx::Wound(a_victim, damage, mat);
			ApplyPayloads(a_caster, a_bolt, a_victim);

			const float shove = std::clamp(
				energy * cfg.VoltspikeEnergyToShove() * ArcPath::ShoveMul(mat), 1.0f, 22.0f);
			(void)Havok::Shove(a_caster, a_victim, shove, true);
			Kinetics::Track(a_victim, a_caster);
			MakeImmune(a_bolt, a_victim->GetFormID(), cfg.VoltspikeHitCooldown());
			if (EnergyLeach::Live()) {
				(void)EnergyLeach::OnHit(
					a_caster, a_victim, a_victim->GetPosition(), a_bolt.speed, nullptr);
			}

			ArcPath::Spec spec;
			spec.from = a_bolt.pos;
			spec.to = WeaveSpatial::Torso(a_victim->GetPosition());
			spec.material = mat;
			spec.intensity = 1.05f;
			spec.instability = instability;
			spec.seed = a_victim->GetFormID() ^ static_cast<std::uint32_t>(energy);
			(void)ArcPath::DrawBolt(spec);
			Audio::Play("lightning_hit", a_victim->GetPosition(), false);
			Triggers::ReportImpact();

			if (a_caster && a_victim->IsHostileToActor(a_caster)) {
				ChainFrom(a_bolt,a_victim,damage,mat,instability);
			}

			// Pierce spends a contact and bleeds speed (energy ~ v^2).
			if (a_bolt.piercesLeft > 0) {
				--a_bolt.piercesLeft;
				a_bolt.speed *= cfg.VoltspikePierceSpeedMul();
				if (a_bolt.piercesLeft == 0 || a_bolt.speed < 120.0f) {
					a_bolt.remaining = 0.0f;
				}
			} else {
				a_bolt.remaining = 0.0f;
			}
		}

		void TickBolt(Bolt& a_bolt, float a_seconds)
		{
			auto* caster = a_bolt.caster ? RE::TESForm::LookupByID<RE::Actor>(a_bolt.caster) : nullptr;
			if (!caster) {
				a_bolt.remaining = 0.0f;
				return;
			}
			const auto& cfg = Config::Get();
			for (auto& entry : a_bolt.immune) {
				entry.remaining -= a_seconds;
			}

			const float drag = cfg.VoltspikeDrag();
			if (drag > 0.0f) {
				a_bolt.speed *= std::max(0.0f, 1.0f - (drag * a_seconds));
			}
			// Keep speed in authored units for the kinetic coefficients.
			const float step = FromLegacyUnits(a_bolt.speed) * std::min(a_seconds,std::max(0.f,a_bolt.remaining));
			const auto  from = a_bolt.pos;
			a_bolt.pos = a_bolt.pos + (a_bolt.dir * step);
			a_bolt.remaining -= a_seconds;

			VisualFx::Trail(from, a_bolt.dir, kPlasma);
			VisualFx::Overlay(from, a_bolt.dir, kPlasma, 3u, 1.4f, 0.08f);

			const auto ray = WorldRay::CastFor(caster,from,a_bolt.pos);
			if (!ray.queried) { a_bolt.remaining = 0; return; }
			const auto end = ray.hit ? ray.point : a_bolt.pos;
			const auto nearby = Targeting::ActorsNearPoint(
				caster, (from+end)*.5f,
				from.GetDistance(end)*.5f + a_bolt.radius + 3.f,
				cfg.VoltspikeHurtsCaster() ? nullptr : caster);
			std::vector<WeaveSpatial::Contact> hits;
			const double finish = step>0 ? std::clamp(from.GetDistance(end) /
				(FromLegacyUnits(a_bolt.speed)*a_seconds),0.f,1.f) : 0.;
			double stop = 2;
			for (auto* actor : nearby) {
				if (!actor || actor->parentCell != caster->parentCell) continue;
				stop = std::min(stop,AstralFire::OrbContact(actor,from,end,a_bolt.radius,true,false,finish));
				if (actor->IsDead() || IsImmune(a_bolt,actor->GetFormID())) continue;
				const auto t = AstralFire::OrbContact(actor,from,end,a_bolt.radius,false,false,finish);
				if (t < stop && t <= 1) hits.push_back({t,actor->GetFormID()});
			}
			std::sort(hits.begin(),hits.end());
			for (const auto& hit : hits) {
				if (hit.time >= stop) break;
				auto* actor = RE::TESForm::LookupByID<RE::Actor>(hit.id);
				if (!actor || actor->IsDead() || IsImmune(a_bolt,hit.id)) continue;
				a_bolt.pos = from+(end-from)*float(hit.time);
				Strike(a_bolt, caster, actor);
				if (a_bolt.remaining <= 0.f) return;
			}
			a_bolt.pos = stop <= 1 ? from+(end-from)*float(stop) : end;
			if (ray.hit || stop <= 1) a_bolt.remaining = 0;

			if (a_bolt.pos.z < a_bolt.spawnZ - PlanetContext::Range(FromLegacyUnits(900.0f))) {
				VisualFx::OverlayBurst(a_bolt.pos, kPlasma, 0.20f);
				a_bolt.remaining = 0.0f;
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
		if (!cfg.VoltspikeEnabled()) {
			return false;
		}

		const std::uint32_t want = std::max(1u, a_projectiles);
		if (g_bolts.size() + g_pending.size() + want > cfg.VoltspikeMaxLive()) {
			if (cfg.Verbose()) {
				REX::DEBUG("[Voltspike] {} bolt(s) live; cast refused.", g_bolts.size());
			}
			return false;
		}

		RE::NiPoint3 origin = a_caster->GetPosition();
		origin.z += FromLegacyUnits(cfg.VoltspikeLaunchHeight());
		origin = Muzzle::From(a_caster, origin);
		const auto aim = AimFrom(a_caster, origin);

		for (std::uint32_t i = 0; i < want; ++i) {
			Bolt bolt{};
			bolt.serial = ++nextSerial;
			bolt.caster = a_caster->GetFormID();
			bolt.spell = a_spell->GetFormID();
			if (a_payloads) {
				for (auto* payload : *a_payloads) {
					if (payload && payload != a_spell) {
						bolt.payloads.push_back(payload->GetFormID());
					}
				}
			}
			bolt.pos = origin;
			bolt.dir = aim;
			if (want > 1) {
				const float spread = 0.06f * static_cast<float>(i) -
				                     0.03f * static_cast<float>(want - 1);
				bolt.dir.x += spread;
				bolt.dir.y -= spread * 0.5f;
				if (bolt.dir.Unitize() <= 0.0f) {
					bolt.dir = aim;
				}
			}
			bolt.spawnZ = origin.z;
			bolt.mass = cfg.VoltspikeMass();
			bolt.speed = cfg.VoltspikeSpeed();
			bolt.radius = FromLegacyUnits(cfg.VoltspikeRadius());
			bolt.remaining = cfg.FormLifeSeconds(a_spell);
			bolt.piercesLeft = std::max(1u, cfg.VoltspikePierces());
			g_pending.push_back(std::move(bolt));
		}

		Construct::Spawn(a_caster, cfg.FormLifeSeconds(a_spell));
		Audio::Play("lightning_spawn", origin, false);
		if (cfg.Verbose()) {
			REX::DEBUG("[Voltspike] fired {} bolt(s).", want);
		}
		return true;
	}

	void Update(float a_seconds)
	{
		if (!(a_seconds > 0)) return;
		std::erase_if(relays,[&](Relay& r){return !Advance(r,a_seconds);});
		for (auto& bolt : g_pending) {
			if (g_bolts.size() >= Config::Get().VoltspikeMaxLive()) {
				break;
			}
			g_bolts.push_back(std::move(bolt));
		}
		g_pending.clear();

		for (auto it = g_bolts.begin(); it != g_bolts.end();) {
			TickBolt(*it, a_seconds);
			if (it->remaining <= 0.0f) {
				it = g_bolts.erase(it);
			} else {
				++it;
			}
		}
	}

	std::size_t Count()
	{
		return g_bolts.size() + g_pending.size() + relays.size();
	}

	void Clear()
	{
		relays.clear();
		g_bolts.clear();
		g_pending.clear();
	}

	void Collapse()
	{
		Clear();
	}
}
