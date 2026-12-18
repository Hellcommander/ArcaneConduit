#include "DepthHook.h"

#include "OccupancyVolume.h"
#include "ParticleSim.h"
#include "Util/Detour.h"

#include "RE/IDs_VTABLE.h"
#include "REL/Relocation.h"
#include "Util/SigScan.h"
#include "REX/LOG.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#undef ERROR

#include <d3d12.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <set>
#include <string>
#include <utility>

namespace FLP::DepthHook
{
	namespace
	{
		namespace fsr2
		{
			constexpr std::size_t kCommandList = 0x000;
			constexpr std::size_t kColor = 0x008;
			constexpr std::size_t kDepth = 0x0C0;
			constexpr std::size_t kMotionVectors = 0x178;
			constexpr std::size_t kOutput = 0x458;
			constexpr std::size_t kRenderWidth = 0x520;
			constexpr std::size_t kRenderHeight = 0x524;
			constexpr std::size_t kCameraNear = 0x53C;
			constexpr std::size_t kCameraFar = 0x540;
			constexpr std::size_t kCameraFovVertical = 0x544;
		}

		// ffxFsr3UpscalerContextDispatch (inner). sizeof(FfxResource) is 0xB0
		// here. Bounds-check at desc+0x6F8 / +0x6FC is renderSize vs context max.
		namespace fsr3
		{
			constexpr std::size_t kCommandList = 0x000;
			constexpr std::size_t kColor = 0x008;
			constexpr std::size_t kDepth = 0x0B8;
			constexpr std::size_t kMotionVectors = 0x168;
			constexpr std::size_t kOutput = 0x428;
			constexpr std::size_t kRenderWidth = 0x6F8;
			constexpr std::size_t kRenderHeight = 0x6FC;
		}

		// test rcx,rcx / je +0x36 — FSR2 dispatch and FSR3 upscaler dispatch.
		constexpr std::array<std::uint8_t, 5> kPrologue{ 0x48, 0x85, 0xC9, 0x74, 0x36 };
		constexpr std::array<SFCF::Detour::Insn, 2> kLayout{
			SFCF::Detour::Insn{ 0, 3 },
			SFCF::Detour::Insn{ 3, 2 },
		};

		constexpr std::uint64_t kFramesToLog = 3;
		constexpr std::size_t   kExecuteSlot = 7;
		constexpr std::int64_t  kMinStampTicks = 8'000;  // ~8ms; one occupancy/particle tick per frame

		std::mutex                     g_mutex;
		Frame                          g_frame;
		std::atomic<std::uint64_t>     g_dispatches{ 0 };
		std::atomic<bool>              g_hasDepth{ false };
		std::atomic<bool>              g_upscalerStamped{ false };
		std::atomic<std::int64_t>      g_lastStampQpc{ 0 };
		std::int64_t                   g_qpcFreq{ 0 };

		using DispatchFn = std::uint32_t (*)(void*, const void*);
		using ExecuteFn = void (*)(void*, void*, void*);
		using CmdOwnerFn = void* (*)(void*);
		using ResolveFn = void* (*)(void*, void*);
		using SlResultFn = std::int32_t (*)(void*, void*, std::uint32_t, void*);
		using SlEvalFn = std::int32_t (*)(std::uint32_t, void*, void**, std::uint32_t, void*);
		using XessExecFn = std::int32_t (*)(void*, void*, const void*);

		DispatchFn g_originalFsr2{ nullptr };
		DispatchFn g_originalFsr3{ nullptr };
		ExecuteFn  g_originalDlss{ nullptr };
		ExecuteFn  g_originalXess{ nullptr };
		ExecuteFn  g_originalPrevDepth{ nullptr };
		SlResultFn g_originalSlSetTag{ nullptr };
		SlEvalFn   g_originalSlEval{ nullptr };
		XessExecFn g_originalXessDll{ nullptr };

		std::atomic<void*>         g_slDepth{ nullptr };
		std::atomic<void*>         g_slMotion{ nullptr };
		std::atomic<void*>         g_slColor{ nullptr };
		std::atomic<void*>         g_slOutput{ nullptr };
		std::atomic<void*>         g_slCmd{ nullptr };
		std::atomic<std::uint32_t> g_slWidth{ 0 };
		std::atomic<std::uint32_t> g_slHeight{ 0 };

		// Intel xess_d3d12_execute_params_t (packed 8). Depth is the third pointer.
		struct XessParams
		{
			void*         color;
			void*         velocity;
			void*         depth;
			void*         exposure;
			void*         responsive;
			void*         output;
			float         jitterX;
			float         jitterY;
			float         exposureScale;
			std::uint32_t resetHistory;
			std::uint32_t inputWidth;
			std::uint32_t inputHeight;
		};

		// Streamline ResourceTag as packed by Starfield: BaseStructure (32),
		// Resource* at +0x20, BufferType at +0x28 (0 = depth, 1 = motion vectors).
		// Types 2+ are color/output; UAV-capable is treated as the DLSS output.
		// Native ID3D12Resource* sits in Resource at +0x28. Do not QueryInterface
		// the Resource* itself — it is not COM.

		template <class T>
		[[nodiscard]] T Read(const void* a_base, std::size_t a_offset) noexcept
		{
			T value{};
			std::memcpy(&value, static_cast<const std::byte*>(a_base) + a_offset, sizeof(T));
			return value;
		}

		[[nodiscard]] bool IsDepthFormat(DXGI_FORMAT a_format) noexcept
		{
			switch (a_format) {
			case DXGI_FORMAT_D32_FLOAT:
			case DXGI_FORMAT_R32_TYPELESS:
			case DXGI_FORMAT_R32_FLOAT:
			case DXGI_FORMAT_D32_FLOAT_S8X24_UINT:
			case DXGI_FORMAT_R32G8X24_TYPELESS:
			case DXGI_FORMAT_D24_UNORM_S8_UINT:
			case DXGI_FORMAT_R24G8_TYPELESS:
			case DXGI_FORMAT_D16_UNORM:
			case DXGI_FORMAT_R16_TYPELESS:
				return true;
			default:
				return false;
			}
		}

		[[nodiscard]] bool IsDepthResource(void* a_ptr) noexcept
		{
			if (!a_ptr) {
				return false;
			}
			ID3D12Resource* res{ nullptr };
			if (FAILED(static_cast<IUnknown*>(a_ptr)->QueryInterface(IID_PPV_ARGS(&res))) || !res) {
				return false;
			}
			const auto ok = IsDepthFormat(res->GetDesc().Format);
			res->Release();
			return ok;
		}

		[[nodiscard]] bool AllowStamp() noexcept
		{
			if (g_qpcFreq <= 0) {
				return true;
			}
			LARGE_INTEGER now{};
			::QueryPerformanceCounter(&now);
			const auto prev = g_lastStampQpc.load(std::memory_order_relaxed);
			// kMinStampTicks is microseconds. This used to multiply by 1000
			// (milliseconds), which made the gap 8 s: the GPU liquid stepped and
			// drew one frame every 8 seconds (Occupancy stamp lines 8 s apart).
			const auto elapsed = now.QuadPart - prev;
			if (prev != 0 && elapsed >= 0 && elapsed < g_qpcFreq &&
				elapsed * 1'000'000 < kMinStampTicks * g_qpcFreq) {
				return false;
			}
			g_lastStampQpc.store(now.QuadPart, std::memory_order_relaxed);
			return true;
		}

		void StoreFrame(Frame a_frame)
		{
			const auto index = g_dispatches.fetch_add(1, std::memory_order_relaxed);
			a_frame.dispatchCount = index + 1;
			if (a_frame.depthResource && a_frame.commandList && a_frame.renderWidth &&
			    a_frame.renderHeight) {
				g_hasDepth.store(true, std::memory_order_release);
			}
			{
				const std::scoped_lock lock{ g_mutex };
				g_frame = a_frame;
			}
			if (index < kFramesToLog) {
				REX::INFO(
					"[DepthHook] dispatch #{}: depth={} motionVectors={} cmdList={} "
					"render={}x{} near={} far={} fovV={}",
					a_frame.dispatchCount,
					a_frame.depthResource,
					a_frame.motionVectorResource,
					a_frame.commandList,
					a_frame.renderWidth,
					a_frame.renderHeight,
					a_frame.cameraNear,
					a_frame.cameraFar,
					a_frame.cameraFovVertical);
			}
		}

		void StampAndTick()
		{
			if (!AllowStamp()) {
				// Still draw this frame (the liquid flickered on skipped frames),
				// but only once per frame even if several upscaler paths fire.
				static std::atomic<std::int64_t> s_lastDraw{ 0 };
				LARGE_INTEGER now{};
				::QueryPerformanceCounter(&now);
				const auto prev = s_lastDraw.load(std::memory_order_relaxed);
				const auto lastTick = g_lastStampQpc.load(std::memory_order_relaxed);
				if (g_qpcFreq > 0 && (now.QuadPart - prev) * 1000 >= 2 * g_qpcFreq &&
					(now.QuadPart - lastTick) * 1000 >= 2 * g_qpcFreq) {
					s_lastDraw.store(now.QuadPart, std::memory_order_relaxed);
					Particles::Draw();
				}
				return;
			}
			Occupancy::Stamp(LastFrame());
			Particles::Tick();
		}

		void CaptureFfx(const void* a_desc, bool a_fsr3)
		{
			if (!a_desc) {
				return;
			}
			Frame frame;
			if (a_fsr3) {
				frame.commandList = Read<void*>(a_desc, fsr3::kCommandList);
				frame.colorResource = Read<void*>(a_desc, fsr3::kColor);
				frame.depthResource = Read<void*>(a_desc, fsr3::kDepth);
				frame.motionVectorResource = Read<void*>(a_desc, fsr3::kMotionVectors);
				frame.outputResource = Read<void*>(a_desc, fsr3::kOutput);
				frame.renderWidth = Read<std::uint32_t>(a_desc, fsr3::kRenderWidth);
				frame.renderHeight = Read<std::uint32_t>(a_desc, fsr3::kRenderHeight);
			} else {
				frame.commandList = Read<void*>(a_desc, fsr2::kCommandList);
				frame.colorResource = Read<void*>(a_desc, fsr2::kColor);
				frame.depthResource = Read<void*>(a_desc, fsr2::kDepth);
				frame.motionVectorResource = Read<void*>(a_desc, fsr2::kMotionVectors);
				frame.outputResource = Read<void*>(a_desc, fsr2::kOutput);
				frame.renderWidth = Read<std::uint32_t>(a_desc, fsr2::kRenderWidth);
				frame.renderHeight = Read<std::uint32_t>(a_desc, fsr2::kRenderHeight);
				frame.cameraNear = Read<float>(a_desc, fsr2::kCameraNear);
				frame.cameraFar = Read<float>(a_desc, fsr2::kCameraFar);
				frame.cameraFovVertical = Read<float>(a_desc, fsr2::kCameraFovVertical);
			}
			if (frame.depthResource && !IsDepthResource(frame.depthResource)) {
				frame.depthResource = nullptr;
			}
			if (frame.renderWidth == 0 || frame.renderHeight == 0) {
				if (auto* res = static_cast<ID3D12Resource*>(frame.depthResource)) {
					const auto desc = res->GetDesc();
					frame.renderWidth = static_cast<std::uint32_t>(desc.Width);
					frame.renderHeight = desc.Height;
				}
			}
			StoreFrame(frame);
		}

		void CaptureFromBindings(void* a_ctx, void* a_bindings)
		{
			if (!a_ctx || !a_bindings || !SFCF::Sig::AddressLibraryPresent()) {
				return;
			}

			const REL::Relocation<CmdOwnerFn> cmdOwner{ REL::ID(144161) };
			const REL::Relocation<ResolveFn>  resolve{ REL::ID(145523) };
			auto* owner = cmdOwner(a_ctx);
			if (!owner) {
				return;
			}
			auto* cmd = Read<void*>(owner, 0x60);
			if (!cmd) {
				return;
			}

			auto* root = Read<std::uint8_t*>(a_bindings, 0);
			if (!root) {
				return;
			}
			auto* keys = root + 0x10;
			if (Read<std::int32_t>(root, 8) >= 0) {
				keys = Read<std::uint8_t*>(root, 0x10);
			}
			if (!keys) {
				return;
			}

			auto* table = Read<void*>(a_bindings, sizeof(void*));
			void*         depth{ nullptr };
			std::uint32_t width{ 0 };
			std::uint32_t height{ 0 };
			for (int i = 0; i < 8; ++i) {
				alignas(16) std::uint8_t key[16]{};
				std::memcpy(key, keys + static_cast<std::size_t>(i) * 32, 12);
				auto* graph = resolve(table, key);
				if (!graph) {
					continue;
				}
				auto* wrap = Read<void*>(graph, 0x58);
				if (!wrap) {
					continue;
				}
				auto* res = Read<void*>(wrap, 0x38);
				if (!IsDepthResource(res)) {
					continue;
				}
				depth = res;
				width = Read<std::uint32_t>(graph, 0x14);
				height = Read<std::uint32_t>(graph, 0x18);
				if (width == 0 || height == 0) {
					if (auto* d3d = static_cast<ID3D12Resource*>(res)) {
						const auto desc = d3d->GetDesc();
						width = static_cast<std::uint32_t>(desc.Width);
						height = desc.Height;
					}
				}
				break;
			}
			if (!depth) {
				return;
			}

			Frame frame;
			frame.commandList = cmd;
			frame.depthResource = depth;
			frame.renderWidth = width;
			frame.renderHeight = height;
			StoreFrame(frame);
			StampAndTick();
		}

		[[nodiscard]] bool InModule(HMODULE a_module, std::uintptr_t a_addr)
		{
			const auto  base = reinterpret_cast<std::uintptr_t>(a_module);
			const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
			const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
			return a_addr >= base && a_addr < base + nt->OptionalHeader.SizeOfImage;
		}

		[[nodiscard]] std::wstring OwnerOf(std::uintptr_t a_addr)
		{
			HMODULE owner = nullptr;
			if (!::GetModuleHandleExW(
					GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
					reinterpret_cast<LPCWSTR>(a_addr), &owner)) {
				return L"unmapped hook memory";
			}
			wchar_t buf[MAX_PATH]{};
			::GetModuleFileNameW(owner, buf, MAX_PATH);
			return std::filesystem::path{ buf }.filename().wstring();
		}

		// First jump destination of a_addr (no module bound): used only to
		// name the mod that owns a hook.
		[[nodiscard]] std::uintptr_t FollowJumpsAnywhere(std::uintptr_t a_addr)
		{
			const auto* bytes = reinterpret_cast<const std::uint8_t*>(a_addr);
			std::int32_t rel{};
			if (bytes[0] == 0xE9) {
				std::memcpy(&rel, bytes + 1, sizeof(rel));
				return a_addr + 5 + static_cast<std::intptr_t>(rel);
			}
			if (bytes[0] == 0xFF && bytes[1] == 0x25) {
				std::memcpy(&rel, bytes + 2, sizeof(rel));
				return *reinterpret_cast<const std::uintptr_t*>(a_addr + 6 + static_cast<std::intptr_t>(rel));
			}
			return a_addr;
		}

		// Follows the export's own jump thunks (libxess's E9 stub) but never
		// out of a_module. A jump that leaves the module is another mod's hook
		// (SFSE Menu Framework hooks slSetTag): patching its code would copy
		// rip-relative bytes into our trampoline and crash the render thread,
		// so that returns 0 and the hook is skipped.
		[[nodiscard]] std::uintptr_t FollowJumps(HMODULE a_module, std::uintptr_t a_addr)
		{
			for (int i = 0; i < 8 && a_addr; ++i) {
				if (!InModule(a_module, a_addr)) {
					return 0;
				}
				const auto* bytes = reinterpret_cast<const std::uint8_t*>(a_addr);
				MEMORY_BASIC_INFORMATION info{};
				if (!::VirtualQuery(bytes, &info, sizeof(info)) || !info.Protect) {
					break;
				}
				if (bytes[0] == 0xE9) {
					std::int32_t rel{};
					std::memcpy(&rel, bytes + 1, sizeof(rel));
					a_addr = a_addr + 5 + static_cast<std::intptr_t>(rel);
					continue;
				}
				if (bytes[0] == 0xFF && bytes[1] == 0x25) {
					std::int32_t rel{};
					std::memcpy(&rel, bytes + 2, sizeof(rel));
					const auto slot = a_addr + 6 + static_cast<std::intptr_t>(rel);
					a_addr = *reinterpret_cast<const std::uintptr_t*>(slot);
					continue;
				}
				break;
			}
			return a_addr && InModule(a_module, a_addr) ? a_addr : 0;
		}

		// a_size bytes at a_ptr are committed memory we may read. Pointers
		// handed to us by Streamline/XeSS are read through layouts taken from
		// the disassembly, so a wrong guess must read as "no resource", not
		// fault (slSetTag gave 0xC0 on the first DLSS frame, 2026-11-28).
		[[nodiscard]] bool IsReadable(const void* a_ptr, std::size_t a_size) noexcept
		{
			const auto addr = reinterpret_cast<std::uintptr_t>(a_ptr);
			if (addr < 0x10000 || addr + a_size < addr) {
				return false;
			}
			MEMORY_BASIC_INFORMATION info{};
			if (!::VirtualQuery(a_ptr, &info, sizeof(info)) || info.State != MEM_COMMIT) {
				return false;
			}
			if (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) {
				return false;
			}
			const auto end = reinterpret_cast<std::uintptr_t>(info.BaseAddress) + info.RegionSize;
			return addr + a_size <= end;
		}

		[[nodiscard]] bool IsExecutable(const void* a_ptr) noexcept
		{
			MEMORY_BASIC_INFORMATION info{};
			if (!a_ptr || !::VirtualQuery(a_ptr, &info, sizeof(info)) || info.State != MEM_COMMIT) {
				return false;
			}
			const auto protect = info.Protect & 0xFF;
			return protect == PAGE_EXECUTE || protect == PAGE_EXECUTE_READ ||
			       protect == PAGE_EXECUTE_READWRITE || protect == PAGE_EXECUTE_WRITECOPY;
		}

		[[nodiscard]] bool LooksLikeCom(void* a_ptr) noexcept
		{
			if ((reinterpret_cast<std::uintptr_t>(a_ptr) & 7u) != 0 || !IsReadable(a_ptr, sizeof(void*))) {
				return false;
			}
			void* vtable{};
			std::memcpy(&vtable, a_ptr, sizeof(vtable));
			// QueryInterface, AddRef and Release must be real code.
			if ((reinterpret_cast<std::uintptr_t>(vtable) & 7u) != 0 || !IsReadable(vtable, 3 * sizeof(void*))) {
				return false;
			}
			const auto* slots = static_cast<void* const*>(vtable);
			return IsExecutable(slots[0]) && IsExecutable(slots[1]) && IsExecutable(slots[2]);
		}

		[[nodiscard]] void* AsD3D12(void* a_ptr) noexcept
		{
			if (!IsReadable(a_ptr, sizeof(void*))) {
				return nullptr;
			}
			if (LooksLikeCom(a_ptr)) {
				ID3D12Resource* res{ nullptr };
				if (SUCCEEDED(static_cast<IUnknown*>(a_ptr)->QueryInterface(IID_PPV_ARGS(&res))) &&
				    res) {
					res->Release();
					return a_ptr;
				}
			}
			constexpr std::array<std::size_t, 3> kNativeOff{ 0x28, 0x20, 0x40 };
			for (const auto off : kNativeOff) {
				if (!IsReadable(a_ptr, off + sizeof(void*))) {
					continue;
				}
				auto* nested = Read<void*>(a_ptr, off);
				if (!nested || nested == a_ptr || !LooksLikeCom(nested)) {
					continue;
				}
				ID3D12Resource* res{ nullptr };
				if (SUCCEEDED(static_cast<IUnknown*>(nested)->QueryInterface(IID_PPV_ARGS(&res))) &&
				    res) {
					res->Release();
					return nested;
				}
			}
			return nullptr;
		}

		void ApplyCaptured(
			void*         a_depth,
			void*         a_motion,
			void*         a_cmd,
			std::uint32_t a_width,
			std::uint32_t a_height,
			void*         a_color = nullptr,
			void*         a_output = nullptr)
		{
			if (!a_depth || !a_cmd) {
				return;
			}
			if (a_width == 0 || a_height == 0) {
				if (auto* res = static_cast<ID3D12Resource*>(a_depth)) {
					const auto desc = res->GetDesc();
					a_width = static_cast<std::uint32_t>(desc.Width);
					a_height = desc.Height;
				}
			}
			Frame frame;
			frame.depthResource = a_depth;
			frame.motionVectorResource = a_motion;
			frame.colorResource = a_color;
			frame.outputResource = a_output;
			frame.commandList = a_cmd;
			frame.renderWidth = a_width;
			frame.renderHeight = a_height;
			StoreFrame(frame);
			g_upscalerStamped.store(true, std::memory_order_release);
			StampAndTick();
		}

		void CacheSlTags(void* a_tags, std::uint32_t a_numTags, void* a_cmd)
		{
			if (!a_tags || a_numTags == 0) {
				return;
			}
			// Game packs five ResourceTags 0x40 apart (local_178, local_138, ...).
			constexpr std::size_t kStride = 0x40;
			const auto count = (std::min)(a_numTags, 16u);
			static int s_tagLogs = 0;
			void* depth{ nullptr };
			void* motion{ nullptr };
			void* color{ nullptr };
			void* output{ nullptr };
			for (std::uint32_t i = 0; i < count; ++i) {
				const auto* tag = static_cast<const std::uint8_t*>(a_tags) +
				                  static_cast<std::size_t>(i) * kStride;
				if (!IsReadable(tag, 0x30)) {
					break;
				}
				const auto type = Read<std::uint32_t>(tag, 0x28);
				auto*      wrapped = Read<void*>(tag, 0x20);
				auto*      native = AsD3D12(wrapped);
				if (!native) {
					continue;
				}
				// Streamline BufferType: 0 depth, 1 motion vectors, 2 HUD-less
				// colour, 3 scaling input colour, 4 scaling output colour,
				// 13 exposure (a 1x1 R32 texture). Every other type used to be
				// sorted by its UAV flag, so the 1x1 exposure texture became the
				// "output" and the particle splat had nothing it could draw into
				// (log: "splat target 1x1 format 39 ... NOT drawing particles").
				auto*      res = static_cast<ID3D12Resource*>(native);
				const auto desc = res->GetDesc();
				if (s_tagLogs < 2) {
					REX::INFO(
						"[DepthHook] sl tag {}/{}: type {} {}x{} format {} flags {:#x}", i, count, type, desc.Width,
						desc.Height, static_cast<int>(desc.Format), static_cast<unsigned>(desc.Flags));
				}
				if (type == 0) {
					depth = native;
				} else if (type == 1) {
					motion = native;
				} else if (type == 3) {
					color = native;
				} else if (type == 4) {
					output = native;
				}
			}
			if (s_tagLogs < 2) {
				++s_tagLogs;
			}
			if (depth) {
				g_slDepth.store(depth, std::memory_order_release);
			}
			if (motion) {
				g_slMotion.store(motion, std::memory_order_release);
			}
			if (color) {
				g_slColor.store(color, std::memory_order_release);
			}
			if (output) {
				g_slOutput.store(output, std::memory_order_release);
			}
			if (a_cmd) {
				g_slCmd.store(a_cmd, std::memory_order_release);
			}
		}

		void StampFromSl(void* a_cmd)
		{
			auto* cmd = a_cmd ? a_cmd : g_slCmd.load(std::memory_order_acquire);
			ApplyCaptured(
				g_slDepth.load(std::memory_order_acquire),
				g_slMotion.load(std::memory_order_acquire),
				cmd,
				g_slWidth.load(std::memory_order_acquire),
				g_slHeight.load(std::memory_order_acquire),
				g_slColor.load(std::memory_order_acquire),
				g_slOutput.load(std::memory_order_acquire));
		}

		void CaptureXessParams(void* a_cmd, const XessParams* a_params)
		{
			if (!a_params) {
				return;
			}
			void* depth = AsD3D12(a_params->depth);
			if (!depth || !IsDepthResource(depth)) {
				depth = nullptr;
				for (auto* candidate :
				     { a_params->color, a_params->velocity, a_params->depth, a_params->exposure,
				       a_params->responsive, a_params->output }) {
					auto* native = AsD3D12(candidate);
					if (native && IsDepthResource(native)) {
						depth = native;
						break;
					}
				}
			}
			ApplyCaptured(
				depth,
				AsD3D12(a_params->velocity),
				a_cmd,
				a_params->inputWidth,
				a_params->inputHeight,
				AsD3D12(a_params->color),
				AsD3D12(a_params->output));
		}

		std::int32_t HookedSlSetTag(void* a_viewport, void* a_tags, std::uint32_t a_numTags, void* a_cmd)
		{
			CacheSlTags(a_tags, a_numTags, a_cmd);
			return g_originalSlSetTag ? g_originalSlSetTag(a_viewport, a_tags, a_numTags, a_cmd) : 0;
		}

		std::int32_t HookedSlEvaluateFeature(
			std::uint32_t a_feature,
			void*         a_frame,
			void**        a_inputs,
			std::uint32_t a_numInputs,
			void*         a_cmd)
		{
			const auto result = g_originalSlEval
			                      ? g_originalSlEval(a_feature, a_frame, a_inputs, a_numInputs, a_cmd)
			                      : 0;
			// Feature 0 is DLSS in this game's Streamline build.
			if (a_feature == 0) {
				StampFromSl(a_cmd);
			}
			return result;
		}

		std::int32_t HookedXessDll(void* a_ctx, void* a_cmd, const void* a_params)
		{
			const auto result =
				g_originalXessDll ? g_originalXessDll(a_ctx, a_cmd, a_params) : 0;
			CaptureXessParams(a_cmd, static_cast<const XessParams*>(a_params));
			return result;
		}

		template <class Fn>
		bool HookModuleExport(
			const wchar_t* a_module,
			const char*    a_name,
			Fn             a_hook,
			std::size_t    a_displaced,
			Fn&            a_original)
		{
			if (a_original) {
				return true;
			}
			const auto module = ::GetModuleHandleW(a_module);
			if (!module) {
				return false;
			}
			const auto exported = reinterpret_cast<std::uintptr_t>(::GetProcAddress(module, a_name));
			if (!exported) {
				REX::WARN("[DepthHook] {} is not exported.", a_name);
				return false;
			}
			const auto target = FollowJumps(module, exported);
			if (!target) {
				// Logged once; EnsureVendorHooks runs every frame.
				static std::mutex                 s_lock;
				static std::set<std::string_view> s_declined;
				const std::scoped_lock            lock{ s_lock };
				if (s_declined.insert(a_name).second) {
					std::string owner;
					for (const wchar_t c : OwnerOf(FollowJumpsAnywhere(exported))) {
						owner.push_back(c < 0x80 ? static_cast<char>(c) : '?');
					}
					REX::WARN(
						"[DepthHook] {} is already hooked by {}; leaving it alone (no depth from that path).",
						a_name,
						owner);
				}
				return false;
			}
			const auto original = SFCF::Detour::Install(
				target, reinterpret_cast<std::uintptr_t>(a_hook), a_displaced);
			if (!original) {
				REX::WARN(
					"[DepthHook] {} prologue refused the detour (need {} displaced bytes).",
					a_name,
					a_displaced);
				return false;
			}
			a_original = reinterpret_cast<Fn>(original);
			REX::INFO("[DepthHook] {} hooked at {:#x} (export {:#x}).", a_name, target, exported);
			return true;
		}

		// Points Starfield.exe's import slot for a_dll!a_name at a_hook. The
		// export itself is left untouched, so this chains with any inline hook
		// another mod puts on it (SFSE Menu Framework hooks slSetTag inline; two
		// inline hooks on that prologue crashed the render thread on the first
		// DLSS frame), in either install order.
		template <class Fn>
		bool HookImport(const char* a_dll, const char* a_name, Fn a_hook, Fn& a_original)
		{
			if (a_original) {
				return true;
			}
			const auto  base = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
			const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
			const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
			const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
			if (!dir.VirtualAddress) {
				return false;
			}
			for (auto* imp = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); imp->Name; ++imp) {
				if (::_stricmp(reinterpret_cast<const char*>(base + imp->Name), a_dll) != 0 || !imp->OriginalFirstThunk) {
					continue;
				}
				const auto* names = reinterpret_cast<const IMAGE_THUNK_DATA64*>(base + imp->OriginalFirstThunk);
				auto*       slots = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + imp->FirstThunk);
				for (; names->u1.AddressOfData; ++names, ++slots) {
					if (IMAGE_SNAP_BY_ORDINAL64(names->u1.Ordinal)) {
						continue;
					}
					const auto* byName = reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData);
					if (std::strcmp(reinterpret_cast<const char*>(byName->Name), a_name) != 0) {
						continue;
					}
					auto* slot = reinterpret_cast<void**>(&slots->u1.Function);
					// The original must be set before the slot points at us.
					a_original = reinterpret_cast<Fn>(*slot);
					DWORD old{};
					if (!::VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old)) {
						a_original = nullptr;
						REX::WARN("[DepthHook] {} import slot is not writable.", a_name);
						return false;
					}
					::InterlockedExchangePointer(slot, reinterpret_cast<void*>(a_hook));
					::VirtualProtect(slot, sizeof(void*), old, &old);
					REX::INFO("[DepthHook] {} hooked through Starfield.exe's import table (slot {:#x}).", a_name, reinterpret_cast<std::uintptr_t>(slot));
					return true;
				}
			}
			REX::WARN("[DepthHook] Starfield.exe does not import {}!{}.", a_dll, a_name);
			return false;
		}

		void EnsureVendorHooks()
		{
			static std::mutex s_vendor;
			const std::scoped_lock lock{ s_vendor };
			// sl.interposer.dll / libxess.dll sit next to Starfield.exe, not under
			// Program Files (x86)\NVIDIA Corporation. That folder is App/PhysX only.
			// Static imports: bound before any plugin loads, so one try is enough.
			static bool s_importsTried = false;
			if (!std::exchange(s_importsTried, true)) {
				HookImport("sl.interposer.dll", "slSetTag", &HookedSlSetTag, g_originalSlSetTag);
				HookImport("sl.interposer.dll", "slEvaluateFeature", &HookedSlEvaluateFeature, g_originalSlEval);
			}
			// Export is an E9 thunk; FollowJumps lands on mov [rsp+20h],rbx / push rdi.
			HookModuleExport(
				L"libxess.dll", "xessD3D12Execute", &HookedXessDll, 6, g_originalXessDll);
		}

		std::uint32_t HookedFsr2Dispatch(void* a_context, const void* a_desc)
		{
			CaptureFfx(a_desc, false);
			const auto result = g_originalFsr2 ? g_originalFsr2(a_context, a_desc) : 0x80000000u;
			g_upscalerStamped.store(true, std::memory_order_release);
			StampAndTick();
			return result;
		}

		std::uint32_t HookedFsr3Dispatch(void* a_context, const void* a_desc)
		{
			CaptureFfx(a_desc, true);
			const auto result = g_originalFsr3 ? g_originalFsr3(a_context, a_desc) : 0x80000000u;
			g_upscalerStamped.store(true, std::memory_order_release);
			StampAndTick();
			return result;
		}

		void HookedDlssExecute(void* a_pass, void* a_ctx, void* a_bindings)
		{
			EnsureVendorHooks();
			if (g_originalDlss) {
				g_originalDlss(a_pass, a_ctx, a_bindings);
			}
			g_upscalerStamped.store(true, std::memory_order_release);
			if (!g_hasDepth.load(std::memory_order_acquire)) {
				CaptureFromBindings(a_ctx, a_bindings);
			}
		}

		void HookedXessExecute(void* a_pass, void* a_ctx, void* a_bindings)
		{
			EnsureVendorHooks();
			if (g_originalXess) {
				g_originalXess(a_pass, a_ctx, a_bindings);
			}
			g_upscalerStamped.store(true, std::memory_order_release);
			if (!g_hasDepth.load(std::memory_order_acquire)) {
				CaptureFromBindings(a_ctx, a_bindings);
			}
		}

		void HookedPrevDepthExecute(void* a_pass, void* a_ctx, void* a_bindings)
		{
			if (g_originalPrevDepth) {
				g_originalPrevDepth(a_pass, a_ctx, a_bindings);
			}
			if (!g_upscalerStamped.load(std::memory_order_acquire)) {
				CaptureFromBindings(a_ctx, a_bindings);
			}
			g_upscalerStamped.store(false, std::memory_order_release);
		}

		bool HookExport(
			const char* a_name,
			DispatchFn  a_hook,
			DispatchFn& a_original)
		{
			if (a_original) {
				return true;
			}
			const auto game = ::GetModuleHandleW(nullptr);
			const auto target = game
			                      ? reinterpret_cast<std::uintptr_t>(::GetProcAddress(game, a_name))
			                      : 0;
			if (!target) {
				REX::WARN("[DepthHook] {} is not exported by this build.", a_name);
				return false;
			}
			const auto original = SFCF::Detour::InstallRelocating(
				target, a_hook, kPrologue, kLayout);
			if (!original) {
				return false;
			}
			a_original = reinterpret_cast<DispatchFn>(original);
			REX::INFO("[DepthHook] {} hooked at {:#x}.", a_name, target);
			return true;
		}

		bool HookVtable(REL::ID a_id, const char* a_name, ExecuteFn a_hook, ExecuteFn& a_original)
		{
			if (a_original) {
				return true;
			}
			if (!SFCF::Sig::AddressLibraryPresent()) {
				return false;
			}
			try {
				REL::Relocation<std::uintptr_t> vtable{ a_id };
				a_original = reinterpret_cast<ExecuteFn>(vtable.write_vfunc(kExecuteSlot, a_hook));
				if (!a_original) {
					REX::WARN("[DepthHook] {} vtable slot {} was empty.", a_name, kExecuteSlot);
					return false;
				}
				REX::INFO("[DepthHook] hooked {} Execute (vtable {:#x}).", a_name, vtable.address());
				return true;
			} catch (const std::exception& e) {
				REX::WARN("[DepthHook] could not resolve {} vtable: {}.", a_name, e.what());
				return false;
			}
		}
	}

	bool Install()
	{
		if (!g_qpcFreq) {
			LARGE_INTEGER freq{};
			::QueryPerformanceFrequency(&freq);
			g_qpcFreq = freq.QuadPart;
		}

		EnsureVendorHooks();

		bool any = false;
		any |= HookExport("ffxFsr2ContextDispatch", &HookedFsr2Dispatch, g_originalFsr2);
		any |= HookExport("ffxFsr3UpscalerContextDispatch", &HookedFsr3Dispatch, g_originalFsr3);
		any |= g_originalSlEval != nullptr;
		any |= g_originalXessDll != nullptr;
		any |= HookVtable(
			RE::VTABLE::CreationRendererPrivate__DLSSUpscaleRenderPass[0],
			"DLSSUpscale",
			&HookedDlssExecute,
			g_originalDlss);
		any |= HookVtable(
			RE::VTABLE::CreationRendererPrivate__XeSSUpscaleRenderPass[0],
			"XeSSUpscale",
			&HookedXessExecute,
			g_originalXess);
		any |= HookVtable(
			RE::VTABLE::CreationRendererPrivate__UpdatePreviousDepthBufferRenderPass[0],
			"UpdatePreviousDepthBuffer",
			&HookedPrevDepthExecute,
			g_originalPrevDepth);

		if (any) {
			REX::INFO(
				"[DepthHook] FSR2 {}, FSR3 {}, slSetTag {}, slEvaluateFeature {}, "
				"xessD3D12Execute {}, DLSS vtable {}, XeSS vtable {}, previous-depth {}. "
				"Collision stamps from whichever path runs.",
				g_originalFsr2 != nullptr,
				g_originalFsr3 != nullptr,
				g_originalSlSetTag != nullptr,
				g_originalSlEval != nullptr,
				g_originalXessDll != nullptr,
				g_originalDlss != nullptr,
				g_originalXess != nullptr,
				g_originalPrevDepth != nullptr);
		} else {
			REX::WARN("[DepthHook] no depth path installed; occupancy will not stamp.");
		}
		return any;
	}

	bool HasDepth() noexcept
	{
		return g_hasDepth.load(std::memory_order_acquire);
	}

	Frame LastFrame()
	{
		const std::scoped_lock lock{ g_mutex };
		return g_frame;
	}
}
