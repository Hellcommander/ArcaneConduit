#pragma once

#include "RE/N/NiPoint.h"

#include <cstdint>

namespace RE
{
	class Actor;
}

namespace ARC::SurfaceFlow
{
	// CPU film on world geometry the GPU occupancy already collides with.
	// Viscous reagents cling and wrap; thin ones drip into a pool. Untagged
	// props still get ReactIncoming (metal default) — this does not stamp
	// flesh/metal onto random NPCs.

	void Seed(RE::Actor* a_caster, const RE::NiPoint3& a_pos, std::uint32_t a_mat, float a_mass);
	void Heat(RE::Actor* source,const RE::NiPoint3& origin,const RE::NiPoint3& axis,
		double radius,double duration,double flameC,bool directed,unsigned generation=0);
	void Stir(const RE::NiPoint3& a_pos, float a_radius, const RE::NiPoint3& a_vel, float a_energy);
	bool AbsorbAt(const RE::NiPoint3& a_pos, float a_radius, std::uint32_t& a_mat, float& a_mass);

	void Update(float a_seconds);
	void Clear();
}
