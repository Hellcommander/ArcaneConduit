#include "LandSegments.h"

#include "Anchorage.h"
#include "Essence.h"
#include "PlanetContext.h"
#include "SurfaceFlow.h"
#include "WaveField.h"
#include "Wetness.h"

#include "EmitQueue.h"
#include "MaterialCatalog.h"
#include "ParticleSim.h"

#include "Util/Ini.h"
#include "Util/Jobs.h"
#include "Util/SigScan.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValues.h"
#include "RE/B/BGSBiome.h"
#include "RE/B/bhkNPCollisionObject.h"
#include "RE/B/BSTEvent.h"
#include "RE/E/Events.h"
#include "RE/IDs_VTABLE.h"
#include "RE/N/NiAVObject.h"
#include "RE/N/NiCollisionObject.h"
#include "RE/N/NiNode.h"
#include "RE/N/NiPoint.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectCELL.h"
#include "RE/T/TESObjectREFR.h"
#include "RE/T/TESWaterForm.h"
#include "RE/T/TESWorldSpace.h"

#include "REL/Relocation.h"
#include "REX/LOG.h"

#ifndef NOMINMAX
#	define NOMINMAX
#endif
#include <Windows.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ARC::LandSegments
{
	namespace
	{
		// Exterior CELL edge in world units. One attached cell is one land page.
		constexpr float kCellSize = 4096.0f;

		enum class WaterKind : std::uint8_t
		{
			None = 0,
			Lake,
			Ocean,
			Sky
		};

		struct Profile
		{
			const char* needle;
			std::uint32_t material;
			WaterKind     water;
			bool          invert;
		};

		constexpr Profile kProfiles[] = {
			{ "InversionSea", FLP::Catalog::WorldId::Seawater, WaterKind::Sky, true },
			{ "Stormspire", static_cast<std::uint32_t>(FLP::Emit::Material::Water), WaterKind::Ocean, false },
			{ "Convergence", FLP::Catalog::WorldId::Seawater, WaterKind::Ocean, false },
			{ "Fluxmere", static_cast<std::uint32_t>(FLP::Emit::Material::Acid), WaterKind::Ocean, false },
			{ "Lospoiean", static_cast<std::uint32_t>(FLP::Emit::Material::Water), WaterKind::Lake, false },
			{ "Conflux", FLP::Catalog::AnomalyId::VortexMist, WaterKind::Lake, false },
			{ "Summonwake", static_cast<std::uint32_t>(FLP::Emit::Material::Water), WaterKind::Lake, false },
			{ "Fractalforest", static_cast<std::uint32_t>(FLP::Emit::Material::Water), WaterKind::Lake, false },
			{ "Hollowmere", static_cast<std::uint32_t>(FLP::Emit::Material::Water), WaterKind::Lake, false },
			{ "Veil", static_cast<std::uint32_t>(FLP::Emit::Material::Water), WaterKind::Lake, false },
			{ "Ruincity", static_cast<std::uint32_t>(FLP::Emit::Material::Acid), WaterKind::Lake, false },
			{ "Cometfall", static_cast<std::uint32_t>(FLP::Emit::Material::Ice), WaterKind::Lake, false },
			{ "Holowake", static_cast<std::uint32_t>(FLP::Emit::Material::Plasma), WaterKind::None, false },
			{ "Synthgrid", static_cast<std::uint32_t>(FLP::Emit::Material::Plasma), WaterKind::None, false },
			{ "Bladeworld", static_cast<std::uint32_t>(FLP::Emit::Material::Ice), WaterKind::None, false },
			{ "Sandsea", static_cast<std::uint32_t>(FLP::Emit::Material::Sand), WaterKind::None, false },
			{ "Watcherwake", static_cast<std::uint32_t>(FLP::Emit::Material::Flesh), WaterKind::Lake, false },
			{ "Clockwork", static_cast<std::uint32_t>(FLP::Emit::Material::Brass), WaterKind::None, false },
			{ "Foldwake", FLP::Catalog::AnomalyId::PhasingVapor, WaterKind::None, false },
			{ "Shattercrust", FLP::Catalog::AnomalyId::RiftDust, WaterKind::None, false },
			{ "Alkahest", static_cast<std::uint32_t>(FLP::Emit::Material::Acid), WaterKind::Lake, false },
			{ "Pyrezero", static_cast<std::uint32_t>(FLP::Emit::Material::Ember), WaterKind::None, false },
			{ "Skyneedle", FLP::Catalog::AnomalyId::Gravium, WaterKind::None, false },
			{ "Patchwork", FLP::Catalog::AnomalyId::ExoticMatter, WaterKind::Lake, false },
			{ "Railspan", static_cast<std::uint32_t>(FLP::Emit::Material::Iron), WaterKind::None, false },
			{ "Skylands", FLP::Catalog::AnomalyId::Gravium, WaterKind::Lake, true },
		};

		struct ChunkKey
		{
			std::uint32_t world{ 0 };
			std::int32_t  x{ 0 };
			std::int32_t  y{ 0 };

			[[nodiscard]] bool operator==(const ChunkKey& a_o) const noexcept
			{
				return world == a_o.world && x == a_o.x && y == a_o.y;
			}
		};

		struct ChunkKeyHash
		{
			std::size_t operator()(const ChunkKey& a_k) const noexcept
			{
				std::uint64_t h = a_k.world;
				h ^= static_cast<std::uint64_t>(static_cast<std::uint32_t>(a_k.x) + 0x9e3779b9u) + (h << 6) + (h >> 2);
				h ^= static_cast<std::uint64_t>(static_cast<std::uint32_t>(a_k.y) + 0x9e3779b9u) + (h << 6) + (h >> 2);
				return static_cast<std::size_t>(h);
			}
		};

		struct Pending
		{
			ChunkKey      key;
			std::uint32_t cell{ 0 };
			bool          attach{ true };
			bool          interior{ false };
		};

		struct EmitCmd
		{
			float         x{ 0 };
			float         y{ 0 };
			float         z{ 0 };
			float         dx{ 0 };
			float         dy{ 0 };
			float         dz{ 0 };
			std::uint32_t material{ 0 };
			std::uint32_t count{ 0 };
			float         speed{ 1.0f };
			bool          film{ false };
		};

		struct Snapshot
		{
			std::uint64_t serial{ 0 };
			ChunkKey      key;
			std::uint32_t cell{ 0 };
			bool          attach{ true };
			bool          interior{ false };
			float         px{ 0 };
			float         py{ 0 };
			float         pz{ 0 };
			std::uint32_t material{ 0 };
			WaterKind     water{ WaterKind::None };
			bool          invert{ false };
			std::uint32_t maxParticles{ 18 };
			std::uint32_t maxEmitters{ 6 };
			float         radius{ 420.0f };
			bool          skipGpu{ false };
		};

		struct TickResult
		{
			std::uint64_t        serial{ 0 };
			ChunkKey             key;
			std::uint32_t        cell{ 0 };
			bool                 attach{ true };
			bool                 interior{ false };
			bool                 invert{ false };
			float                gravity{ 1.0f };
			std::uint32_t        material{ 0 };
			WaterKind            water{ WaterKind::None };
			float                cx{ 0 };
			float                cy{ 0 };
			float                planeZ{ 0 };
			float                radius{ 420.0f };
			std::vector<EmitCmd> emits;
		};

		struct SwimVolume
		{
			ChunkKey  key;
			float     cx{ 0 };
			float     cy{ 0 };
			float     planeZ{ 0 };
			float     radius{ 0 };
			float     depth{ 220.0f };
			WaterKind water{ WaterKind::None };
			bool      invert{ false };
			bool      active{ false };
			std::uint32_t material{ 0 };
		};

		bool          g_enabled{ true };
		bool          g_gpuOceans{ true };
		bool          g_surfaceFilm{ true };
		bool          g_invertGravity{ true };
		bool          g_swim{ true };
		// Swimming in pooled GPU liquid (a flooded room, a lake of spilt
		// oil): no design doc, from the physics. A body (~1.0 kg/L) floats in
		// liquid at least fParticleSwimDensity dense, once the liquid stands
		// higher than fParticleSwimDepth above the feet. Heavier liquids hold
		// you higher. Grid cells are 1 m, so depth is an estimate.
		bool          g_particleSwim{ true };
		float         g_particleSwimDepth{ 1.1f };
		float         g_particleSwimDensity{ 0.85f };
		std::uint32_t g_particleFullCell{ 4500 };  // measured: a resting 1 m cell holds ~5000
		bool          g_swimFromParticles{ false };
		std::uint32_t g_particleSwimMat{ 0 };
		// Quicksand: thick granular or viscous stuff (sand, mud, tar, waste)
		// standing round the legs grabs the body. It drags against the way
		// you move, harder the thicker it is. You cannot sink into the floor
		// collision under it, so it holds you rather than swallowing you.
		bool          g_bog{ true };
		float         g_bogDepth{ 0.35f };
		float         g_bogStrength{ 3.0f };
		bool          g_gpuWhileSwimming{ false };
		std::uint32_t g_oceanParticles{ 48 };
		std::uint32_t g_lakeParticles{ 18 };
		std::uint32_t g_shoreParticles{ 6 };
		std::uint32_t g_maxEmitters{ 8 };
		float         g_lakeRadius{ 420.0f };
		float         g_oceanRadius{ 900.0f };
		float         g_swimWade{ 48.0f };
		float         g_lakeDepth{ 220.0f };
		float         g_oceanDepth{ 720.0f };

		SwimVolume           g_volume{};
		bool                 g_drivingSwim{ false };
		bool                 g_culledForSwim{ false };
		RE::TESWaterForm*    g_ownedWater{ nullptr };
		bool                 g_driveShader{ true };

		struct ShaderSnap
		{
			RE::TESWaterForm* form{ nullptr };
			float             displacementForce{ 0 };
			float             displacementVelocity{ 0 };
			float             displacementSize{ 0 };
			float             displacementFalloff{ 0 };
			float             displacementDampener{ 0 };
			float             normalMagnitude{ 0 };
			float             wind1{ 0 };
			RE::NiPoint3      linear{};
			RE::NiPoint3      angular{};
			bool              live{ false };
		};

		ShaderSnap g_shader{};

		std::atomic<std::uint64_t> g_serial{ 1 };
		SFCF::Jobs::Pending g_pendingJob;
		std::mutex                 g_pendingMutex;
		std::vector<Pending>       g_pending;
		std::unordered_map<ChunkKey, std::uint32_t, ChunkKeyHash> g_chunks;

		bool g_installed{ false };

		class FullyLoadedSink final : public RE::BSTEventSink<RE::TESCellFullyLoadedEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::TESCellFullyLoadedEvent& a_event,
				RE::BSTEventSource<RE::TESCellFullyLoadedEvent>*) override;
		};

		class AttachSink final : public RE::BSTEventSink<RE::CellAttachDetachEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(
				const RE::CellAttachDetachEvent& a_event,
				RE::BSTEventSource<RE::CellAttachDetachEvent>*) override;
		};

		FullyLoadedSink g_loadedSink{};
		AttachSink      g_attachSink{};

		[[nodiscard]] bool ContainsI(std::string_view a_hay, std::string_view a_needle)
		{
			if (a_needle.empty() || a_hay.size() < a_needle.size()) {
				return false;
			}
			for (std::size_t i = 0; i + a_needle.size() <= a_hay.size(); ++i) {
				bool ok = true;
				for (std::size_t j = 0; j < a_needle.size(); ++j) {
					const auto a = static_cast<unsigned char>(a_hay[i + j]);
					const auto b = static_cast<unsigned char>(a_needle[j]);
					if (std::tolower(a) != std::tolower(b)) {
						ok = false;
						break;
					}
				}
				if (ok) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] const Profile* FindProfile(std::string_view a_editor)
		{
			if (a_editor.empty()) {
				return nullptr;
			}
			for (const auto& row : kProfiles) {
				if (ContainsI(a_editor, row.needle)) {
					return &row;
				}
			}
			return nullptr;
		}

		// The 1.16.244 TESObjectCELL layout is not fully verified: cellData can hold
		// a stale or non-EXTERIOR_DATA pointer (crashed on `coc NATheLodge`), so
		// only dereference memory that is committed and readable.
		[[nodiscard]] bool ReadableMem(const void* a_ptr, std::size_t a_bytes) noexcept
		{
			if (!a_ptr || (reinterpret_cast<std::uintptr_t>(a_ptr) & 3u) != 0) {
				return false;
			}
			MEMORY_BASIC_INFORMATION mbi{};
			if (!::VirtualQuery(a_ptr, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT ||
				(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0) {
				return false;
			}
			const std::uintptr_t end = reinterpret_cast<std::uintptr_t>(mbi.BaseAddress) + static_cast<std::uintptr_t>(mbi.RegionSize);
			return reinterpret_cast<std::uintptr_t>(a_ptr) + static_cast<std::uintptr_t>(a_bytes) <= end;
		}

		[[nodiscard]] bool IsLiveCell(RE::TESObjectCELL* a_cell) noexcept
		{
			return ReadableMem(a_cell, sizeof(RE::TESObjectCELL)) && a_cell->Is(RE::FormType::kCELL);
		}

		[[nodiscard]] ChunkKey KeyOf(RE::TESObjectCELL* a_cell)
		{
			ChunkKey key;
			if (!a_cell) {
				return key;
			}
			auto* world = a_cell->GetWorldSpace();
			key.world = world ? world->GetFormID() : a_cell->GetFormID();
			// Grid coordinates only mean something for a cell inside a worldspace.
			if (world && !a_cell->IsInterior()) {
				const auto* ext = a_cell->cellData.exterior;
				if (ReadableMem(ext, sizeof(ext->cellX) + sizeof(ext->cellY))) {
					key.x = ext->cellX;
					key.y = ext->cellY;
				}
			}
			return key;
		}

		void QueueCell(RE::TESObjectCELL* a_cell, bool a_attach)
		{
			if (!g_enabled || !IsLiveCell(a_cell)) {
				return;
			}
			Pending p;
			p.key = KeyOf(a_cell);
			p.cell = a_cell->GetFormID();
			p.attach = a_attach;
			p.interior = a_cell->IsInterior();
			const std::scoped_lock lock{ g_pendingMutex };
			if (g_pending.size() >= 64) {
				g_pending.erase(g_pending.begin());
			}
			g_pending.push_back(p);
		}

		[[nodiscard]] bool IsNpCollision(RE::NiCollisionObject* a_col)
		{
			if (!a_col) {
				return false;
			}
			const auto vt = *reinterpret_cast<std::uintptr_t*>(a_col);
			if (!SFCF::Sig::AddressLibraryPresent()) {
				return false;
			}
			REL::Relocation<std::uintptr_t> linked{ RE::VTABLE::bhkNPCollisionObject[0] };
			REL::Relocation<std::uintptr_t> unlinked{ RE::VTABLE::bhkNPCollisionObjectUnlinked[0] };
			return vt == linked.address() || vt == unlinked.address();
		}

		[[nodiscard]] std::uint32_t BodyIdFromNode(RE::NiAVObject* a_node, int a_depth)
		{
			if (!a_node || a_depth > 8) {
				return RE::bhkNPCollisionObject::kInvalidBodyId;
			}
			if (IsNpCollision(a_node->collisionObject.get())) {
				auto* np = reinterpret_cast<RE::bhkNPCollisionObject*>(a_node->collisionObject.get());
				if (np->HasBodyId()) {
					return np->BodyId();
				}
			}
			if (auto* node = a_node->GetAsNiNode()) {
				for (auto& child : node->Children()) {
					const auto id = BodyIdFromNode(child.get(), a_depth + 1);
					if (id != RE::bhkNPCollisionObject::kInvalidBodyId) {
						return id;
					}
				}
			}
			return RE::bhkNPCollisionObject::kInvalidBodyId;
		}

		[[nodiscard]] std::uint32_t BodyIdOf(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return RE::bhkNPCollisionObject::kInvalidBodyId;
			}
			const auto  lock = a_ref->loadedData.LockRead();
			const auto* data = *lock;
			if (!data || !data->data3D) {
				return RE::bhkNPCollisionObject::kInvalidBodyId;
			}
			return BodyIdFromNode(data->data3D.get(), 0);
		}

		[[nodiscard]] RE::TESWaterForm* ResolveWater(RE::TESObjectREFR* a_ref)
		{
			if (a_ref) {
				if (auto* cell = a_ref->parentCell) {
					if (auto* world = cell->GetWorldSpace()) {
						if (world->worldWater) {
							return world->worldWater;
						}
						if (world->lodWater) {
							return world->lodWater;
						}
						if (world->biome && world->biome->water) {
							return world->biome->water;
						}
					}
				}
			}
			return RE::TESForm::LookupByID<RE::TESWaterForm>(0x18);
		}

		void StampWater(RE::TESObjectREFR* a_ref, RE::TESWaterForm* a_water, float a_height)
		{
			if (!a_ref) {
				return;
			}
			const auto lock = a_ref->loadedData.LockWrite();
			auto*      data = *lock;
			if (!data) {
				return;
			}
			data->currentWaterType = a_water;
			data->relevantWaterHeight = a_height;
		}

		void ExitSwim(RE::Actor* a_actor, float a_seconds)
		{
			if (!g_drivingSwim || !a_actor) {
				g_drivingSwim = false;
				g_ownedWater = nullptr;
				g_culledForSwim = false;
				return;
			}
			const auto body = BodyIdOf(a_actor);
			const float dry = a_actor->GetPosition().z - 1.0e6f;
			if (body != RE::bhkNPCollisionObject::kInvalidBodyId) {
				a_actor->ProcessInWater(body, dry, a_seconds);
			}
			{
				const auto lock = a_actor->loadedData.LockWrite();
				auto*      data = *lock;
				if (data && (data->currentWaterType == g_ownedWater || g_ownedWater)) {
					data->currentWaterType = nullptr;
					data->relevantWaterHeight = dry;
				}
			}
			a_actor->boolBits.reset(RE::Actor::BOOL_BITS::kInWater, RE::Actor::BOOL_BITS::kSwimming);
			a_actor->boolFlags.reset(RE::Actor::BOOL_FLAGS::kUnderwater);
			if (g_volume.material && g_shoreParticles && !g_swimFromParticles) {
				const auto pos = a_actor->GetPosition();
				(void)FLP::Emit::SplashAt(
					pos.x, pos.y, g_volume.planeZ, g_volume.material, g_shoreParticles, 0.45f, 0.50f);
			}
			g_drivingSwim = false;
			g_ownedWater = nullptr;
			g_culledForSwim = false;
			g_swimFromParticles = false;
			g_particleSwimMat = 0;
			Wetness::LeaveVolume(a_actor);
		}

		void EnterSwim(RE::Actor* a_actor, float a_height, float a_seconds)
		{
			auto* water = ResolveWater(a_actor);
			StampWater(a_actor, water, a_height);
			const auto body = BodyIdOf(a_actor);
			if (body != RE::bhkNPCollisionObject::kInvalidBodyId) {
				a_actor->ProcessInWater(body, a_height, a_seconds);
			} else {
				a_actor->boolBits.set(RE::Actor::BOOL_BITS::kInWater, RE::Actor::BOOL_BITS::kSwimming);
			}
			g_drivingSwim = true;
			g_ownedWater = water;
			if (g_swimFromParticles) {
				// The pool IS the particles: never cull it, coat in its liquid.
				Wetness::EnterVolume(a_actor, g_particleSwimMat);
				return;
			}
			Wetness::EnterVolume(a_actor, g_volume.material);
			if (!g_gpuWhileSwimming && !g_culledForSwim && g_volume.material != 0 && g_volume.radius > 1.0f) {
				FLP::Particles::CullSphere(
					g_volume.cx, g_volume.cy, g_volume.planeZ, g_volume.radius * 1.15f, g_volume.material);
				g_culledForSwim = true;
			}
		}

		[[nodiscard]] bool InsideVolume(const RE::NiPoint3& a_pos)
		{
			if (!g_volume.active || g_volume.water == WaterKind::None || g_volume.radius <= 1.0f) {
				return false;
			}
			const float dx = a_pos.x - g_volume.cx;
			const float dy = a_pos.y - g_volume.cy;
			if (dx * dx + dy * dy > g_volume.radius * g_volume.radius) {
				return false;
			}
			const float wade = g_swimWade;
			if (g_volume.invert || g_volume.water == WaterKind::Sky) {
				return a_pos.z >= g_volume.planeZ - wade && a_pos.z <= g_volume.planeZ + g_volume.depth;
			}
			return a_pos.z <= g_volume.planeZ + wade && a_pos.z >= g_volume.planeZ - g_volume.depth;
		}

		[[nodiscard]] float ReportHeight(const RE::NiPoint3& a_pos)
		{
			if (g_volume.invert || g_volume.water == WaterKind::Sky) {
				return a_pos.z + 96.0f;
			}
			return g_volume.planeZ + WaveField::HeightAt(a_pos.x, a_pos.y);
		}

		void RestoreShader()
		{
			if (!g_shader.live || !g_shader.form) {
				g_shader = {};
				return;
			}
			g_shader.form->data.displacementForce = g_shader.displacementForce;
			g_shader.form->data.displacementVelocity = g_shader.displacementVelocity;
			g_shader.form->data.displacementSize = g_shader.displacementSize;
			g_shader.form->data.displacementFalloff = g_shader.displacementFalloff;
			g_shader.form->data.displacementDampener = g_shader.displacementDampener;
			g_shader.form->data.normalMagnitude = g_shader.normalMagnitude;
			g_shader.form->data.windSpeedLayer1 = g_shader.wind1;
			g_shader.form->linearVelocity = g_shader.linear;
			g_shader.form->angularVelocity = g_shader.angular;
			g_shader.form->needUpdate = true;
			g_shader = {};
		}

		void DriveShader()
		{
			if (!g_driveShader || !g_volume.active || !WaveField::Active()) {
				RestoreShader();
				return;
			}
			auto* player = Essence::PlayerActor();
			auto* water = g_ownedWater ? g_ownedWater : (player ? ResolveWater(player) : nullptr);
			if (!water) {
				RestoreShader();
				return;
			}
			if (!g_shader.live || g_shader.form != water) {
				RestoreShader();
				g_shader.form = water;
				g_shader.displacementForce = water->data.displacementForce;
				g_shader.displacementVelocity = water->data.displacementVelocity;
				g_shader.displacementSize = water->data.displacementSize;
				g_shader.displacementFalloff = water->data.displacementFalloff;
				g_shader.displacementDampener = water->data.displacementDampener;
				g_shader.normalMagnitude = water->data.normalMagnitude;
				g_shader.wind1 = water->data.windSpeedLayer1;
				g_shader.linear = water->linearVelocity;
				g_shader.angular = water->angularVelocity;
				g_shader.live = true;
			}
			float        amp = 0.0f;
			RE::NiPoint3 flow{};
			if (player) {
				const auto pos = player->GetPosition();
				constexpr float kOff[5][2] = {
					{ 0.0f, 0.0f }, { 72.0f, 0.0f }, { -72.0f, 0.0f }, { 0.0f, 72.0f }, { 0.0f, -72.0f }
				};
				for (const auto& o : kOff) {
					amp = std::max(amp, std::abs(WaveField::HeightAt(pos.x + o[0], pos.y + o[1])));
					flow = flow + WaveField::FlowAt(pos.x + o[0], pos.y + o[1]);
				}
				flow = RE::NiPoint3{ flow.x * 0.2f, flow.y * 0.2f, 0.0f };
			}
			amp = std::clamp(amp / 18.0f, 0.0f, 1.0f);
			water->data.displacementForce = g_shader.displacementForce + amp * 0.55f;
			water->data.displacementVelocity = g_shader.displacementVelocity + 0.12f + amp * 0.32f;
			water->data.displacementSize = g_shader.displacementSize + amp * 0.65f;
			water->data.displacementFalloff = g_shader.displacementFalloff;
			water->data.displacementDampener = g_shader.displacementDampener * (1.0f - amp * 0.28f);
			water->data.normalMagnitude = g_shader.normalMagnitude + amp * 0.42f;
			water->data.windSpeedLayer1 = g_shader.wind1 + amp * 0.40f;
			water->linearVelocity = RE::NiPoint3{ flow.x * 0.014f, flow.y * 0.014f, 0.0f };
			water->angularVelocity = RE::NiPoint3{ 0.0f, 0.0f, amp * 0.10f };
			water->needUpdate = true;
		}

		// Liquid standing over the feet, from the particle grid (1 m cells).
		// Returns the surface height for the swim plane, or nothing when it is
		// too shallow, not a liquid, or too thin to hold a body up.
		[[nodiscard]] std::optional<float> ParticlePoolSurface(const RE::NiPoint3& a_feet, std::uint32_t& a_mat)
		{
			if (!g_particleSwim) {
				return std::nullopt;
			}
			// Depth of the liquid column at one spot, from the cell holding
			// the feet up. The 1 m grid is not aligned to the floor, so the
			// feet cell is only partly above it and never reads full.
			const auto column = [&](float a_x, float a_y, float a_bodyShare, std::uint32_t& a_m, bool& a_found) {
				float d = 0.0f;
				for (int k = 0; k < 4; ++k) {
					const auto s = FLP::Particles::At(a_x, a_y, a_feet.z + 0.05f + static_cast<float>(k));
					if (s.count == 0 || s.material < 0 || !FLP::Catalog::IsLiquid(static_cast<std::uint32_t>(s.material))) {
						break;
					}
					const float fill = std::min(1.0f, static_cast<float>(s.count) / (static_cast<float>(g_particleFullCell) * (1.0f - a_bodyShare)));
					d += fill;
					if (!a_found) {
						a_m = static_cast<std::uint32_t>(s.material);
						a_found = true;
					}
					if (fill < 0.95f && k > 0) {
						break;
					}
				}
				return d;
			};
			// Average the column under the body with four around it so the
			// reading does not jump as the liquid sloshes across cell edges.
			// The body fills part of its own column (the capsule pushes the
			// liquid out), so the same count stands higher there.
			constexpr float kBodyShare = 0.30f;
			constexpr float kRing = 0.6f;
			std::uint32_t mat = 0;
			bool found = false;  // water is material 0, so 0 cannot mean "none"
			float depth = column(a_feet.x, a_feet.y, kBodyShare, mat, found);
			depth += column(a_feet.x + kRing, a_feet.y, 0.0f, mat, found);
			depth += column(a_feet.x - kRing, a_feet.y, 0.0f, mat, found);
			depth += column(a_feet.x, a_feet.y + kRing, 0.0f, mat, found);
			depth += column(a_feet.x, a_feet.y - kRing, 0.0f, mat, found);
			depth /= 5.0f;
			if (found && depth < g_particleSwimDepth) {
				static auto s_next = std::chrono::steady_clock::time_point{};
				static int  s_lines = 0;
				const auto  now = std::chrono::steady_clock::now();
				if (s_lines < 10 && now >= s_next) {
					s_next = now + std::chrono::seconds(2);
					++s_lines;
					REX::INFO("[LandSegments] particle liquid {} at the feet is {:.2f} m deep (swim needs {:.2f})",
						mat, depth, g_particleSwimDepth);
				}
			}
			if (!found || depth < g_particleSwimDepth) {
				return std::nullopt;
			}
			const float rho = FLP::Catalog::Density(mat);
			if (rho < g_particleSwimDensity) {
				return std::nullopt;  // too thin to float in: you sink and wade
			}
			a_mat = mat;
			// Denser liquid floats the body higher (a person rides high in
			// brine, higher still on mercury): raise the reported surface.
			const float lift = std::clamp(0.35f * (1.0f - 1.0f / rho), 0.0f, 0.35f);
			return a_feet.z + depth + lift;
		}

		// Quicksand slows the player through SpeedMult (the same seam
		// EnergyLeach uses): Motion::Push refuses the player's body. The
		// original value is kept and put back the moment you are out.
		//
		// Applied as a temporary modifier through ModActorValue (vtable slot 07,
		// checked on 1.16.244) and undone by the exact delta. SetActorValue
		// (slot 0A) is unchecked on this version: walking through liquid sped
		// the player up instead of slowing them.
		struct BogState
		{
			bool  applied{ false };
			float original{ 100.0f };
			float delta{ 0.0f };  // what we have added to SpeedMult (<= 0)
		};
		BogState g_bogState{};

		void BogSetDelta(RE::Actor* a_player, float a_delta)
		{
			auto* av = RE::ActorValue::GetSingleton();
			if (!a_player || !av || !av->speedMult) {
				return;
			}
			const float step = a_delta - g_bogState.delta;
			if (std::abs(step) > 0.01f) {
				a_player->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kTemporary, *av->speedMult, step);
				g_bogState.delta = a_delta;
			}
		}

		void BogRelease(RE::Actor* a_player)
		{
			if (!g_bogState.applied) {
				return;
			}
			BogSetDelta(a_player, 0.0f);
			g_bogState.applied = false;
		}

		void BogTick(RE::Actor* a_player, const RE::NiPoint3& a_pos, float a_seconds)
		{
			static float s_since = 0.0f;
			static int   s_lines = 0;
			s_since += a_seconds;
			if (s_since < 0.1f) {
				return;
			}
			s_since = 0.0f;
			if (!g_bog || !a_player) {
				BogRelease(a_player);
				return;
			}
			// How deep, and how thick, is the stuff round the legs?
			float depth = 0.0f;
			float thick = 0.0f;
			std::uint32_t mat = 0;
			for (int k = 0; k < 2; ++k) {
				const auto smp = FLP::Particles::At(a_pos.x, a_pos.y, a_pos.z + 0.05f + static_cast<float>(k));
				if (smp.count == 0 || smp.material < 0) {
					break;
				}
				const auto m = static_cast<std::uint32_t>(smp.material);
				const float visc = FLP::Catalog::Viscosity(m);
				const bool grabby = FLP::Catalog::IsGranular(m) || visc >= 0.8f;
				if (!grabby) {
					break;
				}
				const float fill = std::min(1.0f, static_cast<float>(smp.count) / static_cast<float>(g_particleFullCell));
				depth += fill;
				thick = std::max(thick, FLP::Catalog::IsGranular(m) ? 0.9f : std::min(visc, 2.0f));
				mat = mat ? mat : m;
				if (fill < 0.95f && k > 0) {
					break;
				}
			}
			auto* av = RE::ActorValue::GetSingleton();
			if (depth < g_bogDepth || mat == 0 || !av || !av->speedMult) {
				BogRelease(a_player);
				return;
			}
			if (!g_bogState.applied) {
				g_bogState.original = a_player->GetActorValue(*av->speedMult);
				if (g_bogState.original <= 1.0f) {
					g_bogState.original = 100.0f;
				}
				g_bogState.applied = true;
			}
			// Deeper and thicker holds harder: knee-deep sand ~half speed,
			// waist-deep tar a crawl. Never fully stuck.
			const float grip = std::clamp(0.25f * g_bogStrength * thick * std::min(depth, 1.5f), 0.0f, 0.85f);
			BogSetDelta(a_player, -g_bogState.original * grip);
			if (s_lines < 10) {
				++s_lines;
				REX::INFO("[LandSegments] bogged in {} (depth {:.2f}, thick {:.2f}): speed x{:.2f}, SpeedMult now {:.1f} (was {:.1f})",
					mat, depth, thick, 1.0f - grip, a_player->GetActorValue(*av->speedMult), g_bogState.original);
			}
		}

		void SwimTick(float a_seconds)
		{
			if (!g_swim || a_seconds <= 0.0f) {
				return;
			}
			auto* player = Essence::PlayerActor();
			if (!player || !player->parentCell) {
				ExitSwim(player, a_seconds);
				return;
			}
			if (!g_drivingSwim && player->IsInWater()) {
				return;
			}
			const auto pos = player->GetPosition();
			if (!InsideVolume(pos)) {
				std::uint32_t mat = 0;
				if (const auto surface = ParticlePoolSurface(pos, mat)) {
					if (!g_swimFromParticles || mat != g_particleSwimMat) {  // also logs the first entry into water (0)
						REX::INFO("[LandSegments] swimming in particle liquid {} (surface {:.2f} m over the feet)",
							mat, *surface - pos.z);
					}
					BogRelease(player);
					g_swimFromParticles = true;
					g_particleSwimMat = mat;
					EnterSwim(player, *surface, a_seconds);
					return;
				}
				ExitSwim(player, a_seconds);
				BogTick(player, pos, a_seconds);
				return;
			}
			g_swimFromParticles = false;
			EnterSwim(player, ReportHeight(pos), a_seconds);
		}

		[[nodiscard]] Snapshot MakeSnapshot(const Pending& a_pending)
		{
			Snapshot snap;
			snap.serial = g_serial.load(std::memory_order_relaxed);
			snap.key = a_pending.key;
			snap.cell = a_pending.cell;
			snap.attach = a_pending.attach;
			snap.interior = a_pending.interior;
			if (auto* player = Essence::PlayerActor()) {
				const auto pos = player->GetPosition();
				snap.px = pos.x;
				snap.py = pos.y;
				snap.pz = pos.z;
			}
			const auto* profile = FindProfile(PlanetContext::PlanetEditorID());
			if (profile) {
				snap.material = profile->material;
				snap.water = profile->water;
				snap.invert = profile->invert;
			}
			snap.maxParticles = snap.water == WaterKind::Ocean ? g_oceanParticles : g_lakeParticles;
			snap.maxEmitters = g_maxEmitters;
			snap.radius = snap.water == WaterKind::Ocean ? g_oceanRadius : g_lakeRadius;
			snap.skipGpu = !g_gpuOceans ||
			               ((g_drivingSwim || InsideVolume(RE::NiPoint3{ snap.px, snap.py, snap.pz })) &&
			                !g_gpuWhileSwimming);
			return snap;
		}

		[[nodiscard]] TickResult Simulate(const Snapshot& a_snap)
		{
			TickResult out;
			out.serial = a_snap.serial;
			out.key = a_snap.key;
			out.cell = a_snap.cell;
			out.attach = a_snap.attach;
			out.interior = a_snap.interior;
			out.invert = a_snap.invert;
			out.material = a_snap.material;
			out.water = a_snap.water;
			out.gravity = a_snap.invert ? -1.0f : 1.0f;
			out.radius = a_snap.radius;

			const float originX = (static_cast<float>(a_snap.key.x) + 0.5f) * kCellSize;
			const float originY = (static_cast<float>(a_snap.key.y) + 0.5f) * kCellSize;
			out.cx = a_snap.interior ? a_snap.px : originX;
			out.cy = a_snap.interior ? a_snap.py : originY;
			const float up = a_snap.invert ? 1.0f : -1.0f;
			const float lift = a_snap.water == WaterKind::Sky ? 180.0f : (a_snap.water == WaterKind::Ocean ? 8.0f : 24.0f);
			out.planeZ = a_snap.pz + up * lift;

			if (!a_snap.attach || a_snap.water == WaterKind::None || a_snap.material == 0 || a_snap.skipGpu) {
				return out;
			}

			const float cx = out.cx;
			const float cy = out.cy;
			const float cz = a_snap.pz;

			const auto emitters = std::max<std::uint32_t>(1, a_snap.maxEmitters);
			const auto per = std::max<std::uint32_t>(4, a_snap.maxParticles / emitters);
			out.emits.reserve(emitters);
			for (std::uint32_t i = 0; i < emitters; ++i) {
				const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(emitters);
				const float ang = t * 6.2831853f;
				const float ring = a_snap.radius * (0.18f + 0.72f * t);
				EmitCmd cmd;
				cmd.x = cx + std::cos(ang) * ring;
				cmd.y = cy + std::sin(ang) * ring;
				cmd.z = cz + up * lift;
				cmd.dx = 0.0f;
				cmd.dy = 0.0f;
				cmd.dz = up;
				cmd.material = a_snap.material;
				cmd.count = per;
				cmd.speed = a_snap.invert ? 0.55f : 0.28f;
				cmd.film = a_snap.water != WaterKind::None;
				out.emits.push_back(cmd);
			}
			return out;
		}

		void ApplyResult(TickResult&& a_result)
		{
			if (a_result.serial != g_serial.load(std::memory_order_acquire)) {
				return;
			}
			if (!a_result.attach) {
				g_chunks.erase(a_result.key);
				if (g_volume.active && g_volume.key == a_result.key) {
					g_volume = {};
					RestoreShader();
					WaveField::Clear();
				}
				return;
			}
			g_chunks[a_result.key] = a_result.cell;

			if (a_result.water != WaterKind::None) {
				g_volume.active = true;
				g_volume.key = a_result.key;
				g_volume.cx = a_result.cx;
				g_volume.cy = a_result.cy;
				g_volume.planeZ = a_result.planeZ;
				g_volume.radius = a_result.radius;
				g_volume.water = a_result.water;
				g_volume.invert = a_result.invert;
				g_volume.depth = a_result.water == WaterKind::Ocean ? g_oceanDepth : g_lakeDepth;
				g_volume.material = a_result.material;
				WaveField::Bind(
					g_volume.cx, g_volume.cy, g_volume.planeZ, g_volume.radius,
					g_volume.depth, g_volume.material, g_volume.invert);
				{
					// Bot diagnostics: our plane next to what the engine thinks.
					float         pz = 0.0f;
					float         engineH = 0.0f;
					std::uint32_t engineWater = 0;
					if (auto* player = Essence::PlayerActor()) {
						pz = player->GetPosition().z;
						const auto  lock = player->loadedData.LockRead();
						const auto* data = *lock;
						if (data) {
							engineH = data->relevantWaterHeight;
							engineWater = data->currentWaterType ? data->currentWaterType->GetFormID() : 0;
						}
					}
					const auto* resolved = ResolveWater(Essence::PlayerActor());
					REX::INFO(
						"[LandSegments] water volume bound: planet '{}' kind {} mat {} centre ({:.1f}, {:.1f}) plane {:.2f} radius {:.1f} depth {:.1f} | player z {:.2f} engine water {:08X} height {:.2f} world water {:08X}",
						PlanetContext::PlanetEditorID(), static_cast<int>(g_volume.water), g_volume.material,
						g_volume.cx, g_volume.cy, g_volume.planeZ, g_volume.radius, g_volume.depth,
						pz, engineWater, engineH, resolved ? resolved->GetFormID() : 0u);
				}
			}

			if (g_invertGravity && a_result.invert && a_result.interior && a_result.cell) {
				if (auto* cell = RE::TESForm::LookupByID<RE::TESObjectCELL>(a_result.cell)) {
					cell->SetGravityScale(a_result.gravity);
				}
			}

			if (!g_gpuOceans) {
				return;
			}
			auto* player = Essence::PlayerActor();
			const bool immersed = g_drivingSwim || (player && InsideVolume(player->GetPosition()));
			if (immersed && !g_gpuWhileSwimming) {
				return;
			}
			for (const auto& cmd : a_result.emits) {
				(void)FLP::Emit::EmitAt(
					cmd.x, cmd.y, cmd.z, cmd.dx, cmd.dy, cmd.dz, cmd.material, cmd.count, cmd.speed);
				if (g_surfaceFilm && cmd.film && player) {
					SurfaceFlow::Seed(player, RE::NiPoint3{ cmd.x, cmd.y, cmd.z }, cmd.material, 1.15f);
				}
				WaveField::Ingest(cmd.x, cmd.y, cmd.material, 1.15f);
			}
		}

		void DumpLoadCellVtable()
		{
			if (!SFCF::Sig::AddressLibraryPresent()) {
				return;
			}
			try {
				REL::Relocation<std::uintptr_t> vtable{ RE::VTABLE::LoadedCellDB__LoadCell[0] };
				const auto addr = vtable.address();
				if (!addr) {
					REX::WARN("[LandSegments] LoadedCellDB::LoadCell vtable resolved to null.");
					return;
				}
				REX::INFO(
					"[LandSegments] LoadedCellDB::LoadCell vtable {:#x} (ID 395773). "
					"Slots dumped: 41025, 58022, 41022, 127078-127081, 35606, 137314, 41023, 41024.",
					addr);
			} catch (const std::exception& e) {
				REX::WARN("[LandSegments] LoadCell vtable dump failed: {}", e.what());
			}
		}
	}

	RE::BSEventNotifyControl FullyLoadedSink::ProcessEvent(
		const RE::TESCellFullyLoadedEvent& a_event,
		RE::BSTEventSource<RE::TESCellFullyLoadedEvent>*)
	{
		QueueCell(a_event.cell.get(), true);
		return RE::BSEventNotifyControl::kContinue;
	}

	RE::BSEventNotifyControl AttachSink::ProcessEvent(
		const RE::CellAttachDetachEvent& a_event,
		RE::BSTEventSource<RE::CellAttachDetachEvent>*)
	{
		using Type = RE::CellAttachDetachEvent::Type;
		if (a_event.type == Type::kPostAttach) {
			QueueCell(a_event.cell, true);
		} else if (a_event.type == Type::kPostDetach) {
			QueueCell(a_event.cell, false);
		}
		return RE::BSEventNotifyControl::kContinue;
	}

	void Init()
	{
		const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
		g_enabled = ini.GetBool("Anchorage", "bSurfaceMaterials", true);
		g_gpuOceans = ini.GetBool("Anchorage", "bGpuOceans", true);
		g_surfaceFilm = ini.GetBool("Anchorage", "bSurfaceFilm", true);
		g_invertGravity = ini.GetBool("Anchorage", "bInvertInteriorGravity", true);
		g_oceanParticles = static_cast<std::uint32_t>(std::max<std::int64_t>(4, ini.GetInt("Anchorage", "iOceanParticles", 48)));
		g_lakeParticles = static_cast<std::uint32_t>(std::max<std::int64_t>(4, ini.GetInt("Anchorage", "iLakeParticles", 18)));
		g_maxEmitters = static_cast<std::uint32_t>(std::clamp<std::int64_t>(ini.GetInt("Anchorage", "iMaxEmitters", 8), 1, 16));
		g_lakeRadius = ini.GetFloat("Anchorage", "fLakeRadius", 420.0f);
		g_oceanRadius = ini.GetFloat("Anchorage", "fOceanRadius", 900.0f);
		g_swim = ini.GetBool("Anchorage", "bSwimInSimulated", true);
		g_particleSwim = ini.GetBool("Anchorage", "bSwimInParticleLiquid", true);
		g_bog = ini.GetBool("Anchorage", "bQuicksand", true);
		g_bogDepth = ini.GetFloat("Anchorage", "fQuicksandDepth", 0.35f);
		g_bogStrength = ini.GetFloat("Anchorage", "fQuicksandStrength", 3.0f);
		g_particleSwimDepth = ini.GetFloat("Anchorage", "fParticleSwimDepth", 1.1f);
		g_particleSwimDensity = ini.GetFloat("Anchorage", "fParticleSwimDensity", 0.85f);
		g_particleFullCell = static_cast<std::uint32_t>(std::max<std::int64_t>(50, ini.GetInt("Anchorage", "iParticleFullCell", 4500)));
		g_gpuWhileSwimming = ini.GetBool("Anchorage", "bGpuOceansWhileSwimming", false);
		g_shoreParticles = static_cast<std::uint32_t>(std::clamp<std::int64_t>(ini.GetInt("Anchorage", "iShoreParticles", 6), 0, 24));
		g_swimWade = ini.GetFloat("Anchorage", "fSwimWade", 48.0f);
		g_lakeDepth = ini.GetFloat("Anchorage", "fLakeDepth", 220.0f);
		g_oceanDepth = ini.GetFloat("Anchorage", "fOceanDepth", 720.0f);
		g_driveShader = ini.GetBool("Anchorage", "bDriveWaterShader", true);
	}

	void Install()
	{
		if (g_installed) {
			return;
		}
		g_installed = true;
		DumpLoadCellVtable();

		if (auto* source = RE::TESCellFullyLoadedEvent::GetEventSource()) {
			source->RegisterSink(&g_loadedSink);
			REX::INFO("[LandSegments] TESCellFullyLoadedEvent sink registered (ID 64112).");
		} else {
			REX::WARN("[LandSegments] TESCellFullyLoadedEvent source missing.");
		}

		// CellAttachDetachEvent::GetEventSource (ID 84784) access-violates during
		// New Game data load on 1.16.244, immediately after the line above.
		// Fully-loaded still queues cells. Revisit the ID before turning this on.
		REX::INFO("[LandSegments] CellAttachDetachEvent sink skipped (ID 84784 crashes on data load).");
		REX::INFO(
			"[LandSegments] simulated swim {} (ProcessInWater slot 0x10E, ID 63514 / Actor 101245). "
			"TESWaterForm chop from WaveField. WaterHeightOverridePlaceable RTTI 841254 / column 482561 is GPU-only.",
			g_swim ? "on" : "off");
	}

	void Update(float a_seconds)
	{
		if (!g_enabled) {
			return;
		}
		SwimTick(a_seconds);
		DriveShader();
		if (g_pendingJob.Busy()) {
			return;
		}

		Pending pending;
		{
			const std::scoped_lock lock{ g_pendingMutex };
			if (g_pending.empty()) {
				return;
			}
			pending = g_pending.front();
			g_pending.erase(g_pending.begin());
		}

		auto snap = MakeSnapshot(pending);
		const auto serial = snap.serial;
		std::function<TickResult()> work = [snap = std::move(snap)]() {
			return Simulate(snap);
		};
		std::function<void(TickResult&&)> apply = [serial](TickResult&& a_result) {
			if (a_result.serial != g_serial.load(std::memory_order_acquire) || a_result.serial != serial) {
				return;
			}
			ApplyResult(std::move(a_result));
		};
		SFCF::Jobs::Submit(std::move(work), std::move(apply), &g_pendingJob);
	}

	void Clear()
	{
		g_serial.fetch_add(1, std::memory_order_acq_rel);
		g_pendingJob.Reset();
		{
			const std::scoped_lock lock{ g_pendingMutex };
			g_pending.clear();
		}
		g_chunks.clear();
		RestoreShader();
		g_volume = {};
		g_culledForSwim = false;
		WaveField::Clear();
		ExitSwim(Essence::PlayerActor(), 0.016f);
	}
}
