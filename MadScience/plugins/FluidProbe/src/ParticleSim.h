#pragma once

#include <cstdint>

struct ID3D12Device;
struct ID3D12Resource;

namespace FLP::Particles
{
	// GPU SPH on the game's D3D12 device (CUDA cores / Stream Processors).
	// Neighbour pressure/viscosity/tension, then occupancy collision.
	// Emit API unchanged.

	bool Init(ID3D12Device* a_device);
	void Tick();
	// Draw only (no sim step) on upscaler frames the stamp throttle skips.
	void Draw();
	// GPU timestamp ticks per second of the game's graphics queue.
	void SetTimestampFrequency(std::uint64_t a_ticksPerSecond) noexcept;

	// Inputs for the occupancy "magic stone" pass: hardened sheets (obsidian)
	// are stamped into the collision voxels so liquid flows over them.
	struct StoneInputs
	{
		ID3D12Resource* particles{ nullptr };
		ID3D12Resource* profiles{ nullptr };
		std::uint32_t          live{ 0 };
	};
	[[nodiscard]] bool GetStoneInputs(StoneInputs& a_out) noexcept;
	void Clear();

	[[nodiscard]] bool Ready() noexcept;
	[[nodiscard]] std::uint32_t LiveCount() noexcept;
	[[nodiscard]] std::uint32_t Capacity() noexcept;
	[[nodiscard]] const char* Backend() noexcept;

	struct Sample
	{
		std::int32_t  material{ -1 };
		std::uint32_t count{ 0 };
	};

	// Coarse 32³ grid, two frames stale. -1 material means empty.
	[[nodiscard]] Sample At(float a_x, float a_y, float a_z) noexcept;
	[[nodiscard]] bool HasMaterial(float a_x, float a_y, float a_z, std::uint32_t a_material) noexcept;

	// World-space cyclone on live GPU particles. Gases (kind 2) and liquids
	// (kind 0) take the full pull; solids barely move. Radius 0 clears.
	void SetVortex(
		float a_x,
		float a_y,
		float a_z,
		float a_radius,
		float a_pull,
		float a_spin,
		float a_lift);
	void ClearVortex();

	// One-shot: next integrate pass zeros matching particles in the sphere.
	// a_material 0xFFFFFFFF kills every material. Compact then drops live count.
	void CullSphere(float a_x, float a_y, float a_z, float a_radius, std::uint32_t a_material = 0xFFFFFFFFu);

	// Extra integrate forces on live SPH particles. MiniTwister keeps SetVortex
	// as the single weather column; these eight slots are hydromancy (jets,
	// waves, pressure pulses, extra vortices) so both can run at once.
	// kind: 0 empty, 1 jet, 2 wave, 3 pressure, 5 vortex.
	struct HydroForce
	{
		float         x{ 0 };
		float         y{ 0 };
		float         z{ 0 };
		float         radius{ 0 };
		float         dx{ 0 };
		float         dy{ 0 };
		float         dz{ 0 };
		float         strength{ 0 };
		std::uint32_t kind{ 0 };
		float         tempC{ 0 };
	};

	constexpr std::uint32_t kMaxHydroForces = 8;
	// Characters as vertical capsules in the liquid: they shove particles out
	// of their body and drag liquid along as they move. Add each frame, then
	// PublishActors() (the player from MorphDrive, nearby actors from Wetness).
	constexpr std::uint32_t kMaxActorCapsules = 16;
	void AddActorCapsule(std::uint32_t a_formID, float a_x, float a_y, float a_feetZ, float a_radius, float a_height) noexcept;
	void PublishActors() noexcept;
	// Invisible cylinder tanks (up to 4) that hold particles in: a floor at
	// floorZ and a wall at radius, a_height tall. They share the capsule
	// slots, so live tanks leave fewer slots for characters.
	void SetTank(std::uint32_t a_id, float a_x, float a_y, float a_floorZ, float a_radius, float a_height) noexcept;
	void ClearTanks() noexcept;
	// Absorbers (absorbent garments): up to 4, each a sphere taking up to 5
	// listed materials. Particles inside are removed and counted per
	// material on the GPU. Refresh every frame or so (held 0.5 s);
	// a_maxMore = how many more particles it may take (0 = full).
	// AbsorbedTotals gives the cumulative [total, mat0..mat4] counts from the
	// latest readback (a few frames old); callers diff successive reads.
	constexpr std::uint32_t kMaxAbsorbers = 4;
	constexpr std::uint32_t kAbsorbMaterials = 5;
	void SetAbsorber(std::uint32_t a_id, float a_x, float a_y, float a_z, float a_radius,
		const std::uint32_t* a_mats, std::uint32_t a_count, std::uint32_t a_maxMore) noexcept;
	void ClearAbsorber(std::uint32_t a_id) noexcept;
	bool AbsorbedTotals(std::uint32_t a_id, std::uint32_t* a_out) noexcept;

	void SetHydroForces(const HydroForce* a_forces, std::uint32_t a_count);
	void ClearHydroForces();

	// Cull matching particles in the sphere and emit `a_count` of a_to at the
	// same point. Used for freeze (water→ice) and boil (water→mist).
	void ConvertSphere(
		float         a_x,
		float         a_y,
		float         a_z,
		float         a_radius,
		std::uint32_t a_from,
		std::uint32_t a_to,
		std::uint32_t a_count);
}
