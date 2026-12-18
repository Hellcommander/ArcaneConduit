#pragma once

// Which GPU compute stack the liquid solver rides.
//
// SPH never runs on the CPU. Kernels are D3D12 compute on the game's device
// (recorded onto the upscaler command list). Hardware vs software:
//
//   NVIDIA hardware — CUDA cores. Software — CUDA (nvcuda.dll, often already
//     mapped by DLSS). Direct cuLaunchKernel is not issued on the open
//     graphics list (interop map would race FSR/DLSS).
//   AMD hardware — Stream Processors. Software — ROCm (HIP: amdhip64.dll)
//     when installed. Starfield.exe's FidelityFX exports are the *upscaler
//     queue*, not ROCm; FFX is not the CUDA equivalent.
//   Intel hardware — Xe cores. Software — oneAPI if present; else D3D12
//     beside libxess.dll.

#include <cstdint>

struct ID3D12Device;

namespace FLP::GpuAccel
{
	enum class Vendor : std::uint8_t
	{
		Unknown = 0,
		Nvidia,
		Amd,
		Intel
	};

	void Init(ID3D12Device* a_device);

	[[nodiscard]] Vendor GpuVendor() noexcept;
	[[nodiscard]] bool   CudaDriverPresent() noexcept;
	[[nodiscard]] bool   CudaSeesD3D12() noexcept;
	[[nodiscard]] bool   RocmPresent() noexcept;
	[[nodiscard]] bool   FidelityFxPresent() noexcept;
	[[nodiscard]] bool   AmdDriverPresent() noexcept;
	[[nodiscard]] bool   DlssPresent() noexcept;
	[[nodiscard]] bool   XessPresent() noexcept;

	// e.g. "d3d12+stream-processors+rocm+ffx", "d3d12+cuda-cores+cuda"
	[[nodiscard]] const char* Backend() noexcept;
}
