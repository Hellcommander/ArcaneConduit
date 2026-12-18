#include "VoidSlice.h"

#include "Audio.h"
#include "Config.h"
#include "FrameBudget.h"
#include "Havok.h"
#include "Input.h"
#include "PlanetContext.h"
#include "Targeting.h"
#include "VisualFx.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValues.h"
#include "RE/N/NiPoint.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESBoundObject.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectCELL.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include "SFSE/InputMap.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ARC::VoidSlice
{
	namespace
	{
		HasFn   g_hasFn{ nullptr };
		MutFn   g_mut{ nullptr };
		LeechFn g_leech{ nullptr };

		bool          g_has{ false };
		bool          g_watched{ false };
		bool          g_stealOn{ false };
		RE::TESFormID g_shipId{ 0 };

		struct Pool
		{
			int   charges{ 0 };
			float timer{ 0.0f };
			bool  seeded{ false };
		};

		std::unordered_map<RE::TESFormID, Pool> g_pools;

		constexpr std::uint32_t kKeyA = 0x1E;
		constexpr std::uint32_t kKeyS = 0x1F;
		constexpr std::uint32_t kKeyD = 0x20;
		constexpr std::uint32_t kKeySpace = 0x39;

		[[nodiscard]] bool Finite(const RE::NiPoint3& a_p)
		{
			return std::isfinite(a_p.x) && std::isfinite(a_p.y) && std::isfinite(a_p.z);
		}

		[[nodiscard]] float BoundRadius(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return 80.0f;
			}
			const auto base = a_ref->GetBaseObject();
			if (!base) {
				return 80.0f;
			}
			const auto  d = base->boundMax - base->boundMin;
			const float r = 0.5f * std::sqrt((d.x * d.x) + (d.y * d.y) + (d.z * d.z));
			return (std::clamp)(r, 40.0f, 2000.0f);
		}

		[[nodiscard]] RE::TESObjectREFR* PlayerShip()
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			return player ? player->GetSpaceship() : nullptr;
		}

		[[nodiscard]] RE::NiPoint3 ForwardOf(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return { 0.0f, 1.0f, 0.0f };
			}
			const float yaw = a_ref->GetAngleZ();
			const float pitch = a_ref->GetAngleX();
			const float flat = std::cos(pitch);
			RE::NiPoint3 dir{ std::sin(yaw) * flat, std::cos(yaw) * flat, -std::sin(pitch) };
			if (dir.Unitize() <= 0.0f) {
				return { 0.0f, 1.0f, 0.0f };
			}
			return dir;
		}

		[[nodiscard]] RE::NiPoint3 RightOf(const RE::NiPoint3& a_forward)
		{
			RE::NiPoint3 up{ 0.0f, 0.0f, 1.0f };
			auto        right = a_forward.Cross(up);
			if (right.Unitize() <= 0.0f) {
				right = { 1.0f, 0.0f, 0.0f };
			}
			return right;
		}

		[[nodiscard]] float DistPointSegment(
			const RE::NiPoint3& a_p,
			const RE::NiPoint3& a_a,
			const RE::NiPoint3& a_b)
		{
			auto ab = a_b - a_a;
			const float lenSq = ab.x * ab.x + ab.y * ab.y + ab.z * ab.z;
			if (lenSq <= 1.0f) {
				return a_p.GetDistance(a_a);
			}
			const float t = (std::clamp)((a_p - a_a).Dot(ab) / lenSq, 0.0f, 1.0f);
			const auto  closest = a_a + (ab * t);
			return a_p.GetDistance(closest);
		}

		[[nodiscard]] RE::TESObjectREFR* HullOf(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return nullptr;
			}
			if (auto* actor = a_ref->As<RE::Actor>()) {
				if (auto* ship = actor->GetSpaceship()) {
					return ship;
				}
			}
			if (auto* ship = a_ref->GetSpaceship()) {
				return ship;
			}
			return a_ref;
		}

		[[nodiscard]] float CurrentHull(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return 0.0f;
			}
			const auto* av = RE::ActorValue::GetSingleton();
			if (!av || !av->health) {
				return 0.0f;
			}
			return (std::max)(0.0f, a_ref->GetActorValue(*av->health));
		}

		void Wound(RE::TESObjectREFR* a_ref, float a_damage)
		{
			if (!a_ref || a_damage <= 0.0f) {
				return;
			}
			const auto* av = RE::ActorValue::GetSingleton();
			if (!av || !av->health) {
				return;
			}
			a_ref->ModActorValue(
				RE::ACTOR_VALUE_MODIFIER::kDamage,
				*av->health,
				-PlanetContext::Damage(a_damage));
		}

		void WatchKeys()
		{
			if (g_watched) {
				return;
			}
			g_watched = true;
			Input::Watch(kKeyA);
			Input::Watch(kKeyS);
			Input::Watch(kKeyD);
			Input::Watch(kKeySpace);
			Input::Watch(SFSE::InputMap::kGamepadButtonOffset_DPAD_LEFT);
			Input::Watch(SFSE::InputMap::kGamepadButtonOffset_DPAD_RIGHT);
			Input::Watch(SFSE::InputMap::kGamepadButtonOffset_DPAD_DOWN);
			Input::Watch(SFSE::InputMap::kGamepadButtonOffset_DPAD_UP);
		}

		void SetSteal(bool a_on)
		{
			if (g_stealOn == a_on) {
				return;
			}
			g_stealOn = a_on;
			Input::Steal(kKeyA, a_on);
			Input::Steal(kKeyS, a_on);
			Input::Steal(kKeyD, a_on);
			Input::Steal(kKeySpace, a_on);
			Input::Steal(SFSE::InputMap::kGamepadButtonOffset_DPAD_LEFT, a_on);
			Input::Steal(SFSE::InputMap::kGamepadButtonOffset_DPAD_RIGHT, a_on);
			Input::Steal(SFSE::InputMap::kGamepadButtonOffset_DPAD_DOWN, a_on);
			Input::Steal(SFSE::InputMap::kGamepadButtonOffset_DPAD_UP, a_on);
		}

		enum class Dir : std::uint8_t
		{
			None = 0,
			Forward,
			Back,
			Left,
			Right
		};

		[[nodiscard]] Dir ConsumeDir()
		{
			if (!Input::Live()) {
				return Dir::None;
			}
			if (Input::ConsumeTap(kKeySpace, 0.35f) ||
				Input::ConsumeTap(SFSE::InputMap::kGamepadButtonOffset_DPAD_UP, 0.35f)) {
				return Dir::Forward;
			}
			if (Input::ConsumeTap(kKeyS, 0.35f) ||
				Input::ConsumeTap(SFSE::InputMap::kGamepadButtonOffset_DPAD_DOWN, 0.35f)) {
				return Dir::Back;
			}
			if (Input::ConsumeTap(kKeyA, 0.35f) ||
				Input::ConsumeTap(SFSE::InputMap::kGamepadButtonOffset_DPAD_LEFT, 0.35f)) {
				return Dir::Left;
			}
			if (Input::ConsumeTap(kKeyD, 0.35f) ||
				Input::ConsumeTap(SFSE::InputMap::kGamepadButtonOffset_DPAD_RIGHT, 0.35f)) {
				return Dir::Right;
			}
			return Dir::None;
		}

		[[nodiscard]] float RangeOf(Dir a_dir)
		{
			const auto& cfg = Config::Get();
			switch (a_dir) {
			case Dir::Forward:
				return cfg.VoidSliceForward();
			case Dir::Back:
				return cfg.VoidSliceBackward();
			case Dir::Left:
			case Dir::Right:
				return cfg.VoidSliceLateral();
			default:
				return 0.0f;
			}
		}

		[[nodiscard]] RE::NiPoint3 DirVec(RE::TESObjectREFR* a_ship, Dir a_dir)
		{
			const auto fwd = ForwardOf(a_ship);
			const auto right = RightOf(fwd);
			switch (a_dir) {
			case Dir::Forward:
				return fwd;
			case Dir::Back:
				return fwd * -1.0f;
			case Dir::Left:
				return right * -1.0f;
			case Dir::Right:
				return right;
			default:
				return fwd;
			}
		}

		Pool& PoolOf(RE::TESFormID a_id)
		{
			auto& pool = g_pools[a_id];
			if (!pool.seeded) {
				pool.charges = static_cast<int>(Config::Get().VoidSliceCharges());
				pool.timer = 0.0f;
				pool.seeded = true;
			}
			return pool;
		}

		void Regen(Pool& a_pool, float a_seconds)
		{
			const auto& cfg = Config::Get();
			const int    cap = static_cast<int>(cfg.VoidSliceCharges());
			if (a_pool.charges >= cap) {
				a_pool.timer = 0.0f;
				return;
			}
			a_pool.timer += a_seconds;
			const float cd = cfg.VoidSliceCooldown();
			while (a_pool.charges < cap && a_pool.timer >= cd) {
				++a_pool.charges;
				a_pool.timer -= cd;
			}
		}

		bool Teleport(RE::TESObjectREFR* a_ref, const RE::NiPoint3& a_dest)
		{
			if (!a_ref || !Finite(a_dest)) {
				return false;
			}
			const auto from = a_ref->GetPosition();
			VisualFx::OverlayBurst(from, 7u, 0.55f);
			Audio::Play("portal_snap", from, false);
			if (auto* actor = a_ref->As<RE::Actor>()) {
				actor->SetPosition(a_dest, true);
			} else {
				a_ref->data.location = a_dest;
				auto kick = a_dest - from;
				if (kick.Unitize() > 0.0f) {
					(void)Havok::Drive(a_ref, kick * Config::Get().VoidSliceDash());
				}
			}
			VisualFx::OverlayBurst(a_dest, 7u, 0.70f);
			Audio::Play("portal_open", a_dest, false);
			return true;
		}

		float HitTarget(RE::TESObjectREFR* a_ship, RE::Actor* a_actor, std::uint32_t a_mut)
		{
			auto* hull = HullOf(a_actor);
			if (!hull || hull == a_ship) {
				return 0.0f;
			}
			const auto& cfg = Config::Get();
			const float base = cfg.VoidSliceBase();
			Wound(hull, base);
			const float remain = CurrentHull(hull);
			const float pct = std::floor(remain * cfg.VoidSlicePercent());
			if (pct > 0.0f) {
				Wound(hull, pct);
			}
			const float dealt = base + (std::max)(0.0f, pct);
			if ((a_mut & kParasitic) != 0 && g_leech && dealt > 0.0f) {
				g_leech(a_ship, dealt * 0.15f);
			}
			if (!FrameBudget::SkipCosmetic()) {
				VisualFx::OverlayBurst(a_actor->GetPosition(), 7u, 0.40f);
			}
			Audio::Play("portal_snap", a_actor->GetPosition(), false);
			return dealt;
		}

		bool Slice(RE::TESObjectREFR* a_ship, Dir a_dir)
		{
			if (!a_ship || a_dir == Dir::None) {
				return false;
			}
			if (!a_ship->IsInSpace(true)) {
				return false;
			}
			if (auto* cell = a_ship->parentCell; cell && cell->IsInterior()) {
				return false;
			}
			const auto& cfg = Config::Get();
			const float reach = RangeOf(a_dir);
			if (reach <= 0.0f) {
				return false;
			}
			const auto from = a_ship->GetPosition();
			auto       dest = from + (DirVec(a_ship, a_dir) * reach);
			if (!Finite(dest)) {
				return false;
			}

			auto* player = RE::PlayerCharacter::GetSingleton();
			const float sweep = cfg.VoidSliceSweep();
			const float path = from.GetDistance(dest);
			const auto  mid = (from + dest) * 0.5f;
			const float query = path * 0.5f + sweep + 400.0f;
			const auto  nearby = Targeting::ActorsNearPoint(a_ship, mid, query, player);
			std::unordered_set<RE::TESFormID> hit;
			std::uint32_t                      n = 0;
			const std::uint32_t               cap = cfg.VoidSliceHitCap();
			const std::uint32_t               mut = g_mut ? g_mut(a_ship) : 0u;
			float                              leech = 0.0f;

			for (auto* actor : nearby) {
				if (!actor || n >= cap) {
					break;
				}
				if (player && !actor->IsHostileToActor(player)) {
					continue;
				}
				auto* hull = HullOf(actor);
				const auto id = hull ? hull->GetFormID() : actor->GetFormID();
				if (hit.contains(id) || (hull && hull->GetFormID() == g_shipId)) {
					continue;
				}
				const float need = sweep + BoundRadius(actor);
				if (DistPointSegment(actor->GetPosition(), from, dest) > need) {
					continue;
				}
				hit.insert(id);
				leech += HitTarget(a_ship, actor, mut);
				++n;
			}

			if (!Teleport(a_ship, dest)) {
				return false;
			}
			if (a_dir == Dir::Forward) {
				Audio::Play("rift_open", dest, false);
			}
			if (cfg.Verbose()) {
				REX::DEBUG("[VoidSlice] dir {} hits {} dest reach {:.0f}", static_cast<int>(a_dir), n, reach);
			}
			(void)leech;
			return true;
		}
	}

	void SetHas(HasFn a_fn)
	{
		g_hasFn = a_fn;
	}

	void SetMut(MutFn a_fn)
	{
		g_mut = a_fn;
	}

	void SetLeech(LeechFn a_fn)
	{
		g_leech = a_fn;
	}

	bool Equipped() noexcept
	{
		return g_has;
	}

	void Update(float a_seconds)
	{
		if (a_seconds <= 0.0f) {
			return;
		}
		const auto& cfg = Config::Get();
		auto*       ship = PlayerShip();
		g_has = cfg.VoidSliceEnabled() && ship && g_hasFn && g_hasFn(ship);
		g_shipId = (g_has && ship) ? ship->GetFormID() : 0;
		if (!g_has || !ship) {
			SetSteal(false);
			return;
		}

		WatchKeys();
		auto& pool = PoolOf(g_shipId);
		Regen(pool, a_seconds);
		const bool inSpace = ship->IsInSpace(true);
		SetSteal(inSpace && pool.charges > 0);
		if (pool.charges <= 0) {
			return;
		}
		const auto dir = ConsumeDir();
		if (dir == Dir::None) {
			return;
		}
		if (!Slice(ship, dir)) {
			return;
		}
		pool.charges = (std::max)(0, pool.charges - 1);
		if (pool.charges < static_cast<int>(cfg.VoidSliceCharges()) && pool.timer < 0.0f) {
			pool.timer = 0.0f;
		}
	}

	void Clear()
	{
		SetSteal(false);
		g_has = false;
		g_shipId = 0;
		g_pools.clear();
	}
}
