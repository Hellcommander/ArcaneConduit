#include "Orbit.h"

#include "Audio.h"
#include "Config.h"
#include "Construct.h"
#include "DimRift.h"
#include "Essence.h"
#include "Field.h"
#include "Hydra.h"
#include "ClusterBomb.h"
#include "Forking.h"
#include "DevouringChaos.h"
#include "GravityMatrix.h"
#include "EnergyLeach.h"
#include "Groundburst.h"
#include "Kinetics.h"
#include "Motion.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VmBridge.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/P/PlayerCamera.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iterator>
#include <random>
#include <string>
#include <string_view>
#include <vector>

namespace ARC::Orbit
{
	namespace
	{
		enum class Anchor : std::uint8_t
		{
			kCaster,
			kTarget,
			kPoint
		};

		enum class Collision : std::uint8_t
		{
			kRelease,
			kDetonate,
			kScatter
		};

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

		struct Body
		{
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;

			RE::NiPoint3 pos;
			RE::NiPoint3 dir;
			RE::NiPoint3 axisU{ 1.0f, 0.0f, 0.0f };
			RE::NiPoint3 axisV{ 0.0f, 1.0f, 0.0f };
			RE::NiPoint3 point;

			float mass{ 28.0f };
			float hitRadius{ 36.0f };
			float radius{ 260.0f };
			float omega{ 4.2f };
			float phase{ 0.0f };
			float remaining{ 8.0f };
			float chargeGain{ 0.0f };
			std::uint32_t passes{ 0 };
			std::uint32_t loopSound{ 0 };

			bool     released{ false };
			bool     charged{ false };
			bool     detonateExit{ false };
			bool     attract{ false };
			bool     repel{ false };
			Anchor   anchor{ Anchor::kCaster };
			Collision collision{ Collision::kRelease };

			float             life0{ 8.0f };
			std::uint32_t     hydraGen{ 0 };
			bool              hydraGrew{ false };
			std::uint32_t     clusterBombGen{ 0 };
			bool              clusterBombGrew{ false };
			std::uint32_t     forkingGen{ 0 };
			bool              forkingGrew{ false };

			Construct::Charge   charge{};
			std::vector<Immune> immune;
		};

		std::vector<Body> g_bodies;
		std::vector<Body> g_pending;
		float             g_tickTravel{ 0.0f };

		bool         g_wanted{ false };
		bool         g_charged{ false };
		bool         g_detonate{ false };
		bool         g_attract{ false };
		bool         g_repel{ false };
		Anchor       g_anchor{ Anchor::kCaster };
		Collision    g_collision{ Collision::kRelease };
		std::uint32_t g_phaseIndex{ 0 };
		std::uint32_t g_groupLoop{ 0 };

		constexpr float kTau = 6.2831853f;

		[[nodiscard]] bool ContainsI(std::string_view a_hay, std::string_view a_needle)
		{
			if (a_needle.empty() || a_hay.size() < a_needle.size()) {
				return false;
			}
			const auto lower = [](unsigned char a_c) {
				return static_cast<char>(std::tolower(a_c));
			};
			for (std::size_t i = 0; i + a_needle.size() <= a_hay.size(); ++i) {
				bool match = true;
				for (std::size_t j = 0; j < a_needle.size(); ++j) {
					if (lower(static_cast<unsigned char>(a_hay[i + j])) !=
					    lower(static_cast<unsigned char>(a_needle[j]))) {
						match = false;
						break;
					}
				}
				if (match) {
					return true;
				}
			}
			return false;
		}

		// "+Orbit" / " Orbit" as a token, never "Orbiting".
		[[nodiscard]] bool HasOrbitToken(std::string_view a_hay)
		{
			const auto lower = [](unsigned char a_c) {
				return static_cast<char>(std::tolower(a_c));
			};
			constexpr std::string_view needle{ "orbit" };
			for (std::size_t i = 0; i + needle.size() <= a_hay.size(); ++i) {
				bool match = true;
				for (std::size_t j = 0; j < needle.size(); ++j) {
					if (lower(static_cast<unsigned char>(a_hay[i + j])) != needle[j]) {
						match = false;
						break;
					}
				}
				if (!match) {
					continue;
				}
				if (i + needle.size() + 3 <= a_hay.size()) {
					const char a = lower(static_cast<unsigned char>(a_hay[i + 5]));
					const char b = lower(static_cast<unsigned char>(a_hay[i + 6]));
					const char c = lower(static_cast<unsigned char>(a_hay[i + 7]));
					if (a == 'i' && b == 'n' && c == 'g') {
						continue;
					}
				}
				const bool leadOk = i == 0 || !std::isalnum(static_cast<unsigned char>(a_hay[i - 1]));
				const bool tailOk = i + needle.size() == a_hay.size() ||
				                    !std::isalnum(static_cast<unsigned char>(a_hay[i + needle.size()]));
				if (leadOk && tailOk) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] bool IronSights()
		{
			auto* camera = RE::PlayerCamera::GetSingleton();
			if (!camera || !camera->currentState) {
				return false;
			}
			return camera->QCameraEquals(RE::CameraState::kIronSights);
		}

		void BuildFrame(const RE::NiPoint3& a_up, RE::NiPoint3& a_outU, RE::NiPoint3& a_outV)
		{
			RE::NiPoint3 seed = std::abs(a_up.z) > 0.9f ?
				RE::NiPoint3{ 1.0f, 0.0f, 0.0f } :
				RE::NiPoint3{ 0.0f, 0.0f, 1.0f };
			a_outU = RE::NiPoint3{
				(a_up.y * seed.z) - (a_up.z * seed.y),
				(a_up.z * seed.x) - (a_up.x * seed.z),
				(a_up.x * seed.y) - (a_up.y * seed.x)
			};
			if (a_outU.Unitize() <= 0.0f) {
				a_outU = { 1.0f, 0.0f, 0.0f };
			}
			a_outV = RE::NiPoint3{
				(a_up.y * a_outU.z) - (a_up.z * a_outU.y),
				(a_up.z * a_outU.x) - (a_up.x * a_outU.z),
				(a_up.x * a_outU.y) - (a_up.y * a_outU.x)
			};
			(void)a_outV.Unitize();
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
			if (a_caster && a_caster->IsPlayerRef() &&
			    a_victim->boolFlags.all(RE::Actor::BOOL_FLAGS::kIsCommandedActor)) {
				return HitFaction::kFriendly;
			}
			return HitFaction::kNeutral;
		}

		[[nodiscard]] bool IsImmune(const Body& a_b, RE::TESFormID a_id)
		{
			return std::any_of(
				a_b.immune.begin(),
				a_b.immune.end(),
				[a_id](const Immune& a_entry) {
					return a_entry.id == a_id && a_entry.remaining > 0.0f;
				});
		}

		void MakeImmune(Body& a_b, RE::TESFormID a_id, float a_seconds)
		{
			for (auto& entry : a_b.immune) {
				if (entry.id == a_id) {
					entry.remaining = std::max(entry.remaining, a_seconds);
					return;
				}
			}
			a_b.immune.push_back({ a_id, a_seconds });
		}

		[[nodiscard]] float Energy(const Body& a_b)
		{
			const float v = a_b.omega * a_b.radius;
			return 0.5f * a_b.mass * v * v;
		}

		void ApplyPayloads(RE::Actor* a_caster, const Body& a_b, RE::Actor* a_victim)
		{
			if (!a_caster || !a_victim) {
				return;
			}
			if (auto* spell = a_b.spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_b.spell) : nullptr) {
				(void)VmBridge::CastSpell(a_caster, spell, a_victim);
			}
			for (const auto id : a_b.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
		}

		[[nodiscard]] RE::NiPoint3 AnchorPos(const Body& a_b, RE::Actor* a_caster)
		{
			if (a_b.anchor == Anchor::kPoint) {
				return a_b.point;
			}
			if (a_b.anchor == Anchor::kTarget) {
				if (auto* target = Targeting::CombatTarget(a_caster)) {
					auto p = target->GetPosition();
					p.z += 80.0f;
					return p;
				}
			}
			if (!a_caster) {
				return a_b.point;
			}
			auto p = a_caster->GetPosition();
			p.z += 100.0f;
			return p;
		}

		void FlushPending()
		{
			if (g_pending.empty()) {
				return;
			}
			g_bodies.insert(
				g_bodies.end(),
				std::make_move_iterator(g_pending.begin()),
				std::make_move_iterator(g_pending.end()));
			g_pending.clear();
		}

		void EnqueueHydraBodies(Body& a_b, RE::Actor* a_caster, Hydra::Condition a_condition)
		{
			if (!a_caster || a_b.hydraGrew || !Hydra::CanGrow(a_b.hydraGen)) {
				return;
			}
			const auto& cfg = Config::Get();
			const auto  heads = Hydra::HeadCount();
			if (!Hydra::PayGrow(a_caster, a_b.charge.arcane, heads, a_b.hydraGen)) {
				return;
			}
			const float strength = Hydra::HeadStrength();
			std::vector<RE::NiPoint3> dirs;
			Hydra::FillHeadDirs(
				a_caster,
				a_b.pos,
				a_b.dir,
				heads,
				Hydra::ResolvePattern(a_condition),
				dirs);
			std::uint32_t spawned = 0;
			for (const auto& dir : dirs) {
				if (g_bodies.size() + g_pending.size() >= cfg.OrbitMaxLive()) {
					break;
				}
				Body child = a_b;
				child.loopSound = 0;
				child.released = false;
				child.hydraGen = a_b.hydraGen + 1;
				child.hydraGrew = true;
				child.mass = std::max(4.0f, a_b.mass * strength);
				child.hitRadius = std::max(12.0f, a_b.hitRadius * std::sqrt(strength));
				child.remaining = std::max(0.40f, a_b.life0 * strength);
				child.life0 = child.remaining;
				child.omega = std::max(0.4f, a_b.omega * std::sqrt(strength));
				child.charge.arcane *= strength;
				child.charge.potential *= strength;
				child.charge.durability *= strength;
				child.charge.maxDurability = child.charge.durability;
				const auto mut = Hydra::MutateHead(a_b.charge.material, spawned, a_b.hydraGen);
				child.omega *= mut.speedMul;
				child.hitRadius = std::max(12.0f, child.hitRadius * mut.radiusMul);
				child.charge.durability *= mut.durabilityMul;
				child.charge.maxDurability = child.charge.durability;
				if (mut.material) {
					child.charge.material = mut.material;
				}
				child.dir = dir;
				child.phase = a_b.phase + (kTau * static_cast<float>(spawned + 1) /
				                           static_cast<float>(std::max(heads, 1u)));
				g_pending.push_back(std::move(child));
				Hydra::Crackle(a_b.pos, dir, g_pending.back().charge.material);
				++spawned;
			}
			if (spawned > 0) {
				a_b.hydraGrew = true;
				Hydra::Announce(a_b.pos);
			}
		}

		void EnqueueClusterBombBodies(
			Body&                  a_b,
			RE::Actor*             a_caster,
			ClusterBomb::Condition a_condition,
			bool                   a_keepParent)
		{
			if (!a_caster || a_b.clusterBombGrew ||
			    !ClusterBomb::CanSplit(a_b.clusterBombGen)) {
				return;
			}
			const auto& cfg = Config::Get();
			const auto  subs = ClusterBomb::SubCount();
			const float n = static_cast<float>(std::max(subs, 1u));
			const float shares = a_keepParent ? (n + 1.0f) : n;
			const float even = 1.0f / shares;
			const float strength = std::min(even, ClusterBomb::SubStrength());
			const float speedShare = 1.0f / std::sqrt(shares);
			std::vector<RE::NiPoint3> dirs;
			ClusterBomb::FillSubDirs(
				a_caster,
				a_b.pos,
				a_b.dir,
				subs,
				ClusterBomb::ResolvePattern(a_condition),
				dirs);
			std::uint32_t spawned = 0;
			for (const auto& dir : dirs) {
				if (g_bodies.size() + g_pending.size() >= cfg.OrbitMaxLive()) {
					break;
				}
				if (spawned >= ClusterBomb::MaxLiveSubs()) {
					break;
				}
				Body child = a_b;
				child.loopSound = 0;
				child.released = false;
				child.clusterBombGen = a_b.clusterBombGen + 1;
				child.clusterBombGrew = false;
				child.hydraGen = 0;
				child.hydraGrew = true;
				child.mass = std::max(4.0f, a_b.mass * even);
				child.hitRadius = std::max(12.0f, a_b.hitRadius * std::sqrt(even));
				child.remaining = std::max(0.40f, a_b.life0 * even);
				child.life0 = child.remaining;
				child.omega = std::max(0.4f, a_b.omega * speedShare);
				child.charge.arcane *= strength;
				child.charge.potential *= strength;
				child.charge.durability *= strength;
				child.charge.maxDurability = child.charge.durability;
				child.dir = dir;
				child.phase = a_b.phase + (kTau * static_cast<float>(spawned + 1) /
				                           static_cast<float>(std::max(subs, 1u)));
				g_pending.push_back(std::move(child));
				++spawned;
			}
			if (spawned > 0) {
				a_b.clusterBombGrew = true;
				if (a_keepParent) {
					a_b.mass = std::max(4.0f, a_b.mass * even);
					a_b.hitRadius = std::max(12.0f, a_b.hitRadius * std::sqrt(even));
					a_b.omega = std::max(0.4f, a_b.omega * speedShare);
					a_b.charge.arcane *= strength;
					a_b.charge.potential *= strength;
					a_b.charge.durability *= strength;
					a_b.charge.maxDurability = a_b.charge.durability;
				}
				ClusterBomb::Announce(a_b.pos);
			}
		}

		void EnqueueForkingBodies(
			Body&               a_b,
			RE::Actor*          a_caster,
			Forking::Condition  a_condition)
		{
			if (!a_caster || a_b.forkingGrew) {
				return;
			}
			Forking::NativeShare share;
			if (!Forking::PrepareNativeSplit(
					a_caster, a_b.pos, a_b.dir, a_b.forkingGen, a_condition, share)) {
				return;
			}
			const auto& cfg = Config::Get();
			std::uint32_t spawned = 0;
			for (const auto& dir : share.dirs) {
				if (g_bodies.size() + g_pending.size() >= cfg.OrbitMaxLive()) {
					break;
				}
				if (spawned >= Forking::MaxLiveHeads()) {
					break;
				}
				Body child = a_b;
				child.loopSound = 0;
				child.released = false;
				child.forkingGen = a_b.forkingGen + 1;
				child.forkingGrew = false;
				child.hydraGen = 0;
				child.hydraGrew = true;
				child.clusterBombGen = 0;
				child.clusterBombGrew = true;
				child.mass = std::max(4.0f, a_b.mass * share.even);
				child.hitRadius = std::max(12.0f, a_b.hitRadius * std::sqrt(share.even));
				child.remaining = std::max(0.40f, a_b.life0 * share.even);
				child.life0 = child.remaining;
				child.omega = std::max(0.4f, a_b.omega * share.speedShare);
				child.charge.arcane *= share.strength;
				child.charge.potential *= share.strength;
				child.charge.durability *= share.strength;
				child.charge.maxDurability = child.charge.durability;
				child.dir = dir;
				child.phase = a_b.phase + (kTau * static_cast<float>(spawned + 1) /
				                           static_cast<float>(std::max(Forking::HeadCount(), 1u)));
				g_pending.push_back(std::move(child));
				++spawned;
			}
			if (spawned > 0) {
				a_b.forkingGrew = true;
			}
		}

		void Detonate(Body& a_b, RE::Actor* a_caster)
		{
			Audio::Release(a_b.loopSound);
			const auto& cfg = Config::Get();
			const float potential = a_b.charge.potential + Energy(a_b) + a_b.chargeGain;
			if (a_b.charge.gravityMatrix || GravityMatrix::Active() || GravityMatrix::Armed()) {
				(void)GravityMatrix::OpenField(
					a_caster,
					a_b.pos,
					a_b.charge.arcane,
					potential,
					GravityMatrix::Condition::Impact,
					a_b.charge.material,
					false,
					a_b.charge.gravityVolley);
			}
			if (a_b.charge.energyLeach || EnergyLeach::Live()) {
				(void)EnergyLeach::HarvestAt(
					a_caster, a_b.pos, 0.0f, a_b.charge.arcane, &a_b.charge);
			}
			if (a_b.charge.devouringChaos || DevouringChaos::Active() || DevouringChaos::Armed()) {
				(void)DevouringChaos::OpenField(
					a_caster,
					a_b.pos,
					a_b.charge.arcane,
					potential,
					DevouringChaos::Condition::Impact,
					a_b.charge.material,
					false);
			}
			if (!Groundburst::TryBurst(a_caster, a_b.pos, &a_b.charge, potential, true)) {
				Construct::Dump(a_caster, a_b.pos, a_b.charge.arcane * 0.4f, potential);
			}
			if (auto* spell = a_b.spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_b.spell) : nullptr) {
				std::vector<RE::SpellItem*> payloads;
				for (const auto id : a_b.payloads) {
					if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
						payloads.push_back(payload);
					}
				}
				(void)Field::AtPoint(
					a_caster,
					spell,
					a_b.pos,
					1,
					payloads.empty() ? nullptr : &payloads,
					cfg.OrbitCraterDuration());
			}
			Audio::Play("orbit_burst", a_b.pos, false);
			a_b.remaining = 0.0f;
			a_b.charge = {};
		}

		void ReleaseLinear(Body& a_b)
		{
			Audio::Release(a_b.loopSound);
			a_b.loopSound = 0;
			a_b.released = true;
			const float v = std::max(200.0f, a_b.omega * a_b.radius);
			a_b.dir = (a_b.axisU * -std::sin(a_b.phase)) + (a_b.axisV * std::cos(a_b.phase));
			if (a_b.dir.Unitize() <= 0.0f) {
				a_b.dir = { 0.0f, 1.0f, 0.0f };
			}
			a_b.omega = v / std::max(40.0f, a_b.radius);
			a_b.remaining = std::min(a_b.remaining, 2.2f);
			Audio::Play("orbit_release", a_b.pos, false);
		}

		void Scatter(Body& a_b, RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();
			std::mt19937 rng{ std::random_device{}() };
			std::uniform_real_distribution<float> yaw(-1.0f, 1.0f);
			const std::uint32_t want = 3;
			const float share = (a_b.charge.potential + Energy(a_b)) / static_cast<float>(want);
			for (std::uint32_t i = 0; i < want; ++i) {
				if (g_bodies.size() + g_pending.size() >= cfg.OrbitMaxLive()) {
					break;
				}
				Body child = a_b;
				child.loopSound = 0;
				child.released = true;
				child.detonateExit = false;
				child.mass = std::max(4.0f, a_b.mass * 0.28f);
				child.hitRadius = std::max(12.0f, a_b.hitRadius * 0.5f);
				child.remaining = 1.6f;
				child.dir = a_b.dir + RE::NiPoint3{ yaw(rng), yaw(rng), yaw(rng) * 0.4f };
				(void)child.dir.Unitize();
				child.omega = std::sqrt(std::max(1.0f, (2.0f * share) / child.mass)) /
				              std::max(40.0f, child.radius);
				child.charge = Construct::Make(share, child.mass);
				child.hydraGrew = true;
				child.clusterBombGrew = true;
				g_pending.push_back(std::move(child));
			}
			(void)a_caster;
			Audio::Play("orbit_release", a_b.pos, false);
			a_b.remaining = 0.0f;
			Audio::Release(a_b.loopSound);
		}

		void BreakOrbit(Body& a_b, RE::Actor* a_caster)
		{
			EnqueueHydraBodies(a_b, a_caster, Hydra::Condition::Break);
			EnqueueClusterBombBodies(
				a_b, a_caster, ClusterBomb::Condition::Break, false);
			EnqueueForkingBodies(a_b, a_caster, Forking::Condition::Impact);
			if (a_b.detonateExit || a_b.collision == Collision::kDetonate) {
				Detonate(a_b, a_caster);
				return;
			}
			if (a_b.collision == Collision::kScatter) {
				Scatter(a_b, a_caster);
				return;
			}
			ReleaseLinear(a_b);
		}

		void Strike(Body& a_b, RE::Actor* a_caster, RE::Actor* a_victim)
		{
			const auto& cfg = Config::Get();
			const auto  faction = FactionOf(a_caster, a_victim);
			const float energy = Energy(a_b) * cfg.OrbitCentripetalScale();
			float       dmgScale = 1.0f;
			float       shoveScale = 1.0f;
			if (faction == HitFaction::kFriendly) {
				dmgScale = cfg.OrbitFriendlyDamage();
				shoveScale = cfg.OrbitFriendlyShove();
			} else if (faction == HitFaction::kCaster) {
				dmgScale = cfg.OrbitCasterDamage();
				shoveScale = cfg.OrbitCasterShove();
			} else if (faction == HitFaction::kNeutral) {
				dmgScale = cfg.OrbitNeutralDamage();
				shoveScale = cfg.OrbitNeutralShove();
			}
			const float damage = std::min(energy * cfg.OrbitEnergyToDamage() * dmgScale, cfg.OrbitMaxDamage() * dmgScale);
			if (damage > 0.5f) {
				Kinetics::ApplyDamage(a_victim, damage);
			}
			if (faction == HitFaction::kEnemy) {
				ApplyPayloads(a_caster, a_b, a_victim);
				Triggers::ReportImpact();
				Triggers::RememberHit(a_b.pos);
				Kinetics::Track(a_victim, a_caster);
			}
			const float shove = std::clamp(energy * cfg.OrbitEnergyToShove() * shoveScale, 0.5f, 18.0f);
			if (shove > 0.5f) {
				(void)Motion::Shove(a_caster, a_victim, shove);
			}
			MakeImmune(a_b, a_victim->GetFormID(), cfg.OrbitHitCooldown());

			if (faction == HitFaction::kEnemy) {
				EnqueueHydraBodies(a_b, a_caster, Hydra::Condition::Impact);
				EnqueueClusterBombBodies(
					a_b, a_caster, ClusterBomb::Condition::Impact, true);
				EnqueueForkingBodies(a_b, a_caster, Forking::Condition::Impact);
			}

			if (faction == HitFaction::kEnemy && a_b.mass > cfg.OrbitMaxMass() * 0.85f) {
				BreakOrbit(a_b, a_caster);
			}
		}

		void TickBody(Body& a_b, float a_seconds)
		{
			auto* caster = a_b.caster ? RE::TESForm::LookupByID<RE::Actor>(a_b.caster) : nullptr;
			if (!caster) {
				a_b.remaining = 0.0f;
				return;
			}

			if (a_b.forkingGen) {
				Forking::Condition cond = Forking::Condition::Timer;
				const float elapsed = std::max(0.0f, a_b.life0 - a_b.remaining);
				if (Forking::PickMidair(elapsed, a_b.forkingGen, caster, a_b.pos, cond)) {
					EnqueueForkingBodies(a_b, caster, cond);
					if (a_b.forkingGrew) {
						a_b.charge = {};
						a_b.remaining = 0.0f;
						return;
					}
				}
			}

			for (auto& entry : a_b.immune) {
				entry.remaining -= a_seconds;
			}

			const auto& cfg = Config::Get();
			const auto  from = a_b.pos;

			if (a_b.released) {
				const float v = std::max(40.0f, a_b.omega * a_b.radius);
				a_b.pos = a_b.pos + (a_b.dir * (v * a_seconds));
				a_b.remaining -= a_seconds;
			} else {
				if (IronSights()) {
					a_b.attract = true;
				}
				if (a_b.attract) {
					a_b.radius = std::max(
						cfg.OrbitRadius() * 0.35f,
						a_b.radius - (cfg.OrbitRadius() * cfg.OrbitAttractRate() * a_seconds));
					a_b.omega *= 1.0f + (0.12f * a_seconds);
				} else if (a_b.repel) {
					a_b.radius = std::min(
						cfg.OrbitRadius() * 1.8f,
						a_b.radius + (cfg.OrbitRadius() * cfg.OrbitRepelRate() * a_seconds));
				}

				a_b.phase += a_b.omega * a_seconds;
				if (a_b.phase >= kTau) {
					a_b.phase = std::fmod(a_b.phase, kTau);
					++a_b.passes;
					if (a_b.charged && cfg.OrbitChargePerPass() > 0.0f) {
						const float dim = 1.0f / (1.0f + (0.18f * static_cast<float>(a_b.passes)));
						a_b.chargeGain += cfg.OrbitChargePerPass() * dim;
						a_b.charge.potential += cfg.OrbitChargePerPass() * dim;
						Audio::Play("orbit_charge", a_b.pos, false);
					}
					if (cfg.OrbitPassesToBurst() > 0 && a_b.passes >= cfg.OrbitPassesToBurst()) {
						Detonate(a_b, caster);
						return;
					}
				}

				const auto anchor = AnchorPos(a_b, caster);
				a_b.pos = anchor +
				          ((a_b.axisU * std::cos(a_b.phase)) + (a_b.axisV * std::sin(a_b.phase))) * a_b.radius;
				a_b.dir = (a_b.axisU * -std::sin(a_b.phase)) + (a_b.axisV * std::cos(a_b.phase));
				(void)a_b.dir.Unitize();
				a_b.remaining -= a_seconds;
				Audio::Move(a_b.loopSound, a_b.pos);
			}

			g_tickTravel += from.GetDistance(a_b.pos);

			const auto nearby = Targeting::ActorsNearPoint(
				caster,
				a_b.pos,
				a_b.hitRadius + 48.0f,
				nullptr);
			for (auto* actor : nearby) {
				if (!actor || actor->IsDead() || IsImmune(a_b, actor->GetFormID())) {
					continue;
				}
				if (FactionOf(caster, actor) == HitFaction::kCaster && !cfg.OrbitHurtsCaster()) {
					continue;
				}
				if (actor->GetPosition().GetDistance(a_b.pos) > a_b.hitRadius + 48.0f) {
					continue;
				}
				Strike(a_b, caster, actor);
				if (a_b.remaining <= 0.0f) {
					return;
				}
			}

			if (!a_b.released && a_b.remaining <= 0.0f) {
				BreakOrbit(a_b, caster);
			}
		}
	}

	void BeginCast(std::string_view a_hint, RE::Actor* a_caster, RE::SpellItem* a_spell)
	{
		g_wanted = Config::Get().OrbitEnabled() && HasOrbitToken(a_hint);
		g_charged = ContainsI(a_hint, "Overload") || ContainsI(a_hint, "Overcharge") ||
		            ContainsI(a_hint, "Amplify") || ContainsI(a_hint, "Charged");
		g_detonate = ContainsI(a_hint, "bloom") || ContainsI(a_hint, "Cluster Seed") ||
		             ContainsI(a_hint, "OnSnap") || ContainsI(a_hint, "Detonate") ||
		             ContainsI(a_hint, "Shard Burst");
		g_attract = ContainsI(a_hint, "Pull") || ContainsI(a_hint, "Magnetic") ||
		            ContainsI(a_hint, "Siphon");
		g_repel = ContainsI(a_hint, "Scatter") || ContainsI(a_hint, "Push") ||
		          ContainsI(a_hint, "Outburst");
		g_anchor = Anchor::kCaster;
		if (ContainsI(a_hint, "rift") || ContainsI(a_hint, "Portal") || ContainsI(a_hint, "Anchor") ||
		    ContainsI(a_hint, "Molten Rain") || ContainsI(a_hint, "Well") || ContainsI(a_hint, "Field")) {
			RE::NiPoint3 mouth;
			if (DimRift::PrimaryPos(mouth)) {
				g_anchor = Anchor::kPoint;
			} else {
				g_anchor = Anchor::kTarget;
			}
		}
		RE::NiPoint3 hit;
		if (Triggers::LastHit(hit)) {
			if (ContainsI(a_hint, "OnImpact") || ContainsI(a_hint, "Shard Burst") ||
			    ContainsI(a_hint, "Cluster Seed") || ContainsI(a_hint, "Frostbind")) {
				g_anchor = Anchor::kPoint;
			}
		}
		if (g_attract && a_caster && Targeting::CombatTarget(a_caster)) {
			g_anchor = Anchor::kTarget;
		}
		g_collision = static_cast<Collision>(
			std::min<std::uint32_t>(2, Config::Get().OrbitCollisionDefault()));
		if (g_detonate) {
			g_collision = Collision::kDetonate;
		} else if (ContainsI(a_hint, "Scatter") || ContainsI(a_hint, "Hailstorm") ||
		           ContainsI(a_hint, "Needles")) {
			g_collision = Collision::kScatter;
		}
		g_phaseIndex = 0;
		(void)a_spell;
		if (g_wanted && Config::Get().Verbose()) {
			REX::DEBUG("[Orbit] modifier armed on '{}'", std::string(a_hint));
		}
	}

	bool Wanted()
	{
		return g_wanted;
	}

	bool SpellAlreadyOrbits(RE::SpellItem* a_spell)
	{
		return a_spell && a_spell->HasKeywordString(Targeting::kOrbitKeyword);
	}

	bool Capture(const Seed& a_seed)
	{
		if (!g_wanted || !a_seed.caster) {
			return false;
		}
		const auto& cfg = Config::Get();
		if (a_seed.mass > cfg.OrbitMaxMass()) {
			return false;
		}
		if (g_bodies.size() + g_pending.size() >= cfg.OrbitMaxLive()) {
			return false;
		}

		Body b;
		b.caster = a_seed.caster->GetFormID();
		if (a_seed.spell) {
			b.spell = a_seed.spell->GetFormID();
		}
		if (a_seed.payloads) {
			for (auto* payload : *a_seed.payloads) {
				if (payload) {
					b.payloads.push_back(payload->GetFormID());
				}
			}
		}
		b.pos = a_seed.pos;
		b.dir = a_seed.dir;
		b.mass = a_seed.mass;
		b.hitRadius = a_seed.hitRadius;
		b.radius = cfg.OrbitRadius();
		b.omega = cfg.OrbitOmega();
		if (a_seed.speed > 1.0f && b.radius > 1.0f) {
			b.omega = std::clamp(a_seed.speed / b.radius, 0.2f, 6.0f);
		}
		b.remaining = a_seed.remaining > 0.0f ? a_seed.remaining : cfg.OrbitDecayTime();
		b.life0 = b.remaining;
		b.charged = g_charged || cfg.OrbitChargePerPass() > 0.0f;
		b.detonateExit = g_detonate;
		b.attract = g_attract;
		b.repel = g_repel;
		b.anchor = g_anchor;
		b.collision = g_collision;
		b.phase = kTau * (static_cast<float>(g_phaseIndex) / static_cast<float>(std::max(1u, g_phaseIndex + 4)));
		++g_phaseIndex;

		const float tilt = cfg.OrbitPlaneTilt() * 0.0174533f;
		RE::NiPoint3 up{ std::sin(tilt), 0.0f, std::cos(tilt) };
		if (a_seed.dir.SqrLength() > 0.01f) {
			up = a_seed.dir;
			up.z += 0.35f;
			(void)up.Unitize();
		}
		BuildFrame(up, b.axisU, b.axisV);

		if (g_anchor == Anchor::kPoint) {
			if (!Triggers::LastHit(b.point) && !DimRift::PrimaryPos(b.point)) {
				b.point = a_seed.pos;
			}
		} else {
			b.point = a_seed.pos;
		}

		b.charge = Construct::Make(Construct::LastCost() / 4.0f, b.mass);
		if (Hydra::Active() || b.charge.hydra) {
			b.hydraGen = 1;
		}
		if (ClusterBomb::Active() || b.charge.clusterBomb) {
			b.clusterBombGen = 1;
		}
		if (Forking::Active() || b.charge.forking) {
			b.forkingGen = 1;
		}
		if (g_phaseIndex == 1) {
			b.loopSound = Audio::Play("orbit_loop", b.pos, true);
			g_groupLoop = b.loopSound;
		} else {
			b.loopSound = 0;
		}

		g_bodies.push_back(std::move(b));
		auto& live = g_bodies.back();
		if (Hydra::CanGrow(live.hydraGen)) {
			EnqueueHydraBodies(live, a_seed.caster, Hydra::Condition::Impact);
		}
		if (ClusterBomb::CanSplit(live.clusterBombGen)) {
			EnqueueClusterBombBodies(
				live, a_seed.caster, ClusterBomb::Condition::Impact, true);
		}
		FlushPending();
		return true;
	}

	void Update(float a_seconds)
	{
		if (a_seconds <= 0.0f) {
			return;
		}
		g_tickTravel = 0.0f;
		for (auto& b : g_bodies) {
			TickBody(b, a_seconds);
		}
		g_bodies.erase(
			std::remove_if(
				g_bodies.begin(),
				g_bodies.end(),
				[](const Body& a_b) { return a_b.remaining <= 0.0f; }),
			g_bodies.end());
		FlushPending();
	}

	std::size_t Count()
	{
		return g_bodies.size();
	}

	float TotalPotential()
	{
		float total = 0.0f;
		for (const auto& b : g_bodies) {
			total += b.charge.potential + b.chargeGain;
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
		for (auto& b : g_bodies) {
			const float slice = (b.charge.potential + b.chargeGain) * frac;
			b.charge.potential *= (1.0f - frac);
			b.chargeGain *= (1.0f - frac);
			taken += slice;
		}
		return taken;
	}

	float ConsumeTravel()
	{
		const float travelled = g_tickTravel;
		g_tickTravel = 0.0f;
		return travelled;
	}

	void Collapse()
	{
		auto* player = Essence::PlayerActor();
		for (auto& b : g_bodies) {
			if (b.detonateExit) {
				Detonate(b, player);
			} else {
				BreakOrbit(b, player);
			}
		}
		g_bodies.clear();
		g_pending.clear();
	}

	void Clear()
	{
		for (auto& b : g_bodies) {
			Audio::Release(b.loopSound);
		}
		g_bodies.clear();
		g_pending.clear();
		g_tickTravel = 0.0f;
		g_wanted = false;
		g_groupLoop = 0;
	}
}
