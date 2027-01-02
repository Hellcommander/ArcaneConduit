#pragma once
#include "WeaveSkin.h"
#include "WeaveGrowth.h"
namespace ARC::SurfaceFlow {
	std::shared_ptr<const WeaveGrowth::Wear> WearFor(std::uint64_t key,unsigned base,unsigned cell);
}
#include "WeaveDeformation.h"
#include "RE/N/NiNode.h"
#include "RE/T/TESObjectCELL.h"
#include "RE/T/TESObjectREFR.h"
#include "RE/T/TESBoundObject.h"
#include <charconv>
#include <unordered_set>
#include <cstring>

namespace ARC::WeaveScenery
{
	using WeaveSpatial::Point;
	using Vec=RE::NiPoint3;
	using Pair=std::pair<RE::NiTransform,RE::NiTransform>;
	inline Point Read(Vec v) {return {v.x,v.y,v.z};}
	inline Vec Write(Point p) {return {float(p.x),float(p.y),float(p.z)};}
	inline bool Pose(WeaveSkin::Part& part,const std::vector<Pair>& matrices,bool reuse=false,const WeaveGrowth::Wear* wear=nullptr)
	{
		const auto& shape=part.shape;
		std::vector<unsigned char> dirty(reuse && shape->width ? matrices.size():0,1);
		std::vector<WeaveContact::Axes> bends(matrices.size()),early(matrices.size()),late(matrices.size());
		for(std::size_t i=0;i<matrices.size();++i) {
			if(shape->width && !shape->used[i]) continue;
			const auto& [a,b]=matrices[i];
			if(!dirty.empty() && std::memcmp(&a,&b,sizeof(a))==0) {dirty[i]=0;continue;}
			if(!(a.scale>0 && b.scale>0)) continue;
			auto axes=[](const auto& m) {
				return WeaveContact::Axes{Read(m.rotate*Vec{1,0,0}),
					Read(m.rotate*Vec{0,1,0}),Read(m.rotate*Vec{0,0,1})};
			};
			const auto old=axes(a),now=axes(b);
			auto mid=WeaveDeformation::Mid(old,now);
			const auto first=WeaveDeformation::Mid(old,mid), last=WeaveDeformation::Mid(mid,now);
			const double scale=.5*(a.scale+b.scale);
			for(unsigned j=0;j<3;++j) {
				bends[i][j]=mid[j]*scale-(old[j]*a.scale+now[j]*b.scale)*.5;
				early[i][j]=(first[j]*(a.scale+scale)-old[j]*a.scale-mid[j]*scale)*.5;
				late[i][j]=(last[j]*(scale+b.scale)-mid[j]*scale-now[j]*b.scale)*.5;
			}
		}
		return part.Pose([&](unsigned i,Point local){
			if(wear) local=wear->Recede(local);
			const auto& [a,b]=matrices[i];
			auto apply=[&](const auto& xf){return Read(xf.translate+(xf.rotate*Write(local))*xf.scale);};
			auto residual=[&](const auto& t){return t[0]*local.x+t[1]*local.y+t[2]*local.z;};
			return WeaveContact::Vertex{a.scale>0 ? apply(a):apply(b),apply(b),
				residual(bends[i]),residual(early[i]),residual(late[i])};
		},dirty.empty()?nullptr:&dirty);
	}

	struct Model {unsigned kind; std::string mesh,name;};
	inline bool Equal(const RE::NiTransform& a,const RE::NiTransform& b) {
		return std::memcmp(&a,&b,sizeof(a))==0;
	}
	struct Section {
		unsigned kind,id;
		const Model* model;
		RE::NiTransform xf,old;
		RE::NiBound bound;
		mutable std::shared_ptr<WeaveSkin::Part> part;
		std::shared_ptr<const WeaveGrowth::Wear> wear;
		bool Near(Point center,double radius) const {
			// Enclose a full turn about the geometry pivot during translation.
			if(!(bound.radius>0 && bound.radius<1e5f)) return true;
			auto c=Read(bound.center);
			const auto len=[](Point p){return std::sqrt(p.Dot(p));};
			double r=bound.radius+.025;
			if(!Equal(old,xf) && old.scale>0) {
				const auto pivot=Read(xf.translate);
				r=(r+len(c-pivot))*std::max(1.,double(old.scale)/xf.scale)+len(pivot-Read(old.translate));
				c=pivot;
			}
			const auto delta=c-center;
			return !(delta.Dot(delta)>(r+radius)*(r+radius));
		}
		mutable std::shared_ptr<WeaveSkin::Part> refined{};
		// Conduction follows the authored solid beneath localized surface wear.
		// Both meshes still use the current section transforms.
		mutable std::shared_ptr<WeaveSkin::Part> thermal{};
		const WeaveSkin::Part* Mesh(bool detailed=false,bool includeWear=true) const;
		const WeaveSkin::Part* ThermalMesh() const {return Mesh(false,false);}
		Point Local(Point world) const {
			const auto d=(world-Read(xf.translate))*(1./xf.scale);
			return {d.Dot(Read(xf.rotate*Vec{1,0,0})),d.Dot(Read(xf.rotate*Vec{0,1,0})),d.Dot(Read(xf.rotate*Vec{0,0,1}))};
		}
		Vec World(Point p) const {return xf.translate+(xf.rotate*Write(p))*xf.scale;}
	};
	struct Store {
		WeaveSkin::Catalog meshes{"Data/SFSE/Plugins/ArcaneConduit/WeaveSurfaces.bin"};
		std::unordered_map<unsigned,std::vector<Model>> models;
		std::unordered_set<unsigned> combustible;
		std::unordered_map<unsigned,std::vector<Section>> posed,last;
		struct Region {
			unsigned cell;
			Point center;
			double radius;
			std::vector<unsigned> ids;
		};
		std::vector<Region> regions;
		unsigned frames{};
		Store() {
			std::ifstream file("Data/SFSE/Plugins/ArcaneConduit/WeaveFuels.txt",std::ios::binary);
			std::string line;
			models.reserve(30000);
			combustible.reserve(6000);
			while(std::getline(file,line)) {
				if(!line.empty() && line.back()=='\r') line.pop_back();
				unsigned form{};
				Model m{};
				const auto end=line.data()+line.size();
				const char* p=line.data();
				auto number=[&](unsigned& value) {
					const auto result=std::from_chars(p,end,value);
					if(result.ec!=std::errc{} || result.ptr==end || *result.ptr!='\t') return false;
					p=result.ptr+1;
					return true;
				};
				if(!number(form) || !number(m.kind) || !form || m.kind>8) {
					models.clear();combustible.clear();break;
				}
				const auto split=std::find(p,static_cast<const char*>(end),'\t');
				if(split==end || split+1==end || !meshes.entries.contains(m.mesh.assign(p,split))) {
					models.clear();combustible.clear();break;
				}
				m.name.assign(split+1);
				if(m.kind) combustible.insert(form);
				auto& sections=models[form];
				if(sections.size()>=128) {models.clear();combustible.clear();break;}
				sections.push_back(std::move(m));
			}
		}
	};
	inline Store*& Active() {static Store* active{};return active;}
	inline Store& Data() {static Store data;Active()=&data;return data;}
	inline const WeaveSkin::Part* Section::Mesh(bool detailed,bool includeWear) const {
		const auto* recession=includeWear ? wear.get():nullptr;
		auto& result=!includeWear && wear ? thermal:detailed && recession ? refined:part;
		if(result) return result.get();
		auto shape=Data().meshes.Find(model->mesh.c_str());
		if(!shape || shape->width) return nullptr;
		auto next=std::make_shared<WeaveSkin::Part>();
		next->shape=shape;
		if(detailed && recession && shape->indices.size()<=196608) {
			auto copy=std::make_shared<WeaveSkin::Shape>();
			copy->positions=shape->positions;
			copy->scale=shape->scale;
			copy->indices=shape->indices;
			if(recession->Refine(*copy)) next->shape=std::move(copy);
		}
		if(Equal(old,xf)) {
			if(!next->Stationary([&](Point p){return Read(World(recession?recession->Recede(p):p));})) return nullptr;
		} else if(!Pose(*next,{{old,xf}},false,recession)) return nullptr;
		result=std::move(next);
		return result.get();
	}
	inline void Reset(bool force=false) {
		if(!Active()) return;
		auto& d=*Active();
		d.regions.clear();
		d.last.clear();
		if(force) d.posed.clear();
		if(!d.posed.empty() || force) {
			d.last.swap(d.posed);
			// Reuse immutable stationary collision data for consecutive queries.
			// Bound retention even when a large room contains many sections.
			std::size_t left=300000;
			for(auto& [id,sections]:d.last) for(auto& s:sections) for(auto* mesh:{&s.part,&s.refined,&s.thermal}) {
				if(!*mesh) continue;
				const auto n=(*mesh)->points.size();
				if(n>left || !Equal(s.old,s.xf)) mesh->reset();
				else left-=n;
			}
			if(force || ++d.frames>=120) {d.meshes.Trim();d.frames=0;}
		}
	}
	// Adjacent shards and combustion pulses share one wider reference
	// enumeration. Re-resolve IDs and check current cell on every use.
	inline std::vector<RE::NiPointer<RE::TESObjectREFR>> Candidates(
		RE::TESObjectCELL* cell,Point center,double radius,bool heat)
	{
		auto& d=Data();
		const auto id=cell->GetFormID();
		auto region=std::find_if(d.regions.begin(),d.regions.end(),[&](const Store::Region& r){
			const auto delta=r.center-center;
			const double margin=r.radius-radius;
			return r.cell==id && margin>=0 && delta.Dot(delta)<=margin*margin;
		});
		if(region==d.regions.end()) {
			if(d.regions.size()>=16) d.regions.erase(d.regions.begin());
			auto& r=d.regions.emplace_back(Store::Region{id,center,radius+4,{}});
			cell->ForEachReferenceInRange(RE::NiPoint3A(float(center.x),float(center.y),float(center.z)),float(r.radius),
				[&](const RE::NiPointer<RE::TESObjectREFR>& ref){
					if(ref && ref->GetFormID() && ref->GetBaseObject() && d.models.contains(ref->GetBaseObject()->GetFormID()))
						r.ids.push_back(ref->GetFormID());
					return RE::BSContainer::ForEachResult::kContinue;
				});
			region=d.regions.end()-1;
		}
		std::vector<RE::NiPointer<RE::TESObjectREFR>> result;
		for(auto key:region->ids) {
			auto* ref=RE::TESForm::LookupByID<RE::TESObjectREFR>(key);
			if(!ref || ref->parentCell!=cell || ref->IsDeleted() || !ref->GetBaseObject()) continue;
			if(heat && !d.combustible.contains(ref->GetBaseObject()->GetFormID())) continue;
			if(ref->GetPosition().GetDistance(Write(center))<=radius) result.emplace_back(ref);
		}
		return result;
	}
	inline const std::vector<Section>& Evaluate(RE::TESObjectREFR* ref) {
		auto& d=Data();
		auto [it,fresh]=d.posed.try_emplace(ref->GetFormID());
		auto& sections=it->second;
		if(!fresh || !ref->GetBaseObject()) return sections;
		const auto found=d.models.find(ref->GetBaseObject()->GetFormID());
		if(found==d.models.end()) return sections;
		struct Snapshot {Pair motion;RE::NiBound bound;};
		std::unordered_map<std::string,Snapshot> parts;
		bool duplicate=false;
		{
			const auto lock=ref->loadedData.LockRead();
			const auto* data=*lock;
			if(!data || !data->data3D) return sections;
			auto walk=[&](auto&& self,RE::NiAVObject* obj,unsigned depth)->void {
				if(!obj || depth>64 || (obj->flags&1)) return;
				if(auto* node=obj->GetAsNiNode()) {
					for(auto& child:node->Children()) self(self,child.get(),depth+1);
				} else if(obj->GetAsBSGeometry() && obj->name.c_str()) {
					if(!parts.try_emplace(obj->name.c_str(),Snapshot{{obj->previousWorld,obj->world},obj->worldBound}).second) duplicate=true;
				}
			};
			walk(walk,data->data3D.get(),0);
		}
		if(duplicate) return sections;
		const auto prior=d.last.find(ref->GetFormID());
		unsigned id=0;
		for(auto& m:found->second) {
			auto xf=parts.find(m.name);
			++id;
			if(xf==parts.end()) {sections.clear();break;}
			const auto& [old,now]=xf->second.motion;
			if(!(now.scale>0)) {sections.clear();break;}
			auto& current=sections.emplace_back(Section{m.kind,id,&m,now,old,xf->second.bound,{},{}});
			if(m.kind && ref->parentCell) current.wear=SurfaceFlow::WearFor(
				(std::uint64_t(ref->GetFormID())<<32)|id,found->first,ref->parentCell->GetFormID());
			if(prior!=d.last.end() && id<=prior->second.size()) {
				const auto& last=prior->second[id-1];
				if(last.model==&m && Equal(old,now) && Equal(last.xf,now)) {
					if(current.wear==last.wear) {
						current.part=last.part;
						current.refined=last.refined;
					}
					if(current.wear) current.thermal=last.wear ? last.thermal:last.part;
				}
			}
		}
		return sections;
	}
}
