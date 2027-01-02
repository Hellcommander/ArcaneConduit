#pragma once
#include "AstralFire.h"

namespace ARC::AstralFire
{
	// One normalized coat zone represents 10 g of accessible surface water.
	// The material ledger is in grams, seconds and fictional joules.
	struct Crystal
	{
		static constexpr std::uint64_t key = ~std::uint64_t{};
		Patch water{key};
		double grams{}, ambientJ{}, fractured{}, runoff{};
		bool broken{};

		void Charge(double coat, double temperature)
		{
			if (grams>0 || broken || !(coat>0) || !std::isfinite(temperature)) return;
			grams = 10*std::min(.15,coat);
			water.material={float(2.1*grams),float(334*grams),0,true,float(4.2*grams)};
			water.joules=water.material.latent + water.material.liquidCapacity*std::clamp(temperature,0.,60.);
			water.response=.24;
		}
		double Solid() const
		{
			return grams*(1-water.State().liquidFraction);
		}
		double Radius() const { return .105*std::cbrt(Solid()/1.5); }
		void Exchange(double temperature,double air,double seconds)
		{
			if (!(grams>0 && seconds>0 && air>0) || !std::isfinite(temperature)) return;
			const double q=(std::clamp(temperature,-80.,300.)-water.State().temperatureC)*
				std::min(air,2.)*grams*.65*seconds;
			const double before=water.joules;
			water.Apply(q);
			ambientJ+=water.joules-before;
		}
		struct Piece {
			double grams{}, joules{};
			double Solid() const {return std::clamp(grams-joules/334.,0.,grams);}
			double Radius() const {return .105*std::cbrt(Solid()/1.5);}
			Patch Thermal(std::uint64_t id) const {
				Patch p{id};
				p.material={float(2.1*grams),float(334*grams),0,true,float(4.2*grams)};
				p.joules=std::clamp(joules,p.Floor(),p.Ceiling());
				p.response=.16;
				p.animated=true;
				return p;
			}
			void Exchange(double airC,double density,double seconds) {
				if(!(grams>0 && density>0 && seconds>0 && std::isfinite(airC))) return;
				const double temp=std::min(0.,joules/(2.1*grams));
				const double target=std::clamp(airC,-80.,300.);
				const double q=(target-temp)*std::min(2.,density)*.65*grams*seconds;
				joules=std::clamp(joules+q,-80.*2.1*grams,334.*grams);
			}
		};
		std::array<Piece,3> Break()
		{
			std::array<Piece,3> pieces{};
			if (broken || grams<=0) return pieces;
			broken=true;
			fractured=Solid();
			runoff=grams-fractured;
			const double iceJ=std::min(0.,water.joules);
			for (std::size_t i=0;i<3;++i) {
				const double share = i==0 ? .5 : .25;
				pieces[i]={fractured*share,iceJ*share};
			}
			water.joules-=iceJ;
			grams=0;
			return pieces;
		}
	};

	// Limit luminous exposure to the emitted photon budget. Smooth mode
	// spreads short bursts over several updates without generating light.
	struct Lamp
	{
		double buffer{}, spent{};
		double Tick(double emitted,double seconds,bool pulse)
		{
			if (!(seconds>0 && emitted>=0 && std::isfinite(emitted))) return 0;
			buffer+=emitted;
			const double power = pulse ? 100/.06 : 450.;
			const double q=std::min(buffer,power*seconds);
			buffer-=q;
			spent+=q;
			return q/(power*seconds);
		}
	};
}
