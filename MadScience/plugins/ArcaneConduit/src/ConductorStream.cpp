#include "ConductorStream.h"
#include "WeaveSpatial.h"
#include "Muzzle.h"

#include "ArcPath.h"
#include "AstralRuntime.h"
#include "WeaveGrowth.h"
#include "Audio.h"
#include "Config.h"
#include "Construct.h"
#include "Essence.h"
#include "Input.h"
#include "MouthInput.h"
#include "Havok.h"
#include "EnergyLeach.h"
#include "Kinetics.h"
#include "MaterialFx.h"
#include "Overheat.h"
#include "PlanetContext.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VmBridge.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_set>
#include <vector>

namespace ARC::ConductorStream
{
	namespace
	{
		struct Fork
		{
			WeaveGrowth::Leader leader{};
			RE::NiPoint3 origin{};
			std::vector<std::uint32_t> ignore;
			unsigned root{}, material{}, hop{}, limit{}, novaTarget{};
			float damage{}, reach{}, instability{};
		};

		struct Stream
		{
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;

			RE::NiPoint3 origin;
			RE::NiPoint3 dir;

			float         power{ 95.0f };
			float         radius{ 85.0f };
			std::uint32_t stack{ 1 };

			bool  channel{ false };
			float elapsed{ 0.0f };
			float sinceFire{ 0.0f };
			float remaining{ 0.0f };
			float sinceTick{ 0.0f };
			bool  novaSpent{ false };
			std::vector<Fork> forks;

			std::uint32_t loopSound{ 0 };
		};

		std::vector<Stream> g_streams;

		[[nodiscard]] RE::NiPoint3 AimFrom(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto aim = target->GetPosition();
				aim.z += FromLegacyUnits(Config::Get().ConductorLaunchHeight());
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

		[[nodiscard]] bool AttackHeld()
		{
			if (!Input::Live()) {
				return false;
			}
			return Input::Held(Input::kMouseLeft) || Input::Held(Input::kGamepadRT);
		}

		[[nodiscard]] bool ChannelStillHeld(const Stream& a_stream)
		{
			if (AttackHeld()) {
				return true;
			}
			return a_stream.sinceFire < Config::Get().ConductorReleaseGrace();
		}

		[[nodiscard]] Stream* FindChannel(RE::TESFormID a_caster)
		{
			for (auto& stream : g_streams) {
				if (stream.channel && stream.caster == a_caster) {
					return &stream;
				}
			}
			return nullptr;
		}

		void CopyPayloads(
			Stream&                            a_stream,
			RE::SpellItem*                     a_spell,
			const std::vector<RE::SpellItem*>* a_payloads)
		{
			a_stream.payloads.clear();
			if (!a_payloads) {
				return;
			}
			for (auto* payload : *a_payloads) {
				if (payload && payload != a_spell) {
					a_stream.payloads.push_back(payload->GetFormID());
				}
			}
		}

		void ApplyPayloads(RE::Actor* a_caster, const Stream& a_stream, RE::Actor* a_victim)
		{
			if (!a_caster || !a_victim || !a_victim->IsHostileToActor(a_caster)) {
				return;
			}
			if (auto* spell = a_stream.spell ?
					RE::TESForm::LookupByID<RE::SpellItem>(a_stream.spell) :
					nullptr) {
				(void)VmBridge::CastSpell(a_caster, spell, a_victim);
			}
			for (const auto id : a_stream.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
		}

		void AimStream(Stream& a_stream, RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();
			auto        muzzle = a_caster->GetPosition();
			muzzle.z += FromLegacyUnits(cfg.ConductorLaunchHeight());
			muzzle = Muzzle::From(a_caster, muzzle);
			a_stream.origin = muzzle;
			a_stream.dir = AimFrom(a_caster, muzzle);
		}

		bool Strike(
			RE::Actor*          a_caster,
			Stream&             a_stream,
			RE::Actor*          a_victim,
			float               a_damage,
			std::uint32_t       a_mat,
			float               a_instability,
			float               a_intensity)
		{
			if (!a_victim || a_damage <= 0.5f) {
				return false;
			}
			const auto& cfg = Config::Get();
			const float wound = a_damage * ArcPath::DamageMul(a_mat, a_instability);
			MaterialFx::Wound(a_victim, wound, a_mat);
			ApplyPayloads(a_caster, a_stream, a_victim);
			Kinetics::Track(a_victim, a_caster);
			if (EnergyLeach::Live()) {
				(void)EnergyLeach::OnHit(
					a_caster, a_victim, a_victim->GetPosition(), a_stream.power, nullptr);
			}

			const float shove = std::clamp(
				a_stream.power * cfg.ConductorEnergyToShove() * ArcPath::ShoveMul(a_mat) * a_intensity,
				1.0f,
				24.0f);
			(void)Havok::Shove(a_caster, a_victim, shove, true);

			Audio::Play("lightning_arc", a_victim->GetPosition(), false);
			return true;
		}

		void NovaBurst(
			Stream&       a_stream,
			RE::Actor*    a_caster,
			std::uint32_t a_mat,
			float         a_instability,
			float         a_baseDamage)
		{
			const auto& cfg = Config::Get();
			if (a_stream.novaSpent || a_instability < cfg.ConductorNovaThreshold()) {
				return;
			}
			a_stream.novaSpent = true;
			const float radius = PlanetContext::Range(FromLegacyUnits(cfg.ConductorNovaRadius()));
			const float novaDmg = std::min(
				a_baseDamage * cfg.ConductorNovaDamage() * ArcPath::DamageMul(a_mat, a_instability),
				cfg.ConductorMaxDamage());
			Essence::Drain(a_caster, cfg.ConductorEssencePerSecond() * 0.85f);
			Audio::Play("lightning_collapse", a_stream.origin, false);
			ArcPath::Flash(a_stream.origin, a_mat, 0.95f);

			const auto around = Targeting::ActorsNearPoint(
				a_caster,
				a_stream.origin,
				radius,
				cfg.ConductorHurtsCaster() ? nullptr : a_caster);
			std::uint32_t n = 0;
			for (auto* victim : around) {
				if (!victim || victim->IsDead() || !victim->IsHostileToActor(a_caster)) {
					continue;
				}
				Fork f{};
				f.novaTarget=victim->GetFormID();
				f.damage=novaDmg;
				f.origin=a_stream.origin;
				f.material=a_mat;
				f.instability=a_instability;
				f.reach=radius;
				f.limit=1;
				a_stream.forks.push_back(std::move(f));
				++n;
				if (n >= 6) {
					break;
				}
			}
			if (cfg.Verbose()) {
				REX::DEBUG("[ConductorStream] nova leaders queued={} I={:.2f}.", n, a_instability);
			}
		}

		// One paid tick can start one chain. Consecutive ticks advance
		// independently and end with the stream on release or starvation.
		bool GrowFork(Stream& stream, RE::Actor* caster, Fork& f, float seconds)
		{
			const auto& cfg=Config::Get();
			if(f.root) {
				auto* actor=RE::TESForm::LookupByID<RE::Actor>(f.root);
				if(!actor || actor->parentCell!=caster->parentCell) return false;
				f.origin=WeaveSpatial::Torso(actor->GetPosition());
			}
			float reach=f.reach;
			if(!f.novaTarget && f.instability>.55f && !(f.hop&1u)) reach*=1+(f.instability-.55f)*.8f;
			auto* next=f.novaTarget ? RE::TESForm::LookupByID<RE::Actor>(f.novaTarget) : f.leader.tip.target ? RE::TESForm::LookupByID<RE::Actor>(f.leader.tip.target) :
				ArcPath::SelectTarget(caster,f.origin,reach,cfg.ConductorHurtsCaster()?nullptr:caster,&f.ignore);
			if(!next || next->IsDead()) return false;
			if(f.novaTarget && !next->IsHostileToActor(caster)) return false;
			const float intensity=f.novaTarget ? 1.35f : .70f-float(f.hop)*.08f;
			if(!AstralFire::GrowOrb(f.leader,caster,next,f.origin,reach,seconds,f.material,intensity,
				std::max(12.f,reach*4))) return f.leader.tip.target!=0;
			if(!Strike(caster,stream,next,f.damage,f.material,f.instability,intensity)) return false;
			Triggers::ReportImpact();
			f.root=next->GetFormID();
			f.ignore.push_back(f.root);
			f.damage*=cfg.ConductorHopFalloff();
			return ++f.hop<f.limit && f.damage>.5f;
		}

		void CascadeTick(Stream& a_stream, RE::Actor* a_caster, float a_elapsed)
		{
			const auto&     cfg = Config::Get();
			const auto      muzzle = a_stream.origin;
			const float     length = PlanetContext::Range(FromLegacyUnits(cfg.ConductorLength()));
			const auto      tip = muzzle + (a_stream.dir * length);
			const auto      midpoint = muzzle + (a_stream.dir * (length * 0.5f));
			RE::Actor*      exclude = cfg.ConductorHurtsCaster() ? nullptr : a_caster;
			const auto      nearby = Targeting::ActorsNearPoint(
				a_caster, midpoint, (length * 0.5f) + a_stream.radius + WeaveSpatial::torsoOffset, exclude);

			const std::uint32_t mat = ArcPath::ActiveMaterial();
			const float         instability = Overheat::Fraction();
			const float         baseDamage = std::min(
                a_stream.power * cfg.ConductorEnergyToDamage() * a_elapsed,
                cfg.ConductorMaxDamage());
			const float damage =
				baseDamage * ArcPath::DamageMul(mat, instability);

			// Primary cascade bolt (muzzle → tip). Tip may snap to a preferred
			// primary when one sits on the aim segment.
			RE::NiPoint3 drawTip = tip;
			double       preferredAlong = 2.0;
			RE::TESFormID preferredID{};
			for (auto* victim : nearby) {
				if (!victim || victim->IsDead() || !victim->IsHostileToActor(a_caster)) {
					continue;
				}
				const auto hit = WeaveSpatial::AgainstPoint(WeaveSpatial::Torso(victim->GetPosition()), muzzle, tip,
					a_stream.radius, a_stream.radius);
				if (hit.Hit() && (hit.enter < preferredAlong ||
					(hit.enter == preferredAlong && victim->GetFormID() < preferredID))) {
					preferredAlong = hit.enter;
					preferredID = victim->GetFormID();
					drawTip = WeaveSpatial::Torso(victim->GetPosition());
				}
			}

			ArcPath::Spec primary;
			primary.from = muzzle;
			primary.to = drawTip;
			primary.material = mat;
			primary.segments = cfg.ConductorForkSegments();
			primary.intensity = 1.0f + (instability * 0.35f);
			primary.instability = instability;
			primary.seed = static_cast<std::uint32_t>(a_stream.elapsed * 7919.0f) ^
			               (a_stream.caster * 2654435761u);
			// The aim line chooses an endpoint only. Hit the solved trunk once per
			// actor, even at a joint. Short decorative branches carry no charge.
			ArcPath::Strike arc;
			if (!ArcPath::Transfer(a_caster, primary, &arc) || arc.points.size() < 2) return;
			float pathReach = 0.f;
			for (const auto& point : arc.points)
				pathReach = std::max(pathReach, midpoint.GetDistance(point));
			const auto candidates = Targeting::ActorsNearPoint(
				a_caster, midpoint, pathReach + a_stream.radius + 3.f, exclude);
			std::vector<WeaveSpatial::Contact> hits;
			double barrier=double(arc.points.size());
			for (auto* victim : candidates) {
				if(!victim || victim->parentCell!=a_caster->parentCell) continue;
				bool touched=victim->IsDead();
				for(std::size_t i=1;i<arc.points.size() && double(i-1)<barrier;++i) {
					const auto stop=AstralFire::OrbContact(victim,arc.points[i-1],arc.points[i],a_stream.radius,true,true);
					if(stop<=1) barrier=std::min(barrier,double(i-1)+stop);
					if(touched) continue;
					const auto t=AstralFire::OrbContact(victim,arc.points[i-1],arc.points[i],a_stream.radius,false,true);
					if(t<=1) {hits.push_back({double(i-1)+t,victim->GetFormID()});touched=true;}
				}
			}
			std::sort(hits.begin(), hits.end());

			std::unordered_set<RE::TESFormID> lit;
			std::vector<std::uint32_t>        ignore;
			RE::NiPoint3                     chainFrom = arc.points.back();
			RE::Actor*                       last = nullptr;
			std::size_t                      primaryHits = 0;
			for (const auto& hit : hits) {
				if(hit.time>=barrier) break;
				auto* actor = RE::TESForm::LookupByID<RE::Actor>(hit.id);
				if (!actor || actor->IsDead() || !lit.insert(hit.id).second) continue;
				Strike(a_caster, a_stream, actor, damage, mat, instability, 1.0f);
				ignore.push_back(hit.id);
				chainFrom = WeaveSpatial::Torso(actor->GetPosition());
				last = actor;
				++primaryHits;
			}

			if (ArcPath::BelowConductivityGate(mat)) {
				if (primaryHits > 0 || last) {
					Triggers::ReportImpact();
				}
				NovaBurst(a_stream, a_caster, mat, instability, baseDamage);
				return;
			}

			const float hopMul = ArcPath::HopMul(mat);
			const std::uint32_t maxHops = static_cast<std::uint32_t>(std::clamp(
				static_cast<float>(cfg.ConductorMaxHops()) * hopMul + 0.01f,
				0.0f,
				8.0f));
			float       hopDmg = damage * cfg.ConductorHopDamage();
			const float hopReach = PlanetContext::Range(FromLegacyUnits(cfg.ConductorHopReach())) * hopMul;
			if(maxHops && hopDmg>.5f && hopReach>0 && a_stream.forks.size()<8 &&
				(last || barrier==double(arc.points.size()))) {
				Fork fork{};
				fork.origin=chainFrom;
				fork.root=last ? last->GetFormID() : 0;
				fork.material=mat;
				fork.instability=instability;
				fork.limit=maxHops;
				fork.damage=hopDmg;
				fork.reach=hopReach;
				fork.ignore=std::move(ignore);
				a_stream.forks.push_back(std::move(fork));
			}

			NovaBurst(a_stream, a_caster, mat, instability, baseDamage);

			if (primaryHits > 0 || last) {
				Triggers::ReportImpact();
			}
			if (cfg.Verbose() && (primaryHits > 0 || !lit.empty())) {
				REX::DEBUG(
					"[ConductorStream] paid {:.1f} primary={} pending chains={} mat={} I={:.2f} over {:.2f}s.",
					damage,
					primaryHits,
					a_stream.forks.size(),
					mat,
					instability,
					a_elapsed);
			}
			(void)last;
		}

		void EndStream(Stream& a_stream, RE::Actor* a_caster)
		{
			Audio::Release(a_stream.loopSound);
			a_stream.loopSound = 0;
			if (a_caster) {
				Audio::Play("lightning_collapse", a_stream.origin, false);
			}
			Construct::Dump(a_caster, a_stream.origin, 0.0f, 0.0f);
		}
	}

	void Init()
	{
		Input::Watch(Input::kMouseLeft);
		Input::Watch(Input::kGamepadRT);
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
		if (!cfg.ConductorEnabled()) {
			return false;
		}

		const bool channel = cfg.ConductorHoldToChannel() && (a_caster->IsPlayerRef() || Mouth::Ship(a_caster));
		if (channel) {
			if (auto* live = FindChannel(a_caster->GetFormID())) {
				live->spell = a_spell->GetFormID();
				live->sinceFire = 0.0f;
				live->stack = std::max(1u, a_projectiles);
				live->power = cfg.ConductorPower() * static_cast<float>(live->stack);
				live->radius = FromLegacyUnits(cfg.ConductorRadius());
				CopyPayloads(*live, a_spell, a_payloads);
				return true;
			}
		}

		if (g_streams.size() >= cfg.ConductorMaxLive()) {
			if (cfg.Verbose()) {
				REX::DEBUG("[ConductorStream] {} stream(s) already live; cast refused.", g_streams.size());
			}
			return false;
		}

		Stream stream;
		stream.caster = a_caster->GetFormID();
		stream.spell = a_spell->GetFormID();
		stream.channel = channel;
		stream.stack = std::max(1u, a_projectiles);
		stream.power = cfg.ConductorPower() * static_cast<float>(stream.stack);
		stream.radius = FromLegacyUnits(cfg.ConductorRadius());
		stream.remaining = cfg.ConductorDuration();
		AimStream(stream, a_caster);
		CopyPayloads(stream, a_spell, a_payloads);

		stream.loopSound = Audio::Play("lightning_loop", stream.origin, true);
		Audio::Play("lightning_spawn", stream.origin, false);
		Construct::Spawn(a_caster, stream.remaining > 0.0f ? stream.remaining : 8.0f);

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[ConductorStream] up: P {:.0f}/s x{}{} length {:.0f}.",
				stream.power,
				stream.stack,
				channel ? " hold" : "",
				FromLegacyUnits(cfg.ConductorLength()));
		}

		g_streams.push_back(std::move(stream));
		return true;
	}

	void Update(float a_seconds)
	{
		if (g_streams.empty()) {
			return;
		}
		const auto& cfg = Config::Get();
		for (auto it = g_streams.begin(); it != g_streams.end();) {
			auto& stream = *it;
			auto* caster = stream.caster ? RE::TESForm::LookupByID<RE::Actor>(stream.caster) : nullptr;
			if (!caster) {
				EndStream(stream, nullptr);
				it = g_streams.erase(it);
				continue;
			}

			if (stream.channel) {
				stream.elapsed += a_seconds;
				stream.sinceFire += a_seconds;
				const float maxLife = cfg.ConductorDuration();
				const bool  held = Mouth::Held(stream.caster,ChannelStillHeld(stream));
				if ((!held && stream.elapsed >= cfg.ConductorMinDuration()) ||
				    (maxLife > 0.0f && stream.elapsed >= maxLife)) {
					EndStream(stream, caster);
					it = g_streams.erase(it);
					continue;
				}
			} else {
				stream.remaining -= a_seconds;
				if (stream.remaining <= 0.0f) {
					EndStream(stream, caster);
					it = g_streams.erase(it);
					continue;
				}
			}

			const float tax = cfg.ConductorEssencePerSecond() * a_seconds;
			if (tax > 0.0f && !Essence::Spend(caster, tax)) {
				if (cfg.Verbose()) {
					REX::DEBUG("[ConductorStream] starved; collapsing.");
				}
				Construct::Wound(cfg.ConstructTriggerStress());
				EndStream(stream, caster);
				it = g_streams.erase(it);
				continue;
			}

			AimStream(stream, caster);
			if(a_seconds>0) std::erase_if(stream.forks,[&](Fork& fork){
				return !GrowFork(stream,caster,fork,a_seconds);
			});
			Audio::Move(stream.loopSound, stream.origin);
			stream.sinceTick += a_seconds;
			if (stream.sinceTick >= cfg.ConductorTickInterval()) {
				CascadeTick(stream, caster, stream.sinceTick);
				stream.sinceTick = 0.0f;
			}
			++it;
		}
	}

	std::size_t Count()
	{
		return g_streams.size();
	}

	void Clear()
	{
		for (auto& stream : g_streams) {
			Audio::Release(stream.loopSound);
		}
		g_streams.clear();
	}

	void Collapse()
	{
		for (auto& stream : g_streams) {
			auto* caster = stream.caster ? RE::TESForm::LookupByID<RE::Actor>(stream.caster) : nullptr;
			EndStream(stream, caster);
		}
		g_streams.clear();
	}
}
