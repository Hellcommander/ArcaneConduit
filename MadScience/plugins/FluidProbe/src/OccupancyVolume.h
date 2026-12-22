#pragma once

#include "DepthHook.h"

#include <cstdint>
#include <array>
#include <vector>

struct ID3D12Device;
struct ID3D12Resource;

namespace FLP::Occupancy
{
	struct SurfaceSample {
		std::uint64_t id{};
		std::array<float,12> clip{};
		std::vector<std::uint16_t> depth;
	};
	void RequestSurface(std::uint64_t id,const std::array<float,12>& root);
	SurfaceSample ReadSurface(std::uint64_t id);
	// New engine subsystem: a sliding world-space occupancy volume filled from
	// the frame's depth buffer. This is not the game's water pass — that is a
	// displacement trick over authored water planes. Liquid that can pour, pool
	// and hit walls needs its own representation; this is that representation's
	// collision half.
	//
	// Each depth capture (FSR2/FSR3/DLSS/XeSS, or the previous-depth fallback)
	// stamps visible geometry into a 128³ grid centred on the camera. Geometry
	// that leaves the screen stays until the volume origin jumps. Particles
	// collide against this grid rather than against Havok.

	bool Init(ID3D12Device* a_device);

	// Recorded onto the upscaler's command list *after* FFX has run, so the
	// depth resource is in a state FFX already sampled as an SRV.
	void Stamp(const DepthHook::Frame& a_frame);

	[[nodiscard]] bool Ready() noexcept;

	// Floors under actors. The camera never sees the floor right under a
	// first-person player, and the volume is wiped whenever its origin jumps,
	// so liquid splashed at someone's feet used to fall through. Each actor
	// submits its feet once per frame (main thread); once its feet height is
	// steady between two submissions (not jumping or falling) a solid disc of
	// a_radius metres, two voxels thick, is stamped under it. PublishGround()
	// (once per frame, main thread) hands the frame's discs to the next stamp.
	void AddActorGround(std::uint32_t a_formID, float a_x, float a_y, float a_feetZ, float a_radius) noexcept;
	void PublishGround() noexcept;

	[[nodiscard]] ID3D12Resource* Volume() noexcept;
	void GetWorld(float a_origin[3], float& a_voxelSize, std::uint32_t& a_dim) noexcept;
}
