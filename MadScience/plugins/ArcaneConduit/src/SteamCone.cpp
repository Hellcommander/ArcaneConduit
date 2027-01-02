#include "SteamCone.h"
#include "PlaceAim.h"
#include "SurfaceFlow.h"
#include "WeaveVisual.h"
#include "WorldRay.h"
#include "WeaveGrowth.h"
#include "AstralRuntime.h"
#include "MaterialCatalog.h"
#include "EmitQueue.h"
#include "PlanetContext.h"
#include "Wetness.h"
#include <array>
#include "ImpactUnitRuntime.h"
#include "SpellCraft.h"
#include "SpellForms.h"
#include "Muzzle.h"

#include "Audio.h"
#include "Config.h"
#include "Construct.h"
#include "Essence.h"
#include "Havok.h"
#include "Kinetics.h"
#include "Targeting.h"
#include "Travel.h"
#include "Triggers.h"
#include "VisualFx.h"
#include "VmBridge.h"

#include "Util/FormLookup.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>
#include <vector>

namespace ARC::SteamCone
{
	namespace
	{

		struct Unit
		{
			WeaveGrowth::Flame front{};
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			RE::TESFormID              meshRef{ 0 };
			std::vector<RE::TESFormID> payloads;
			RE::NiPoint3               pos;
			RE::NiPoint3               dir{ 0.0f, 1.0f, 0.0f };
			float                      speed{ 0.0f };
			float                      radius{ 1.7f };
			float                      damage{ 18.0f };
			float                      remaining{ 6.0f };
			double                     tickAcc{};
			float                      armLeft{ 0.0f };
			std::uint32_t              loopSound{ 0 };
			std::uint32_t              material{ 0 };
			bool                       flying{ false };
			bool                       payload{ false };
			bool                       impact{ false };
		};

		std::vector<Unit> g_live;
		struct Burn {
			unsigned id{},owner{},material{};
			WeaveGrowth::Fuel fuel{};
			double age{},pulse{};
			unsigned generation{};
		};
		std::array<Burn,32> burns{};
		void Expose(RE::Actor* caster,RE::Actor* actor,double seconds,double flame,unsigned generation) {
			if(!actor || !caster || !(seconds>0) || actor->IsDead() || !actor->IsHostileToActor(caster)) return;
			const auto mat=Wetness::MaterialOf(actor);
			if(!mat || Wetness::Of(actor)<=.001f) return;
			const auto& d=FLP::Catalog::Get(mat);
			if(!(d.igniteC<FLP::Catalog::kNoTemp && d.flameC!=0 && flame>d.igniteC)) return;
			auto slot=std::find_if(burns.begin(),burns.end(),[&](auto& x){return x.id==actor->GetFormID();});
			if(slot==burns.end()) slot=std::find_if(burns.begin(),burns.end(),[](auto& x){return !x.id;});
			if(slot==burns.end()) return;
			if(!slot->id || slot->material!=mat)
				*slot={actor->GetFormID(),caster->GetFormID(),mat,{},0,0,generation};
			slot->fuel.Heat(seconds,flame,d.igniteC,PlanetContext::AirDensity());
		}
		void BurnTick(double seconds) {
			// Snapshot the active IDs so newly ignited neighbours wait a frame.
			const auto prior=burns;
			for(std::size_t i=0;i<burns.size();++i) {
				auto& b=burns[i];
				if(!prior[i].id || b.id!=prior[i].id || b.material!=prior[i].material) continue;
				auto* actor=RE::TESForm::LookupByID<RE::Actor>(b.id);
				auto* owner=RE::TESForm::LookupByID<RE::Actor>(b.owner);
				if(!actor || !owner || actor->IsDead() || owner->IsDead() || !actor->parentCell ||
					actor->parentCell!=owner->parentCell || !actor->IsHostileToActor(owner) ||
					Wetness::MaterialOf(actor)!=b.material || Wetness::Of(actor)<=.001f || (b.age+=seconds)>6) {
					b={};continue;
				}
				if(!prior[i].fuel.burning && b.fuel.burning) continue;
				const auto& d=FLP::Catalog::Get(b.material);
				const auto flame=d.flameC<0 ? 1100.f:d.flameC;
				const auto demand=b.fuel.Consume(seconds,PlanetContext::AirDensity(),flame);
				if(demand<=0) {
					if(b.fuel.temperature<20.5) b={};
					continue;
				}
				const auto paid=Wetness::TakeCoat(actor,b.material,float(demand));
				if(!(paid>0)) {b={};continue;}
				Kinetics::Track(actor,owner);
				Kinetics::ApplyDamage(actor,paid*18.f);
				b.pulse+=seconds*paid/demand;
				if(b.pulse<.15) continue;
				const auto duration=b.pulse;
				b.pulse=0;
				const auto origin=WeaveSpatial::Torso(actor->GetPosition());
				FLP::Emit::FuelScope tint(b.material);
				VisualFx::OverlayBurst(origin,static_cast<unsigned>(FLP::Emit::Material::Ember),.15f);
				WeaveVisual::Illuminate(owner,{origin.x,origin.y,origin.z},false);
				if(b.generation>=2) continue;
				SurfaceFlow::Heat(owner,origin,{},.95,duration*.55,flame,false,b.generation+1);
				for(auto* next:Targeting::ActorsNearPoint(owner,origin,2.5f,owner)) {
					if(!next || next==actor || next->IsDead() || !next->IsHostileToActor(owner) ||
						Wetness::Of(next)<=.001f || next->parentCell!=owner->parentCell) continue;
					if(AstralFire::FlameContact(owner,next,origin,{},.95,1,false))
						Expose(owner,next,duration*.55,flame,b.generation+1);
				}
			}
		}
		std::vector<RE::TESFormID> g_pendingMesh;

		[[nodiscard]] bool Enabled()
		{
			return Config::Get().SteamConeEnabled();
		}

		[[nodiscard]] RE::TESFormID HazardFor(RE::SpellItem* a_spell)
		{
			return SpellForms::ProfileHazard(a_spell);
		}

		[[nodiscard]] RE::NiPoint3 AimFrom(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto aim = target->GetPosition();
				aim.z += 1.1f;  // chest height, metres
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

		void StopLoop(Unit& a_u)
		{
			if (a_u.loopSound) {
				Audio::Stop(a_u.loopSound);
				a_u.loopSound = 0;
			}
		}

		void DiscardMesh(Unit& a_u)
		{
			if (a_u.meshRef) {
				if (auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_u.meshRef)) {
					(void)VmBridge::DeleteConstruct(ref);
				}
				a_u.meshRef = 0;
			}
		}

		void MoveMesh(Unit& a_u)
		{
			if (!a_u.meshRef) {
				return;
			}
			auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_u.meshRef);
			if (!ref) {
				a_u.meshRef = 0;
				return;
			}
			ref->data.location = a_u.pos;
			const auto lock = ref->loadedData.LockRead();
			const auto* data = *lock;
			if (!data || !data->data3D) {
				return;
			}
			auto* root = data->data3D.get();
			if (auto* parent = root->parent) {
				RE::NiTransform world = root->world;
				world.translate = a_u.pos;
				root->local = parent->world.Inverse() * world;
			} else {
				root->local.translate = a_u.pos;
			}
			root->world.translate = a_u.pos;
			ref->Set3DUpdateFlag(1u);
		}

		void Dump(Unit& a_u, RE::Actor* a_caster)
		{
			StopLoop(a_u);
			DiscardMesh(a_u);
			Audio::Play("furnacebreath_break", a_u.pos, false);
			VisualFx::OverlayBurst(a_u.pos, a_u.material, 0.55f);
			if (a_caster) {
				for (auto id : a_u.payloads) {
					if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
						// Docked payloads land where the unit ended, on the actors there;
						// only a self spell goes to the caster (it used to be every payload:
						// fire and hazards on the player). World units are metres.
						if (Targeting::IsSelfSpell(payload)) {
							(void)VmBridge::CastSpell(a_caster, payload, a_caster);
						} else {
							for (auto* victim : Targeting::ActorsNearPoint(a_caster, a_u.pos, 3.0f, a_caster)) {
								(void)VmBridge::CastSpell(a_caster, payload, victim);
							}
						}
					}
				}
			}
			if (!a_u.impact) Triggers::ReportImpact();
		}

		void TickHostiles(Unit& a_u, RE::Actor* a_caster, float a_damage, const RE::NiPoint3* start=nullptr,double initial=0,double t0=0,double t1=1)
		{
			if (!a_caster || a_damage <= 0.0f) {
				return;
			}
			if(!a_u.payload && !a_u.impact) {
				const int count=start ? std::clamp(int(std::ceil((start->GetDistance(a_u.pos)+a_u.front.reach-initial)/.08)),1,12):1;
				const double duration=start ? a_damage/std::max(.001f,2*a_u.damage):Config::Get().SteamConeTickInterval();
				for(int i=0;i<count;++i) {
					const double t=(i+.5)/count;
					const auto source=start ? *start+(a_u.pos-*start)*float(t):a_u.pos;
					SurfaceFlow::Heat(a_caster,source,a_u.dir,start ? std::lerp(initial,a_u.front.reach,t):a_u.front.reach,
						duration/count,1100,start!=nullptr);
				}
				WeaveVisual::Illuminate(a_caster,{a_u.pos.x,a_u.pos.y,a_u.pos.z},false);
			}
			const auto victims = Targeting::ActorsNearPoint(
				a_caster, a_u.pos, a_u.radius + (start ? start->GetDistance(a_u.pos) : 0.f) + (a_u.impact || a_u.payload ? 0.f : 2.f), a_caster);
			for (auto* victim : victims) {
				if (!victim || !victim->IsHostileToActor(a_caster)) {
					continue;
				}
				float amount=a_damage;
				if(start) {
					// Midpoints sample both the moving flame and the posed skin.
					const auto samples=std::clamp(int(std::ceil((start->GetDistance(a_u.pos)+a_u.front.reach-initial)/.08)),1,12);
					int exposed=0;
					for(int i=0;i<samples;++i) {
						const double t=(i+.5)/samples;
						const auto source=*start+(a_u.pos-*start)*float(t);
						if(AstralFire::FlameContact(a_caster,victim,source,a_u.dir,
							std::lerp(initial,a_u.front.reach,t),std::lerp(t0,t1,t),true)) ++exposed;
					}
					if(!exposed) continue;
					amount*=float(exposed)/samples;
				} else if(!a_u.payload && !a_u.impact &&
					!AstralFire::FlameContact(a_caster,victim,a_u.pos,a_u.dir,a_u.front.reach,1,false)) continue;
				if(!a_u.payload && !a_u.impact) {
					Expose(a_caster,victim,start ? amount/std::max(.001f,2*a_u.damage) : .15,1100,0);
					const auto mat=Wetness::MaterialOf(victim);
					if(FLP::Catalog::Get(mat).igniteC>=FLP::Catalog::kNoTemp)
						amount*=Wetness::FireMul(victim);
				}
				Kinetics::ApplyDamage(victim, amount);
				Kinetics::Track(victim, a_caster);
				(void)Havok::Impulse(victim, a_u.dir * (amount * 0.35f));
				VisualFx::OverlayBurst(victim->GetPosition(), a_u.material, 0.18f);
			}
		}
	}

	void ImpactAt(const ImpactUnits::Hit& hit)
	{
		if (!Enabled()) return;
		const auto& cfg = Config::Get();
		ImpactUnits::Place(hit, {cfg.SteamConeRadius(), cfg.SteamConeDamage(), cfg.SteamConeDuration(),
			cfg.SteamConeArmTime(), cfg.SteamConeTickInterval(), static_cast<unsigned int>(cfg.SteamConeMaxLive())},
			g_live, Dump, [](Unit& u, RE::Actor* c, float damage){ TickHostiles(u,c,damage); }, "furnacebreath_spawn", "furnacebreath_loop", "furnacebreath_hit");
	}

	void BindMesh(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref || g_live.empty()) {
			return;
		}
		auto& unit = g_live.back();
		if (unit.impact || unit.meshRef) {
			return;
		}
		unit.meshRef = a_ref->GetFormID();
		unit.pos = a_ref->data.location;
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads)
	{
		if (!a_caster || !a_spell || !Enabled()) {
			return false;
		}
		const auto& cfg = Config::Get();
		const std::uint32_t emitters = std::max(1u, a_projectiles);
		const float fatten = std::sqrt(static_cast<float>(emitters));

		while (g_live.size() + 1 > cfg.SteamConeMaxLive() && !g_live.empty()) {
			auto* oldest = g_live.front().caster ?
				RE::TESForm::LookupByID<RE::Actor>(g_live.front().caster) : nullptr;
			Dump(g_live.front(), oldest);
			g_live.erase(g_live.begin());
		}

		Unit unit;
		unit.caster = a_caster->GetFormID();
		unit.spell = a_spell->GetFormID();
		unit.material = Construct::LastMaterial();
		unit.damage = cfg.SteamConeDamage() * fatten;
		const auto tuning = SpellForms::TuningFor(a_spell, 'Z');
		unit.radius = cfg.SteamConeRadius() * fatten * tuning.extent;
		unit.remaining = cfg.FormLifeSeconds(a_spell) >= 0.25f ?
			cfg.FormLifeSeconds(a_spell) : cfg.SteamConeDuration();
		unit.remaining *= tuning.secondary;
		unit.armLeft = cfg.SteamConeArmTime();
		unit.flying = !PlaceAim::mouthPoint && cfg.SteamConeFlying() && cfg.SteamConeSpeed() > 0.f;
		unit.payload = cfg.SteamConePayloadOnly();
		unit.pos = a_caster->GetPosition();
		unit.pos.z += cfg.SteamConeLaunchHeight();
		unit.pos = Muzzle::From(a_caster, unit.pos);
		unit.dir = AimFrom(a_caster, unit.pos);
		unit.speed = cfg.SteamConeSpeed();

		if (a_payloads) {
			for (auto* payload : *a_payloads) {
				if (payload && payload != a_spell) {
					unit.payloads.push_back(payload->GetFormID());
				}
			}
		}

		if (unit.payload) {
			// Payload-only: hang effect on caster briefly / mark for TryProc.
			unit.flying = false;
			unit.remaining = std::max(unit.remaining, 4.0f);
			Audio::Play("furnacebreath_spawn", unit.pos, false);
			VisualFx::OverlayBurst(unit.pos, unit.material, 0.35f);
			g_live.push_back(std::move(unit));
			return true;
		}

		if (!unit.flying) {
			// Only a confirming player pull or an explicit ship placement owns
			// the marker. NPC casts must never consume the player's point.
			RE::NiPoint3 marked{};
			if ((a_caster->IsPlayerRef() || PlaceAim::mouthPoint) && PlaceAim::TakePoint(marked)) {
				unit.pos = marked;
			} else if (auto* target = Targeting::CombatTarget(a_caster)) {
				unit.pos = target->GetPosition();
			} else {
				unit.pos = unit.pos + (unit.dir * (cfg.SteamConePlaceRange()));
			}
			unit.speed = 0.0f;
		}

		if (const auto hazard = HazardFor(a_spell)) {
			if (unit.flying) {
				(void)VmBridge::PlaceTrackedHazardAt(hazard, a_caster, unit.pos);
			} else {
				(void)VmBridge::PlaceHazardAt(hazard, a_caster, unit.pos);
			}
		}

		Audio::Play("furnacebreath_spawn", unit.pos, false);
		VisualFx::OverlayBurst(unit.pos, unit.material, 0.55f);
		unit.loopSound = Audio::Play("furnacebreath_loop", unit.pos, true);
		Construct::Spawn(a_caster, unit.remaining);
		g_live.push_back(std::move(unit));
		return true;
	}

	void Hang(
		RE::Actor*                         a_caster,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads)
	{
		if (!a_caster || !Enabled()) {
			return;
		}
		// Payload hang: brief caster aura until TryProc / timeout.
		Unit unit;
		unit.caster = a_caster->GetFormID();
		unit.pos = a_caster->GetPosition();
		unit.material = Construct::LastMaterial();
		unit.remaining = 8.0f;
		unit.payload = true;
		unit.radius = Config::Get().SteamConeRadius();
		unit.damage = Config::Get().SteamConeDamage() *
			std::sqrt(static_cast<float>(std::max(1u, a_projectiles)));
		if (a_payloads) {
			for (auto* payload : *a_payloads) {
				if (payload) {
					unit.payloads.push_back(payload->GetFormID());
				}
			}
		}
		Audio::Play("furnacebreath_spawn", unit.pos, false);
		g_live.push_back(std::move(unit));
	}

	void TryProc(const RE::NiPoint3& a_pos)
	{
		if (g_live.empty()) {
			return;
		}
		for (auto& unit : g_live) {
			if (!unit.payload) {
				continue;
			}
			unit.pos = a_pos;
			auto* caster = unit.caster ?
				RE::TESForm::LookupByID<RE::Actor>(unit.caster) : nullptr;
			Audio::Play("furnacebreath_hit", a_pos, false);
			VisualFx::OverlayBurst(a_pos, unit.material, 0.45f);
			TickHostiles(unit, caster, unit.damage);
			unit.remaining = 0.0f;
		}
	}

	void IgniteNearby(RE::Actor* owner,const RE::NiPoint3& origin,double duration,double flame,unsigned generation)
	{
		for(auto* actor:Targeting::ActorsNearPoint(owner,origin,2.5f,owner)) {
			if(actor && actor->parentCell==owner->parentCell && actor->IsHostileToActor(owner) &&
				Wetness::Of(actor)>.001f && AstralFire::FlameContact(owner,actor,origin,{},.95,1,false))
				Expose(owner,actor,duration,flame,generation);
		}
	}

	void Update(float a_seconds)
	{
		if(!(a_seconds>0)) return;
		BurnTick(a_seconds);
		if (g_live.empty()) {
			return;
		}
		const auto& cfg = Config::Get();
		for (auto it = g_live.begin(); it != g_live.end();) {
			auto& unit = *it;
			auto* caster = unit.caster ?
				RE::TESForm::LookupByID<RE::Actor>(unit.caster) : nullptr;
			const auto active=std::max(0.f,std::min(a_seconds,unit.remaining)-std::max(unit.armLeft,0.f));
			unit.remaining -= a_seconds;
			if (unit.armLeft > 0.0f) {
				unit.armLeft = std::max(0.0f, unit.armLeft - a_seconds);
			}

			if (unit.flying && unit.speed > 0.0f) {
				const auto start=unit.pos;
				const float step=std::clamp(unit.remaining+a_seconds,0.f,a_seconds);
				const auto end=start+unit.dir*(unit.speed*step);
				const auto ray=caster ? WorldRay::CastFor(caster,start,end) : WorldRay::Hit{};
				if (!ray.queried) {
					StopLoop(unit);
					DiscardMesh(unit);
					it=g_live.erase(it);
					continue;
				}
				auto stop=ray.hit ? ray.point : end;
				const auto finish=std::clamp(start.GetDistance(stop)/(unit.speed*a_seconds),0.f,1.f);
				const auto shield=AstralFire::ShieldStop(caster,start,stop,.035f,0,finish);
				if(shield<=1) stop=start+(stop-start)*float(shield);
				const auto travel=start.GetDistance(stop)/unit.speed;
				const auto initial=unit.front.reach;
				const auto grow=unit.front.Advance(travel,unit.radius);
				const auto split=start+unit.dir*(unit.speed*float(grow));
				auto show=[&](auto source){
					const auto tip=source+unit.dir*float(unit.front.reach);
					const auto check=WorldRay::CastFor(caster,source,tip);
					if(!check.queried) return false;
					const auto edge=check.hit ? check.point : tip;
					const auto barrier=AstralFire::ShieldStop(caster,source,edge,0);
					VisualFx::OverlayBurst(source+(edge-source)*float(std::min(1.,barrier)),unit.material,.12f);
					return true;
				};
				if(grow>0) {
					unit.pos=split;
					if(show(unit.pos)) TickHostiles(unit,caster,unit.damage*float(grow)*2.f,&start,initial,0,std::min(1.,grow/a_seconds));
				}
				unit.pos=stop;
				if (ray.hit || shield<=1) unit.remaining=0;
				MoveMesh(unit);
				if(travel>grow && show(stop))
					TickHostiles(unit,caster,unit.damage*float(travel-grow)*2.f,&split,unit.front.reach,std::min(1.,grow/a_seconds),std::min(1.,double(travel)/a_seconds));
			} else if (!unit.payload && unit.armLeft <= 0.0f) {
				unit.front.Pulses(active,unit.radius,std::max(.001f,cfg.SteamConeTickInterval()),unit.tickAcc,[&] {
					Audio::Play("furnacebreath_hit", unit.pos, false);
					TickHostiles(unit, caster, unit.damage);
				});
			}

			if (unit.payload && caster) {
				unit.pos = caster->GetPosition();
			}

			if (!caster || unit.remaining <= 0.0f) {
				Dump(unit, caster);
				it = g_live.erase(it);
				continue;
			}
			++it;
		}
	}

	std::size_t Count()
	{
		return g_live.size();
	}

	void Collapse()
	{
		for (auto& unit : g_live) {
			auto* caster = unit.caster ?
				RE::TESForm::LookupByID<RE::Actor>(unit.caster) : nullptr;
			Dump(unit, caster);
		}
		g_live.clear();
		burns={};
	}

	void Clear()
	{
		for (auto& unit : g_live) {
			StopLoop(unit);
			DiscardMesh(unit);
		}
		g_live.clear();
		burns={};
	}
}
