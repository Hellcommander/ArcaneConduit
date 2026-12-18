#include "FluidProbe.h"

#include "DepthHook.h"
#include "GpuAccel.h"
#include "Magic.h"
#include "MaterialCatalog.h"
#include "MorphDrive.h"
#include "OccupancyVolume.h"
#include "ParticleSim.h"
#include "Util/Ini.h"

#include "RE/C/CreationRenderer.h"
#include "REX/LOG.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
// wingdi.h defines ERROR as a macro, which would swallow REX::ERROR.
#undef ERROR

#include <d3d12.h>
#include <d3dcompiler.h>
#include <dxgi.h>

#include <chrono>
#include <cstdint>
#include <cstring>

namespace FLP
{
	namespace
	{
		constexpr auto kIniName = "FluidProbe.ini"sv;

		// 256 elements over 4 groups of 64. Small on purpose: this measures
		// whether the path works at all, not how fast the GPU is.
		constexpr std::uint32_t kThreadsPerGroup = 64;
		constexpr std::uint32_t kElements = 256;
		constexpr std::uint32_t kGroups = kElements / kThreadsPerGroup;
		constexpr std::uint32_t kByteSize = kElements * sizeof(std::uint32_t);

		// The expected value is derived from the thread index so a partially
		// executed or misbound dispatch produces obviously wrong numbers rather
		// than plausible ones. A zeroed buffer, for instance, cannot pass.
		[[nodiscard]] constexpr std::uint32_t ExpectedAt(std::uint32_t a_index) noexcept
		{
			return a_index * a_index + 1234u;
		}

		constexpr auto kShaderSource = R"(
RWByteAddressBuffer Output : register(u0);

[numthreads(64, 1, 1)]
void main(uint3 tid : SV_DispatchThreadID)
{
    uint i = tid.x;
    Output.Store(i * 4, i * i + 1234);
}
)";

		[[nodiscard]] std::string Narrow(const wchar_t* a_wide)
		{
			if (!a_wide) {
				return {};
			}
			const auto needed = ::WideCharToMultiByte(CP_UTF8, 0, a_wide, -1, nullptr, 0, nullptr, nullptr);
			if (needed <= 1) {
				return {};
			}
			std::string out(static_cast<std::size_t>(needed - 1), '\0');
			::WideCharToMultiByte(CP_UTF8, 0, a_wide, -1, out.data(), needed, nullptr, nullptr);
			return out;
		}

		template <class T>
		void SafeRelease(T*& a_ptr) noexcept
		{
			if (a_ptr) {
				a_ptr->Release();
				a_ptr = nullptr;
			}
		}

		// Everything the probe owns, so a failure at any step still unwinds in
		// reverse creation order. The game's device and queue are deliberately
		// absent: we borrow those and must not release them.
		struct Resources
		{
			ID3D12CommandQueue*        queue{ nullptr };
			ID3D12CommandAllocator*    allocator{ nullptr };
			ID3D12GraphicsCommandList* list{ nullptr };
			ID3D12RootSignature*       rootSignature{ nullptr };
			ID3D12PipelineState*       pipeline{ nullptr };
			ID3D12Resource*            gpuBuffer{ nullptr };
			ID3D12Resource*            readback{ nullptr };
			ID3D12Fence*               fence{ nullptr };
			HANDLE                     fenceEvent{ nullptr };

			~Resources()
			{
				if (fenceEvent) {
					::CloseHandle(fenceEvent);
					fenceEvent = nullptr;
				}
				SafeRelease(fence);
				SafeRelease(readback);
				SafeRelease(gpuBuffer);
				SafeRelease(pipeline);
				SafeRelease(rootSignature);
				SafeRelease(list);
				SafeRelease(allocator);
				SafeRelease(queue);
			}
		};

		[[nodiscard]] D3D12_HEAP_PROPERTIES HeapProps(D3D12_HEAP_TYPE a_type) noexcept
		{
			D3D12_HEAP_PROPERTIES props{};
			props.Type = a_type;
			props.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
			props.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;
			props.CreationNodeMask = 1;
			props.VisibleNodeMask = 1;
			return props;
		}

		[[nodiscard]] D3D12_RESOURCE_DESC BufferDesc(std::uint64_t a_bytes, D3D12_RESOURCE_FLAGS a_flags) noexcept
		{
			D3D12_RESOURCE_DESC desc{};
			desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
			desc.Width = a_bytes;
			desc.Height = 1;
			desc.DepthOrArraySize = 1;
			desc.MipLevels = 1;
			desc.Format = DXGI_FORMAT_UNKNOWN;
			desc.SampleDesc.Count = 1;
			desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
			desc.Flags = a_flags;
			return desc;
		}

		void LogDeviceCapabilities(ID3D12Device* a_device, REX::W32::IDXGIAdapter* a_adapter)
		{
			if (a_adapter) {
				DXGI_ADAPTER_DESC desc{};
				if (SUCCEEDED(reinterpret_cast<IDXGIAdapter*>(a_adapter)->GetDesc(&desc))) {
					REX::INFO(
						"[FluidProbe] adapter '{}', {} MiB dedicated VRAM",
						Narrow(desc.Description),
						desc.DedicatedVideoMemory / (1024ull * 1024ull));
				}
			}

			// The API clamps to the highest supported model, but only if the
			// requested one is known to it, so walk down on E_INVALIDARG.
			for (auto model : { D3D_SHADER_MODEL_6_7, D3D_SHADER_MODEL_6_5, D3D_SHADER_MODEL_6_0, D3D_SHADER_MODEL_5_1 }) {
				D3D12_FEATURE_DATA_SHADER_MODEL query{ model };
				if (SUCCEEDED(a_device->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &query, sizeof(query)))) {
					REX::INFO(
						"[FluidProbe] highest shader model {}.{}",
						static_cast<int>(query.HighestShaderModel) >> 4,
						static_cast<int>(query.HighestShaderModel) & 0xF);
					break;
				}
			}

			D3D12_FEATURE_DATA_D3D12_OPTIONS options{};
			if (SUCCEEDED(a_device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS, &options, sizeof(options)))) {
				REX::INFO(
					"[FluidProbe] resource binding tier {}, typed UAV extra formats {}",
					static_cast<int>(options.ResourceBindingTier),
					options.TypedUAVLoadAdditionalFormats != 0);
			}

			// Wave intrinsics decide whether a solver can do cheap in-group
			// prefix sums, which is what spatial hashing for SPH needs.
			D3D12_FEATURE_DATA_D3D12_OPTIONS1 options1{};
			if (SUCCEEDED(a_device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS1, &options1, sizeof(options1)))) {
				REX::INFO(
					"[FluidProbe] wave ops {}, lanes {}..{}, total {}",
					options1.WaveOps != 0,
					options1.WaveLaneCountMin,
					options1.WaveLaneCountMax,
					options1.TotalLaneCount);
			}
		}

		[[nodiscard]] ID3DBlob* CompileShader()
		{
			// Loaded dynamically so the plugin has no import on d3dcompiler and
			// still links if the SDK lib is absent. A shipping solver would
			// precompile instead; a probe benefits from compiling at runtime.
			const auto module = ::LoadLibraryW(L"d3dcompiler_47.dll");
			if (!module) {
				REX::WARN("[FluidProbe] d3dcompiler_47.dll not found; cannot compile the test shader.");
				return nullptr;
			}

			const auto compile = reinterpret_cast<pD3DCompile>(::GetProcAddress(module, "D3DCompile"));
			if (!compile) {
				REX::WARN("[FluidProbe] D3DCompile missing from d3dcompiler_47.dll.");
				::FreeLibrary(module);
				return nullptr;
			}

			ID3DBlob* code{ nullptr };
			ID3DBlob* errors{ nullptr };
			const auto hr = compile(
				kShaderSource, std::strlen(kShaderSource), "FluidProbe.hlsl",
				nullptr, nullptr, "main", "cs_5_1", 0, 0, &code, &errors);

			if (FAILED(hr)) {
				REX::WARN(
					"[FluidProbe] shader compile failed ({:#x}): {}",
					static_cast<std::uint32_t>(hr),
					errors ? static_cast<const char*>(errors->GetBufferPointer()) : "no diagnostic");
			}
			SafeRelease(errors);
			::FreeLibrary(module);
			return SUCCEEDED(hr) ? code : nullptr;
		}

		[[nodiscard]] ID3D12RootSignature* CreateRootSignature(ID3D12Device* a_device)
		{
			// A single root UAV descriptor, which avoids needing a descriptor
			// heap at all. Root descriptors only accept raw or structured
			// buffers, hence RWByteAddressBuffer in the shader.
			D3D12_ROOT_PARAMETER param{};
			param.ParameterType = D3D12_ROOT_PARAMETER_TYPE_UAV;
			param.Descriptor.ShaderRegister = 0;
			param.Descriptor.RegisterSpace = 0;
			param.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

			D3D12_ROOT_SIGNATURE_DESC desc{};
			desc.NumParameters = 1;
			desc.pParameters = &param;
			desc.Flags = D3D12_ROOT_SIGNATURE_FLAG_NONE;

			// d3d12.dll is already resident because the game renders with it.
			const auto module = ::GetModuleHandleW(L"d3d12.dll");
			const auto serialize = module
			                         ? reinterpret_cast<PFN_D3D12_SERIALIZE_ROOT_SIGNATURE>(
									   ::GetProcAddress(module, "D3D12SerializeRootSignature"))
			                         : nullptr;
			if (!serialize) {
				REX::WARN("[FluidProbe] D3D12SerializeRootSignature unavailable.");
				return nullptr;
			}

			ID3DBlob* blob{ nullptr };
			ID3DBlob* errors{ nullptr };
			auto hr = serialize(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &errors);
			if (FAILED(hr)) {
				REX::WARN(
					"[FluidProbe] root signature serialise failed ({:#x}): {}",
					static_cast<std::uint32_t>(hr),
					errors ? static_cast<const char*>(errors->GetBufferPointer()) : "no diagnostic");
				SafeRelease(errors);
				return nullptr;
			}
			SafeRelease(errors);

			ID3D12RootSignature* signature{ nullptr };
			hr = a_device->CreateRootSignature(
				0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&signature));
			SafeRelease(blob);
			if (FAILED(hr)) {
				REX::WARN("[FluidProbe] CreateRootSignature failed ({:#x}).", static_cast<std::uint32_t>(hr));
				return nullptr;
			}
			return signature;
		}

		bool RunDispatch(ID3D12Device* a_device, Resources& a_res)
		{
			// Our own COMPUTE queue: the game's graphics queue is never touched,
			// so a mistake here cannot corrupt its frame submission.
			D3D12_COMMAND_QUEUE_DESC queueDesc{};
			queueDesc.Type = D3D12_COMMAND_LIST_TYPE_COMPUTE;
			queueDesc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
			auto hr = a_device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&a_res.queue));
			if (FAILED(hr)) {
				REX::WARN("[FluidProbe] CreateCommandQueue failed ({:#x}).", static_cast<std::uint32_t>(hr));
				return false;
			}

			hr = a_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_COMPUTE, IID_PPV_ARGS(&a_res.allocator));
			if (FAILED(hr)) {
				REX::WARN("[FluidProbe] CreateCommandAllocator failed ({:#x}).", static_cast<std::uint32_t>(hr));
				return false;
			}

			hr = a_device->CreateCommandList(
				0, D3D12_COMMAND_LIST_TYPE_COMPUTE, a_res.allocator, nullptr, IID_PPV_ARGS(&a_res.list));
			if (FAILED(hr)) {
				REX::WARN("[FluidProbe] CreateCommandList failed ({:#x}).", static_cast<std::uint32_t>(hr));
				return false;
			}

			a_res.rootSignature = CreateRootSignature(a_device);
			if (!a_res.rootSignature) {
				return false;
			}

			auto* shader = CompileShader();
			if (!shader) {
				return false;
			}
			D3D12_COMPUTE_PIPELINE_STATE_DESC pipelineDesc{};
			pipelineDesc.pRootSignature = a_res.rootSignature;
			pipelineDesc.CS.pShaderBytecode = shader->GetBufferPointer();
			pipelineDesc.CS.BytecodeLength = shader->GetBufferSize();
			hr = a_device->CreateComputePipelineState(&pipelineDesc, IID_PPV_ARGS(&a_res.pipeline));
			SafeRelease(shader);
			if (FAILED(hr)) {
				REX::WARN("[FluidProbe] CreateComputePipelineState failed ({:#x}).", static_cast<std::uint32_t>(hr));
				return false;
			}

			const auto defaultHeap = HeapProps(D3D12_HEAP_TYPE_DEFAULT);
			const auto gpuDesc = BufferDesc(kByteSize, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
			hr = a_device->CreateCommittedResource(
				&defaultHeap, D3D12_HEAP_FLAG_NONE, &gpuDesc,
				D3D12_RESOURCE_STATE_UNORDERED_ACCESS, nullptr, IID_PPV_ARGS(&a_res.gpuBuffer));
			if (FAILED(hr)) {
				REX::WARN("[FluidProbe] UAV buffer creation failed ({:#x}).", static_cast<std::uint32_t>(hr));
				return false;
			}

			const auto readbackHeap = HeapProps(D3D12_HEAP_TYPE_READBACK);
			const auto readbackDesc = BufferDesc(kByteSize, D3D12_RESOURCE_FLAG_NONE);
			hr = a_device->CreateCommittedResource(
				&readbackHeap, D3D12_HEAP_FLAG_NONE, &readbackDesc,
				D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&a_res.readback));
			if (FAILED(hr)) {
				REX::WARN("[FluidProbe] readback buffer creation failed ({:#x}).", static_cast<std::uint32_t>(hr));
				return false;
			}

			hr = a_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&a_res.fence));
			if (FAILED(hr)) {
				REX::WARN("[FluidProbe] CreateFence failed ({:#x}).", static_cast<std::uint32_t>(hr));
				return false;
			}
			a_res.fenceEvent = ::CreateEventW(nullptr, FALSE, FALSE, nullptr);
			if (!a_res.fenceEvent) {
				REX::WARN("[FluidProbe] CreateEvent failed ({}).", ::GetLastError());
				return false;
			}

			a_res.list->SetPipelineState(a_res.pipeline);
			a_res.list->SetComputeRootSignature(a_res.rootSignature);
			a_res.list->SetComputeRootUnorderedAccessView(0, a_res.gpuBuffer->GetGPUVirtualAddress());
			a_res.list->Dispatch(kGroups, 1, 1);

			D3D12_RESOURCE_BARRIER barrier{};
			barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
			barrier.Transition.pResource = a_res.gpuBuffer;
			barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
			barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
			barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
			a_res.list->ResourceBarrier(1, &barrier);
			a_res.list->CopyResource(a_res.readback, a_res.gpuBuffer);

			hr = a_res.list->Close();
			if (FAILED(hr)) {
				REX::WARN("[FluidProbe] command list Close failed ({:#x}).", static_cast<std::uint32_t>(hr));
				return false;
			}

			const auto started = std::chrono::steady_clock::now();
			ID3D12CommandList* lists[]{ a_res.list };
			a_res.queue->ExecuteCommandLists(1, lists);
			if (FAILED(a_res.queue->Signal(a_res.fence, 1))) {
				REX::WARN("[FluidProbe] queue Signal failed.");
				return false;
			}
			if (FAILED(a_res.fence->SetEventOnCompletion(1, a_res.fenceEvent))) {
				REX::WARN("[FluidProbe] SetEventOnCompletion failed.");
				return false;
			}
			// A GPU that never signals would otherwise hang the load thread.
			if (::WaitForSingleObject(a_res.fenceEvent, 5000) != WAIT_OBJECT_0) {
				REX::WARN("[FluidProbe] fence did not signal within 5 s; giving up.");
				return false;
			}
			const auto elapsed = std::chrono::duration<double, std::milli>(
				std::chrono::steady_clock::now() - started).count();

			void*             mapped{ nullptr };
			const D3D12_RANGE range{ 0, kByteSize };
			hr = a_res.readback->Map(0, &range, &mapped);
			if (FAILED(hr) || !mapped) {
				REX::WARN("[FluidProbe] readback Map failed ({:#x}).", static_cast<std::uint32_t>(hr));
				return false;
			}

			const auto*   values = static_cast<const std::uint32_t*>(mapped);
			std::uint32_t mismatches = 0;
			std::uint32_t firstBadIndex = 0;
			std::uint32_t firstBadValue = 0;
			for (std::uint32_t i = 0; i < kElements; ++i) {
				if (values[i] != ExpectedAt(i)) {
					if (mismatches == 0) {
						firstBadIndex = i;
						firstBadValue = values[i];
					}
					++mismatches;
				}
			}
			const auto sample0 = values[0];
			const auto sampleLast = values[kElements - 1];
			a_res.readback->Unmap(0, nullptr);

			if (mismatches != 0) {
				REX::WARN(
					"[FluidProbe] FAILED: {}/{} elements wrong; first at {} was {}, expected {}.",
					mismatches, kElements, firstBadIndex, firstBadValue, ExpectedAt(firstBadIndex));
				return false;
			}

			REX::INFO(
				"[FluidProbe] PASSED: {} elements correct (out[0]={}, out[{}]={}), "
				"dispatch to readback {:.2f} ms on our own compute queue.",
				kElements, sample0, kElements - 1, sampleLast, elapsed);
			return true;
		}
	}

	void HandleSFSEMessage(std::uint32_t a_type, void* a_data)
	{
		Morph::HandleSFSEMessage(a_type, a_data);
	}

	void OnDataLoaded()
	{
		const auto ini = SFCF::Ini::FromPluginModule(kIniName);
		Catalog::Load();
		// Break/morph persist must install even if the GPU probe cannot run.
		Morph::Start();
		Magic::Start();
		if (!ini.GetBool("General", "Enabled", true)) {
			REX::INFO("[FluidProbe] disabled in config; skipping GPU probe.");
			return;
		}

		auto* renderer = RE::CreationRendererPrivate::Renderer::GetSingleton();
		if (!renderer) {
			REX::WARN("[FluidProbe] renderer singleton is null; the Address Library ID may be wrong for this build.");
			return;
		}

		auto* rawDevice = renderer->GetDevice();
		auto* rawQueue = renderer->GetGraphicsQueue();
		REX::INFO(
			"[FluidProbe] renderer {}, device {}, graphics queue {}",
			static_cast<const void*>(renderer),
			static_cast<const void*>(rawDevice),
			static_cast<const void*>(rawQueue));

		if (!rawDevice) {
			REX::WARN("[FluidProbe] device is null; renderer layout may have shifted.");
			return;
		}

		// The same COM object either way; CommonLibSF's declarations are a subset
		// of the SDK's, so the SDK interface is the one worth using here.
		auto* device = reinterpret_cast<ID3D12Device*>(rawDevice);
		LogDeviceCapabilities(device, renderer->GetAdapter());
		GpuAccel::Init(device);

		Resources resources;
		if (!RunDispatch(device, resources)) {
			REX::WARN("[FluidProbe] GPU compute path is NOT usable as tested. See the failure above.");
		} else {
			REX::INFO("[FluidProbe] GPU compute on the game's device is viable; resources released.");
		}

		if (ini.GetBool("Occupancy", "Enabled", true)) {
			Occupancy::Init(device);
		} else {
			REX::INFO("[Occupancy] disabled in config; no collision volume.");
		}

		if (ini.GetBool("Particles", "Enabled", true)) {
			Particles::Init(device);
			if (rawQueue) {
				std::uint64_t freq = 0;
				if (SUCCEEDED(reinterpret_cast<ID3D12CommandQueue*>(rawQueue)->GetTimestampFrequency(&freq))) {
					Particles::SetTimestampFrequency(freq);
				}
			}
		} else {
			REX::INFO("[Particles] disabled in config; splashes queue but will not integrate.");
		}

		if (ini.GetBool("DepthHook", "Enabled", true)) {
			DepthHook::Install();
		} else {
			REX::INFO("[DepthHook] disabled in config; skipping.");
		}
	}
}
