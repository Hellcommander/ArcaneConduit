#include "ParticleSim.h"
#include "RiftLens.h"
#include "../../ArcaneConduit/src/RiftTransform.h"
#include "../../ArcaneConduit/src/RiftVisuals.h"
#include "../../ArcaneConduit/src/WeaveVisual.h"

#include "DepthHook.h"
#include "EmitQueue.h"
#include "GpuAccel.h"
#include "MaterialCatalog.h"
#include "OccupancyVolume.h"
#include "../../ArcaneConduit/src/PlanetContext.h"
#include "Util/Dred.h"
#include "Util/Ini.h"
#include "Util/Jobs.h"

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

#include <chrono>
#include <mutex>
#include <unordered_map>
#include <vector>
#include <algorithm>
#include <bit>
#include <bitset>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <utility>
#include <string>
#include <cstring>
#include <format>
#include <mutex>
#include <string_view>
#include <vector>

namespace FLP::Particles
{
	namespace
	{
		// The game's gravity where the player is, in g (1.0 = Earth; 0 in zero-g).
		// Read on the game thread in PublishActors and used by the GPU step, so
		// liquid falls slower on a light moon and floats in zero-g.
		std::atomic<float> g_gravityScale{ 1.0f };
	}

	void StoreAbsorbTotals(const std::uint32_t* a_counts) noexcept;  // defined with the absorber state

	namespace
	{
		constexpr auto kIniName = "FluidProbe.ini"sv;

		struct GpuParticle
		{
			float         px, py, pz;
			std::uint32_t material;
			float         vx, vy, vz;
			float         alive;
		};

		struct alignas(256) SimParams
		{
			float         origin[3];
			float         voxelSize;
			std::uint32_t dim;
			std::uint32_t liveCount;
			std::uint32_t incomingCount;
			std::uint32_t capacity;
			float         dt;
			float         gravity;
			float         bounce;
			float         kernelRadius;
			float         restDensity;
			float         pressure;
			float         viscScale;
			float         tensionScale;
			std::uint32_t hashSize;
			std::uint32_t sphEnabled;
			std::uint32_t splatWidth;
			std::uint32_t splatHeight;
			float         cameraNear;
			float         cameraFar;
			float         cameraFov;
			float         invertedDepth;
			float         worldToCam[16];
			float         splatRadius;
			std::uint32_t reactEnabled;
			std::uint32_t frame;
			std::uint32_t gridDim;
			float         lifetime;
			float         vortexX;
			float         vortexY;
			float         vortexZ;
			float         vortexRadius;
			float         vortexPull;
			float         vortexSpin;
			float         vortexLift;
			float         vortexOn;
			float         cullX;
			float         cullY;
			float         cullZ;
			float         cullRadiusSq;
			std::uint32_t cullMaterial;
			std::uint32_t surfaceOn;  // liquids drawn by the surface passes, not as beads
			float         pad[5];
		};
		static_assert(sizeof(SimParams) == 256);

		struct alignas(256) SurfaceParams
		{
			float         worldToCam[16];
			float         invWorldToCam[16];
			float         camPos[3];
			float         radius;
			std::uint32_t width;
			std::uint32_t height;
			std::uint32_t renderWidth;
			std::uint32_t renderHeight;
			std::uint32_t liveCount;
			float         invertedDepth;
			float         blurWorld;
			std::uint32_t frame;
			float         pixelsPerMetre;
			float         zNear;
			float         pad[2];
		};
		static_assert(sizeof(SurfaceParams) == 256);

		bool Invert4x4(const float a_m[16], float a_out[16]) noexcept
		{
			const float* m = a_m;
			float inv[16];
			inv[0] = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] + m[9] * m[7] * m[14] + m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
			inv[4] = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] - m[8] * m[7] * m[14] - m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
			inv[8] = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] + m[8] * m[7] * m[13] + m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
			inv[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] - m[8] * m[6] * m[13] - m[12] * m[5] * m[10] + m[12] * m[6] * m[9];
			inv[1] = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] - m[9] * m[3] * m[14] - m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
			inv[5] = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] + m[8] * m[3] * m[14] + m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
			inv[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] - m[8] * m[3] * m[13] - m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
			inv[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] + m[8] * m[2] * m[13] + m[12] * m[1] * m[10] - m[12] * m[2] * m[9];
			inv[2] = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] - m[5] * m[2] * m[15] + m[5] * m[3] * m[14] + m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
			inv[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] - m[4] * m[3] * m[14] - m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
			inv[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] + m[4] * m[3] * m[13] + m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
			inv[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] - m[4] * m[2] * m[13] - m[12] * m[1] * m[6] + m[12] * m[2] * m[5];
			inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] - m[5] * m[3] * m[10] - m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
			inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] + m[4] * m[3] * m[10] + m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
			inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] - m[4] * m[3] * m[9] - m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
			inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] + m[4] * m[2] * m[9] + m[8] * m[1] * m[6] - m[8] * m[2] * m[5];
			const float det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
			if (std::fabs(det) < 1e-12f) {
				return false;
			}
			for (int i = 0; i < 16; ++i) {
				a_out[i] = inv[i] / det;
			}
			return true;
		}
		static_assert(sizeof(Catalog::GpuProfile) == 80);
		static_assert(Catalog::kMaxSlots == 2048);

		constexpr std::uint32_t kHashSize = 65536;
		constexpr std::uint32_t kGridDim = 32;
		constexpr std::uint32_t kGridCells = kGridDim * kGridDim * kGridDim;
		constexpr std::uint32_t kReadbackSlots = 3;

		constexpr auto kSpawnShader = R"(
struct Particle
{
    float3 pos;
    uint   material;
    float3 vel;
    float  alive;
};

cbuffer SimParams : register(b0)
{
    float3 Origin;
    float  VoxelSize;
    uint   Dim;
    uint   LiveCount;
    uint   IncomingCount;
    uint   Capacity;
    float  Dt;
    float  Gravity;
    float  Bounce;
    float  Pad;
};

StructuredBuffer<Particle> Incoming : register(t0);
RWStructuredBuffer<Particle> Particles : register(u0);
RWStructuredBuffer<uint> Counter : register(u1);

[numthreads(64, 1, 1)]
void main(uint3 tid : SV_DispatchThreadID)
{
    if (tid.x >= IncomingCount) {
        return;
    }
    uint slot;
    InterlockedAdd(Counter[0], 1, slot);
    if (slot >= Capacity) {
        return;
    }
    Particles[slot] = Incoming[tid.x];
}
)";

		constexpr auto kIntegrateShader = R"(
struct Particle
{
    float3 pos;
    uint   material;
    float3 vel;
    float  alive;
};

cbuffer SimParams : register(b0)
{
    float3 Origin;
    float  VoxelSize;
    uint   Dim;
    uint   LiveCount;
    uint   IncomingCount;
    uint   Capacity;
    float  Dt;
    float  Gravity;
    float  Bounce;
    float  KernelRadius;
    float  RestDensity;
    float  Pressure;
    float  ViscScale;
    float  TensionScale;
    uint   HashSize;
    uint   SphEnabled;
    uint   SplatWidth;
    uint   SplatHeight;
    float  CameraNear;
    float  CameraFar;
    float  CameraFov;
    float  InvertedDepth;
    float4x4 WorldToCam;
    float  SplatRadius;
    uint   ReactEnabled;
    uint   Frame;
    uint   GridDim;
    float  Lifetime;
    float  VortexX;
    float  VortexY;
    float  VortexZ;
    float  VortexRadius;
    float  VortexPull;
    float  VortexSpin;
    float  VortexLift;
    float  VortexOn;
    float  CullX;
    float  CullY;
    float  CullZ;
    float  CullRadiusSq;
    uint   CullMaterial;
};

struct GpuProfile {
    float gravMul, bounceMul, slide, air;
    float density, viscosity, tension, kind;
    float r, g, b, a;
    float grain, shape, pad0, pad1;
    float4 flame;  // rgb = emission tint x strength, w = flame temperature C (0 = does not burn)
};

struct HydroForce {
    float3 pos;
    float  radius;
    float3 dir;
    float  strength;
    uint   kind;
    float  tempC;
    float  pad0;
    float  pad1;
};

Texture3D<uint> Occupancy : register(t0);
StructuredBuffer<GpuProfile> Profiles : register(t1);
StructuredBuffer<HydroForce> Hydro : register(t2);
RWStructuredBuffer<Particle> Particles : register(u0);
// Absorbers (kind 7): cumulative counters per absorber id, [total, mat0..mat4].
RWStructuredBuffer<uint> AbsorbCounts : register(u1);

// Return the permitted displacement up to the first occupied face.
// The caller limits each substep to less than half a voxel.
float Travel(float3 dest, float axisEnd, float origin, float delta)
{
    float3 cell = (dest - Origin) / VoxelSize;
    float result = delta;
    if (all(cell >= 0.0) && all(cell < float(Dim)) && Occupancy[uint3(cell)] != 0) {
        float face = floor((axisEnd - origin) / VoxelSize) + (delta < 0.0 ? 1.002 : -0.002);
        float allowed = origin + face * VoxelSize - (axisEnd - delta);
        result = clamp(allowed, min(delta, 0.0), max(delta, 0.0));
    }
    return result;
}

// Estimate downhill only on a supported one-cell descent. A wall,
// missing occupancy data or a sheer drop alone must not pull water.
float DownStep(int3 floorCell, int3 side)
{
    int3 edge = floorCell + side;
    int3 lower = edge - int3(0, 0, 1);
    float descent = 0.0;
    if (all(lower >= 0) && all(edge < int(Dim)) && edge.z + 1 < int(Dim)) {
        if (Occupancy[edge] == 0 && Occupancy[edge + int3(0, 0, 1)] == 0 && Occupancy[lower] != 0) {
            descent = 1.0;
        }
    }
    return descent;
}

// Sweep each axis separately. A floor only cancels downward motion, so
// pressure can still push the pool across the floor or over a ledge.
void MoveLiquid(inout Particle p, GpuProfile prof)
{
    float3 start = p.pos;
    float g = Gravity * (prof.gravMul > 0.0 ? 1.0 : prof.gravMul);
    float3 delta = p.vel * Dt;
    delta.z += 0.5 * g * Dt * Dt;
    p.vel.z += g * Dt;
    float span = max(abs(delta.x), max(abs(delta.y), abs(delta.z)));
    uint steps = (uint)clamp(ceil(span / (VoxelSize * 0.45)), 1.0, 24.0);
    float3 stepV = delta / float(steps);
    bool grounded = false;
    [loop]
    for (uint k = 0; k < steps; ++k) {
        if (stepV.x != 0.0) {
            float3 dest = p.pos;
            dest.x += stepV.x;
            float travel = Travel(dest, dest.x, Origin.x, stepV.x);
            p.pos.x += travel;
            if (travel != stepV.x) {
                stepV.x = 0.0;
                p.vel.x = 0.0;
            }
        }
        if (stepV.y != 0.0) {
            float3 dest = p.pos;
            dest.y += stepV.y;
            float travel = Travel(dest, dest.y, Origin.y, stepV.y);
            p.pos.y += travel;
            if (travel != stepV.y) {
                stepV.y = 0.0;
                p.vel.y = 0.0;
            }
        }
        if (stepV.z != 0.0) {
            float3 dest = p.pos;
            dest.z += stepV.z;
            float travel = Travel(dest, dest.z, Origin.z, stepV.z);
            p.pos.z += travel;
            if (travel != stepV.z) {
                grounded = stepV.z < 0.0;
                stepV.z = 0.0;
                p.vel.z = 0.0;
            }
        }
    }
    float3 local = (p.pos - Origin) / VoxelSize;
    if (any(local < -2.0) || any(local > float(Dim) + 2.0)) {
        if (local.z < -2.0 && p.alive < 1.0e6) { p.alive = 0.0; }
        else { p.pos = start; p.vel = 0.0; }
        return;
    }
    if (grounded) {
        int3 below = int3(floor(local)) - int3(0, 0, 1);
        int3 ex = int3(1, 0, 0), ey = int3(0, 1, 0);
        float2 slope = float2(DownStep(below, ex) - DownStep(below, -ex),
                              DownStep(below, ey) - DownStep(below, -ey));
        p.vel.xy += slope * (-g * Dt / (1.0 + dot(slope, slope)));
        float visc = saturate(prof.viscosity);
        p.vel.xy *= exp(-(1.8 + 14.0 * visc * visc) * Dt);
        if (dot(slope, slope) == 0.0 && dot(p.vel.xy, p.vel.xy) < 0.000025) { p.vel.xy = 0.0; }
    } else {
        p.vel.xy *= pow(clamp(prof.air, 0.01, 1.0), Dt * 60.0);
    }
}

[numthreads(64, 1, 1)]
void main(uint3 tid : SV_DispatchThreadID)
{
    if (tid.x >= LiveCount) {
        return;
    }
    Particle p = Particles[tid.x];
    if (p.alive <= 0.0) {
        return;
    }

    uint mid = p.material & 2047u;  // bit 31 = magic-born flag
    GpuProfile prof = Profiles[mid];
    float gravMul = prof.gravMul;
    float bounceMul = prof.bounceMul;
    float slide = prof.slide;
    float air = prof.air;
            if (VortexOn > 0.5 && VortexRadius > 1.0) {
                float3 toC = float3(VortexX, VortexY, VortexZ) - p.pos;
                float dist = length(toC.xy);
                float dz = abs(toC.z);
                if (dist < VortexRadius && dz < VortexRadius * 1.6 && dist > 0.01) {
                    float3 radial = float3(toC.x, toC.y, 0.0) / dist;
                    float lin = 1.0 - dist / VortexRadius;
                    float core = max(VortexRadius * 0.12, 8.0);
                    float inv = clamp(VortexRadius / max(dist, core), 0.5, 3.0);
                    float boost = 1.0;
                    if (prof.kind > 1.5 && prof.kind < 2.5) {
                        boost = 1.85;
                    } else if (prof.kind < 0.5) {
                        boost = 1.35;
                    } else if (prof.kind > 0.5 && prof.kind < 1.5) {
                        boost = 0.12;
                    }
                    p.vel += radial * (VortexPull * lin * Dt * boost);
                    float3 tang = cross(float3(0, 0, 1), radial);
                    float tlen = length(tang);
                    if (tlen > 0.001) {
                        p.vel += (tang / tlen) * (VortexSpin * inv * Dt * boost);
                    }
                    p.vel.z += VortexLift * lin * Dt * boost;
                    float n = frac(sin(dot(p.pos, float3(12.9898, 78.233, 45.164)) + float(Frame) * 0.13) * 43758.5453);
                    p.vel += (n * 2.0 - 1.0) * 0.10 * VortexSpin * Dt * boost;
                }
            }
            [loop]
            for (uint hi = 0; hi < 8; ++hi) {
                HydroForce hf = Hydro[hi];
                if (hf.kind == 0 || hf.radius < 1.0) {
                    continue;
                }
                float3 toC = float3(hf.pos.x, hf.pos.y, hf.pos.z) - p.pos;
                float dist = length(toC);
                if (dist > hf.radius) {
                    continue;
                }
                float lin = 1.0 - dist / max(hf.radius, 1.0);
                float boost = 1.0;
                if (prof.kind > 1.5 && prof.kind < 2.5) {
                    boost = 1.85;
                } else if (prof.kind < 0.5) {
                    boost = 1.35;
                } else if (prof.kind > 0.5 && prof.kind < 1.5) {
                    boost = 0.12;
                }
                float3 hdir = hf.dir;
                float hlen = length(hdir);
                if (hlen > 0.001) {
                    hdir /= hlen;
                }
                if (hf.kind == 1) {
                    p.vel += hdir * (hf.strength * lin * Dt * boost);
                } else if (hf.kind == 2) {
                    p.vel += hdir * (hf.strength * lin * Dt * boost);
                    p.vel.z += hf.strength * 0.12 * lin * Dt * boost;
                } else if (hf.kind == 3) {
                    if (dist > 0.01) {
                        p.vel -= (toC / dist) * (hf.strength * lin * Dt * boost);
                    }
                } else if (hf.kind == 5) {
                    float dist2 = length(toC.xy);
                    float dz = abs(toC.z);
                    if (dist2 < hf.radius && dz < hf.radius * 1.6 && dist2 > 0.01) {
                        float3 radial = float3(toC.x, toC.y, 0.0) / dist2;
                        float core = max(hf.radius * 0.12, 8.0);
                        float inv = clamp(hf.radius / max(dist2, core), 0.5, 3.0);
                        p.vel += radial * (hf.strength * lin * Dt * boost);
                        float3 tang = cross(float3(0, 0, 1), radial);
                        float tlen = length(tang);
                        if (tlen > 0.001) {
                            p.vel += (tang / tlen) * (hf.dir.x * inv * Dt * boost);
                        }
                        p.vel.z += hf.dir.z * lin * Dt * boost;
                    }
                }
            }
    // Characters (Hydro[8..23], kind 4): a vertical capsule from the feet
    // (pos) up strength metres, radius metres, moving at dir m/s. Particles
    // inside are put back on its skin; whatever moves into them is shoved
    // with it, and liquids get dragged along (a wake when wading).
    [loop]
    for (uint ci = 8; ci < 24; ++ci) {
        HydroForce cap = Hydro[ci];
        if (cap.kind == 7u) {
            // Absorber (an absorbent garment): takes listed materials inside
            // a sphere, up to a cumulative limit, and counts them per material.
            // Materials ride dir.xyz, strength, tempC as uint ids (0xFFFFFFFF
            // = unused); pad0 = absorber id 0..3; pad1 = limit on its total.
            float3 dA = p.pos - cap.pos;
            if (dot(dA, dA) < cap.radius * cap.radius) {
                uint mats[5] = { asuint(cap.dir.x), asuint(cap.dir.y), asuint(cap.dir.z), asuint(cap.strength), asuint(cap.tempC) };
                uint aid = min(asuint(cap.pad0), 3u);
                uint limit = asuint(cap.pad1);
                uint self = p.material & 2047u;
                [unroll]
                for (uint k = 0; k < 5; ++k) {
                    if (mats[k] == self) {
                        uint before;
                        InterlockedAdd(AbsorbCounts[aid * 6u], 1u, before);
                        if (before >= limit) {
                            InterlockedAdd(AbsorbCounts[aid * 6u], 0xFFFFFFFFu);  // full: give it back
                        } else {
                            InterlockedAdd(AbsorbCounts[aid * 6u + 1u + k], 1u);
                            p.alive = 0.0;
                            Particles[tid.x] = p;
                            return;
                        }
                        break;
                    }
                }
            }
            continue;
        }
        if (cap.kind == 6u) {
            // Tank: an invisible cylinder (floor at pos.z, wall at radius,
            // strength tall). Whatever is inside stays inside.
            float2 off = p.pos.xy - cap.pos.xy;
            float rr = length(off);
            float top = cap.pos.z + cap.strength;
            // Catch anything that crossed the floor this step, however fast.
            float below = 0.3 + abs(p.vel.z) * Dt * 1.5;
            if (rr < cap.radius + 0.6 && p.pos.z > cap.pos.z - below && p.pos.z < top) {
                if (rr > cap.radius - 0.05 && rr > 1e-4) {
                    float2 nrm = off / rr;
                    p.pos.xy = cap.pos.xy + nrm * (cap.radius - 0.05);
                    float outward = dot(p.vel.xy, nrm);
                    if (outward > 0.0) { p.vel.xy -= nrm * (outward * 1.3); }
                }
                if (p.pos.z < cap.pos.z) {
                    p.pos.z = cap.pos.z;
                    p.vel.z = max(p.vel.z, 0.0);
                }
            }
            continue;
        }
        if (cap.kind != 4u) {
            continue;
        }
        float r = cap.radius;
        float zc = clamp(p.pos.z, cap.pos.z + r, cap.pos.z + max(cap.strength - r, r));
        float3 d = p.pos - float3(cap.pos.x, cap.pos.y, zc);
        float dist = length(d);
        float reach = r + 0.05;
        if (dist >= reach) {
            continue;
        }
        float3 n = dist > 1e-4 ? d / dist : float3(1.0, 0.0, 0.0);
        p.pos = float3(cap.pos.x, cap.pos.y, zc) + n * reach;
        float3 rel = p.vel - cap.dir;
        float into = dot(rel, n);
        if (into < 0.0) {
            p.vel -= n * into;                   // no velocity into the body
        }
        float entrain = prof.kind < 0.5 ? 0.35 : 0.15;
        p.vel = lerp(p.vel, cap.dir, entrain);   // carried along by the body
        p.vel += n * 0.05;                       // never exactly 0: wakes sleepers
    }

    // Sleeping particles. Anything resting on the collision voxels and slower
    // than 3 cm/s stops dead (velocity exactly 0 = asleep): no gravity, no
    // movement, neighbour forces only every 8th frame (force pass). It wakes
    // when pushed harder than ~1.5 g or when the voxel under it empties.
    // Permanent particles (waste) also freeze outside the camera's volume
    // instead of being deleted. Lifetime keeps counting while asleep.
    bool permanent = p.alive >= 1.0e6;
    bool liquid = prof.kind < 0.5 && !(prof.a > 1.0 && prof.flame.w > 0.0);
    bool moved = !liquid;
    if (liquid) {
        float3 here = (p.pos - Origin) / VoxelSize;
        if (any(p.vel != 0.0) || (all(here >= 0.0) && all(here < float(Dim)))) {
            MoveLiquid(p, prof);
        }
    } else if (dot(p.vel, p.vel) == 0.0) {
        float3 here = (p.pos - Origin) / VoxelSize;
        bool hereIn = all(here >= 0.0) && all(here < float(Dim));
        float3 below = (p.pos + float3(0.0, 0.0, -VoxelSize * 0.6) - Origin) / VoxelSize;
        bool supported = all(below >= 0.0) && all(below < float(Dim)) && Occupancy[uint3(below)] != 0;
        if (supported || !hereIn) {
            moved = false;
        }
    }
    if (moved) {
        p.vel.z += Gravity * Dt * gravMul;
        float3 next = p.pos + p.vel * Dt;

        // Swept test: a fast particle (sand falls at up to 2.8 g and is
        // shoved by its pile) can move more than a voxel per step and jump a
        // one-voxel floor, so check points along the path, not only the end.
        float3 stepV = next - p.pos;
        float stepLen = length(stepV);
        uint subs = (uint)clamp(ceil(stepLen / (VoxelSize * 0.5)), 1.0, 6.0);
        bool hit = false;
        float3 local = (next - Origin) / VoxelSize;
        [loop]
        for (uint si = 1; si <= subs; ++si) {
            float3 q = (p.pos + stepV * (float(si) / float(subs)) - Origin) / VoxelSize;
            if (all(q >= 0.0) && all(q < float(Dim)) && Occupancy[uint3(q)] != 0) {
                hit = true;
                break;
            }
        }
        if (hit) {
            p.vel *= Bounce * bounceMul;
            p.vel.z = max(p.vel.z, 0.0);
            p.vel.x *= slide;
            p.vel.y *= slide;
            if (dot(p.vel, p.vel) < 0.0009) {
                p.vel = float3(0.0, 0.0, 0.0);  // resting contact: fall asleep
            }
        } else {
            p.pos = next;
            p.vel.x *= air;
            p.vel.y *= air;
            local = (p.pos - Origin) / VoxelSize;
            if (any(local < -2.0) || any(local > float(Dim) + 2.0)) {
                if (!permanent && local.z < -2.0) {
                    // Fell out through the bottom: under the world, gone.
                    p.alive = 0.0;
                } else {
                    // Off the side of (or above) the camera's volume, where
                    // there is no floor data yet: wait here instead of being
                    // deleted (liquid landing past the volume never pooled).
                    // It falls and lands when the volume moves over it.
                    p.pos -= p.vel * Dt;
                    p.vel = float3(0.0, 0.0, 0.0);
                }
            }
        }
    }
    // alive is remaining seconds (1e7 = immortal). Fade is splat-side.
    if (p.alive > 0.0 && p.alive < 1.0e6) {
        p.alive -= Dt;
        bool magicBorn = (p.material & 0x80000000u) != 0;
        if (p.alive <= 0.0 && magicBorn && prof.a <= 1.0) {
            // Magic-born (conjured by a spell): instead of leaving mist, puddles
            // or residue that would need cleaning up, it breaks into arcane
            // motes (2004) that drift up and wink out. Motes themselves end.
            if ((p.material & 2047u) != 2004u) {
                p.material = 2004u | 0x80000000u;
                p.alive = 2.0 + 2.0 * frac(sin(float(tid.x) * 12.9898) * 43758.5453);
                p.vel = float3(0.0, 0.0, 0.3);
            } else {
                p.alive = 0.0;
            }
        } else if (p.alive <= 0.0) {
            p.alive = 0.0;
            // Cooled melt hardens into its solid sibling (lava -> obsidian)
            // and stays put instead of vanishing.
            if (prof.pad0 > 0.5) {
                uint packed = uint(prof.pad0 + 0.5);
                uint body = packed & 4095u;
                uint air = packed >> 12;
                // Cooled while moving/airborne (spatter), or on the air-exposed
                // top of a resting flow (about a third): pumice. Else obsidian.
                bool exposed = dot(p.vel, p.vel) > 0.01;
                if (!exposed) {
                    float3 above = (p.pos + float3(0.0, 0.0, VoxelSize) - Origin) / VoxelSize;
                    bool open = !(all(above >= 0.0) && all(above < float(Dim))) || Occupancy[uint3(above)] == 0;
                    // Patches about half a metre across, not a per-grain coin
                    // flip: a per-grain mix of two stones reads as salt and pepper.
                    int3 cell = int3(floor(p.pos / 0.5));
                    uint hsh = (uint(cell.x) * 73856093u) ^ (uint(cell.y) * 19349663u) ^ (uint(cell.z) * 83492791u);
                    hsh = hsh * 2654435761u;
                    exposed = open && ((hsh >> 8) % 100u) < 40u;
                }
                p.material = ((exposed && air != 0) ? air : body) | (p.material & 0x80000000u);
                p.alive = prof.pad1;
                p.vel = float3(0.0, 0.0, 0.0);
            }
        }
    }
    if (CullRadiusSq > 0.0 && p.alive > 0.0) {
        float3 d = p.pos - float3(CullX, CullY, CullZ);
        if (dot(d, d) <= CullRadiusSq && (CullMaterial == 0xFFFFFFFFu || (p.material & 2047u) == CullMaterial)) {
            p.alive = 0.0;
        }
    }
    Particles[tid.x] = p;
}
)";

		constexpr auto kHashShader = R"(
struct Particle { float3 pos; uint material; float3 vel; float alive; };
cbuffer SimParams : register(b0)
{
    float3 Origin; float VoxelSize;
    uint Dim; uint LiveCount; uint IncomingCount; uint Capacity;
    float Dt; float Gravity; float Bounce; float KernelRadius;
    float RestDensity; float Pressure; float ViscScale; float TensionScale;
    uint HashSize; uint SphEnabled; uint SplatWidth; uint SplatHeight;
};
RWStructuredBuffer<Particle> Particles : register(u0);
RWStructuredBuffer<uint> Head : register(u1);
RWStructuredBuffer<uint> Next : register(u2);

uint HashCell(int3 c)
{
    uint n = asuint(c.x) * 73856093u ^ asuint(c.y) * 19349663u ^ asuint(c.z) * 83492791u;
    return n & (HashSize - 1);
}

[numthreads(64, 1, 1)]
void main(uint3 tid : SV_DispatchThreadID)
{
    if (tid.x >= LiveCount) { return; }
    Particle p = Particles[tid.x];
    if (p.alive <= 0.0) { Next[tid.x] = 0xFFFFFFFF; return; }
    float cell = max(KernelRadius, 0.05);
    int3 gc = int3(floor((p.pos - Origin) / cell));
    uint h = HashCell(gc);
    uint old;
    InterlockedExchange(Head[h], tid.x, old);
    Next[tid.x] = old;
}
)";

		constexpr auto kDensityShader = R"(
struct Particle { float3 pos; uint material; float3 vel; float alive; };
struct GpuProfile {
    float gravMul, bounceMul, slide, air;
    float density, viscosity, tension, kind;
    float r, g, b, a;
    float grain, shape, pad0, pad1;
    float4 flame;  // rgb = emission tint x strength, w = flame temperature C (0 = does not burn)
};
cbuffer SimParams : register(b0)
{
    float3 Origin; float VoxelSize;
    uint Dim; uint LiveCount; uint IncomingCount; uint Capacity;
    float Dt; float Gravity; float Bounce; float KernelRadius;
    float RestDensity; float Pressure; float ViscScale; float TensionScale;
    uint HashSize; uint SphEnabled; uint SplatWidth; uint SplatHeight;
};
StructuredBuffer<GpuProfile> Profiles : register(t0);
RWStructuredBuffer<Particle> Particles : register(u0);
RWStructuredBuffer<uint> Head : register(u1);
RWStructuredBuffer<uint> Next : register(u2);
RWStructuredBuffer<float> Density : register(u3);

uint HashCell(int3 c)
{
    uint n = asuint(c.x) * 73856093u ^ asuint(c.y) * 19349663u ^ asuint(c.z) * 83492791u;
    return n & (HashSize - 1);
}
float Poly6(float r2, float h)
{
    float h2 = h * h;
    float a = max(h2 - r2, 0.0);
    return 1.566681471282f / (h * h * h * h * h * h * h * h * h) * a * a * a;
}

[numthreads(64, 1, 1)]
void main(uint3 tid : SV_DispatchThreadID)
{
    if (tid.x >= LiveCount) { return; }
    Particle p = Particles[tid.x];
    if (p.alive <= 0.0) { Density[tid.x] = 0.0; return; }
    // Three extra planes hold immutable velocities during neighbour reads.
    Density[Capacity + tid.x] = p.vel.x;
    Density[2 * Capacity + tid.x] = p.vel.y;
    Density[3 * Capacity + tid.x] = p.vel.z;
    uint mid = p.material & 2047u;
    float kind = Profiles[mid].kind;
    if (kind > 0.5 && kind < 1.5) { Density[tid.x] = 0.0; return; }
    float h = max(KernelRadius, 0.05);
    float mass = max(Profiles[mid].density, 0.05);
    // Liquid rest density is a weighted particle count. Normalize the
    // kernel so an isolated drop contributes one at any smoothing radius.
    float rho = kind < 0.5 ? 1.0 : mass * Poly6(0.0, h);
    float cell = h;
    int3 gc = int3(floor((p.pos - Origin) / cell));
    uint guard = 0;
    [unroll]
    for (int z = -1; z <= 1; ++z) {
        for (int y = -1; y <= 1; ++y) {
            for (int x = -1; x <= 1; ++x) {
                // Visit the centre first so crowded pours cannot exhaust the
                // search budget before finding their closest neighbours.
                int3 offset = int3(x, y, z);
                if (kind < 0.5) {
                    if (all(offset == -1)) { offset = 0; }
                    else if (all(offset == 0)) { offset = -1; }
                }
                // Discard cells wholly outside the kernel before spending
                // the neighbour budget on them.
                if (kind < 0.5) {
                    float3 rel = (p.pos - Origin) / cell - float3(gc + offset);
                    float3 gap = rel - saturate(rel);
                    if (dot(gap, gap) >= 1.0) { continue; }
                }
                uint j = Head[HashCell(gc + offset)];
                while (j != 0xFFFFFFFF && guard < (kind < 0.5 ? 192u : 48u)) {
                    ++guard;
                    if (j != tid.x && j < LiveCount) {
                        Particle n = Particles[j];
                        if (n.alive > 0.0) {
                            float3 d = n.pos - p.pos;
                            float d2 = dot(d, d);
                            if (kind < 0.5) {
                                if (d2 < h * h && Profiles[n.material & 2047u].kind < 0.5) {
                                    float w = 1.0 - d2 / (h * h);
                                    rho += w * w * w;
                                }
                            } else { rho += mass * Poly6(d2, h); }
                        }
                    }
                    j = Next[j];
                }
            }
        }
    }
    Density[tid.x] = max(rho, 0.05);
}
)";

		constexpr auto kForceShader = R"(
struct Particle { float3 pos; uint material; float3 vel; float alive; };
struct GpuProfile {
    float gravMul, bounceMul, slide, air;
    float density, viscosity, tension, kind;
    float r, g, b, a;
    float grain, shape, pad0, pad1;
    float4 flame;  // rgb = emission tint x strength, w = flame temperature C (0 = does not burn)
};
cbuffer SimParams : register(b0)
{
    float3 Origin; float VoxelSize;
    uint Dim; uint LiveCount; uint IncomingCount; uint Capacity;
    float Dt; float Gravity; float Bounce; float KernelRadius;
    float RestDensity; float Pressure; float ViscScale; float TensionScale;
    uint HashSize; uint SphEnabled; uint SplatWidth; uint SplatHeight;
    float CameraNear; float CameraFar; float CameraFov; float InvertedDepth;
    float4x4 WorldToCam;
    float SplatRadius; uint ReactEnabled; uint Frame; uint GridDim;
};
StructuredBuffer<GpuProfile> Profiles : register(t0);
RWStructuredBuffer<Particle> Particles : register(u0);
RWStructuredBuffer<uint> Head : register(u1);
RWStructuredBuffer<uint> Next : register(u2);
RWStructuredBuffer<float> Density : register(u3);

uint HashCell(int3 c)
{
    uint n = asuint(c.x) * 73856093u ^ asuint(c.y) * 19349663u ^ asuint(c.z) * 83492791u;
    return n & (HashSize - 1);
}
float Poly6(float r2, float h)
{
    float h2 = h * h;
    float a = max(h2 - r2, 0.0);
    return 1.566681471282f / (h * h * h * h * h * h * h * h * h) * a * a * a;
}
float3 SpikyGrad(float3 d, float r, float h)
{
    float a = r < 1e-5 ? 0.0 : max(h - r, 0.0);
    return (-3.34225380493f / (h * h * h * h * h * h)) * a * a * (d / max(r, 1e-5));
}

[numthreads(64, 1, 1)]
void main(uint3 tid : SV_DispatchThreadID)
{
    if (tid.x >= LiveCount) { return; }
    Particle p = Particles[tid.x];
    if (p.alive <= 0.0) { return; }
    uint mid = p.material & 2047u;
    GpuProfile prof = Profiles[mid];
    float kind = prof.kind;
    // Cohesive solids (waste, shape 6) clump: they pull toward their own kind
    // and move together. Other solids feel no particle forces, as before.
    // A settled permanent particle (a waste pile nobody touches, often off
    // screen) only checks its neighbours every 8th frame; new liquid landing
    // on it still wakes it.
    bool asleep = dot(p.vel, p.vel) == 0.0;
    if (kind >= 0.5 && asleep && ((tid.x ^ Frame) & 7u) != 0) { return; }
    bool clump = kind > 0.5 && kind < 1.5 && prof.shape > 5.5;
    if (kind > 0.5 && kind < 1.5 && !clump) { return; }
    float h = max(KernelRadius, 0.05);
    float mass = max(prof.density, 0.05);
    float rho0 = kind < 0.5 ? max(RestDensity, 1.0) : max(RestDensity * mass, 0.2);
    if (kind > 1.5 && kind < 2.5) { rho0 *= 0.25; }
    float rhoi = max(Density[tid.x], 0.05);
    // Compression is capped: an overpacked clump pushes firmly instead of
    // detonating (it used to fling particles to the 20 m/s cap).
    float Pi = Pressure * min(rhoi / rho0 - 1.0, 1.5);
    float3 acc = 0.0;
    float3 shear = 0.0;
    float weights = 0.0;
    float cell = h;
    int3 gc = int3(floor((p.pos - Origin) / cell));
    uint guard = 0;
    [unroll]
    for (int z = -1; z <= 1; ++z) {
        for (int y = -1; y <= 1; ++y) {
            for (int x = -1; x <= 1; ++x) {
                // Visit the centre first so crowded pours cannot exhaust the
                // search budget before finding their closest neighbours.
                int3 offset = int3(x, y, z);
                if (kind < 0.5) {
                    if (all(offset == -1)) { offset = 0; }
                    else if (all(offset == 0)) { offset = -1; }
                }
                // Discard cells wholly outside the kernel before spending
                // the neighbour budget on them.
                if (kind < 0.5) {
                    float3 rel = (p.pos - Origin) / cell - float3(gc + offset);
                    float3 gap = rel - saturate(rel);
                    if (dot(gap, gap) >= 1.0) { continue; }
                }
                uint j = Head[HashCell(gc + offset)];
                while (j != 0xFFFFFFFF && guard < (kind < 0.5 ? 192u : 48u)) {
                    ++guard;
                    if (j != tid.x && j < LiveCount) {
                        Particle n = Particles[j];
                        if (n.alive > 0.0) {
                            float3 d = p.pos - n.pos;
                            float r = length(d);
                            float rhoj = max(Density[j], 0.05);
                            float Pj = Pressure * min(rhoj / rho0 - 1.0, 1.5);
                            // Density layering (as in falling-sand games): next to a
                            // different liquid, the denser one sinks and the lighter
                            // one rises (oil on water, lava and sand under it,
                            // pumice bobbing up).
                            uint nm = n.material & 2047u;
                            if (r >= h) { j = Next[j]; continue; }
                            n.vel = float3(Density[Capacity + j], Density[2 * Capacity + j], Density[3 * Capacity + j]);
                            if (kind < 0.5) {
                                GpuProfile other = Profiles[nm];
                                if (other.kind < 0.5) {
                                    float q = 1.0 - r / h;
                                    float w = q * q;
                                    float m = max(other.density, 0.05);
                                    float share = 2.0 * m / (mass + m);
                                    float3 dir = d / max(r, 1e-5);
                                    if (r < 1e-5) {
                                        // Separate coincident drops with opposite pair impulses.
                                        uint id = min(j, tid.x) * 1664525u + max(j, tid.x) * 1013904223u;
                                        dir = normalize(float3(id & 255u, (id >> 8) & 255u, (id >> 16) & 255u) - 127.5);
                                        dir *= j < tid.x ? 1.0 : -1.0;
                                    }
                                    float pressure = max(Pi, 0.0) + max(Pj, 0.0);
                                    // Ease the pressure impulse as neighbours separate.
                                    float separating = dot(p.vel - n.vel, dir);
                                    float relax = 1.0 - smoothstep(0.0, 0.65, separating);
                                    float core = max(0.0, 0.32 - r / h);
                                    float cohesion = TensionScale * (prof.tension + other.tension) * 4.0;
                                    acc += dir * share * (relax * w * (pressure / (max(rho0, max(rhoi, rhoj)) * h) + Pressure * core) - cohesion * q * (1.0 - q));
                                    // Buoyancy disappears in zero-g and reverses with gravity.
                                    acc.z += Gravity * share * (mass - m) / (mass + m) * w;
                                    shear += (n.vel - p.vel) * (w * share);
                                    weights += w * share;
                                }
                                j = Next[j];
                                continue;
                            }
                            if (nm != (p.material & 2047u) && r < h) {
                                GpuProfile np = Profiles[nm];
                                if (np.kind < 0.5) {
                                    float dRho = mass - max(np.density, 0.05);
                                    acc.z += clamp(dRho, -2.0, 2.0) * Gravity * 0.81633 * (1.0 - r / h);
                                }
                            }
                            if (clump) {
                                if ((n.material & 2047u) == (p.material & 2047u) && r > 1e-4 && r < h) {
                                    float rest = h * 0.45;
                                    float3 dir = d / r;
                                    if (r < rest) {
                                        acc += dir * (rest - r) * 30.0;
                                    } else {
                                        acc -= dir * (r - rest) * (12.0 + 20.0 * prof.tension);
                                    }
                                    // Viscous: neighbours in a clump move as one mass.
                                    acc += (n.vel - p.vel) * Poly6(r * r, h) * 35.0 * (0.5 + prof.viscosity);
                                }
                            } else if (kind > 2.5) {
                                if (r > 1e-4 && r < h * 0.75) {
                                    acc += normalize(d) * (h * 0.75 - r) * 40.0;
                                }
                            } else {
                                acc += -mass * (Pi / (rhoi * rhoi) + Pj / (rhoj * rhoj)) * SpikyGrad(d, r, h);
                                float w = Poly6(r * r, h);
                                // Thick materials (lava, tar, honey) resist shear far more
                                // than the linear term gave: they mound and ooze.
                                float v = saturate(prof.viscosity);
                                acc += ViscScale * v * (1.0 + 6.0 * v * v * v) * (n.vel - p.vel) * w * 8.0;
                                acc += -TensionScale * prof.tension * d * w * 12.0;
                            }
                        }
                    }
                    j = Next[j];
                }
            }
        }
    }
    float a2 = dot(acc, acc);
    if (kind >= 0.5 && asleep && a2 < 225.0) { return; }          // not pushed hard enough to wake
    float limit = kind < 0.5 ? max(30.0, 2.0 * abs(Gravity)) : 30.0;
    if (a2 > limit * limit) { acc *= rsqrt(a2) * limit; }
    if (kind < 0.5 && weights > 0.0) {
        // Dissipate excess compression in crowded emitters before
        // it turns a slow pour into an expanding shell.
        float compression = saturate(rhoi / rho0 - 1.0);
        float rate = 36.0 * compression + max(ViscScale, 0.0) * (3.0 + 30.0 * saturate(prof.viscosity));
        p.vel += shear * ((1.0 - exp(-rate * Dt)) / max(weights, 1.0));
    }
    p.vel += acc * Dt;
    float spd2 = dot(p.vel, p.vel);
    if (spd2 > 400.0) { p.vel *= rsqrt(spd2) * 20.0; }
    Particles[tid.x].vel = p.vel;
}
)";

		constexpr auto kReactShader = R"(
struct Particle { float3 pos; uint material; float3 vel; float alive; };
cbuffer SimParams : register(b0)
{
    float3 Origin; float VoxelSize;
    uint Dim; uint LiveCount; uint IncomingCount; uint Capacity;
    float Dt; float Gravity; float Bounce; float KernelRadius;
    float RestDensity; float Pressure; float ViscScale; float TensionScale;
    uint HashSize; uint SphEnabled; uint SplatWidth; uint SplatHeight;
    float CameraNear; float CameraFar; float CameraFov; float InvertedDepth;
    float4x4 WorldToCam;
    float SplatRadius; uint ReactEnabled; uint Frame;
};
StructuredBuffer<uint> ReactTable : register(t1);
RWStructuredBuffer<Particle> Particles : register(u0);
RWStructuredBuffer<uint> Head : register(u1);
RWStructuredBuffer<uint> Next : register(u2);

uint HashCell(int3 c)
{
    uint n = asuint(c.x) * 73856093u ^ asuint(c.y) * 19349663u ^ asuint(c.z) * 83492791u;
    return n & (HashSize - 1);
}

[numthreads(64, 1, 1)]
void main(uint3 tid : SV_DispatchThreadID)
{
    if (ReactEnabled == 0 || tid.x >= LiveCount) { return; }
    if (((tid.x ^ Frame) & 7) != 0) { return; }
    Particle p = Particles[tid.x];
    if (p.alive <= 0.0) { return; }
    float h = max(KernelRadius, 0.05);
    int3 gc = int3(floor((p.pos - Origin) / h));
    uint guard = 0;
    uint self = p.material & 2047u;
    [unroll]
    for (int z = -1; z <= 1; ++z) {
        for (int y = -1; y <= 1; ++y) {
            for (int x = -1; x <= 1; ++x) {
                uint j = Head[HashCell(gc + int3(x, y, z))];
                while (j != 0xFFFFFFFF && guard < 24) {
                    ++guard;
                    if (j != tid.x && j < LiveCount) {
                        Particle n = Particles[j];
                        if (n.alive > 0.0 && (n.material & 2047u) != self) {
                            float3 d = n.pos - p.pos;
                            if (dot(d, d) < h * h) {
                                uint other = n.material & 2047u;
                                uint prod = ReactTable[self * 2048 + other];
                                if (prod == 0xFFFFFFFE) {
                                    p.alive = 0.0;
                                    Particles[tid.x] = p;
                                    return;
                                }
                                if (prod != 0xFFFFFFFF) {
                                    p.material = prod | (p.material & 0x80000000u);  // keep magic-born
                                    Particles[tid.x] = p;
                                    return;
                                }
                            }
                        }
                    }
                    j = Next[j];
                }
            }
        }
    }
}
)";

		constexpr auto kShadowUpload = R"(
cbuffer Block : register(b1) { uint4 payload[12]; uint start; };
RWByteAddressBuffer Map : register(u1);
[numthreads(12,1,1)]
void main(uint3 tid:SV_DispatchThreadID) {
    Map.Store4(start+16*tid.x,payload[tid.x]);
}
)";
        constexpr auto kWeaveLight = R"(
#pragma pack_matrix(row_major)
cbuffer Light : register(b1) {
    float4x4 inverseCamera;
    float4 centreRadius;
    float4 tintPower;
    uint2 origin;
    uint2 extent;
    uint2 outputSize;
    uint reverseZ;
    uint unusedPad;
    uint2 renderSize;
    float2 padding;
    float3 eye;
    float recession;
    float4 lightClip;
    uint4 blockers[3];
};
Texture2D<float> Depth : register(t1);
RWTexture2D<float4> Color : register(u0);
float4 SurfaceAt(uint2 dp) {
    float z=Depth.Load(int3(min(dp,renderSize-1),0));
    float2 ndc=((dp+.5)/float2(renderSize))*float2(2,-2)+float2(-1,1);
    float4 world=mul(inverseCamera,float4(ndc,reverseZ ? 1-z:z,1));
    float valid=(all(dp<renderSize) && z>0 && z<1 && world.w>1e-6) ? rcp(world.w) : 0.0;
    return float4(world.xyz/max(world.w,1e-6),valid);
}
// A light-centred blocker can be behind the camera or hidden by
// the receiver. Bound each reconstructed plane around its actual hit.
RWByteAddressBuffer Map : register(u1);
float MeshVisibility(float3 offset) {
    float shadow=0;
    [branch] if(unusedPad!=0) {
    float3 a=abs(offset);
    uint axis=a.x>=max(a.y,a.z)?0:(a.y>=a.z?1:2);
    float z=max(a.x,max(a.y,a.z));
    float2 uv=(axis==0 ? offset.yz:(axis==1 ? offset.zx:offset.xy))/max(z,.0001);
    float signedDepth=axis==0 ? offset.x:(axis==1 ? offset.y:offset.z);
    uint face=axis*2+(signedDepth<0?1:0);
    float2 coord=clamp(15.5+16*uv,0,31);
    uint2 base=(uint2)coord;
    float2 f=frac(coord);
    [unroll] for(uint i=0;i<4;++i) {
        uint2 stepUV=uint2(i&1,i>>1);
        uint2 p=min(base+stepUV,31);
        uint idx=face*1024+p.y*32+p.x;
        uint depth=0;
        [branch] if((unusedPad & (1u<<(idx/192)))!=0)
            depth=(Map.Load((idx/4)*4)>>(8*(idx%4)))&255;
        float2 weight=lerp(1-f,f,float2(stepUV));
        if(depth && z>float(depth)/160+.014+.035*z) shadow+=weight.x*weight.y;
    }
    }
    return 1-.94*shadow;
}
float WorldVisibility(float3 offset) {
    float visibility=1;
    [unroll] for(uint axis=0;axis<3;++axis) {
        uint2 data=offset[axis]>=0 ? blockers[axis].xy:blockers[axis].zw;
        if(data.y==0) continue;
        float3 n=(float3(data.x&255,(data.x>>8)&255,(data.x>>16)&255)-128)/127;
        float3 basis=axis==0 ? float3(1,0,0):(axis==1 ? float3(0,1,0):float3(0,0,1));
        float3 hit=basis*(offset[axis]>=0 ? 1.0:-1.0)*float(data.y)*.0001;
        float denom=dot(offset,n);
        if(abs(denom)<.001) continue;
        float t=dot(hit,n)/denom;
        if(t<=0 || t>=1 || abs(denom)*(1-t)<.018) continue;
        float3 delta=offset*t-hit;
        float radius=clamp(.05+.5*abs(hit[axis]),.06,.38);
        visibility=min(visibility,lerp(.08,1,smoothstep(.5,1,dot(delta,delta)/(radius*radius))));
    }
    return visibility;
}
// March in homogeneous coordinates. Only accept a foreground sheet
// near the ray, with a receiver-plane bias against self shadowing.
float Visibility(float3 p,float3 n,float2 ndc,float clipW,float distanceM) {
    float2 dest=lightClip.xy/lightClip.w;
    float pixels=length((dest-ndc)*renderSize*.5);

    uint steps=(uint)clamp(ceil(pixels*.25),2.0,10.0);
    float attenuation=1;
    [loop] for(uint i=1;i<=steps && pixels>=2 && distanceM>=.035;++i) {
        float t=float(i)/float(steps+1);
        float2 proj=lerp(ndc*clipW,lightClip.xy,t)/lerp(clipW,lightClip.w,t);
        if(any(abs(proj)>=1)) break;
        uint2 q=uint2((proj*float2(.5,-.5)+.5)*renderSize);
        float4 s=SurfaceAt(q);
        if(s.w==0 || dot(n,s.xyz-p)<.012) continue;
        float3 ray=lerp(p,centreRadius.xyz,t);
        float3 delta=ray-s.xyz;
        if(dot(delta,ray-eye)>0 && dot(delta,delta)<.0144)
            {attenuation=.12;break;}
    }
    return attenuation;
}
[numthreads(8,8,1)]
void main(uint3 id:SV_DispatchThreadID) {
    if(any(id.xy>=extent)) return;
    uint2 pixel=origin+id.xy;
    float2 uv=(pixel+.5)/float2(outputSize);
    uint2 dp=min(uint2(uv*renderSize),renderSize-1);
    float4 centre=SurfaceAt(dp);
    if(centre.w==0) return;
    float3 p=centre.xyz;
    float3 offset=p-centreRadius.xyz;
    float d2=dot(offset,offset);
    float falloff=saturate(1-d2/(centreRadius.w*centreRadius.w));
    if(!(falloff>0)) return;
    float2 edge=min(id.xy+.5,float2(extent)-id.xy-.5);
    float fade=saturate(min(edge.x,edge.y)/12);
    float4 px=SurfaceAt(dp+uint2(1,0)),py=SurfaceAt(dp+uint2(0,1));
    if(px.w==0 || py.w==0) return;
    float3 dx=px.xyz-p,dy=py.xyz-p;
    if(max(dot(dx,dx),dot(dy,dy))>.01) return;
    float3 n=cross(dx,dy);
    if(dot(n,eye-p)<0) n=-n;
    float incidence=saturate(-dot(n,offset)*rsqrt(max(1e-20,dot(n,n)*d2)));
    if(fade<=0 || dot(n,n)<1e-20) return;
    float2 ndc=((dp+.5)/float2(renderSize))*float2(2,-2)+float2(-1,1);
    if(tintPower.w<0) {
        float alignment=abs(dot(normalize(n),tintPower.xyz));
        float plane=abs(dot(offset,tintPower.xyz));
        if(alignment<.72 || plane>.012) return;
        // Use the same quadratic recession as the local collision mesh.
        // Shift the burn footprint along the view ray within the patch.
        float3 view=normalize(eye-p);
        float3 axis=tintPower.xyz;
        if(dot(axis,view)<0) axis=-axis;
        float3 tangent=offset-axis*dot(offset,axis);
        float invR2=rcp(max(1e-6,centreRadius.w*centreRadius.w));
        float3 slope=(view-axis*dot(axis,view))/max(.25,dot(view,axis));
        float3 inner=tangent-slope*(recession*falloff*falloff);
        falloff=saturate(1-dot(inner,inner)*invR2);
        float3 worn=normalize(axis-inner*(4*recession*falloff*invR2));
        float relief=clamp(1+dot(worn-axis,view)*1.8-.18*falloff*recession*100,.55,1.32);
        float noise=frac(sin(dot(floor(inner*145),float3(13.1,73.7,41.9)))*4375.1);
        float burn=saturate(-tintPower.w)*smoothstep(.04,.74,falloff+.14*(noise-.5));
        float4 albedo=Color[pixel];
        float3 charred=albedo.rgb*lerp(float3(.55,.30,.15),float3(.085,.074,.064),burn);
        Color[pixel]=float4(lerp(albedo.rgb,charred*relief,burn*fade),albedo.a);
        return;
    }
    if(incidence<=0) return;
    float visibility=MeshVisibility(offset);
    if(visibility>.07) visibility=min(visibility,min(WorldVisibility(offset),Visibility(p,normalize(n),ndc,centre.w,sqrt(d2))));
    float gain=visibility*tintPower.w*falloff*falloff*fade*incidence/(1+12*d2);
    float4 old=Color[pixel];
    Color[pixel]=float4(old.rgb+tintPower.rgb*(.12+.35*saturate(old.rgb))*gain,old.a);
}
)";
		constexpr auto kSplatShader = R"(
#pragma pack_matrix(row_major)
struct Particle { float3 pos; uint material; float3 vel; float alive; };
struct GpuProfile {
    float gravMul, bounceMul, slide, air;
    float density, viscosity, tension, kind;
    float r, g, b, a;
    float grain, shape, pad0, pad1;
    float4 flame;  // rgb = emission tint x strength, w = flame temperature C (0 = does not burn)
};
cbuffer SimParams : register(b0)
{
    float3 Origin; float VoxelSize;
    uint Dim; uint LiveCount; uint IncomingCount; uint Capacity;
    float Dt; float Gravity; float Bounce; float KernelRadius;
    float RestDensity; float Pressure; float ViscScale; float TensionScale;
    uint HashSize; uint SphEnabled; uint SplatWidth; uint SplatHeight;
    float CameraNear; float CameraFar; float CameraFov; float InvertedDepth;
    float4x4 WorldToCam;
    float SplatRadius; uint ReactEnabled; uint Frame; uint GridDim;
    float Lifetime;
    float VortexX; float VortexY; float VortexZ; float VortexRadius;
    float VortexPull; float VortexSpin; float VortexLift; float VortexOn;
    float CullX; float CullY; float CullZ; float CullRadiusSq;
    uint CullMaterial; uint SurfaceOn;
};
StructuredBuffer<Particle> Particles : register(t0);
Texture2D<float> Depth : register(t1);
StructuredBuffer<GpuProfile> Profiles : register(t2);
StructuredBuffer<float> Density : register(t3);
RWTexture2D<float4> Color : register(u0);

float Hash1(uint n) { n = (n << 13u) ^ n; n = n * (n * n * 15731u + 789221u) + 1376312589u; return float(n & 0x7fffffffu) / 2147483647.0; }

// Black-body colour (normalised) for a temperature in kelvin: what hot soot
// glows like. ~1000 K deep red, 1500 K orange, 2500 K yellow, 6500 K white.
float3 Blackbody(float k)
{
    float t = k / 100.0;
    float r = t <= 66.0 ? 1.0 : saturate(1.292936 * pow(max(t - 60.0, 1.0), -0.1332047));
    float g = t <= 66.0 ? saturate(0.390082 * log(t) - 0.631841) : saturate(1.129891 * pow(max(t - 60.0, 1.0), -0.0755148));
    float b = t >= 66.0 ? 1.0 : (t <= 19.0 ? 0.0 : saturate(0.543207 * log(max(t - 10.0, 1.0)) - 1.196254));
    // Below ~1000 K the curve above stays too orange; real embers go deep red.
    float cool = saturate((k - 700.0) / 600.0);
    return float3(r, g * cool, b * cool);
}

// Is offset o (in grain radii) inside this grain's shape? Each grain has its
// own rotation and aspect, so a pile of sand or a spray of shards does not
// read as identical dots.
bool InShape(float2 o, float shape, uint seed)
{
    float ang = Hash1(seed) * 6.2831853;
    float cs = cos(ang), sn = sin(ang);
    float2 q = float2(cs * o.x - sn * o.y, sn * o.x + cs * o.y);
    float aspect = lerp(0.75, 1.0, Hash1(seed + 7u));
    bool inside = false;
    if (shape < 0.5) {            // round
        inside = dot(q, q) <= 1.0;
    } else if (shape < 1.5) {     // cube (salt)
        inside = max(abs(q.x), abs(q.y) / aspect) <= 0.8;
    } else if (shape < 2.5) {     // shard: thin irregular triangle
        q.y /= lerp(0.35, 0.6, Hash1(seed + 3u));
        inside = q.y >= -0.9 && abs(q.x) <= (0.9 - q.y) * 0.55 && q.y <= 0.9;
    } else if (shape < 3.5) {     // flake / splinter: long thin sliver
        inside = abs(q.x) <= 1.0 && abs(q.y) <= lerp(0.18, 0.35, Hash1(seed + 5u)) * (1.0 - 0.4 * abs(q.x));
    } else {
        // irregular grain: lumpy blob
        float a2 = atan2(q.y, q.x + 1e-7);
        float rr = 0.75 + 0.25 * sin(a2 * 3.0 + Hash1(seed + 11u) * 6.28) * Hash1(seed + 13u);
        inside = length(q * float2(1.0, 1.0 / aspect)) <= rr;
    }
    return inside;
}

[numthreads(64, 1, 1)]
void main(uint3 tid : SV_DispatchThreadID)
{
    if (tid.x >= LiveCount || SplatWidth == 0) { return; }
    Particle p = Particles[tid.x];
    if (p.alive <= 0.0) { return; }
    uint mid = p.material & 2047u;
    GpuProfile prof = Profiles[mid];
    bool liquidLike = (prof.kind < 0.5 || prof.shape > 4.5) && !(prof.a > 1.0 && prof.flame.w > 0.0);  // liquids and hardened sheets (obsidian); flames are light
    // Liquids and glowing melts go through the surface passes when they run.
    if (SurfaceOn != 0 && liquidLike) { return; }
    float4 clip = mul(WorldToCam, float4(p.pos, 1.0));
    if (clip.w < 0.05) { return; }
    float3 ndc = clip.xyz / clip.w;
    if (any(abs(ndc.xy) > 1.15)) { return; }
    float2 uv = float2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5);
    int2 px = int2(uv * float2(SplatWidth, SplatHeight));
    // The colour target can be the upscaler OUTPUT (display size) while depth
    // is at render size, so each gets its own pixel.
    uint cw, ch;
    Color.GetDimensions(cw, ch);
    if (cw == 0 || ch == 0) { return; }
    int2 cpx = int2(uv * float2(cw, ch));
    float cScale = float(ch) / float(SplatHeight);
    float scene = Depth.Load(int3(px, 0)).r;
    if (InvertedDepth > 0.5) {
        // ndc.z comes from worldToCam, a standard projection; the scene depth
        // is reversed. Compare in the buffer's own (reversed) space.
        float pd = 1.0 - ndc.z;
        if (pd * 1.03 < scene) { return; }
    } else if (ndc.z > scene + 0.002) {
        return;
    }
    float dens = 1.0;
    if (SphEnabled != 0) {
        dens = saturate(Density[tid.x] / max(RestDensity, 0.1));
    }
    float fade = saturate(p.alive * 2.0);
    float3 albedo = float3(prof.r, prof.g, prof.b);

    if (!liquidLike) {
        // Grains, shards, flakes, mist: sized per material in metres.
        float ppm = length(WorldToCam[1].xyz) * float(ch) * 0.5;
        float radPx = prof.grain * ppm / max(clip.w, 0.05);
        if ((p.material & 0x80000000u) != 0 && p.alive < 1.0e6) { radPx *= saturate(p.alive / 1.5); }
        if (radPx < 0.35) { return; }
        // Flames are light: a soft round glow, wider than the ember itself,
        // that adds to what is behind it so neighbours merge into one flame.
        bool flameLight = prof.a > 1.0 && (prof.flame.w > 0.0 || ((p.material >> 12) & 2047u) != 0u);
        if (flameLight) { radPx *= 2.4; }
        int r = (int)clamp(ceil(radPx), 1.0, flameLight ? 14.0 : 10.0);
        // Shape against the radius actually drawn: near the camera radPx can
        // exceed the pixel cap, and testing against radPx then fills the whole
        // clipped box (the hard squares seen in the fire test).
        float shapeR = min(radPx, float(r) + 0.5);
        uint seed = tid.x * 2654435761u + mid * 97u;
        // Slight per-grain shade so a pile has texture.
        float3 col = albedo * lerp(0.75, 1.15, Hash1(seed + 17u));
        if (prof.a > 1.0) {
            // Glowing grains (embers, sparks): HDR light that dims as they burn out.
            float t = saturate(p.alive / 3.0);
            col = lerp(albedo * 0.55, albedo, t) * (prof.a - 1.0) * (0.4 + 0.6 * t);
            // Flames: colour from what is burning. A fuel id rides in bits
            // 12-22; none = the flame material's own. Temperature gives the
            // black-body glow (red -> orange -> yellow -> white) and the
            // fuel's chemistry adds its emission colour (flame test).
            uint fuel = (p.material >> 12) & 2047u;
            float4 fl = Profiles[fuel != 0u ? fuel : mid].flame;
            if (fl.w <= 0.0) { fl = prof.flame; }
            if (fl.w > 0.0) {
                float tempK = lerp(800.0, fl.w + 273.0, t);   // cools as it burns out
                float3 bb = Blackbody(tempK);
                float tint = max(max(fl.r, fl.g), fl.b);
                float3 emis = tint > 0.0 ? fl.rgb / tint : bb;
                float3 hue = lerp(bb, emis, saturate(tint * t));
                float bright = pow(saturate(tempK / 1800.0), 2.0) * 2.5 + 0.15;
                col = hue * bright * (prof.a - 1.0) * (0.4 + 0.6 * t);
            }
        }
        bool vapor = prof.kind > 1.5 && prof.kind < 2.5;
        float alpha = vapor ? 0.35 * fade : fade;
        if (flameLight) {
            // Project motion into screen space. Keep the long axis inside the
            // existing pixel budget and leave distant sparks round.
            float4 dv = mul(WorldToCam, float4(p.vel, 0.0));
            float2 flow = (dv.xy - ndc.xy * dv.w) * float2(float(cw) / float(ch), -1.0);
            float speed2 = dot(flow, flow);
            float2 axis = flow * rsqrt(max(speed2, 1e-6));
            float stretch = speed2 / (speed2 + 4.0) * smoothstep(1.5, 6.0, shapeR);
            float invR = rcp(max(shapeR, 0.5));
            for (int y = -r; y <= r; ++y) {
                for (int x = -r; x <= r; ++x) {
                    float2 o = float2(x, y) * invR;
                    float along = dot(o, axis);
                    float across = dot(o, float2(-axis.y, axis.x));
                    float d2 = dot(o, o) + across * across * stretch * (1.4 - along);
                    if (d2 >= 1.0) { continue; }
                    int2 q = cpx + int2(x, y);
                    if (q.x < 0 || q.y < 0 || q.x >= int(cw) || q.y >= int(ch)) { continue; }
                    float w = (1.0 - d2) * (1.0 - d2);
                    // Hot core goes toward white, the rim keeps the hue.
                    float peak = max(col.r, max(col.g, col.b));
                    float3 lit = col * w + lerp(saturate(col), saturate(peak).xxx, 0.38) * (w * w * w) * 0.6;
                    // Part tint, part added light: keeps its colour on a bright
                    // floor instead of washing out to white where flames overlap.
                    float4 c = Color[q];
                    float k = saturate(w * alpha * 0.55);
                    Color[q] = float4(lerp(c.rgb, saturate(col), k * 0.6) + lit * alpha * 0.18, c.a);
                }
            }
            return;
        }
        for (int y = -r; y <= r; ++y) {
            for (int x = -r; x <= r; ++x) {
                float2 o = float2(x, y) / max(shapeR, 0.5);
                // Feather vapor density and shade solid grains from the upper left.
                float d2 = dot(o, o);
                float coverage = 1.0;
                float3 shade = col;
                if (vapor) {
                    if (d2 >= 1.0) { continue; }
                    coverage = lerp(1.0, (1.0 - d2) * (1.0 - d2), smoothstep(1.0, 3.0, shapeR));
                } else {
                    if (!InShape(o, prof.shape, seed)) { continue; }
                    if (prof.a <= 1.0) {
                        float relief = saturate((shapeR - 1.0) * 0.5);
                        shade *= 1.0 + relief * (0.10 - 0.26 * d2 - dot(o, float2(0.16, 0.24)));
                    }
                }
                int2 q = cpx + int2(x, y);
                if (q.x < 0 || q.y < 0 || q.x >= int(cw) || q.y >= int(ch)) { continue; }
                float4 c = Color[q];
                Color[q] = float4(lerp(c.rgb, shade, alpha * coverage), c.a);
            }
        }
        return;
    }

    // Fallback when the surface passes are off: one disc per particle.
    float radF = SplatRadius * float(SplatHeight) * 0.012 / max(abs(clip.w), 0.25);
    radF *= lerp(0.65, 1.35, dens);
    int rad = (int)clamp(radF * cScale, 1.0, 12.0);
    if (prof.a > 1.0) {
        float glow = prof.a - 1.0;
        float t = saturate(p.alive / 12.0);
        float3 lit = lerp(float3(0.35, 0.03, 0.005), float3(1.0, 0.40, 0.06), t);
        float3 col = float3(0.05, 0.045, 0.045) + lit * glow * (0.35 + 0.65 * t);
        float cover = saturate(lerp(0.75, 1.0, dens)) * saturate(p.alive * 4.0);
        for (int y = -rad; y <= rad; ++y) {
            for (int x = -rad; x <= rad; ++x) {
                if (x * x + y * y > rad * rad) { continue; }
                int2 q = cpx + int2(x, y);
                if (q.x < 0 || q.y < 0 || q.x >= int(cw) || q.y >= int(ch)) { continue; }
                Color[q] = float4(lerp(Color[q].rgb, col, cover), 1.0);
            }
        }
        return;
    }
    float alpha = saturate(prof.a * lerp(0.35, 1.0, dens) * fade);
    float invRadius = rcp(float(rad) + 0.5);
    for (int y = -rad; y <= rad; ++y) {
        for (int x = -rad; x <= rad; ++x) {
            if (x * x + y * y > rad * rad) { continue; }
            int2 q = cpx + int2(x, y);
            if (q.x < 0 || q.y < 0 || q.x >= int(cw) || q.y >= int(ch)) { continue; }
            float2 o = float2(x, y) * invRadius;
            float edge = 1.0 - smoothstep(0.30, 1.0, dot(o, o));
            float4 c = Color[q];
            Color[q] = float4(lerp(c.rgb, albedo, alpha * edge), c.a);
        }
    }
}
)";

		// --- screen-space liquid surface ------------------------------------
		// Liquids and glowing melts are drawn as one surface instead of one disc
		// per particle (the user: "looks like plastic beads"; "liquids should
		// combine"). Each particle splats a sphere of depth into Key (nearest
		// wins, material in the low 11 bits) and adds to Acc (count, heat). Two
		// bilateral blurs join the spheres into a sheet, so streams, drops and
		// different liquids that touch merge. The shade pass rebuilds world
		// positions from the smoothed depth for normals and lights it: water is
		// a tinted, see-through body with Fresnel and a highlight; glowing melt
		// (lava) is an opaque HDR body whose dark crust grows as it cools.
		// Granular, gas and solid materials keep the small bead splat.
		constexpr auto kSurfaceCommon = R"(
#pragma pack_matrix(row_major)
struct Particle { float3 pos; uint material; float3 vel; float alive; };
struct GpuProfile {
    float gravMul, bounceMul, slide, air;
    float density, viscosity, tension, kind;
    float r, g, b, a;
    float grain, shape, pad0, pad1;
    float4 flame;  // rgb = emission tint x strength, w = flame temperature C (0 = does not burn)
};
cbuffer SurfaceParams : register(b0)
{
    float4x4 WorldToCam;
    float4x4 InvWorldToCam;
    float3 CamPos; float Radius;
    uint W; uint H; uint RW; uint RH;
    uint LiveCount; float InvertedDepth; float BlurWorld; uint Frame;
    float PixelsPerMetre; float ZNear; float Pad0; float Pad1;
};
StructuredBuffer<Particle> Particles : register(t0);
Texture2D<float> Depth : register(t1);
StructuredBuffer<GpuProfile> Profiles : register(t2);
RWTexture2D<float4> Color : register(u0);
RWStructuredBuffer<uint> Key : register(u1);
RWStructuredBuffer<uint> Acc : register(u2);
RWStructuredBuffer<float> SmA : register(u3);
RWStructuredBuffer<float> SmB : register(u4);
StructuredBuffer<float> Density : register(t3);
static const float kMaxDepth = 256.0;
// Flames (glowing, with a flame temperature) are light, not a liquid sheet:
// they draw as glowing grains even when their kind is liquid.
bool IsSurface(GpuProfile p) { return (p.kind < 0.5 || p.shape > 4.5) && !(p.a > 1.0 && p.flame.w > 0.0); }
uint PackKey(float w, uint mat) { return (uint(saturate(w / kMaxDepth) * 2097151.0) << 11) | min(mat, 2047u); }
float KeyDepth(uint k) { return k == 0xFFFFFFFFu ? 0.0 : float(k >> 11) / 2097151.0 * kMaxDepth; }
uint KeyMat(uint k) { return k & 2047u; }
float3 WorldAt(int2 px, float w)
{
    float2 uv = (float2(px) + 0.5) / float2(W, H);
    float2 ndc = float2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
    float4 p = mul(InvWorldToCam, float4(ndc * w, w + ZNear, w));
    return p.xyz / p.w;
}
)";

		constexpr auto kSurfaceClear = R"(
[numthreads(8, 8, 1)]
void main(uint3 tid : SV_DispatchThreadID)
{
    if (tid.x >= W || tid.y >= H) { return; }
    uint i = tid.y * W + tid.x;
    Key[i] = 0xFFFFFFFFu;
    Acc[i * 2] = 0;
    Acc[i * 2 + 1] = 0;
    SmA[i] = 0.0;
    SmB[i] = 0.0;
}
)";

		constexpr auto kSurfaceSplat = R"(
[numthreads(64, 1, 1)]
void main(uint3 tid : SV_DispatchThreadID)
{
    if (tid.x >= LiveCount) { return; }
    Particle p = Particles[tid.x];
    if (p.alive <= 0.0) { return; }
    uint mat = p.material & 2047u;
    GpuProfile prof = Profiles[mat];
    if (!IsSurface(prof)) { return; }
    float4 clip = mul(WorldToCam, float4(p.pos, 1.0));
    if (clip.w < 0.05) { return; }
    float3 ndc = clip.xyz / clip.w;
    if (any(abs(ndc.xy) > 1.1)) { return; }
    float2 uv = float2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5);
    int2 dpx = int2(uv * float2(RW, RH));
    float scene = Depth.Load(int3(clamp(dpx, int2(0, 0), int2(RW - 1, RH - 1)), 0)).r;
    if (InvertedDepth > 0.5) {
        if ((1.0 - ndc.z) * 1.03 < scene) { return; }
    } else if (ndc.z > scene + 0.002) {
        return;
    }
    // Viscous melts sit in fatter blobs than water.
    // Lone drops (low SPH density) are small; pooled liquid is full size.
    float dens = saturate(Density[tid.x] / 4.0);
    float radW = Radius * lerp(1.0, 1.8, saturate(prof.viscosity)) * lerp(0.45, 1.0, dens);
    if (prof.kind < 0.5) {
        // Join the projected footprints of neighbouring drops in a pool.
        radW *= lerp(1.0, 1.9, smoothstep(0.25, 0.95, dens));
    }
    if ((p.material & 0x80000000u) != 0 && p.alive < 1.0e6) {
        radW *= saturate(p.alive / 1.5);   // magic-born shrinks away as it clears up
        if (radW < 0.004) { return; }
    }
    float radPx = clamp(radW * PixelsPerMetre / clip.w, 1.0, 16.0);
    int r = (int)ceil(radPx);
    int2 c = int2(uv * float2(W, H));
    uint heat = uint(saturate(p.alive / 12.0) * 255.0);
    for (int y = -r; y <= r; ++y) {
        for (int x = -r; x <= r; ++x) {
            float d2 = float(x * x + y * y) / (radPx * radPx);
            if (d2 > 1.0) { continue; }
            int2 q = c + int2(x, y);
            if (q.x < 0 || q.y < 0 || q.x >= int(W) || q.y >= int(H)) { continue; }
            uint i = uint(q.y) * W + uint(q.x);
            float w = clip.w - radW * sqrt(1.0 - d2);
            InterlockedMin(Key[i], PackKey(w, mat));
            InterlockedAdd(Acc[i * 2], 1u);
            InterlockedAdd(Acc[i * 2 + 1], heat);
        }
    }
}
)";

		constexpr auto kSurfaceBlurX = R"(
[numthreads(8, 8, 1)]
void main(uint3 tid : SV_DispatchThreadID)
{
    if (tid.x >= W || tid.y >= H) { return; }
    uint i = tid.y * W + tid.x;
    float w0 = KeyDepth(Key[i]);
    if (w0 <= 0.0) { SmA[i] = 0.0; return; }
    int r = (int)clamp(BlurWorld * PixelsPerMetre / w0, 1.0, 20.0);
    float sigma = max(float(r) * 0.5, 0.5);
    float sum = 0.0, wsum = 0.0;
    for (int x = -r; x <= r; ++x) {
        int qx = int(tid.x) + x;
        if (qx < 0 || qx >= int(W)) { continue; }
        float wd = KeyDepth(Key[tid.y * W + uint(qx)]);
        if (wd <= 0.0) { continue; }
        float dz = (wd - w0) / 0.12;
        float wt = exp(-float(x * x) / (2.0 * sigma * sigma)) * exp(-dz * dz);
        sum += wd * wt;
        wsum += wt;
    }
    SmA[i] = wsum > 0.0 ? sum / wsum : w0;
}
)";

		constexpr auto kSurfaceBlurY = R"(
[numthreads(8, 8, 1)]
void main(uint3 tid : SV_DispatchThreadID)
{
    if (tid.x >= W || tid.y >= H) { return; }
    uint i = tid.y * W + tid.x;
    float w0 = SmA[i];
    if (w0 <= 0.0) { SmB[i] = 0.0; return; }
    int r = (int)clamp(BlurWorld * PixelsPerMetre / w0, 1.0, 20.0);
    float sigma = max(float(r) * 0.5, 0.5);
    float sum = 0.0, wsum = 0.0;
    for (int y = -r; y <= r; ++y) {
        int qy = int(tid.y) + y;
        if (qy < 0 || qy >= int(H)) { continue; }
        float wd = SmA[uint(qy) * W + tid.x];
        if (wd <= 0.0) { continue; }
        float dz = (wd - w0) / 0.12;
        float wt = exp(-float(y * y) / (2.0 * sigma * sigma)) * exp(-dz * dz);
        sum += wd * wt;
        wsum += wt;
    }
    SmB[i] = wsum > 0.0 ? sum / wsum : w0;
}
)";

		constexpr auto kSurfaceShade = R"(
float Hash3(float3 p) { return frac(sin(dot(p, float3(127.1, 311.7, 74.7))) * 43758.5453); }
float Noise3(float3 p)
{
    float3 i = floor(p);
    float3 f = frac(p);
    f = f * f * (3.0 - 2.0 * f);
    float n000 = Hash3(i), n100 = Hash3(i + float3(1, 0, 0)), n010 = Hash3(i + float3(0, 1, 0)), n110 = Hash3(i + float3(1, 1, 0));
    float n001 = Hash3(i + float3(0, 0, 1)), n101 = Hash3(i + float3(1, 0, 1)), n011 = Hash3(i + float3(0, 1, 1)), n111 = Hash3(i + float3(1, 1, 1));
    return lerp(lerp(lerp(n000, n100, f.x), lerp(n010, n110, f.x), f.y), lerp(lerp(n001, n101, f.x), lerp(n011, n111, f.x), f.y), f.z);
}
float DepthOr(int2 q, float w0)
{
    float result = w0;
    if (q.x >= 0 && q.y >= 0 && q.x < int(W) && q.y < int(H)) {
        float w = SmB[uint(q.y) * W + uint(q.x)];
        if (w > 0.0 && abs(w - w0) <= 0.3) { result = w; }
    }
    return result;
}
[numthreads(8, 8, 1)]
void main(uint3 tid : SV_DispatchThreadID)
{
    if (tid.x >= W || tid.y >= H) { return; }
    uint i = tid.y * W + tid.x;
    float w = SmB[i];
    if (w <= 0.0) { return; }
    int2 px = int2(tid.xy);
    float3 P = WorldAt(px, w);
    float3 dx = WorldAt(px + int2(1, 0), DepthOr(px + int2(1, 0), w)) - WorldAt(px - int2(1, 0), DepthOr(px - int2(1, 0), w));
    float3 dy = WorldAt(px + int2(0, 1), DepthOr(px + int2(0, 1), w)) - WorldAt(px - int2(0, 1), DepthOr(px - int2(0, 1), w));
    float3 n = normalize(cross(dx, dy));
    float3 V = normalize(CamPos - P);
    if (dot(n, V) < 0.0) { n = -n; }
    uint mat = KeyMat(Key[i]);
    GpuProfile prof = Profiles[mat];
    uint count = Acc[i * 2];
    float heat = count > 0 ? float(Acc[i * 2 + 1]) / float(count) / 255.0 : 0.0;
    float thick = 1.0 - exp(-float(count) * 0.12);
    float3 L = normalize(float3(0.35, 0.25, 1.0));
    float3 Hv = normalize(L + V);
    float spec = pow(saturate(dot(n, Hv)), 90.0);
    float ndv = saturate(dot(n, V));
    float fres = 0.02 + 0.98 * pow(1.0 - ndv, 5.0);
    float4 background = Color[px];
    float3 scene = background.rgb;
    float3 col;
    float cover;
    if (prof.shape > 7.5) {
        // Stain (dried blood): flat, matte, a little gloss where it pooled thick.
        float3 base = float3(prof.r, prof.g, prof.b) * lerp(0.8, 1.1, Noise3(P * 9.0));
        float diffuse = 0.5 + 0.5 * saturate(dot(n, L));
        col = base * diffuse + spec * 0.08 * saturate(thick * 2.0);
        cover = saturate(thick * 5.0);
    } else if (prof.shape > 6.5) {
        // Pumice / scoria: frothed lava stone. Rough, matte, full of pits (colour from the profile).
        float3 q = P * 18.0;
        float3 qi = floor(q);
        float f1 = 9.0;
        for (int cz = -1; cz <= 1; ++cz) {
            for (int cy = -1; cy <= 1; ++cy) {
                for (int cx = -1; cx <= 1; ++cx) {
                    float3 c = qi + float3(cx, cy, cz);
                    float3 fp = c + float3(Hash3(c), Hash3(c + 17.1), Hash3(c + 41.7));
                    f1 = min(f1, length(q - fp));
                }
            }
        }
        float pit = 1.0 - smoothstep(0.18, 0.42, f1);
        float3 stone = float3(prof.r, prof.g, prof.b) * lerp(0.85, 1.05, Noise3(P * 6.0));
        float diffuse = 0.35 + 0.65 * saturate(dot(n, L));
        col = stone * diffuse * (1.0 - 0.65 * pit);
        cover = saturate(thick * 6.0);
        float keepP = heat * 1.3;
        float ndP = Noise3(P * 5.0 + 7.3);
        col += float3(0.55, 0.30, 1.0) * 1.6 * smoothstep(keepP - 0.08, keepP, ndP) * step(ndP, keepP);
        cover *= step(ndP, keepP);
    } else if (prof.shape > 5.5) {
        // Cohesive clump (waste): opaque, matte, bumpy, slightly damp.
        float bump = Noise3(P * 14.0) * 0.6 + Noise3(P * 31.0) * 0.4;
        float3 base = float3(prof.r, prof.g, prof.b) * lerp(0.65, 1.1, bump);
        float diffuse = 0.35 + 0.65 * saturate(dot(n, L));
        col = base * diffuse + spec * 0.12 + fres * 0.04;
        cover = saturate(thick * 4.0);
    } else if (prof.shape > 4.5) {
        // Hardened melt (obsidian): rigid volcanic glass, not a wet sheet. Flat
        // conchoidal facets from 3D Voronoi cells (each its own tilt and glint),
        // dark fracture lines where facets meet, faint grey-brown banding, a
        // hard dry highlight instead of a wet Fresnel sheen ("looks like oil").
        float3 q = P * 3.5;
        float3 qi = floor(q);
        float f1 = 9.0, f2 = 9.0;
        float3 cellId = qi;
        for (int cz = -1; cz <= 1; ++cz) {
            for (int cy = -1; cy <= 1; ++cy) {
                for (int cx = -1; cx <= 1; ++cx) {
                    float3 c = qi + float3(cx, cy, cz);
                    float3 fp = c + float3(Hash3(c), Hash3(c + 17.1), Hash3(c + 41.7));
                    float dd = length(q - fp);
                    if (dd < f1) { f2 = f1; f1 = dd; cellId = c; }
                    else if (dd < f2) { f2 = dd; }
                }
            }
        }
        float3 tilt = float3(Hash3(cellId + 3.3), Hash3(cellId + 9.9), Hash3(cellId + 27.7)) * 2.0 - 1.0;
        float3 nf = normalize(n * 0.55 + tilt * 0.45);
        float edgeLine = 1.0 - smoothstep(0.03, 0.09, f2 - f1);
        float band = Noise3(float3(P.x * 0.7, P.y * 0.7, P.z * 6.0));
        float3 glass = lerp(float3(0.018, 0.017, 0.020), float3(0.055, 0.048, 0.042), band * 0.6);
        float diffuse = 0.4 + 0.6 * saturate(dot(nf, L));
        float3 Hf = normalize(L + V);
        float glint = pow(saturate(dot(nf, Hf)), 160.0) * 2.2;
        float rim = pow(1.0 - saturate(dot(nf, V)), 4.0) * 0.12;
        col = glass * diffuse * (1.0 - 0.6 * edgeLine) + glint * (1.0 - edgeLine) + rim;
        cover = saturate(thick * 6.0);
        // Magic stone fades: in its last 12 s it dissolves in noisy patches
        // with a faint arcane glow on the dissolving edge.
        float keep = heat * 1.3;
        float nd = Noise3(P * 5.0 + 7.3);
        float edge = smoothstep(keep - 0.08, keep, nd) * step(nd, keep);
        col += float3(0.55, 0.30, 1.0) * 1.6 * edge;
        cover *= step(nd, keep);
    } else if (prof.a > 1.0) {
        // Lava: a dark, glossy basalt skin broken by a network of glowing
        // cracks (ridged noise), not a glowing body with dark blotches ("looks
        // like a baked potato"). Cracks are wide and orange while hot and
        // thick, thin and deep red as it cools; thin rims cool first. Glow is
        // kept below the point where red clips to yellow-white.
        float glow = prof.a - 1.0;
        float t = heat;
        float n1 = Noise3(P * 2.2);
        float n2 = Noise3(P * 7.0 + 13.1);
        float ridge = 1.0 - abs(n1 * 2.0 - 1.0) + (n2 - 0.5) * 0.18;
        float crackW = lerp(0.05, 0.30, t) * saturate(thick * 1.5);
        float crack = smoothstep(1.0 - crackW, 1.0 - crackW * 0.35, ridge);
        float nearCrack = smoothstep(1.0 - crackW * 2.8, 1.0 - crackW, ridge);
        float3 hotCol = lerp(float3(0.55, 0.04, 0.0), float3(1.0, 0.27, 0.03), t);
        float3 emis = hotCol * glow * 0.6 * (0.35 + 0.65 * t);
        float3 basalt = float3(0.055, 0.050, 0.047) * (0.45 + 0.55 * saturate(dot(n, L)));
        float3 skin = basalt + hotCol * glow * 0.10 * nearCrack * t + spec * 0.35;
        float molten = smoothstep(0.88, 1.0, t) * smoothstep(0.45, 0.75, Noise3(P * 1.1 + 3.7)) * saturate(thick * 2.0);
        col = lerp(skin, emis, saturate(crack + molten));
        cover = saturate(thick * 4.0);
    } else {
        float3 tint = float3(prof.r, prof.g, prof.b);
        // Pooled liquid absorbs more light than a film. Limit the grazing
        // path length so shallow streams keep some background detail.
        float visc = saturate(prof.viscosity);
        float path = thick * (1.0 + 0.65 * (1.0 - ndv) + 0.45 * visc);
        float3 trans = exp2(-path * (0.18 + 2.5 * (1.0 - saturate(tint))));
        float diffuse = 0.25 + 0.75 * saturate(dot(n, L));
        float3 body = scene * trans + tint * (1.0 - trans) * diffuse * (0.22 + 0.33 * visc);
        // Approximate the reflected hemisphere locally, without reading
        // adjacent pixels being written by other threads in this pass.
        float sky = saturate(reflect(-V, n).z * 0.5 + 0.5);
        float3 env = lerp(float3(0.09, 0.08, 0.07), float3(0.46, 0.58, 0.72), sky);
        env *= 0.3 + 0.7 * saturate(dot(scene, float3(0.6, 2.1, 0.3)));
        float lobe = pow(saturate(dot(n, Hv)), lerp(128.0, 18.0, visc));
        col = lerp(body, env, fres) + lobe * lerp(1.35, 0.24, visc);
        cover = saturate(thick * 3.0);
    }
    Color[px] = float4(lerp(scene, col, cover), background.a);
}
)";

		constexpr auto kReduceShader = R"(
struct Particle { float3 pos; uint material; float3 vel; float alive; };
cbuffer SimParams : register(b0)
{
    float3 Origin; float VoxelSize;
    uint Dim; uint LiveCount; uint IncomingCount; uint Capacity;
    float Dt; float Gravity; float Bounce; float KernelRadius;
    float RestDensity; float Pressure; float ViscScale; float TensionScale;
    uint HashSize; uint SphEnabled; uint SplatWidth; uint SplatHeight;
    float CameraNear; float CameraFar; float CameraFov; float InvertedDepth;
    float4x4 WorldToCam;
    float SplatRadius; uint ReactEnabled; uint Frame; uint GridDim;
};
RWStructuredBuffer<Particle> Particles : register(u0);
RWStructuredBuffer<uint> GridCount : register(u1);
RWStructuredBuffer<uint> GridMat : register(u2);

[numthreads(64, 1, 1)]
void main(uint3 tid : SV_DispatchThreadID)
{
    if (tid.x >= LiveCount || GridDim == 0) { return; }
    Particle p = Particles[tid.x];
    if (p.alive <= 0.0) { return; }
    float cell = VoxelSize * max(float(Dim) / float(GridDim), 1.0);
    int3 gc = int3(floor((p.pos - Origin) / cell));
    if (any(gc < 0) || any(gc >= int(GridDim))) { return; }
    uint i = uint(gc.x) + GridDim * (uint(gc.y) + GridDim * uint(gc.z));
    uint old;
    InterlockedAdd(GridCount[i], 1, old);
    GridMat[i] = p.material & 2047u;
}
)";

		constexpr auto kCompactShader = R"(
struct Particle { float3 pos; uint material; float3 vel; float alive; };
cbuffer SimParams : register(b0)
{
    float3 Origin; float VoxelSize;
    uint Dim; uint LiveCount; uint IncomingCount; uint Capacity;
};
RWStructuredBuffer<Particle> Particles : register(u0);
RWStructuredBuffer<Particle> Compact : register(u1);
RWStructuredBuffer<uint> CompactCount : register(u2);

[numthreads(64, 1, 1)]
void main(uint3 tid : SV_DispatchThreadID)
{
    if (tid.x >= LiveCount) { return; }
    Particle p = Particles[tid.x];
    if (p.alive <= 0.0) { return; }
    uint slot;
    InterlockedAdd(CompactCount[0], 1, slot);
    if (slot >= Capacity) { return; }
    Compact[slot] = p;
}
)";

		constexpr auto kKillTailShader = R"(
struct Particle { float3 pos; uint material; float3 vel; float alive; };
cbuffer SimParams : register(b0)
{
    float3 Origin; float VoxelSize;
    uint Dim; uint LiveCount; uint IncomingCount; uint Capacity;
};
RWStructuredBuffer<Particle> Particles : register(u0);
RWStructuredBuffer<Particle> Compact : register(u1);
RWStructuredBuffer<uint> Counter : register(u2);

[numthreads(64, 1, 1)]
void main(uint3 tid : SV_DispatchThreadID)
{
    uint n = Counter[0];
    if (tid.x >= n && tid.x < LiveCount) {
        Particle p = Particles[tid.x];
        p.alive = 0.0;
        Particles[tid.x] = p;
    }
}
)";

		template <class T>
		void SafeRelease(T*& a_ptr) noexcept
		{
			if (a_ptr) {
				a_ptr->Release();
				a_ptr = nullptr;
			}
		}

		[[nodiscard]] ID3DBlob* Compile(const char* a_src, const char* a_name)
		{
			const auto module = ::LoadLibraryW(L"d3dcompiler_47.dll");
			if (!module) {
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
				a_src, std::strlen(a_src), a_name, nullptr, nullptr, "main", "cs_5_1", 0, 0, &code, &errors);
			if (FAILED(hr)) {
				REX::WARN(
					"[Particles] {} compile failed ({:#x}): {}",
					a_name,
					static_cast<std::uint32_t>(hr),
					errors ? static_cast<const char*>(errors->GetBufferPointer()) : "no diagnostic");
			}
			SafeRelease(errors);
			::FreeLibrary(module);
			return SUCCEEDED(hr) ? code : nullptr;
		}

		[[nodiscard]] ID3D12RootSignature* CreateRoot(
			ID3D12Device*  a_device,
			std::uint32_t  a_srvCount,
			std::uint32_t  a_uavCount)
		{
			D3D12_DESCRIPTOR_RANGE srv{};
			srv.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
			srv.NumDescriptors = a_srvCount;
			srv.OffsetInDescriptorsFromTableStart = 0;

			D3D12_DESCRIPTOR_RANGE uav{};
			uav.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
			uav.NumDescriptors = a_uavCount;
			uav.OffsetInDescriptorsFromTableStart = 0;

			D3D12_ROOT_PARAMETER params[3]{};
			params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
			params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

			params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
			params[1].DescriptorTable.NumDescriptorRanges = 1;
			params[1].DescriptorTable.pDescriptorRanges = &srv;
			params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

			params[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
			params[2].DescriptorTable.NumDescriptorRanges = 1;
			params[2].DescriptorTable.pDescriptorRanges = &uav;
			params[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

			D3D12_ROOT_SIGNATURE_DESC desc{};
			desc.NumParameters = 3;
			desc.pParameters = params;

			const auto module = ::GetModuleHandleW(L"d3d12.dll");
			const auto serialize = module
			                         ? reinterpret_cast<PFN_D3D12_SERIALIZE_ROOT_SIGNATURE>(
									   ::GetProcAddress(module, "D3D12SerializeRootSignature"))
			                         : nullptr;
			if (!serialize) {
				return nullptr;
			}
			ID3DBlob* blob{ nullptr };
			ID3DBlob* errors{ nullptr };
			if (FAILED(serialize(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &errors))) {
				SafeRelease(errors);
				return nullptr;
			}
			SafeRelease(errors);
			ID3D12RootSignature* signature{ nullptr };
			const auto hr = a_device->CreateRootSignature(
				0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&signature));
			SafeRelease(blob);
			return SUCCEEDED(hr) ? signature : nullptr;
		}

		[[nodiscard]] ID3D12RootSignature* SerializeRoot(
			ID3D12Device*                    a_device,
			const D3D12_ROOT_SIGNATURE_DESC& a_desc);

		struct GpuHydroForce
		{
			float         px, py, pz, radius;
			float         dx, dy, dz, strength;
			std::uint32_t kind;
			float         tempC;
			float         pad0;
			float         pad1;
		};
		static_assert(sizeof(GpuHydroForce) == 48);

		[[nodiscard]] ID3D12RootSignature* CreateIntegrateRoot(ID3D12Device* a_device)
		{
			D3D12_DESCRIPTOR_RANGE srv{};
			srv.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
			srv.NumDescriptors = 2;
			D3D12_DESCRIPTOR_RANGE uav{};
			uav.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
			uav.NumDescriptors = 1;
			D3D12_ROOT_PARAMETER params[5]{};
			params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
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
			params[3].Descriptor.ShaderRegister = 2;
			params[3].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
			params[4].ParameterType = D3D12_ROOT_PARAMETER_TYPE_UAV;  // AbsorbCounts (u1)
			params[4].Descriptor.ShaderRegister = 1;
			params[4].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
			D3D12_ROOT_SIGNATURE_DESC desc{};
			desc.NumParameters = 5;
			desc.pParameters = params;
			return SerializeRoot(a_device, desc);
		}

		[[nodiscard]] ID3D12RootSignature* SerializeRoot(
			ID3D12Device*                 a_device,
			const D3D12_ROOT_SIGNATURE_DESC& a_desc)
		{
			const auto module = ::GetModuleHandleW(L"d3d12.dll");
			const auto serialize = module
			                         ? reinterpret_cast<PFN_D3D12_SERIALIZE_ROOT_SIGNATURE>(
									   ::GetProcAddress(module, "D3D12SerializeRootSignature"))
			                         : nullptr;
			if (!serialize) {
				return nullptr;
			}
			ID3DBlob* blob{ nullptr };
			ID3DBlob* errors{ nullptr };
			if (FAILED(serialize(&a_desc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, &errors))) {
				SafeRelease(errors);
				return nullptr;
			}
			SafeRelease(errors);
			ID3D12RootSignature* signature{ nullptr };
			const auto hr = a_device->CreateRootSignature(
				0, blob->GetBufferPointer(), blob->GetBufferSize(), IID_PPV_ARGS(&signature));
			SafeRelease(blob);
			return SUCCEEDED(hr) ? signature : nullptr;
		}

		[[nodiscard]] ID3D12RootSignature* CreateSphRoot(ID3D12Device* a_device)
		{
			D3D12_ROOT_PARAMETER params[7]{};
			params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
			params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
			params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
			params[1].Descriptor.ShaderRegister = 0;
			params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
			params[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
			params[2].Descriptor.ShaderRegister = 1;
			params[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
			for (UINT i = 0; i < 4; ++i) {
				params[3 + i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_UAV;
				params[3 + i].Descriptor.ShaderRegister = i;
				params[3 + i].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
			}
			D3D12_ROOT_SIGNATURE_DESC desc{};
			desc.NumParameters = 7;
			desc.pParameters = params;
			return SerializeRoot(a_device, desc);
		}

		[[nodiscard]] ID3D12RootSignature* CreateSplatRoot(ID3D12Device* a_device, bool lens = false, unsigned words=20)
		{
			D3D12_DESCRIPTOR_RANGE srv{};
			srv.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
			srv.NumDescriptors = 2;
			D3D12_DESCRIPTOR_RANGE uav{};
			uav.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
			uav.NumDescriptors = 1;
			D3D12_ROOT_PARAMETER params[5]{};
			params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
			params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
			params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
			params[1].DescriptorTable.NumDescriptorRanges = 1;
			params[1].DescriptorTable.pDescriptorRanges = &srv;
			params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
			params[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
			params[2].Descriptor.ShaderRegister = 2;
			params[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
			params[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
			params[3].DescriptorTable.NumDescriptorRanges = 1;
			params[3].DescriptorTable.pDescriptorRanges = &uav;
			params[3].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
			params[4].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
			params[4].Descriptor.ShaderRegister = 3;
			params[4].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
			if (lens) {
                params[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_UAV;
                params[2].Descriptor.ShaderRegister = 1;
                params[4].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
                params[4].Constants = {1, 0, words};
            }
            D3D12_ROOT_SIGNATURE_DESC desc{};
			desc.NumParameters = 5;
			desc.pParameters = params;
			return SerializeRoot(a_device, desc);
		}

		[[nodiscard]] ID3D12RootSignature* CreateSurfaceRoot(ID3D12Device* a_device)
		{
			D3D12_DESCRIPTOR_RANGE srv{};
			srv.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
			srv.NumDescriptors = 2;
			D3D12_DESCRIPTOR_RANGE uav{};
			uav.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
			uav.NumDescriptors = 1;
			D3D12_ROOT_PARAMETER params[9]{};
			params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
			params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
			params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
			params[1].DescriptorTable.NumDescriptorRanges = 1;
			params[1].DescriptorTable.pDescriptorRanges = &srv;
			params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
			params[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
			params[2].Descriptor.ShaderRegister = 2;
			params[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
			params[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
			params[3].DescriptorTable.NumDescriptorRanges = 1;
			params[3].DescriptorTable.pDescriptorRanges = &uav;
			params[3].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
			for (UINT i = 0; i < 4; ++i) {
				params[4 + i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_UAV;
				params[4 + i].Descriptor.ShaderRegister = 1 + i;
				params[4 + i].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
			}
			params[8].ParameterType = D3D12_ROOT_PARAMETER_TYPE_SRV;
			params[8].Descriptor.ShaderRegister = 3;
			params[8].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
			D3D12_ROOT_SIGNATURE_DESC desc{};
			desc.NumParameters = 9;
			desc.pParameters = params;
			return SerializeRoot(a_device, desc);
		}

		[[nodiscard]] ID3D12RootSignature* CreateReduceRoot(ID3D12Device* a_device)
		{
			D3D12_ROOT_PARAMETER params[4]{};
			params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
			params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
			for (UINT i = 0; i < 3; ++i) {
				params[1 + i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_UAV;
				params[1 + i].Descriptor.ShaderRegister = i;
				params[1 + i].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
			}
			D3D12_ROOT_SIGNATURE_DESC desc{};
			desc.NumParameters = 4;
			desc.pParameters = params;
			return SerializeRoot(a_device, desc);
		}

		[[nodiscard]] ID3D12PipelineState* CreatePso(
			ID3D12Device*        a_device,
			ID3D12RootSignature* a_root,
			ID3DBlob*            a_cs)
		{
			if (!a_device || !a_root || !a_cs) {
				return nullptr;
			}
			D3D12_COMPUTE_PIPELINE_STATE_DESC pso{};
			pso.pRootSignature = a_root;
			pso.CS.pShaderBytecode = a_cs->GetBufferPointer();
			pso.CS.BytecodeLength = a_cs->GetBufferSize();
			ID3D12PipelineState* out{ nullptr };
			if (FAILED(a_device->CreateComputePipelineState(&pso, IID_PPV_ARGS(&out)))) {
				return nullptr;
			}
			return out;
		}

		void UavBarrier(ID3D12GraphicsCommandList* a_list, ID3D12Resource* a_res)
		{
			D3D12_RESOURCE_BARRIER b{};
			b.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
			b.UAV.pResource = a_res;
			a_list->ResourceBarrier(1, &b);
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

		[[nodiscard]] DXGI_FORMAT TypedUavFormat(DXGI_FORMAT a_format) noexcept
		{
			switch (a_format) {
			case DXGI_FORMAT_R16G16B16A16_TYPELESS:
				return DXGI_FORMAT_R16G16B16A16_FLOAT;
			case DXGI_FORMAT_R8G8B8A8_TYPELESS:
				return DXGI_FORMAT_R8G8B8A8_UNORM;
			case DXGI_FORMAT_B8G8R8A8_TYPELESS:
				return DXGI_FORMAT_B8G8R8A8_UNORM;
			case DXGI_FORMAT_R10G10B10A2_TYPELESS:
				return DXGI_FORMAT_R10G10B10A2_UNORM;
			case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
			case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
			case DXGI_FORMAT_UNKNOWN:
				return DXGI_FORMAT_UNKNOWN;
			default:
				return a_format;
			}
		}

		void Transition(
			ID3D12GraphicsCommandList* a_list,
			ID3D12Resource*            a_res,
			D3D12_RESOURCE_STATES      a_before,
			D3D12_RESOURCE_STATES      a_after)
		{
			if (!a_list || !a_res || a_before == a_after) {
				return;
			}
			D3D12_RESOURCE_BARRIER b{};
			b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
			b.Transition.pResource = a_res;
			b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
			b.Transition.StateBefore = a_before;
			b.Transition.StateAfter = a_after;
			a_list->ResourceBarrier(1, &b);
		}

		[[nodiscard]] ID3D12Resource* PickSplatTarget(const DepthHook::Frame& a_frame) noexcept
		{
			auto tryOne = [](void* a_ptr) -> ID3D12Resource* {
				if (!a_ptr) {
					return nullptr;
				}
				auto* res = static_cast<ID3D12Resource*>(a_ptr);
				const auto desc = res->GetDesc();
				if (!(desc.Flags & D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS)) {
					return nullptr;
				}
				// A 1x1 exposure or LUT texture is never the frame.
				if (desc.Width < 64 || desc.Height < 64) {
					return nullptr;
				}
				if (TypedUavFormat(desc.Format) == DXGI_FORMAT_UNKNOWN) {
					return nullptr;
				}
				return res;
			};
			if (auto* output = tryOne(a_frame.outputResource)) {
				return output;
			}
			return tryOne(a_frame.colorResource);
		}

		// Can the splat pass make its two views on these resources? The answer
		// is kept per pair (the pointers change on a resolution switch) and the
		// first answer for each pair is logged with what was found.
		[[nodiscard]] bool SplatViewsValid(ID3D12Resource* a_target, ID3D12Resource* a_depth);

		struct State
		{
			ID3D12Device*              device{ nullptr };
			ID3D12RootSignature*       spawnRoot{ nullptr };
			ID3D12RootSignature*       integrateRoot{ nullptr };
			ID3D12RootSignature*       sphRoot{ nullptr };
			ID3D12RootSignature*       splatRoot{ nullptr };
			ID3D12RootSignature*       reduceRoot{ nullptr };
			ID3D12RootSignature*       compactRoot{ nullptr };
			ID3D12PipelineState*       spawnPso{ nullptr };
			ID3D12PipelineState*       integratePso{ nullptr };
			ID3D12PipelineState*       hashPso{ nullptr };
			ID3D12PipelineState*       densityPso{ nullptr };
			ID3D12PipelineState*       forcePso{ nullptr };
			ID3D12PipelineState*       reactPso{ nullptr };
			ID3D12PipelineState*       splatPso{ nullptr };
            ID3D12RootSignature* lensRoot{};
            ID3D12PipelineState* lensPso{};
            ID3D12RootSignature* lightRoot{};
            ID3D12PipelineState* lightPso{};
            ID3D12PipelineState* uploadPso{};
            ID3D12Resource* shadowMap{};
            ID3D12Resource* lensTile{};
			// Screen-space liquid surface.
			bool                       surface{ true };
			float                      surfaceRadius{ 0.07f };
			float                      surfaceBlur{ 0.10f };
			ID3D12RootSignature*       surfaceRoot{ nullptr };
			ID3D12PipelineState*       surfClearPso{ nullptr };
			ID3D12PipelineState*       surfSplatPso{ nullptr };
			ID3D12PipelineState*       surfBlurXPso{ nullptr };
			ID3D12PipelineState*       surfBlurYPso{ nullptr };
			ID3D12PipelineState*       surfShadePso{ nullptr };
			ID3D12Resource*            surfKey{ nullptr };
			ID3D12Resource*            surfAcc{ nullptr };
			ID3D12Resource*            surfA{ nullptr };
			ID3D12Resource*            surfB{ nullptr };
			ID3D12Resource*            surfCbv{ nullptr };
			void*                      surfCbvMapped{ nullptr };
			std::uint32_t              surfW{ 0 };
			std::uint32_t              surfH{ 0 };
			std::vector<std::pair<ID3D12Resource*, std::uint64_t>> surfRetired;
			bool                       loggedSurface{ false };
			// AutoScale: live-particle cap follows the frame rate.
			bool                       autoScale{ true };
			float                      targetFps{ 60.0f };
			std::uint32_t              minParticles{ 8192 };
			std::uint32_t              softCap{ 0 };
			float                      emaFrame{ 0.0f };
			float                      scaleTimer{ 0.0f };
			int                        scaleLogs{ 0 };
			ID3D12QueryHeap*           tsHeap{ nullptr };
			ID3D12Resource*            tsReadback{ nullptr };
			void*                      tsMapped{ nullptr };
			std::uint64_t              tsFreq{ 0 };
			float                      liquidMs{ 0.0f };
			ID3D12PipelineState*       reducePso{ nullptr };
			ID3D12PipelineState*       compactPso{ nullptr };
			ID3D12PipelineState*       killTailPso{ nullptr };
			ID3D12Resource*            particles{ nullptr };
			ID3D12Resource*            compact{ nullptr };
			ID3D12Resource*            incoming{ nullptr };
			ID3D12Resource*            counter{ nullptr };
			ID3D12Resource*            compactCount{ nullptr };
			ID3D12Resource*            cbv{ nullptr };
			ID3D12Resource*            profiles{ nullptr };
			ID3D12Resource*            hydro{ nullptr };
			ID3D12Resource*            reactions{ nullptr };
			ID3D12Resource*            hashHead{ nullptr };
			ID3D12Resource*            hashNext{ nullptr };
			ID3D12Resource*            density{ nullptr };
			ID3D12Resource*            grid{ nullptr };
			ID3D12Resource*            readback[kReadbackSlots]{};
			ID3D12Resource*            packedReadback[kReadbackSlots]{};
			ID3D12DescriptorHeap*      shaderHeap{ nullptr };
			ID3D12DescriptorHeap*      cpuHeap{ nullptr };
			D3D12_GPU_DESCRIPTOR_HANDLE incomingSrvGpu{};
			D3D12_GPU_DESCRIPTOR_HANDLE occupancySrvGpu{};
			D3D12_GPU_DESCRIPTOR_HANDLE profilesSrvGpu{};
			D3D12_GPU_DESCRIPTOR_HANDLE particleUavGpu{};
			D3D12_GPU_DESCRIPTOR_HANDLE splatSrvGpu{};
			D3D12_GPU_DESCRIPTOR_HANDLE colorUavGpu{};
			D3D12_GPU_DESCRIPTOR_HANDLE compactUavGpu{};
			D3D12_GPU_DESCRIPTOR_HANDLE compactCountUavGpu{};
			D3D12_CPU_DESCRIPTOR_HANDLE incomingSrvCpu{};
			D3D12_CPU_DESCRIPTOR_HANDLE occupancySrvCpu{};
			D3D12_CPU_DESCRIPTOR_HANDLE profilesSrvCpu{};
			D3D12_CPU_DESCRIPTOR_HANDLE particleUavCpu{};
			D3D12_CPU_DESCRIPTOR_HANDLE counterUavCpu{};
			D3D12_CPU_DESCRIPTOR_HANDLE counterUavCpuClear{};
			D3D12_GPU_DESCRIPTOR_HANDLE counterUavGpu{};
			D3D12_CPU_DESCRIPTOR_HANDLE hashHeadUavCpu{};
			D3D12_CPU_DESCRIPTOR_HANDLE hashHeadUavCpuClear{};
			D3D12_GPU_DESCRIPTOR_HANDLE hashHeadUavGpu{};
			D3D12_CPU_DESCRIPTOR_HANDLE densityUavCpu{};
			D3D12_CPU_DESCRIPTOR_HANDLE densityUavCpuClear{};
			D3D12_GPU_DESCRIPTOR_HANDLE densityUavGpu{};
			D3D12_CPU_DESCRIPTOR_HANDLE gridCountUavCpu{};
			D3D12_CPU_DESCRIPTOR_HANDLE gridCountUavCpuClear{};
			D3D12_GPU_DESCRIPTOR_HANDLE gridCountUavGpu{};
			D3D12_CPU_DESCRIPTOR_HANDLE gridMatUavCpu{};
			D3D12_CPU_DESCRIPTOR_HANDLE gridMatUavCpuClear{};
			D3D12_GPU_DESCRIPTOR_HANDLE gridMatUavGpu{};
			D3D12_CPU_DESCRIPTOR_HANDLE particleSrvCpu{};
			D3D12_CPU_DESCRIPTOR_HANDLE depthSrvCpu{};
			D3D12_CPU_DESCRIPTOR_HANDLE colorUavCpu{};
			D3D12_CPU_DESCRIPTOR_HANDLE compactUavCpu{};
			D3D12_CPU_DESCRIPTOR_HANDLE compactUavCpuClear{};
			D3D12_CPU_DESCRIPTOR_HANDLE compactCountUavCpu{};
			D3D12_CPU_DESCRIPTOR_HANDLE compactCountUavCpuClear{};
			void*                      incomingMapped{ nullptr };
			void*                      cbvMapped{ nullptr };
			void*                      profilesMapped{ nullptr };
			void*                      hydroMapped{ nullptr };
			void*                      reactionsMapped{ nullptr };
			GpuHydroForce              hydroCpu[kMaxHydroForces]{};
			GpuHydroForce              actorCpu[kMaxActorCapsules]{};  // kind 4 capsules, after the hydro forces
			void*                      readbackMapped[kReadbackSlots]{};
			void*                      packedMapped[kReadbackSlots]{};
			// Absorbers: cumulative per-absorber counters (GPU) and their readbacks.
			ID3D12Resource*            absorbCounts{ nullptr };
			ID3D12Resource*            absorbReadback[kReadbackSlots]{};
			void*                      absorbMapped[kReadbackSlots]{};
			bool                       absorbFresh[kReadbackSlots]{};
			std::uint32_t              descriptorSize{ 0 };
			std::uint32_t              capacity{ 65536 };
			std::uint32_t              live{ 0 };
			std::uint32_t              packed{ 0 };
			std::uint32_t              spawnHist[kReadbackSlots]{};
			std::uint32_t              maxIncoming{ 8192 };
			float                      gravity{ -9.8f };
			float                      bounce{ 0.35f };
			float                      spread{ 0.15f };
			float                      kernelRadius{ 0.55f };
			float                      restDensity{ 4.0f };
			float                      pressure{ 50.0f };
			float                      viscScale{ 1.2f };
			float                      tensionScale{ 0.40f };
			float                      splatRadius{ 0.22f };
			float                      lifetime{ 18.0f };
			float                      evaporate{ 90.0f };  // liquids that turn to vapour (water -> mist)
			std::uint64_t              ticks{ 0 };
			bool                       clearGpu{ false };
			bool                       slotFresh[kReadbackSlots]{};  // readback slot holds a count copied since the last clear
			bool                       sph{ true };
			bool                       splat{ true };
			bool                       react{ true };
			bool                       queryGrid{ true };
			bool                       compactEnabled{ true };
			bool                       invertedDepth{ true };
			bool                       loggedSplat{ false };
			float                      vortexX{ 0.0f };
			float                      vortexY{ 0.0f };
			float                      vortexZ{ 0.0f };
			float                      vortexRadius{ 0.0f };
			float                      vortexPull{ 0.0f };
			float                      vortexSpin{ 0.0f };
			float                      vortexLift{ 0.0f };
			float                      vortexOn{ 0.0f };
			float                      cullX{ 0.0f };
			float                      cullY{ 0.0f };
			float                      cullZ{ 0.0f };
			float                      cullRadiusSq{ 0.0f };
			std::uint32_t              cullMaterial{ 0xFFFFFFFFu };
		};

		State g_state;
		std::mutex g_mutex;
		std::mutex g_spawnMutex;
		std::vector<GpuParticle> g_spawned;
		bool g_ready{ false };

		struct CoarseSnap
		{
			std::uint32_t count[kGridCells];
			std::uint32_t mat[kGridCells];
			float         origin[3]{};
			float         voxel{ 0.25f };
			std::uint32_t occDim{ 128 };
			std::uint32_t gridDim{ kGridDim };
			bool          valid{ false };
		};

		CoarseSnap g_snap[2];
		std::atomic<int> g_snapRead{ 0 };

		bool SplatViewsValid(ID3D12Resource* a_target, ID3D12Resource* a_depth)
		{
			static ID3D12Resource* s_target = nullptr;
			static ID3D12Resource* s_depth = nullptr;
			static bool            s_valid = false;
			if (a_target == s_target && a_depth == s_depth) {
				return s_valid;
			}
			s_target = a_target;
			s_depth = a_depth;

			const auto  t = a_target->GetDesc();
			const auto  d = a_depth->GetDesc();
			const auto  uavFmt = TypedUavFormat(t.Format);
			const char* why = nullptr;

			D3D12_FEATURE_DATA_FORMAT_SUPPORT support{};
			support.Format = uavFmt;
			const bool asked = SUCCEEDED(g_state.device->CheckFeatureSupport(
				D3D12_FEATURE_FORMAT_SUPPORT, &support, sizeof(support)));

			if (t.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D) {
				why = "the colour target is not a 2D texture";
			} else if (t.SampleDesc.Count != 1) {
				why = "the colour target is multisampled";
			} else if (!(t.Flags & D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS)) {
				why = "the colour target does not allow unordered access";
			} else if (!asked || !(support.Support1 & D3D12_FORMAT_SUPPORT1_TYPED_UNORDERED_ACCESS_VIEW)) {
				why = "the colour format cannot be an unordered-access view";
			} else if (!(support.Support2 & D3D12_FORMAT_SUPPORT2_UAV_TYPED_LOAD) ||
					   !(support.Support2 & D3D12_FORMAT_SUPPORT2_UAV_TYPED_STORE)) {
				why = "the colour format cannot be read and written as an unordered-access view";  // the splat blends
			} else if (d.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D) {
				why = "the depth buffer is not a 2D texture";
			} else if (d.SampleDesc.Count != 1) {
				why = "the depth buffer is multisampled";
			} else if (d.Flags & D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE) {
				why = "the depth buffer denies shader reads";
			} else if (d.Format != DXGI_FORMAT_R32_TYPELESS && d.Format != DXGI_FORMAT_R32_FLOAT &&
					   d.Format != DXGI_FORMAT_R32G8X24_TYPELESS && d.Format != DXGI_FORMAT_R24G8_TYPELESS &&
					   d.Format != DXGI_FORMAT_R16_TYPELESS && d.Format != DXGI_FORMAT_R16_UNORM) {
				why = "the depth buffer has a fixed depth format, which cannot be read as a texture";
			}

			s_valid = why == nullptr;
			REX::INFO(
				"[Particles] splat target {}x{} format {} (view {}) flags {:#x} mips {} array {}; depth {}x{} format {} flags {:#x}; "
				"view support {:#x}/{:#x}: {}{}.",
				t.Width, t.Height, static_cast<int>(t.Format), static_cast<int>(uavFmt), static_cast<unsigned>(t.Flags),
				t.MipLevels, t.DepthOrArraySize, d.Width, d.Height, static_cast<int>(d.Format), static_cast<unsigned>(d.Flags),
				static_cast<unsigned>(support.Support1), static_cast<unsigned>(support.Support2),
				s_valid ? "drawing particles into it" : "NOT drawing particles (they still simulate): ", why ? why : "");
			return s_valid;
		}

		void PublishEmpty() noexcept
		{
			const int w = 1 - g_snapRead.load(std::memory_order_relaxed);
			auto& s = g_snap[w];
			std::memset(s.count, 0, sizeof(s.count));
			std::memset(s.mat, 0xFF, sizeof(s.mat));
			s.valid = true;
			g_snapRead.store(w, std::memory_order_release);
		}

		[[nodiscard]] int WorldIndex(const CoarseSnap& a_s, float a_x, float a_y, float a_z) noexcept
		{
			if (!a_s.valid || a_s.gridDim == 0 || a_s.voxel <= 0.0f) {
				return -1;
			}
			const float cell = a_s.voxel *
			                   (static_cast<float>(a_s.occDim) / static_cast<float>(a_s.gridDim));
			const int gx = static_cast<int>(std::floor((a_x - a_s.origin[0]) / cell));
			const int gy = static_cast<int>(std::floor((a_y - a_s.origin[1]) / cell));
			const int gz = static_cast<int>(std::floor((a_z - a_s.origin[2]) / cell));
			const int d = static_cast<int>(a_s.gridDim);
			if (gx < 0 || gy < 0 || gz < 0 || gx >= d || gy >= d || gz >= d) {
				return -1;
			}
			return gx + d * (gy + d * gz);
		}

		constexpr std::uint32_t kOffloadBurst = 64;

		[[nodiscard]] float Hash01(std::uint32_t a_x) noexcept
		{
			a_x ^= a_x >> 16;
			a_x *= 0x7feb352du;
			a_x ^= a_x >> 15;
			a_x *= 0x846ca68bu;
			a_x ^= a_x >> 16;
			return static_cast<float>(a_x >> 8) * (1.0f / 16777215.0f);
		}

		void ExpandBurst(
			const Emit::Burst&        a_burst,
			float                     a_spreadMul,
			float                     a_spread,
			std::uint32_t             a_cap,
			std::vector<GpuParticle>& a_out)
		{
			float life = a_burst.lifetime;
			if (life == 0.0f) {
				life = Catalog::ResidueSeconds(a_burst.material);
			}
			if (life == 0.0f) {
				const bool magic = a_burst.magic || Catalog::MagicBorn(a_burst.material);
				life = (!magic && Catalog::PersistsByDefault(a_burst.material)) ? -1.0f : g_state.lifetime;
				// Water and other liquids whose successor is a vapour used the
				// generic 18 s, so a poured pool boiled into mist at room
				// temperature. They evaporate slowly instead.
				if (!magic && life > 0.0f && Catalog::IsLiquid(a_burst.material) && Catalog::BecomeGas(a_burst.material) != 0) {
					life = (std::max)(life, g_state.evaporate);
				}
			}
			if (life < 0.0f && (a_burst.magic || Catalog::MagicBorn(a_burst.material))) {
				life = g_state.lifetime;  // magic never stays forever
			}
			if (life < 0.0f) {
				life = 1.0e7f;
			} else if (life <= 0.0f) {
				life = 1.0e7f;
			}
			{
				// First burst of each material: what life it got and why (a
				// material vanishing early is otherwise invisible in the log).
				static std::bitset<Catalog::kMaxSlots> s_seen;
				if (a_burst.material < Catalog::kMaxSlots && !s_seen.test(a_burst.material)) {
					s_seen.set(a_burst.material);
					REX::INFO("[Particles] first burst of {} ({}): life {:.1f} s (burst {:.1f}, residue {:.1f}, persists {}, magic {})",
						a_burst.material, Catalog::Get(a_burst.material).name, life, a_burst.lifetime,
						Catalog::ResidueSeconds(a_burst.material), Catalog::PersistsByDefault(a_burst.material),
						a_burst.magic || Catalog::MagicBorn(a_burst.material));
				}
			}
			auto serial = a_burst.material * 2654435761u ^
			              static_cast<std::uint32_t>(a_burst.x * 4096.0f) ^
			              (a_burst.count * 97u);
			// Big bursts used to land inside a fixed +-Spread cube (0.15 m): 2000
			// particles at dozens of times rest density, and SPH pressure threw
			// them to the speed cap (lava drops on the ceiling). The position
			// spread now grows with the cube root of the count (about the
			// size the liquid takes at rest); the velocity jitter keeps the old
			// scale so a splash is not faster for being bigger.
			const float packed = 0.11f * std::cbrt(static_cast<float>(a_burst.count));
			const float posSpread = std::max(a_spread * a_spreadMul, packed);
			// Pour (2026-12-07, user: a urine release came out "as a spray of beads from all directions, like XP
			// orbs"): a liquid burst aimed downward (PoolAtFeet, drains) is a pour, not a splash. The random kick
			// below (+-0.6 m/s sideways, an upward pop) threw its drops every way. A pour starts in a flat disc,
			// wobbles a little sideways, never pops up, and spreads on the floor as the drops land.
			const float flatSpeed = std::sqrt(a_burst.vx * a_burst.vx + a_burst.vy * a_burst.vy);
			const bool  pour = Catalog::IsLiquid(a_burst.material) && a_burst.vz < 0.0f && flatSpeed <= std::fabs(a_burst.vz);
			const float kick = pour ? 0.6f : 4.0f;      // sideways jitter multiplier
			const float pop = pour ? 0.0f : 2.0f;       // upward jitter multiplier
			const float lift = pour ? 0.15f : 0.5f;     // how high above the burst point drops may start
			for (std::uint32_t i = 0; i < a_burst.count && a_out.size() < a_cap; ++i) {
				const auto hx = (Hash01(serial) - 0.5f) * 2.0f;
				const auto hy = (Hash01(serial + 1) - 0.5f) * 2.0f;
				const auto hz = (Hash01(serial + 2) - 0.5f) * 2.0f;
				const auto jx = hx * a_spread * a_spreadMul;
				const auto jy = hy * a_spread * a_spreadMul;
				const auto jz = hz * a_spread * a_spreadMul;
				serial += 3;
				GpuParticle p{};
				p.px = a_burst.x + hx * posSpread;
				p.py = a_burst.y + hy * posSpread;
				// Up only: a downward offset can start a particle inside the floor.
				p.pz = a_burst.z + std::fabs(hz) * posSpread * lift;
				p.material = a_burst.material | (a_burst.magic || Catalog::MagicBorn(a_burst.material) ? 0x80000000u : 0u) |
				             ((a_burst.fuel & 2047u) << 12);  // bits 12-22: what this flame burns
				p.vx = a_burst.vx + jx * kick;
				p.vy = a_burst.vy + jy * kick;
				p.vz = a_burst.vz + std::fabs(jz) * pop;
				// +-40% per particle: a puddle evaporates (or lava hardens) a bit
				// at a time instead of all in the same frame.
				p.alive = life < 1.0e6f ? life * (0.6f + 0.8f * Hash01(serial + 7)) : life;
				a_out.push_back(p);
			}
		}

		void QueueExpand(Emit::Burst a_burst, float a_spreadMul, float a_spread, std::uint32_t a_cap)
		{
			SFCF::Jobs::Submit([burst = a_burst, a_spreadMul, a_spread, a_cap]() {
				std::vector<GpuParticle> tmp;
				tmp.reserve(burst.count);
				ExpandBurst(burst, a_spreadMul, a_spread, burst.count, tmp);
				const std::scoped_lock lock{ g_spawnMutex };
				if (g_spawned.size() >= a_cap) {
					return;
				}
				const auto room = a_cap - static_cast<std::uint32_t>(g_spawned.size());
				if (tmp.size() > room) {
					tmp.resize(room);
				}
				g_spawned.insert(g_spawned.end(), tmp.begin(), tmp.end());
			});
		}

		void StealSpawned(std::vector<GpuParticle>& a_out, std::uint32_t a_cap)
		{
			const std::scoped_lock lock{ g_spawnMutex };
			if (g_spawned.empty()) {
				return;
			}
			const auto room = a_cap > a_out.size() ? a_cap - static_cast<std::uint32_t>(a_out.size()) : 0u;
			if (room == 0) {
				return;
			}
			const auto take = (std::min)(room, static_cast<std::uint32_t>(g_spawned.size()));
			a_out.insert(a_out.end(), g_spawned.begin(), g_spawned.begin() + take);
			g_spawned.erase(g_spawned.begin(), g_spawned.begin() + take);
		}

		[[nodiscard]] ID3D12Resource* CreateBuffer(
			ID3D12Device*         a_device,
			std::uint64_t         a_bytes,
			D3D12_HEAP_TYPE       a_heap,
			D3D12_RESOURCE_STATES a_state,
			D3D12_RESOURCE_FLAGS  a_flags)
		{
			D3D12_HEAP_PROPERTIES heap{};
			heap.Type = a_heap;
			heap.CreationNodeMask = 1;
			heap.VisibleNodeMask = 1;
			D3D12_RESOURCE_DESC desc{};
			desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
			desc.Width = a_bytes;
			desc.Height = 1;
			desc.DepthOrArraySize = 1;
			desc.MipLevels = 1;
			desc.SampleDesc.Count = 1;
			desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
			desc.Flags = a_flags;
			ID3D12Resource* resource{ nullptr };
			if (FAILED(a_device->CreateCommittedResource(
					&heap, D3D12_HEAP_FLAG_NONE, &desc, a_state, nullptr, IID_PPV_ARGS(&resource)))) {
				return nullptr;
			}
			return resource;
		}
	}

	namespace
	{
		bool EnsureSurface(std::uint32_t a_w, std::uint32_t a_h)
		{
			if (g_state.surfKey && g_state.surfW == a_w && g_state.surfH == a_h) {
				return true;
			}
			// The old buffers may still be read by frames in flight: release
			// them a few ticks later, not now.
			for (auto* r : { g_state.surfKey, g_state.surfAcc, g_state.surfA, g_state.surfB }) {
				if (r) {
					g_state.surfRetired.emplace_back(r, g_state.ticks + 8);
				}
			}
			g_state.surfKey = g_state.surfAcc = g_state.surfA = g_state.surfB = nullptr;
			const std::uint64_t n = static_cast<std::uint64_t>(a_w) * a_h;
			auto make = [&](std::uint64_t a_bytes) {
				return CreateBuffer(
					g_state.device, a_bytes, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
					D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
			};
			g_state.surfKey = make(n * 4);
			g_state.surfAcc = make(n * 8);
			g_state.surfA = make(n * 4);
			g_state.surfB = make(n * 4);
			if (!g_state.surfKey || !g_state.surfAcc || !g_state.surfA || !g_state.surfB) {
				REX::WARN("[Particles] liquid surface buffers ({}x{}) failed; surface off.", a_w, a_h);
				g_state.surface = false;
				return false;
			}
			g_state.surfW = a_w;
			g_state.surfH = a_h;
			REX::INFO("[Particles] liquid surface buffers {}x{} ({} MiB).", a_w, a_h, (n * 20) >> 20);
			return true;
		}

		void RecordSurface(
			ID3D12GraphicsCommandList* a_list,
			const DepthHook::Frame&    a_frame,
			ID3D12Resource*            a_target,
			std::uint32_t              a_slot)
		{
			for (auto it = g_state.surfRetired.begin(); it != g_state.surfRetired.end();) {
				if (g_state.ticks >= it->second) {
					it->first->Release();
					it = g_state.surfRetired.erase(it);
				} else {
					++it;
				}
			}
			const auto desc = a_target->GetDesc();
			const auto w = static_cast<std::uint32_t>(desc.Width);
			const auto h = desc.Height;
			if (!EnsureSurface(w, h)) {
				return;
			}
			auto* root = RE::Main::GetWorldRoot();
			auto* camera = (root && root->camera) ? root->camera.get() : nullptr;
			if (!camera) {
				return;
			}
			SurfaceParams sp{};
			std::memcpy(sp.worldToCam, camera->worldToCam, sizeof(sp.worldToCam));
			if (!Invert4x4(sp.worldToCam, sp.invWorldToCam)) {
				return;
			}
			const auto cam = camera->world.translate;
			sp.camPos[0] = cam.x;
			sp.camPos[1] = cam.y;
			sp.camPos[2] = cam.z;
			sp.radius = g_state.surfaceRadius;
			sp.width = w;
			sp.height = h;
			sp.renderWidth = a_frame.renderWidth;
			sp.renderHeight = a_frame.renderHeight;
			sp.liveCount = g_state.live;
			sp.invertedDepth = g_state.invertedDepth ? 1.0f : 0.0f;
			sp.blurWorld = g_state.surfaceBlur;
			sp.frame = static_cast<std::uint32_t>(g_state.ticks);
			const float* m = sp.worldToCam;
			sp.pixelsPerMetre = std::sqrt(m[4] * m[4] + m[5] * m[5] + m[6] * m[6]) * static_cast<float>(h) * 0.5f;
			sp.zNear = m[11] - m[15];
			// Ring of 4: the surface now records every frame, and a frame the GPU
			// has not run yet must not see the next frame's camera.
			static std::uint32_t s_ring = 0;
			const std::uint32_t ring = (s_ring++) & 3u;
			(void)a_slot;
			auto* mapped = static_cast<std::byte*>(g_state.surfCbvMapped) + ring * sizeof(SurfaceParams);
			std::memcpy(mapped, &sp, sizeof(sp));
			const auto cbv = g_state.surfCbv->GetGPUVirtualAddress() + ring * sizeof(SurfaceParams);

			a_list->SetComputeRootSignature(g_state.surfaceRoot);
			a_list->SetComputeRootConstantBufferView(0, cbv);
			a_list->SetComputeRootDescriptorTable(1, g_state.splatSrvGpu);
			a_list->SetComputeRootShaderResourceView(2, g_state.profiles->GetGPUVirtualAddress());
			a_list->SetComputeRootDescriptorTable(3, g_state.colorUavGpu);
			a_list->SetComputeRootUnorderedAccessView(4, g_state.surfKey->GetGPUVirtualAddress());
			a_list->SetComputeRootUnorderedAccessView(5, g_state.surfAcc->GetGPUVirtualAddress());
			a_list->SetComputeRootUnorderedAccessView(6, g_state.surfA->GetGPUVirtualAddress());
			a_list->SetComputeRootUnorderedAccessView(7, g_state.surfB->GetGPUVirtualAddress());
			a_list->SetComputeRootShaderResourceView(8, g_state.density->GetGPUVirtualAddress());
			const UINT gx = (w + 7) / 8;
			const UINT gy = (h + 7) / 8;
			auto all = [&]() { UavBarrier(a_list, nullptr); };
			a_list->SetPipelineState(g_state.surfClearPso);
			a_list->Dispatch(gx, gy, 1);
			all();
			a_list->SetPipelineState(g_state.surfSplatPso);
			a_list->Dispatch((g_state.live + 63) / 64, 1, 1);
			all();
			a_list->SetPipelineState(g_state.surfBlurXPso);
			a_list->Dispatch(gx, gy, 1);
			all();
			a_list->SetPipelineState(g_state.surfBlurYPso);
			a_list->Dispatch(gx, gy, 1);
			all();
			a_list->SetPipelineState(g_state.surfShadePso);
			a_list->Dispatch(gx, gy, 1);
			if (!g_state.loggedSurface) {
				g_state.loggedSurface = true;
				REX::INFO(
					"[Particles] liquid surface drawing: {}x{}, {} live, {:.0f} px/m, zNear {:.3f}.",
					w, h, g_state.live, sp.pixelsPerMetre, sp.zNear);
			}
		}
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
		if (!ini.GetBool("Particles", "Enabled", true)) {
			REX::INFO("[Particles] disabled in config.");
			return false;
		}

		g_state.device = a_device;
		SFCF::Dred::Watch(a_device);  // says why, if the device is ever removed
		g_state.capacity = static_cast<std::uint32_t>(ini.GetUInt("Emit", "MaxParticles", 65536));
		g_state.maxIncoming = static_cast<std::uint32_t>(ini.GetUInt("Emit", "MaxBurst", 2048) * 4);
		g_state.gravity = ini.GetFloat("Particles", "Gravity", -9.8f);
		g_state.bounce = ini.GetFloat("Particles", "Bounce", 0.35f);
		g_state.spread = ini.GetFloat("Particles", "Spread", 0.15f);
		g_state.sph = ini.GetBool("Particles", "Sph", true);
		g_state.splat = ini.GetBool("Particles", "Splat", true);
		g_state.surface = ini.GetBool("Particles", "Surface", true);
		g_state.autoScale = ini.GetBool("Particles", "AutoScale", true);
		g_state.targetFps = std::max(20.0f, ini.GetFloat("Particles", "TargetFps", 60.0f));
		g_state.minParticles = static_cast<std::uint32_t>(ini.GetUInt("Particles", "MinParticles", 8192));
		{
			D3D12_QUERY_HEAP_DESC qh{};
			qh.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
			qh.Count = 8;
			if (FAILED(a_device->CreateQueryHeap(&qh, IID_PPV_ARGS(&g_state.tsHeap)))) {
				g_state.tsHeap = nullptr;
			}
			g_state.tsReadback = CreateBuffer(
				a_device, 64, D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_FLAG_NONE);
			if (g_state.tsReadback) {
				const D3D12_RANGE all{ 0, 64 };
				if (FAILED(g_state.tsReadback->Map(0, &all, &g_state.tsMapped))) {
					g_state.tsMapped = nullptr;
				}
			}
		}
		g_state.surfaceRadius = ini.GetFloat("Particles", "SurfaceRadius", 0.07f);
		g_state.surfaceBlur = ini.GetFloat("Particles", "SurfaceBlur", 0.10f);
		g_state.react = ini.GetBool("Particles", "React", true);
		g_state.queryGrid = ini.GetBool("Particles", "Readback", true);
		g_state.kernelRadius = ini.GetFloat("Particles", "KernelRadius", 0.55f);
		g_state.restDensity = ini.GetFloat("Particles", "RestDensity", 4.0f);
		g_state.pressure = ini.GetFloat("Particles", "Pressure", 50.0f);
		g_state.viscScale = ini.GetFloat("Particles", "ViscosityScale", 1.2f);
		g_state.tensionScale = ini.GetFloat("Particles", "TensionScale", 0.40f);
		g_state.splatRadius = ini.GetFloat("Particles", "SplatRadius", 0.22f);
		g_state.lifetime = ini.GetFloat("Particles", "Lifetime", 18.0f);
		g_state.evaporate = ini.GetFloat("Particles", "EvaporateSeconds", 90.0f);
		g_state.compactEnabled = ini.GetBool("Particles", "Compact", true);
		g_state.invertedDepth = ini.GetBool("Occupancy", "InvertedDepth", true);

		g_state.spawnRoot = CreateRoot(a_device, 1, 2);
		g_state.integrateRoot = CreateIntegrateRoot(a_device);
		g_state.sphRoot = CreateSphRoot(a_device);
		g_state.splatRoot = CreateSplatRoot(a_device);
		g_state.reduceRoot = CreateReduceRoot(a_device);
		if (!g_state.spawnRoot || !g_state.integrateRoot) {
			REX::WARN("[Particles] root signature failed.");
			return false;
		}

		auto* spawnCs = Compile(kSpawnShader, "FluidSpawn.hlsl");
		auto* integrateCs = Compile(kIntegrateShader, "FluidIntegrate.hlsl");
		if (!spawnCs || !integrateCs) {
			SafeRelease(spawnCs);
			SafeRelease(integrateCs);
			return false;
		}
		g_state.spawnPso = CreatePso(a_device, g_state.spawnRoot, spawnCs);
		g_state.integratePso = CreatePso(a_device, g_state.integrateRoot, integrateCs);
		SafeRelease(spawnCs);
		SafeRelease(integrateCs);
		if (!g_state.spawnPso || !g_state.integratePso) {
			REX::WARN("[Particles] spawn/integrate PSO failed.");
			return false;
		}

		if (g_state.sph && g_state.sphRoot) {
			auto* hashCs = Compile(kHashShader, "FluidHash.hlsl");
			auto* densityCs = Compile(kDensityShader, "FluidDensity.hlsl");
			auto* forceCs = Compile(kForceShader, "FluidForce.hlsl");
			g_state.hashPso = CreatePso(a_device, g_state.sphRoot, hashCs);
			g_state.densityPso = CreatePso(a_device, g_state.sphRoot, densityCs);
			g_state.forcePso = CreatePso(a_device, g_state.sphRoot, forceCs);
			SafeRelease(hashCs);
			SafeRelease(densityCs);
			SafeRelease(forceCs);
			if (!g_state.hashPso || !g_state.densityPso || !g_state.forcePso) {
				REX::WARN("[Particles] SPH compile/PSO failed â€” occupancy bounce only.");
				g_state.sph = false;
			} else if (g_state.react) {
				auto* reactCs = Compile(kReactShader, "FluidReact.hlsl");
				g_state.reactPso = CreatePso(a_device, g_state.sphRoot, reactCs);
				SafeRelease(reactCs);
				if (!g_state.reactPso) {
					REX::WARN("[Particles] react shader failed â€” mixes will not convert.");
					g_state.react = false;
				}
			}
		}
		if (g_state.splat && g_state.splatRoot) {
			auto* splatCs = Compile(kSplatShader, "FluidSplat.hlsl");
			g_state.splatPso = CreatePso(a_device, g_state.splatRoot, splatCs);
			SafeRelease(splatCs);
            g_state.lightRoot = CreateSplatRoot(a_device,true,56);
            auto* lightCs=Compile(kWeaveLight,"WeaveLight.hlsl");
            g_state.lightPso=CreatePso(a_device,g_state.lightRoot,lightCs);
            SafeRelease(lightCs);
            auto* uploadCs=Compile(kShadowUpload,"WeaveUpload.hlsl");
            g_state.uploadPso=CreatePso(a_device,g_state.lightRoot,uploadCs);
            SafeRelease(uploadCs);
            g_state.shadowMap=CreateBuffer(a_device,ARC::WeaveShadow::Cube::words*4,D3D12_HEAP_TYPE_DEFAULT,
                D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
            g_state.lensRoot = CreateSplatRoot(a_device, true);
            auto* lensCs = Compile(kRiftLens, "RiftLens.hlsl");
            g_state.lensPso = CreatePso(a_device, g_state.lensRoot, lensCs);
            SafeRelease(lensCs);
            if (g_state.lensPso) {
                g_state.lensTile = CreateBuffer(a_device, 768u*768u*8u, D3D12_HEAP_TYPE_DEFAULT,
                    D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
            }
            REX::INFO("[RiftLens] procedural lens renderer {}", g_state.lensTile ? "ready" : "unavailable");
			if (g_state.surface) {
				g_state.surfaceRoot = CreateSurfaceRoot(a_device);
				auto make = [&](const char* a_body, const char* a_name) -> ID3D12PipelineState* {
					const std::string src = std::string(kSurfaceCommon) + a_body;
					auto* cs = Compile(src.c_str(), a_name);
					auto* pso = CreatePso(a_device, g_state.surfaceRoot, cs);
					SafeRelease(cs);
					return pso;
				};
				if (g_state.surfaceRoot) {
					g_state.surfClearPso = make(kSurfaceClear, "FluidSurfaceClear.hlsl");
					g_state.surfSplatPso = make(kSurfaceSplat, "FluidSurfaceSplat.hlsl");
					g_state.surfBlurXPso = make(kSurfaceBlurX, "FluidSurfaceBlurX.hlsl");
					g_state.surfBlurYPso = make(kSurfaceBlurY, "FluidSurfaceBlurY.hlsl");
					g_state.surfShadePso = make(kSurfaceShade, "FluidSurfaceShade.hlsl");
				}
				g_state.surfCbv = CreateBuffer(
					a_device, sizeof(SurfaceParams) * 4, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ,
					D3D12_RESOURCE_FLAG_NONE);
				if (g_state.surfCbv) {
					const D3D12_RANGE noRead{ 0, 0 };
					if (FAILED(g_state.surfCbv->Map(0, &noRead, &g_state.surfCbvMapped))) {
						g_state.surfCbvMapped = nullptr;
					}
				}
				g_state.surface = g_state.surfaceRoot && g_state.surfClearPso && g_state.surfSplatPso &&
				                  g_state.surfBlurXPso && g_state.surfBlurYPso && g_state.surfShadePso &&
				                  g_state.surfCbvMapped;
				REX::INFO(
					"[Particles] liquid surface {} (sphere radius {:.3f} m, blur {:.3f} m). Grains keep per-material shaped beads.",
					g_state.surface ? "on" : "OFF (a pass failed to build; liquids fall back to discs)",
					g_state.surfaceRadius, g_state.surfaceBlur);
			}
			if (!g_state.splatPso) {
				REX::WARN("[Particles] splat shader failed â€” liquid still simulates.");
				g_state.splat = false;
			}
		}
		if (g_state.queryGrid && g_state.reduceRoot) {
			auto* reduceCs = Compile(kReduceShader, "FluidReduce.hlsl");
			g_state.reducePso = CreatePso(a_device, g_state.reduceRoot, reduceCs);
			SafeRelease(reduceCs);
			if (!g_state.reducePso) {
				REX::WARN("[Particles] reduce shader failed â€” MaterialAt will stay empty.");
				g_state.queryGrid = false;
			}
		}
		if (g_state.compactEnabled) {
			g_state.compactRoot = CreateReduceRoot(a_device);
			auto* compactCs = Compile(kCompactShader, "FluidCompact.hlsl");
			auto* killCs = Compile(kKillTailShader, "FluidKillTail.hlsl");
			g_state.compactPso = CreatePso(a_device, g_state.compactRoot, compactCs);
			g_state.killTailPso = CreatePso(a_device, g_state.compactRoot, killCs);
			SafeRelease(compactCs);
			SafeRelease(killCs);
			if (!g_state.compactRoot || !g_state.compactPso || !g_state.killTailPso) {
				REX::WARN("[Particles] compact PSO failed â€” dead slots will not be reclaimed.");
				g_state.compactEnabled = false;
			}
		}

		g_state.particles = CreateBuffer(
			a_device, sizeof(GpuParticle) * g_state.capacity, D3D12_HEAP_TYPE_DEFAULT,
			D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
		if (g_state.compactEnabled) {
			g_state.compact = CreateBuffer(
				a_device, sizeof(GpuParticle) * g_state.capacity, D3D12_HEAP_TYPE_DEFAULT,
				D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
		}
		g_state.incoming = CreateBuffer(
			a_device, sizeof(GpuParticle) * g_state.maxIncoming * 2, D3D12_HEAP_TYPE_UPLOAD,
			D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_FLAG_NONE);
		g_state.counter = CreateBuffer(
			a_device, 256, D3D12_HEAP_TYPE_DEFAULT,
			D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
		g_state.cbv = CreateBuffer(
			a_device, sizeof(SimParams) * 2, D3D12_HEAP_TYPE_UPLOAD,
			D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_FLAG_NONE);
		g_state.profiles = CreateBuffer(
			a_device, sizeof(Catalog::GpuProfile) * Catalog::kMaxSlots, D3D12_HEAP_TYPE_UPLOAD,
			D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_FLAG_NONE);
		g_state.hydro = CreateBuffer(
			a_device, sizeof(GpuHydroForce) * (kMaxHydroForces + kMaxActorCapsules) * 2, D3D12_HEAP_TYPE_UPLOAD,
			D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_FLAG_NONE);
		g_state.reactions = CreateBuffer(
			a_device, sizeof(std::uint32_t) * Catalog::kReactCells, D3D12_HEAP_TYPE_UPLOAD,
			D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_FLAG_NONE);
		g_state.hashHead = CreateBuffer(
			a_device, sizeof(std::uint32_t) * kHashSize, D3D12_HEAP_TYPE_DEFAULT,
			D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
		g_state.hashNext = CreateBuffer(
			a_device, sizeof(std::uint32_t) * g_state.capacity, D3D12_HEAP_TYPE_DEFAULT,
			D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
		g_state.density = CreateBuffer(
			a_device, sizeof(float) * 4 * g_state.capacity, D3D12_HEAP_TYPE_DEFAULT,
			D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
		g_state.grid = CreateBuffer(
			a_device, sizeof(std::uint32_t) * kGridCells * 2, D3D12_HEAP_TYPE_DEFAULT,
			D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
		for (std::uint32_t i = 0; i < kReadbackSlots; ++i) {
			g_state.readback[i] = CreateBuffer(
				a_device, sizeof(std::uint32_t) * kGridCells * 2, D3D12_HEAP_TYPE_READBACK,
				D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_FLAG_NONE);
			g_state.packedReadback[i] = CreateBuffer(
				a_device, 256, D3D12_HEAP_TYPE_READBACK,
				D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_FLAG_NONE);
			g_state.absorbReadback[i] = CreateBuffer(
				a_device, 256, D3D12_HEAP_TYPE_READBACK,
				D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_FLAG_NONE);
		}
		// Committed default-heap buffers start zeroed: the counters only grow.
		g_state.absorbCounts = CreateBuffer(
			a_device, 256, D3D12_HEAP_TYPE_DEFAULT,
			D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
		if (!g_state.particles || !g_state.incoming || !g_state.counter || !g_state.cbv ||
		    !g_state.profiles || !g_state.hydro || !g_state.reactions || !g_state.hashHead || !g_state.hashNext ||
		    !g_state.density || !g_state.grid || !g_state.readback[0] || !g_state.readback[1] ||
		    !g_state.readback[2] || !g_state.absorbCounts) {
			REX::WARN("[Particles] buffer creation failed.");
			return false;
		}
		if (g_state.compactEnabled &&
		    (!g_state.compact || !g_state.packedReadback[0] || !g_state.packedReadback[1] ||
		     !g_state.packedReadback[2])) {
			REX::WARN("[Particles] compact buffer failed â€” dead slots will not be reclaimed.");
			g_state.compactEnabled = false;
		}

		const D3D12_RANGE noRead{ 0, 0 };
		g_state.incoming->Map(0, &noRead, &g_state.incomingMapped);
		g_state.cbv->Map(0, &noRead, &g_state.cbvMapped);
		g_state.profiles->Map(0, &noRead, &g_state.profilesMapped);
		g_state.hydro->Map(0, &noRead, &g_state.hydroMapped);
		g_state.reactions->Map(0, &noRead, &g_state.reactionsMapped);
		if (!g_state.incomingMapped || !g_state.cbvMapped || !g_state.profilesMapped ||
		    !g_state.hydroMapped || !g_state.reactionsMapped) {
			return false;
		}
		const D3D12_RANGE fullRead{
			0, static_cast<SIZE_T>(sizeof(std::uint32_t) * kGridCells * 2)
		};
		for (std::uint32_t i = 0; i < kReadbackSlots; ++i) {
			g_state.readback[i]->Map(0, &fullRead, &g_state.readbackMapped[i]);
			if (!g_state.readbackMapped[i]) {
				return false;
			}
			if (g_state.packedReadback[i]) {
				const D3D12_RANGE packedRange{ 0, 4 };
				g_state.packedReadback[i]->Map(0, &packedRange, &g_state.packedMapped[i]);
			}
			if (g_state.absorbReadback[i]) {
				const D3D12_RANGE absorbRange{ 0, sizeof(std::uint32_t) * 24 };
				g_state.absorbReadback[i]->Map(0, &absorbRange, &g_state.absorbMapped[i]);
			}
		}
		Catalog::FillGpuProfiles(
			static_cast<Catalog::GpuProfile*>(g_state.profilesMapped), Catalog::kMaxSlots);
		Catalog::FillGpuReactions(
			static_cast<std::uint32_t*>(g_state.reactionsMapped), Catalog::kReactCells);

		D3D12_DESCRIPTOR_HEAP_DESC shaderHeap{};
		shaderHeap.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
		shaderHeap.NumDescriptors = 12;
		shaderHeap.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
		auto hr = a_device->CreateDescriptorHeap(&shaderHeap, IID_PPV_ARGS(&g_state.shaderHeap));
		if (FAILED(hr)) {
			return false;
		}
		D3D12_DESCRIPTOR_HEAP_DESC cpuHeap{};
		cpuHeap.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
		cpuHeap.NumDescriptors = 5;
		hr = a_device->CreateDescriptorHeap(&cpuHeap, IID_PPV_ARGS(&g_state.cpuHeap));
		if (FAILED(hr)) {
			return false;
		}

		g_state.descriptorSize = a_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
		auto cpu = g_state.shaderHeap->GetCPUDescriptorHandleForHeapStart();
		auto gpu = g_state.shaderHeap->GetGPUDescriptorHandleForHeapStart();
		g_state.incomingSrvCpu = cpu;
		g_state.incomingSrvGpu = gpu;
		cpu.ptr += g_state.descriptorSize;
		gpu.ptr += g_state.descriptorSize;
		g_state.occupancySrvCpu = cpu;
		g_state.occupancySrvGpu = gpu;
		cpu.ptr += g_state.descriptorSize;
		gpu.ptr += g_state.descriptorSize;
		g_state.profilesSrvCpu = cpu;
		g_state.profilesSrvGpu = gpu;
		cpu.ptr += g_state.descriptorSize;
		gpu.ptr += g_state.descriptorSize;
		g_state.particleUavCpu = cpu;
		g_state.particleUavGpu = gpu;
		cpu.ptr += g_state.descriptorSize;
		gpu.ptr += g_state.descriptorSize;
		g_state.counterUavCpu = cpu;
		g_state.counterUavGpu = gpu;
		cpu.ptr += g_state.descriptorSize;
		gpu.ptr += g_state.descriptorSize;
		g_state.hashHeadUavCpu = cpu;
		g_state.hashHeadUavGpu = gpu;
		cpu.ptr += g_state.descriptorSize;
		gpu.ptr += g_state.descriptorSize;
		g_state.gridCountUavCpu = cpu;
		g_state.gridCountUavGpu = gpu;
		cpu.ptr += g_state.descriptorSize;
		gpu.ptr += g_state.descriptorSize;
		g_state.densityUavCpu = cpu;
		g_state.densityUavGpu = gpu;
		cpu.ptr += g_state.descriptorSize;
		gpu.ptr += g_state.descriptorSize;
		g_state.particleSrvCpu = cpu;
		g_state.splatSrvGpu = gpu;
		cpu.ptr += g_state.descriptorSize;
		gpu.ptr += g_state.descriptorSize;
		g_state.depthSrvCpu = cpu;
		cpu.ptr += g_state.descriptorSize;
		gpu.ptr += g_state.descriptorSize;
		g_state.colorUavCpu = cpu;
		g_state.colorUavGpu = gpu;
		cpu.ptr += g_state.descriptorSize;
		gpu.ptr += g_state.descriptorSize;
		g_state.gridMatUavCpu = cpu;
		g_state.gridMatUavGpu = gpu;

		auto cpuClear = g_state.cpuHeap->GetCPUDescriptorHandleForHeapStart();
		g_state.counterUavCpuClear = cpuClear;
		cpuClear.ptr += g_state.descriptorSize;
		g_state.hashHeadUavCpuClear = cpuClear;
		cpuClear.ptr += g_state.descriptorSize;
		g_state.densityUavCpuClear = cpuClear;
		cpuClear.ptr += g_state.descriptorSize;
		g_state.gridCountUavCpuClear = cpuClear;
		cpuClear.ptr += g_state.descriptorSize;
		g_state.gridMatUavCpuClear = cpuClear;

		D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
		srv.Format = DXGI_FORMAT_UNKNOWN;
		srv.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
		srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
		srv.Buffer.NumElements = g_state.maxIncoming;
		srv.Buffer.StructureByteStride = sizeof(GpuParticle);
		a_device->CreateShaderResourceView(g_state.incoming, &srv, g_state.incomingSrvCpu);

		srv.Buffer.FirstElement = 0;
		srv.Buffer.NumElements = Catalog::kMaxSlots;
		srv.Buffer.StructureByteStride = sizeof(Catalog::GpuProfile);
		a_device->CreateShaderResourceView(g_state.profiles, &srv, g_state.profilesSrvCpu);

		srv.Buffer.NumElements = g_state.capacity;
		srv.Buffer.StructureByteStride = sizeof(GpuParticle);
		a_device->CreateShaderResourceView(g_state.particles, &srv, g_state.particleSrvCpu);

		D3D12_UNORDERED_ACCESS_VIEW_DESC uav{};
		uav.Format = DXGI_FORMAT_UNKNOWN;
		uav.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
		uav.Buffer.NumElements = g_state.capacity;
		uav.Buffer.StructureByteStride = sizeof(GpuParticle);
		a_device->CreateUnorderedAccessView(g_state.particles, nullptr, &uav, g_state.particleUavCpu);

		uav.Buffer.NumElements = 1;
		uav.Buffer.StructureByteStride = 4;
		a_device->CreateUnorderedAccessView(g_state.counter, nullptr, &uav, g_state.counterUavCpu);
		a_device->CreateUnorderedAccessView(g_state.counter, nullptr, &uav, g_state.counterUavCpuClear);

		uav.Buffer.NumElements = kHashSize;
		uav.Buffer.StructureByteStride = 4;
		a_device->CreateUnorderedAccessView(g_state.hashHead, nullptr, &uav, g_state.hashHeadUavCpu);
		a_device->CreateUnorderedAccessView(g_state.hashHead, nullptr, &uav, g_state.hashHeadUavCpuClear);

		uav.Buffer.NumElements = g_state.capacity;
		uav.Buffer.StructureByteStride = 4;
		a_device->CreateUnorderedAccessView(g_state.density, nullptr, &uav, g_state.densityUavCpu);
		a_device->CreateUnorderedAccessView(g_state.density, nullptr, &uav, g_state.densityUavCpuClear);

		uav.Buffer.FirstElement = 0;
		uav.Buffer.NumElements = kGridCells;
		uav.Buffer.StructureByteStride = 4;
		a_device->CreateUnorderedAccessView(g_state.grid, nullptr, &uav, g_state.gridCountUavCpu);
		a_device->CreateUnorderedAccessView(g_state.grid, nullptr, &uav, g_state.gridCountUavCpuClear);
		uav.Buffer.FirstElement = kGridCells;
		a_device->CreateUnorderedAccessView(g_state.grid, nullptr, &uav, g_state.gridMatUavCpu);
		a_device->CreateUnorderedAccessView(g_state.grid, nullptr, &uav, g_state.gridMatUavCpuClear);

		g_ready = true;
		g_state.clearGpu = true;
		REX::INFO(
			"[Particles] GPU SPH ready: {} slots, kernel {}, backend {}. "
			"CUDA cores / Stream Processors via D3D12; not CPU. Splat {}. React {}. Readback {}. "
			"Compact {}. Lifetime {}s.",
			g_state.capacity,
			g_state.kernelRadius,
			GpuAccel::Backend(),
			g_state.splat ? "on" : "off",
			g_state.react ? "on" : "off",
			g_state.queryGrid ? "on" : "off",
			g_state.compactEnabled ? "on" : "off",
			g_state.lifetime);
		return true;
	}

	bool Ready() noexcept
	{
		return g_ready;
	}

	std::uint32_t LiveCount() noexcept
	{
		return g_state.live;
	}

	std::uint32_t Capacity() noexcept
	{
		return g_state.capacity;
	}

	const char* Backend() noexcept
	{
		return GpuAccel::Backend();
	}

	void Clear()
	{
		{
			const std::scoped_lock spawn{ g_spawnMutex };
			g_spawned.clear();
		}
		const std::scoped_lock lock{ g_mutex };
		g_state.live = 0;
		g_state.packed = 0;
		std::memset(g_state.spawnHist, 0, sizeof(g_state.spawnHist));
		g_state.clearGpu = true;
		g_state.vortexOn = 0.0f;
		g_state.vortexRadius = 0.0f;
		std::memset(g_state.hydroCpu, 0, sizeof(g_state.hydroCpu));
		PublishEmpty();
		Emit::Clear();
	}

	namespace
	{
		// The liquid is drawn on every upscaler frame, the simulation only on
		// frames the 8 ms stamp throttle lets through. Drawing only on sim
		// frames made it flicker (and screenshots that landed on a skipped
		// frame showed no liquid at all).
        void DrawRifts(ID3D12GraphicsCommandList* list, ID3D12Resource* target,
            const ARC::RiftVisuals::Frame& lenses)
        {
            if (!g_state.lensPso || !g_state.lensTile || !lenses.count) return;
            auto* root = RE::Main::GetWorldRoot();
            auto* camera = root ? root->camera.get() : nullptr;
            if (!camera) return;
            float m[16];
            std::memcpy(m, camera->worldToCam, sizeof(m));
            const auto desc = target->GetDesc();
            const float w = static_cast<float>(desc.Width), h = static_cast<float>(desc.Height);
            const float focal = 0.5f*h*std::sqrt(m[4]*m[4]+m[5]*m[5]+m[6]*m[6]);
            struct Constants {
                float x,y,r,z,age,fade;
                std::uint32_t kind,side,capture,reversed;
                float parallax[2], u[4], v[4];
            };
            static_assert(sizeof(Constants)==80);
            // Bound combined cost when many wells overlap. The tile is reused serially.
            std::uint32_t budget = 1024u*1024u;
            bool bound = false;
            for (std::uint32_t i=0; i<lenses.count; ++i) {
                const auto& lens=lenses.items[i];
                const auto& p=lens.center;
                auto row=[&](int k) { return m[k]*p.x+m[k+1]*p.y+m[k+2]*p.z+m[k+3]; };
                const float distance=row(12);
                if (!(distance>0.18f)) continue;
                const float fade=std::clamp(lens.age*6.f,0.f,1.f)*std::clamp(lens.remaining*4.f,0.f,1.f)*
                    std::clamp((distance-0.18f)*1.7f,0.f,1.f);
                const float extent=lens.radius*(0.45f+0.55f*fade);
                const float r=std::min(382.f, focal*extent/distance);
                const float x=w*(0.5f+0.5f*row(0)/distance), y=h*(0.5f-0.5f*row(4)/distance);
                const float z=row(8)/distance;
                if (!(r>=3 && x>=-r && x<w+r && y>=-r && y<h+r && z>=0 && z<=1 && fade>0)) continue;
                const auto side=(static_cast<std::uint32_t>(std::ceil(r))*2u+9u)&~7u;
                if (side>768 || side*side>budget) continue;
                budget-=side*side;
                if (!bound) {
                    list->SetComputeRootSignature(g_state.lensRoot);
                    list->SetPipelineState(g_state.lensPso);
                    list->SetComputeRootDescriptorTable(1,g_state.splatSrvGpu);
                    list->SetComputeRootUnorderedAccessView(2,g_state.lensTile->GetGPUVirtualAddress());
                    list->SetComputeRootDescriptorTable(3,g_state.colorUavGpu);
                    bound=true;
                }
                Constants c{x,y,r,z,lens.age,fade,static_cast<std::uint32_t>(lens.kind),side,1u,
                    g_state.invertedDepth?1u:0u, {}, {}, {}};
                // Inverse-project each pixel onto the actual aperture, including its
                // variation in clip depth. Facing the camera is only a tear fallback.
                auto sight=p-camera->world.translate;
                sight.Unitize();
                const ARC::RiftTransform::Basis plane(lens.normal.SqrLength()>0.001f ? lens.normal : sight);
                c.parallax[0]=sight.Dot(plane.right);
                c.parallax[1]=sight.Dot(plane.up);
                const auto project=[&](const RE::NiPoint3& axis,float* out) {
                    const auto dot=[&](int k){return (m[k]*axis.x+m[k+1]*axis.y+m[k+2]*axis.z)*extent/distance;};
                    out[0]=0.5f*w*dot(0)-(x-0.5f*w)*dot(12);
                    out[1]=-0.5f*h*dot(4)-(y-0.5f*h)*dot(12);
                    out[2]=dot(8)-z*dot(12);
                    out[3]=dot(12);
                };
                project(plane.right,c.u);
                project(plane.up,c.v);
                UavBarrier(list,target);
                UavBarrier(list,g_state.lensTile);
                list->SetComputeRoot32BitConstants(4,20,&c,0);
                list->Dispatch(side/8,side/8,1);
                UavBarrier(list,g_state.lensTile);
                UavBarrier(list,target);
                c.capture=0;
                list->SetComputeRoot32BitConstants(4,20,&c,0);
                list->Dispatch(side/8,side/8,1);
                static std::uint32_t observed{};
                if (!(observed & (1u<<c.kind))) {
                    observed |= 1u<<c.kind;
                    REX::INFO("[RiftLens] submitted kind {} tile {} radius {:.1f}px at {:.1f}m",c.kind,side,r,distance);
                }
            }
            if (bound) UavBarrier(list,target);
        }

        // Add short-range spill directly to visible world surfaces. Existing
        // native lights remain responsible for off-screen light and shadows.
        void DrawWeave(ID3D12GraphicsCommandList* list,ID3D12Resource* target,
            const DepthHook::Frame& frame,const ARC::WeaveVisual::Illumination& lights) {
            if(!g_state.lightPso || !g_state.shadowMap || !lights.count || !frame.renderWidth || !frame.renderHeight) return;
            auto* root=RE::Main::GetWorldRoot();
            auto* camera=root ? root->camera.get():nullptr;
            if(!camera) return;
            const auto desc=target->GetDesc();
            const auto depth=static_cast<ID3D12Resource*>(frame.depthResource)->GetDesc();
            if(frame.renderWidth>depth.Width || frame.renderHeight>depth.Height) return;
            struct Constants {
                float inverse[16];
                ARC::WeaveVisual::Illumination::Source light;
                unsigned x,y,width,height,w,h,reverse,pad,rw,rh,padding[2];
                float eye[4],lightClip[4];
                ARC::WeaveVisual::Occlusion blockers;
            } c{};
            static_assert(sizeof(c)==56*4);
            const auto eye=camera->world.translate;
            c.eye[0]=eye.x;c.eye[1]=eye.y;c.eye[2]=eye.z;
            float m[16];
            std::memcpy(m,camera->worldToCam,sizeof(m));
            if(!Invert4x4(m,c.inverse)) return;
            c.w=unsigned(desc.Width); c.h=desc.Height;
            c.rw=frame.renderWidth;c.rh=frame.renderHeight;
            c.reverse=g_state.invertedDepth?1u:0u;
            const float w=float(c.w),h=float(c.h);
            const float focal=.5f*h*std::sqrt(m[4]*m[4]+m[5]*m[5]+m[6]*m[6]);
            unsigned budget=1024*1024;
            const ARC::WeaveShadow::Cube* priorMap=nullptr;
            bool bound=false;
            for(unsigned i=0;i<lights.count;++i) {
                const auto& p=lights.items[i];
                const auto row=[&](int k){return m[k]*p.x+m[k+1]*p.y+m[k+2]*p.z+m[k+3];};
                const float z=row(12);
                if(!(z>.12f && z<80.f)) continue;
                const float x=w*.5f*(1+row(0)/z),y=h*.5f*(1-row(4)/z);
                const float r=std::min(320.f,focal*p.radius/std::max(.12f,z-p.radius));
                if(!(r>2 && x+r>0 && y+r>0 && x-r<w && y-r<h)) continue;
                c.x=unsigned(std::max(0.f,x-r));c.y=unsigned(std::max(0.f,y-r));
                c.width=unsigned(std::ceil(std::min(w,x+r)))-c.x;
                c.height=unsigned(std::ceil(std::min(h,y+r)))-c.y;
                if(!c.width || !c.height || c.width*c.height>budget) continue;
                budget-=c.width*c.height;
                c.light=p;
                c.eye[3]=lights.recession[i];
                c.blockers=i<lights.shadows.size()?lights.shadows[i]:ARC::WeaveVisual::Occlusion{};
                c.lightClip[0]=row(0);c.lightClip[1]=row(4);c.lightClip[3]=z;
                if(!bound) {
                    list->SetComputeRootSignature(g_state.lightRoot);
                    list->SetPipelineState(g_state.lightPso);
                    list->SetComputeRootUnorderedAccessView(2,g_state.shadowMap->GetGPUVirtualAddress());
                    list->SetComputeRootDescriptorTable(1,g_state.splatSrvGpu);
                    list->SetComputeRootDescriptorTable(3,g_state.colorUavGpu);
                    bound=true;
                }
                c.pad=0;
                if(i<lights.maps.size() && lights.maps[i] && g_state.uploadPso) {
                    // Command list owns the constants. No mapped upload ring can
                    // be recycled under a queued frame. Disjoint writes per block.
                    const auto& data=lights.maps[i]->data;
                    static_assert(ARC::WeaveShadow::Cube::words==32*48);
                    c.pad=lights.maps[i]->blocks;
                    const auto changed=lights.maps[i]->Changed(priorMap);
                    priorMap=lights.maps[i].get();
                    if(changed) {
                        UavBarrier(list,g_state.shadowMap);
                        list->SetPipelineState(g_state.uploadPso);
                        for(unsigned k=0;k<data.size();k+=48) {
                            if(!(changed&(1u<<(k/48)))) continue;
                            list->SetComputeRoot32BitConstants(4,48,data.data()+k,0);
                            list->SetComputeRoot32BitConstant(4,k*4,48);
                            list->Dispatch(1,1,1);
                        }
                        UavBarrier(list,g_state.shadowMap);
                        list->SetPipelineState(g_state.lightPso);
                    }
                }
                UavBarrier(list,target);
                list->SetComputeRoot32BitConstants(4,56,&c,0);
                list->Dispatch((c.width+7)/8,(c.height+7)/8,1);
            }
            if(bound) UavBarrier(list,target);
        }

		void RecordDraw(
			ID3D12GraphicsCommandList* list,
			const DepthHook::Frame&    frame,
			D3D12_GPU_VIRTUAL_ADDRESS  cbvGpu,
			std::uint32_t              slot)
		{
			const auto lenses = ARC::RiftVisuals::Snapshot();
            const auto lights=ARC::WeaveVisual::Snapshot();
            if (g_state.splat && g_state.splatPso && (g_state.live || lenses.count || lights.count) && frame.depthResource) {
				auto* target = PickSplatTarget(frame);
				auto* depth = static_cast<ID3D12Resource*>(frame.depthResource);
				const auto depthFmt = DepthSrvFormat(depth->GetDesc().Format);
				// The colour and depth pointers come from the upscaler's tags, so
				// they are checked before a view is made: one view the runtime
				// rejects removes the whole device (DXGI_ERROR_INVALID_CALL), which
				// ended the game on the first particle of the first cast (2026-12-05).
				if (target && depthFmt != DXGI_FORMAT_UNKNOWN && !SplatViewsValid(target, depth)) {
					target = nullptr;
				}
				if (target && depthFmt != DXGI_FORMAT_UNKNOWN) {
					const auto uavFmt = TypedUavFormat(target->GetDesc().Format);
					D3D12_SHADER_RESOURCE_VIEW_DESC depthSrv{};
					depthSrv.Format = depthFmt;
					depthSrv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
					depthSrv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
					depthSrv.Texture2D.MipLevels = 1;
					g_state.device->CreateShaderResourceView(depth, &depthSrv, g_state.depthSrvCpu);

					D3D12_UNORDERED_ACCESS_VIEW_DESC colorUav{};
					colorUav.Format = uavFmt;
					colorUav.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D;
					g_state.device->CreateUnorderedAccessView(target, nullptr, &colorUav, g_state.colorUavCpu);

					UavBarrier(list, g_state.particles);
					Transition(
						list, g_state.particles, D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
						D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
					UavBarrier(list, target);
					if (g_state.density) {
						Transition(
							list, g_state.density, D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
							D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
					}
					if (g_state.live && g_state.surface && g_state.density) {
						RecordSurface(list, frame, target, slot);
						UavBarrier(list, target);
					}
					list->SetComputeRootSignature(g_state.splatRoot);
					list->SetPipelineState(g_state.splatPso);
					list->SetComputeRootConstantBufferView(0, cbvGpu);
					list->SetComputeRootDescriptorTable(1, g_state.splatSrvGpu);
					list->SetComputeRootShaderResourceView(2, g_state.profiles->GetGPUVirtualAddress());
					list->SetComputeRootDescriptorTable(3, g_state.colorUavGpu);
					if (g_state.density) {
						list->SetComputeRootShaderResourceView(4, g_state.density->GetGPUVirtualAddress());
					}
					if (g_state.live) list->Dispatch((g_state.live + 63) / 64, 1, 1);
                    DrawWeave(list,target,frame,lights);
                    DrawRifts(list, target, lenses);
					if (g_state.density) {
						Transition(
							list, g_state.density, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,
							D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
					}
					Transition(
						list, g_state.particles, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,
						D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
				} else if (!g_state.loggedSplat) {
					g_state.loggedSplat = true;
					auto* probe = static_cast<ID3D12Resource*>(
						frame.outputResource ? frame.outputResource : frame.colorResource);
					unsigned flags = 0;
					unsigned fmt = 0;
					if (probe) {
						const auto desc = probe->GetDesc();
						flags = static_cast<unsigned>(desc.Flags);
						fmt = static_cast<unsigned>(desc.Format);
					}
					REX::INFO(
						"[Particles] color target is not UAV-capable (flags {:#x} fmt {}); "
						"SPH still runs. Shader-injector post-process is not required for simulation.",
						flags,
						fmt);
				}
			}
		}

		D3D12_GPU_VIRTUAL_ADDRESS g_lastCbv{ 0 };
		std::uint32_t             g_lastSlot{ 0 };
	}

	namespace
	{
		// If the frame rate holds comfortably above TargetFps, let the live cap
		// grow (15% per second, only while the liquid is actually using it); if
		// it drops below, shrink 15% (at most every 1.5 s). Shrinking never deletes particles; it
		// only holds back new spawns until there is room.
		void AutoScaleStep(float a_frameSeconds)
		{
			if (!g_state.autoScale) {
				return;
			}
			const auto floorCap = std::min(g_state.minParticles, g_state.capacity);
			if (g_state.softCap == 0) {
				g_state.softCap = g_state.capacity;
			}
			if (a_frameSeconds <= 0.0f || a_frameSeconds > 0.5f) {
				return;  // loading hitch, not a measure of the liquid
			}
			g_state.emaFrame = g_state.emaFrame <= 0.0f ? a_frameSeconds : g_state.emaFrame * 0.95f + a_frameSeconds * 0.05f;
			g_state.scaleTimer += a_frameSeconds;
			const float fps = 1.0f / std::max(g_state.emaFrame, 1e-4f);
			const auto before = g_state.softCap;
			// One step at a time: a cap change needs a moment to show in the frame
			// rate (it collapsed 65k -> 8k in 0.25 s when it stepped every tick).
			// Only the liquid's own cost counts: below target AND the liquid takes
			// over max(1 ms, 8% of the frame). Without GPU timings, fps alone.
			const float frameMs = g_state.emaFrame * 1000.0f;
			const bool liquidCostly = g_state.liquidMs <= 0.0f || g_state.liquidMs > std::max(1.0f, frameMs * 0.08f);
			const bool liquidCheap = g_state.liquidMs > 0.0f && g_state.liquidMs < 0.5f;
			if (g_state.scaleTimer >= 1.5f && fps < g_state.targetFps * 0.95f && liquidCostly && g_state.live > floorCap) {
				// Step down from what is actually live: cutting a 65k cap to 55k while 15k
				// are live costs nothing and frees nothing.
				g_state.softCap = std::max(floorCap, static_cast<std::uint32_t>(std::min(g_state.softCap, g_state.live) * 0.85f));
				g_state.scaleTimer = 0.0f;
			} else if (g_state.scaleTimer >= 1.0f && (fps > g_state.targetFps * 1.15f || liquidCheap) &&
					   g_state.live + g_state.live / 5 >= g_state.softCap && g_state.softCap < g_state.capacity) {
				g_state.scaleTimer = 0.0f;
				g_state.softCap = std::min(g_state.capacity, static_cast<std::uint32_t>(g_state.softCap * 1.15f) + 64);
			}
			if (g_state.softCap != before && g_state.scaleLogs < 30) {
				++g_state.scaleLogs;
				REX::INFO(
					"[Particles] AutoScale: {:.0f} fps (target {:.0f}), liquid {:.2f} ms/frame, live {}, cap {} -> {}.",
					fps, g_state.targetFps, g_state.liquidMs, g_state.live, before, g_state.softCap);
			}
		}
	}

	bool GetStoneInputs(StoneInputs& a_out) noexcept
	{
		if (!g_ready || !g_state.particles || !g_state.profiles || g_state.live == 0) {
			return false;
		}
		a_out.particles = g_state.particles;
		a_out.profiles = g_state.profiles;
		a_out.live = g_state.live;
		return true;
	}

	void Draw()
	{
		if (!g_ready || g_lastCbv == 0) {
			return;
		}
		const auto frame = DepthHook::LastFrame();
		if (!frame.commandList) {
			return;
		}
		ID3D12GraphicsCommandList* list{ nullptr };
		if (FAILED(static_cast<IUnknown*>(frame.commandList)->QueryInterface(IID_PPV_ARGS(&list))) || !list) {
			return;
		}
		{
			const std::scoped_lock lock{ g_mutex };
			if (g_ready && (g_state.live || ARC::RiftVisuals::Snapshot().count || ARC::WeaveVisual::Snapshot().count)) {
				ID3D12DescriptorHeap* heaps[]{ g_state.shaderHeap };
				list->SetDescriptorHeaps(1, heaps);
				RecordDraw(list, frame, g_lastCbv, g_lastSlot);
			}
		}
		list->Release();
	}

	void Tick()
	{
		if (!g_ready) {
			return;
		}
		const auto frame = DepthHook::LastFrame();
		if (!frame.commandList) {
			return;
		}

		ID3D12GraphicsCommandList* list{ nullptr };
		if (FAILED(static_cast<IUnknown*>(frame.commandList)->QueryInterface(IID_PPV_ARGS(&list))) || !list) {
			return;
		}

		std::vector<Emit::Burst> bursts;
		Emit::Drain(bursts);
		{
			// Who emits the small side bursts (sparks, slag, steam)? Logged for
			// the first 40 so stray particles can be traced to their source.
			static int s_small = 0;
			for (const auto& b : bursts) {
				if (b.count < 500 && s_small < 40) {
					++s_small;
					REX::INFO(
						"[Particles] small burst mat {} ({}) n {} at ({:.2f},{:.2f},{:.2f}) v ({:.2f},{:.2f},{:.2f}) life {:.1f}",
						b.material, (b.material < Catalog::kMaxSlots ? Catalog::Get(b.material).name : std::string{}), b.count, b.x, b.y, b.z, b.vx, b.vy, b.vz, b.lifetime);
				}
			}
		}

		std::vector<GpuParticle> incoming;
		incoming.reserve(g_state.maxIncoming);
		for (const auto& burst : bursts) {
			const float spreadMul = Catalog::Spread(burst.material);
			if (SFCF::Jobs::Enabled() && burst.count >= kOffloadBurst) {
				QueueExpand(burst, spreadMul, g_state.spread, g_state.maxIncoming);
			} else {
				ExpandBurst(burst, spreadMul, g_state.spread, g_state.maxIncoming, incoming);
			}
		}
		StealSpawned(incoming, g_state.maxIncoming);

		const std::scoped_lock lock{ g_mutex };
		if (!g_ready) {
			list->Release();
			return;
		}
		const std::uint32_t tsSlot = static_cast<std::uint32_t>(g_state.ticks % 4);
		if (g_state.tsHeap) {
			list->EndQuery(g_state.tsHeap, D3D12_QUERY_TYPE_TIMESTAMP, tsSlot * 2);
		}

		if (g_state.clearGpu) {
			const std::uint32_t zeros[4]{};
			list->ClearUnorderedAccessViewUint(
				g_state.counterUavGpu, g_state.counterUavCpuClear, g_state.counter, zeros, 0, nullptr);
			g_state.live = 0;
			g_state.packed = 0;
			std::memset(g_state.spawnHist, 0, sizeof(g_state.spawnHist));
			g_state.clearGpu = false;
			// The readback slots still hold counts copied before the clear, and
			// nothing overwrites them while nothing is live (compaction is
			// skipped). Reading one brought every cleared particle back
			// (ClearAll left the previous test's lava stones in place).
			std::fill(std::begin(g_state.slotFresh), std::end(g_state.slotFresh), false);
		} else if (g_state.compactEnabled && g_state.ticks >= 2 &&
				   g_state.slotFresh[(g_state.ticks + 1) % kReadbackSlots]) {

			const auto readable = (g_state.ticks + 1) % kReadbackSlots;
			if (auto* mapped = g_state.packedMapped[readable]) {
				const auto packed = *static_cast<const std::uint32_t*>(mapped);
				const auto prev = (g_state.ticks + 2) % kReadbackSlots;
				g_state.live = packed + g_state.spawnHist[prev];
				if (g_state.live > g_state.capacity) {
					g_state.live = g_state.capacity;
				}
				g_state.packed = packed;
			}
		}

		if (g_state.ticks >= 2) {
			const auto aRead = (g_state.ticks + 1) % kReadbackSlots;
			if (g_state.absorbFresh[aRead] && g_state.absorbMapped[aRead]) {
				StoreAbsorbTotals(static_cast<const std::uint32_t*>(g_state.absorbMapped[aRead]));
			}
		}

		const auto incomingCount = static_cast<std::uint32_t>(incoming.size());
		const auto cap = (g_state.autoScale && g_state.softCap) ? g_state.softCap : g_state.capacity;
		// AutoScale throttles, it never shuts the tap: with the soft cap under
		// what is already live (18k cooling stones), new effects still get a
		// small room per tick up to the hard capacity. Old stuff decays away.
		constexpr std::uint32_t kMinRoom = 1024;
		auto room = cap > g_state.live ? cap - g_state.live : 0u;
		if (room < kMinRoom && g_state.live < g_state.capacity) {
			room = (std::min)(kMinRoom, g_state.capacity - g_state.live);
		}
		Emit::SetLiveRoom(room);
		const auto spawnCount = (std::min)(incomingCount, room);

		const auto slot = static_cast<std::uint32_t>(g_state.ticks & 1u);
		if (spawnCount > 0) {
			auto* mapped = static_cast<GpuParticle*>(g_state.incomingMapped) + slot * g_state.maxIncoming;
			std::memcpy(mapped, incoming.data(), spawnCount * sizeof(GpuParticle));

			D3D12_SHADER_RESOURCE_VIEW_DESC inSrv{};
			inSrv.Format = DXGI_FORMAT_UNKNOWN;
			inSrv.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
			inSrv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
			inSrv.Buffer.FirstElement = slot * g_state.maxIncoming;
			inSrv.Buffer.NumElements = g_state.maxIncoming;
			inSrv.Buffer.StructureByteStride = sizeof(GpuParticle);
			g_state.device->CreateShaderResourceView(g_state.incoming, &inSrv, g_state.incomingSrvCpu);
		}

		float origin[3]{};
		float voxel = 0.25f;
		std::uint32_t dim = 128;
		Occupancy::GetWorld(origin, voxel, dim);

		SimParams params{};
		std::memcpy(params.origin, origin, sizeof(origin));
		params.voxelSize = voxel;
		params.dim = dim;
		params.liveCount = g_state.live;
		params.incomingCount = spawnCount;
		params.capacity = g_state.capacity;
		// Real frame time. A fixed 1/60 s per tick ran the liquid ~1.25x fast at
		// 75 fps (and 2x at 120): it fell faster than gravity and water's 18 s
		// life ended at ~14 s. Clamped so a hitch does not tunnel particles
		// through the 0.25 m occupancy voxels.
		{
			static LARGE_INTEGER s_freq{};
			static LARGE_INTEGER s_last{};
			LARGE_INTEGER now{};
			::QueryPerformanceCounter(&now);
			if (s_freq.QuadPart == 0) {
				::QueryPerformanceFrequency(&s_freq);
			}
			float dt = 1.0f / 60.0f;
			if (s_last.QuadPart != 0 && s_freq.QuadPart > 0) {
				dt = static_cast<float>(static_cast<double>(now.QuadPart - s_last.QuadPart) / static_cast<double>(s_freq.QuadPart));
			}
			s_last = now;
			params.dt = std::clamp(dt, 1.0f / 240.0f, 1.0f / 30.0f);
			AutoScaleStep(dt);
		}
		params.gravity = g_state.gravity * g_gravityScale.load(std::memory_order_relaxed);
		params.bounce = g_state.bounce;
		params.kernelRadius = g_state.kernelRadius;
		params.restDensity = g_state.restDensity;
		params.pressure = g_state.pressure;
		params.viscScale = g_state.viscScale;
		params.tensionScale = g_state.tensionScale;
		params.hashSize = kHashSize;
		params.sphEnabled = g_state.sph ? 1u : 0u;
		params.splatWidth = frame.renderWidth;
		params.splatHeight = frame.renderHeight;
		params.cameraNear = frame.cameraNear;
		params.cameraFar = frame.cameraFar;
		params.cameraFov = frame.cameraFovVertical;
		params.invertedDepth = g_state.invertedDepth ? 1.0f : 0.0f;
		params.splatRadius = g_state.splatRadius;
		params.reactEnabled = (g_state.react && g_state.reactPso) ? 1u : 0u;
		params.frame = static_cast<std::uint32_t>(g_state.ticks);
		params.gridDim = kGridDim;
		params.lifetime = g_state.lifetime;
		params.vortexX = g_state.vortexX;
		params.vortexY = g_state.vortexY;
		params.vortexZ = g_state.vortexZ;
		params.vortexRadius = g_state.vortexRadius;
		params.vortexPull = g_state.vortexPull;
		params.vortexSpin = g_state.vortexSpin;
		params.vortexLift = g_state.vortexLift;
		params.vortexOn = g_state.vortexOn;
		params.cullX = g_state.cullX;
		params.cullY = g_state.cullY;
		params.cullZ = g_state.cullZ;
		params.cullRadiusSq = g_state.cullRadiusSq;
		params.cullMaterial = g_state.cullMaterial;
		params.surfaceOn = g_state.surface ? 1u : 0u;
		g_state.cullRadiusSq = 0.0f;
		if (auto* root = RE::Main::GetWorldRoot()) {
			if (auto* camera = root->camera.get()) {
				std::memcpy(params.worldToCam, camera->worldToCam, sizeof(params.worldToCam));
			}
		}
		auto* cbvMapped = static_cast<std::byte*>(g_state.cbvMapped) + slot * sizeof(SimParams);
		std::memcpy(cbvMapped, &params, sizeof(params));
		const auto cbvGpu = g_state.cbv->GetGPUVirtualAddress() + slot * sizeof(SimParams);
		g_lastCbv = cbvGpu;
		g_lastSlot = slot;
		if (g_state.hydroMapped) {
			auto* hydroMapped =
				static_cast<std::byte*>(g_state.hydroMapped) + slot * sizeof(GpuHydroForce) * (kMaxHydroForces + kMaxActorCapsules);
			std::memcpy(hydroMapped, g_state.hydroCpu, sizeof(g_state.hydroCpu));
			std::memcpy(hydroMapped + sizeof(g_state.hydroCpu), g_state.actorCpu, sizeof(g_state.actorCpu));
		}

		if (auto* volume = Occupancy::Volume()) {
			D3D12_SHADER_RESOURCE_VIEW_DESC occ{};
			occ.Format = DXGI_FORMAT_R32_UINT;
			occ.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE3D;
			occ.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
			occ.Texture3D.MipLevels = 1;
			g_state.device->CreateShaderResourceView(volume, &occ, g_state.occupancySrvCpu);
		}

		ID3D12DescriptorHeap* heaps[]{ g_state.shaderHeap };
		list->SetDescriptorHeaps(1, heaps);

		SFCF::Dred::Note("spawn");
		if (spawnCount > 0) {
			list->SetComputeRootSignature(g_state.spawnRoot);
			list->SetPipelineState(g_state.spawnPso);
			list->SetComputeRootConstantBufferView(0, cbvGpu);
			list->SetComputeRootDescriptorTable(1, g_state.incomingSrvGpu);
			list->SetComputeRootDescriptorTable(2, g_state.particleUavGpu);
			list->Dispatch((spawnCount + 63) / 64, 1, 1);
			g_state.live += spawnCount;
			params.liveCount = g_state.live;
			std::memcpy(cbvMapped, &params, sizeof(params));
			UavBarrier(list, g_state.particles);
		}

		const auto groups = (g_state.live + 63) / 64;
		SFCF::Dred::Note("sph (hash, density, force, react)");
		if (g_state.sph && g_state.live > 0 && g_state.hashPso && groups > 0) {
			const std::uint32_t empty[4]{ 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu };
			list->ClearUnorderedAccessViewUint(
				g_state.hashHeadUavGpu, g_state.hashHeadUavCpuClear, g_state.hashHead, empty, 0, nullptr);
			const float zeros[4]{};
			list->ClearUnorderedAccessViewFloat(
				g_state.densityUavGpu, g_state.densityUavCpuClear, g_state.density, zeros, 0, nullptr);
			UavBarrier(list, g_state.hashHead);
			UavBarrier(list, g_state.density);

			list->SetComputeRootSignature(g_state.sphRoot);
			list->SetComputeRootConstantBufferView(0, cbvGpu);
			list->SetComputeRootShaderResourceView(1, g_state.profiles->GetGPUVirtualAddress());
			list->SetComputeRootShaderResourceView(2, g_state.reactions->GetGPUVirtualAddress());
			list->SetComputeRootUnorderedAccessView(3, g_state.particles->GetGPUVirtualAddress());
			list->SetComputeRootUnorderedAccessView(4, g_state.hashHead->GetGPUVirtualAddress());
			list->SetComputeRootUnorderedAccessView(5, g_state.hashNext->GetGPUVirtualAddress());
			list->SetComputeRootUnorderedAccessView(6, g_state.density->GetGPUVirtualAddress());

			list->SetPipelineState(g_state.hashPso);
			list->Dispatch(groups, 1, 1);
			UavBarrier(list, g_state.hashHead);
			UavBarrier(list, g_state.hashNext);

			list->SetPipelineState(g_state.densityPso);
			list->Dispatch(groups, 1, 1);
			UavBarrier(list, g_state.density);
			UavBarrier(list, g_state.particles);

			list->SetPipelineState(g_state.forcePso);
			list->Dispatch(groups, 1, 1);
			UavBarrier(list, g_state.particles);

			if (g_state.react && g_state.reactPso) {
				list->SetPipelineState(g_state.reactPso);
				list->Dispatch(groups, 1, 1);
				UavBarrier(list, g_state.particles);
			}
		}

		SFCF::Dred::Note("integrate against the occupancy volume");
		if (g_state.live > 0 && Occupancy::Volume()) {
			D3D12_RESOURCE_BARRIER barrier{};
			barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
			barrier.Transition.pResource = Occupancy::Volume();
			barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
			barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
			barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
			list->ResourceBarrier(1, &barrier);

			list->SetComputeRootSignature(g_state.integrateRoot);
			list->SetPipelineState(g_state.integratePso);
			list->SetComputeRootConstantBufferView(0, cbvGpu);
			list->SetComputeRootDescriptorTable(1, g_state.occupancySrvGpu);
			list->SetComputeRootDescriptorTable(2, g_state.particleUavGpu);
			if (g_state.hydro) {
				const auto hydroGpu = g_state.hydro->GetGPUVirtualAddress() +
				                      slot * sizeof(GpuHydroForce) * (kMaxHydroForces + kMaxActorCapsules);
				list->SetComputeRootShaderResourceView(3, hydroGpu);
			}
			list->SetComputeRootUnorderedAccessView(4, g_state.absorbCounts->GetGPUVirtualAddress());
			list->Dispatch((g_state.live + 63) / 64, 1, 1);
			{
				// Absorber counters back to the CPU, read kReadbackSlots-1 ticks later.
				const auto aSlot = static_cast<std::uint32_t>(g_state.ticks % kReadbackSlots);
				if (g_state.absorbReadback[aSlot]) {
					Transition(list, g_state.absorbCounts, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE);
					list->CopyBufferRegion(g_state.absorbReadback[aSlot], 0, g_state.absorbCounts, 0, sizeof(std::uint32_t) * 24);
					Transition(list, g_state.absorbCounts, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
					g_state.absorbFresh[aSlot] = true;
				}
			}

			std::swap(barrier.Transition.StateBefore, barrier.Transition.StateAfter);
			list->ResourceBarrier(1, &barrier);
		}

		SFCF::Dred::Note("reduce to the query grid + readback copy");
		if (g_state.queryGrid && g_state.reducePso && g_state.grid) {
			if (g_state.live == 0) {
				PublishEmpty();
			} else {
				const std::uint32_t zeros[4]{};
				const std::uint32_t emptyMat[4]{ 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu };
				list->ClearUnorderedAccessViewUint(
					g_state.gridCountUavGpu, g_state.gridCountUavCpuClear, g_state.grid, zeros, 0, nullptr);
				list->ClearUnorderedAccessViewUint(
					g_state.gridMatUavGpu, g_state.gridMatUavCpuClear, g_state.grid, emptyMat, 0, nullptr);
				UavBarrier(list, g_state.grid);
				UavBarrier(list, g_state.particles);
				list->SetComputeRootSignature(g_state.reduceRoot);
				list->SetPipelineState(g_state.reducePso);
				list->SetComputeRootConstantBufferView(0, cbvGpu);
				list->SetComputeRootUnorderedAccessView(1, g_state.particles->GetGPUVirtualAddress());
				list->SetComputeRootUnorderedAccessView(2, g_state.grid->GetGPUVirtualAddress());
				list->SetComputeRootUnorderedAccessView(
					3, g_state.grid->GetGPUVirtualAddress() + sizeof(std::uint32_t) * kGridCells);
				list->Dispatch((g_state.live + 63) / 64, 1, 1);
				UavBarrier(list, g_state.grid);

				const auto rbSlot = static_cast<std::uint32_t>(g_state.ticks % kReadbackSlots);
				Transition(
					list, g_state.grid, D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
					D3D12_RESOURCE_STATE_COPY_SOURCE);
				list->CopyResource(g_state.readback[rbSlot], g_state.grid);
				Transition(
					list, g_state.grid, D3D12_RESOURCE_STATE_COPY_SOURCE,
					D3D12_RESOURCE_STATE_UNORDERED_ACCESS);

				if (g_state.ticks >= 2) {
					const auto readable = (g_state.ticks + 1) % kReadbackSlots;
					auto* src = static_cast<const std::uint32_t*>(g_state.readbackMapped[readable]);
					if (src) {
						const int w = 1 - g_snapRead.load(std::memory_order_relaxed);
						auto& snap = g_snap[w];
						std::memcpy(snap.count, src, sizeof(snap.count));
						std::memcpy(snap.mat, src + kGridCells, sizeof(snap.mat));
						std::memcpy(snap.origin, origin, sizeof(origin));
						snap.voxel = voxel;
						snap.occDim = dim;
						snap.gridDim = kGridDim;
						snap.valid = true;
						g_snapRead.store(w, std::memory_order_release);
					}
				}
			}
		}

		SFCF::Dred::Note("splat into the upscaler colour target");
		RecordDraw(list, frame, cbvGpu, slot);


		SFCF::Dred::Note("compact + counter readback");
		if (g_state.compactEnabled && g_state.compactPso && g_state.killTailPso && g_state.compact &&
		    g_state.live > 0) {
			const auto oldLive = g_state.live;
			const std::uint32_t zeros[4]{};
			list->ClearUnorderedAccessViewUint(
				g_state.counterUavGpu, g_state.counterUavCpuClear, g_state.counter, zeros, 0, nullptr);
			UavBarrier(list, g_state.counter);
			UavBarrier(list, g_state.particles);
			list->SetComputeRootSignature(g_state.compactRoot);
			list->SetPipelineState(g_state.compactPso);
			list->SetComputeRootConstantBufferView(0, cbvGpu);
			list->SetComputeRootUnorderedAccessView(1, g_state.particles->GetGPUVirtualAddress());
			list->SetComputeRootUnorderedAccessView(2, g_state.compact->GetGPUVirtualAddress());
			list->SetComputeRootUnorderedAccessView(3, g_state.counter->GetGPUVirtualAddress());
			list->Dispatch((oldLive + 63) / 64, 1, 1);
			UavBarrier(list, g_state.compact);
			UavBarrier(list, g_state.counter);

			Transition(
				list, g_state.particles, D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
				D3D12_RESOURCE_STATE_COPY_DEST);
			Transition(
				list, g_state.compact, D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
				D3D12_RESOURCE_STATE_COPY_SOURCE);
			list->CopyResource(g_state.particles, g_state.compact);
			Transition(
				list, g_state.particles, D3D12_RESOURCE_STATE_COPY_DEST,
				D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
			Transition(
				list, g_state.compact, D3D12_RESOURCE_STATE_COPY_SOURCE,
				D3D12_RESOURCE_STATE_UNORDERED_ACCESS);

			list->SetComputeRootSignature(g_state.compactRoot);
			list->SetPipelineState(g_state.killTailPso);
			list->SetComputeRootConstantBufferView(0, cbvGpu);
			list->SetComputeRootUnorderedAccessView(1, g_state.particles->GetGPUVirtualAddress());
			list->SetComputeRootUnorderedAccessView(2, g_state.compact->GetGPUVirtualAddress());
			list->SetComputeRootUnorderedAccessView(3, g_state.counter->GetGPUVirtualAddress());
			list->Dispatch((oldLive + 63) / 64, 1, 1);
			UavBarrier(list, g_state.particles);

			const auto packSlot = static_cast<std::uint32_t>(g_state.ticks % kReadbackSlots);
			g_state.spawnHist[packSlot] = spawnCount;
			g_state.slotFresh[packSlot] = true;
			Transition(
				list, g_state.counter, D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
				D3D12_RESOURCE_STATE_COPY_SOURCE);
			list->CopyBufferRegion(g_state.packedReadback[packSlot], 0, g_state.counter, 0, 4);
			Transition(
				list, g_state.counter, D3D12_RESOURCE_STATE_COPY_SOURCE,
				D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
		} else {
			const auto packSlot = static_cast<std::uint32_t>(g_state.ticks % kReadbackSlots);
			g_state.spawnHist[packSlot] = spawnCount;
		}

		SFCF::Dred::Note("recorded; waiting for the GPU");
		++g_state.ticks;
		// "ticks <= 8" counts every frame since load, so this used to stay
		// silent for every real cast. Log the first 40 ticks that spawn or
		// hold particles instead, at most one line per second, with the
		// readback grid's total so a dead sim is visible in the log.
		{
			static std::uint32_t s_lines = 0;
			static std::uint64_t s_lastTick = 0;
			if ((spawnCount > 0 || g_state.live > 0) && s_lines < 600 &&
				(s_lastTick == 0 || g_state.ticks - s_lastTick >= 60 || (spawnCount > 0 && s_lines < 40))) {
				++s_lines;
				s_lastTick = g_state.ticks;
				const auto& snap = g_snap[g_snapRead.load(std::memory_order_acquire)];
				std::uint64_t gridTotal = 0;
				std::uint32_t mats[8]{};
				std::uint64_t matCount[8]{};
				for (std::uint32_t i = 0; i < kGridCells; ++i) {
					gridTotal += snap.count[i];
					const auto m = snap.mat[i];
					if (snap.count[i] == 0 || m == 0xFFFFFFFFu) {
						continue;
					}
					for (int k = 0; k < 8; ++k) {
						if (matCount[k] == 0 || mats[k] == m) {
							mats[k] = m;
							matCount[k] += snap.count[i];
							break;
						}
					}
				}
				double zSum = 0.0;
				std::uint64_t zN = 0;
				{
					const int d = static_cast<int>(snap.gridDim);
					const float cell = snap.voxel * (static_cast<float>(snap.occDim) / static_cast<float>(snap.gridDim));
					for (std::uint32_t i = 0; i < kGridCells; ++i) {
						if (snap.count[i]) {
							const int gz = static_cast<int>(i) / (d * d);
							zSum += (snap.origin[2] + (gz + 0.5f) * cell) * snap.count[i];
							zN += snap.count[i];
						}
					}
				}
				std::uint32_t maxCell = 0;
				for (std::uint32_t i = 0; i < kGridCells; ++i) {
					maxCell = (std::max)(maxCell, snap.count[i]);
				}
				std::string census = zN ? std::format("meanZ {:.2f} maxcell {} ", zSum / static_cast<double>(zN), maxCell) : std::string{};
				for (int k = 0; k < 8 && matCount[k]; ++k) {
					census += std::format(" {}:{}", mats[k], matCount[k]);
				}
				REX::INFO(
					"[Particles] tick {}: spawned {} (incoming {}), live {}, packed {}, grid total {} (valid {}), origin ({:.1f},{:.1f},{:.1f}) voxel {:.2f}; liquid {:.2f} ms; mat:count {}",
					g_state.ticks, spawnCount, incomingCount, g_state.live, g_state.packed, gridTotal, snap.valid,
					snap.origin[0], snap.origin[1], snap.origin[2], snap.voxel, g_state.liquidMs, census);
			}
		}

		// The liquid's own GPU time (sim + draw on this frame), read back three
		// ticks later so nothing waits on the GPU. AutoScale uses it so a frame
		// rate dip the liquid did not cause does not shrink the cap.
		if (g_state.tsHeap && g_state.tsReadback && g_state.tsFreq) {
			list->EndQuery(g_state.tsHeap, D3D12_QUERY_TYPE_TIMESTAMP, tsSlot * 2 + 1);
			list->ResolveQueryData(
				g_state.tsHeap, D3D12_QUERY_TYPE_TIMESTAMP, tsSlot * 2, 2, g_state.tsReadback, tsSlot * 16);
			if (g_state.ticks >= 4 && g_state.tsMapped) {
				const auto old = static_cast<std::uint32_t>((g_state.ticks + 1) % 4);
				const auto* t = static_cast<const std::uint64_t*>(g_state.tsMapped) + old * 2;
				if (t[1] > t[0]) {
					const float ms = static_cast<float>(static_cast<double>(t[1] - t[0]) * 1000.0 / static_cast<double>(g_state.tsFreq));
					if (ms < 200.0f) {
						g_state.liquidMs = g_state.liquidMs <= 0.0f ? ms : g_state.liquidMs * 0.9f + ms * 0.1f;
					}
				}
			}
		}

		list->Release();
	}

	void SetTimestampFrequency(std::uint64_t a_ticksPerSecond) noexcept
	{
		g_state.tsFreq = a_ticksPerSecond;
	}

	Sample At(float a_x, float a_y, float a_z) noexcept
	{
		Sample out{};
		if (!g_ready) {
			return out;
		}
		const auto& snap = g_snap[g_snapRead.load(std::memory_order_acquire)];
		const auto i = WorldIndex(snap, a_x, a_y, a_z);
		if (i < 0) {
			return out;
		}
		out.count = snap.count[static_cast<std::size_t>(i)];
		const auto mat = snap.mat[static_cast<std::size_t>(i)];
		out.material = (out.count > 0 && mat != 0xFFFFFFFFu) ? static_cast<std::int32_t>(mat) : -1;
		return out;
	}

	bool HasMaterial(float a_x, float a_y, float a_z, std::uint32_t a_material) noexcept
	{
		if (!g_ready) {
			return false;
		}
		const auto& snap = g_snap[g_snapRead.load(std::memory_order_acquire)];
		const auto center = WorldIndex(snap, a_x, a_y, a_z);
		if (center < 0) {
			return false;
		}
		const int d = static_cast<int>(snap.gridDim);
		const int cz = center / (d * d);
		const int cy = (center / d) % d;
		const int cx = center % d;
		for (int z = -1; z <= 1; ++z) {
			for (int y = -1; y <= 1; ++y) {
				for (int x = -1; x <= 1; ++x) {
					const int gx = cx + x;
					const int gy = cy + y;
					const int gz = cz + z;
					if (gx < 0 || gy < 0 || gz < 0 || gx >= d || gy >= d || gz >= d) {
						continue;
					}
					const auto i = static_cast<std::size_t>(gx + d * (gy + d * gz));
					if (snap.count[i] > 0 && snap.mat[i] == a_material) {
						return true;
					}
				}
			}
		}
		return false;
	}

	void SetVortex(
		float a_x,
		float a_y,
		float a_z,
		float a_radius,
		float a_pull,
		float a_spin,
		float a_lift)
	{
		g_state.vortexX = a_x;
		g_state.vortexY = a_y;
		g_state.vortexZ = a_z;
		g_state.vortexRadius = std::max(0.0f, a_radius);
		g_state.vortexPull = a_pull;
		g_state.vortexSpin = a_spin;
		g_state.vortexLift = a_lift;
		g_state.vortexOn = a_radius > 1.0f ? 1.0f : 0.0f;
	}

	void ClearVortex()
	{
		g_state.vortexOn = 0.0f;
		g_state.vortexRadius = 0.0f;
		g_state.vortexPull = 0.0f;
		g_state.vortexSpin = 0.0f;
		g_state.vortexLift = 0.0f;
	}

	namespace
	{
		struct ActorIn
		{
			std::uint32_t formID;
			float         x, y, z, r, h;
		};
		struct ActorSeen
		{
			float                                 x, y, z;
			float                                 vx, vy, vz;
			std::chrono::steady_clock::time_point at;
			float                                 r{ 0.35f }, h{ 1.8f };
			std::chrono::steady_clock::time_point added;  // last AddActorCapsule
		};
		std::mutex                                       g_actorMutex;
		std::vector<ActorIn>                             g_actorPending;
		std::unordered_map<std::uint32_t, ActorSeen>     g_actorSeen;
		struct Tank
		{
			std::uint32_t id;
			float         x, y, z, r, h;
		};
		constexpr std::size_t kMaxTanks = 4;
		std::vector<Tank>     g_tanks;

		struct Absorber
		{
			float                                 x{}, y{}, z{}, r{};
			std::uint32_t                         mats[kAbsorbMaterials]{};
			std::uint32_t                         limit{ 0 };
			std::chrono::steady_clock::time_point added{};
			bool                                  active{ false };
		};
		Absorber      g_absorbers[kMaxAbsorbers]{};
		std::uint32_t g_absorbTotals[kMaxAbsorbers][1 + kAbsorbMaterials]{};  // latest GPU readback (cumulative)
		bool          g_absorbValid{ false };
	}

	void StoreAbsorbTotals(const std::uint32_t* a_counts) noexcept
	{
		const std::scoped_lock lock{ g_actorMutex };
		for (std::uint32_t a = 0; a < kMaxAbsorbers; ++a) {
			for (std::uint32_t k = 0; k < 1 + kAbsorbMaterials; ++k) {
				g_absorbTotals[a][k] = a_counts[a * 6 + k];
			}
		}
		g_absorbValid = true;
	}

	void SetAbsorber(std::uint32_t a_id, float a_x, float a_y, float a_z, float a_radius,
		const std::uint32_t* a_mats, std::uint32_t a_count, std::uint32_t a_maxMore) noexcept
	{
		if (a_id >= kMaxAbsorbers) {
			return;
		}
		const std::scoped_lock lock{ g_actorMutex };
		auto& a = g_absorbers[a_id];
		a.x = a_x;
		a.y = a_y;
		a.z = a_z;
		a.r = std::clamp(a_radius, 0.05f, 3.0f);
		for (std::uint32_t k = 0; k < kAbsorbMaterials; ++k) {
			a.mats[k] = (a_mats && k < a_count) ? a_mats[k] : 0xFFFFFFFFu;
		}
		// The limit is on the GPU's cumulative total: what it had (a few
		// frames stale) plus the room left. Overshoot is a frame or two.
		a.limit = g_absorbTotals[a_id][0] + a_maxMore;
		a.added = std::chrono::steady_clock::now();
		a.active = a_maxMore > 0 && a_count > 0;
	}

	void ClearAbsorber(std::uint32_t a_id) noexcept
	{
		if (a_id >= kMaxAbsorbers) {
			return;
		}
		const std::scoped_lock lock{ g_actorMutex };
		g_absorbers[a_id].active = false;
	}

	bool AbsorbedTotals(std::uint32_t a_id, std::uint32_t* a_out) noexcept
	{
		if (a_id >= kMaxAbsorbers || !a_out) {
			return false;
		}
		const std::scoped_lock lock{ g_actorMutex };
		for (std::uint32_t k = 0; k < 1 + kAbsorbMaterials; ++k) {
			a_out[k] = g_absorbTotals[a_id][k];
		}
		return g_absorbValid;
	}

	void SetTank(std::uint32_t a_id, float a_x, float a_y, float a_floorZ, float a_radius, float a_height) noexcept
	{
		const std::scoped_lock lock{ g_actorMutex };
		if (a_radius <= 0.0f || a_height <= 0.0f) {
			std::erase_if(g_tanks, [&](const Tank& t) { return t.id == a_id; });
			return;
		}
		const Tank t{ a_id, a_x, a_y, a_floorZ, std::clamp(a_radius, 0.5f, 20.0f), std::clamp(a_height, 0.2f, 20.0f) };
		for (auto& o : g_tanks) {
			if (o.id == a_id) {
				o = t;
				return;
			}
		}
		if (g_tanks.size() < kMaxTanks) {
			g_tanks.push_back(t);
			REX::INFO("[Particles] tank {} at ({:.2f},{:.2f},{:.2f}) radius {:.2f} height {:.2f}", a_id, a_x, a_y, a_floorZ, t.r, t.h);
		}
	}

	void ClearTanks() noexcept
	{
		const std::scoped_lock lock{ g_actorMutex };
		g_tanks.clear();
	}

	void AddActorCapsule(std::uint32_t a_formID, float a_x, float a_y, float a_feetZ, float a_radius, float a_height) noexcept
	{
		const std::scoped_lock lock{ g_actorMutex };
		for (auto& a : g_actorPending) {
			if (a.formID == a_formID) {
				a = { a_formID, a_x, a_y, a_feetZ, a_radius, a_height };
				return;
			}
		}
		if (g_actorPending.size() < kMaxActorCapsules) {
			g_actorPending.push_back({ a_formID, a_x, a_y, a_feetZ, a_radius > 0.0f ? a_radius : 0.35f, a_height > 0.0f ? a_height : 1.8f });
		}
	}

	void PublishActors() noexcept
	{
		if (auto* player = RE::PlayerCharacter::GetSingleton()) {
			const float g = ARC::PlanetContext::LocalGravityOf(player);
			const float was = g_gravityScale.exchange(std::clamp(g, 0.0f, 5.0f), std::memory_order_relaxed);
			if (std::abs(was - g) > 0.05f) {
				REX::INFO("[Particles] liquid gravity now {:.2f} g (was {:.2f} g).", g, was);
			}
		}
		// Capsules come from callers ticking at different rates (MorphDrive
		// every frame for the player, Wetness slower for NPCs), so each one
		// stays live for a short hold after its last update instead of only
		// in the frame it arrived.
		constexpr float kHold = 0.3f;
		GpuHydroForce out[kMaxActorCapsules]{};
		std::uint32_t n = 0;
		float fastest = 0.0f;
		{
			const std::scoped_lock lock{ g_actorMutex };
			const auto now = std::chrono::steady_clock::now();
			for (const auto& a : g_actorPending) {
				auto& seen = g_actorSeen[a.formID];
				const float dt = seen.at.time_since_epoch().count() == 0 ? 0.0f :
				                 std::chrono::duration<float>(now - seen.at).count();
				if (dt > 0.004f && dt < 0.5f) {
					// Smoothed velocity from the position step (m/s), capped so a
					// teleport does not fling the liquid.
					const auto clampv = [](float v) { return std::clamp(v, -12.0f, 12.0f); };
					seen.vx = seen.vx * 0.5f + 0.5f * clampv((a.x - seen.x) / dt);
					seen.vy = seen.vy * 0.5f + 0.5f * clampv((a.y - seen.y) / dt);
					seen.vz = seen.vz * 0.5f + 0.5f * clampv((a.z - seen.z) / dt);
				} else if (dt >= 0.5f) {
					seen.vx = seen.vy = seen.vz = 0.0f;
				}
				if (dt == 0.0f || dt > 0.004f) {
					seen.x = a.x;
					seen.y = a.y;
					seen.z = a.z;
					seen.at = now;
				}
				seen.r = a.r;
				seen.h = a.h;
				seen.added = now;
			}
			g_actorPending.clear();
			for (auto it = g_actorSeen.begin(); it != g_actorSeen.end();) {
				const float age = std::chrono::duration<float>(now - it->second.added).count();
				if (age > 2.0f) {
					it = g_actorSeen.erase(it);
					continue;
				}
				const auto& seen = it->second;
				std::uint32_t reserved = static_cast<std::uint32_t>(g_tanks.size());
				const auto    nowA = std::chrono::steady_clock::now();
				for (const auto& ab : g_absorbers) {
					if (ab.active && std::chrono::duration<float>(nowA - ab.added).count() < 0.5f) {
						++reserved;
					}
				}
				if (age <= kHold && n + reserved < kMaxActorCapsules) {
					auto& o = out[n++];
					o.px = seen.x;
					o.py = seen.y;
					o.pz = seen.z;
					o.radius = seen.r;
					o.dx = seen.vx;
					o.dy = seen.vy;
					o.dz = seen.vz;
					o.strength = seen.h;
					o.kind = 4u;
					fastest = std::max(fastest, std::sqrt(seen.vx * seen.vx + seen.vy * seen.vy));
				}
				++it;
			}
			for (const auto& t : g_tanks) {
				auto& o = out[n++];
				o.px = t.x;
				o.py = t.y;
				o.pz = t.z;
				o.radius = t.r;
				o.strength = t.h;
				o.kind = 6u;
			}
			for (std::uint32_t id = 0; id < kMaxAbsorbers && n < kMaxActorCapsules; ++id) {
				const auto& ab = g_absorbers[id];
				// Held 0.5 s after the last SetAbsorber, like actor capsules.
				if (!ab.active || std::chrono::duration<float>(now - ab.added).count() >= 0.5f) {
					continue;
				}
				auto& o = out[n++];
				o.px = ab.x;
				o.py = ab.y;
				o.pz = ab.z;
				o.radius = ab.r;
				o.dx = std::bit_cast<float>(ab.mats[0]);
				o.dy = std::bit_cast<float>(ab.mats[1]);
				o.dz = std::bit_cast<float>(ab.mats[2]);
				o.strength = std::bit_cast<float>(ab.mats[3]);
				o.tempC = std::bit_cast<float>(ab.mats[4]);
				o.pad0 = std::bit_cast<float>(id);
				o.pad1 = std::bit_cast<float>(ab.limit);
				o.kind = 7u;
			}
		}
		{
			static auto s_nextLog = std::chrono::steady_clock::time_point{};
			static int  s_lines = 0;
			const auto  t = std::chrono::steady_clock::now();
			if (n > 0 && s_lines < 30 && t >= s_nextLog) {
				s_nextLog = t + std::chrono::seconds(3);
				++s_lines;
				REX::INFO("[Particles] actor capsules: {} live, fastest {:.2f} m/s", n, fastest);
			}
		}
		const std::scoped_lock lock{ g_mutex };
		std::memcpy(g_state.actorCpu, out, sizeof(out));
	}

	void CullSphere(float a_x, float a_y, float a_z, float a_radius, std::uint32_t a_material)
	{
		if (a_radius <= 0.0f) {
			return;
		}
		const std::scoped_lock lock{ g_mutex };
		g_state.cullX = a_x;
		g_state.cullY = a_y;
		g_state.cullZ = a_z;
		g_state.cullRadiusSq = a_radius * a_radius;
		g_state.cullMaterial = a_material;
	}

	void SetHydroForces(const HydroForce* a_forces, std::uint32_t a_count)
	{
		const std::scoped_lock lock{ g_mutex };
		std::memset(g_state.hydroCpu, 0, sizeof(g_state.hydroCpu));
		if (!a_forces || a_count == 0) {
			return;
		}
		const auto n = (std::min)(a_count, kMaxHydroForces);
		for (std::uint32_t i = 0; i < n; ++i) {
			const auto& s = a_forces[i];
			auto&       d = g_state.hydroCpu[i];
			d.px = s.x;
			d.py = s.y;
			d.pz = s.z;
			d.radius = s.radius;
			d.dx = s.dx;
			d.dy = s.dy;
			d.dz = s.dz;
			d.strength = s.strength;
			d.kind = s.kind;
			d.tempC = s.tempC;
		}
	}

	void ClearHydroForces()
	{
		const std::scoped_lock lock{ g_mutex };
		std::memset(g_state.hydroCpu, 0, sizeof(g_state.hydroCpu));
	}

	void ConvertSphere(
		float         a_x,
		float         a_y,
		float         a_z,
		float         a_radius,
		std::uint32_t a_from,
		std::uint32_t a_to,
		std::uint32_t a_count)
	{
		if (a_radius <= 0.0f || a_count == 0) {
			return;
		}
		CullSphere(a_x, a_y, a_z, a_radius, a_from);
		(void)Emit::SplashAt(a_x, a_y, a_z, a_to, a_count, Catalog::Speed(a_to));
	}
}
