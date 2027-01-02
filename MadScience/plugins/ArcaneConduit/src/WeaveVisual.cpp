#include "WeaveVisual.h"
#include "WorldRay.h"
#include "RE/N/NiAVObject.h"
#include "RE/T/TESObjectREFR.h"
#include "Util/FormLookup.h"
#include "Util/Ini.h"
#include <mutex>
#include <chrono>

namespace ARC::WeaveVisual
{
	namespace
	{
		struct Binding
		{
			Ticket ticket{};
			RE::TESFormID ref{}, base{};
			unsigned heartbeat{};
			float applied{};
			WeaveSpatial::Sphere shape{};
			Kind kind{};
			Occlusion shadow{};
			std::shared_ptr<const WeaveShadow::Cube> map;
			std::shared_ptr<StaticLayer> layer;
			WeaveSpatial::Point origin{};
			float shadowAge{1};
		};
		std::mutex gate;
		Scars scars;
		// Eight paired shots, eight crystals, 24 fragments and four converter lights.
		// Four more lights are shared by short moving effects.
		// Six additional lights track independent films and environmental fires.
		std::array<Binding,62> bindings;
		struct Light {
			Ticket ticket{};
			unsigned owner{};
			float age{},life{};
			unsigned level{};
			double scale{1},target{1};
			WeaveSpatial::Point point{};
		};
		// 0 disables new LIGH references, 1 uses only the lower output
		// assets, 2 enables full output. Never modify global light forms.
		unsigned Lighting() {
			static const unsigned mode=unsigned(std::min<std::uint64_t>(2u,SFCF::Ini::FromPluginModule("ArcaneConduit.ini")
				.GetUInt("Weave","uDynamicLights",2)));
			return mode;
		}
		std::array<Light,10> lights;
		std::uint32_t sequence=std::uint32_t(std::chrono::steady_clock::now().time_since_epoch().count());
		Binding* Find(Ticket id)
		{
			if (id>0) for (auto& b : bindings) if (b.ticket==id) return &b;
			return nullptr;
		}
	}
	void Publish(const Scars& value) {
		std::scoped_lock guard(gate);
		scars=value;
	}
	Illumination Snapshot() {
		Illumination out;
		std::scoped_lock guard(gate);
		for(unsigned i=48;i<bindings.size();++i) {
			const auto& b=bindings[i];
			if(!b.ticket || !(b.shape.radius>.005)) continue;
			const auto p=b.shape.center;
			if(!(p.Dot(p)<1e12)) continue;
			const bool cold=b.kind==Kind::Glow || b.kind==Kind::Pulse;
			constexpr float lumens[]={320,1050,95,560,175,340,840};
			const auto index=unsigned(b.kind)-unsigned(Kind::Glow);
			if(index>=std::size(lumens)) continue;
			const float energy=lumens[index]*float(std::clamp(b.shape.radius,0.,1.25))/1050.f;
			const auto delta=p-b.origin;
			if(b.shadowAge<.15f && delta.Dot(delta)<.0004) {out.shadows[out.count]=b.shadow;out.maps[out.count]=b.map;}
			out.items[out.count++]={float(p.x),float(p.y),float(p.z),.32f+1.1f*std::sqrt(energy),
				cold?.52f:1.f,cold?.76f:.24f+.14f*energy,cold?1.f:.045f,energy};
		}
		for(unsigned i=0;i<scars.count;++i) {
			const auto& m=scars.marks[i];
			const auto p=m.center,n=m.normal;
			out.recession[out.count]=m.depth;
			out.items[out.count++]={float(p.x),float(p.y),float(p.z),m.radius,
				float(n.x),float(n.y),float(n.z),-m.amount};
		}
		return out;
	}
	bool Attach(Ticket id, RE::TESObjectREFR* ref)
	{
		if (!ref || !ref->GetBaseObject()) return false;
		const auto base = ref->GetBaseObject()->GetFormID();
		std::scoped_lock guard(gate);
		auto* b=Find(id);
		if (!b || b->ref || b->base!=base) return false;
		b->ref=ref->GetFormID();
		return true;
	}
	float Read(Ticket id,int axis)
	{
		std::scoped_lock guard(gate);
		const auto* b=Find(id);
		if (!b) return -1.f;
		if(axis==4) return float(b->heartbeat);
		const auto p=b->shape.center;
		return float(axis==0 ? p.x : axis==1 ? p.y : axis==2 ? p.z : b->shape.radius);
	}
	void Release(Ticket& id)
	{
		std::scoped_lock guard(gate);
		if (auto* b=Find(id)) *b={};
		id=0;
	}
	void TickLights(float seconds)
	{
		for(auto& l:lights) if(l.owner) {
			l.age+=seconds;
			l.life+=seconds;
			if(l.age>.18f) {Release(l.ticket);l={};continue;}
			const auto fade=std::clamp((.18-l.age)/.12,0.,1.);
			l.scale=Smooth(l.scale,l.target*fade,seconds);
			std::scoped_lock guard(gate);
			if(auto* b=Find(l.ticket)) b->shape.radius=l.scale;
		}
		// Refresh at most two lights per tick. Engine calls stay outside gate.
		static unsigned cursor{};
		std::array<Binding,2> jobs;
		unsigned jobsCount=0;
		{
			std::scoped_lock guard(gate);
			for(unsigned i=48;i<bindings.size();++i) bindings[i].shadowAge+=seconds;
			for(unsigned i=0;i<14 && jobsCount<2;++i) {
				const auto& b=bindings[48+(cursor++%14)];
				const auto delta=b.shape.center-b.origin;
				if(b.ticket && b.shape.radius>.005 && b.shape.center.Dot(b.shape.center)<1e12 &&
					(b.shadowAge>=.08f || delta.Dot(delta)>=.0004)) jobs[jobsCount++]=b;
			}
		}
		for(unsigned i=0;i<jobsCount;++i) {
			const auto p=jobs[i].shape.center;
			const RE::NiPoint3 from{float(p.x),float(p.y),float(p.z)};
			auto map=std::make_shared<WeaveShadow::Cube>();
			CastMesh(p,*map,jobs[i].layer);
			Occlusion shadow;
			for(unsigned side=0;side<6;++side) {
				const float d=side%2 ? -1.6f:1.6f;
				const RE::NiPoint3 ray{side/2==0?d:0,side/2==1?d:0,side/2==2?d:0};
				const auto hit=WorldRay::Cast(from,from+ray);
				if(hit.queried && hit.hit)
					shadow.Set(side,{hit.normal.x,hit.normal.y,hit.normal.z},hit.distance);
			}
			std::scoped_lock guard(gate);
			if(auto* b=Find(jobs[i].ticket)) {
				b->layer=std::move(jobs[i].layer);
				b->map=map->hits ? std::move(map):nullptr;
				b->shadow=shadow;b->origin=p;b->shadowAge=0;
			}
		}
		// Snapshot under the VM lock and call the engine on the game thread.
		// Only attached temporary light references can receive scale changes.
		std::array<Binding,14> updates;
		unsigned count=0;
		{
			std::scoped_lock guard(gate);
			for(unsigned i=48;i<bindings.size();++i) {
				const auto& b=bindings[i];
				if(!b.ref || !(b.shape.radius>0)) continue;
				const auto desired=float(std::clamp(b.shape.radius,.10,1.25));
				if(std::abs(b.applied-desired)<.002f) continue;
				updates[count]=b;
				updates[count++].applied=desired;
			}
		}
		for(unsigned i=0;i<count;++i) {
			const auto& copy=updates[i];
			const auto desired=copy.applied;
			auto* ref=RE::TESForm::LookupByID<RE::TESObjectREFR>(copy.ref);
			if(!ref || ref->IsDeleted() || !ref->GetBaseObject() ||
				ref->GetBaseObject()->GetFormID()!=copy.base) continue;
			ref->SetScale(desired);
			std::scoped_lock guard(gate);
			if(auto* b=Find(copy.ticket)) b->applied=desired;
		}
	}
	void Clear()
	{
		lights={};
		std::scoped_lock guard(gate);
		bindings={};scars={};
	}
	static void Place(Ticket& id, Kind kind, RE::TESObjectREFR* anchor, WeaveSpatial::Sphere shape,
		const WeaveMesh::Basis& axes,bool transient)
	{
		if (id<0 || !anchor) return;
		const bool light = kind>=Kind::Glow;
		if(light && Lighting()==0) return;
		if(light && Lighting()==1) {
			if(kind>=Kind::Coal) kind=Kind::Coal;
			if(kind==Kind::Pulse) kind=Kind::Glow;
		}
		bool create=false;
		RE::TESFormID refID{},base{};
		if (!id) {
			if (!(shape.radius>0) && kind!=Kind::Pulse) return;
			static constexpr const char* names[]={"Arc_Weave_Cryonic","Arc_Weave_Ember","Arc_Weave_Crystal",
				"Arc_Weave_Glow","Arc_Weave_Pulse","Arc_Weave_Coal","Arc_Weave_Blaze",
				"Arc_Weave_Cinder","Arc_Weave_Flare","Arc_Weave_Inferno"};
			auto* form=SFCF::Forms::ByEditorID(names[int(kind)-0x800]);
			if (!form) { id=-1; return; }
			base=form->GetFormID();
		}
		{
			std::scoped_lock guard(gate);
			if (!id) {
				const bool film=kind>=Kind::Coal && !transient;
				for (std::size_t i=film ? 56 : transient ? 52 : light ? 48 : 0;i<(film ? 62 : transient ? 56 : light ? 52 : 48);++i) {
					if (bindings[i].ticket) continue;
					sequence=(sequence%0x7ffffffeu)+1;
					id=Ticket(sequence);
					bindings[i]={id,0,base,0,0,shape,kind};
					create=true;
					break;
				}
			}
			auto* b=Find(id);
			if (!b) return;
			b->shape=shape;
			b->heartbeat=(b->heartbeat+1)&0x7fffff;
			refID=b->ref;
			base=b->base;
		}
		// Never enter the VM while holding the binding mutex.
		if (create && !Spawn(id,kind,anchor)) { Release(id); id=-1; return; }
		if (light || !refID || !(shape.radius>0)) return;
		auto* ref=RE::TESForm::LookupByID<RE::TESObjectREFR>(refID);
		if (!ref || ref->IsDeleted() || !ref->GetBaseObject() || ref->GetBaseObject()->GetFormID()!=base) return;
		const auto p=shape.center;
		const RE::NiPoint3 position{float(p.x),float(p.y),float(p.z)};
		ref->data.location=position;
		{
			const auto lock=ref->loadedData.LockRead();
			auto* data=*lock;
			if (!data || !data->data3D) return;
			auto* root=data->data3D.get();
			RE::NiTransform world{};
			world.translate=position;
			world.scale=float(shape.radius);
			const auto x=axes.right, y=axes.up, z=axes.forward;
			world.rotate=RE::NiMatrix3(float(x.x),float(y.x),float(z.x),0,
				float(x.y),float(y.y),float(z.y),0,float(x.z),float(y.z),float(z.z),0);
			root->local=root->parent ? root->parent->world.Inverse()*world : world;
			root->world=world;
		}
		ref->Set3DUpdateFlag(1u);
	}
	void Pose(Ticket& id, Kind kind, RE::TESObjectREFR* anchor, WeaveSpatial::Sphere shape,
		const WeaveMesh::Basis& axes)
	{
		Place(id,kind,anchor,shape,axes,false);
	}
	void Firelight(RE::TESObjectREFR* anchor,WeaveSpatial::Point point,unsigned id,double power)
	{
		if(!anchor || !id || !Lighting() || !std::isfinite(power)) return;
		constexpr Kind levels[]={Kind::Coal,Kind::Cinder,Kind::Flare,Kind::Blaze,Kind::Inferno};
		Light* best=nullptr;
		for(int i=4;i<10;++i) {
			auto& slot=lights[i];
			if(slot.owner==id) {best=&slot;break;}
			if(!best || (!slot.owner && best->owner) ||
				(slot.owner && best->owner && slot.level<best->level)) best=&slot;
		}
		if(!best) return;
		const auto level=Lighting()==1 ? 0u : FireLevel(power,best->owner==id ? best->level:0);
		if(best->owner && best->owner!=id) {
			// Avoid a rapid cycle of VM replacements when fires compete.
			if(level<best->level+2 || best->life<.35f) return;
			Release(best->ticket);
			*best={};
		}
		if(best->level!=level && (!best->ticket || best->life>.15f)) {
			Release(best->ticket);
			best->life=0;
			best->level=level;
		}
		best->owner=id;
		best->age=0;
		best->target=Lighting()==1 ? .8 : FireScale(power,best->level);
		if(!best->ticket) best->scale=best->target;
		Place(best->ticket,levels[best->level],anchor,{point,best->scale},{},false);
	}
	void Illuminate(RE::TESObjectREFR* anchor,WeaveSpatial::Point point,bool electric)
	{
		if(!anchor || !Lighting()) return;
		auto* pair=lights.data()+(electric ? 2:0);
		Light* best=nullptr;
		double nearest=1.5*1.5;
		for(auto* slot=pair;slot<pair+2;++slot) {
			if(slot->owner!=anchor->GetFormID()) continue;
			const auto delta=point-slot->point;
			if(delta.Dot(delta)<nearest) {best=slot;nearest=delta.Dot(delta);}
		}
		// Distant branches from the same caster may now use separate
		// references. Do not teleport a live light between unrelated hits.
		if(!best) for(auto* slot=pair;slot<pair+2;++slot) {
			if(!slot->owner || (slot->owner==anchor->GetFormID() && slot->age>.06f)) {
				best=slot;break;
			}
		}
		if(!best) return;
		best->point=point;
		best->owner=anchor->GetFormID();
		best->age=0;
		best->target=Lighting()==1 ? .8:1.;
		Place(best->ticket,electric ? Kind::Pulse:Kind::Blaze,anchor,{point,best->scale},{},true);
	}
}
