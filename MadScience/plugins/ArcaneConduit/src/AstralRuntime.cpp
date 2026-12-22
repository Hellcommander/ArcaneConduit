#include "AstralRuntime.h"
#include "AstralFire.h"
#include "AstralRecipe.h"
#include "EmitQueue.h"
#include "Kinetics.h"
#include "Muzzle.h"
#include "Targeting.h"
#include "WorldRay.h"
#include "RE/A/Actor.h"
#include "RE/B/BSFixedString.h"
#include "RE/N/NiAVObject.h"
#include "RE/T/TESObjectCELL.h"
#include "REX/LOG.h"

namespace ARC::AstralFire
{
	namespace
	{
		using Vec = RE::NiPoint3;
		using ID = RE::TESFormID;
		using Mat = FLP::Emit::Material;
		using Hull = WeaveMesh::Hull<6>;
		Point Read(Vec v) { return {v.x,v.y,v.z}; }
		Vec Write(Point p) { return {float(p.x),float(p.y),float(p.z)}; }

		// There are no retained scene pointers. Each cast has bounded references
		// to surfaces, scoped to the firing cell and discarded on load.
		struct Shot
		{
			std::uint64_t id;
			ID owner, cell;
			Motion motion;
			WeaveMesh::Basis axes;
			Clock clock;
			Converter converter;
			std::array<Patch,maxPatches> history{};
			std::size_t used{};
			float power{};
		};
		constexpr unsigned maxShots = 8;
		std::array<std::optional<Shot>,maxShots> shots;
		std::uint64_t sequence{};

		bool Spark(Point p, Mat m, unsigned count, float life)
		{
			return FLP::Emit::EmitAt(float(p.x),float(p.y),float(p.z),0,0,1,
				static_cast<std::uint32_t>(m),count,0.06f,life)>0;
		}

		bool Draw(const Shot& shot, const Pose& pose, bool detail)
		{
			const auto cold = shot.axes.Evaluate(pose.cryonic);
			const auto hot = shot.axes.Evaluate(pose.ember);
			if (!Spark(cold.center,Mat::Ice,2,0.055f) || !Spark(hot.center,Mat::Ember,2,0.055f))
				return false;
			if (detail) {
				for (std::size_t i=0; i<cold.vertices.size(); ++i) {
					Spark(cold.vertices[i],Mat::Ice,1,0.045f);
					Spark(hot.vertices[i],Mat::Ember,1,0.045f);
				}
			}
			return true;
		}

		// Centre and leading vertex travel along each moving lobe. No targeting
		// ray to a selected actor, and no ray down the empty centre of the braid.
		bool ClipWorld(RE::Actor* caster, const Hull& a, const Hull& b, Frame& frame)
		{
			for (const auto& segment : {std::pair{a.center,b.center},std::pair{a.vertices[0],b.vertices[0]}}) {
				const auto start = Write(segment.first), end = Write(segment.second);
				const float length = start.GetDistance(end);
				if (!(length > 0.0001f)) return false;
				const auto ray = WorldRay::CastFor(caster,start,end);
				if (!ray.queried) return false;
				if (ray.hit) {
					frame.terminal = true;
					frame.clearUntil = std::min(frame.clearUntil, double(std::clamp(ray.distance/length,0.f,1.f)));
				}
			}
			return true;
		}

		struct Samples
		{
			std::array<Patch,maxPatches> patches{};
			std::array<Point,maxPatches> start{}, end{};
			std::size_t count{};
		};

		void Gather(const Shot& shot, RE::Actor* caster, Samples& samples)
		{
			const auto origin = Write(shot.motion.At(shot.clock.tick*dt).emitter);
			static const RE::BSFixedString chest{"C_Spine2"}, head{"C_Head"};
			for (auto* actor : Targeting::HostilesNearPoint(caster,origin,7.f)) {
				if (!actor || actor==caster || actor->parentCell!=caster->parentCell ||
					samples.count+4 > maxPatches) continue;
				const auto feet = actor->GetPosition();
				const auto lock = actor->loadedData.LockRead();
				const auto* data = *lock;
				if (!data || !data->data3D) continue;
				auto nodePosition = [&](const RE::BSFixedString& name, float fallback) {
					auto* node = data->data3D->GetObjectByName(name);
					if (node && node->world.translate.GetDistance(feet)<3.5f &&
						node->world.translate.GetDistance(feet)>0.1f) return Read(node->world.translate);
					return Read(feet)+Point{0,0,fallback};
				};
				const auto torso = nodePosition(chest,1.15f);
				const double yaw = actor->GetAngleZ();
				const Point side{0.27*std::cos(yaw),-0.27*std::sin(yaw),0};
				const std::array points{torso,torso-side,torso+side,nodePosition(head,1.58f)};
				for (unsigned i=0; i<points.size(); ++i) {
					const auto n = samples.count++;
					const auto key = (std::uint64_t(actor->GetFormID())<<8) | i;
					auto& patch = samples.patches[n];
					patch.key = key;
					patch.material.capacity = 5.f;
					patch.joules = 100; // dry 20 C proxy, no invented freezable water
					samples.start[n] = samples.end[n] = points[i];
					for (std::size_t h=0; h<shot.used; ++h) {
						const auto& old = shot.history[h];
						if (old.key!=key) continue;
						const Point displacement = points[i]-old.surface.end.center;
						if (displacement.Dot(displacement)<4) {
							patch = old;
							samples.start[n] = old.surface.end.center;
						}
						break;
					}
				}
			}
		}

		// Aggregate across adjoining surface samples. Damage is proportional
		// to actual transfer only. A bare overlap or a pulse cannot deal damage.
		void Apply(const Shot& shot, RE::Actor* caster, std::span<Patch> patches)
		{
			const auto evidence = shot.converter.Evidence();
			for (std::size_t i=0; i+3<patches.size(); i+=4) {
				auto& chest = patches[i];
				for (unsigned k=1; k<4; ++k) Conduct(chest,patches[i+k]);
				double damage = 0;
				for (const auto& contact : evidence) {
					if ((contact.key>>8)!=(chest.key>>8)) continue;
					const auto& p = patches[i+(contact.key&3)];
					damage += (contact.removed*0.075+contact.added*0.09)*(1+0.5*p.stress);
				}
				if (!(damage>0)) continue;
				auto* actor = RE::TESForm::LookupByID<RE::Actor>(static_cast<ID>(chest.key>>8));
				if (!actor || actor->IsDead() || actor->parentCell!=caster->parentCell ||
					!actor->IsHostileToActor(caster)) continue;
				Kinetics::Track(actor,caster);
				Kinetics::ApplyDamage(actor,float(damage)*shot.power);
			}
		}

		bool Advance(Shot& shot, RE::Actor* caster, double seconds)
		{
			Clock preview = shot.clock;
			const auto steps = preview.Advance(seconds,false,[](auto,auto,auto){ return true; });
			if (!steps) { shot.clock = preview; return true; }
			Samples samples;
			Gather(shot,caster,samples);
			auto patches = std::span{samples.patches}.first(samples.count);
			unsigned index = 0;
			bool valid = true;
			shot.clock.Advance(seconds,false,[&](unsigned tick,double t0,double t1) {
				if (shot.converter.Done()) return false;
				Frame frame{shot.id,tick,shot.motion.At(t0),shot.motion.At(t1),1,tick>=359};
				auto& a = frame.start;
				auto& b = frame.end;
				if (!ClipWorld(caster,shot.axes.Evaluate(a.cryonic),shot.axes.Evaluate(b.cryonic),frame) ||
					!ClipWorld(caster,shot.axes.Evaluate(a.ember),shot.axes.Evaluate(b.ember),frame))
					return valid=false;
				for (std::size_t i=0; i<patches.size(); ++i) {
					const auto delta = samples.end[i]-samples.start[i];
					patches[i].surface = {{samples.start[i]+delta*(double(index)/steps),0},
						{samples.start[i]+delta*(double(index+1)/steps),0}};
				}
				++index;
				const auto pose = shot.motion.At(std::lerp(t0,t1,frame.clearUntil));
				if (!Draw(shot,pose,tick%4==0) || !shot.converter.Step(frame,patches,&shot.axes))
					return valid=false;
				const auto light = shot.converter.LightJ();
				if (light>0) Spark(pose.emitter,Mat::Plasma,1u+unsigned(light/3),0.045f);
				Apply(shot,caster,patches);
				return true;
			});
			shot.used = samples.count;
			std::copy(patches.begin(),patches.end(),shot.history.begin());
			return valid && !shot.converter.Done();
		}
	}

	bool Fire(RE::Actor* caster, std::string_view recipe, float power)
	{
		if (!caster || !caster->parentCell || !WorldRay::Ready() || !(power>0 && std::isfinite(power))) return false;
		auto slot = std::find_if(shots.begin(),shots.end(),[](const auto& s){return !s;});
		if (slot==shots.end()) return false;
		const auto data = nlohmann::json::parse(recipe,nullptr,false);
		if (!data.is_array() || data.size()!=3) return false;
		const auto opt = Parse(data[2]);
		if (!opt) return false;
		auto origin = caster->GetPosition();
		origin.z += 1.35f;
		Vec dir{};
		if (!Muzzle::Mouth(caster,origin,dir)) {
			origin = Muzzle::From(caster,origin);
			const float yaw = caster->GetAngleZ(), pitch = caster->GetAngleX();
			dir = Muzzle::Converge(caster,origin,{std::sin(yaw)*std::cos(pitch),
				std::cos(yaw)*std::cos(pitch),-std::sin(pitch)});
			if (!caster->IsPlayerRef()) {
				if (auto* target = Targeting::CombatTarget(caster))
					dir = WeaveSpatial::Torso(target->GetPosition())-origin;
			}
		}
		if (!(dir.Unitize()>0)) return false;
		const auto f = Read(dir);
		auto r = WeaveMesh::Cross(f,std::abs(f.z)<0.95 ? Point{0,0,1} : Point{0,1,0});
		r = r*(1/std::sqrt(r.Dot(r)));
		const auto u = WeaveMesh::Cross(r,f);
		Motion motion{Read(origin),f*(0.16*opt->speed),{},r,u,
			0.0045*opt->separation,0.003*opt->width,0.06*opt->spin};
		if (opt->inverted) { motion.right=r*(-1); motion.up=u*(-1); }
		const auto pose = motion.At(0);
		Shot shot{++sequence,caster->GetFormID(),caster->parentCell->GetFormID(),motion,
			{f,r,u},{},Converter{sequence,12.0*opt->Cost(),!opt->pulses}};
		shot.power = std::min(power,1.f);
		for (const auto& lobe : {pose.cryonic,pose.ember}) {
			const auto center = Write(lobe.center);
			const auto side = WorldRay::CastFor(caster,origin,center);
			const auto tip = WorldRay::CastFor(caster,center,Write(shot.axes.Evaluate(lobe).vertices[0]));
			if (!side.queried || side.hit || !tip.queried || tip.hit) return false;
		}
		if (!Draw(shot,pose,true)) return false;
		slot->emplace(std::move(shot));
		return true;
	}

	void Update(float seconds)
	{
		if (!(seconds>0 && std::isfinite(seconds))) return;
		for (auto& s : shots) {
			if (!s) continue;
			auto* owner = RE::TESForm::LookupByID<RE::Actor>(s->owner);
			if (!owner || owner->IsDead() || !owner->parentCell ||
				owner->parentCell->GetFormID()!=s->cell || !Advance(*s,owner,seconds)) {
				s->converter.Expire();
				s.reset();
			}
		}
	}

	void Clear()
	{
		for (auto& s : shots) {
			if (s) s->converter.Expire();
			s.reset();
		}
	}
}
