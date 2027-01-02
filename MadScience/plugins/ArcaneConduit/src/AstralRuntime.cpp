#include "AstralRuntime.h"
#include <chrono>
#include "WeaveScenery.h"
#include "WeaveTerrain.h"
#include "WeaveRender.h"
#include "WeaveDeformation.h"
#include "WeaveGrowth.h"
#include "ArcPath.h"
#include "RE/N/NiNode.h"
#include "AstralCrystal.h"
#include "WeaveVisual.h"
#include "PlanetContext.h"
#include "Wetness.h"
#include "AstralRecipe.h"
#include "EmitQueue.h"
#include "Kinetics.h"
#include "Muzzle.h"
#include "Targeting.h"
#include "WorldRay.h"
#include "RE/A/Actor.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/B/BSFixedString.h"
#include "RE/N/NiAVObject.h"
#include "RE/T/TESObjectCELL.h"
#include "RE/T/TESWorldSpace.h"
#include "REX/LOG.h"

namespace { ARC::WeaveDeformation::Frame deformed; }

// In-process C ABI for a CPU mesh producer. Submit before the next BeginFrame.
extern "C" __declspec(dllexport) bool ARC_SubmitDeformedMeshV1(unsigned actor,unsigned cell,
	const char* parent,const char* name,const ARC::WeaveDeformation::XYZ* poses,unsigned vertices,
	const std::uint16_t* indices,unsigned count) noexcept
{
	try {return deformed.Submit(actor,cell,parent,name,poses,vertices,indices,count);}
	catch(...) {return false;}
}

namespace ARC::AstralFire
{
	namespace
	{
		using Vec = RE::NiPoint3;
		using ID = RE::TESFormID;
		using Mat = FLP::Emit::Material;
		using Hull = WeaveSurface::Mesh;
		using WeaveVisual::Kind;
		using WeaveVisual::Ticket;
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
			Crystal crystal{};
			Lamp lamp{};
			Ticket cold{}, hot{}, ice{}, light{};
			bool pulses{};
			Hull iceMesh{};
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
			const auto cold = WeaveSurface::Evaluate(shot.axes,pose.cryonic);
			const auto hot = WeaveSurface::Evaluate(shot.axes,pose.ember);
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

		// Sweep each welded render vertex and centre separately. The link
		// between the lobes has no contact authority.
		bool ClipWorld(RE::Actor* caster, const Hull& a, const Hull& b, Frame& frame,bool crystal=false)
		{
			auto trace=[&](Point from,Point to) {
				if(frame.clearUntil<=0) return true;
				const double endFraction=frame.clearUntil;
				const auto start=Write(from),end=Write(from+(to-from)*endFraction);
				const float length = start.GetDistance(end);
				if (!(length > 0.00001f)) return true;
				const auto ray = WorldRay::CastFor(caster,start,end);
				if (!ray.queried) return false;
				if (ray.hit) {
					frame.terminal = true;
					frame.clearUntil = std::min(frame.clearUntil, endFraction*double(std::clamp(ray.distance/length,0.f,1.f)));
				}
				return true;
			};
			if(!trace(a.center,b.center)) return false;
			for(std::size_t i=0;i<a.vertices.size();++i)
				if(!trace(a.vertices[i],b.vertices[i])) return false;
			// Include interior points on rotating faces. A thin obstacle can
			// thread between every corner while still crossing a face.
			if(crystal) for(auto [i,j,k]:WeaveSurface::faces) {
				auto centroid=[&](const Hull& h){return (h.vertices[i]+h.vertices[j]+h.vertices[k])*(1./3);};
				if(!trace(centroid(a),centroid(b))) return false;
			}
			return true;
		}

		using Body=WeaveSkin::Body;
		struct History {
			std::string key;
			std::vector<RE::NiTransform> palette;
			std::size_t slot{};
			bool shield{},stationary{};
		};
		struct Snapshot : Body {
			bool complete{};
			ID cell{};
			std::vector<History> history;
		};
		std::unordered_map<ID,Snapshot> posed,priorPoses;
		WeaveSkin::Catalog& Models()
		{
			static WeaveSkin::Catalog catalog("Data/SFSE/Plugins/ArcaneConduit/WeaveSkin.bin");
			return catalog;
		}

		WeaveSkin::Catalog& Attachments()
		{
			static WeaveSkin::Catalog catalog("Data/SFSE/Plugins/ArcaneConduit/WeaveAttachments.bin");
			return catalog;
		}

		// Copy transforms under the scene lock. No scene pointers survive this call.
		const Body& EvaluateActor(RE::Actor* actor,bool shieldOnly=false)
		{
			auto [it,fresh]=posed.try_emplace(actor->GetFormID());
			auto& body=it->second;
			// An intervening shield query should not skin the entire crowd.
			// If later queried as a target, fill in the missing skin once.
			if(!fresh && (shieldOnly || body.complete)) return body;
			body.complete=!shieldOnly;
			using Pair=std::pair<RE::NiTransform,RE::NiTransform>;
			body.cell=actor->parentCell ? actor->parentCell->GetFormID():0;
			struct Joint { Pair xf;unsigned branch; };
			std::unordered_map<std::string,std::vector<Joint>> joints;
			std::vector<unsigned> parents{0},depths{0};
			struct Instance {std::string name,parent;Pair xf;unsigned branch;const void* geometry;};
			const auto prior=priorPoses.find(actor->GetFormID());
			auto* last=prior!=priorPoses.end() && body.cell && prior->second.cell==body.cell ? &prior->second:nullptr;
			std::vector<Instance> parts;
			{
				const auto lock=actor->loadedData.LockRead();
				const auto* data=*lock;
				if(!data || !data->data3D) return body;
				const auto walk=[&](auto&& self,RE::NiAVObject* obj,unsigned depth,const char* parent,unsigned branch)->void {
					if(!obj || depth>64 || (obj->flags&1)) return;
					const char* name=obj->name.c_str();
					if(auto* node=obj->GetAsNiNode()) {
						const unsigned nodeID=unsigned(parents.size());
						parents.push_back(branch);
						depths.push_back(depth+1);
						if(!shieldOnly && name && *name)
							joints[name].push_back({{obj->previousWorld,obj->world},nodeID});
						for(auto& child:node->Children()) self(self,child.get(),depth+1,name,nodeID);
						return;
					}
					if(!name || !*name) return;
					auto* geometry=obj->GetAsBSGeometry();
					if(!geometry) return;
					const std::string_view label(name);
					if(label.starts_with("CS770_Wave")) return;
					if(label.starts_with("CS770_") ? fresh : !shieldOnly)
						parts.push_back({name,parent ? parent:"",Pair{obj->previousWorld,obj->world},branch,geometry});
				};
				walk(walk,data->data3D.get(),0,nullptr,0);
			}
			// Prefer the skeleton sharing the deepest common parent with this
			// visible part. Duplicate equipment roots can reuse joint names.
			auto common=[&](unsigned a,unsigned b) {
				while(depths[a]>depths[b]) a=parents[a];
				while(depths[b]>depths[a]) b=parents[b];
				while(a!=b) {a=parents[a];b=parents[b];}
				return depths[a];
			};
			for(auto& [name,parent,xf,branch,geometry]:parts) {
				const auto serial=WeaveRender::registry.See(geometry,actor->GetFormID(),body.cell,parent,name);
				const bool shield=name.starts_with("CS770_");
				if(!deformed.active.empty()) {
					WeaveSkin::Part captured{};
					if((serial && deformed.Take(actor->GetFormID(),body.cell,WeaveRender::NativeKey(serial),name,captured)) ||
						deformed.Take(actor->GetFormID(),body.cell,parent,name,captured)) {
						captured.surfaceName=name;
						(shield ? body.shield:body.skin).push_back(std::move(captured));
						continue;
					}
				}
				auto shape=!shield && !parent.empty() ?
					Attachments().Find((parent+"\x1f"+name).c_str()):nullptr;
				if(!shape) shape=Models().Find(name.c_str());
				if(!shape) continue;
				std::vector<Pair> matrices;
				if(!shape->width) matrices.push_back(xf);
				else {
					for(auto& bone:shape->bones) {
						const auto joint=joints.find(bone.name);
						if(joint==joints.end()) {
							if(shape->used[matrices.size()]) break;
							matrices.emplace_back();
							continue;
						}
						const auto& options=joint->second;
						const auto* selected=&options.front();
						if(options.size()>1) for(const auto& choice:options)
							if(common(branch,choice.branch)>common(branch,selected->branch)) selected=&choice;
						matrices.push_back(selected->xf);
					}
					if(matrices.size()!=shape->bones.size()) continue;
				}
				auto& output=shield ? body.shield : body.skin;
				History h{parent+"\x1f"+name+"\x1f"+std::to_string(branch),{},output.size(),shield,true};
				WeaveSkin::Part part{shape};
				bool reusable=false,matched=false;
				if(last) for(auto& prev:last->history) {
					if(prev.shield!=shield || prev.key!=h.key || prev.palette.size()!=matrices.size()) continue;
					auto& old=(shield ? last->shield:last->skin)[prev.slot];
					if(old.shape!=shape) continue;
					// Reuse the last observed palette only across consecutive
					// frames of the same loaded shape. Pose rejects teleports.
					part=std::move(old);
					reusable=prev.stationary;
					matched=true;
					for(std::size_t i=0;i<matrices.size();++i) {
						if(shape->width && !shape->used[i]) continue;
						matrices[i].first=prev.palette[i];
					}
					break;
				}
				h.palette.reserve(matrices.size());
				for(std::size_t i=0;i<matrices.size();++i) {
					const auto& [a,b]=matrices[i];
					h.palette.push_back(b);
					if(!shape->width || shape->used[i]) h.stationary&=WeaveScenery::Equal(a,b);
				}
				if((reusable && h.stationary) || WeaveScenery::Pose(part,matrices,matched)) {
					const auto capture=[&]() {
						if(!serial || !shape->width || WeaveRender::window.data.empty()) return false;
						const auto& t=xf.second;
						using WeaveScenery::Read;
						WeaveRender::NativeWindow::Basis basis{Read(t.translate),
							Read(t.rotate*RE::NiPoint3{t.scale,0,0}),Read(t.rotate*RE::NiPoint3{0,t.scale,0}),
							Read(t.rotate*RE::NiPoint3{0,0,t.scale})};
						return WeaveRender::window.Fit(part,WeaveRender::Clock::now(),t.scale>0 ? &basis:nullptr,serial);
					};
					if(capture()) {
						// A captured endpoint must never become a reusable skeletal pose.
						h.stationary=false;
						h.palette.clear();
						static unsigned accepted{};
						if(accepted<5) {
							++accepted;
							REX::INFO("[WeaveSkin] native match ref {:#x} vertices {}",actor->GetFormID(),part.points.size());
						}
					}
					part.surfaceName=name;
					output.push_back(std::move(part));
					body.history.push_back(std::move(h));
				}
			}
			return body;
		}

		struct Samples {
			std::array<Patch,maxPatches> patches{};
			std::vector<const Body*> shields,targets;
			std::size_t count{};
			void Block(const WeaveSurface::SweepMesh& mesh,double a,double b,Frame& frame) const {
				for(auto* body:shields) {
					auto hit=body->Test(mesh,a,b,frame.clearUntil,true);
					if(hit.Hit()) {frame.clearUntil=hit.enter;frame.terminal=true;}
				}
			}
		};

		void Gather(const Shot& shot, RE::Actor* caster, Samples& samples)
		{
			const auto origin=Write(shot.motion.At(shot.clock.tick*dt).emitter);
			for(auto* actor:Targeting::ActorsNearPoint(caster,origin,7.f,caster)) {
				if(!actor || actor==caster || actor->parentCell!=caster->parentCell) continue;
				const auto& body=EvaluateActor(actor);
				if(!body.shield.empty()) samples.shields.push_back(&body);
				if(body.skin.empty() || actor->IsDead() || !actor->IsHostileToActor(caster) ||
					samples.count>=maxPatches-1) continue;
				auto& p=samples.patches[samples.count++];
				p.key=actor->GetFormID();
				p.material.capacity=5.f;
				p.joules=100;
				for(std::size_t h=0;h<shot.used;++h) if(shot.history[h].key==p.key) p=shot.history[h];
				p.animated=true;
				samples.targets.push_back(&body);
			}
		}

		void Apply(const Shot& shot, RE::Actor* caster, std::span<Patch> patches)
		{
			for(const auto& contact:shot.converter.Evidence()) {
				auto p=std::find_if(patches.begin(),patches.end(),[&](auto& x){return x.key==contact.key;});
				if(p==patches.end()) continue;
				const auto damage=(contact.removed*.075+contact.added*.09)*(1+.5*p->stress);
				if(!(damage>0)) continue;
				auto* actor=RE::TESForm::LookupByID<RE::Actor>(static_cast<ID>(contact.key));
				if(!actor || actor->IsDead() || actor->parentCell!=caster->parentCell ||
					!actor->IsHostileToActor(caster)) continue;
				Kinetics::Track(actor,caster);
				Kinetics::ApplyDamage(actor,float(damage)*shot.power);
			}
		}

		struct Fragment
		{
			ID owner{},cell{};
			Point center{},velocity{};
			WeaveMesh::Basis axes{};
			Crystal::Piece piece{};
			double remaining{};
			Ticket mesh{};
			Point previous{};
			double oldRadius{};
			Point omega{};
			WeaveMesh::Basis previousAxes{};
		};
		std::array<Fragment,24> fragments;

		void Shatter(Shot& shot, Point at)
		{
			const auto pieces=shot.crystal.Break();
			WeaveVisual::Release(shot.ice);
			for (std::size_t i=0;i<pieces.size();++i) {
				if (!(pieces[i].grams>0)) continue;
				const auto slot=std::find_if(fragments.begin(),fragments.end(),[](auto& x){return x.remaining<=0;});
				if (slot==fragments.end()) {
					Spark(at,Mat::Ice,3,.12f);
					continue;
				}
				// Divide inherited velocity between axial and transverse motion.
				const auto side = i==0 ? shot.axes.up : (shot.axes.right*(i==1 ? 1. : -1.)-shot.axes.up);
				const auto velocity=shot.motion.velocity*.35+side*1.6;
				auto axes=shot.axes;
				axes.forward=axes.forward*(-1);
				axes.right=axes.right*(-1);
				*slot={shot.owner,shot.cell,at,velocity,axes,pieces[i],.55,0};
				slot->omega=WeaveMesh::Cross(axes.forward,side)*5.+axes.forward*(i==0 ? 2. : -2.);
			}
		}

		// Only the game-thread query retains reference pointers. The cached
		// sections are immutable copies of this frame's animated triangles.
		template<class F> void NearSurfaces(RE::Actor* owner,Point from,Point to,F visit) {
			const auto center=(from+to)*.5;
			const double radius=.5*WeaveGrowth::Length(to-from)+.5;
			const float reach=float(16.+radius);
			if(!owner || !owner->parentCell) return;
			auto candidates=WeaveScenery::Candidates(owner->parentCell,center,reach,false);
			for(auto& ref:candidates)
				for(auto& section:WeaveScenery::Evaluate(ref.get())) if(section.Near(center,radius))
					if(auto* mesh=section.Mesh(true)) visit(*mesh);
		}

		WeaveTerrain::Grid ground;
		template<class Sweep> void Terrain(RE::Actor* owner,Sweep& sweep,double limit) {
			if(!owner || !owner->parentCell || limit<=0) return;
			auto probe=[&](Point a,Point b) {
				const auto hit=WorldRay::CastFor(owner,Write(a),Write(b));
				if(!hit.queried || !hit.hit) return WeaveTerrain::Sample{};
				return WeaveTerrain::Sample{Read(hit.point),Read(hit.normal),hit.body};
			};
			auto visit=[&](const auto& tri){sweep.Add(tri,limit);};
			const auto cell=owner->parentCell->GetFormID();
			if(auto* world=owner->parentCell->GetWorldSpace()) ground.Native(world->GetFormID(),sweep.bounds,probe,visit);
			ground.Scan(cell,sweep.bounds,probe,visit);
		}

		void AdvanceFragments(double seconds)
		{
			for (auto& frag : fragments) {
				if (frag.remaining<=0) continue;
				auto* owner=RE::TESForm::LookupByID<RE::Actor>(frag.owner);
				if (!owner || !owner->parentCell || owner->parentCell->GetFormID()!=frag.cell) frag.remaining=0;
				frag.previous=frag.center;
				frag.previousAxes=frag.axes;
				frag.oldRadius=frag.piece.Radius();
				const double elapsed=std::min(frag.remaining,seconds);
				// Use equal substeps to avoid a nearly stationary final chord.
				// The world rays follow endpoint chords, skin queries evaluate spin.
				if(frag.remaining<=0) {WeaveVisual::Release(frag.mesh);continue;}
				std::vector<const WeaveSkin::Part*> scenery;
				const double gravity=std::clamp(double(PlanetContext::LocalGravity()),0.,5.)*9.81;
				NearSurfaces(owner,frag.center,frag.center+frag.velocity*elapsed-Point{0,0,.5*gravity*elapsed*elapsed},[&](const auto& part){scenery.push_back(&part);});
				const auto count=std::max(1,int(std::ceil(elapsed/dt)));
				const auto temperature=PlanetContext::TemperatureC();
				const auto density=PlanetContext::AirDensity();
				const double step=elapsed/count;
				for(int k=0;k<count && frag.remaining>0;++k) {
					const double left=elapsed-(k+1)*step;
					const auto next=frag.center+frag.velocity*step-Point{0,0,.5*gravity*step*step};
					frag.velocity.z-=gravity*step;
					const double radius=frag.piece.Radius();
					frag.piece.Exchange(temperature,density,step);
					if(frag.piece.Radius()<.002) {frag.remaining=0;break;}
					const auto to=Write(next);
					const auto initialAxes=frag.axes;
					const auto finalAxes=WeaveSurface::Spin(frag.axes,frag.omega,step);
					const double fall=gravity*step*step;
					WeaveContact::SpinSweep sweep(initialAxes,frag.omega*step,{frag.center,radius},
						{next,frag.piece.Radius()},(elapsed-left-step)/seconds,(elapsed-left)/seconds,fall);
					const double melted=frag.piece.Radius();
					const int chords=WeaveSurface::SpinChords(frag.omega*step,radius,melted,fall);
					auto last=WeaveSurface::Evaluate(initialAxes,{frag.center,radius});
					frag.axes=finalAxes;
					Frame world{};
					world.clearUntil=1;
					for(int n=1;n<=chords;++n) {
						const double t=double(n)/chords;
						const auto at=WeaveSurface::Evaluate(WeaveSurface::Spin(initialAxes,frag.omega,step*t),
							{WeaveSurface::Ballistic(frag.center,next,fall,t),std::lerp(radius,melted,t)});
						if(!ClipWorld(owner,last,at,world,true)) {frag.remaining=0;break;}
						if(world.terminal) {
							world.clearUntil=(n-1+world.clearUntil)/chords;
							break;
						}
						last=at;
					}
					if(frag.remaining<=0) break;
					double limit=world.clearUntil;
					bool hit=world.terminal;
					for(const auto* part:scenery) part->Test(sweep,limit);
					Terrain(owner,sweep,std::min(limit,sweep.first));
					if(sweep.first<=limit) {limit=sweep.first;hit=true;}
					for(auto* actor:Targeting::ActorsNearPoint(owner,to,3.f,owner)) {
						if(!actor || actor->parentCell!=owner->parentCell) continue;
						const auto& body=EvaluateActor(actor);
						for(bool shield:{true,false}) {
							for(const auto& part:shield ? body.shield:body.skin) part.Test(sweep,limit);
							if(sweep.first<=limit) {limit=sweep.first;hit=true;}
						}
					}
					frag.center=WeaveSurface::Ballistic(frag.center,next,fall,limit);
					frag.remaining-=step;
					if (hit) {
						Spark(WeaveRender::channel.Refine(frag.cell,frag.center),Mat::Ice,3,.09f);
						frag.remaining=0;
					}
				}
				if (frag.remaining<=1e-7) { frag.remaining=0; WeaveVisual::Release(frag.mesh); }
				else WeaveVisual::Pose(frag.mesh,Kind::Ice,owner,
					{frag.center,frag.piece.Radius()},frag.axes);
			}
		}

		void CrystalStep(Shot& shot, RE::Actor* caster, const Frame& frame, const Pose& pose,
			double previousRadius, const Samples& samples,double t0,double t1)
		{
			auto& ice=shot.crystal;
			if (ice.grams<=0) return;
			const double radius=ice.Radius();
			if (radius<.002) { WeaveVisual::Release(shot.ice); return; }
			// Growth extends behind the cold lobe, never across the braid.
			const auto f=shot.axes.forward;
			auto axes=shot.axes;
			axes.forward=f*(-1);
			axes.right=axes.right*(-1);
			const auto start=frame.start.cryonic.center-f*(shot.motion.radius*.65);
			const auto end=pose.cryonic.center-f*(shot.motion.radius*.65);
			const auto sweep=WeaveSurface::SweepRegion(axes,{{start,std::max(.002,previousRadius)},{end,radius}});
			Frame world{};
			world.clearUntil=1;
			if (!ClipWorld(caster,sweep.start,sweep.end,world,true)) {
				WeaveVisual::Release(shot.ice);
				(void)ice.Break();
				return;
			}
			const double endTime=std::lerp(t0,t1,frame.clearUntil);
			samples.Block(sweep,t0,endTime,world);
			WeaveContact::Sweep scene(sweep,t0,endTime);
			NearSurfaces(caster,start,end,[&](const auto& part){part.Test(scene,world.clearUntil);});
			Terrain(caster,scene,world.clearUntil);
			const auto contactWorld=scene.First(true);
			if(contactWorld.Hit()) {
				world.clearUntil=std::min(world.clearUntil,contactWorld.enter);
				world.terminal=true;
			}
			double stop=world.clearUntil;
			bool fracture=world.terminal || frame.terminal || ice.water.stress>.75;
			for(auto* body:samples.targets) {
				const auto contact=body->Test(sweep,t0,endTime,stop,false);
				if(contact.Hit()) {stop=contact.enter;fracture=true;}
			}
			if (fracture) Shatter(shot,start+(end-start)*stop);
			else {
				shot.iceMesh=sweep.end;
				WeaveVisual::Pose(shot.ice,Kind::Ice,caster,{end,radius},axes);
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
				if (!ClipWorld(caster,WeaveSurface::Evaluate(shot.axes,a.cryonic),WeaveSurface::Evaluate(shot.axes,b.cryonic),frame) ||
					!ClipWorld(caster,WeaveSurface::Evaluate(shot.axes,a.ember),WeaveSurface::Evaluate(shot.axes,b.ember),frame))
					return valid=false;
				const double begin=double(index)/steps,end=double(index+1)/steps;
				const auto cold=WeaveSurface::SweepRegion(shot.axes,{a.cryonic,b.cryonic});
				const auto hot=WeaveSurface::SweepRegion(shot.axes,{a.ember,b.ember});
				samples.Block(cold,begin,end,frame);
				samples.Block(hot,begin,end,frame);
				for(std::size_t i=0;i<patches.size();++i) {
					patches[i].coldWindow=samples.targets[i]->Test(cold,begin,end,frame.clearUntil,false);
					patches[i].hotWindow=samples.targets[i]->Test(hot,begin,end,frame.clearUntil,false);
				}
				++index;
				const auto pose = shot.motion.At(std::lerp(t0,t1,frame.clearUntil));
				const auto previousRadius=shot.crystal.Radius();
				const bool wet=shot.crystal.grams>0;
				if (wet) {
					shot.crystal.Exchange(PlanetContext::TemperatureC(),PlanetContext::AirDensity(),dt*frame.clearUntil);
					auto& water=samples.patches[samples.count];
					water=shot.crystal.water;
					water.surface={{a.cryonic.center,0},{b.cryonic.center,0}};
				}
				// Test each surviving shard against both lobes. A shard created
				// during this update has no previous trajectory yet.
				std::size_t used=samples.count+(wet ? 1 : 0);
				const auto firstShard=used;
				for(std::size_t j=0;j<fragments.size() && used<maxPatches;++j) {
					auto& frag=fragments[j];
					if(frag.remaining<=0 || frag.cell!=shot.cell || frag.oldRadius<=0) continue;
					const auto delta=frag.center-frag.previous;
					const auto r=frag.piece.Radius();
					auto at=[&](double t){return Sphere{frag.previous+delta*t,std::lerp(frag.oldRadius,r,t)};};
					const auto initial=WeaveSurface::Spin(frag.previousAxes,frag.omega,seconds*begin);
					const auto turn=frag.omega*(seconds*(end-begin));
					auto p=frag.piece.Thermal((1ull<<32)+j);
					auto overlap=[&](Track path){
						return WeaveSurface::SpinOverlap(shot.axes,path,initial,turn,{at(begin),at(end)},frame.clearUntil);
					};
					p.coldWindow=overlap({a.cryonic,b.cryonic});
					p.hotWindow=overlap({a.ember,b.ember});
					if(p.coldWindow.Hit() || p.hotWindow.Hit()) samples.patches[used++]=p;
				}
				auto active=std::span{samples.patches}.first(used);
				if (!Draw(shot,pose,tick%4==0) || !shot.converter.Step(frame,active,&shot.axes,true))
					return valid=false;
				if (wet) {
					shot.crystal.water=active[samples.count];
					CrystalStep(shot,caster,frame,pose,previousRadius,samples,begin,end);
				}
				for(const auto& p:active.subspan(firstShard)) {
					auto& frag=fragments[p.key-(1ull<<32)];
					frag.piece.joules=p.joules;
					if(frag.piece.Radius()<.002) {
						frag.remaining=0;
						WeaveVisual::Release(frag.mesh);
					} else WeaveVisual::Pose(frag.mesh,Kind::Ice,caster,{frag.center,frag.piece.Radius()},frag.axes);
				}
				WeaveVisual::Pose(shot.cold,Kind::Cold,caster,pose.cryonic,shot.axes);
				WeaveVisual::Pose(shot.hot,Kind::Ember,caster,pose.ember,shot.axes);
				const auto light = shot.converter.LightJ();
				const auto strength=shot.lamp.Tick(light,dt,shot.pulses);
				// Prepare a disabled pulse reference while the photon reservoir fills.
				if (shot.light || strength>0 || (shot.pulses && shot.converter.Energy().photons>0)) {
					WeaveVisual::Pose(shot.light,shot.pulses ? Kind::Pulse : Kind::Glow,caster,
						{pose.emitter,strength},shot.axes);
				}
				if (light>0) Spark(pose.emitter,Mat::Plasma,1u+unsigned(light/3),0.045f);
				Apply(shot,caster,patches);
				return true;
			});
			shot.used = samples.count;
			std::copy(patches.begin(),patches.end(),shot.history.begin());
			return valid && !shot.converter.Done();
		}
	}

	bool Fire(RE::Actor* caster, std::string_view recipe, std::string_view shape, float power,
		const std::function<bool()>& commit)
	{
		if (!caster || !caster->parentCell || !WorldRay::Ready() || !(power>0 && std::isfinite(power))) return false;
		auto slot = std::find_if(shots.begin(),shots.end(),[](const auto& s){return !s;});
		if (slot==shots.end()) return false;
		const auto data = nlohmann::json::parse(recipe,nullptr,false);
		if (!data.is_array() || data.size()!=3) return false;
		const auto element = Parse(data[2]);
		if (!element) return false;
		std::optional<Settings> geometry;
		if (!shape.empty()) {
			const auto donor = nlohmann::json::parse(shape,nullptr,false);
			if (!donor.is_array() || donor.size()!=3 || !(geometry=Parse(donor[2]))) return false;
		}
		const auto launch = Compose(*element, geometry ? &*geometry : nullptr);
		const auto& opt = launch.settings;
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
		Motion motion{Read(origin),f*(0.16*opt.speed),{},r,u,
			0.0045*opt.separation,0.003*opt.width,0.06*opt.spin};
		if (opt.inverted) { motion.right=r*(-1); motion.up=u*(-1); }
		const auto pose = motion.At(0);
		Shot shot{++sequence,caster->GetFormID(),caster->parentCell->GetFormID(),motion,
			{f,r*(-1),u},{},Converter{sequence,12.0*launch.cost,!opt.pulses}};
		shot.power = std::min(power,1.f);
		for (const auto& lobe : {pose.cryonic,pose.ember}) {
			const auto center = Write(lobe.center);
			const auto side = WorldRay::CastFor(caster,origin,center);
			if (!side.queried || side.hit) return false;
			const auto hull = WeaveSurface::Evaluate(shot.axes,lobe);
			for (std::size_t i=0; i<hull.vertices.size(); ++i) {
				const auto ray = WorldRay::CastFor(caster,center,Write(hull.vertices[i]));
				if (!ray.queried || ray.hit) return false;
			}
		}
		if (!Draw(shot,pose,true)) return false;
		// Only commit once the muzzle, shot slot and both core submissions
		// succeeded. No scheduled damage on a refused payment.
		if (commit && !commit()) return false;
		shot.pulses=opt.pulses;
		shot.crystal.Charge(Wetness::TakeWater(caster,.15f),20);
		WeaveVisual::Pose(shot.cold,Kind::Cold,caster,pose.cryonic,shot.axes);
		WeaveVisual::Pose(shot.hot,Kind::Ember,caster,pose.ember,shot.axes);
		slot->emplace(std::move(shot));
		return true;
	}

	bool FlameContact(RE::Actor* caster,RE::Actor* actor,const Vec& source,
		const Vec& axis,double radius,double time,bool directed)
	{
		if(!caster || !actor || !(radius>0)) return false;
		WeaveSkin::Plume plume(Read(source),Read(axis),radius,directed);
		for(const auto& part:EvaluateActor(actor).skin) part.Sample(plume,time);
		if(!plume.found) return false;
		const auto hit=Write(plume.hit);
		if(ShieldStop(caster,source,hit,0,0,time)<=1) return false;
		if(source.GetDistance(hit)<.001f) return true;
		const auto ray=WorldRay::CastFor(caster,source,hit);
		return ray.queried && (!ray.hit || ray.point.GetDistance(hit)<=.001f);
	}

	const WeaveSkin::Body& MeleeBody(RE::Actor* actor) { return EvaluateActor(actor); }

	double OrbContact(RE::Actor* actor,const Vec& start,const Vec& end,float radius,bool shield,bool current,double finish)
	{
		if(!actor || !(radius>0)) return 2;
		const auto& body=EvaluateActor(actor,shield);
		WeaveSkin::Ball ball(Read(start),Read(end),radius,finish);
		for(const auto& part:shield ? body.shield : body.skin) part.SweepBall(ball,current);
		return ball.first;
	}

	bool GrowOrb(WeaveGrowth::Leader& leader,RE::Actor* caster,RE::Actor* victim,const Vec& source,
		float range,float seconds,unsigned material,float intensity,float speed)
	{
		auto cancel=[&](){leader={};return false;};
		if(!caster || !victim || victim->IsDead() || caster->parentCell!=victim->parentCell ||
			!(seconds>0 && range>0)) return cancel();
		auto aim=WeaveSpatial::Torso(victim->GetPosition());
		if(!SurfacePoint(victim,source,aim)) return cancel();
		auto& tip=leader.tip;
		if(!tip.target) {
			tip={victim->GetFormID(),{},Read(aim)};
			leader.source=Read(source);
			return false;
		}
		const auto old=leader.source+tip.offset;
		tip.Step(leader.source,Read(source),Read(aim),seconds,range,true,speed);
		const auto root=leader.source;
		leader.source=Read(source);
		if(!tip.target || tip.retract) return cancel();
		const auto end=Read(source)+tip.offset;
		const auto contact=TipContact(victim,Write(old),Write(end),.035f);
		const auto t=contact<0 ? 1.:contact;
		ArcPath::Spec stroke;
		stroke.from=Write(root+(Read(source)-root)*t);
		stroke.to=Write(old+(end-old)*t);
		stroke.material=material;
		stroke.intensity=intensity;
		if(ShieldStop(caster,Write(old),stroke.to,.035f,0,t)<=1 ||
			ShieldStop(caster,stroke.from,stroke.to,0,0,t)<=1) return cancel();
		if(Write(old).GetDistance(stroke.to)>.0001f) {
			const auto ray=WorldRay::CastFor(caster,Write(old),stroke.to);
			if(!ray.queried || (ray.hit && ray.point.GetDistance(stroke.to)>.001f)) return cancel();
		}
		if(!ArcPath::Filament(caster,stroke)) return cancel();
		if(contact<0) return false;
		leader={};
		return true;
	}

	bool SurfacePoint(RE::Actor* actor,const Vec& source,Vec& aim)
	{
		if(!actor) return false;
		const auto& body=EvaluateActor(actor);
		double surface=2,block=2;
		for(const auto& part:body.shield) block=part.Ray(Read(source),Read(aim),block);
		for(const auto& part:body.skin) surface=part.Ray(Read(source),Read(aim),surface);
		if(surface>1) {
			// A crouch or a non-human skeleton can put the torso aim outside
			// every face. Find the closest actual surface and recheck cover.
			WeaveSkin::Plume nearest(Read(source),{},source.GetDistance(aim)+2,false);
			for(const auto& part:body.skin) part.Sample(nearest,1);
			if(!nearest.found) return false;
			aim=Write(nearest.hit);
			for(const auto& part:body.shield) if(part.Ray(Read(source),nearest.hit,2)<=1) return false;
			return true;
		}
		if(block<=surface) return false;
		aim=source+(aim-source)*float(surface);
		return true;
	}

	double TipContact(RE::Actor* actor,const Vec& start,const Vec& end,float size,double begin,double finish)
	{
		if(!actor || !(size>.0001f)) return -1;
		const auto& body=EvaluateActor(actor);
		const WeaveMesh::Basis basis{{0,0,1},{1,0,0},{0,1,0}};
		const auto tip=WeaveSurface::SweepRegion(basis,{{Read(start),size},{Read(end),size}});
		auto block=body.Test(tip,begin,finish,1,true);
		auto hit=body.Test(tip,begin,finish,block.Hit()?block.enter:1,false);
		return hit.Hit() && (!block.Hit() || hit.enter<block.enter) ? hit.enter : -1;
	}

	double ShieldStop(RE::Actor* caster,const Vec& start,const Vec& end,float size,double begin,double finish)
	{
		if(!caster) return 2;
		const WeaveMesh::Basis basis{{0,0,1},{1,0,0},{0,1,0}};
		const auto tip=WeaveSurface::SweepRegion(basis,{{Read(start),size},{Read(end),size}});
		double stop=2;
		const auto mid=(start+end)*.5f;
		const auto reach=start.GetDistance(end)*.5f+2.5f+size*2;
		for(auto* other:Targeting::ActorsNearPoint(caster,mid,reach,caster)) {
			if(!other || other==caster || other->parentCell!=caster->parentCell) continue;
			const auto& body=EvaluateActor(other,true);
			if(body.shield.empty()) continue;
			if(size>0) {
				const auto hit=body.Test(tip,begin,finish,std::min(stop,1.),true);
				if(hit.Hit()) stop=std::min(stop,hit.enter);
			} else {
				for(const auto& part:body.shield) stop=part.Ray(Read(start),Read(end),stop,finish);
			}
			if(stop==0) break;
		}
		return stop;
	}

	// Parse immutable directories during data load. Mesh payloads stay lazy.
	void PrepareCatalogs()
	{
		using ClockType = std::chrono::steady_clock;
		const auto start = ClockType::now();
		const auto actors = Models().entries.size();
		const auto attachments = Attachments().entries.size();
		const auto indexed = ClockType::now();
		const auto& scene = WeaveScenery::Data();
		const auto finish = ClockType::now();
		using Ms = std::chrono::duration<double, std::milli>;
		REX::INFO("[Weave] Catalogs: {} actor parts + {} attachments in {:.2f} ms, {} models ({} combustible) in {:.2f} ms",
			actors, attachments, Ms(indexed-start).count(), scene.models.size(), scene.combustible.size(), Ms(finish-indexed).count());
	}

	void BeginFrame()
	{
		WeaveRender::registry.Advance(false);
		WeaveRender::Drain(false);
		deformed.Begin();
		ground.Reset();
		WeaveScenery::Reset();
		static unsigned frames{};
		const bool trim=!posed.empty() && ++frames>=300;
		priorPoses.clear();
		priorPoses.swap(posed);
		if(trim) {Models().Trim();Attachments().Trim();frames=0;}
	}
	void Update(float seconds)
	{
		if (!(seconds>0 && std::isfinite(seconds))) return;
		for(const auto& shot:shots) if(shot) {WeaveRender::channel.Request(shot->cell);break;}
		for(const auto& f:fragments) if(f.remaining>0) {WeaveRender::channel.Request(f.cell);break;}
		AdvanceFragments(seconds);
		for (auto& s : shots) {
			if (!s) continue;
			auto* owner = RE::TESForm::LookupByID<RE::Actor>(s->owner);
			if (!owner || owner->IsDead() || !owner->parentCell ||
				owner->parentCell->GetFormID()!=s->cell || !Advance(*s,owner,seconds)) {
				s->converter.Expire();
				WeaveVisual::Release(s->cold);
				WeaveVisual::Release(s->hot);
				WeaveVisual::Release(s->ice);
				WeaveVisual::Release(s->light);
				s.reset();
			}
		}
		WeaveVisual::TickLights(seconds);
	}

	void Clear()
	{
		if(!posed.empty() || !priorPoses.empty()) {
			posed.clear();priorPoses.clear();Models().Trim();Attachments().Trim();
		}
		WeaveRender::registry.Advance(true);
		WeaveRender::Drain(true);
		deformed.Begin(true);
		WeaveTerrain::heights.Clear();
		WeaveRender::channel.Reset();
		ground.Reset();
		WeaveScenery::Reset(true);
		WeaveVisual::Clear();
		fragments={};
		for (auto& s : shots) {
			if (s) s->converter.Expire();
			s.reset();
		}
	}
}

namespace ARC::WeaveVisual
{
	// Game-thread only. Keep transforms and material snapshots, never
	// live scene pointers or a second copy of the mesh buffers.
	struct StaticLayer {
		struct Key {
			unsigned ref,id;
			const WeaveScenery::Model* model;
			RE::NiTransform pose;
			std::shared_ptr<const WeaveGrowth::Wear> wear;
			bool operator==(const Key& b) const {
				return ref==b.ref && id==b.id && model==b.model && wear==b.wear && WeaveScenery::Equal(pose,b.pose);
			}
		};
		unsigned cell{};
		WeaveSpatial::Point origin{};
		std::vector<Key> keys;
		std::size_t section{},index{};
		WeaveShadow::Cube depth{};
	};
	void CastMesh(WeaveSpatial::Point origin,WeaveShadow::Cube& cube,std::shared_ptr<StaticLayer>& layer)
	{
		using WeaveSpatial::Point;
		auto* player=RE::PlayerCharacter::GetSingleton();
		if(!player || !player->parentCell) return;
		WeaveContact::Box bounds;
		const Point radius{1.6,1.6,1.6};
		bounds.Add(origin-radius);
		bounds.Add(origin+radius);
		auto cast=[&](const WeaveSkin::Part& part){
			if(cube.Full() || !part.shape) return;
			const auto& idx=part.shape->indices;
			part.Visit(bounds,[&](std::size_t start,std::size_t end){
				for(auto i=start;i<end && !cube.Full();i+=3)
					cube.Triangle(part.points[idx[i]].b-origin,part.points[idx[i+1]].b-origin,
						part.points[idx[i+2]].b-origin);
			});
		};
		const auto cell=player->parentCell->GetFormID();
		for(const auto& shot:AstralFire::shots) if(shot && shot->cell==cell && shot->ice>0) {
			const auto& v=shot->iceMesh.vertices;
			for(const auto& [a,b,c]:WeaveSurface::faces)
				cube.Triangle(v[a]-origin,v[b]-origin,v[c]-origin);
		}
		for(const auto& frag:AstralFire::fragments) {
			if(frag.remaining<=0 || frag.cell!=player->parentCell->GetFormID()) continue;
			const auto offset=frag.center-origin;
			if(offset.Dot(offset)>4.) continue;
			const auto shape=WeaveSurface::Evaluate(frag.axes,{offset,frag.piece.Radius()});
			for(const auto& [a,b,c]:WeaveSurface::faces)
				cube.Triangle(shape.vertices[a],shape.vertices[b],shape.vertices[c]);
		}
		// Probe one native quad per light even without active crystals. Keep
		// shadow misses separate from collision so a lighting query cannot
		// exhaust or negatively cache a later physics query.
		if(auto* world=player->parentCell->GetWorldSpace()) {
			static WeaveTerrain::Grid lighting;
			lighting.Reset();
			WeaveContact::Box patch;
			patch.Add(origin);
			lighting.Native(world->GetFormID(),patch,[&](Point a,Point b) {
				const auto hit=WorldRay::CastFor(player,WeaveScenery::Write(a),WeaveScenery::Write(b));
				if(!hit.queried || !hit.hit) return WeaveTerrain::Sample{};
				return WeaveTerrain::Sample{WeaveScenery::Read(hit.point),WeaveScenery::Read(hit.normal),hit.body};
			},[&](const auto& face) {
				cube.Triangle(face[0].b-origin,face[1].b-origin,face[2].b-origin);
			},12);
			for(const auto& [key,faces]:AstralFire::ground.native) if(key.cell==world->GetFormID() && !faces.empty() && AstralFire::ground.Current(key))
				for(const auto& face:faces) cube.Triangle(face[0].b-origin,face[1].b-origin,face[2].b-origin);
		}
		// Accumulate stationary geometry across refreshes. Rebuild on any
		// change in membership, pose, erosion, cell or light position.
		auto candidates=WeaveScenery::Candidates(player->parentCell,origin,17.6,false);
		const auto position=WeaveScenery::Write(origin);
		std::sort(candidates.begin(),candidates.end(),[&](const auto& a,const auto& b){
			const auto da=a->GetPosition().GetDistance(position),db=b->GetPosition().GetDistance(position);
			return da==db ? a->GetFormID()<b->GetFormID():da<db;
		});
		std::vector<StaticLayer::Key> keys;
		std::vector<const WeaveScenery::Section*> stationary,moving;
		for(auto& ref:candidates) {
			for(const auto& s:WeaveScenery::Evaluate(ref.get())) if(s.Near(origin,1.6)) {
				if(!WeaveScenery::Equal(s.old,s.xf)) {moving.push_back(&s);continue;}
				keys.push_back({ref->GetFormID(),s.id,s.model,s.xf,s.wear});
				stationary.push_back(&s);
			}
		}
		if(!layer) layer=std::make_shared<StaticLayer>();
		auto& cache=*layer;
		const auto moved=origin-cache.origin;
		if(cache.cell!=cell || moved.Dot(moved)>1e-10 || cache.keys!=keys) {
			cache={};
			cache.cell=cell;cache.origin=origin;cache.keys=std::move(keys);
		}
		auto& depth=cache.depth;
		depth.triangles=depth.samples=0;
		unsigned available=moving.empty()?12u:9u;
		auto quota=[&](){return depth.triangles>=6144 || depth.samples+WeaveShadow::Cube::rays>24576 ||
			cube.triangles+depth.triangles>=12288 || cube.samples+depth.samples+WeaveShadow::Cube::rays>49152;};
		while(cache.section<stationary.size() && available && !quota()) {
			--available;
			if(auto* mesh=stationary[cache.section]->Mesh(true)) {
				const auto& idx=mesh->shape->indices;
				mesh->Visit(bounds,[&](std::size_t start,std::size_t end){
					for(auto i=start;i<end && !quota();i+=3) {
						depth.Triangle(mesh->points[idx[i]].b-origin,mesh->points[idx[i+1]].b-origin,
							mesh->points[idx[i+2]].b-origin);
						cache.index=i+3;
					}
				},cache.index);
			}
			if(quota()) break;
			++cache.section;cache.index=0;
		}
		cube.Merge(depth);
		cube.triangles+=depth.triangles;cube.samples+=depth.samples;
		// Add at most one previously unqueried nearby caster per light.
		// Reuse all poses already needed for collision, including shields.
		if(!cube.Full()) {
			RE::Actor* nearest=nullptr;
			float distance=3.5f;
			const auto at=WeaveScenery::Write(origin);
			for(auto* actor:Targeting::ActorsNearPoint(player,at,distance,player)) {
				if(!actor || actor->parentCell!=player->parentCell) continue;
				const auto existing=AstralFire::posed.find(actor->GetFormID());
				if(existing!=AstralFire::posed.end() && existing->second.complete) continue;
				const auto d=actor->GetPosition().GetDistance(at);
				if(d<distance) {nearest=actor;distance=d;}
			}
			if(nearest) (void)AstralFire::EvaluateActor(nearest);
		}
		// Draw all shields before any dense body. Do not let hash iteration
		// decide which nearby meshes get the remaining triangle budget.
		std::vector<std::pair<double,const WeaveSkin::Part*>> skin;
		for(const auto& [id,body]:AstralFire::posed) if(body.cell==cell) {
			for(const auto& part:body.shield) cast(part);
			for(const auto& part:body.skin) if(part.bounds.Overlaps(bounds)) {
				const auto delta=(part.bounds.lo+part.bounds.hi)*.5-origin;
				skin.emplace_back(delta.Dot(delta),&part);
			}
		}
		std::sort(skin.begin(),skin.end(),[](auto a,auto b){return a.first<b.first;});
		for(const auto& entry:skin) {
			if(cube.Full()) break;
			cast(*entry.second);
		}
		if(cube.Full()) return;
		if(!moving.empty()) available+=3;
		for(auto* section:moving) {
			if(!available || cube.Full()) break;
			--available;
			if(auto* part=section->Mesh(true)) cast(*part);
		}
	}
}
#include "MeleeMesh.inl"
