#include "ChaosBalls.h"
#include "Muzzle.h"

#include "Audio.h"
#include "Config.h"
#include "Construct.h"
#include "DimRift.h"
#include "Hydra.h"
#include "ClusterBomb.h"
#include "Piercing.h"
#include "Forking.h"
#include "DevouringChaos.h"
#include "GravityMatrix.h"
#include "EnergyLeach.h"
#include "Groundburst.h"
#include "Seeking.h"
#include "LobbingGrenade.h"
#include "Spirally.h"
#include "Travel.h"
#include "Twining.h"
#include "Kinetics.h"
#include "Motion.h"
#include "Orbit.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VmBridge.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

namespace ARC::ChaosBalls
{
	namespace
	{
		enum class HitFaction : std::uint8_t
		{
			kEnemy,
			kFriendly,
			kCaster,
			kNeutral
		};

		struct Immune
		{
			RE::TESFormID id{ 0 };
			float         remaining{ 0.0f };
		};

		struct Ball
		{
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;

			RE::NiPoint3 pos;
			RE::NiPoint3 dir;
			float        spawnZ{ 0.0f };

			float mass{ 12.0f };
			float speed{ 0.0f };
			float radius{ 28.0f };
			float remaining{ 0.0f };
			float life0{ 0.0f };

			std::uint32_t ricochetsLeft{ 0 };
			std::uint32_t hydraGen{ 0 };
			std::uint32_t clusterBombGen{ 0 };
			std::uint32_t forkingGen{ 0 };
			bool          forkingGrew{ false };
			std::uint32_t pierceHits{ 0 };

			Construct::Charge    charge{};
			Seeking::Guidance    seek{};
			Spirally::Helix      helix{};
			LobbingGrenade::Fuse grenade{};
			Travel::Motion       travel{};
			RE::TESFormID     twineId{ 0 };
			RE::NiPoint3      center;

			std::vector<Immune> immune;
		};

		std::vector<Ball> g_balls;
		std::vector<Ball> g_pending;
		float             g_tickTravel{ 0.0f };

		[[nodiscard]] float Energy(const Ball& a_ball)
		{
			return 0.5f * a_ball.mass * a_ball.speed * a_ball.speed;
		}

		void DropTwine(Ball& a_ball)
		{
			if (a_ball.twineId) {
				Twining::OnLost(a_ball.twineId);
				a_ball.twineId = 0;
			}
		}

		void InheritTwinePending(Ball& a_parent, std::uint32_t a_spawned)
		{
			if (a_spawned == 0) {
				return;
			}
			if (a_spawned >= 2 && a_parent.twineId && Twining::CanInherit(a_parent.twineId)) {
				const auto base = g_pending.size() - a_spawned;
				for (std::uint32_t i = 0; i < a_spawned; ++i) {
					g_pending[base + i].twineId = 0;
				}
				auto& strandA = g_pending[base];
				auto& strandB = g_pending[base + 1];
				strandA.twineId = Twining::AllocId();
				strandB.twineId = Twining::AllocId();
				strandA.center = strandA.pos;
				strandB.center = strandB.pos;
				Twining::Inherit(
					a_parent.twineId,
					strandA.twineId,
					strandB.twineId,
					strandA.pos,
					strandA.dir);
			} else {
				for (std::uint32_t i = 0; i < a_spawned; ++i) {
					g_pending[g_pending.size() - a_spawned + i].twineId = 0;
				}
			}
		}

		[[nodiscard]] HitFaction FactionOf(RE::Actor* a_caster, RE::Actor* a_victim)
		{
			if (!a_victim) {
				return HitFaction::kNeutral;
			}
			if (a_caster && a_victim == a_caster) {
				return HitFaction::kCaster;
			}
			if (a_caster && a_victim->IsHostileToActor(a_caster)) {
				return HitFaction::kEnemy;
			}
			if (a_caster && a_caster->IsPlayerRef()) {
				if (a_victim->boolFlags.all(RE::Actor::BOOL_FLAGS::kIsCommandedActor)) {
					return HitFaction::kFriendly;
				}
			}
			return HitFaction::kNeutral;
		}

		[[nodiscard]] float DamageScale(HitFaction a_faction)
		{
			const auto& cfg = Config::Get();
			switch (a_faction) {
			case HitFaction::kEnemy:
				return 1.0f;
			case HitFaction::kFriendly:
				return cfg.ChaosBallFriendlyDamage();
			case HitFaction::kCaster:
				return cfg.ChaosBallCasterDamage();
			default:
				return cfg.ChaosBallNeutralDamage();
			}
		}

		[[nodiscard]] float ShoveScale(HitFaction a_faction)
		{
			const auto& cfg = Config::Get();
			switch (a_faction) {
			case HitFaction::kEnemy:
				return 1.0f;
			case HitFaction::kFriendly:
				return cfg.ChaosBallFriendlyShove();
			case HitFaction::kCaster:
				return cfg.ChaosBallCasterShove();
			default:
				return cfg.ChaosBallNeutralShove();
			}
		}

		[[nodiscard]] bool TriggersAllowed(HitFaction a_faction)
		{
			const auto& cfg = Config::Get();
			if (cfg.ChaosBallTriggersOnFriendly()) {
				return true;
			}
			return a_faction == HitFaction::kEnemy;
		}

		[[nodiscard]] bool IsImmune(const Ball& a_ball, RE::TESFormID a_id)
		{
			return std::any_of(
				a_ball.immune.begin(),
				a_ball.immune.end(),
				[a_id](const Immune& a_entry) {
					return a_entry.id == a_id && a_entry.remaining > 0.0f;
				});
		}

		void MakeImmune(Ball& a_ball, RE::TESFormID a_id, float a_seconds)
		{
			for (auto& entry : a_ball.immune) {
				if (entry.id == a_id) {
					entry.remaining = std::max(entry.remaining, a_seconds);
					return;
				}
			}
			a_ball.immune.push_back({ a_id, a_seconds });
		}

		struct Closest
		{
			float distance{ 0.0f };
			float along{ 0.0f };
		};

		[[nodiscard]] Closest ClosestOnSegment(
			const RE::NiPoint3& a_point,
			const RE::NiPoint3& a_from,
			const RE::NiPoint3& a_to)
		{
			const auto  span = a_to - a_from;
			const float lenSq = span.SqrLength();
			if (lenSq <= 0.0001f) {
				return { a_point.GetDistance(a_from), 0.0f };
			}
			const float t = std::clamp((a_point - a_from).Dot(span) / lenSq, 0.0f, 1.0f);
			return { a_point.GetDistance(a_from + (span * t)), t };
		}

		[[nodiscard]] RE::NiPoint3 AimFrom(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto aim = target->GetPosition();
				aim.z += Config::Get().ChaosBallLaunchHeight() * 0.5f;
				auto dir = aim - a_origin;
				if (dir.Unitize() > 0.0f) {
					return dir;
				}
			}

			const float yaw = a_caster->GetAngleZ();
			const float pitch = a_caster->GetAngleX();
			const float flat = std::cos(pitch);
			return Muzzle::Converge(a_caster, a_origin, RE::NiPoint3{ std::sin(yaw) * flat, std::cos(yaw) * flat, -std::sin(pitch) });
		}

		void ApplyPayloads(RE::Actor* a_caster, const Ball& a_ball, RE::Actor* a_victim)
		{
			if (!a_caster || !a_victim) {
				return;
			}
			if (auto* spell = a_ball.spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_ball.spell) : nullptr) {
				(void)VmBridge::CastSpell(a_caster, spell, a_victim);
			}
			for (const auto id : a_ball.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
		}

		void EnqueueHydraHeads(const Ball& a_ball, RE::Actor* a_caster)
		{
			if (!a_caster || !Hydra::CanGrow(a_ball.hydraGen)) {
				return;
			}
			const auto& cfg = Config::Get();
			const auto  heads = Hydra::HeadCount();
			if (!Hydra::PayGrow(a_caster, a_ball.charge.arcane, heads, a_ball.hydraGen)) {
				return;
			}
			const float strength = Hydra::HeadStrength();
			std::vector<RE::NiPoint3> dirs;
			Hydra::FillHeadDirs(
				a_caster,
				a_ball.pos,
				a_ball.dir,
				heads,
				Hydra::ResolvePattern(Hydra::Condition::Impact),
				dirs);
			std::uint32_t spawned = 0;
			for (const auto& dir : dirs) {
				if (g_balls.size() + g_pending.size() >= cfg.ChaosBallMaxLive()) {
					break;
				}
				Ball child = a_ball;
				child.hydraGen = a_ball.hydraGen + 1;
				child.mass = std::max(2.0f, a_ball.mass * strength);
				child.radius = std::max(8.0f, a_ball.radius * std::sqrt(strength));
				child.remaining = std::max(0.15f, a_ball.remaining * strength);
				child.life0 = child.remaining;
				child.speed = std::max(80.0f, a_ball.speed * std::sqrt(strength));
				const auto mut = Hydra::MutateHead(a_ball.charge.material, spawned, a_ball.hydraGen);
				child.speed *= mut.speedMul;
				child.radius = std::max(8.0f, child.radius * mut.radiusMul);
				child.charge.durability *= mut.durabilityMul;
				child.charge.maxDurability = child.charge.durability;
				if (mut.material) {
					child.charge.material = mut.material;
				}
				child.dir = dir;
				child.pos = a_ball.pos + dir * (child.radius * 2.0f);
				child.center = child.pos;
				child.twineId = 0;
				child.charge.arcane *= strength;
				child.charge.potential *= strength;
				if (a_ball.charge.seeking) {
					child.charge.seeking = true;
					Seeking::Inherit(child.seek, a_ball.seek);
				}
				g_pending.push_back(std::move(child));
				++spawned;
			}
			if (spawned > 0) {
				Hydra::Announce(a_ball.pos);
			}
		}

		void EnqueueClusterBombHeads(const Ball& a_ball, RE::Actor* a_caster)
		{
			if (!a_caster || !ClusterBomb::CanSplit(a_ball.clusterBombGen)) {
				return;
			}
			const auto& cfg = Config::Get();
			const auto  subs = ClusterBomb::SubCount();
			const float n = static_cast<float>(std::max(subs, 1u));
			const float even = 1.0f / n;
			const float strength = std::min(even, ClusterBomb::SubStrength());
			const float speedShare = 1.0f / std::sqrt(n);
			std::vector<RE::NiPoint3> dirs;
			ClusterBomb::FillSubDirs(
				a_caster,
				a_ball.pos,
				a_ball.dir,
				subs,
				ClusterBomb::ResolvePattern(ClusterBomb::Condition::Impact),
				dirs);
			std::uint32_t spawned = 0;
			for (const auto& dir : dirs) {
				if (g_balls.size() + g_pending.size() >= cfg.ChaosBallMaxLive()) {
					break;
				}
				if (spawned >= ClusterBomb::MaxLiveSubs()) {
					break;
				}
				Ball child = a_ball;
				child.clusterBombGen = a_ball.clusterBombGen + 1;
				child.hydraGen = 0;
				child.mass = std::max(2.0f, a_ball.mass * even);
				child.radius = std::max(8.0f, a_ball.radius * std::sqrt(even));
				child.remaining = std::max(0.15f, a_ball.remaining * even);
				child.life0 = child.remaining;
				child.speed = std::max(80.0f, a_ball.speed * speedShare);
				child.dir = dir;
				child.pos = a_ball.pos + dir * (child.radius * 2.0f);
				child.center = child.pos;
				child.twineId = 0;
				child.charge.arcane *= strength;
				child.charge.potential *= strength;
				child.charge.durability *= strength;
				child.charge.maxDurability = child.charge.durability;
				g_pending.push_back(std::move(child));
				++spawned;
			}
			if (spawned > 0) {
				ClusterBomb::Announce(a_ball.pos);
			}
		}

		void EnqueueForkingHeads(Ball& a_ball, RE::Actor* a_caster, Forking::Condition a_condition)
		{
			if (!a_caster || a_ball.forkingGrew) {
				return;
			}
			Forking::NativeShare share;
			if (!Forking::PrepareNativeSplit(
					a_caster, a_ball.pos, a_ball.dir, a_ball.forkingGen, a_condition, share)) {
				return;
			}
			const auto& cfg = Config::Get();
			std::uint32_t spawned = 0;
			for (const auto& dir : share.dirs) {
				if (g_balls.size() + g_pending.size() >= cfg.ChaosBallMaxLive()) {
					break;
				}
				if (spawned >= Forking::MaxLiveHeads()) {
					break;
				}
				Ball child = a_ball;
				child.forkingGen = a_ball.forkingGen + 1;
				child.forkingGrew = false;
				child.hydraGen = 0;
				child.clusterBombGen = 0;
				child.mass = std::max(2.0f, a_ball.mass * share.even);
				child.radius = std::max(8.0f, a_ball.radius * std::sqrt(share.even));
				child.remaining = std::max(0.15f, a_ball.remaining * share.even);
				child.life0 = child.remaining;
				child.speed = std::max(80.0f, a_ball.speed * share.speedShare);
				child.dir = dir;
				child.pos = a_ball.pos + dir * (child.radius * 2.0f);
				child.center = child.pos;
				child.twineId = 0;
				child.charge.arcane *= share.strength;
				child.charge.potential *= share.strength;
				child.charge.durability *= share.strength;
				child.charge.maxDurability = child.charge.durability;
				g_pending.push_back(std::move(child));
				++spawned;
			}
			InheritTwinePending(a_ball, spawned);
			if (spawned > 0) {
				a_ball.forkingGrew = true;
			}
		}

		void Break(Ball& a_ball, RE::Actor* a_caster, bool a_kineticSpent)
		{
			const auto& cfg = Config::Get();
			EnqueueHydraHeads(a_ball, a_caster);
			EnqueueClusterBombHeads(a_ball, a_caster);
			EnqueueForkingHeads(a_ball, a_caster, Forking::Condition::Impact);
			DropTwine(a_ball);
			if (a_ball.charge.gravityMatrix || GravityMatrix::Active() || GravityMatrix::Armed()) {
				(void)GravityMatrix::OpenField(
					a_caster,
					a_ball.pos,
					a_ball.charge.arcane,
					a_ball.charge.potential,
					GravityMatrix::Condition::Impact,
					a_ball.charge.material,
					false,
					a_ball.charge.gravityVolley);
			}
			if (a_ball.charge.energyLeach || EnergyLeach::Live()) {
				(void)EnergyLeach::HarvestAt(
					a_caster, a_ball.pos, 0.0f, a_ball.charge.arcane, &a_ball.charge);
			}
			if (a_ball.charge.devouringChaos || DevouringChaos::Active() || DevouringChaos::Armed()) {
				(void)DevouringChaos::OpenField(
					a_caster,
					a_ball.pos,
					a_ball.charge.arcane,
					a_ball.charge.potential,
					DevouringChaos::Condition::Impact,
					a_ball.charge.material,
					false);
			}
			const float potential = a_ball.charge.potential +
			                        (a_kineticSpent ? 0.0f : Energy(a_ball));
			const float arcane = a_ball.charge.arcane * cfg.ChaosBallBreakArcaneShare();
			if (!Groundburst::TryBurst(a_caster, a_ball.pos, &a_ball.charge, potential, true)) {
				Construct::Dump(a_caster, a_ball.pos, arcane, potential);
			}
			a_ball.charge = {};
			Audio::Play("chaos_break", a_ball.pos, false);
		}

		void Strike(Ball& a_ball, RE::Actor* a_caster, RE::Actor* a_victim)
		{
			const auto& cfg = Config::Get();
			const auto  faction = FactionOf(a_caster, a_victim);
			const float energy = Energy(a_ball);
			const float scale = DamageScale(faction);
			const float damage = std::min(
				energy * cfg.ChaosBallEnergyToDamage() * scale,
				cfg.ChaosBallMaxDamage() * scale);
			const float hurt = a_ball.charge.piercing ?
				Piercing::ScaleDamage(a_caster, a_victim, damage) :
				damage;
			const float resonated = a_ball.twineId ?
				hurt * Twining::Resonance(a_ball.twineId) :
				hurt;

			if (resonated > 0.5f) {
				Kinetics::ApplyDamage(a_victim, resonated);
			}

			if (faction == HitFaction::kEnemy) {
				ApplyPayloads(a_caster, a_ball, a_victim);
			}

			const float shove = std::clamp(
				energy * cfg.ChaosBallEnergyToShove() * ShoveScale(faction),
				0.5f,
				20.0f);
			if (shove > 0.5f) {
				(void)Motion::Shove(a_caster, a_victim, shove);
				if (faction == HitFaction::kEnemy &&
				    energy >= cfg.ChaosBallKnockdownImpulse()) {
					(void)Motion::Limp(a_victim);
				}
				if (faction == HitFaction::kEnemy) {
					Kinetics::Track(a_victim, a_caster);
				}
			}

			if (TriggersAllowed(faction)) {
				Triggers::ReportImpact();
			}
			Audio::Play("chaos_hit", a_ball.pos, false);

			const float stress = cfg.ChaosBallImpactStress() *
			                     ((faction == HitFaction::kEnemy) ? 1.0f : 0.25f);
			bool broke = false;
			if (stress > 0.0f && Construct::Stress(a_ball.charge, stress)) {
				Break(a_ball, a_caster, true);
				broke = true;
			}

			MakeImmune(a_ball, a_victim->GetFormID(), cfg.ChaosBallHitCooldown());
			if (a_ball.charge.seeking) {
				Seeking::OnHit(a_ball.seek, a_victim);
			}
			if (a_ball.twineId) {
				Twining::OnHit(a_ball.twineId, a_victim->GetPosition());
			}
			if (!broke && (a_ball.charge.energyLeach || EnergyLeach::Live())) {
				(void)EnergyLeach::OnHit(
					a_caster, a_victim, a_ball.pos, a_ball.speed, &a_ball.charge);
			}

			if (cfg.Verbose()) {
				REX::DEBUG(
					"[ChaosBalls] hit '{}' v {:.0f} E {:.0f} -> {:.1f} dmg (scale {:.2f}).",
					a_victim->GetDisplayFullName(),
					a_ball.speed,
					energy,
					damage,
					scale);
			}
		}

		[[nodiscard]] bool Ricochet(Ball& a_ball, RE::Actor* a_caster, RE::Actor* a_victim)
		{
			const auto& cfg = Config::Get();
			auto        normal = a_ball.pos - a_victim->GetPosition();
			normal.z *= 0.35f;
			if (normal.Unitize() <= 0.0f) {
				normal = { -a_ball.dir.x, -a_ball.dir.y, 0.2f };
				(void)normal.Unitize();
			}

			const float dot = a_ball.dir.Dot(normal);
			a_ball.dir = a_ball.dir - (normal * (2.0f * dot));
			if (a_ball.dir.Unitize() <= 0.0f) {
				return false;
			}

			a_ball.speed *= std::clamp(cfg.ChaosBallRestitution(), 0.0f, 1.0f);

			if (a_ball.ricochetsLeft == 0) {
				return false;
			}
			--a_ball.ricochetsLeft;

			if (TriggersAllowed(FactionOf(a_caster, a_victim))) {
				Triggers::ReportImpact();
			}

			const auto nearby = Targeting::ActorsNearPoint(
				a_caster,
				a_ball.pos,
				cfg.ChaosBallBounceRange(),
				a_caster);
			for (auto* candidate : nearby) {
				if (!candidate || IsImmune(a_ball, candidate->GetFormID())) {
					continue;
				}
				if (a_caster && !candidate->IsHostileToActor(a_caster)) {
					continue;
				}
				auto aim = candidate->GetPosition();
				aim.z += cfg.ChaosBallLaunchHeight() * 0.35f;
				auto wanted = aim - a_ball.pos;
				if (wanted.Unitize() <= 0.0f) {
					continue;
				}
				const float blend = 0.45f;
				a_ball.dir = a_ball.dir + ((wanted - a_ball.dir) * blend);
				(void)a_ball.dir.Unitize();
				break;
			}
			return true;
		}

		void Steer(Ball& a_ball, RE::Actor* a_caster, float a_seconds)
		{
			const auto& cfg = Config::Get();
			if (cfg.ChaosBallHomingTurn() <= 0.0f) {
				return;
			}

			RE::Actor* target = Targeting::CombatTarget(a_caster);
			if (!target) {
				const auto nearby = Targeting::ActorsNearPoint(
					a_caster,
					a_ball.pos,
					cfg.ChaosBallHomingRange(),
					a_caster);
				for (auto* candidate : nearby) {
					if (candidate && candidate->IsHostileToActor(a_caster)) {
						target = candidate;
						break;
					}
				}
			}
			if (!target) {
				return;
			}

			auto wanted = target->GetPosition() - a_ball.pos;
			wanted.z += cfg.ChaosBallLaunchHeight() * 0.25f;
			if (wanted.Unitize() <= 0.0f) {
				return;
			}

			const float step = std::clamp(cfg.ChaosBallHomingTurn() * a_seconds, 0.0f, 1.0f);
			auto        blended = a_ball.dir + ((wanted - a_ball.dir) * step);
			if (blended.Unitize() > 0.0f) {
				a_ball.dir = blended;
			}
		}

		[[nodiscard]] RE::NiPoint3 RandomCone(
			const RE::NiPoint3& a_heading,
			float               a_spread,
			std::mt19937&       a_rng)
		{
			std::uniform_real_distribution<float> yawDist(-a_spread, a_spread);
			std::uniform_real_distribution<float> pitchDist(-a_spread * 0.55f, a_spread * 0.55f);

			RE::NiPoint3 right{ -a_heading.y, a_heading.x, 0.0f };
			if (right.Unitize() <= 0.0f) {
				right = { 1.0f, 0.0f, 0.0f };
			}
			RE::NiPoint3 up = RE::NiPoint3{
				(a_heading.y * right.z) - (a_heading.z * right.y),
				(a_heading.z * right.x) - (a_heading.x * right.z),
				(a_heading.x * right.y) - (a_heading.y * right.x)
			};
			(void)up.Unitize();

			auto dir = a_heading + (right * yawDist(a_rng)) + (up * pitchDist(a_rng));
			if (dir.Unitize() <= 0.0f) {
				return a_heading;
			}
			return dir;
		}
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads)
	{
		if (!a_caster || !a_spell) {
			return false;
		}

		const auto& cfg = Config::Get();
		if (!cfg.ChaosBallEnabled()) {
			return false;
		}

		const std::uint32_t emitters = std::max<std::uint32_t>(1, a_projectiles);
		const std::uint32_t cap = static_cast<std::uint32_t>(cfg.ChaosBallMaxLive());
		const bool          twine = Twining::Active();
		const std::uint32_t want = twine ?
			2u :
			std::min(cap, emitters * cfg.ChaosBallPerEmitter());

		while (g_balls.size() + want > cfg.ChaosBallMaxLive()) {
			if (g_balls.empty()) {
				break;
			}
			auto* caster = g_balls.front().caster ?
			               RE::TESForm::LookupByID<RE::Actor>(g_balls.front().caster) :
			               nullptr;
			Break(g_balls.front(), caster, false);
			g_balls.erase(g_balls.begin());
		}

		if (g_balls.size() + want > cfg.ChaosBallMaxLive()) {
			if (cfg.Verbose()) {
				REX::DEBUG("[ChaosBalls] swarm cap reached; cast refused.");
			}
			return false;
		}

		const float paid = Construct::LastCost();
		const float share = paid / static_cast<float>(std::max(1u, want));
		auto        origin = a_caster->GetPosition();
		origin.z += cfg.ChaosBallLaunchHeight();
		origin = Muzzle::From(a_caster, origin);
		const auto heading = AimFrom(a_caster, origin);

		std::random_device rd;
		std::mt19937       rng(rd());

		std::uniform_real_distribution<float> speedJitter(0.82f, 1.18f);

		auto stamp = [&](Ball& ball, float a_share, const RE::NiPoint3& a_dir, float a_speedMul) {
			ball.caster = a_caster->GetFormID();
			ball.spell = a_spell->GetFormID();
			ball.mass = cfg.ChaosBallMass() * a_share;
			ball.speed = cfg.ChaosBallSpeed() * a_speedMul;
			ball.radius = cfg.ChaosBallRadius();
			// The form's own [Spells] life wins; a form without one (it reads
			// back as the default life) uses [ChaosBalls] fLifetime.
			const float formLife = cfg.FormLifeSeconds(a_spell);
			const float life = std::abs(formLife - cfg.DefaultFormLife()) < 1e-3f ? cfg.ChaosBallLifetime() : formLife;
			ball.remaining = life + Spirally::ExtraLife();
			ball.life0 = ball.remaining;
			ball.pos = origin;
			ball.center = origin;
			ball.spawnZ = origin.z;
			ball.dir = a_dir;
			ball.ricochetsLeft = cfg.ChaosBallRicochets();
			if (a_payloads) {
				for (auto* payload : *a_payloads) {
					if (payload && payload != a_spell) {
						ball.payloads.push_back(payload->GetFormID());
					}
				}
			}
			ball.charge = Construct::Make(paid * a_share, ball.mass);
			if (ball.charge.hydra || Hydra::Active()) {
				ball.hydraGen = 1;
			}
			if (ball.charge.clusterBomb || ClusterBomb::Active()) {
				ball.clusterBombGen = 1;
			}
			if (ball.charge.forking || Forking::Active()) {
				ball.forkingGen = 1;
			}
			if (ball.charge.seeking || Seeking::Wanted()) {
				ball.charge.seeking = true;
				ball.charge.seekTurnMul = Seeking::TurnMulNow();
				ball.seek.turnMul = ball.charge.seekTurnMul;
			}
			if (ball.charge.piercing || Piercing::Active()) {
				ball.charge.piercing = true;
			}
			ball.travel = Travel::ReadMotion(a_spell, a_payloads);
			if (ball.travel.spirally) {
				ball.charge.spirally = true;
			}
			if (ball.charge.grenade || LobbingGrenade::Active()) {
				(void)LobbingGrenade::Launch(ball.dir, ball.speed, ball.grenade, false);
			}
		};

		if (twine) {
			const float shareA = Twining::ShareA();
			Ball        ballA;
			Ball        ballB;
			stamp(ballA, shareA, heading, 1.0f);
			stamp(ballB, 1.0f - shareA, heading, 1.0f);
			ballA.twineId = Twining::AllocId();
			ballB.twineId = Twining::AllocId();
			const float pe =
				std::max(ballA.charge.potential, ballB.charge.potential) *
				static_cast<float>(emitters);
			ballA.charge.potential = pe * shareA;
			ballB.charge.potential = pe * (1.0f - shareA);
			Twining::Bind(
				ballA.twineId,
				ballB.twineId,
				origin,
				heading,
				std::sqrt(static_cast<float>(emitters)));
			g_balls.push_back(std::move(ballA));
			g_balls.push_back(std::move(ballB));
		} else {
			for (std::uint32_t i = 0; i < want; ++i) {
				Ball ball;
				stamp(
					ball,
					1.0f,
					RandomCone(heading, cfg.ChaosBallConeSpread(), rng),
					speedJitter(rng));
				ball.mass = cfg.ChaosBallMass();
				ball.charge = Construct::Make(share, ball.mass);
				if (ball.charge.hydra || Hydra::Active()) {
					ball.hydraGen = 1;
				}
				if (ball.charge.clusterBomb || ClusterBomb::Active()) {
					ball.clusterBombGen = 1;
				}
				if (ball.charge.forking || Forking::Active()) {
					ball.forkingGen = 1;
				}
				if (ball.charge.seeking || Seeking::Wanted()) {
					ball.charge.seeking = true;
					ball.charge.seekTurnMul = Seeking::TurnMulNow();
					ball.seek.turnMul = ball.charge.seekTurnMul;
				}
				if (ball.charge.piercing || Piercing::Active()) {
					ball.charge.piercing = true;
				}
				if (ball.travel.spirally) {
					ball.charge.spirally = true;
				}
				Orbit::Seed seed;
				seed.caster = a_caster;
				seed.spell = a_spell;
				seed.payloads = a_payloads;
				seed.pos = ball.pos;
				seed.dir = ball.dir;
				seed.mass = ball.mass;
				seed.speed = ball.speed;
				seed.hitRadius = ball.radius;
				seed.remaining = ball.remaining;
				if (!Orbit::Capture(seed)) {
					g_balls.push_back(std::move(ball));
				}
			}
		}

		Audio::Play("chaos_spawn", origin, false);

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[ChaosBalls] {} ball(s) from '{}': m {:.1f}, v {:.0f}u/s each.",
				want,
				a_spell->GetFullName(),
				cfg.ChaosBallMass(),
				cfg.ChaosBallSpeed());
		}
		return true;
	}

	void Update(float a_seconds)
	{
		if (a_seconds <= 0.0f) {
			return;
		}
		const auto cap = Config::Get().ChaosBallMaxLive();
		for (auto& child : g_pending) {
			if (g_balls.size() >= cap) {
				break;
			}
			g_balls.push_back(std::move(child));
		}
		g_pending.clear();
		if (g_balls.empty()) {
			return;
		}

		const auto& cfg = Config::Get();
		float       tickMax = 0.0f;

		for (auto it = g_balls.begin(); it != g_balls.end();) {
			auto& ball = *it;

			ball.remaining -= a_seconds;
			Construct::TickLife(ball.charge, a_seconds, std::max(ball.remaining, 0.0f));

			auto* casterEarly = ball.caster ? RE::TESForm::LookupByID<RE::Actor>(ball.caster) : nullptr;
			if (casterEarly && ball.forkingGen) {
				Forking::Condition cond = Forking::Condition::Timer;
				const float elapsed = std::max(0.0f, ball.life0 - ball.remaining);
				if (Forking::PickMidair(elapsed, ball.forkingGen, casterEarly, ball.pos, cond)) {
					EnqueueForkingHeads(ball, casterEarly, cond);
					if (ball.forkingGrew) {
						DropTwine(ball);
						ball.charge = {};
						it = g_balls.erase(it);
						continue;
					}
				}
			}

			if (ball.remaining <= 0.0f || !Construct::Alive(ball.charge)) {
				auto* caster = ball.caster ? RE::TESForm::LookupByID<RE::Actor>(ball.caster) : nullptr;
				Break(ball, caster, false);
				it = g_balls.erase(it);
				continue;
			}

			auto* caster = RE::TESForm::LookupByID<RE::Actor>(ball.caster);
			if (!caster) {
				Break(ball, nullptr, false);
				it = g_balls.erase(it);
				continue;
			}

			for (auto& entry : ball.immune) {
				entry.remaining -= a_seconds;
			}

			ball.speed *= std::exp(-cfg.ChaosBallDrag() * a_seconds);
			const bool twined = ball.twineId != 0;
			const bool twineLeader = twined && Twining::IsLeader(ball.twineId);
			if (twined && twineLeader) {
				ball.pos = ball.center;
			}

			if ((!twined || twineLeader) && ball.charge.seeking) {
				(void)Seeking::Tick(
					caster,
					ball.pos,
					ball.dir,
					ball.speed,
					a_seconds,
					ball.seek,
					&ball.charge.arcane);
			} else if (!twined || twineLeader) {
				Steer(ball, caster, a_seconds);
			}

			if ((!twined || twineLeader) && LobbingGrenade::OwnsGravity(ball.grenade)) {
				if (LobbingGrenade::Tick(
						caster,
						ball.pos,
						ball.dir,
						ball.speed,
						a_seconds,
						ball.grenade)) {
					Break(ball, caster, false);
					it = g_balls.erase(it);
					continue;
				}
			}

			if (!twined || twineLeader) {
				Travel::Overlay(
					caster,
					ball.pos,
					ball.dir,
					a_seconds,
					ball.mass,
					cfg.ChaosBallLaunchHeight(),
					&ball.charge.arcane,
					ball.helix,
					ball.charge.wild,
					true,
					ball.travel);
			}

			const auto from = ball.pos;
			if (twined) {
				if (twineLeader) {
					if (ball.charge.spirally) {
						Travel::Spin(
							ball.dir,
							ball.helix,
							a_seconds,
							cfg.SpirallySpinRate(),
							cfg.SpirallyRadius(),
							Travel::ChargeMul(ball.charge.arcane, ball.mass),
							&ball.charge.arcane,
							ball.charge.wild);
					}
					if (!DimRift::Warp(ball.pos, ball.dir, ball.speed, ball.mass, a_seconds)) {
						ball.pos = ball.pos + (ball.dir * (ball.speed * a_seconds));
					}
					ball.center = ball.pos;
				}
				const auto off = Twining::Tick(
					ball.twineId, ball.center, ball.dir, a_seconds);
				ball.pos = ball.center + off;
			} else if (ball.charge.spirally) {
				(void)Spirally::Tick(
					caster,
					ball.pos,
					ball.dir,
					ball.speed,
					a_seconds,
					ball.helix,
					&ball.charge.arcane,
					ball.mass,
					ball.charge.wild);
				(void)DimRift::Warp(ball.pos, ball.dir, ball.speed, ball.mass, a_seconds);
			} else if (!DimRift::Warp(ball.pos, ball.dir, ball.speed, ball.mass, a_seconds)) {
				ball.pos = ball.pos + (ball.dir * (ball.speed * a_seconds));
			}
			const float stepped = from.GetDistance(ball.pos);
			tickMax = std::max(tickMax, stepped);

			if (LobbingGrenade::OwnsGravity(ball.grenade)) {
				const float drop = LobbingGrenade::FloorDrop();
				if (ball.pos.z <= ball.spawnZ - drop) {
					if (!LobbingGrenade::OnHit(ball.dir, ball.speed, ball.grenade)) {
						ball.pos.z = ball.spawnZ - drop + 6.0f;
					} else {
						Break(ball, caster, false);
						it = g_balls.erase(it);
						continue;
					}
				}
			}

			const auto midpoint = from + ((ball.pos - from) * 0.5f);
			const auto nearby = Targeting::ActorsNearPoint(
				caster,
				midpoint,
				ball.radius + (stepped * 0.5f),
				cfg.ChaosBallHurtsCaster() ? nullptr : caster);

			RE::Actor* struck = nullptr;
			float      first = 2.0f;
			for (auto* victim : nearby) {
				if (!victim || victim->IsDead() || IsImmune(ball, victim->GetFormID())) {
					continue;
				}
				const auto hit = ClosestOnSegment(victim->GetPosition(), from, ball.pos);
				if (hit.distance <= ball.radius && hit.along < first) {
					first = hit.along;
					struck = victim;
				}
			}

			if (struck) {
				ball.pos = from + ((ball.pos - from) * first);
				const auto faction = FactionOf(caster, struck);
				const bool allyGhost = ball.charge.piercing && caster &&
					!Piercing::MayHitAlly(caster, struck);
				if (!allyGhost) {
					Strike(ball, caster, struck);
				}

				if (!allyGhost && !Construct::Alive(ball.charge)) {
					it = g_balls.erase(it);
					continue;
				}

				bool spent = true;
				if (ball.charge.piercing) {
					const auto after = Piercing::ConsumeHit(
						caster,
						struck,
						ball.pierceHits,
						ball.speed,
						&ball.charge.potential,
						ball.pos,
						ball.dir);
					spent = after == Piercing::After::Stop;
					if (after == Piercing::After::Ricochet) {
						spent = !Ricochet(ball, caster, struck);
					}
				} else if (faction != HitFaction::kEnemy &&
				    !cfg.ChaosBallShatterOnFriendly()) {
					spent = false;
				} else if (ball.ricochetsLeft > 0) {
					spent = !Ricochet(ball, caster, struck);
				}

				if (spent) {
					Break(ball, caster, true);
					it = g_balls.erase(it);
					continue;
				}
			}

			++it;
		}

		g_tickTravel += tickMax;
	}

	std::size_t Count()
	{
		return g_balls.size();
	}

	float TotalPotential()
	{
		float total = 0.0f;
		for (const auto& ball : g_balls) {
			total += ball.charge.potential;
			total += Energy(ball);
		}
		return total;
	}

	float DrainPotential(float a_fraction)
	{
		if (a_fraction <= 0.0f) {
			return 0.0f;
		}
		const float frac = std::clamp(a_fraction, 0.0f, 1.0f);
		float       taken = 0.0f;
		for (auto& ball : g_balls) {
			taken += Construct::TakePotential(ball.charge, frac);
			const float bleed = Energy(ball) * frac;
			ball.speed *= std::sqrt(std::max(0.0f, 1.0f - frac));
			taken += bleed;
		}
		return taken;
	}

	float ConsumeTravel()
	{
		const float t = g_tickTravel;
		g_tickTravel = 0.0f;
		return t;
	}

	void Collapse()
	{
		for (auto& ball : g_balls) {
			auto* caster = ball.caster ? RE::TESForm::LookupByID<RE::Actor>(ball.caster) : nullptr;
			Break(ball, caster, false);
		}
		g_balls.clear();
		g_pending.clear();
	}

	void Clear()
	{
		g_balls.clear();
		g_pending.clear();
		g_tickTravel = 0.0f;
	}
}
