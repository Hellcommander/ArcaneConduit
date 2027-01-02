#include "SurfaceFlow.h"
#include "Havok.h"
#include "RE/B/BGSMovableStatic.h"
#include "Util/Ini.h"
#include "VmBridge.h"
#include "WeaveScenery.h"
#include <fstream>
#include <unordered_map>
#include "AstralRuntime.h"
#include "WeaveGrowth.h"
#include "WeaveSpread.h"
#include "WeaveVisual.h"
#include "SteamCone.h"
#include "VisualFx.h"
#include "PlanetContext.h"
#include "RE/T/TESObjectCELL.h"

#include "Config.h"
#include "MaterialFx.h"
#include "Targeting.h"
#include "WaveField.h"
#include "WorldRay.h"
#include "Wetness.h"

#include "EmitQueue.h"
#include "MaterialCatalog.h"
#include "MorphDrive.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace ARC::SurfaceFlow
{
	namespace
	{
		struct Film
		{
			unsigned cell{},igniter{},generation{},serial{};
			WeaveGrowth::Fuel fuel{};
			double heatTime{};
			RE::TESFormID caster{ 0 };
			RE::NiPoint3  pos;
			RE::NiPoint3  vel;
			RE::NiPoint3  spawn;
			std::uint32_t material{ 0 };
			float         mass{ 1.0f };
			float         life{ 0.0f };
			float         pulse{ 0.0f };
			float         floorZ{ 0.0f };
		};

		std::vector<Film> g_films;
		unsigned nextFilm{};

		// Derived from the model material paths of base-game forms. A Havok hit
		// must belong to that reference. Never infer fuel from nearby clutter.
		struct Profile {double ignition, flame, mass;};
		constexpr Profile fuels[]={{9999,0,0},{230,850,.32},{310,1000,1.2},{260,900,.55},{350,810,.72},{190,790,.24},{280,960,.65},{420,1030,.52},{370,980,.66}};
		struct Prop {
			unsigned base{},cell{},owner{},serial{},generation{},kind{};
			WeaveSpatial::Point local{};
			WeaveGrowth::Fuel fuel{};
			double mass{},elapsed{},consumed{};
			unsigned face{~0u};
			double exposure{},heat{};
			WeaveSpatial::Point normal{};
			WeaveGrowth::Scorch surface{};
		};
		struct Region {
			unsigned base{},cell{};
			WeaveGrowth::Sites sites;
			std::array<Prop,8> patches{};
			std::shared_ptr<const WeaveGrowth::Wear> wear{};
			void Erode(unsigned slot,double scale) {
				const auto& p=patches[slot];
				const auto initial=fuels[p.kind].mass;
				const auto length=WeaveGrowth::Length(p.normal);
				if(!(scale>0 && length>1e-9)) return;
				const auto depth=WeaveGrowth::Wear::Depth(p.kind,p.mass,initial,p.surface.loss)/scale;
				if(!(depth>0) || (wear && depth<=wear->sites[slot].depth)) return;
				auto next=std::make_shared<WeaveGrowth::Wear>();
				if(wear) *next=*wear;
				const auto r=WeaveGrowth::Damage::From(p.kind,p.mass,initial,p.surface).radius;
				next->sites[slot]={sites.centers[slot],p.normal*(1/length),depth,r/scale};
				wear=std::move(next);
			}
		};
		std::unordered_map<std::uint64_t,Region> props;
		unsigned patchCount{};
		std::unordered_set<unsigned> destroyed;
		void NativeDamage(RE::TESObjectREFR* ref,const Prop& p) {
			// Use the reference's own destruction stages. Never mutate a
			// shared base form, collision shape or renderer allocation.
			static const bool enabled=SFCF::Ini::FromPluginModule("ArcaneConduit.ini")
				.GetBool("Weave","bNativeBurnDamage",false);
			if(!enabled || destroyed.contains(ref->GetFormID())) return;
			auto base=ref->GetBaseObject();
			if(!base || base->GetFormType()!=RE::FormType::kMSTT || base->GetFormID()!=p.base ||
				!static_cast<RE::BGSMovableStatic*>(base.get())->BGSDestructibleObjectForm::data) return;
			const char* name=base->GetFormEditorID();
			const auto hp=name ? WeaveGrowth::Destruction::Health(p.base,name):0u;
			if(!hp || Havok::BodyId(ref)==Havok::kInvalidBodyId) return;
			if(VmBridge::DamageConstruct(ref,float(hp))) {
				destroyed.insert(ref->GetFormID());
				REX::INFO("[Weave] dispatched native thermal damage ref {:#x} base {:#x} hp {}",
					ref->GetFormID(),p.base,hp);
			}
		}
		void HeatProps(RE::Actor* source,const RE::NiPoint3& origin,const RE::NiPoint3& axis,
			double radius,double duration,double flame,bool directed,unsigned generation,std::uint64_t emitter)
		{
			const auto& index=WeaveScenery::Data().combustible;
			if(index.empty() || !(PlanetContext::AirDensity()>.01)) return;
			auto* cell=source->parentCell;
			auto refs=WeaveScenery::Candidates(cell,WeaveScenery::Read(origin),radius+8.,true);
			std::sort(refs.begin(),refs.end(),[&](const auto& a,const auto& b){
				return origin.GetDistance(a->GetPosition())<origin.GetDistance(b->GetPosition());
			});
			int budget=12;
			for(auto& ref:refs) {
				if(!ref->GetBaseObject() || ref->parentCell!=cell || !ref->GetFormID()) continue;
				const auto base=ref->GetBaseObject()->GetFormID();
				if(budget<=0) break;
				const auto body=Havok::BodyId(ref.get())&0xffffffu;
				if(body==0xffffffu) continue;
				const auto start=WeaveScenery::Read(origin);
				const auto& sections=WeaveScenery::Evaluate(ref.get());
				for(const auto& section:sections) {
					const auto kind=section.kind;
					if(!kind || budget<=0 || !(flame>fuels[kind].ignition)) continue;
					const auto key=(std::uint64_t(ref->GetFormID())<<32)|section.id;
					if(key==emitter) continue;
					const auto existing=props.find(key);
					if(existing==props.end() && patchCount>=256) continue;
					WeaveSkin::Plume plume(start,WeaveScenery::Read(axis),radius,directed);
					if(!section.Near(start,radius)) continue;
					auto* mesh=section.Mesh();
					if(!mesh) continue;
					mesh->Sample(plume,1);
					if(!plume.found) continue;
					auto local=section.Local(plume.hit);
					const auto* prior=existing==props.end() ? nullptr : &existing->second;
					const bool same=prior && prior->base==base && prior->cell==cell->GetFormID();
					unsigned slot=same ? prior->sites.Locate(local,section.xf.scale):0;
					if(same && slot<prior->sites.count &&
						(prior->patches[slot].mass<=0 || prior->patches[slot].fuel.burning)) continue;
					if(slot>=8 || ((!same || slot==prior->sites.count) && patchCount>=256)) continue;
					auto dir=WeaveScenery::Write(plume.hit)-origin;
					if(dir.Unitize()<=.001f) continue;
					// A nearer inert triangle on this same body must block heat.
					bool hidden=false;
					for(const auto& other:sections) if(other.id!=section.id && other.Near(start,radius)) {
						auto* blocker=other.Mesh();
						if(!blocker || blocker->Ray(start,plume.hit,2)<=1) {hidden=true;break;}
					}
					if(hidden) continue;
					--budget;
					const auto point=WeaveScenery::Write(plume.hit);
					const auto hit=WorldRay::CastFor(source,origin,point+dir*.10f);
					if(!hit.queried || !hit.hit || hit.point.GetDistance(point)>.10f ||
						(hit.body!=body && !Havok::OwnsBody(ref.get(),hit.body)) ||
						AstralFire::ShieldStop(source,origin,point,0)<=1) continue;
					auto& region=props[key];
					if(!same) {
						patchCount-=region.sites.count;
						region={base,cell->GetFormID()};
					}
					auto& p=region.patches[slot];
					if(slot==region.sites.count) {
						region.sites.centers[region.sites.count++]=local;
						++patchCount;
						p={base,cell->GetFormID(),0,++nextFilm,0,kind,{},{},fuels[kind].mass};
						p.face=plume.face;
						const auto& idx=mesh->shape->indices;
						const auto k=3*std::size_t(p.face);
						const auto a=mesh->points[idx[k]].b;
						auto n=WeaveMesh::Cross(mesh->points[idx[k+1]].b-a,mesh->points[idx[k+2]].b-a);
						if(n.Dot(plume.hit-start)>0) n=n*(-1);
						if(n.Dot(n)>1e-16) p.normal=section.Local(plume.hit+n*(1/WeaveGrowth::Length(n)))-local;
						p.local=section.Local(WeaveScenery::Read(point-dir*.025f));
					}
					const auto damage=WeaveGrowth::Damage::From(kind,p.mass,fuels[kind].mass,p.surface);
					p.fuel.Heat(duration*damage.Transfer(kind),flame,p.surface.Ignition(kind,fuels[kind].ignition),PlanetContext::AirDensity());
					if(p.fuel.burning) {p.owner=source->GetFormID();p.generation=generation;p.elapsed=p.exposure=p.heat=0;}
				}
			}
		}

		[[nodiscard]] bool WantsFilm(std::uint32_t a_mat)
		{
			const auto& d = FLP::Catalog::Get(a_mat);
			if (d.solid || d.granular) {
				return false;
			}
			return d.emitLiquid || FLP::Catalog::IsLiquid(a_mat) || d.gas || d.phaseFluid ||
			       d.viscosity >= 0.22f;
		}

		[[nodiscard]] float LifeOf(std::uint32_t a_mat, float a_mass)
		{
			const auto& d = FLP::Catalog::Get(a_mat);
			float       life = FLP::Catalog::ResidueSeconds(a_mat);
			if (life < 0.35f) {
				life = 1.4f + d.viscosity * 3.2f;
			}
			if (d.gas || d.phaseFluid) {
				life *= 0.45f;
			}
			return std::clamp(life * std::clamp(a_mass, 0.35f, 2.5f), 0.45f, 8.0f);
		}

		void MergeInto(Film& a_dst, Film& a_src)
		{
			const float m1 = a_dst.mass;
			const float m2 = a_src.mass;
			const float sum = std::max(m1 + m2, 0.01f);
			a_dst.vel = (a_dst.vel * m1 + a_src.vel * m2) / sum;
			if(a_src.fuel.burning && !a_dst.fuel.burning) {
				a_dst.igniter=a_src.igniter;
				a_dst.generation=a_src.generation;
			}
			a_dst.fuel.Mix(a_src.fuel,m1,m2,FLP::Catalog::Get(a_dst.material).igniteC);
			a_dst.mass = sum;
			a_dst.life = std::max(a_dst.life, a_src.life);
			a_src.life = 0.0f;
		}

		void PulseFilm(Film& a_film, RE::Actor* a_caster)
		{
			const auto& d = FLP::Catalog::Get(a_film.material);
			const auto  n = static_cast<std::uint32_t>(std::clamp(6.0f * a_film.mass, 4.0f, 28.0f));
			(void)FLP::Emit::SplashAt(
				a_film.pos.x, a_film.pos.y, a_film.pos.z, a_film.material, n, std::max(0.25f, d.speed * 0.35f));

			const float radius = 0.6f + d.viscosity * 0.57f;  // metres (was game units 42 + 40v)
			MaterialFx::HitWorld(a_film.pos, a_film.material, radius, 12.0f * a_film.mass);

			auto* anchor = a_caster ? static_cast<RE::TESObjectREFR*>(a_caster)
				: static_cast<RE::TESObjectREFR*>(RE::PlayerCharacter::GetSingleton());
			if (!anchor) {
				return;
			}

			const float wrapR = 1.0f + d.surfaceTension * 1.3f;  // metres (was 70 + 90t units)
			for (auto* victim : Targeting::ActorsNearPoint(anchor, a_film.pos, wrapR, a_caster)) {
				if (!victim) {
					continue;
				}
				const float dist = victim->GetPosition().GetDistance(a_film.pos);
				const float share = 1.0f - std::clamp(dist / std::max(wrapR, 1.0f), 0.0f, 1.0f);
				if (share <= 0.0f) {
					continue;
				}
				MaterialFx::Soak(
					victim, a_film.material, 10.0f * a_film.mass * share, MaterialFx::WantsDetach(a_film.material));
				Wetness::Splash(victim, a_film.material, 0.22f * a_film.mass * share);
				if (d.surfaceTension >= 0.18f || d.viscosity >= 0.40f) {
					auto dir = victim->GetPosition() - a_film.pos;
					if (dir.Unitize() > 0.0f) {
						(void)FLP::Emit::EmitAt(
							a_film.pos.x,
							a_film.pos.y,
							a_film.pos.z,
							dir.x,
							dir.y,
							dir.z,
							a_film.material,
							8,
							d.speed * 0.55f);
					}
				}
			}
		}
	}

	void Seed(RE::Actor* a_caster, const RE::NiPoint3& a_pos, std::uint32_t a_mat, float a_mass)
	{
		if (!WantsFilm(a_mat)) {
			return;
		}
		auto* anchor=a_caster ? a_caster:static_cast<RE::Actor*>(RE::PlayerCharacter::GetSingleton());
		const unsigned cell=anchor && anchor->parentCell ? anchor->parentCell->GetFormID():0;
		const float mass = std::clamp(a_mass, 0.25f, 4.0f);
		for (auto& film : g_films) {
			if (film.cell==cell && film.material == a_mat && film.pos.GetDistance(a_pos) < 0.8f) {
				film.fuel.Mix({},film.mass,std::min(mass,4.f-film.mass),FLP::Catalog::Get(a_mat).igniteC);
				film.mass = std::min(4.0f, film.mass + mass);
				film.life = std::max(film.life, LifeOf(a_mat, film.mass));
				WaveField::Ingest(a_pos.x, a_pos.y, a_mat, mass);
				return;
			}
		}
		if (g_films.size() >= 16) {
			g_films.erase(g_films.begin());
		}
		Film f;
		f.cell=cell;
		f.serial=++nextFilm;
		f.caster = a_caster ? a_caster->GetFormID() : 0;
		f.pos = a_pos;
		f.spawn = a_pos;
		f.material = a_mat;
		f.mass = mass;
		f.life = LifeOf(a_mat, mass);
		const auto& d = FLP::Catalog::Get(a_mat);
		const float drip = (1.05f - std::clamp(d.viscosity, 0.0f, 1.0f)) * 1.3f * std::clamp(d.gravMul, 0.2f, 2.4f);
		f.vel = { 0.0f, 0.0f, -drip };
		// Metres (2026-12-07; was a_pos.z - (36 + 150(1-v)) game units, so films fell ~100 m
		// through every floor). The real floor below the seed when the world ray finds one.
		f.floorZ = a_pos.z - (0.5f + (1.0f - d.viscosity) * 2.1f);
		{
			const RE::NiPoint3 top{ a_pos.x, a_pos.y, a_pos.z + 0.3f };
			const RE::NiPoint3 bottom{ a_pos.x, a_pos.y, a_pos.z - 4.0f };
			if (const auto floor = WorldRay::Cast(top, bottom); floor.hit) {
				f.floorZ = floor.point.z + 0.02f;
			}
		}
		g_films.push_back(f);
		WaveField::Ingest(a_pos.x, a_pos.y, a_mat, mass);
		if (Config::Get().Verbose()) {
			REX::DEBUG("[SurfaceFlow] seed mat {} mass {:.2f} life {:.1f}", a_mat, mass, f.life);
		}
	}

	void Stir(const RE::NiPoint3& a_pos, float a_radius, const RE::NiPoint3& a_vel, float a_energy)
	{
		if (a_radius <= 0.0f || g_films.empty()) {
			return;
		}
		for (auto& film : g_films) {
			const float dist = film.pos.GetDistance(a_pos);
			if (dist > a_radius) {
				continue;
			}
			const float falloff = 1.0f - std::clamp(dist / a_radius, 0.0f, 1.0f);
			film.vel = film.vel + (a_vel * falloff);
			film.life = std::min(film.life + 0.15f, 8.0f);
			film.mass = std::min(film.mass + a_energy * 0.0004f * falloff, 4.0f);
		}
	}

	bool AbsorbAt(const RE::NiPoint3& a_pos, float a_radius, std::uint32_t& a_mat, float& a_mass)
	{
		float best = a_radius;
		std::size_t idx = g_films.size();
		for (std::size_t i = 0; i < g_films.size(); ++i) {
			const float d = g_films[i].pos.GetDistance(a_pos);
			if (d < best) {
				best = d;
				idx = i;
			}
		}
		if (idx >= g_films.size()) {
			return false;
		}
		a_mat = g_films[idx].material;
		a_mass = g_films[idx].mass;
		g_films.erase(g_films.begin() + static_cast<std::ptrdiff_t>(idx));
		return true;
	}

	// Conduct across verified material seams within one reference. Radiation
	// to other objects still requires the normal world and shield queries.
	static void Conduct(std::uint64_t key,unsigned seed,RE::Actor* owner,double seconds,double flame) {
		auto it=props.find(key);
		if(it==props.end()) return;
		auto& region=it->second;
		auto* ref=RE::TESForm::LookupByID<RE::TESObjectREFR>(unsigned(key>>32));
		if(!ref || ref->parentCell!=owner->parentCell || !ref->GetBaseObject() ||
			ref->GetBaseObject()->GetFormID()!=region.base || seed>=region.sites.count) return;
		auto& src=region.patches[seed];
		const auto& sections=WeaveScenery::Evaluate(ref);
		for(const auto& section:sections) {
			if(section.id!=unsigned(key) || section.kind!=src.kind) continue;
			auto* mesh=section.ThermalMesh();
			if(!mesh) return;
			const auto start=WeaveScenery::Read(section.World(region.sites.centers[seed]));
			auto heat=[&](const WeaveScenery::Section& target,unsigned face,auto point,auto normal) {
				const auto kind=target.kind;
				if(!kind || flame<=fuels[kind].ignition) return false;
				const auto dest=(key&0xffffffff00000000ull)|target.id;
				if(!props.contains(dest) && patchCount>=256) return false;
				auto& group=props[dest];
				if(group.base!=src.base || group.cell!=src.cell) {
					patchCount-=group.sites.count;
					group={src.base,src.cell};
				}
				const auto local=target.Local(point);
				const auto slot=group.sites.Locate(local,target.xf.scale);
				if(slot>=8 || (key==dest && slot==seed)) return false;
				auto& dst=group.patches[slot];
				const auto profile=fuels[kind];
				if(slot==group.sites.count) {
					if(patchCount>=256) return false;
					group.sites.centers[group.sites.count++]=local;
					++patchCount;
					dst={src.base,src.cell,0,++nextFilm,0,kind,{},{},profile.mass};
					dst.face=face;
					if(normal.Dot(point-start)>0) normal=normal*(-1);
					dst.normal=target.Local(point+normal*(1/WeaveGrowth::Length(normal)))-local;
					dst.local=target.Local(point+normal*(.025/WeaveGrowth::Length(normal)));
				} else if(dst.face!=face || dst.mass<=0 || dst.fuel.burning) return false;
				const auto damage=WeaveGrowth::Damage::From(kind,dst.mass,profile.mass,dst.surface);
				dst.fuel.Heat(seconds*.45*damage.Transfer(kind),flame,dst.surface.Ignition(kind,profile.ignition),PlanetContext::AirDensity());
				if(dst.fuel.burning) {
					dst.owner=src.owner;
					dst.generation=std::min(2u,src.generation+1);
					dst.elapsed=dst.exposure=dst.heat=0;
				}
				return true;
			};
			unsigned budget=2048,seams=8;
			WeaveSpread::Conduct(*mesh,src.face,start,.42,sections.size()>1,[&](unsigned face,auto point,auto normal) {
				return heat(section,face,point,normal);
			},[&](WeaveSpread::Seam seam) {
				if(!budget || !seams) return false;
				--seams;
				const WeaveScenery::Section* other=nullptr;
				for(const auto& part:sections) {
					if(part.id==section.id || !part.Near(seam.a,.002)) continue;
					auto* adjacent=part.ThermalMesh();
					if(!adjacent) return false;
					const auto before=seam.matches;
					seam.Match(*adjacent,budget);
					if(seam.matches>1 || !budget) return false;
					if(seam.matches!=before) other=&part;
				}
				return other && heat(*other,seam.face,seam.point,seam.normal);
			});
			return;
		}
	}

	static void Radiate(RE::Actor* source,const RE::NiPoint3& origin,const RE::NiPoint3& axis,
		double radius,double duration,double flameC,bool directed,unsigned generation,std::uint64_t emitter)
	{
		if(!source || !source->parentCell || !(radius>0 && duration>0) || generation>2) return;
		HeatProps(source,origin,axis,radius,duration,flameC,directed,generation,emitter);
		for(auto& f:g_films) {
			if(f.life<=0 || f.fuel.burning || f.cell!=source->parentCell->GetFormID()) continue;
			const auto& d=FLP::Catalog::Get(f.material);
			if(d.flameC==0 || !(d.igniteC<FLP::Catalog::kNoTemp && flameC>d.igniteC)) continue;
			const auto delta=f.pos-origin;
			const auto distance=origin.GetDistance(f.pos);
			if(distance>radius || (directed && delta.x*axis.x+delta.y*axis.y+delta.z*axis.z<.65*distance)) continue;
			if(distance>.001f) {
				const auto ray=WorldRay::CastFor(source,origin,f.pos);
				if(!ray.queried || (ray.hit && ray.point.GetDistance(f.pos)>.001f) ||
					AstralFire::ShieldStop(source,origin,f.pos,0)<=1) continue;
			}
			f.fuel.Heat(duration,flameC,d.igniteC,PlanetContext::AirDensity());
			if(f.fuel.burning) {f.heatTime=0;f.igniter=source->GetFormID();f.generation=generation;}
		}
	}

	void Heat(RE::Actor* source,const RE::NiPoint3& origin,const RE::NiPoint3& axis,
		double radius,double duration,double flameC,bool directed,unsigned generation)
	{
		Radiate(source,origin,axis,radius,duration,flameC,directed,generation,0);
	}

	// Reproject char from the original local surface, even after burnout.
	// Avoid reloading triangle data for cold patches.
	std::shared_ptr<const WeaveGrowth::Wear> WearFor(std::uint64_t key,unsigned base,unsigned cell) {
		if(props.empty()) return {};
		const auto it=props.find(key);
		if(it==props.end() || it->second.base!=base || it->second.cell!=cell) return {};
		return it->second.wear;
	}

	static void RefreshScars() {
		WeaveVisual::Scars out;
		auto* player=RE::PlayerCharacter::GetSingleton();
		if(!player || !player->parentCell) {WeaveVisual::Publish(out);return;}
		const auto cell=player->parentCell->GetFormID();
		const auto eye=player->GetPosition();
		std::array<float,24> distance{};
		for(const auto& [key,region]:props) {
			if(region.cell!=cell) continue;
			bool damaged=false;
			for(unsigned i=0;i<region.sites.count;++i) {
				const auto& p=region.patches[i];
				if(p.surface.loss>0 || p.mass<fuels[p.kind].mass) {damaged=true;break;}
			}
			if(!damaged) continue;
			auto* ref=RE::TESForm::LookupByID<RE::TESObjectREFR>(unsigned(key>>32));
			if(!ref || ref->IsDeleted() || ref->parentCell!=player->parentCell ||
				!ref->GetBaseObject() || ref->GetBaseObject()->GetFormID()!=region.base) continue;
			const auto& parts=WeaveScenery::Evaluate(ref);
			for(const auto& part:parts) if(part.id==unsigned(key)) {
				for(unsigned i=0;i<region.sites.count;++i) {
					const auto& p=region.patches[i];
					if(part.kind!=p.kind || p.normal.Dot(p.normal)<=0) continue;
					const auto damage=WeaveGrowth::Damage::From(p.kind,p.mass,fuels[p.kind].mass,p.surface);
					if(damage.amount<.02) continue;
					const auto center=part.World(region.sites.centers[i]);
					const auto d=eye.GetDistance(center);
					if(!(d<18)) continue;
					auto n=WeaveScenery::Read(part.World(region.sites.centers[i]+p.normal)-center);
					if(!(n.Dot(n)>1e-9)) continue;
					unsigned slot=out.count;
					if(slot==out.marks.size()) {
						slot=unsigned(std::max_element(distance.begin(),distance.end())-distance.begin());
						if(distance[slot]<=d) continue;
					} else ++out.count;
					distance[slot]=d;
					out.marks[slot]={WeaveScenery::Read(center),n*(1/WeaveGrowth::Length(n)),
						float(damage.radius),float(damage.amount),
						region.wear ? float(region.wear->sites[i].depth*part.xf.scale):0.f};
				}
			}
		}
		WeaveVisual::Publish(out);
	}

	void Update(float a_seconds)
	{
		if ((g_films.empty() && props.empty()) || a_seconds <= 0.0f) {
			return;
		}

		static float refresh{};
		refresh-=a_seconds;
		if(!props.empty() && refresh<=0) {RefreshScars();refresh=.08f;}
		for (std::size_t i = 0; i < g_films.size();) {
			if (i + 1 < g_films.size()) {
				for (std::size_t j = i + 1; j < g_films.size(); ++j) {
					if (g_films[i].life>0 && g_films[j].life>0 && g_films[i].cell==g_films[j].cell &&
					    g_films[j].material == g_films[i].material &&
					    g_films[i].pos.GetDistance(g_films[j].pos) < 0.7f) {
						MergeInto(g_films[i], g_films[j]);
					}
				}
			}
			++i;
		}
		std::erase_if(g_films, [](const Film& a_f) { return a_f.life <= 0.0f; });

		// Exchange only at direct contact. Consume the water immediately so
		// several overlapping fuel patches cannot each spend the same drop.
		constexpr auto water=static_cast<unsigned>(FLP::Emit::Material::Water);
		for(auto& fuel:g_films) {
			if(!fuel.cell || fuel.material==water || fuel.fuel.temperature<=20 || fuel.life<=a_seconds) continue;
			for(auto& drop:g_films) {
				if(drop.cell!=fuel.cell || drop.material!=water || drop.mass<=0 || drop.life<=a_seconds) continue;
				const auto d=drop.pos.GetDistance(fuel.pos);
				if(d>.22f) continue;
				if(d>.001f) {
					const auto ray=WorldRay::Cast(drop.pos,fuel.pos);
					if(!ray.queried || ray.hit) continue;
				}
				const auto spent=fuel.fuel.Quench(fuel.mass,drop.mass,a_seconds,FLP::Catalog::Get(fuel.material).igniteC);
				drop.mass-=float(spent);
				if(drop.mass<=0) drop.life=0;
				if(!fuel.fuel.burning) fuel.heatTime=0;
				break;
			}
		}

		// Defer radiation until every film has consumed its own frame of fuel.
		struct Pulse {unsigned owner,cell,generation; RE::NiPoint3 at; double duration,flame; std::uint64_t key{}; unsigned seed{};};
		std::vector<Pulse> pulses;
		const auto air=props.empty() ? 0. : PlanetContext::AirDensity();
		// Keep exhausted entries until Clear. Repeated casts cannot create fuel.
		for(auto& [key,region]:props) for(unsigned slot=0;slot<region.sites.count;++slot) {
			auto& p=region.patches[slot];
			const auto id=unsigned(key>>32);
			if(p.mass<=0 || (!p.fuel.burning && p.fuel.temperature<20.01)) continue;
			const auto profile=fuels[p.kind];
			auto* ref=RE::TESForm::LookupByID<RE::TESObjectREFR>(id);
			auto* owner=RE::TESForm::LookupByID<RE::Actor>(p.owner);
			if(!ref || !ref->GetBaseObject() || ref->GetBaseObject()->GetFormID()!=p.base ||
				!ref->parentCell || ref->parentCell->GetFormID()!=p.cell ||
				(p.fuel.burning && (!owner || owner->IsDead() || owner->parentCell!=ref->parentCell ||
					Havok::BodyId(ref)==Havok::kInvalidBodyId))) {p.fuel={};continue;}
			const auto& parts=WeaveScenery::Evaluate(ref);
			const auto section=std::find_if(parts.begin(),parts.end(),[&](const auto& s){
				return s.id==unsigned(key) && s.kind==p.kind;
			});
			if(section==parts.end()) {p.fuel={};continue;}
			const auto at=section->World(p.local);
			for(auto& drop:g_films) {
				if(drop.cell!=p.cell || drop.material!=water || drop.life<=a_seconds ||
					drop.mass<=0 || drop.pos.GetDistance(at)>.22f) continue;
				if(drop.pos.GetDistance(at)>.001f) {
					const auto ray=WorldRay::Cast(drop.pos,at);
					if(!ray.queried || ray.hit) continue;
				}
				drop.mass-=float(p.fuel.Quench(p.mass,drop.mass,a_seconds,p.surface.Ignition(p.kind,profile.ignition)));
				if(drop.mass<=0) drop.life=0;
				break;
			}
			p.surface.Age(p.kind,p.fuel.temperature,profile.ignition,a_seconds);
			const auto burn=WeaveGrowth::Combustion::Step(p.fuel,p.mass,profile.mass,a_seconds,air,profile.flame);
			region.Erode(slot,section->xf.scale);
			if(!(burn.paid>0)) continue;
			const auto before=p.consumed;
			p.consumed+=burn.paid;
			if(WeaveGrowth::Destruction::Crossing(before,p.consumed,profile.mass)) NativeDamage(ref,p);
			p.elapsed+=a_seconds;
			p.exposure+=burn.exposure;
			p.heat+=burn.heat*(burn.exposure/burn.paid);
			const auto power=burn.heat/(profile.flame*a_seconds)*std::min(1.,p.mass/(profile.mass*.18));
			WeaveVisual::Firelight(owner,{at.x,at.y,at.z+.12},p.serial,power);
			if(p.elapsed>=.12 || p.mass<=0) {
				pulses.push_back({p.owner,p.cell,p.generation,at,p.exposure,
					p.heat/p.exposure,key,slot});
				p.elapsed=p.exposure=p.heat=0;
			}
		}
		std::vector<Film> residue;
		for (auto it = g_films.begin(); it != g_films.end();) {
			auto& film = *it;
			film.life -= a_seconds;
			if (film.life <= 0.0f) {
				it = g_films.erase(it);
				continue;
			}

			const auto& d = FLP::Catalog::Get(film.material);
			const float cling = std::clamp(d.viscosity * 0.65f + d.surfaceTension * 0.45f, 0.0f, 0.95f);
			film.vel.x *= std::exp(-1.8f * cling * a_seconds);
			film.vel.y *= std::exp(-1.8f * cling * a_seconds);
			film.vel.z -= 0.8f * d.gravMul * (1.0f - cling) * a_seconds;  // m/s^2 (was 55 units)
			if (cling >= 0.55f) {
				film.vel.z *= std::exp(-2.4f * a_seconds);
			}

			auto next = film.pos + (film.vel * a_seconds);
			if (next.z < film.floorZ) {
				next.z = film.floorZ;
				film.vel.z = 0.0f;
				film.vel.x *= 0.55f;
				film.vel.y *= 0.55f;
			}
			film.pos = next;

			auto* caster = film.caster ? RE::TESForm::LookupByID<RE::Actor>(film.caster) : nullptr;
			if (cling >= 0.40f && caster) {
				const auto nearby = Targeting::ActorsNearPoint(caster, film.pos, 1.2f, caster);
				if (!nearby.empty() && nearby.front()) {
					auto dir = nearby.front()->GetPosition() - film.pos;
					dir.z = 0.0f;
					if (dir.Unitize() > 0.0f) {
						film.vel = film.vel + (dir * (0.4f * d.surfaceTension * a_seconds));
					}
				}
			}

			const auto flame=d.flameC<0 ? 1100.:double(d.flameC);
			const double need=film.fuel.Consume(a_seconds,PlanetContext::AirDensity(),flame);
			if(need>0) {
				auto* owner=RE::TESForm::LookupByID<RE::Actor>(film.igniter);
				if(!owner || !owner->parentCell || owner->parentCell->GetFormID()!=film.cell || owner->IsDead()) {
					film.fuel={};
					film.heatTime=0;
				} else {
					const double paid=std::min(need,double(film.mass));
					film.mass-=float(paid);
					const double power=std::min(1.,double(film.mass)/.3)*paid/a_seconds;
					WeaveVisual::Firelight(owner,{film.pos.x,film.pos.y,film.pos.z+.12},film.serial,power);
					film.heatTime+=a_seconds*paid/need;
					if(film.heatTime>=.12 || film.mass<=0) {
						pulses.push_back({film.igniter,film.cell,film.generation,film.pos,film.heatTime,flame});
						film.heatTime=0;
					}
					if(film.mass<=0) {it=g_films.erase(it);continue;}
					++it;
					continue;
				}
			}
			film.pulse += a_seconds;
			if (film.pulse >= 0.38f) {
				film.pulse = 0.0f;
				residue.push_back(film);
			}
			++it;
		}
		// Material reactions may seed new films and reallocate g_films.
		for(auto& f:residue) PulseFilm(f,f.caster ? RE::TESForm::LookupByID<RE::Actor>(f.caster):nullptr);
		for(const auto& p:pulses) {
			auto* owner=RE::TESForm::LookupByID<RE::Actor>(p.owner);
			if(!owner || !owner->parentCell || owner->parentCell->GetFormID()!=p.cell) continue;
			VisualFx::OverlayBurst(p.at,static_cast<unsigned>(FLP::Emit::Material::Ember),.22f);
			if(p.key) Conduct(p.key,p.seed,owner,p.duration,p.flame);
			if(p.generation>=2) continue;
			Radiate(owner,p.at,{},1.3,p.duration*.55,p.flame,false,p.generation+1,p.key);
			SteamCone::IgniteNearby(owner,p.at,p.duration*.55,p.flame,p.generation+1);
		}
	}

	void Clear()
	{
		g_films.clear();
		props.clear();
		destroyed.clear();
		WeaveVisual::Publish({});
		patchCount=0;
	}
}
