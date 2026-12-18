#include "PhantomStrike.h"
#include "Apotheosis.h"

#include "Audio.h"
#include "Config.h"
#include "Havok.h"
#include "MaterialFx.h"
#include "Targeting.h"
#include "VisualFx.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESBoundObject.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <random>
#include <unordered_map>

namespace ARC::PhantomStrike
{
	namespace
	{
		HasFn   g_has{ nullptr };
		MutFn   g_mut{ nullptr };
		FireFn  g_fire{ nullptr };
		LeechFn g_leech{ nullptr };

		struct Ram
		{
			RE::NiPoint3  lastPos{};
			float         lastSpeed{ 0.0f };
			float         cooldown{ 0.0f };
			std::uint32_t samples{ 0 };
		};

		struct Pending
		{
			RE::TESFormID ship{ 0 };
			RE::TESFormID target{ 0 };
			float         lockLeft{ 0.0f };
			float         mul{ 1.60f };
			bool          voidPhase{ false };
			bool          parasitic{ false };
			std::uint32_t shots{ 1 };
			float         crashDmg{ 0.0f };
			bool          live{ false };
		};

		std::unordered_map<RE::TESFormID, Ram> g_ram;
		Pending                                 g_pending{};
		std::mt19937                            g_rng{ std::random_device{}() };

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
			const auto d = base->boundMax - base->boundMin;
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
			return a_ref;
		}

		[[nodiscard]] RE::Actor* ActorOf(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return nullptr;
			}
			if (auto* actor = a_ref->As<RE::Actor>()) {
				return actor;
			}
			if (auto* ship = a_ref->GetSpaceship()) {
				if (auto* pilot = ship->GetSpaceshipPilot()) {
					return pilot;
				}
				return ship->As<RE::Actor>();
			}
			return nullptr;
		}

		[[nodiscard]] bool PlayerOwned(RE::TESObjectREFR* a_ship)
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			if (!player || !a_ship) {
				return false;
			}
			if (auto* ship = player->GetSpaceship()) {
				if (ship == a_ship) {
					return true;
				}
			}
			return a_ship == player;
		}

		[[nodiscard]] bool ValidFlank(
			const RE::NiPoint3& a_exit,
			RE::TESObjectREFR* a_caster,
			RE::TESObjectREFR* a_target,
			float                a_clearance)
		{
			if (!Finite(a_exit)) {
				return false;
			}
			if (a_caster && a_exit.GetDistance(a_caster->GetPosition()) < 80.0f) {
				return false;
			}
			if (a_target) {
				const float need = BoundRadius(a_target) * 0.45f + a_clearance * 0.35f;
				if (a_exit.GetDistance(a_target->GetPosition()) < need) {
					return false;
				}
			}
			return true;
		}

		[[nodiscard]] RE::NiPoint3 RotateYaw(const RE::NiPoint3& a_dir, float a_rad)
		{
			const float c = std::cos(a_rad);
			const float s = std::sin(a_rad);
			RE::NiPoint3 out{ a_dir.x * c - a_dir.y * s, a_dir.x * s + a_dir.y * c, a_dir.z };
			if (out.Unitize() <= 0.0f) {
				return a_dir;
			}
			return out;
		}

		[[nodiscard]] std::optional<RE::NiPoint3> PickDest(
			RE::TESObjectREFR* a_caster,
			RE::TESObjectREFR* a_target,
			bool               a_chaotic)
		{
			if (!a_caster || !a_target) {
				return std::nullopt;
			}
			const auto& cfg = Config::Get();
			const auto  tpos = a_target->GetPosition();
			auto        dir = a_caster->GetPosition() - tpos;
			if (dir.Unitize() <= 0.0f) {
				dir = { 0.0f, 1.0f, 0.0f };
			}
			const float reach = BoundRadius(a_target) + cfg.PhantomStrikeClearance();
			const float angles[] = { 0.0f, 0.2618f, -0.2618f, 0.5236f, -0.5236f, 1.0472f, -1.0472f };
			std::uint32_t order[7] = { 0, 1, 2, 3, 4, 5, 6 };
			if (a_chaotic) {
				std::shuffle(std::begin(order), std::end(order), g_rng);
			}
			for (const auto i : order) {
				auto cand = tpos + (RotateYaw(dir, angles[i]) * reach);
				if (ValidFlank(cand, a_caster, a_target, cfg.PhantomStrikeClearance())) {
					return cand;
				}
			}
			return std::nullopt;
		}

		[[nodiscard]] RE::TESObjectREFR* ChaoticPrey(
			RE::TESObjectREFR* a_ship,
			RE::TESObjectREFR* a_target)
		{
			auto* actor = ActorOf(a_ship);
			if (!actor) {
				return a_target;
			}
			auto nearby = Targeting::ActorsInRange(actor, Config::Get().PhantomStrikeClearance() * 24.0f);
			if (nearby.size() < 2) {
				return a_target;
			}
			std::uniform_int_distribution<std::size_t> pick(0, nearby.size() - 1);
			for (int tries = 0; tries < 4; ++tries) {
				auto* cand = nearby[pick(g_rng)];
				if (!cand || cand == actor || cand->IsDead()) {
					continue;
				}
				auto* asRef = ShipOf(cand);
				if (asRef && asRef != a_ship) {
					return asRef;
				}
			}
			return a_target;
		}

		bool Teleport(RE::TESObjectREFR* a_ref, const RE::NiPoint3& a_dest)
		{
			if (!a_ref || !Finite(a_dest)) {
				return false;
			}
			const auto from = a_ref->GetPosition();
			VisualFx::OverlayBurst(from, 0, 0.55f);
			Audio::Play("portal_snap", from, false);
			if (auto* actor = a_ref->As<RE::Actor>()) {
				actor->SetPosition(a_dest, true);
			} else {
				auto kick = a_dest - from;
				if (kick.Unitize() > 0.0f) {
					(void)Havok::Drive(a_ref, kick * Config::Get().PhantomStrikeDash());
				}
			}
			VisualFx::OverlayBurst(a_dest, 0, 0.70f);
			Audio::Play("portal_open", a_dest, false);
			return true;
		}

		void Queue(
			RE::TESObjectREFR* a_ship,
			RE::TESObjectREFR* a_target,
			float              a_crash,
			std::uint32_t     a_mut)
		{
			if (!a_ship || !a_target || g_pending.live) {
				return;
			}
			const auto& cfg = Config::Get();
			const bool  chaotic = (a_mut & kChaotic) != 0;
			auto* prey = a_target;
			if (chaotic && (g_rng() & 3u) == 0) {
				prey = ChaoticPrey(a_ship, a_target);
			}
			auto dest = PickDest(a_ship, prey, chaotic);
			if (!dest) {
				auto dash = prey->GetPosition() - a_ship->GetPosition();
				if (dash.Unitize() <= 0.0f) {
					return;
				}
				(void)Havok::Drive(a_ship, dash * cfg.PhantomStrikeDash());
				VisualFx::OverlayBurst(a_ship->GetPosition(), 0, 0.45f);
				Audio::Play("portal_snap", a_ship->GetPosition(), false);
			} else if (!Teleport(a_ship, *dest)) {
				return;
			}

			g_pending.ship = a_ship->GetFormID();
			g_pending.target = prey->GetFormID();
			g_pending.lockLeft = cfg.PhantomStrikeAimLock();
			g_pending.mul = cfg.PhantomStrikeEmpowered();
			g_pending.voidPhase = (a_mut & kVoid) != 0;
			g_pending.parasitic = (a_mut & kParasitic) != 0;
			g_pending.shots = (a_mut & kFractured) != 0 ? 2u : 1u;
			g_pending.crashDmg = a_crash;
			g_pending.live = true;
			g_ram[a_ship->GetFormID()].cooldown = cfg.PhantomStrikeCooldown();
			if (cfg.Verbose()) {
				REX::DEBUG(
					"[PhantomStrike] crash {:.1f} mut {:#x} shots {} dest {}",
					a_crash,
					a_mut,
					g_pending.shots,
					dest ? "flank" : "dash");
			}
		}

		void FirePending()
		{
			if (!g_pending.live) {
				return;
			}
			auto* ship = RE::TESForm::LookupByID<RE::TESObjectREFR>(g_pending.ship);
			auto* target = RE::TESForm::LookupByID<RE::TESObjectREFR>(g_pending.target);
			const float mul = g_pending.mul;
			const bool  voidPhase = g_pending.voidPhase;
			const bool  parasitic = g_pending.parasitic;
			const auto  shots = g_pending.shots;
			const float crash = g_pending.crashDmg;
			g_pending.live = false;
			if (!ship || !target) {
				return;
			}
			if (auto* actor = ActorOf(target); actor && actor->IsDead()) {
				VisualFx::OverlayBurst(target->GetPosition(), 0, 0.40f);
				return;
			}
			if (g_fire) {
				g_fire(ship, target, mul, voidPhase, shots);
			}
			if (parasitic && g_leech) {
				g_leech(ship, crash * 0.22f * mul);
			}
		}
	}

	void SetHas(HasFn a_fn)
	{
		g_has = a_fn;
	}

	void SetMut(MutFn a_fn)
	{
		g_mut = a_fn;
	}

	void SetFire(FireFn a_fn)
	{
		g_fire = a_fn;
	}

	void SetLeech(LeechFn a_fn)
	{
		g_leech = a_fn;
	}

	bool Equipped(RE::TESObjectREFR* a_ref)
	{
		auto* ship = ShipOf(a_ref);
		return g_has && ship && g_has(ship);
	}

	float CrashDealtMul(RE::TESObjectREFR* a_ref)
	{
		if (!Config::Get().PhantomStrikeEnabled() || !Equipped(a_ref)) {
			return 1.0f;
		}
		return Config::Get().PhantomStrikeDealtMul();
	}

	float CrashResist(RE::TESObjectREFR* a_ref)
	{
		if (!Config::Get().PhantomStrikeEnabled() || !Equipped(a_ref)) {
			return 0.0f;
		}
		return Config::Get().PhantomStrikeResist();
	}

	void OnCrash(RE::Actor* a_attacker, RE::Actor* a_target, float a_damage)
	{
		if (!a_attacker || !a_target || a_damage <= 0.0f) {
			return;
		}
		if (a_target->IsDead()) {
			return;
		}
		auto* ship = ShipOf(a_attacker);
		if (!ship || !Config::Get().PhantomStrikeEnabled() || !Equipped(ship)) {
			return;
		}
		if (!PlayerOwned(ship)) {
			return;
		}
		auto& ram = g_ram[ship->GetFormID()];
		if (ram.cooldown > 0.0f || g_pending.live) {
			return;
		}
		const std::uint32_t mut = g_mut ? g_mut(ship) : 0u;
		Queue(ship, ShipOf(a_target), a_damage, mut);
	}

	void TickRam(
		RE::TESObjectREFR* a_ship,
		RE::TESObjectREFR* a_hostile,
		float              a_seconds,
		bool               a_equipped,
		std::uint32_t     a_mut)
	{
		if (!a_ship || a_seconds <= 0.0f || !Config::Get().PhantomStrikeEnabled()) {
			return;
		}
		auto& ram = g_ram[a_ship->GetFormID()];
		if (ram.cooldown > 0.0f) {
			ram.cooldown = (std::max)(0.0f, ram.cooldown - a_seconds);
		}
		if (!a_equipped || !a_hostile || a_hostile == a_ship || Apotheosis::Phased(a_ship)) {
			ram.lastPos = a_ship->GetPosition();
			ram.samples = 1;
			return;
		}

		const auto& cfg = Config::Get();
		const auto  pos = a_ship->GetPosition();
		if (ram.samples < 1) {
			ram.lastPos = pos;
			ram.samples = 1;
			return;
		}
		const auto  travel = pos - ram.lastPos;
		const float dist = travel.Length();
		if (dist > cfg.ImpactTeleportDistance()) {
			ram.lastPos = pos;
			ram.lastSpeed = 0.0f;
			ram.samples = 1;
			return;
		}
		const float speed = dist / a_seconds;
		const float gap = pos.GetDistance(a_hostile->GetPosition());
		const float reach = BoundRadius(a_ship) + BoundRadius(a_hostile) + cfg.PhantomStrikeCrashPad();
		const bool  close = gap <= reach;
		const bool  fast = ram.lastSpeed >= cfg.PhantomStrikeMinSpeed();
		const bool  slammed = speed <= ram.lastSpeed * 0.70f || gap <= reach * 0.55f;
		if (close && fast && slammed && ram.cooldown <= 0.0f && !g_pending.live) {
			float crash = ram.lastSpeed * cfg.PhantomStrikeCrashMul();
			crash = (std::min)(crash, cfg.PhantomStrikeCrashMax());
			crash *= cfg.PhantomStrikeDealtMul();
			if (auto* victim = ActorOf(a_hostile)) {
				MaterialFx::Wound(victim, crash, 7u);
			} else {
				MaterialFx::HitWorld(a_hostile->GetPosition(), 7u, 80.0f, crash);
			}
			if (auto* victim = ActorOf(a_hostile); !victim || !victim->IsDead()) {
				Queue(a_ship, a_hostile, crash, a_mut);
			}
		}
		ram.lastPos = pos;
		ram.lastSpeed = speed;
		ram.samples = 2;
	}

	void Update(float a_seconds)
	{
		if (a_seconds <= 0.0f || !g_pending.live) {
			return;
		}
		g_pending.lockLeft -= a_seconds;
		if (g_pending.lockLeft <= 0.0f) {
			FirePending();
		}
	}

	void Clear()
	{
		g_ram.clear();
		g_pending = {};
	}
}
