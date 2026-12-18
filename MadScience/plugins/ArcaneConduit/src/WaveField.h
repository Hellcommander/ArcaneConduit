#pragma once

#include "RE/N/NiPoint.h"

#include <cstdint>

namespace ARC::WaveField
{
	// Cheap water on the swim plane — not Navier–Stokes, not CPU SPH, not a
	// Noita-sized pixel world. Players only see the surface, the shoreline,
	// and the body in the water, so that is all this simulates.
	//
	// Layer 1 — H  heightfield (surface): crests, breakers, foam, ripples
	// Layer 2 — V  velocity field (subsurface): undertow, backflow, suction
	// Layer 3 — G  falling-sand CA (active cells only): pooling, density
	//            layering, sideways spread when “down” is blocked
	//
	// PDE:
	//   H_{t+1} = H_t + dt * (hv + couple * div(V))
	//   V_{t+1} = V_t + dt * forces
	//
	// CA (Noita rules, translated to a top-down plane):
	//   “Down”     = neighbor with lower potential (deeper / downhill of H)
	//   Sideways   = contour neighbors when downhill is blocked
	//   Density    = swap if the downhill neighbor is a lighter liquid
	//   Gas/foam   = invert: climb toward crests, then die into spray
	//   Update     = deep cells first (the analog of bottom-to-top)
	//   Dirty rect = skip still 8×8 tiles. A filled lake with no ingest,
	//                foam, or flow does not run the CA. 32² is one job, so
	//                Noita’s 4-pass checkerboard is unnecessary here.
	//
	// Breaking is the mismatch: surface slope outrunning undertow in the
	// shallows, plus CA grains that cannot fall and therefore push V aside.
	// TES / Papyrus stay on the game thread. The grid step is snapshot-in /
	// command-out on SFCF::Jobs.
	//
	// The renderer’s WaterHeightOverridePlaceable is a GPU StorageTable
	// column, not a TES form we can stamp. Crests here are the local
	// override: foam spray + TESWaterForm chop driven from H.

	struct Crest
	{
		float x{ 0 };
		float y{ 0 };
		float z{ 0 };
		float slope{ 0 };
	};

	void Init();
	void Bind(
		float         a_cx,
		float         a_cy,
		float         a_planeZ,
		float         a_radius,
		float         a_depth,
		std::uint32_t a_material,
		bool          a_invert);
	void Ingest(float a_x, float a_y, std::uint32_t a_mat, float a_mass);
	void Update(float a_seconds);
	void Clear();

	[[nodiscard]] bool          Active() noexcept;
	[[nodiscard]] bool          Contains(float a_x, float a_y) noexcept;
	[[nodiscard]] float         HeightAt(float a_x, float a_y) noexcept;
	[[nodiscard]] RE::NiPoint3  FlowAt(float a_x, float a_y) noexcept;
	[[nodiscard]] std::uint32_t BoundMaterial() noexcept;
	[[nodiscard]] std::uint32_t GrainAt(float a_x, float a_y) noexcept;
	[[nodiscard]] float         PlaneZ() noexcept;
	std::uint32_t               CopyCrests(Crest* a_out, std::uint32_t a_max) noexcept;
}
