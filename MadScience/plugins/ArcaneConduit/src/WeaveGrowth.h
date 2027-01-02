#pragma once
#include <array>
#include "WeaveSpatial.h"
#include <cstdint>
#include <string_view>

namespace ARC::WeaveGrowth
{
	using namespace WeaveSpatial;
	inline double Length(Point p) {return std::sqrt(p.Dot(p));}
	// Invert the same 30 Hz survival law used for the acquisition roll.
	inline double Acquire(double p,double roll,double seconds,double enter,double leave) {
		if(!(p>0 && p<1 && roll>=0 && roll<1 && seconds>0)) return 2;
		const double t=enter+std::log1p(-roll)/(30*seconds*std::log1p(-p));
		return t<leave ? t:2;
	}
	struct Branch {
		std::uint32_t target{};
		Point offset{},previous{};
		double age{};
		bool retract{};
		double acquired{};
		double StartFraction() {
			const double t=std::clamp(acquired,0.,1.);
			acquired=0;
			return t;
		}
		// In the core frame, extension and steering share one speed budget.
		// Only the conducting tip transfers charge. The trunk must stay clear.
		Interval Step(Point from,Point to,Point aim,double seconds,double range,bool valid,double speed=12) {
			if(!target || !(seconds>0 && range>0)) return {};
			const auto start=from+offset;
			age+=seconds;
			const auto desired=aim-to;
			retract=retract || !valid || age>.65 || Length(desired)>range || Length(aim-previous)>3.;
			const auto change=(retract ? Point{}:desired)-offset;
			const auto distance=Length(change);
			const auto allowance=seconds*(retract?24:speed);
			if(distance<=allowance) offset=retract ? Point{} : desired;
			else offset=offset+change*(allowance/distance);
			if(retract) {
				if(distance<=allowance) *this={};
				return {Result::Clear};
			}
			auto hit=Sweep({{start,0},{to+offset,0}},{{previous,.18},{aim,.18}});
			previous=aim;
			return hit;
		}
	};
	struct Leader {
		Branch tip{};
		Point source{};
	};
	// Each section reserves up to eight distinct, object-local burn sites.
	// Nearest existing sites keep ownership even after exhausting their fuel.
	struct Sites {
		std::array<Point,8> centers{};
		unsigned count{};
		unsigned Locate(Point local,double scale) const {
			double best=.28*.28;
			unsigned slot=count;
			for(unsigned i=0;i<count;++i) {
				const auto delta=(local-centers[i])*scale;
				if(delta.Dot(delta)<=best) {slot=i;best=delta.Dot(delta);}
			}
			return slot;
		}
	};
	struct Fuel {
		double temperature{20};
		bool burning{};
		void Heat(double exposure,double flameC,double ignition,double density) {
			if(!(density>.01 && ignition<9999 && flameC>ignition && exposure>0)) return;
			temperature+=(flameC-temperature)*(1-std::exp(-6*exposure));
			if(temperature>=ignition) burning=true;
		}
		// Water-equivalent cooling in film mass units. Use a finite sink
		// so a trace droplet cannot quench an entire spreading fire.
		double Quench(double mass,double available,double seconds,double ignition) {
			if(!(mass>0 && available>0 && seconds>0 && temperature>20)) return 0;
			const double spent=std::min({available,.6*seconds,mass*(temperature-20)/600.});
			temperature=std::max(20.,temperature-600.*spent/mass);
			if(temperature<ignition) burning=false;
			return spent;
		}
		void Mix(const Fuel& other,double mass,double added,double ignition) {
			if(!(added>0 && mass>=0)) return;
			temperature=std::lerp(temperature,other.temperature,added/(mass+added));
			burning=(burning || other.burning) && temperature>=ignition;
		}
		double Consume(double seconds,double density,double flameC) {
			if(density<=.01 || !(flameC>0)) burning=false;
			if(!burning) {
				temperature=20+(temperature-20)*std::exp(-seconds*2);
				return 0;
			}
			return seconds*.18*std::clamp(density,.1,1.5)*std::clamp(flameC/1100.,.25,2.);
		}
	};
	// Irreversible surface changes below ignition. Keep this separate from
	// fuel so heating alone cannot produce a paid flame or spread pulse.
	struct Wear {
		struct Site {Point center{},normal{}; double depth{},radius{};};
		std::array<Site,8> sites{};
		// Maximum recession in metres. Thin fabrics and paper lose less
		// thickness than wood and soft polymers. Quantize to 0.25 mm.
		static double Depth(unsigned kind,double mass,double initial,double fatigue) {
			constexpr double mm[]={0,1,10,2,4,3,6,9,7};
			if(!kind || kind>=std::size(mm) || !(initial>0 && mass>=0 && mass<=initial)) return 0;
			const auto lost=1-mass/initial;
			const auto softened=std::clamp(fatigue,0.,1.)*(kind>=7?.32:.08);
			return std::floor(4*mm[kind]*(lost+(1-lost)*softened))/4000;
		}
		// Insert the burn centre and three shoulders strictly inside the
		// containing face. Unsplit boundary edges retain their neighbours.
		template<class Shape> bool Refine(Shape& mesh) const {
			if(mesh.width || mesh.indices.size()>196608) return false;
			auto& idx=mesh.indices;
			bool changed=false;
			for(const auto& site:sites) {
				if(!(site.depth>0 && site.radius>0)) continue;
				const auto base=mesh.positions.size()+mesh.extra.size();
				if(base+4>65536) break;
				for(std::size_t i=0;i<idx.size();i+=3) {
					const std::uint16_t v[]={idx[i],idx[i+1],idx[i+2]};
					const auto a=mesh.Local(v[0]),d=site.center-a;
					const auto u=mesh.Local(v[1])-a,w=mesh.Local(v[2])-a;
					const double uu=u.Dot(u),uw=u.Dot(w),ww=w.Dot(w),det=uu*ww-uw*uw;
					if(det<=1e-16) continue;
					const double b=(d.Dot(u)*ww-d.Dot(w)*uw)/det,c=(d.Dot(w)*uu-d.Dot(u)*uw)/det;
					if(b<.0001 || c<.0001 || b+c>.9999) continue;
					const auto center=a+u*b+w*c;
					if(Length(center-site.center)>.001 || Length(center-Recede(center))<.0001) continue;
					std::uint16_t ring[3]{};
					mesh.extra.push_back(center);
					for(unsigned j=0;j<3;++j) {
						auto edge=mesh.Local(v[j])-center;
						ring[j]=std::uint16_t(base+1+j);
						mesh.extra.push_back(center+edge*std::min(.8,site.radius/Length(edge)));
					}
					idx[i]=v[0];idx[i+1]=v[1];idx[i+2]=ring[1];
					for(unsigned j=0;j<3;++j) {
						const auto k=(j+1)%3;
						if(j) idx.insert(idx.end(),{v[j],v[k],ring[k]});
						idx.insert(idx.end(),{v[j],ring[k],ring[j],ring[j],ring[k],std::uint16_t(base)});
					}
					changed=true;
					break;
				}
			}
			return changed;
		}
		Point Recede(Point p) const {
			// Local coordinates. Never add multiple displacements at seams.
			Point shift{};
			double best=0;
			for(const auto& site:sites) if(site.depth>best && site.radius>0) {
				const auto delta=p-site.center;
				const auto plane=delta.Dot(site.normal);
				if(std::abs(plane)>site.depth+.025*site.radius) continue;
				const auto weight=1-delta.Dot(delta)/(site.radius*site.radius);
				if(weight<=0) continue;
				const auto amount=site.depth*weight*weight;
				if(amount>best) {best=amount;shift=site.normal*amount;}
			}
			return p-shift;
		}
	};
	// Starfield.esm MSTT records with combustible sections and authored
	// destruction stages. Exclude quest activators, containers and test forms.
	struct Destruction {
		unsigned id;
		std::string_view editor;
		unsigned health;
		static unsigned Health(unsigned base,std::string_view name) {
			static constexpr Destruction records[]={
				{0xa2f9,"TRP_ExplodingTank_Cryo_Horizontal",2},
				{0xa2fa,"TRP_ExplodingTank_Cryo_Vertical",2},
				{0x24314,"TRP_PressurizedTankExplode02",10},
				{0x24358,"TRP_Canister_Toxic_01",2},
				{0x2435b,"TRP_Canister_Fire_02",2},
				{0x2435c,"TRP_Canister_Fire_01",2},
				{0x24366,"TRP_Canister_Cryo_01",2},
				{0x2ed63,"TRP_Canister_Radioactive_01",2},
				{0x1f8ae7,"TRP_Canister_Corrosive_01",2},
				{0x1f8aea,"TRP_PressurizedTankExplode01",2},
				{0x313bc9,"TRP_Canister_Fire_03",2},
				{0x385e51,"TRP_ElectricalPanel_01",2},
			};
			for(const auto& r:records) if(base==r.id && name==r.editor) return r.health;
			return 0;
		}
		static bool Crossing(double before,double after,double initial) {
			return initial>0 && before>=0 && before<.75*initial && after>=.75*initial && after<=initial*1.000001;
		}
	};
	struct Scorch {
		double loss{};
		void Age(unsigned kind,double celsius,double ignition,double seconds) {
			if(!(seconds>0 && ignition>20 && celsius>20 && kind && kind<=8)) return;
			const double threshold=kind>=7 ? .34:kind==2 ? .69:.53;
			const double dose=std::clamp(((celsius-20)/(ignition-20)-threshold)/(1-threshold),0.,1.);
			if(dose>0) loss+=(1-loss)*(-std::expm1(-dose*seconds*(kind>=7?1.6:.8)));
		}
		double Ignition(unsigned kind,double fresh) const {
			return fresh-(fresh-20)*loss*(kind>=7?.05:.12);
		}
	};
	struct Damage {
		double amount{},radius{};
		// Char insulates the remaining substrate against re-ignition.
		double Transfer(unsigned kind) const {
			const auto resistance=kind==2 ? .55 : kind==4 ? .40 : kind>=7 ? .10 : .25;
			return 1-amount*resistance;
		}
		static Damage From(unsigned kind,double mass,double initial,Scorch surface={}) {
			if(!(initial>0 && mass>=0 && mass<=initial && kind>0 && kind<=8)) return {};
			const auto loss=1-(mass/initial)*(1-.16*surface.loss);
			if(loss<=0) return {};
			// Melted polymers leave a smaller dark residue than cellulose.
			const double residue=kind==7 ? .58 : kind==8 ? .78 : 1.;
			return {residue*std::sqrt(loss),(.045+.105*std::sqrt(loss))*residue};
		}
	};
	// Integrate in remaining-mass space. Split exactly at phase boundaries
	// even if a long frame spans ignition, flaming and the ember tail.
	struct Combustion {
		double paid{},exposure{},heat{};
		static Combustion Step(Fuel& fuel,double& mass,double initial,double dt,double density,double flame) {
			Combustion result;
			if(!(dt>0 && mass>0 && initial>=mass)) return result;
			const double rate=fuel.Consume(dt,density,flame)/dt;
			if(!(rate>0)) return result;
			for(auto phase:std::array<std::array<double,3>,3>{{
				{.94,.55,.80},{.18,1.,1.},{0.,.30,.56}}}) {
				const auto floor=phase[0]*initial;
				if(mass<=floor) continue;
				const auto speed=rate*phase[1];
				const auto amount=std::min(mass-floor,speed*dt);
				const auto time=amount/speed;
				result.paid+=amount;
				result.exposure+=amount/rate;
				result.heat+=amount*flame*phase[2];
				const auto target=flame*phase[2];
				fuel.temperature+=(target-fuel.temperature)*(1-std::exp(-time*4));
				mass-=amount;
				dt-=time;
				if(dt<=0) break;
			}
			if(mass<=0) fuel.burning=false;
			return result;
		}
	};
	struct Flame {
		double reach{};
		// Resolve each planted pulse at its actual radius within the active
		// part of the frame. Preserve unfinished time across frame boundaries.
		template<class Emit> void Pulses(double seconds,double cap,double interval,double& elapsed,Emit emit) {
			if(!(seconds>0 && interval>=1e-4)) return;
			while(seconds+1e-8>=interval-elapsed) {
				const auto step=std::clamp(interval-elapsed,0.,seconds);
				Advance(step,cap);
				seconds-=step;
				elapsed=0;
				emit();
			}
			Advance(seconds,cap);
			elapsed+=seconds;
		}
		// A finite hot front advects with the source. Split at saturation
		// so one long frame produces the same exposure as shorter frames.
		double Advance(double seconds,double cap) {
			const double until=std::clamp((cap-reach)/8.,0.,seconds);
			reach=std::min(cap,reach+8.*seconds);
			return until;
		}
	};
}
