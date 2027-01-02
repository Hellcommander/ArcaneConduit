#pragma once
#include "WeaveMesh.h"
#include <cstdint>
#include <memory>
#include "WeaveShadow.h"
namespace RE { class TESObjectREFR; }
namespace ARC::WeaveVisual
{
	enum class Kind : int { Cold=0x800, Ember, Ice, Glow, Pulse, Coal, Blaze, Cinder, Flare, Inferno };
	// Smooth a per-reference scale. Base form lumens remain immutable.
	inline double Smooth(double value,double target,double dt) {
		return std::lerp(value,target,1.-std::exp(-std::clamp(dt,0.,.25)*12.));
	}
	inline double FireScale(double power,unsigned level) {
		constexpr double nominal[]={.025,.055,.1,.155,.235};
		return std::clamp(std::sqrt(std::max(0.,power)/nominal[std::min(4u,level)]),.45,1.25);
	}
	// Paid fuel per second, with a dead band around each level.
	inline unsigned FireLevel(double power,unsigned previous) {
		constexpr double levels[]={.035,.075,.125,.19};
		unsigned n=std::min(previous,4u);
		while(n<4 && power>levels[n]+.008) ++n;
		while(n>0 && power<levels[n-1]-.008) --n;
		return n;
	}
	// Six bounded plane samples from light-centred Havok rays. Pack a
	// signed unit normal and axial distance for each cube direction.
	struct Occlusion {
		std::array<unsigned,12> words{};
		void Set(unsigned side,WeaveSpatial::Point n,double distance) {
			const auto len=n.Dot(n);
			if(side>=6 || !(len>.8 && len<1.2 && distance>.01 && distance<=1.6)) return;
			n=n*(1/std::sqrt(len));
			auto pack=[](double v){return unsigned(std::round(127*v+128));};
			words[2*side]=pack(n.x)|(pack(n.y)<<8)|(pack(n.z)<<16);
			words[2*side+1]=unsigned(std::round(distance*10000));
		}
	};
	struct StaticLayer;
	void CastMesh(WeaveSpatial::Point origin,WeaveShadow::Cube& cube,std::shared_ptr<StaticLayer>& layer);
	struct Scars {
		struct Mark {WeaveSpatial::Point center,normal;float radius,amount,depth{};};
		std::array<Mark,24> marks{};
		unsigned count{};
	};
	void Publish(const Scars& scars);
	struct Illumination {
		struct Source { float x,y,z,radius,r,g,b,power; };
		std::array<Source,38> items{};
		std::array<float,38> recession{};
		std::array<Occlusion,14> shadows{};
		std::array<std::shared_ptr<const WeaveShadow::Cube>,14> maps{};
		unsigned count{};
	};
	Illumination Snapshot();
	using Ticket = std::int32_t;
	bool Spawn(Ticket id, Kind kind, RE::TESObjectREFR* anchor);
	bool Attach(Ticket id, RE::TESObjectREFR* ref);
	float Read(Ticket id, int axis);
	void Pose(Ticket& id, Kind kind, RE::TESObjectREFR* anchor, WeaveSpatial::Sphere shape,
		const WeaveMesh::Basis& axes);
	void Release(Ticket& id);
	// Game-thread only. Reserve separate lights for moving flames and electrical leaders.
	void Illuminate(RE::TESObjectREFR* anchor,WeaveSpatial::Point point,bool electric);
	void Firelight(RE::TESObjectREFR* anchor,WeaveSpatial::Point point,unsigned id,double power);
	void TickLights(float seconds);
	void Clear();
}
