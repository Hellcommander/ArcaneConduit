#pragma once

// Captures the frame's depth buffer for occupancy stamping.
//
// FSR2 / FSR3: exported FidelityFX dispatch (name-stable, no Address Library).
// DLSS: sl.interposer.dll slSetTag + slEvaluateFeature (next to Starfield.exe).
// XeSS: libxess.dll xessD3D12Execute, following the export's E9 thunk.
// Fallback: upscale Execute vtable (slot 7), then UpdatePreviousDepthBuffer.
// See docs/SPEC-GPUFluid.md.

#include <cstdint>

namespace FLP::DepthHook
{
	// What the last intercepted dispatch reported. Written on the render thread
	// and read on the main thread; treat as a hint, not a synchronised value.
	struct Frame
	{
		void*         depthResource{ nullptr };
		void*         motionVectorResource{ nullptr };
		void*         colorResource{ nullptr };
		void*         outputResource{ nullptr };
		void*         commandList{ nullptr };
		std::uint32_t renderWidth{ 0 };
		std::uint32_t renderHeight{ 0 };
		float         cameraNear{ 0.0f };
		float         cameraFar{ 0.0f };
		float         cameraFovVertical{ 0.0f };
		std::uint64_t dispatchCount{ 0 };
	};

	bool Install();

	// True after at least one capture with a depth texture and command list.
	// flp_fluid.IsReady waits on this so Splash does not claim collision before
	// an upscaler (or the previous-depth fallback) has actually run.
	[[nodiscard]] bool HasDepth() noexcept;

	[[nodiscard]] Frame LastFrame();
}
