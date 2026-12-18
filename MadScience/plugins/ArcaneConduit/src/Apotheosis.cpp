#include "Apotheosis.h"

#include "Audio.h"
#include "Config.h"
#include "FrameBudget.h"
#include "Havok.h"
#include "Input.h"
#include "Targeting.h"
#include "VisualFx.h"

#include "RE/A/Actor.h"
#include "RE/B/BSContainer.h"
#include "RE/F/FormTypes.h"
#include "RE/N/NiPoint.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/P/Projectile.h"
#include "RE/T/TESBoundObject.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectCELL.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ARC::Apotheosis
{
	namespace
	{
		HasFn    g_hasFn{ nullptr };
		SpendFn  g_spend{ nullptr };
		AetherFn g_aether{ nullptr };

		bool          g_has{ false };
		bool          g_phased{ false };
		bool          g_watched{ false };
		RE::TESFormID g_shipId{ 0 };
		float         g_defenseMul{ 1.0f };
		float         g_left{ 0.0f };
		float         g_free{ 0.0f };
		float         g_cooldown{ 0.0f };
		float         g_shimmer{ 0.0f };
		RE::NiPoint3  g_lastPos{};
		RE::NiPoint3  g_lastVel{};
		bool          g_havePos{ false };
		std::uint32_t g_loop{ 0 };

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

		[[nodiscard]] RE::TESObjectREFR* ShipOf(RE::TESObjectREFR* a_ref)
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

		[[nodiscard]] bool SameShip(RE::TESObjectREFR* a_ref, RE::TESFormID a_id)
		{
			if (!a_ref || a_id == 0) {
				return false;
			}
			if (a_ref->GetFormID() == a_id) {
				return true;
			}
			if (auto* ship = ShipOf(a_ref)) {
				return ship->GetFormID() == a_id;
			}
			return false;
		}

		[[nodiscard]] RE::TESObjectREFR* PlayerShip()
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player) {
				return nullptr;
			}
			if (auto* ship = player->GetSpaceship()) {
				return ship;
			}
			return nullptr;
		}

		void WatchKeys()
		{
			if (g_watched) {
				return;
			}
			g_watched = true;
			const auto& cfg = Config::Get();
			if (cfg.ApotheosisKey() != Input::kInvalid && cfg.ApotheosisKey() != 0) {
				Input::Watch(cfg.ApotheosisKey());
			}
			if (cfg.ApotheosisGamepad() != 0) {
				Input::Watch(cfg.ApotheosisGamepad());
			}
		}

		[[nodiscard]] bool Tapped()
		{
			if (!Input::Live()) {
				return false;
			}
			const auto& cfg = Config::Get();
			if (cfg.ApotheosisKey() != 0 && Input::ConsumeTap(cfg.ApotheosisKey(), 0.35f)) {
				return true;
			}
			if (cfg.ApotheosisGamepad() != 0 && Input::ConsumeTap(cfg.ApotheosisGamepad(), 0.35f)) {
				return true;
			}
			return false;
		}

		[[nodiscard]] bool MissionSolid(RE::TESObjectREFR* a_ship)
		{
			if (!a_ship) {
				return true;
			}
			// IsSpaceshipDocked / Landed / GetSpaceshipParentDock are REL::ID{0}
			// in this CommonLibSF — do not call. Interior cells and not-in-space
			// cover landing and station interiors.
			if (!a_ship->IsInSpace(true)) {
				return true;
			}
			if (auto* cell = a_ship->parentCell) {
				if (cell->IsInterior()) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] bool HazardPass(RE::TESObjectREFR* a_ref, float a_stationMin)
		{
			if (!a_ref || a_ref->IsDisabled() || a_ref->IsDeleted()) {
				return false;
			}
			if (a_ref->As<RE::Actor>() || a_ref->As<RE::Projectile>()) {
				return false;
			}
			const auto base = a_ref->GetBaseObject();
			if (!base) {
				return false;
			}
			const auto type = base->GetFormType();
			if (type == RE::FormType::kDOOR || type == RE::FormType::kFURN) {
				return false;
			}
			if (type != RE::FormType::kSTAT && type != RE::FormType::kMSTT &&
				type != RE::FormType::kHAZD && type != RE::FormType::kSCOL) {
				return false;
			}
			return BoundRadius(a_ref) < a_stationMin;
		}

		void StopLoop()
		{
			Audio::Release(g_loop);
			g_loop = 0;
		}

		void End(RE::TESObjectREFR* a_ship, bool a_forced)
		{
			if (!g_phased) {
				g_left = 0.0f;
				g_free = 0.0f;
				return;
			}
			g_phased = false;
			g_left = 0.0f;
			g_free = 0.0f;
			g_havePos = false;
			StopLoop();
			g_cooldown = Config::Get().ApotheosisCooldown();
			if (a_ship) {
				const auto pos = a_ship->GetPosition();
				Audio::Play(a_forced ? "rift_collapse" : "portal_snap", pos, false);
				if (!FrameBudget::SkipCosmetic()) {
					VisualFx::OverlayBurst(pos, 7u, a_forced ? 0.70f : 0.45f);
				}
			}
			if (Config::Get().Verbose()) {
				REX::DEBUG("[Apotheosis] phase end forced={}", a_forced);
			}
		}

		bool Begin(RE::TESObjectREFR* a_ship)
		{
			const auto& cfg = Config::Get();
			if (!a_ship || !cfg.ApotheosisEnabled() || !g_has) {
				return false;
			}
			if (g_cooldown > 0.0f || MissionSolid(a_ship)) {
				return false;
			}
			const float cost = cfg.ApotheosisActivation();
			if (g_aether && g_aether(a_ship) < cost) {
				return false;
			}
			if (g_spend && cost > 0.0f) {
				if (g_spend(a_ship, cost) < cost * 0.90f) {
					return false;
				}
			}
			g_phased = true;
			g_left = cfg.ApotheosisDuration();
			g_free = cfg.ApotheosisFree();
			g_havePos = false;
			g_lastPos = a_ship->GetPosition();
			g_lastVel = {};
			g_shimmer = 0.0f;
			StopLoop();
			g_loop = Audio::Play("portal_loop", a_ship->GetPosition(), true);
			Audio::Play("portal_open", a_ship->GetPosition(), false);
			if (!FrameBudget::SkipCosmetic()) {
				VisualFx::OverlayBurst(a_ship->GetPosition(), 7u, 0.55f);
			}
			if (cfg.Verbose()) {
				REX::DEBUG("[Apotheosis] phase begin {:.1f}s", g_left);
			}
			return true;
		}

		void OnOverlap(RE::TESObjectREFR* a_ship, RE::TESObjectREFR* a_other)
		{
			if (!a_ship || !a_other || FrameBudget::SkipCosmetic()) {
				return;
			}
			VisualFx::OverlayBurst(a_other->GetPosition(), 7u, 0.22f);
		}

		void PassThrough(RE::TESObjectREFR* a_ship, float a_seconds)
		{
			if (!a_ship || a_seconds <= 0.0f) {
				return;
			}
			const auto& cfg = Config::Get();
			const auto  pos = a_ship->GetPosition();
			if (!Finite(pos)) {
				return;
			}

			RE::NiPoint3 vel = g_lastVel;
			if (g_havePos) {
				auto travel = pos - g_lastPos;
				const float speed = travel.Length() / a_seconds;
				if (speed > 1.0f && travel.Unitize() > 0.0f) {
					g_lastVel = travel * speed;
					vel = g_lastVel;
				}
			}
			g_lastPos = pos;
			g_havePos = true;

			const float pad = cfg.ApotheosisOverlap();
			const float hazardMax = cfg.ApotheosisHazardMax();
			const float selfR = BoundRadius(a_ship);
			bool        overlapping = false;

			const auto nearby = Targeting::ActorsNearPoint(a_ship, pos, pad + selfR, nullptr);
			for (auto* actor : nearby) {
				if (!actor || SameShip(actor, g_shipId)) {
					continue;
				}
				const float need = selfR + BoundRadius(actor);
				if (pos.GetDistance(actor->GetPosition()) <= need) {
					overlapping = true;
					OnOverlap(a_ship, actor);
				}
			}

			if (auto* cell = a_ship->parentCell) {
				cell->ForEachReferenceInRange(
					RE::NiPoint3A(pos.x, pos.y, pos.z),
					pad + selfR,
					[&](const RE::NiPointer<RE::TESObjectREFR>& a_ref) {
						if (!a_ref || SameShip(a_ref.get(), g_shipId)) {
							return RE::BSContainer::ForEachResult::kContinue;
						}
						if (!HazardPass(a_ref.get(), hazardMax)) {
							return RE::BSContainer::ForEachResult::kContinue;
						}
						const float need = selfR + BoundRadius(a_ref.get());
						if (pos.GetDistance(a_ref->GetPosition()) <= need) {
							overlapping = true;
							OnOverlap(a_ship, a_ref.get());
						}
						return RE::BSContainer::ForEachResult::kContinue;
					});
			}

			if (overlapping && vel.Length() > 8.0f) {
				(void)Havok::Drive(a_ship, vel);
			}
		}
	}

	void SetHas(HasFn a_fn)
	{
		g_hasFn = a_fn;
	}

	void SetSpend(SpendFn a_fn)
	{
		g_spend = a_fn;
	}

	void SetAether(AetherFn a_fn)
	{
		g_aether = a_fn;
	}

	bool Equipped() noexcept
	{
		return g_has;
	}

	float Penalty() noexcept
	{
		return (std::clamp)(Config::Get().ApotheosisDefense(), 0.0f, 0.50f);
	}

	bool Phased() noexcept
	{
		return g_phased;
	}

	bool Phased(RE::TESObjectREFR* a_ref)
	{
		return g_phased && SameShip(a_ref, g_shipId);
	}

	bool Ignores(RE::TESObjectREFR* a_ref)
	{
		return Phased(a_ref);
	}

	bool Ignores(RE::Actor* a_actor)
	{
		return Phased(a_actor);
	}

	float DefenseMul(RE::TESObjectREFR* a_ref)
	{
		if (!g_has || g_shipId == 0) {
			return 1.0f;
		}
		return SameShip(a_ref, g_shipId) ? g_defenseMul : 1.0f;
	}

	void Update(float a_seconds)
	{
		if (a_seconds <= 0.0f) {
			return;
		}
		const auto& cfg = Config::Get();
		if (g_cooldown > 0.0f) {
			g_cooldown = (std::max)(0.0f, g_cooldown - a_seconds);
		}

		auto* ship = PlayerShip();
		g_has = cfg.ApotheosisEnabled() && ship && g_hasFn && g_hasFn(ship);
		g_shipId = (g_has && ship) ? ship->GetFormID() : 0;
		const float penalty = (std::clamp)(cfg.ApotheosisDefense(), 0.0f, 0.50f);
		g_defenseMul = g_has ? (1.0f - penalty) : 1.0f;

		if (!g_has || !ship) {
			if (g_phased) {
				End(ship, true);
			}
			return;
		}

		WatchKeys();

		if (g_phased && MissionSolid(ship)) {
			End(ship, true);
		}

		if (Tapped()) {
			if (g_phased) {
				End(ship, false);
			} else {
				(void)Begin(ship);
			}
		}

		if (!g_phased) {
			return;
		}

		g_left = (std::max)(0.0f, g_left - a_seconds);
		if (g_free > 0.0f) {
			g_free = (std::max)(0.0f, g_free - a_seconds);
		} else {
			const float rate = cfg.ApotheosisSustain() * a_seconds;
			if (rate > 0.0f) {
				const float have = g_aether ? g_aether(ship) : 0.0f;
				if (have < rate * 0.50f) {
					End(ship, true);
					return;
				}
				if (g_spend) {
					(void)g_spend(ship, rate);
				}
			}
		}
		if (g_left <= 0.0f) {
			End(ship, false);
			return;
		}

		PassThrough(ship, a_seconds);
		if (g_loop) {
			Audio::Move(g_loop, ship->GetPosition());
		}
		g_shimmer += a_seconds;
		if (g_shimmer >= cfg.ApotheosisShimmer()) {
			g_shimmer = 0.0f;
			if (!FrameBudget::SkipCosmetic()) {
				VisualFx::OverlayBurst(ship->GetPosition(), 7u, 0.28f);
			}
		}
	}

	void Clear()
	{
		StopLoop();
		g_has = false;
		g_phased = false;
		g_shipId = 0;
		g_defenseMul = 1.0f;
		g_left = 0.0f;
		g_free = 0.0f;
		g_cooldown = 0.0f;
		g_shimmer = 0.0f;
		g_havePos = false;
		g_lastVel = {};
	}
}
