#include "GpuAccel.h"

#include "REX/LOG.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#undef ERROR

#include <d3d12.h>
#include <dxgi.h>

#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>

namespace FLP::GpuAccel
{
	namespace
	{
		using CuResult = int;
		using CuDevice = int;
		using CuInitFn = CuResult (*)(unsigned);
		using CuCountFn = CuResult (*)(int*);
		using CuGetFn = CuResult (*)(CuDevice*, int);
		using CuNameFn = CuResult (*)(char*, int, CuDevice);
		using CuVerFn = CuResult (*)(int*);
		using CuCcFn = CuResult (*)(int*, int*, CuDevice);
		using CuD3D12Fn = CuResult (*)(CuDevice*, ID3D12Device*);
		using HipInitFn = int (*)(unsigned);
		using HipCountFn = int (*)(int*);
		using HipNameFn = int (*)(char*, int, int);

		struct State
		{
			Vendor        vendor{ Vendor::Unknown };
			bool          cudaDriver{ false };
			bool          cudaSeesD3D12{ false };
			bool          fsr{ false };
			bool          amdDriver{ false };
			bool          amdAgs{ false };
			bool          rocm{ false };
			std::uint32_t ffxExports{ 0 };
			bool          dlss{ false };
			bool          xess{ false };
			std::string   backend{ "d3d12" };
			std::string   cudaName;
			std::string   hipModule;
			int           cudaMajor{ 0 };
			int           cudaMinor{ 0 };
			int           cudaDriverVer{ 0 };
			int           hipDevices{ 0 };
			bool          inited{ false };
		};

		State      g_state;
		std::mutex g_mutex;

		[[nodiscard]] Vendor VendorFromId(std::uint32_t a_id) noexcept
		{
			switch (a_id) {
			case 0x10DE:
				return Vendor::Nvidia;
			case 0x1002:
				return Vendor::Amd;
			case 0x8086:
				return Vendor::Intel;
			default:
				return Vendor::Unknown;
			}
		}

		[[nodiscard]] const char* VendorName(Vendor a_v) noexcept
		{
			switch (a_v) {
			case Vendor::Nvidia:
				return "NVIDIA";
			case Vendor::Amd:
				return "AMD";
			case Vendor::Intel:
				return "Intel";
			default:
				return "unknown";
			}
		}

		void ProbeAdapter(ID3D12Device* a_device)
		{
			if (!a_device) {
				return;
			}
			const auto luid = a_device->GetAdapterLuid();
			IDXGIFactory1* factory{ nullptr };
			if (FAILED(::CreateDXGIFactory1(IID_PPV_ARGS(&factory))) || !factory) {
				return;
			}
			for (UINT i = 0;; ++i) {
				IDXGIAdapter1* adapter{ nullptr };
				if (factory->EnumAdapters1(i, &adapter) == DXGI_ERROR_NOT_FOUND) {
					break;
				}
				if (!adapter) {
					continue;
				}
				DXGI_ADAPTER_DESC1 desc{};
				if (SUCCEEDED(adapter->GetDesc1(&desc)) &&
				    desc.AdapterLuid.LowPart == luid.LowPart &&
				    desc.AdapterLuid.HighPart == luid.HighPart) {
					g_state.vendor = VendorFromId(desc.VendorId);
				}
				adapter->Release();
				if (g_state.vendor != Vendor::Unknown) {
					break;
				}
			}
			factory->Release();
		}

		void ProbeCuda(ID3D12Device* a_device)
		{
			const auto module = ::GetModuleHandleW(L"nvcuda.dll");
			HMODULE loaded{ nullptr };
			if (!module) {
				loaded = ::LoadLibraryW(L"nvcuda.dll");
			}
			const auto cuda = module ? module : loaded;
			if (!cuda) {
				return;
			}
			g_state.cudaDriver = true;

			const auto cuInit = reinterpret_cast<CuInitFn>(::GetProcAddress(cuda, "cuInit"));
			const auto cuCount = reinterpret_cast<CuCountFn>(::GetProcAddress(cuda, "cuDeviceGetCount"));
			const auto cuGet = reinterpret_cast<CuGetFn>(::GetProcAddress(cuda, "cuDeviceGet"));
			const auto cuName = reinterpret_cast<CuNameFn>(::GetProcAddress(cuda, "cuDeviceGetName"));
			const auto cuVer = reinterpret_cast<CuVerFn>(::GetProcAddress(cuda, "cuDriverGetVersion"));
			const auto cuCc = reinterpret_cast<CuCcFn>(::GetProcAddress(cuda, "cuDeviceComputeCapability"));
			const auto cuD3d = reinterpret_cast<CuD3D12Fn>(::GetProcAddress(cuda, "cuD3D12GetDevice"));

			if (cuInit && cuInit(0) != 0) {
				REX::WARN("[GpuAccel] cuInit failed; CUDA driver present but unusable.");
				return;
			}
			if (cuVer) {
				cuVer(&g_state.cudaDriverVer);
			}
			int count = 0;
			if (cuCount) {
				cuCount(&count);
			}
			if (count > 0 && cuGet) {
				CuDevice dev{};
				if (cuGet(&dev, 0) == 0) {
					char name[96]{};
					if (cuName) {
						cuName(name, static_cast<int>(sizeof(name)), dev);
						g_state.cudaName = name;
					}
					if (cuCc) {
						cuCc(&g_state.cudaMajor, &g_state.cudaMinor, dev);
					}
				}
			}
			if (cuD3d && a_device) {
				CuDevice bound{};
				if (cuD3d(&bound, a_device) == 0) {
					g_state.cudaSeesD3D12 = true;
				}
			}

			if (loaded) {
				// Keep nvcuda loaded; DLSS may already own it. Do not FreeLibrary
				// a module the game mapped.
			}
		}

		void ProbeAmd()
		{
			g_state.amdDriver = ::GetModuleHandleW(L"amdxc64.dll") != nullptr ||
			                    ::GetModuleHandleW(L"atidxx64.dll") != nullptr;
			g_state.amdAgs = ::GetModuleHandleW(L"amd_ags_x64.dll") != nullptr;
		}

		// ROCm's Windows user-mode is HIP. Not shipped with Starfield; load
		// only on AMD, and only if the runtime is already on the machine.
		void ProbeRocm()
		{
			static constexpr const wchar_t* kHip[] = {
				L"amdhip64.dll",
				L"amdhip64_6.dll",
				L"amdhip64_5.dll",
				L"hip.dll",
			};
			HMODULE hip{ nullptr };
			const wchar_t* used{ nullptr };
			for (const auto* name : kHip) {
				hip = ::GetModuleHandleW(name);
				if (hip) {
					used = name;
					break;
				}
			}
			HMODULE loaded{ nullptr };
			if (!hip) {
				for (const auto* name : kHip) {
					loaded = ::LoadLibraryW(name);
					if (loaded) {
						hip = loaded;
						used = name;
						break;
					}
				}
			}
			if (!hip) {
				return;
			}
			g_state.rocm = true;
			if (used) {
				char narrow[32]{};
				::WideCharToMultiByte(CP_UTF8, 0, used, -1, narrow, static_cast<int>(sizeof(narrow)), nullptr, nullptr);
				g_state.hipModule = narrow;
			}

			const auto hipInit = reinterpret_cast<HipInitFn>(::GetProcAddress(hip, "hipInit"));
			const auto hipCount = reinterpret_cast<HipCountFn>(::GetProcAddress(hip, "hipGetDeviceCount"));
			const auto hipName = reinterpret_cast<HipNameFn>(::GetProcAddress(hip, "hipDeviceGetName"));
			if (hipInit && hipInit(0) != 0) {
				REX::WARN("[GpuAccel] hipInit failed; ROCm/HIP DLL present but unusable.");
				return;
			}
			if (hipCount) {
				hipCount(&g_state.hipDevices);
			}
			if (g_state.hipDevices > 0 && hipName) {
				char name[96]{};
				if (hipName(name, static_cast<int>(sizeof(name)), 0) == 0) {
					g_state.cudaName = name;
				}
			}
			(void)loaded;
		}

		void ProbeFidelityFx()
		{
			const auto game = ::GetModuleHandleW(nullptr);
			if (!game) {
				return;
			}
			static constexpr const char* kFfx[] = {
				"ffxFsr2ContextDispatch",
				"ffxFsr3UpscalerContextDispatch",
				"ffxFsr3ContextDispatchUpscale",
				"ffxFSR2GetResourceDX12",
				"ffxFSR2GetCommandListDX12",
				"ffxFrameInterpolationDispatch",
			};
			for (const auto* name : kFfx) {
				if (::GetProcAddress(game, name)) {
					++g_state.ffxExports;
				}
			}
			g_state.fsr = g_state.ffxExports > 0;
		}

		void ProbeGameStacks()
		{
			ProbeFidelityFx();
			ProbeAmd();
			g_state.dlss = ::GetModuleHandleW(L"sl.interposer.dll") != nullptr ||
			               ::GetModuleHandleW(L"sl.dlss.dll") != nullptr ||
			               ::GetModuleHandleW(L"nvngx_dlss.dll") != nullptr;
			g_state.xess = ::GetModuleHandleW(L"libxess.dll") != nullptr;
		}

		void BuildLabel()
		{
			std::string out = "d3d12";
			if (g_state.vendor == Vendor::Nvidia) {
				out += "+cuda-cores";
			} else if (g_state.vendor == Vendor::Amd) {
				out += "+stream-processors";
			} else if (g_state.vendor == Vendor::Intel) {
				out += "+xe-cores";
			}
			if (g_state.cudaDriver) {
				out += g_state.cudaSeesD3D12 ? "+cuda" : "+cuda-unbound";
			}
			if (g_state.rocm) {
				out += "+rocm";
			}
			if (g_state.fsr) {
				out += "+ffx";
			}
			if (g_state.amdDriver) {
				out += "+amdxc";
			}
			if (g_state.dlss) {
				out += "+dlss";
			}
			if (g_state.xess) {
				out += "+xess";
			}
			g_state.backend = std::move(out);
		}
	}

	void Init(ID3D12Device* a_device)
	{
		const std::scoped_lock lock{ g_mutex };
		if (g_state.inited) {
			return;
		}
		ProbeAdapter(a_device);
		ProbeGameStacks();
		if (g_state.vendor == Vendor::Nvidia) {
			ProbeCuda(a_device);
		} else if (g_state.vendor == Vendor::Amd) {
			ProbeRocm();
		}
		BuildLabel();
		g_state.inited = true;

		REX::INFO(
			"[GpuAccel] vendor {} backend {}. Liquid SPH is GPU compute, not CPU.",
			VendorName(g_state.vendor),
			g_state.backend);
		if (g_state.vendor == Vendor::Amd) {
			std::string rocm = g_state.rocm ? " present" : " not installed";
			if (!g_state.hipModule.empty()) {
				rocm += " (";
				rocm += g_state.hipModule;
				rocm += ")";
			}
			REX::INFO(
				"[GpuAccel] AMD hardware is Stream Processors (CUDA-core equivalent). "
				"Software stack is ROCm/HIP{}. FidelityFX ({} ffx exports) is the "
				"game upscaler queue SPH records onto — not ROCm. amdxc {} AGS {}.",
				rocm,
				g_state.ffxExports,
				g_state.amdDriver ? "yes" : "no",
				g_state.amdAgs ? "yes" : "no");
			if (g_state.rocm) {
				if (g_state.cudaName.empty()) {
					REX::INFO("[GpuAccel] HIP devices {}.", g_state.hipDevices);
				} else {
					REX::INFO(
						"[GpuAccel] HIP devices {}, device '{}'.",
						g_state.hipDevices,
						g_state.cudaName);
				}
			}
		}
		if (g_state.cudaDriver) {
			REX::INFO(
				"[GpuAccel] CUDA driver {}.{} device '{}' SM {}.{}. D3D12 bind {}.",
				g_state.cudaDriverVer / 1000,
				(g_state.cudaDriverVer % 1000) / 10,
				g_state.cudaName.empty() ? "unknown" : g_state.cudaName.c_str(),
				g_state.cudaMajor,
				g_state.cudaMinor,
				g_state.cudaSeesD3D12 ? "yes" : "no");
		}
	}

	Vendor GpuVendor() noexcept
	{
		return g_state.vendor;
	}

	bool CudaDriverPresent() noexcept
	{
		return g_state.cudaDriver;
	}

	bool CudaSeesD3D12() noexcept
	{
		return g_state.cudaSeesD3D12;
	}

	bool RocmPresent() noexcept
	{
		return g_state.rocm;
	}

	bool FidelityFxPresent() noexcept
	{
		return g_state.fsr;
	}

	bool AmdDriverPresent() noexcept
	{
		return g_state.amdDriver;
	}

	bool DlssPresent() noexcept
	{
		return g_state.dlss;
	}

	bool XessPresent() noexcept
	{
		return g_state.xess;
	}

	const char* Backend() noexcept
	{
		return g_state.backend.c_str();
	}
}
