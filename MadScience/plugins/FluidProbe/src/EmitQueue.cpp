#include "EmitQueue.h"

#include <string_view>
#include "MaterialCatalog.h"
#include "Util/Ini.h"

#include "RE/A/Actor.h"
#include "RE/B/BSFixedString.h"
#include "RE/N/NiAVObject.h"
#include "RE/N/NiMatrix3.h"
#include "RE/N/NiNode.h"
#include "RE/N/NiPoint.h"
#include "RE/P/PlayerCamera.h"
#include "RE/T/TESObjectREFR.h"
#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <atomic>
#include <mutex>
#include <vector>

namespace FLP::Emit
{
	namespace
	{
		constexpr auto kIniName = "FluidProbe.ini"sv;

		std::mutex           g_mutex;
		std::vector<Burst>   g_bursts;
		std::uint32_t        g_queued{ 0 };
		std::uint32_t        g_budget{ 65536 };
		std::uint32_t        g_maxBurst{ 2048 };
		bool                 g_firstPersonAim{ true };
		float                g_lookDistance{ 200.0f };
		bool                 g_loaded{ false };
		std::atomic<std::uint32_t> g_liveRoom{ 0xFFFFFFFFu };

		void EnsureBudget()
		{
			if (g_loaded) {
				return;
			}
			const auto ini = SFCF::Ini::FromPluginModule(kIniName);
			g_budget = static_cast<std::uint32_t>(ini.GetUInt("Emit", "MaxParticles", 65536));
			g_maxBurst = static_cast<std::uint32_t>(ini.GetUInt("Emit", "MaxBurst", 2048));
			g_firstPersonAim = ini.GetBool("Emit", "FirstPersonAim", true);
			g_lookDistance = std::max(32.0f, ini.GetFloat("Emit", "LookDistance", 200.0f));
			g_loaded = true;
		}

		// Unifying Force's GetLookPoint builds camera forward then overwrites
		// XY with actor yaw, so first-person pitch never aims. Concentration
		// streams use the camera look instead — same +Y forward and X un-mirror
		// UF already found, without replacing MoveToCross / SetSlowTime.
		[[nodiscard]] bool CameraLook(RE::TESObjectREFR* a_who, RE::NiPoint3& a_origin, RE::NiPoint3& a_dir)
		{
			EnsureBudget();
			if (!g_firstPersonAim || !a_who || !a_who->IsPlayerRef()) {
				return false;
			}
			auto* cam = RE::PlayerCamera::GetSingleton();
			if (!cam || !cam->cameraRoot) {
				return false;
			}
			if (!cam->IsInFirstPerson() && !cam->QCameraEquals(RE::CameraState::kIronSights)) {
				return false;
			}
			auto* root = cam->cameraRoot.get();
			if (!root) {
				return false;
			}
			const auto& t = root->world;
			RE::NiPoint3 localFwd{ 0.0f, 1.0f, 0.0f };
			auto world = t.translate + (t.rotate * localFwd) * t.scale;
			auto v = world - t.translate;
			const auto invR = t.rotate.Transpose();
			if (t.scale != 0.0f) {
				v = (invR * v) * (1.0f / t.scale);
			} else {
				v = invR * v;
			}
			v.x = -v.x;
			world = t.translate + (t.rotate * v) * t.scale;
			a_dir = world - t.translate;
			if (a_dir.Unitize() <= 0.0f) {
				return false;
			}
			a_origin = t.translate + (a_dir * 0.42f);
			return true;
		}

		[[nodiscard]] bool LivingActor(RE::TESObjectREFR* a_ref)
		{
			auto* actor = a_ref ? a_ref->As<RE::Actor>() : nullptr;
			return actor && !actor->IsDead();
		}

		[[nodiscard]] std::uint32_t ClampMaterial(std::uint32_t a_material) noexcept
		{
			return Catalog::Clamp(a_material);
		}
	}

	std::uint32_t SplashAt(
		float         a_x,
		float         a_y,
		float         a_z,
		std::uint32_t a_material,
		std::uint32_t a_count,
		float         a_speed,
		float         a_lifetime)
	{
		return EmitAt(a_x, a_y, a_z, 0.0f, 0.0f, 1.0f, a_material, a_count, a_speed, a_lifetime);
	}

	std::uint32_t EmitAt(
		float         a_x,
		float         a_y,
		float         a_z,
		float         a_dx,
		float         a_dy,
		float         a_dz,
		std::uint32_t a_material,
		std::uint32_t a_count,
		float         a_speed,
		float         a_lifetime)
	{
		EnsureBudget();
		if (a_count == 0) {
			return 0;
		}

		const std::scoped_lock lock{ g_mutex };
		const auto remaining = g_budget > g_queued ? g_budget - g_queued : 0u;
		auto accepted = (std::min)(a_count, remaining);
		accepted = (std::min)(accepted, g_maxBurst);
		if (accepted == 0) {
			return 0;
		}

		float len = std::sqrt(a_dx * a_dx + a_dy * a_dy + a_dz * a_dz);
		if (len < 1.0e-5f) {
			a_dx = 0.0f;
			a_dy = 0.0f;
			a_dz = 1.0f;
			len = 1.0f;
		}
		const auto inv = (a_speed > 0.0f ? a_speed : 1.0f) / len;

		Burst burst;
		burst.x = a_x;
		burst.y = a_y;
		burst.z = a_z;
		burst.vx = a_dx * inv;
		burst.vy = a_dy * inv;
		burst.vz = a_dz * inv;
		burst.material = ClampMaterial(a_material);
		burst.count = accepted;
		burst.lifetime = a_lifetime;
		burst.magic = InMagicScope();
		burst.fuel = CurrentFuel();
		g_bursts.push_back(burst);
		g_queued += accepted;

		if (accepted >= 48) {
			REX::INFO(
				"[Fluid] queued splash mat={} n={} at ({:.2f},{:.2f},{:.2f}) speed={:.2f} ({} in flight, {} budget left)",
				burst.material,
				accepted,
				a_x, a_y, a_z,
				a_speed,
				g_queued,
				g_budget - g_queued);
		}
		return accepted;
	}

	std::uint32_t SplashFrom(
		RE::TESObjectREFR* a_origin,
		std::uint32_t      a_material,
		std::uint32_t      a_count,
		float              a_speed,
		float              a_lifetime)
	{
		if (!a_origin) {
			return 0;
		}
		const auto p = a_origin->GetPosition();
		return SplashAt(p.x, p.y, p.z, a_material, a_count, a_speed, a_lifetime);
	}

	namespace
	{
		[[nodiscard]] RE::NiAVObject* FindNamed(RE::NiAVObject* a_root, const char* a_name)
		{
			if (!a_root || !a_name) {
				return nullptr;
			}
			const RE::BSFixedString name{ a_name };
			if (auto* node = a_root->GetAsNiNode()) {
				if (auto* found = node->FindObjectRecursive(name)) {
					return found;
				}
			}
			return a_root->GetObjectByName(name);
		}

		[[nodiscard]] RE::NiAVObject* Root3D(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return nullptr;
			}
			const auto lock = a_ref->loadedData.LockRead();
			const auto* data = *lock;
			return data ? data->data3D.get() : nullptr;
		}
	}

	std::uint32_t StreamFromActor(
		RE::TESObjectREFR* a_who,
		std::uint32_t      a_material,
		std::uint32_t      a_count,
		float              a_speed,
		bool               a_fromBehind,
		float              a_lifetime)
	{
		if (!a_who || a_count == 0) {
			return 0;
		}

		RE::NiPoint3 lookOrigin;
		RE::NiPoint3 lookDir;
		if (!a_fromBehind && CameraLook(a_who, lookOrigin, lookDir)) {
			const float speed = a_speed > 0.0f ? a_speed : Catalog::Speed(a_material);
			return EmitAt(
				lookOrigin.x, lookOrigin.y, lookOrigin.z, lookDir.x, lookDir.y, lookDir.z,
				a_material, a_count, speed, a_lifetime);
		}

		RE::NiPoint3 pos = a_who->GetPosition();
		const float yaw = a_who->GetAngleZ();
		RE::NiPoint3 facing{ std::sin(yaw), std::cos(yaw), 0.0f };

		bool  usedCentre = false;   // only the body centre was found: shift further back
		auto* root = Root3D(a_who);
		if (root) {
			static constexpr const char* kFront[]{ "C_GenitalsRoot", "C_Hips", "C_Spine", "COM", "Root" };
			// Rear: human hips, then creature pelvis / tail-root bones (2026-12-07, user: creature releases
			// "should come from creatures' bottoms", not out of the middle of the body via COM).
			static constexpr const char* kRear[]{ "C_Hips", "Pelvis", "C_Pelvis", "Tail_01", "Tail01", "Tail1", "C_Tail1",
				"C_Tail_01", "TailRoot", "C_Spine", "COM", "Root" };
			const auto* names = a_fromBehind ? kRear : kFront;
			const auto count = a_fromBehind ? static_cast<std::uint32_t>(std::size(kRear)) : 5u;
			for (std::uint32_t i = 0; i < count; ++i) {
				if (auto* node = FindNamed(root, names[i])) {
					pos = node->world.translate;
					usedCentre = a_fromBehind && (std::string_view{ names[i] } == "COM" || std::string_view{ names[i] } == "Root");
					break;
				}
			}
		}

		RE::NiPoint3 dir;
		if (a_fromBehind || Catalog::IsSolid(a_material)) {
			const float back = usedCentre ? 0.3f : 0.12f;
			pos.x -= facing.x * back;
			pos.y -= facing.y * back;
			dir = RE::NiPoint3{ -facing.x * 0.35f, -facing.y * 0.35f, -0.85f };
		} else {
			dir = RE::NiPoint3{ facing.x * 0.35f, facing.y * 0.35f, -0.80f };
		}

		const float speed = a_speed > 0.0f ? a_speed : Catalog::Speed(a_material);
		return EmitAt(pos.x, pos.y, pos.z, dir.x, dir.y, dir.z, a_material, a_count, speed, a_lifetime);
	}

	std::uint32_t StreamToward(
		RE::TESObjectREFR* a_from,
		RE::TESObjectREFR* a_toward,
		std::uint32_t      a_material,
		std::uint32_t      a_count,
		float              a_speed,
		float              a_lifetime)
	{
		if (!a_from || a_count == 0) {
			return 0;
		}

		RE::NiPoint3 pos = a_from->GetPosition();
		const float yaw = a_from->GetAngleZ();
		RE::NiPoint3 facing{ std::sin(yaw), std::cos(yaw), 0.0f };

		RE::NiPoint3 lookOrigin;
		RE::NiPoint3 lookDir;
		const bool camera = CameraLook(a_from, lookOrigin, lookDir);

		if (auto* root = Root3D(a_from)) {
			static constexpr const char* kAim[]{ "C_Head", "C_Head1", "C_Spine2", "C_Spine", "COM", "Root" };
			for (const auto* name : kAim) {
				if (auto* node = FindNamed(root, name)) {
					pos = node->world.translate;
					break;
				}
			}
		}
		if (camera) {
			pos = lookOrigin;
		}

		RE::NiPoint3 dir{ facing.x, facing.y, -0.18f };
		if (camera) {
			dir = lookDir;
		}
		// UF Force Storm casts at a dummy marker 200u ahead on yaw only.
		// First-person concentration keeps camera look unless the target is a living actor.
		if (a_toward && a_toward != a_from && LivingActor(a_toward)) {
			const auto dest = a_toward->GetPosition();
			dir.x = dest.x - pos.x;
			dir.y = dest.y - pos.y;
			dir.z = dest.z - pos.z;
			const float len2 = dir.x * dir.x + dir.y * dir.y + dir.z * dir.z;
			if (len2 > 1.0f) {
				const float inv = 1.0f / std::sqrt(len2);
				dir.x *= inv;
				dir.y *= inv;
				dir.z *= inv;
			}
		} else if (!camera && a_toward && a_toward != a_from) {
			const auto dest = a_toward->GetPosition();
			dir.x = dest.x - pos.x;
			dir.y = dest.y - pos.y;
			dir.z = dest.z - pos.z;
			const float len2 = dir.x * dir.x + dir.y * dir.y + dir.z * dir.z;
			if (len2 > 1.0f) {
				const float inv = 1.0f / std::sqrt(len2);
				dir.x *= inv;
				dir.y *= inv;
				dir.z *= inv;
			}
		}

		const float speed = a_speed > 0.0f ? a_speed : Catalog::Speed(a_material);
		return EmitAt(pos.x, pos.y, pos.z, dir.x, dir.y, dir.z, a_material, a_count, speed, a_lifetime);
	}

	bool AimLook(RE::TESObjectREFR* a_who, RE::NiPoint3& a_origin, RE::NiPoint3& a_dir)
	{
		return CameraLook(a_who, a_origin, a_dir);
	}

	float LookDistance()
	{
		EnsureBudget();
		return g_lookDistance;
	}

	void Drain(std::vector<Burst>& a_out)
	{
		const std::scoped_lock lock{ g_mutex };
		a_out.clear();
		a_out.swap(g_bursts);
		g_queued = 0;
	}

	void Clear()
	{
		const std::scoped_lock lock{ g_mutex };
		g_bursts.clear();
		g_queued = 0;
	}

	std::uint32_t QueuedParticles()
	{
		const std::scoped_lock lock{ g_mutex };
		return g_queued;
	}

	std::uint32_t QueuedBursts()
	{
		const std::scoped_lock lock{ g_mutex };
		return static_cast<std::uint32_t>(g_bursts.size());
	}

	std::uint32_t BudgetRemaining()
	{
		EnsureBudget();
		const std::scoped_lock lock{ g_mutex };
		const auto queued = g_budget > g_queued ? g_budget - g_queued : 0u;
		return std::min(queued, g_liveRoom.load(std::memory_order_relaxed));
	}

	namespace
	{
		thread_local int t_magicDepth = 0;
	}

	MagicScope::MagicScope() noexcept { ++t_magicDepth; }
	MagicScope::~MagicScope() { --t_magicDepth; }
	bool InMagicScope() noexcept { return t_magicDepth > 0; }

	namespace
	{
		thread_local std::uint32_t t_fuel = 0;
	}

	FuelScope::FuelScope(std::uint32_t a_fuel) noexcept : prev_(t_fuel) { t_fuel = a_fuel & 2047u; }
	FuelScope::~FuelScope() { t_fuel = prev_; }
	std::uint32_t CurrentFuel() noexcept { return t_fuel; }

	void SetLiveRoom(std::uint32_t a_room) noexcept
	{
		g_liveRoom.store(a_room, std::memory_order_relaxed);
	}
}
