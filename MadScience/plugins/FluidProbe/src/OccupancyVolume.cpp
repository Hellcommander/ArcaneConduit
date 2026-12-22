#include "OccupancyVolume.h"
#include "ParticleSim.h"

#include "Util/Ini.h"

#include "RE/M/Main.h"
#include "RE/N/NiCamera.h"
#include "RE/S/SceneGraph.h"
#include "REX/LOG.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#undef ERROR

#include <d3d12.h>
#include <d3dcompiler.h>
#include <dxgiformat.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstddef>
#include <mutex>
#include <utility>
#include <vector>
#include <deque>
#include <chrono>

namespace FLP::Occupancy
{
	namespace
	{
		constexpr auto kIniName = "FluidProbe.ini"sv;

		constexpr auto kShader = R"(
#pragma pack_matrix(row_major)

cbuffer StampParams : register(b0)
{
    float4x4 InvWorldToCam;
    float3   Origin;
    float    VoxelSize;
    uint     Dim;
    uint     RenderWidth;
    uint     RenderHeight;
    uint     InvertedDepth;
    uint     GroundCount;
    uint3    GroundPad;
    float4   Ground[8];   // x, y, feet z, radius (metres)
};

Texture2D<float>   Depth     : register(t0);
struct Particle { float3 pos; uint material; float3 vel; float alive; };
struct GpuProfile {
    float gravMul, bounceMul, slide, air;
    float density, viscosity, tension, kind;
    float r, g, b, a;
    float grain, shape, pad0, pad1;
    float4 flame;
};
StructuredBuffer<Particle>   Particles : register(t1);
StructuredBuffer<GpuProfile> Profiles  : register(t2);
RWTexture3D<uint>  Occupancy : register(u0);
RWStructuredBuffer<uint> Living : register(u1);
cbuffer Sequence : register(b1) { uint Generation; };
[numthreads(8,8,1)]
void livingDepth(uint3 tid : SV_DispatchThreadID)
{
    float2 size=float2(RenderWidth,RenderHeight);
    uint2 xy=uint2((tid.xy+.5)*size/float2(256,144));
    float2 ndc=(xy+.5)/size*float2(2,-2)+float2(-1,1);
    float z=Depth.Load(int3(xy,0)).r;
    if(InvertedDepth!=0) z=1-z;
    float w=mul(InvWorldToCam,float4(ndc,z,1)).w;
    uint depth=(w>0.00306 && z>0 && z<1) ? uint(round(200/w)) : 0;
    Living[tid.y*256+tid.x]=(Generation<<16)|(depth&65535);
}

[numthreads(8, 8, 1)]
void main(uint3 tid : SV_DispatchThreadID)
{
    if (tid.x >= RenderWidth || tid.y >= RenderHeight) {
        return;
    }

    float z = Depth.Load(int3(tid.xy, 0)).r;
    if (InvertedDepth != 0) {
        if (z <= 1.0e-6) {
            return;
        }
    } else if (z >= 0.999) {
        return;
    }
    // The game's depth buffer is reversed (near 1, sky 0) but worldToCam is a
    // standard projection (ndc z = 1 - near/dist, logged 0.98334 at 3 m).
    // Unprojecting the raw value put every pixel ~5 cm in front of the
    // camera, so floors were never stamped and liquid fell through them.
    if (InvertedDepth != 0) {
        z = 1.0 - z;
    }

    float2 uv  = (float2(tid.xy) + 0.5) / float2(RenderWidth, RenderHeight);
    float2 ndc = float2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
    float4 world = mul(InvWorldToCam, float4(ndc, z, 1.0));
    if (abs(world.w) < 1.0e-8) {
        return;
    }
    world.xyz /= world.w;

    float3 local = (world.xyz - Origin) / VoxelSize;
    if (any(local < 0.0) || any(local >= Dim)) {
        return;
    }
    InterlockedOr(Occupancy[uint3(local)], 1u);  // bit 1: geometry seen in depth
}

[numthreads(8, 8, 1)]
void ground(uint3 tid : SV_DispatchThreadID)
{
    if (tid.z >= GroundCount || tid.x >= Dim || tid.y >= Dim) {
        return;
    }
    float4 g = Ground[tid.z];
    float2 c = Origin.xy + (float2(tid.xy) + 0.5) * VoxelSize;
    if (distance(c, g.xy) > g.w) {
        return;
    }
    // The voxel just below the feet plus the one under it: a splash at
    // floor level steps into it and stops instead of falling.
    int top = (int)floor((g.z - 0.02 - Origin.z) / VoxelSize);
    for (int k = top - 1; k <= top; ++k) {
        if (k >= 0 && k < (int)Dim) {
            InterlockedOr(Occupancy[uint3(tid.xy, (uint)k)], 1u);
        }
    }
}

// Bit 2: magic stone (hardened melt). Cleared every stamp, then restamped from
// the obsidian that still exists, so it vanishes when the stone fades.
[numthreads(4, 4, 4)]
void stoneClear(uint3 tid : SV_DispatchThreadID)
{
    if (any(tid >= Dim)) { return; }
    uint v = Occupancy[tid];
    if ((v & 2u) != 0) { Occupancy[tid] = v & ~2u; }
}

[numthreads(64, 1, 1)]
void stoneStamp(uint3 tid : SV_DispatchThreadID)
{
    if (tid.x >= GroundPad.x) { return; }
    Particle p = Particles[tid.x];
    if (p.alive <= 0.0) { return; }
    GpuProfile prof = Profiles[p.material & 2047u];
    // Magic stone only (obsidian 5, pumice 7), not clumps (6).
    bool stone = (prof.shape > 4.5 && prof.shape < 5.5) || (prof.shape > 6.5 && prof.shape < 7.5);
    if (!stone) { return; }
    float3 local = (p.pos - Origin) / VoxelSize;
    if (any(local < 0.0) || any(local >= Dim)) { return; }
    InterlockedOr(Occupancy[uint3(local)], 2u);
}
)";

		struct alignas(256) StampParams
		{
			float         invWorldToCam[16];
			float         origin[3];
			float         voxelSize;
			std::uint32_t dim;
			std::uint32_t renderWidth;
			std::uint32_t renderHeight;
			std::uint32_t invertedDepth;
			std::uint32_t groundCount;
			std::uint32_t groundPad[3];
			float         ground[8][4];
		};
		static_assert(sizeof(StampParams) == 256);
		static_assert(offsetof(StampParams, ground) == 112);

		struct GroundDisc
		{
			float x, y, z, r;
		};
		struct GroundTrack
		{
			std::uint32_t id;
			float         lastZ;
		};

		template <class T>
		void SafeRelease(T*& a_ptr) noexcept
		{
			if (a_ptr) {
				a_ptr->Release();
				a_ptr = nullptr;
			}
		}

		[[nodiscard]] DXGI_FORMAT DepthSrvFormat(DXGI_FORMAT a_format) noexcept
		{
			switch (a_format) {
			case DXGI_FORMAT_D32_FLOAT:
			case DXGI_FORMAT_R32_TYPELESS:
			case DXGI_FORMAT_R32_FLOAT:
				return DXGI_FORMAT_R32_FLOAT;
			case DXGI_FORMAT_D32_FLOAT_S8X24_UINT:
			case DXGI_FORMAT_R32G8X24_TYPELESS:
				return DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS;
			case DXGI_FORMAT_D24_UNORM_S8_UINT:
			case DXGI_FORMAT_R24G8_TYPELESS:
				return DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
			case DXGI_FORMAT_D16_UNORM:
			case DXGI_FORMAT_R16_TYPELESS:
				return DXGI_FORMAT_R16_UNORM;
			default:
				return DXGI_FORMAT_UNKNOWN;
			}
		}

		bool Invert4x4(const float a_in[4][4], float a_out[4][4]) noexcept
		{
			float m[4][8]{};
			for (int r = 0; r < 4; ++r) {
				for (int c = 0; c < 4; ++c) {
					m[r][c] = a_in[r][c];
				}
				m[r][r + 4] = 1.0f;
			}
			for (int i = 0; i < 4; ++i) {
				int pivot = i;
				float best = std::fabs(m[i][i]);
				for (int r = i + 1; r < 4; ++r) {
					const auto v = std::fabs(m[r][i]);
					if (v > best) {
						best = v;
						pivot = r;
					}
				}
				if (best < 1.0e-12f) {
					return false;
				}
				if (pivot != i) {
					for (int c = 0; c < 8; ++c) {
						std::swap(m[i][c], m[pivot][c]);
					}
				}
				const auto invPivot = 1.0f / m[i][i];
				for (int c = 0; c < 8; ++c) {
					m[i][c] *= invPivot;
				}
				for (int r = 0; r < 4; ++r) {
					if (r == i) {
						continue;
					}
					const auto f = m[r][i];
					for (int c = 0; c < 8; ++c) {
						m[r][c] -= f * m[i][c];
					}
				}
			}
			for (int r = 0; r < 4; ++r) {
				for (int c = 0; c < 4; ++c) {
					a_out[r][c] = m[r][c + 4];
				}
			}
			return true;
		}

		[[nodiscard]] ID3DBlob* CompileStamp(const char* a_entry = "main")
		{
			const auto module = ::LoadLibraryW(L"d3dcompiler_47.dll");
			if (!module) {
				REX::WARN("[Occupancy] d3dcompiler_47.dll not found.");
				return nullptr;
			}
			const auto compile = reinterpret_cast<pD3DCompile>(::GetProcAddress(module, "D3DCompile"));
			if (!compile) {
				::FreeLibrary(module);
				return nullptr;
			}
			ID3DBlob* code{ nullptr };
			ID3DBlob* errors{ nullptr };
			const auto hr = compile(
				kShader, std::strlen(kShader), "OccupancyStamp.hlsl",
				nullptr, nullptr, a_entry, "cs_5_1", 0, 0, &code, &errors);
			if (FAILED(hr)) {
				REX::WARN(
					"[Occupancy] shader compile failed ({:#x}): {}",
					static_cast<std::uint32_t>(hr),
					errors ? static_cast<const char*>(errors->GetBufferPointer()) : "no diagnostic");
			}
			SafeRelease(errors);
			::FreeLibrary(module);
			return SUCCEEDED(hr) ? code : nullptr;
		}

		[[nodiscard]] ID3D12RootSignature* CreateRootSignature(ID3D12Device* a_device)
		{
			D3D12_DESCRIPTOR_RANGE srv{};
			srv.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
			srv.NumDescriptors = 1;
			srv.BaseShaderRegister = 0;
			srv.RegisterSpace = 0;
			srv.OffsetInDescriptorsFromTableStart = 0;

			D3D12_DESCRIPTOR_RANGE uav{};
			uav.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
			uav.NumDescriptors = 1;
			uav.BaseShaderRegister = 0;
			uav.RegisterSpace = 0;
			uav.OffsetInDescriptorsFromTableStart = 0;

			D3D12_ROOT_PARAMETER params[7]{};
			params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
			params[0].Descriptor.ShaderRegister = 0;
			params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

			params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
			params[1].DescriptorTable.NumDescriptorRanges = 1;
			params[1].DescriptorTable.pDescriptorRanges = &srv;
			params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

			params[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
			params[2].DescriptorTable.NumDescriptorRanges = 1;
			params[2].DescriptorTable.pDescriptorRanges = &uav;
			params[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
			params[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
			params[3].Descriptor.ShaderRegister = 1;
			params[3].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
			params[4].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
			params[4].Descriptor.ShaderRegister = 2;
			params[4].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

			D3D12_ROOT_SIGNATURE_DESC desc{};
			params[5].ParameterType=D3D12_ROOT_PARAMETER_TYPE_UAV;
			params[5].Descriptor.ShaderRegister=1;
			params[6].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
			params[6].Constants={1,0,1};
			desc.NumParameters = 7;
			desc.pParameters = params;

			const auto module = ::GetModuleHandleW(L"d3d12.dll");
			const auto serialize = module
			                         ? reinterpret_cast<PFN_D3D12_SERIALIZE_ROOT_SIGNATURE>(
									   ::GetProcAddress(module, "D3D12SerializeRootSignature"))
			                         : nullptr;
			if (!serialize) {
				REX::WARN("[Occupancy] D3D12SerializeRootSignature unavailable.");
				return nullptr;
			}

			ID3DBlob* blob{ nullptr };
			ID3DBlob* errors{ nullptr };
			auto hr = serialize(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &errors);
			if (FAILED(hr)) {
				REX::WARN(
					"[Occupancy] root signature serialise failed ({:#x}): {}",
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
				REX::WARN("[Occupancy] CreateRootSignature failed ({:#x}).", static_cast<std::uint32_t>(hr));
				return nullptr;
			}
			return signature;
		}

		struct State
		{
			ID3D12Device*              device{ nullptr };
			ID3D12RootSignature*       rootSignature{ nullptr };
			ID3D12PipelineState*       pipeline{ nullptr };
			ID3D12PipelineState*       groundPipeline{ nullptr };
			ID3D12PipelineState*       stoneClearPipeline{ nullptr };
			ID3D12PipelineState*       stoneStampPipeline{ nullptr };
			ID3D12Resource*            volume{ nullptr };
			ID3D12Resource*            spare{ nullptr };  // staging for the shift on an origin step
			ID3D12Resource*            cbv{ nullptr };
			ID3D12DescriptorHeap*      shaderHeap{ nullptr };
			ID3D12DescriptorHeap*      cpuHeap{ nullptr };
			D3D12_GPU_DESCRIPTOR_HANDLE srvGpu{};
			D3D12_GPU_DESCRIPTOR_HANDLE uavGpu{};
			D3D12_CPU_DESCRIPTOR_HANDLE srvCpu{};
			D3D12_CPU_DESCRIPTOR_HANDLE uavCpu{};
			D3D12_CPU_DESCRIPTOR_HANDLE uavCpuClear{};
			std::uint32_t              descriptorSize{ 0 };
			void*                      cbvMapped{ nullptr };
			std::uint32_t              dim{ 128 };
			float                      voxelSize{ 0.25f };
			float                      leadFraction{ 0.25f };  // [Occupancy] LeadFraction: share of the width placed ahead of the player
			bool                       invertedDepth{ true };
			float                      origin[3]{ 0, 0, 0 };
			bool                       haveOrigin{ false };
			std::uint64_t              stamps{ 0 };
			bool                       loggedFormat{ false };
			float                      groundRadius{ 1.5f };
		};

		State g_state;
		// The scene depth is already bound for the occupancy pass. Read only
		// sparse depth, never colour. Each pixel carries the request generation.
		constexpr unsigned gridW=256, gridH=144, pixels=gridW*gridH;
		struct SurfaceRequest {
			std::uint64_t id{};
			std::array<float,12> root{};
			std::chrono::steady_clock::time_point time{};
		};
		std::mutex surfaceGate;
		SurfaceRequest requested;
		std::deque<SurfaceSample> completed;
		ID3D12PipelineState* surfacePSO{};
		ID3D12Resource *surfaceOutput{},*surfaceRead{};
		const volatile unsigned* mappedDepth{};
		void initSurface(ID3D12Device* device){
			auto cs=CompileStamp("livingDepth");
			if(!cs)return;
			D3D12_COMPUTE_PIPELINE_STATE_DESC p{};
			p.pRootSignature=g_state.rootSignature;
			p.CS={cs->GetBufferPointer(),cs->GetBufferSize()};
			auto hr=device->CreateComputePipelineState(&p,IID_PPV_ARGS(&surfacePSO));
			SafeRelease(cs);
			if(FAILED(hr))return;
			D3D12_RESOURCE_DESC b{};
			b.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;b.Width=pixels*4;
			b.Height=1;b.DepthOrArraySize=1;b.MipLevels=1;b.SampleDesc.Count=1;
			b.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;b.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
			D3D12_HEAP_PROPERTIES heap{};
			heap.Type=D3D12_HEAP_TYPE_DEFAULT;heap.CreationNodeMask=heap.VisibleNodeMask=1;
			if(FAILED(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&b,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,nullptr,IID_PPV_ARGS(&surfaceOutput))))return;
			heap.Type=D3D12_HEAP_TYPE_READBACK;b.Flags=D3D12_RESOURCE_FLAG_NONE;
			if(FAILED(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&b,D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&surfaceRead))))return;
			void* cpu{};
			if(SUCCEEDED(surfaceRead->Map(0,nullptr,&cpu)))mappedDepth=static_cast<const unsigned*>(cpu);
		}
		void sampleSurface(ID3D12GraphicsCommandList* list,const float (&m)[4][4]){
			if(!mappedDepth)return;
			static SurfaceSample pending;
			static unsigned tag{},age{},probe{};
			if(pending.id){
				// No waits on the game's queue. Ignore old and partial transfers,
				// and never reuse a slot while its generation is incomplete.
				if(++age<3)return;
				std::vector<std::uint16_t> depth(pixels);
				unsigned valid=0;
				for(unsigned i=0;i<pixels;++i){
					const unsigned value=mappedDepth[i];
					if((value>>16)!=tag)return;
					depth[i]=static_cast<std::uint16_t>(value);
					valid+=depth[i]!=0;
				}
				if(pending.id==UINT64_MAX){
					REX::INFO("[LivingSurface] depth probe {} of {} pixels, centre {} mm",valid,pixels,5*depth[pixels/2+gridW/2]);
				}else if(valid){
					pending.depth=std::move(depth);
					std::scoped_lock guard(surfaceGate);
					if(completed.size()>=16)completed.pop_front();
					completed.push_back(std::move(pending));
				}
				pending={};
			}
			SurfaceRequest req;
			{
				std::scoped_lock guard(surfaceGate);
				req=std::exchange(requested,SurfaceRequest{});
			}
			if(req.id){
				if(std::chrono::steady_clock::now()-req.time>std::chrono::milliseconds(60))return;
				// Project rig-local positions into the depth camera's clip x,y,w.
				for(int j=0;j<3;j++){
					const auto& row=m[j==2?3:j];
					for(int col=0;col<4;col++){
						float value=col==3?row[3]:0.f;
						for(int k=0;k<3;k++)value+=row[k]*req.root[col*3+k];
						if(!std::isfinite(value))return;
						pending.clip[j*4+col]=value;
					}
				}
			}else{
				// Bounded startup diagnostic for unbonded test actors.
				if(probe>=12||g_state.stamps<32||g_state.stamps%128!=0)return;
				++probe;req.id=UINT64_MAX;
			}
			pending.id=req.id;age=0;tag=tag%65535+1;
			list->SetPipelineState(surfacePSO);
			list->SetComputeRootUnorderedAccessView(5,surfaceOutput->GetGPUVirtualAddress());
			list->SetComputeRoot32BitConstant(6,tag,0);
			list->Dispatch(gridW/8,gridH/8,1);
			D3D12_RESOURCE_BARRIER barrier{};
			barrier.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
			barrier.Transition={surfaceOutput,0,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_COPY_SOURCE};
			list->ResourceBarrier(1,&barrier);
			list->CopyBufferRegion(surfaceRead,0,surfaceOutput,0,pixels*4);
			std::swap(barrier.Transition.StateBefore,barrier.Transition.StateAfter);
			list->ResourceBarrier(1,&barrier);
			list->SetPipelineState(g_state.pipeline);
		}


		// Main thread only: this frame's submissions and per-actor feet history.
		std::vector<GroundDisc>  g_groundPending;
		std::vector<GroundTrack> g_groundTrack;
		// Handed to the render thread under g_groundMutex.
		std::mutex                g_groundMutex;
		GroundDisc                g_groundActive[8]{};
		std::uint32_t             g_groundActiveCount{ 0 };
		bool                      g_loggedGround{ false };
		std::mutex g_mutex;
		bool g_ready{ false };

		void SnapOrigin(float a_camX, float a_camY, float a_camZ, float a_out[3]) noexcept
		{
			const auto half = 0.5f * static_cast<float>(g_state.dim) * g_state.voxelSize;
			const float raw[3]{ a_camX - half, a_camY - half, a_camZ - half };
			for (int i = 0; i < 3; ++i) {
				a_out[i] = std::floor(raw[i] / g_state.voxelSize) * g_state.voxelSize;
			}
		}

		bool OriginMoved(const float a_next[3]) noexcept
		{
			if (!g_state.haveOrigin) {
				return true;
			}
			const auto step = g_state.voxelSize * 8.0f;
			for (int i = 0; i < 3; ++i) {
				if (std::fabs(a_next[i] - g_state.origin[i]) >= step) {
					return true;
				}
			}
			return false;
		}
	}

	void RequestSurface(std::uint64_t id,const std::array<float,12>& root){
		std::scoped_lock lock(surfaceGate);
		requested={id,root,std::chrono::steady_clock::now()};
	}
	SurfaceSample ReadSurface(std::uint64_t id){
		std::scoped_lock lock(surfaceGate);
		for(auto& sample:completed)if(sample.id==id)return sample;
		return {};
	}
	bool Init(ID3D12Device* a_device)
	{
		const std::scoped_lock lock{ g_mutex };
		if (g_ready) {
			return true;
		}
		if (!a_device) {
			return false;
		}

		const auto ini = SFCF::Ini::FromPluginModule(kIniName);
		if (!ini.GetBool("Occupancy", "Enabled", true)) {
			REX::INFO("[Occupancy] disabled in config; the new collision volume will not run.");
			return false;
		}

		g_state.device = a_device;
		g_state.dim = static_cast<std::uint32_t>(std::clamp(ini.GetUInt("Occupancy", "Dim", 160), 16ull, 256ull));
		g_state.leadFraction = std::clamp(ini.GetFloat("Occupancy", "LeadFraction", 0.25f), 0.0f, 0.45f);
		g_state.voxelSize = ini.GetFloat("Occupancy", "VoxelSize", 0.25f);
		g_state.invertedDepth = ini.GetBool("Occupancy", "InvertedDepth", true);

		g_state.rootSignature = CreateRootSignature(a_device);
		if (!g_state.rootSignature) {
			return false;
		}

		auto* shader = CompileStamp();
		if (!shader) {
			return false;
		}
		D3D12_COMPUTE_PIPELINE_STATE_DESC pso{};
		pso.pRootSignature = g_state.rootSignature;
		pso.CS.pShaderBytecode = shader->GetBufferPointer();
		pso.CS.BytecodeLength = shader->GetBufferSize();
		auto hr = a_device->CreateComputePipelineState(&pso, IID_PPV_ARGS(&g_state.pipeline));
		SafeRelease(shader);
		if (FAILED(hr)) {
			REX::WARN("[Occupancy] CreateComputePipelineState failed ({:#x}).", static_cast<std::uint32_t>(hr));
			return false;
		}
		g_state.groundRadius = ini.GetFloat("Occupancy", "GroundRadius", 1.5f);
		if (auto* groundCs = CompileStamp("ground")) {
			D3D12_COMPUTE_PIPELINE_STATE_DESC gpso{};
			gpso.pRootSignature = g_state.rootSignature;
			gpso.CS.pShaderBytecode = groundCs->GetBufferPointer();
			gpso.CS.BytecodeLength = groundCs->GetBufferSize();
			if (FAILED(a_device->CreateComputePipelineState(&gpso, IID_PPV_ARGS(&g_state.groundPipeline)))) {
				g_state.groundPipeline = nullptr;
				REX::WARN("[Occupancy] ground pass pipeline failed; floors come from depth only.");
			}
			SafeRelease(groundCs);
		}
		for (auto [entry, out] : { std::pair{ "stoneClear", &g_state.stoneClearPipeline },
				 std::pair{ "stoneStamp", &g_state.stoneStampPipeline } }) {
			if (auto* cs = CompileStamp(entry)) {
				D3D12_COMPUTE_PIPELINE_STATE_DESC spso{};
				spso.pRootSignature = g_state.rootSignature;
				spso.CS.pShaderBytecode = cs->GetBufferPointer();
				spso.CS.BytecodeLength = cs->GetBufferSize();
				if (FAILED(a_device->CreateComputePipelineState(&spso, IID_PPV_ARGS(out)))) {
					*out = nullptr;
				}
				SafeRelease(cs);
			}
		}
		if (!g_state.stoneClearPipeline || !g_state.stoneStampPipeline) {
			REX::WARN("[Occupancy] magic-stone pass failed to build; hardened lava will not collide.");
		}

		D3D12_HEAP_PROPERTIES heap{};
		heap.Type = D3D12_HEAP_TYPE_DEFAULT;
		heap.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
		heap.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;
		heap.CreationNodeMask = 1;
		heap.VisibleNodeMask = 1;

		D3D12_RESOURCE_DESC volume{};
		volume.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE3D;
		volume.Width = g_state.dim;
		volume.Height = static_cast<std::uint16_t>(g_state.dim);
		volume.DepthOrArraySize = static_cast<std::uint16_t>(g_state.dim);
		volume.MipLevels = 1;
		volume.Format = DXGI_FORMAT_R32_UINT;
		volume.SampleDesc.Count = 1;
		volume.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
		volume.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
		hr = a_device->CreateCommittedResource(
			&heap, D3D12_HEAP_FLAG_NONE, &volume,
			D3D12_RESOURCE_STATE_UNORDERED_ACCESS, nullptr, IID_PPV_ARGS(&g_state.volume));
		if (FAILED(hr)) {
			REX::WARN("[Occupancy] volume CreateCommittedResource failed ({:#x}).", static_cast<std::uint32_t>(hr));
			return false;
		}
		if (FAILED(a_device->CreateCommittedResource(
				&heap, D3D12_HEAP_FLAG_NONE, &volume,
				D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&g_state.spare)))) {
			g_state.spare = nullptr;
			REX::WARN("[Occupancy] no staging volume; an origin step will wipe remembered geometry.");
		}

		D3D12_HEAP_PROPERTIES upload{};
		upload.Type = D3D12_HEAP_TYPE_UPLOAD;
		upload.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
		upload.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;
		upload.CreationNodeMask = 1;
		upload.VisibleNodeMask = 1;

		D3D12_RESOURCE_DESC cbvDesc{};
		cbvDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
		cbvDesc.Width = sizeof(StampParams) * 2;
		cbvDesc.Height = 1;
		cbvDesc.DepthOrArraySize = 1;
		cbvDesc.MipLevels = 1;
		cbvDesc.SampleDesc.Count = 1;
		cbvDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
		hr = a_device->CreateCommittedResource(
			&upload, D3D12_HEAP_FLAG_NONE, &cbvDesc,
			D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&g_state.cbv));
		if (FAILED(hr)) {
			REX::WARN("[Occupancy] CBV CreateCommittedResource failed ({:#x}).", static_cast<std::uint32_t>(hr));
			return false;
		}
		const D3D12_RANGE noRead{ 0, 0 };
		hr = g_state.cbv->Map(0, &noRead, &g_state.cbvMapped);
		if (FAILED(hr) || !g_state.cbvMapped) {
			REX::WARN("[Occupancy] CBV Map failed ({:#x}).", static_cast<std::uint32_t>(hr));
			return false;
		}

		D3D12_DESCRIPTOR_HEAP_DESC shaderHeap{};
		shaderHeap.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
		shaderHeap.NumDescriptors = 2;
		shaderHeap.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
		hr = a_device->CreateDescriptorHeap(&shaderHeap, IID_PPV_ARGS(&g_state.shaderHeap));
		if (FAILED(hr)) {
			REX::WARN("[Occupancy] shader descriptor heap failed ({:#x}).", static_cast<std::uint32_t>(hr));
			return false;
		}

		D3D12_DESCRIPTOR_HEAP_DESC cpuHeap{};
		cpuHeap.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
		cpuHeap.NumDescriptors = 1;
		hr = a_device->CreateDescriptorHeap(&cpuHeap, IID_PPV_ARGS(&g_state.cpuHeap));
		if (FAILED(hr)) {
			REX::WARN("[Occupancy] CPU descriptor heap failed ({:#x}).", static_cast<std::uint32_t>(hr));
			return false;
		}

		g_state.descriptorSize = a_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
		g_state.srvCpu = g_state.shaderHeap->GetCPUDescriptorHandleForHeapStart();
		g_state.uavCpu = g_state.srvCpu;
		g_state.uavCpu.ptr += g_state.descriptorSize;
		g_state.srvGpu = g_state.shaderHeap->GetGPUDescriptorHandleForHeapStart();
		g_state.uavGpu = g_state.srvGpu;
		g_state.uavGpu.ptr += g_state.descriptorSize;
		g_state.uavCpuClear = g_state.cpuHeap->GetCPUDescriptorHandleForHeapStart();

		D3D12_UNORDERED_ACCESS_VIEW_DESC uav{};
		uav.Format = DXGI_FORMAT_R32_UINT;
		uav.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE3D;
		uav.Texture3D.MipSlice = 0;
		uav.Texture3D.FirstWSlice = 0;
		uav.Texture3D.WSize = g_state.dim;
		a_device->CreateUnorderedAccessView(g_state.volume, nullptr, &uav, g_state.uavCpu);
		a_device->CreateUnorderedAccessView(g_state.volume, nullptr, &uav, g_state.uavCpuClear);

		initSurface(a_device);
		g_ready = true;
		REX::INFO(
			"[Occupancy] NEW collision volume ready: {}³ cells, voxel {}, extent {:.1f} units. "
			"This is not the game's water pass.",
			g_state.dim,
			g_state.voxelSize,
			static_cast<float>(g_state.dim) * g_state.voxelSize);
		return true;
	}

	void AddActorGround(std::uint32_t a_formID, float a_x, float a_y, float a_feetZ, float a_radius) noexcept
	{
		if (!g_ready || a_formID == 0) {
			return;
		}
		const float radius = a_radius > 0.0f ? a_radius : g_state.groundRadius;
		for (auto& t : g_groundTrack) {
			if (t.id != a_formID) {
				continue;
			}
			const bool steady = std::fabs(a_feetZ - t.lastZ) < 0.05f;
			t.lastZ = a_feetZ;
			if (steady && g_groundPending.size() < 8) {
				for (const auto& d : g_groundPending) {
					if (std::fabs(d.x - a_x) < 0.05f && std::fabs(d.y - a_y) < 0.05f) {
						return;
					}
				}
				g_groundPending.push_back({ a_x, a_y, a_feetZ, radius });
			}
			return;
		}
		if (g_groundTrack.size() >= 64) {
			g_groundTrack.erase(g_groundTrack.begin());
		}
		g_groundTrack.push_back({ a_formID, a_feetZ });
	}

	void PublishGround() noexcept
	{
		{
			const std::scoped_lock groundLock{ g_groundMutex };
			g_groundActiveCount = static_cast<std::uint32_t>(std::min<std::size_t>(g_groundPending.size(), 8));
			for (std::uint32_t i = 0; i < g_groundActiveCount; ++i) {
				g_groundActive[i] = g_groundPending[i];
			}
		}
		g_groundPending.clear();
	}

	bool Ready() noexcept
	{
		return g_ready;
	}

	ID3D12Resource* Volume() noexcept
	{
		return g_state.volume;
	}

	void GetWorld(float a_origin[3], float& a_voxelSize, std::uint32_t& a_dim) noexcept
	{
		const std::scoped_lock lock{ g_mutex };
		a_origin[0] = g_state.origin[0];
		a_origin[1] = g_state.origin[1];
		a_origin[2] = g_state.origin[2];
		a_voxelSize = g_state.voxelSize;
		a_dim = g_state.dim;
	}

	void Stamp(const DepthHook::Frame& a_frame)
	{
		if (!g_ready || !a_frame.depthResource || !a_frame.commandList) {
			return;
		}
		if (a_frame.renderWidth == 0 || a_frame.renderHeight == 0) {
			return;
		}

		auto* root = RE::Main::GetWorldRoot();
		auto* camera = (root && root->camera) ? root->camera.get() : nullptr;
		if (!camera) {
			return;
		}

		float inv[4][4]{};
		if (!Invert4x4(camera->worldToCam, inv)) {
			if (a_frame.dispatchCount <= 3) {
				REX::WARN("[Occupancy] worldToCam invert failed; skipping stamp.");
			}
			return;
		}

		const auto cam = camera->world.translate;
		// Lead the volume the way the player faces. Centred on the camera it
		// reached only half its width ahead (16 m at Dim 128), so liquid that
		// landed farther out in plain view (a Gravity Well residue 25 m ahead)
		// had no floor and fell forever. Player yaw, not the camera matrix:
		// NiCamera's forward axis is not verified on this version.
		float lead[2]{ 0.0f, 0.0f };
		if (g_state.leadFraction > 0.0f) {
			if (auto* player = RE::PlayerCharacter::GetSingleton()) {
				const float yaw = player->GetAngleZ();
				const float dist = g_state.leadFraction * static_cast<float>(g_state.dim) * g_state.voxelSize;
				lead[0] = std::sin(yaw) * dist;
				lead[1] = std::cos(yaw) * dist;
			}
		}
		float origin[3]{};
		SnapOrigin(cam.x + lead[0], cam.y + lead[1], cam.z, origin);

		auto* depth = static_cast<ID3D12Resource*>(a_frame.depthResource);
		D3D12_RESOURCE_DESC depthDesc = depth->GetDesc();
		const auto srvFormat = DepthSrvFormat(depthDesc.Format);
		if (srvFormat == DXGI_FORMAT_UNKNOWN) {
			if (!g_state.loggedFormat) {
				REX::WARN(
					"[Occupancy] unsupported depth format {} — cannot create SRV.",
					static_cast<unsigned>(depthDesc.Format));
				g_state.loggedFormat = true;
			}
			return;
		}

		ID3D12GraphicsCommandList* list{ nullptr };
		if (FAILED(static_cast<IUnknown*>(a_frame.commandList)
		               ->QueryInterface(IID_PPV_ARGS(&list))) ||
		    !list) {
			if (a_frame.dispatchCount <= 3) {
				REX::WARN("[Occupancy] command list QueryInterface failed.");
			}
			return;
		}

		const std::scoped_lock lock{ g_mutex };
		if (!g_ready) {
			list->Release();
			return;
		}

		D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
		srv.Format = srvFormat;
		srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
		srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
		srv.Texture2D.MipLevels = 1;
		g_state.device->CreateShaderResourceView(depth, &srv, g_state.srvCpu);

		if (OriginMoved(origin)) {
			// The volume used to be wiped on every 2 m origin step, so liquid
			// pooled on a floor the camera saw earlier fell through as soon as
			// the player walked (flood test: 23.6k -> 11.4k particles). Now the
			// overlapping part is copied out at its new offset, the volume is
			// cleared, and the part is copied back: remembered geometry stays.
			int  d[3]{};
			bool shift = g_state.haveOrigin && g_state.spare;
			for (int i = 0; i < 3 && shift; ++i) {
				d[i] = static_cast<int>(std::lround((origin[i] - g_state.origin[i]) / g_state.voxelSize));
				if (std::abs(d[i]) >= static_cast<int>(g_state.dim)) {
					shift = false;
				}
			}
			const int dim = static_cast<int>(g_state.dim);
			D3D12_BOX box{};  // overlap, in old-volume voxels
			UINT      dst[3]{};
			if (shift) {
				const int lo[3]{ std::max(0, d[0]), std::max(0, d[1]), std::max(0, d[2]) };
				const int hi[3]{ std::min(dim, dim + d[0]), std::min(dim, dim + d[1]), std::min(dim, dim + d[2]) };
				box = D3D12_BOX{ static_cast<UINT>(lo[0]), static_cast<UINT>(lo[1]), static_cast<UINT>(lo[2]),
					static_cast<UINT>(hi[0]), static_cast<UINT>(hi[1]), static_cast<UINT>(hi[2]) };
				for (int i = 0; i < 3; ++i) {
					dst[i] = static_cast<UINT>(lo[i] - d[i]);
				}
			}
			auto transition = [&](ID3D12Resource* a_res, D3D12_RESOURCE_STATES a_from, D3D12_RESOURCE_STATES a_to) {
				D3D12_RESOURCE_BARRIER b{};
				b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
				b.Transition.pResource = a_res;
				b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
				b.Transition.StateBefore = a_from;
				b.Transition.StateAfter = a_to;
				list->ResourceBarrier(1, &b);
			};
			D3D12_TEXTURE_COPY_LOCATION vol{};
			vol.pResource = g_state.volume;
			vol.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
			D3D12_TEXTURE_COPY_LOCATION spare{};
			spare.pResource = g_state.spare;
			spare.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
			if (shift) {
				transition(g_state.volume, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE);
				list->CopyTextureRegion(&spare, dst[0], dst[1], dst[2], &vol, &box);
				transition(g_state.volume, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
			}
			const std::uint32_t zeros[4]{};
			list->ClearUnorderedAccessViewUint(
				g_state.uavGpu, g_state.uavCpuClear, g_state.volume, zeros, 0, nullptr);
			if (shift) {
				D3D12_RESOURCE_BARRIER uav{};
				uav.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
				uav.UAV.pResource = g_state.volume;
				list->ResourceBarrier(1, &uav);
				const D3D12_BOX back{ dst[0], dst[1], dst[2],
					dst[0] + (box.right - box.left), dst[1] + (box.bottom - box.top), dst[2] + (box.back - box.front) };
				transition(g_state.volume, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_DEST);
				transition(g_state.spare, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_COPY_SOURCE);
				list->CopyTextureRegion(&vol, dst[0], dst[1], dst[2], &spare, &back);
				transition(g_state.spare, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
				transition(g_state.volume, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
				static int s_shiftLogs = 0;
				if (s_shiftLogs++ < 5) {
					REX::INFO("[Occupancy] origin step ({},{},{}) voxels: kept the overlapping geometry.", d[0], d[1], d[2]);
				}
			}
			std::memcpy(g_state.origin, origin, sizeof(origin));
			g_state.haveOrigin = true;
		}

		StampParams params{};
		std::memcpy(params.invWorldToCam, inv, sizeof(inv));
		std::memcpy(params.origin, g_state.origin, sizeof(params.origin));
		params.voxelSize = g_state.voxelSize;
		params.dim = g_state.dim;
		params.renderWidth = a_frame.renderWidth;
		params.renderHeight = a_frame.renderHeight;
		params.invertedDepth = g_state.invertedDepth ? 1u : 0u;
		{
			const std::scoped_lock groundLock{ g_groundMutex };
			params.groundCount = g_state.groundPipeline ? g_groundActiveCount : 0u;
			{
				Particles::StoneInputs in{};
				params.groundPad[0] = Particles::GetStoneInputs(in) ? in.live : 0u;
			}
			for (std::uint32_t i = 0; i < params.groundCount; ++i) {
				params.ground[i][0] = g_groundActive[i].x;
				params.ground[i][1] = g_groundActive[i].y;
				params.ground[i][2] = g_groundActive[i].z;
				params.ground[i][3] = g_groundActive[i].r;
			}
		}

		const auto slot = static_cast<std::uint32_t>(g_state.stamps & 1u);
		auto* mapped = static_cast<std::byte*>(g_state.cbvMapped) + slot * sizeof(StampParams);
		std::memcpy(mapped, &params, sizeof(params));
		const auto cbvGpu = g_state.cbv->GetGPUVirtualAddress() + slot * sizeof(StampParams);

		ID3D12DescriptorHeap* heaps[]{ g_state.shaderHeap };
		list->SetComputeRootSignature(g_state.rootSignature);
		list->SetPipelineState(g_state.pipeline);
		list->SetDescriptorHeaps(1, heaps);
		list->SetComputeRootConstantBufferView(0, cbvGpu);
		list->SetComputeRootDescriptorTable(1, g_state.srvGpu);
		list->SetComputeRootDescriptorTable(2, g_state.uavGpu);
		sampleSurface(list,camera->worldToCam);
		list->Dispatch((a_frame.renderWidth + 7) / 8, (a_frame.renderHeight + 7) / 8, 1);
		if (params.groundCount > 0) {
			D3D12_RESOURCE_BARRIER uavBarrier{};
			uavBarrier.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
			uavBarrier.UAV.pResource = g_state.volume;
			list->ResourceBarrier(1, &uavBarrier);
			list->SetPipelineState(g_state.groundPipeline);
			list->Dispatch((g_state.dim + 7) / 8, (g_state.dim + 7) / 8, params.groundCount);
			(void)0;
			if (!g_loggedGround) {
				g_loggedGround = true;
				REX::INFO(
					"[Occupancy] ground discs on: {} this frame, first at ({:.2f},{:.2f}) feet z {:.2f} radius {:.2f}.",
					params.groundCount, params.ground[0][0], params.ground[0][1], params.ground[0][2], params.ground[0][3]);
			}
		}

		// Magic stone: clear bit 2, then stamp it from hardened sheets.
		{
			Particles::StoneInputs in{};
			if (g_state.stoneClearPipeline && g_state.stoneStampPipeline && Particles::GetStoneInputs(in)) {
				D3D12_RESOURCE_BARRIER uav{};
				uav.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
				uav.UAV.pResource = g_state.volume;
				list->ResourceBarrier(1, &uav);
				list->SetPipelineState(g_state.stoneClearPipeline);
				list->Dispatch((g_state.dim + 3) / 4, (g_state.dim + 3) / 4, (g_state.dim + 3) / 4);
				list->ResourceBarrier(1, &uav);
				D3D12_RESOURCE_BARRIER toSrv{};
				toSrv.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
				toSrv.Transition.pResource = in.particles;
				toSrv.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
				toSrv.Transition.StateBefore = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
				toSrv.Transition.StateAfter = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
				list->ResourceBarrier(1, &toSrv);
				list->SetComputeRootShaderResourceView(3, in.particles->GetGPUVirtualAddress());
				list->SetComputeRootShaderResourceView(4, in.profiles->GetGPUVirtualAddress());
				list->SetPipelineState(g_state.stoneStampPipeline);
				list->Dispatch((in.live + 63) / 64, 1, 1);
				std::swap(toSrv.Transition.StateBefore, toSrv.Transition.StateAfter);
				list->ResourceBarrier(1, &toSrv);
			}
		}

		++g_state.stamps;
		if (g_state.stamps <= 3) {
			REX::INFO(
				"[Occupancy] stamp #{} depth={} fmt={} {}x{} cam=({:.2f},{:.2f},{:.2f}) "
				"origin=({:.2f},{:.2f},{:.2f}) near={} far={} fovV={}",
				g_state.stamps,
				static_cast<const void*>(depth),
				static_cast<unsigned>(depthDesc.Format),
				a_frame.renderWidth,
				a_frame.renderHeight,
				cam.x, cam.y, cam.z,
				g_state.origin[0], g_state.origin[1], g_state.origin[2],
				a_frame.cameraNear,
				a_frame.cameraFar,
				a_frame.cameraFovVertical);
		}
		static int s_projLogs = 0;
		if (s_projLogs < 3 && (std::fabs(cam.x) + std::fabs(cam.y) + std::fabs(cam.z)) > 0.5f) {
			++s_projLogs;
			REX::INFO("[Occupancy] in-world stamp, cam=({:.2f},{:.2f},{:.2f})", cam.x, cam.y, cam.z);
			// Does worldToCam map this frame's world to clip space? A point
			// the camera looks at should land near ndc (0,0) with w > 0; the
			// player's feet below and in front. Wrong layout or a camera-
			// relative matrix shows up here as nonsense.
			const auto& m = camera->worldToCam;
			auto project = [&](float x, float y, float z, const char* what) {
				const float cx = m[0][0] * x + m[0][1] * y + m[0][2] * z + m[0][3];
				const float cy = m[1][0] * x + m[1][1] * y + m[1][2] * z + m[1][3];
				const float cz = m[2][0] * x + m[2][1] * y + m[2][2] * z + m[2][3];
				const float cw = m[3][0] * x + m[3][1] * y + m[3][2] * z + m[3][3];
				const float iw = std::fabs(cw) > 1e-6f ? 1.0f / cw : 0.0f;
				REX::INFO(
					"[Occupancy]   {} ({:.2f},{:.2f},{:.2f}) -> clip w {:.3f} ndc ({:.3f},{:.3f},{:.5f})", what, x, y, z, cw,
					cx * iw, cy * iw, cz * iw);
			};
			REX::INFO(
				"[Occupancy]   worldToCam [{:.3f} {:.3f} {:.3f} {:.3f}] [{:.3f} {:.3f} {:.3f} {:.3f}] [{:.3f} {:.3f} {:.3f} {:.3f}] [{:.3f} {:.3f} {:.3f} {:.3f}]",
				m[0][0], m[0][1], m[0][2], m[0][3], m[1][0], m[1][1], m[1][2], m[1][3], m[2][0], m[2][1], m[2][2],
				m[2][3], m[3][0], m[3][1], m[3][2], m[3][3]);
			const auto& r = camera->world.rotate;
			for (int axis = 0; axis < 3; ++axis) {
				char what[32];
				std::snprintf(what, sizeof(what), "cam+3*rot col %d", axis);
				project(cam.x + 3.0f * (&r.entry[0].x)[axis], cam.y + 3.0f * (&r.entry[1].x)[axis], cam.z + 3.0f * (&r.entry[2].x)[axis], what);
			}
			project(cam.x, cam.y, cam.z - 1.6f, "below the camera 1.6 m");
		}

		list->Release();
	}
}
