#include "RE/T/TESObjectCELL.h"
#include "LightningOrb.h"
#include "WeaveSpatial.h"
#include "Muzzle.h"

#include "ArcPath.h"
#include "WeaveGrowth.h"
#include "AstralRuntime.h"
#include "Audio.h"
#include "Config.h"
#include "Construct.h"
#include "Essence.h"
#include "Hydra.h"
#include "ClusterBomb.h"
#include "Piercing.h"
#include "Forking.h"
#include "Splitter.h"
#include "DevouringChaos.h"
#include "GravityMatrix.h"
#include "EnergyLeach.h"
#include "Groundburst.h"
#include "Seeking.h"
#include "LobbingGrenade.h"
#include "Spirally.h"
#include "Travel.h"
#include "Twining.h"
#include "Field.h"
#include "DimRift.h"
#include "Kinetics.h"
#include "MaterialFx.h"
#include "Motion.h"
#include "Overheat.h"
#include "Orbit.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VmBridge.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/P/PlayerCamera.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "Util/FormLookup.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

namespace ARC::LightningOrb
{
	namespace
	{
		enum class Flavor : std::uint8_t
		{
			kBall,
			kStatic,
			kKinetic,
			kStorm,
			kMagnet,
			kMaw,
			kOrbit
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

		struct Orb
		{
			WeaveGrowth::Leader leader{};
			unsigned burstId{};
			unsigned relay{};
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			Flavor flavor{ Flavor::kBall };

			RE::NiPoint3 pos;
			RE::NiPoint3 dir;
			float        spawnZ{ 0.0f };

			float mass{ 8.0f };
			float speed{ 0.0f };
			float radius{ 56.0f };
			float remaining{ 0.0f };
			float age{ 0.0f };
			float phase{ 0.0f };
			float wander{ 0.0f };
			float bob{ 0.0f };

			float charge{ 0.0f };
			float chargeCap{ 600.0f };
			float arcRange{ 800.0f };
			float arcWait{ 0.0f };
			std::uint32_t chainLeft{ 0 };
			std::uint32_t hydraGen{ 0 };
			bool          hydraGrew{ false };
			std::uint32_t clusterBombGen{ 0 };
			bool          clusterBombGrew{ false };
			std::uint32_t forkingGen{ 0 };
			bool          forkingGrew{ false };
			std::uint32_t splitterGen{ 0 };
			bool          splitterGrew{ false };
			std::uint32_t pierceHits{ 0 };

			std::uint32_t ricochetsLeft{ 0 };
			bool          empFired{ false };
			bool          overloadFired{ false };
			std::uint32_t loopSound{ 0 };

			Construct::Charge    chargeBody{};
			Seeking::Guidance    seek{};
			Spirally::Helix      helix{};
			LobbingGrenade::Fuse grenade{};
			Travel::Motion       travel{};
			RE::TESFormID     twineId{ 0 };
			RE::NiPoint3      center;
			std::vector<Immune> immune;
		};

		std::vector<Orb> g_orbs;
		float            g_tickTravel{ 0.0f };

		[[nodiscard]] bool IronSights()
		{
			auto* camera = RE::PlayerCamera::GetSingleton();
			if (!camera || !camera->currentState) {
				return false;
			}
			return camera->QCameraEquals(RE::CameraState::kIronSights);
		}

		[[nodiscard]] Flavor FlavorOf(RE::SpellItem* a_spell)
		{
			if (!a_spell) {
				return Flavor::kBall;
			}
			if (a_spell->HasKeywordString(Targeting::kWellKeyword)) {
				return Flavor::kMaw;
			}
			if (a_spell->HasKeywordString(Targeting::kFieldKeyword)) {
				return Flavor::kStatic;
			}
			if (a_spell->HasKeywordString(Targeting::kOrbitKeyword)) {
				return Flavor::kOrbit;
			}
			if (a_spell->HasKeywordString(Targeting::kPullKeyword)) {
				return Flavor::kMagnet;
			}
			if (a_spell->HasKeywordString(Targeting::kHomingKeyword) ||
			    a_spell->HasKeywordString(Targeting::kClusterKeyword)) {
				return Flavor::kStorm;
			}
			if (a_spell->HasKeywordString(Targeting::kBounceKeyword)) {
				return Flavor::kKinetic;
			}
			return Flavor::kBall;
		}

		[[nodiscard]] float Kinetic(const Orb& a_orb)
		{
			return 0.5f * a_orb.mass * a_orb.speed * a_orb.speed;
		}

		[[nodiscard]] float Stored(const Orb& a_orb)
		{
			return a_orb.chargeBody.potential + a_orb.charge + Kinetic(a_orb);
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
				return cfg.LightningFriendlyDamage();
			case HitFaction::kCaster:
				return cfg.LightningCasterDamage();
			default:
				return cfg.LightningNeutralDamage();
			}
		}

		[[nodiscard]] float ShoveScale(HitFaction a_faction)
		{
			const auto& cfg = Config::Get();
			switch (a_faction) {
			case HitFaction::kEnemy:
				return 1.0f;
			case HitFaction::kFriendly:
				return cfg.LightningFriendlyShove();
			case HitFaction::kCaster:
				return cfg.LightningCasterShove();
			default:
				return cfg.LightningNeutralShove();
			}
		}

		[[nodiscard]] bool TriggersAllowed(HitFaction a_faction)
		{
			if (Config::Get().LightningTriggersOnFriendly()) {
				return true;
			}
			return a_faction == HitFaction::kEnemy;
		}

		[[nodiscard]] bool ArcsAllowed(HitFaction a_faction)
		{
			if (Config::Get().LightningArcsOnFriendly()) {
				return true;
			}
			return a_faction == HitFaction::kEnemy || a_faction == HitFaction::kNeutral;
		}

		[[nodiscard]] bool IsImmune(const Orb& a_orb, RE::TESFormID a_id)
		{
			return std::any_of(
				a_orb.immune.begin(),
				a_orb.immune.end(),
				[a_id](const Immune& a_entry) {
					return a_entry.id == a_id && a_entry.remaining > 0.0f;
				});
		}

		void MakeImmune(Orb& a_orb, RE::TESFormID a_id, float a_seconds)
		{
			for (auto& entry : a_orb.immune) {
				if (entry.id == a_id) {
					entry.remaining = std::max(entry.remaining, a_seconds);
					return;
				}
			}
			a_orb.immune.push_back({ a_id, a_seconds });
		}

		constexpr float kChest = FromLegacyUnits(80.0f);

		[[nodiscard]] RE::NiPoint3 ChestOf(RE::Actor* a_actor)
		{
			auto p = a_actor->GetPosition();
			p.z += kChest;
			return p;
		}

		[[nodiscard]] std::uint32_t BoltMat(const Orb& a_orb)
		{
			return a_orb.chargeBody.material ? a_orb.chargeBody.material :
				ArcPath::ActiveMaterial();
		}

		[[nodiscard]] std::vector<std::uint32_t> IgnoreOf(const Orb& a_orb)
		{
			std::vector<std::uint32_t> ids;
			ids.reserve(a_orb.immune.size());
			for (const auto& entry : a_orb.immune) {
				if (entry.remaining > 0.0f) {
					ids.push_back(entry.id);
				}
			}
			return ids;
		}

		[[nodiscard]] RE::NiPoint3 AimFrom(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto aim = target->GetPosition();
				aim.z += FromLegacyUnits(Config::Get().LightningLaunchHeight()) * 0.5f;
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

		void ApplyPayloads(RE::Actor* a_caster, const Orb& a_orb, RE::Actor* a_victim)
		{
			if (!a_caster || !a_victim) {
				return;
			}
			if (auto* spell = a_orb.spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_orb.spell) : nullptr) {
				(void)VmBridge::CastSpell(a_caster, spell, a_victim);
			}
			for (const auto id : a_orb.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
		}

		void AddCharge(Orb& a_orb, float a_gain)
		{
			if (a_gain <= 0.0f || a_orb.chargeCap <= 0.0f) {
				return;
			}
			const float room = std::clamp(1.0f - (a_orb.charge / a_orb.chargeCap), 0.0f, 1.0f);
			a_orb.charge = std::min(a_orb.chargeCap, a_orb.charge + (a_gain * room));
			Construct::AddPotential(a_orb.chargeBody, a_gain * room * 0.25f);
		}

		void StopLoop(Orb& a_orb)
		{
			Audio::Release(a_orb.loopSound);
			a_orb.loopSound = 0;
		}

		void DropTwine(Orb& a_orb)
		{
			if (a_orb.twineId) {
				Twining::OnLost(a_orb.twineId);
				a_orb.twineId = 0;
			}
		}

		void InheritTwineLive(Orb& a_parent, std::uint32_t a_spawned)
		{
			if (a_spawned == 0) {
				return;
			}
			if (a_spawned >= 2 && a_parent.twineId && Twining::CanInherit(a_parent.twineId)) {
				const auto base = g_orbs.size() - a_spawned;
				for (std::uint32_t i = 0; i < a_spawned; ++i) {
					g_orbs[base + i].twineId = 0;
				}
				auto& strandA = g_orbs[base];
				auto& strandB = g_orbs[base + 1];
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
					g_orbs[g_orbs.size() - a_spawned + i].twineId = 0;
				}
			}
		}

		void Break(Orb& a_orb, RE::Actor* a_caster, bool a_kineticSpent);
		Orb MakeOrb(
			RE::Actor*                         a_caster,
			RE::SpellItem*                     a_spell,
			Flavor                             a_flavor,
			float                              a_share,
			float                              a_emitters,
			const RE::NiPoint3&                a_origin,
			const RE::NiPoint3&                a_dir,
			const std::vector<RE::SpellItem*>* a_payloads);

		void EnqueueHydraHeads(Orb& a_orb, RE::Actor* a_caster)
		{
			if (!a_caster || a_orb.hydraGrew || !Hydra::CanGrow(a_orb.hydraGen)) {
				return;
			}
			const auto& cfg = Config::Get();
			const auto  heads = Hydra::HeadCount();
			if (!Hydra::PayGrow(a_caster, a_orb.chargeBody.arcane, heads, a_orb.hydraGen)) {
				return;
			}
			const float strength = Hydra::HeadStrength();
			std::vector<RE::NiPoint3> dirs;
			Hydra::FillHeadDirs(
				a_caster,
				a_orb.pos,
				a_orb.dir,
				heads,
				Hydra::ResolvePattern(Hydra::Condition::Impact),
				dirs);
			auto* spell = a_orb.spell ?
				RE::TESForm::LookupByID<RE::SpellItem>(a_orb.spell) :
				nullptr;
			std::vector<RE::SpellItem*> payloads;
			for (const auto id : a_orb.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					payloads.push_back(payload);
				}
			}
			std::uint32_t spawned = 0;
			for (const auto& dir : dirs) {
				if (g_orbs.size() >= cfg.LightningMaxLive()) {
					break;
				}
				auto child = MakeOrb(
					a_caster,
					spell,
					a_orb.flavor,
					a_orb.chargeBody.arcane * strength,
					1.0f,
					a_orb.pos + dir * (a_orb.radius * 0.6f),
					dir,
					payloads.empty() ? nullptr : &payloads);
				child.hydraGen = a_orb.hydraGen + 1;
				child.mass = std::max(2.0f, a_orb.mass * strength);
				child.radius = std::max(FromLegacyUnits(12.0f), a_orb.radius * std::sqrt(strength));
				child.remaining = std::max(0.20f, a_orb.remaining * strength);
				child.charge = a_orb.charge * strength;
				child.chargeCap = std::max(1.0f, a_orb.chargeCap * strength);
				child.arcRange = a_orb.arcRange * std::sqrt(strength);
				const auto mut = Hydra::MutateHead(
					a_orb.chargeBody.material, spawned, a_orb.hydraGen);
				child.speed *= mut.speedMul;
				child.radius = std::max(FromLegacyUnits(12.0f), child.radius * mut.radiusMul);
				child.chargeBody.durability *= mut.durabilityMul;
				if (mut.material) {
					child.chargeBody.material = mut.material;
				}
				if (mut.seek && child.flavor != Flavor::kStorm) {
					child.flavor = Flavor::kStorm;
				}
				child.loopSound = Audio::Play("lightning_loop", child.pos, true);
				g_orbs.push_back(std::move(child));
				++spawned;
			}
			if (spawned > 0) {
				a_orb.hydraGrew = true;
				Hydra::Announce(a_orb.pos);
			}
		}

		void EnqueueClusterBombHeads(Orb& a_orb, RE::Actor* a_caster)
		{
			if (!a_caster || a_orb.clusterBombGrew ||
			    !ClusterBomb::CanSplit(a_orb.clusterBombGen)) {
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
				a_orb.pos,
				a_orb.dir,
				subs,
				ClusterBomb::ResolvePattern(ClusterBomb::Condition::Impact),
				dirs);
			auto* spell = a_orb.spell ?
				RE::TESForm::LookupByID<RE::SpellItem>(a_orb.spell) :
				nullptr;
			std::vector<RE::SpellItem*> payloads;
			for (const auto id : a_orb.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					payloads.push_back(payload);
				}
			}
			std::uint32_t spawned = 0;
			for (const auto& dir : dirs) {
				if (g_orbs.size() >= cfg.LightningMaxLive()) {
					break;
				}
				if (spawned >= ClusterBomb::MaxLiveSubs()) {
					break;
				}
				auto child = MakeOrb(
					a_caster,
					spell,
					a_orb.flavor,
					a_orb.chargeBody.arcane * strength,
					1.0f,
					a_orb.pos + dir * (a_orb.radius * 0.6f),
					dir,
					payloads.empty() ? nullptr : &payloads);
				child.clusterBombGen = a_orb.clusterBombGen + 1;
				child.hydraGen = 0;
				child.hydraGrew = false;
				child.clusterBombGrew = false;
				child.mass = std::max(2.0f, a_orb.mass * even);
				child.radius = std::max(FromLegacyUnits(12.0f), a_orb.radius * std::sqrt(even));
				child.remaining = std::max(0.20f, a_orb.remaining * even);
				child.charge = a_orb.charge * strength;
				child.chargeCap = std::max(1.0f, a_orb.chargeCap * even);
				child.arcRange = a_orb.arcRange * std::sqrt(even);
				child.speed = std::max(FromLegacyUnits(40.0f), a_orb.speed * speedShare);
				child.chargeBody.potential = a_orb.chargeBody.potential * strength;
				child.chargeBody.durability = a_orb.chargeBody.durability * strength;
				child.chargeBody.maxDurability = child.chargeBody.durability;
				child.loopSound = Audio::Play("lightning_loop", child.pos, true);
				g_orbs.push_back(std::move(child));
				++spawned;
			}
			if (spawned > 0) {
				a_orb.clusterBombGrew = true;
				ClusterBomb::Announce(a_orb.pos);
			}
		}

		void EnqueueForkingHeads(Orb& a_orb, RE::Actor* a_caster, Forking::Condition a_condition)
		{
			if (!a_caster || a_orb.forkingGrew) {
				return;
			}
			Forking::NativeShare share;
			if (!Forking::PrepareNativeSplit(
					a_caster, a_orb.pos, a_orb.dir, a_orb.forkingGen, a_condition, share)) {
				return;
			}
			const auto& cfg = Config::Get();
			auto* spell = a_orb.spell ?
				RE::TESForm::LookupByID<RE::SpellItem>(a_orb.spell) :
				nullptr;
			std::vector<RE::SpellItem*> payloads;
			for (const auto id : a_orb.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					payloads.push_back(payload);
				}
			}
			std::uint32_t spawned = 0;
			for (const auto& dir : share.dirs) {
				if (g_orbs.size() >= cfg.LightningMaxLive()) {
					break;
				}
				if (spawned >= Forking::MaxLiveHeads()) {
					break;
				}
				auto child = MakeOrb(
					a_caster,
					spell,
					a_orb.flavor,
					a_orb.chargeBody.arcane * share.strength,
					1.0f,
					a_orb.pos + dir * (a_orb.radius * 0.6f),
					dir,
					payloads.empty() ? nullptr : &payloads);
				child.forkingGen = a_orb.forkingGen + 1;
				child.forkingGrew = false;
				child.hydraGen = 0;
				child.hydraGrew = true;
				child.clusterBombGen = 0;
				child.clusterBombGrew = true;
				child.mass = std::max(2.0f, a_orb.mass * share.even);
				child.radius = std::max(FromLegacyUnits(12.0f), a_orb.radius * std::sqrt(share.even));
				child.remaining = std::max(0.20f, a_orb.remaining * share.even);
				child.charge = a_orb.charge * share.strength;
				child.chargeCap = std::max(1.0f, a_orb.chargeCap * share.even);
				child.arcRange = a_orb.arcRange * std::sqrt(share.even);
				child.speed = std::max(FromLegacyUnits(40.0f), a_orb.speed * share.speedShare);
				child.chargeBody.potential = a_orb.chargeBody.potential * share.strength;
				child.chargeBody.durability = a_orb.chargeBody.durability * share.strength;
				child.chargeBody.maxDurability = child.chargeBody.durability;
				child.loopSound = Audio::Play("lightning_loop", child.pos, true);
				g_orbs.push_back(std::move(child));
				++spawned;
			}
			InheritTwineLive(a_orb, spawned);
			if (spawned > 0) {
				a_orb.forkingGrew = true;
			}
		}

		void EnqueueSplitterHeads(Orb& a_orb, RE::Actor* a_caster, Splitter::Condition a_condition)
		{
			if (!a_caster || a_orb.splitterGrew) {
				return;
			}
			Splitter::NativeShare share;
			if (!Splitter::PrepareNativeSplit(
					a_caster, a_orb.pos, a_orb.dir, a_orb.splitterGen, a_condition, share)) {
				return;
			}
			const auto& cfg = Config::Get();
			auto* spell = a_orb.spell ?
				RE::TESForm::LookupByID<RE::SpellItem>(a_orb.spell) :
				nullptr;
			std::vector<RE::SpellItem*> payloads;
			for (const auto id : a_orb.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					payloads.push_back(payload);
				}
			}
			std::uint32_t spawned = 0;
			for (const auto& dir : share.dirs) {
				if (g_orbs.size() >= cfg.LightningMaxLive()) {
					break;
				}
				if (spawned >= Splitter::MaxLiveChildren()) {
					break;
				}
				auto child = MakeOrb(
					a_caster,
					spell,
					a_orb.flavor,
					a_orb.chargeBody.arcane * share.strength,
					1.0f,
					a_orb.pos + dir * (a_orb.radius * 0.6f),
					dir,
					payloads.empty() ? nullptr : &payloads);
				child.splitterGen = a_orb.splitterGen + 1;
				child.splitterGrew = false;
				child.hydraGen = 0;
				child.hydraGrew = true;
				child.clusterBombGen = 0;
				child.clusterBombGrew = true;
				child.forkingGen = 0;
				child.forkingGrew = true;
				child.mass = std::max(2.0f, a_orb.mass * share.even);
				child.radius = std::max(FromLegacyUnits(12.0f), a_orb.radius * std::sqrt(share.even));
				child.remaining = std::max(0.20f, a_orb.remaining * share.even);
				child.charge = a_orb.charge * share.strength;
				child.chargeCap = std::max(1.0f, a_orb.chargeCap * share.even);
				child.arcRange = a_orb.arcRange * std::sqrt(share.even);
				child.speed = std::max(FromLegacyUnits(40.0f), a_orb.speed * share.speedShare);
				child.chargeBody.potential = a_orb.chargeBody.potential * share.strength;
				child.chargeBody.durability = a_orb.chargeBody.durability * share.strength;
				child.chargeBody.maxDurability = child.chargeBody.durability;
				child.loopSound = Audio::Play("lightning_loop", child.pos, true);
				g_orbs.push_back(std::move(child));
				++spawned;
			}
			InheritTwineLive(a_orb, spawned);
			if (spawned > 0) {
				a_orb.splitterGrew = true;
			}
		}

		void ShatterPulse(Orb& a_orb, RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();
			if (!a_caster || FromLegacyUnits(cfg.LightningShatterRadius()) <= 0.0f) {
				return;
			}
			const float share = std::clamp(cfg.LightningShatterShare(), 0.0f, 1.0f);
			const float budget = a_orb.charge * share;
			if (budget < 8.0f) {
				return;
			}

			const auto nearby = Targeting::ActorsNearPoint(
				a_caster,
				a_orb.pos,
				FromLegacyUnits(cfg.LightningShatterRadius()),
				cfg.LightningHurtsCaster() ? nullptr : a_caster);

			std::uint32_t hits = 0;
			for (auto* victim : nearby) {
				if (!victim || victim->IsDead()) {
					continue;
				}
				const auto faction = FactionOf(a_caster, victim);
				if (!ArcsAllowed(faction)) {
					continue;
				}
				const float dist = victim->GetPosition().GetDistance(a_orb.pos);
				const float falloff = std::clamp(
					1.0f - (dist / FromLegacyUnits(cfg.LightningShatterRadius())),
					0.15f,
					1.0f);
				const float damage = std::min(
					budget * cfg.LightningChargeToDamage() * falloff * DamageScale(faction),
					cfg.LightningMaxDamage() * DamageScale(faction));
				if (damage > 0.5f) {
					Kinetics::ApplyDamage(victim, damage);
				}
				if (faction == HitFaction::kEnemy) {
					ApplyPayloads(a_caster, a_orb, victim);
					if (TriggersAllowed(faction)) {
						Triggers::ReportImpact();
					}
				}
				++hits;
				if (hits >= 6) {
					break;
				}
			}
			a_orb.charge *= (1.0f - share);
		}

		void Break(Orb& a_orb, RE::Actor* a_caster, bool a_kineticSpent)
		{
			const auto& cfg = Config::Get();
			StopLoop(a_orb);
			EnqueueHydraHeads(a_orb, a_caster);
			EnqueueClusterBombHeads(a_orb, a_caster);
			EnqueueForkingHeads(a_orb, a_caster, Forking::Condition::Impact);
			EnqueueSplitterHeads(a_orb, a_caster, Splitter::Condition::Impact);
			DropTwine(a_orb);
			if (a_orb.chargeBody.gravityMatrix || GravityMatrix::Active() || GravityMatrix::Armed()) {
				(void)GravityMatrix::OpenField(
					a_caster,
					a_orb.pos,
					a_orb.chargeBody.arcane,
					a_orb.chargeBody.potential + a_orb.charge,
					GravityMatrix::Condition::Impact,
					a_orb.chargeBody.material,
					false,
					a_orb.chargeBody.gravityVolley);
			}
			if (a_orb.chargeBody.energyLeach || EnergyLeach::Live()) {
				(void)EnergyLeach::HarvestAt(
					a_caster,
					a_orb.pos,
					0.0f,
					a_orb.chargeBody.arcane + a_orb.charge,
					&a_orb.chargeBody);
			}
			if (a_orb.chargeBody.devouringChaos || DevouringChaos::Active() || DevouringChaos::Armed()) {
				(void)DevouringChaos::OpenField(
					a_caster,
					a_orb.pos,
					a_orb.chargeBody.arcane,
					a_orb.chargeBody.potential + a_orb.charge,
					DevouringChaos::Condition::Impact,
					a_orb.chargeBody.material,
					false);
			}

			const float durFrac =
				(a_orb.chargeBody.maxDurability > 0.0f) ?
					(a_orb.chargeBody.durability / a_orb.chargeBody.maxDurability) :
					0.0f;
			if (durFrac <= 0.35f) {
				ShatterPulse(a_orb, a_caster);
			}

			const float potential = a_orb.chargeBody.potential + a_orb.charge +
			                        (a_kineticSpent ? 0.0f : Kinetic(a_orb));
			const float arcane = a_orb.chargeBody.arcane * cfg.LightningBreakArcaneShare();
			if (!Groundburst::TryBurst(
					a_caster, a_orb.pos, &a_orb.chargeBody, potential, true)) {
				Construct::Dump(a_caster, a_orb.pos, arcane, potential);
			}

			if (cfg.LightningLingeringField() > 0.0f && a_caster) {
				if (auto* spell = a_orb.spell ?
				                  RE::TESForm::LookupByID<RE::SpellItem>(a_orb.spell) :
				                  nullptr) {
					std::vector<RE::SpellItem*> payloads;
					for (const auto id : a_orb.payloads) {
						if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
							payloads.push_back(payload);
						}
					}
					(void)Field::AtPoint(
						a_caster,
						spell,
						a_orb.pos,
						1,
						payloads.empty() ? nullptr : &payloads,
						cfg.LightningLingeringField());
				}
			}

			a_orb.chargeBody = {};
			a_orb.charge = 0.0f;
			Audio::Play("lightning_collapse", a_orb.pos, false);
		}

		void Hurt(
			Orb&                a_orb,
			RE::Actor*          a_caster,
			RE::Actor*          a_victim,
			float               a_energy,
			float               a_chargeDump,
			bool                a_arc,
			bool                a_sfx = true)
		{
			const auto& cfg = Config::Get();
			const auto  faction = FactionOf(a_caster, a_victim);
			const auto  mat = BoltMat(a_orb);
			const float inst = Overheat::Fraction();
			float        scale = DamageScale(faction);
			if (a_orb.hydraGen && faction != HitFaction::kEnemy) {
				scale = std::min(scale, Hydra::FriendlyScale(a_caster, a_victim));
			}
			if (a_orb.clusterBombGen && faction != HitFaction::kEnemy) {
				scale = std::min(scale, ClusterBomb::FriendlyScale(a_caster, a_victim));
			}
			if (a_orb.forkingGen && faction != HitFaction::kEnemy) {
				scale = std::min(scale, Forking::FriendlyScale(a_caster, a_victim));
			}
			if (a_orb.splitterGen && faction != HitFaction::kEnemy) {
				scale = std::min(scale, Splitter::FriendlyScale(a_caster, a_victim));
			}
			float damage = std::min(
				((a_energy * cfg.LightningEnergyToDamage()) +
				 (a_chargeDump * cfg.LightningChargeToDamage())) *
					scale,
				cfg.LightningMaxDamage() * scale);
			if (a_arc) {
				damage *= ArcPath::DamageMul(mat, inst);
			}
			if (a_orb.chargeBody.piercing) {
				damage = Piercing::ScaleDamage(a_caster, a_victim, damage);
			}
			if (!a_arc && a_orb.twineId) {
				damage *= Twining::Resonance(a_orb.twineId);
			}

			if (damage > 0.5f) {
				// Wound already applies the material's health and EM portions.
				if (a_arc) MaterialFx::Wound(a_victim, damage, mat);
				else Kinetics::ApplyDamage(a_victim, damage);
			}

			if (faction == HitFaction::kEnemy) {
				ApplyPayloads(a_caster, a_orb, a_victim);
			}

			float shoveMul = ShoveScale(faction);
			if (a_arc) {
				shoveMul *= ArcPath::ShoveMul(mat);
			}
			const float shove = std::clamp(
				(a_energy + a_chargeDump) * cfg.LightningEnergyToShove() * shoveMul,
				0.5f,
				20.0f);
			if (shove > 0.5f) {
				(void)Motion::Shove(a_caster, a_victim, shove);
				if (faction == HitFaction::kEnemy &&
				    (a_energy + a_chargeDump) >= cfg.LightningKnockdownImpulse()) {
					(void)Motion::Limp(a_victim);
				}
				if (faction == HitFaction::kEnemy) {
					Kinetics::Track(a_victim, a_caster);
				}
			}

			if (TriggersAllowed(faction)) {
				Triggers::ReportImpact();
			}
			if (a_sfx) {
				Audio::Play(a_arc ? "lightning_arc" : "lightning_hit", a_orb.pos, false);
			}

			if (a_arc && faction == HitFaction::kEnemy) {
				EnqueueHydraHeads(a_orb, a_caster);
				EnqueueClusterBombHeads(a_orb, a_caster);
				EnqueueForkingHeads(a_orb, a_caster, Forking::Condition::Impact);
			EnqueueSplitterHeads(a_orb, a_caster, Splitter::Condition::Impact);
			}

			const float stress = (a_arc ? cfg.LightningArcStress() : cfg.LightningImpactStress()) *
			                     ((faction == HitFaction::kEnemy) ? 1.0f : 0.25f);
			if (stress > 0.0f) {
				(void)Construct::Stress(a_orb.chargeBody, stress);
			}

			MakeImmune(a_orb, a_victim->GetFormID(), cfg.LightningHitCooldown());
			if (a_orb.chargeBody.seeking) {
				Seeking::OnHit(a_orb.seek, a_victim);
			}
			if (!a_arc && a_orb.twineId) {
				Twining::OnHit(a_orb.twineId, a_victim->GetPosition());
			}
		}

		void ChainJump(Orb& a_orb, RE::Actor* a_caster,float seconds)
		{
			auto* a_from=RE::TESForm::LookupByID<RE::Actor>(a_orb.relay);
			a_orb.relay=0;
			auto& lead=a_orb.leader;
			if (!a_caster || !a_from || a_from->parentCell!=a_caster->parentCell || a_orb.chainLeft == 0) {
				lead={};return;
			}

			const auto& cfg = Config::Get();
			auto* exclude = cfg.LightningHurtsCaster() ? nullptr : a_caster;
			auto ignore = IgnoreOf(a_orb);
			ignore.push_back(a_from->GetFormID());
			const float reach = a_orb.arcRange * 0.75f * ArcPath::HopMul(BoltMat(a_orb));
			const auto from = ChestOf(a_from);
			auto* next = lead.tip.target ? RE::TESForm::LookupByID<RE::Actor>(lead.tip.target) :
				ArcPath::SelectTarget(a_caster, from, reach, exclude, &ignore);
			if(lead.tip.target && (!next || next->IsDead() || IsImmune(a_orb,lead.tip.target) ||
				!ArcsAllowed(FactionOf(a_caster,next)))) {lead={};return;}
			if (!next || !ArcsAllowed(FactionOf(a_caster, next))) {
				next = nullptr;
			}
			if (!next) {
				const auto nearby = Targeting::ActorsNearPoint(
					a_caster, from, reach, exclude);
				float best = reach;
				for (auto* victim : nearby) {
					if (!victim || victim == a_from || victim->IsDead() ||
					    IsImmune(a_orb, victim->GetFormID())) {
						continue;
					}
					if (FactionOf(a_caster, victim) != HitFaction::kEnemy) {
						continue;
					}
					const float dist = victim->GetPosition().GetDistance(from);
					if (dist < best) {
						best = dist;
						next = victim;
					}
				}
			}
			if (!next) {
				return;
			}

			const float dump = a_orb.charge * std::clamp(cfg.LightningChainShare(), 0.f, 1.f);
			if(!(dump>0)) {lead={};return;}
			if(!AstralFire::GrowOrb(lead,a_caster,next,from,reach,seconds,BoltMat(a_orb),.85f)) {
				if(lead.tip.target) a_orb.relay=a_from->GetFormID();
				return;
			}
			--a_orb.chainLeft;
			a_orb.charge -= dump;
			const float dist = next->GetPosition().GetDistance(from);
			const float falloff = std::clamp(1.0f - (dist / a_orb.arcRange), 0.2f, 1.0f);
			Hurt(
				a_orb,
				a_caster,
				next,
				0.0f,
				dump * cfg.LightningArcDamage() * falloff,
				true);
			if(a_orb.chainLeft) a_orb.relay=next->GetFormID();
		}

		void Strike(Orb& a_orb, RE::Actor* a_caster, RE::Actor* a_victim)
		{
			const auto& cfg = Config::Get();
			const float dump = a_orb.charge * cfg.LightningImpactChargeShare();
			a_orb.charge -= dump;
			Hurt(a_orb, a_caster, a_victim, Kinetic(a_orb), dump, false);
		}

		[[nodiscard]] RE::Actor* PickArcTarget(Orb& a_orb, RE::Actor* a_caster)
		{
			if (a_orb.chargeBody.seeking) {
				if (auto* locked = Seeking::LockActor(a_orb.seek)) {
					if (!IsImmune(a_orb, locked->GetFormID()) &&
					    FactionOf(a_caster, locked) == HitFaction::kEnemy) {
						const float dist = locked->GetPosition().GetDistance(a_orb.pos);
						if (dist <= a_orb.arcRange) {
							return locked;
						}
					}
				}
			}
			const auto& cfg = Config::Get();
			auto* exclude = cfg.LightningHurtsCaster() ? nullptr : a_caster;
			const auto ignore = IgnoreOf(a_orb);
			if (auto* wet = ArcPath::SelectTarget(
					a_caster, a_orb.pos, a_orb.arcRange, exclude, &ignore)) {
				if (!IsImmune(a_orb, wet->GetFormID()) && ArcsAllowed(FactionOf(a_caster, wet))) {
					return wet;
				}
			}
			const auto nearby = Targeting::ActorsNearPoint(
				a_caster,
				a_orb.pos,
				a_orb.arcRange,
				exclude);

			RE::Actor* enemy = nullptr;
			RE::Actor* conductor = nullptr;
			float      enemyDist = a_orb.arcRange;
			float      condDist = a_orb.arcRange;

			for (auto* victim : nearby) {
				if (!victim || victim->IsDead() || IsImmune(a_orb, victim->GetFormID())) {
					continue;
				}
				const auto faction = FactionOf(a_caster, victim);
				if (!ArcsAllowed(faction)) {
					continue;
				}
				const float dist = victim->GetPosition().GetDistance(a_orb.pos);
				if (faction == HitFaction::kEnemy && dist < enemyDist) {
					enemyDist = dist;
					enemy = victim;
				} else if (faction != HitFaction::kEnemy && dist < condDist) {
					condDist = dist;
					conductor = victim;
				}
			}
			return enemy ? enemy : conductor;
		}

		void ArcTick(Orb& a_orb, RE::Actor* a_caster,float seconds=0)
		{
			auto& leader=a_orb.leader;
			auto* victim=seconds>0 && leader.tip.target ?
				RE::TESForm::LookupByID<RE::Actor>(leader.tip.target) : PickArcTarget(a_orb, a_caster);
			if(!victim || victim->IsDead() || IsImmune(a_orb,victim->GetFormID()) ||
				(!ArcsAllowed(FactionOf(a_caster,victim)) && FactionOf(a_caster,victim)!=HitFaction::kEnemy)) {
				leader={};return;
			}
			const auto& cfg = Config::Get();
			const float dist = victim->GetPosition().GetDistance(a_orb.pos);
			const float falloff = std::clamp(1.0f - (dist / a_orb.arcRange), 0.15f, 1.0f);
			const float dump = a_orb.charge * std::clamp(cfg.LightningArcTransfer(), 0.f, 1.f);
			if(!(dump>0)) {leader={};return;}
			const auto intensity=.85f+.4f*std::clamp(a_orb.charge/std::max(1.f,a_orb.chargeCap),0.f,1.f);
			if(!AstralFire::GrowOrb(leader,a_caster,victim,a_orb.pos,a_orb.arcRange,seconds,BoltMat(a_orb),intensity)) return;
			a_orb.charge -= dump;
			Hurt(a_orb, a_caster, victim, 0.0f, dump * cfg.LightningArcDamage() * falloff, true);

			if (FactionOf(a_caster, victim) == HitFaction::kEnemy) {
				a_orb.chainLeft = (a_orb.flavor == Flavor::kStorm) ? 3u : 1u;
				a_orb.relay=victim->GetFormID();
			}
		}

		struct Burst {
			WeaveGrowth::Leader leader{};
			unsigned cell{},target{};
			float range{},share{},intensity{},ttl{1.5f};
			bool emp{};
			Orb snapshot{};
		};
		std::vector<Burst> bursts;
		unsigned nextBurst{};
		constexpr std::size_t maxBursts=24;

		void AdvanceBursts(float seconds)
		{
			auto pending=std::move(bursts);
			bursts.clear();
			for(auto& b:pending) {
				auto& src=b.snapshot;
				auto* caster=RE::TESForm::LookupByID<RE::Actor>(src.caster);
				auto* victim=RE::TESForm::LookupByID<RE::Actor>(b.target);
				if(!caster || !caster->parentCell || caster->parentCell->GetFormID()!=b.cell ||
					caster->IsDead() || !victim || victim->IsDead() || (b.ttl-=seconds)<=0) continue;
				const auto faction=FactionOf(caster,victim);
				if(!ArcsAllowed(faction) && faction!=HitFaction::kEnemy) continue;
				if(!AstralFire::GrowOrb(b.leader,caster,victim,src.pos,b.range,seconds,BoltMat(src),b.intensity)) {
					if(b.leader.tip.target && bursts.size()<maxBursts) bursts.push_back(std::move(b));
					continue;
				}
				const auto live=std::find_if(g_orbs.begin(),g_orbs.end(),[&](const Orb& o){
					return o.burstId==src.burstId && o.caster==src.caster;
				});
				const float dist=victim->GetPosition().GetDistance(src.pos);
				Hurt(live==g_orbs.end() ? src:*live,caster,victim,0.f,
					b.share*std::clamp(1.f-dist/b.range,.15f,1.f),true,false);
				if(b.emp && faction==HitFaction::kEnemy) (void)Motion::Limp(victim);
			}
		}

		void RadialBurst(Orb& a_orb, RE::Actor* a_caster, float a_radius, float a_share, bool a_emp)
		{
			const auto& cfg = Config::Get();
			if (!a_caster || !a_caster->parentCell || a_radius <= 0.0f || bursts.size()>=maxBursts) {
				return;
			}
			const float budget = a_orb.charge * std::clamp(a_share, 0.0f, 1.0f);
			if (!(budget > 0)) return;
			std::vector<RE::Actor*> reached;

			const auto nearby = Targeting::ActorsNearPoint(
				a_caster,
				a_orb.pos,
				a_radius,
				cfg.LightningHurtsCaster() ? nullptr : a_caster);

			for (auto* victim : nearby) {
				if (!victim || victim->IsDead()) {
					continue;
				}
				const auto faction = FactionOf(a_caster, victim);
				if (!ArcsAllowed(faction) && faction != HitFaction::kEnemy) {
					continue;
				}
				auto aim=ChestOf(victim);
				if(!AstralFire::SurfacePoint(victim,a_orb.pos,aim) || aim.GetDistance(a_orb.pos)>a_radius) continue;
				reached.push_back(victim);
				if(reached.size()+bursts.size()>=maxBursts) break;
			}
			if (reached.empty()) return;
			const float intensity=.85f+.4f*std::clamp(a_orb.charge/std::max(a_orb.chargeCap,1.f),0.f,1.f);
			a_orb.charge-=budget;
			if(!a_orb.burstId) a_orb.burstId=++nextBurst;
			for(auto* victim:reached) {
				auto& b=bursts.emplace_back();
				b.cell=a_caster->parentCell->GetFormID();
				b.target=victim->GetFormID();
				b.emp=a_emp;
				b.range=a_radius;
				b.share=budget/static_cast<float>(reached.size());
				b.intensity=intensity;
				// Detached arcs keep their payload and faction modifiers, never
				// a second pool of construct energy to spawn more projectiles.
				auto& src=b.snapshot;
				src.burstId=a_orb.burstId;
				src.caster=a_orb.caster;
				src.pos=a_orb.pos;
				src.spell=a_orb.spell;
				src.payloads=a_orb.payloads;
				src.chargeBody.material=BoltMat(a_orb);
				src.chargeBody.piercing=a_orb.chargeBody.piercing;
				src.hydraGen=a_orb.hydraGen;
				src.clusterBombGen=a_orb.clusterBombGen;
				src.forkingGen=a_orb.forkingGen;
				src.splitterGen=a_orb.splitterGen;
				src.hydraGrew=src.clusterBombGrew=src.forkingGrew=src.splitterGrew=true;
			}
			Audio::Play(a_emp ? "lightning_collapse" : "lightning_arc", a_orb.pos, false);
		}

		void MagnetTick(Orb& a_orb, RE::Actor* a_caster, float a_seconds)
		{
			const auto& cfg = Config::Get();
			if (FromLegacyUnits(cfg.LightningPullRange()) <= 0.0f || cfg.LightningPullForce() <= 0.0f) {
				return;
			}

			const auto nearby = Targeting::ActorsNearPoint(
				a_caster,
				a_orb.pos,
				FromLegacyUnits(cfg.LightningPullRange()),
				a_caster);

			for (auto* victim : nearby) {
				if (!victim || victim->IsDead()) {
					continue;
				}
				const auto faction = FactionOf(a_caster, victim);
				if (faction == HitFaction::kFriendly || faction == HitFaction::kCaster) {
					continue;
				}
				auto toOrb = a_orb.pos - victim->GetPosition();
				const float dist = toOrb.Unitize();
				if (dist <= 1.0f) {
					continue;
				}
				const float pull = cfg.LightningPullForce() * a_seconds *
				                   std::clamp(1.0f - (dist / FromLegacyUnits(cfg.LightningPullRange())), 0.2f, 1.0f);
				(void)Motion::Push(victim, toOrb * pull);
				AddCharge(a_orb, cfg.LightningPullPotential() * a_seconds);
				Construct::AddPotential(a_orb.chargeBody, cfg.LightningPullPotential() * a_seconds);
			}
		}

		void OrbitTick(Orb& a_orb, RE::Actor* a_caster, float a_seconds)
		{
			const auto& cfg = Config::Get();
			a_orb.phase += cfg.LightningOrbitRate() * a_seconds;
			auto origin = a_caster->GetPosition();
			origin.z += FromLegacyUnits(cfg.LightningLaunchHeight());
			a_orb.pos = origin + RE::NiPoint3{
				std::cos(a_orb.phase) * FromLegacyUnits(cfg.LightningOrbitRadius()),
				std::sin(a_orb.phase) * FromLegacyUnits(cfg.LightningOrbitRadius()),
				0.0f
			};
			a_orb.speed = cfg.LightningOrbitRate() * FromLegacyUnits(cfg.LightningOrbitRadius());
			a_orb.dir = RE::NiPoint3{ -std::sin(a_orb.phase), std::cos(a_orb.phase), 0.0f };
		}

		[[nodiscard]] bool Ricochet(Orb& a_orb, RE::Actor* a_caster, RE::Actor* a_victim)
		{
			(void)a_caster;
			const auto& cfg = Config::Get();
			auto        normal = a_orb.pos - a_victim->GetPosition();
			normal.z *= 0.35f;
			if (normal.Unitize() <= 0.0f) {
				normal = { -a_orb.dir.x, -a_orb.dir.y, 0.2f };
				(void)normal.Unitize();
			}

			const float dot = a_orb.dir.Dot(normal);
			a_orb.dir = a_orb.dir - (normal * (2.0f * dot));
			if (a_orb.dir.Unitize() <= 0.0f) {
				return false;
			}

			a_orb.speed *= std::clamp(cfg.LightningRestitution(), 0.0f, 1.0f);
			if (a_orb.ricochetsLeft == 0) {
				return false;
			}
			--a_orb.ricochetsLeft;
			return true;
		}

		void Wander(Orb& a_orb, RE::Actor* a_caster, float a_seconds)
		{
			const auto& cfg = Config::Get();
			a_orb.wander += cfg.LightningWanderRate() * a_seconds;
			a_orb.bob += cfg.LightningBobRate() * a_seconds;

			RE::NiPoint3 seek = a_orb.dir;
			if (auto* prey = PickArcTarget(a_orb, a_caster)) {
				auto wanted = prey->GetPosition() - a_orb.pos;
				wanted.z += FromLegacyUnits(cfg.LightningLaunchHeight()) * 0.2f;
				if (wanted.Unitize() > 0.0f) {
					seek = wanted;
				}
			}

			RE::NiPoint3 right{ -a_orb.dir.y, a_orb.dir.x, 0.0f };
			if (right.Unitize() <= 0.0f) {
				right = { 1.0f, 0.0f, 0.0f };
			}
			const auto wander = right * std::sin(a_orb.wander);
			auto       wanted = seek + (wander * cfg.LightningWanderAmp());
			if (wanted.Unitize() <= 0.0f) {
				wanted = a_orb.dir;
			}

			const float turn = std::clamp(cfg.LightningDriftTurn() * a_seconds, 0.0f, 1.0f);
			auto        blended = a_orb.dir + ((wanted - a_orb.dir) * turn);
			if (blended.Unitize() > 0.0f) {
				a_orb.dir = blended;
			}

			a_orb.pos = a_orb.pos + (a_orb.dir * (a_orb.speed * a_seconds));
			a_orb.pos.z += std::sin(a_orb.bob) * FromLegacyUnits(cfg.LightningBobAmp()) * a_seconds;
		}

		Orb MakeOrb(
			RE::Actor*                         a_caster,
			RE::SpellItem*                     a_spell,
			Flavor                             a_flavor,
			float                              a_share,
			float                              a_emitters,
			const RE::NiPoint3&                a_origin,
			const RE::NiPoint3&                a_dir,
			const std::vector<RE::SpellItem*>* a_payloads)
		{
			const auto& cfg = Config::Get();
			const float fatten = std::sqrt(std::max(1.0f, a_emitters));

			Orb orb;
			orb.caster = a_caster->GetFormID();
			orb.spell = a_spell->GetFormID();
			orb.flavor = a_flavor;
			orb.pos = a_origin;
			orb.center = a_origin;
			orb.spawnZ = a_origin.z;
			orb.dir = a_dir;
			orb.mass = cfg.LightningMass() * fatten;
			orb.radius = FromLegacyUnits(cfg.LightningRadius()) * fatten;
			orb.remaining = cfg.FormLifeSeconds(a_spell);
			orb.chargeCap = cfg.LightningChargeCap() * fatten;
			orb.charge = std::min(cfg.LightningBaseCharge() * fatten, orb.chargeCap);
			orb.arcRange = FromLegacyUnits(cfg.LightningArcRange()) * fatten;
			orb.arcWait = cfg.LightningArcCooldown() * 0.25f;
			orb.chargeBody = Construct::Make(a_share, orb.mass);
			if (orb.chargeBody.hydra || Hydra::Active()) {
				orb.hydraGen = 1;
			}
			if (orb.chargeBody.clusterBomb || ClusterBomb::Active()) {
				orb.clusterBombGen = 1;
			}
			if (orb.chargeBody.forking || Forking::Active()) {
				orb.forkingGen = 1;
			}
			if (orb.chargeBody.splitter || Splitter::Active()) {
				orb.splitterGen = 1;
			}
			if (orb.chargeBody.seeking || Seeking::Wanted()) {
				orb.chargeBody.seeking = true;
				orb.chargeBody.seekTurnMul = Seeking::TurnMulNow();
				orb.seek.turnMul = orb.chargeBody.seekTurnMul;
			}
			if (orb.chargeBody.piercing || Piercing::Active()) {
				orb.chargeBody.piercing = true;
			}
			orb.speed = FromLegacyUnits(cfg.LightningDriftSpeed());

			switch (a_flavor) {
			case Flavor::kStatic:
				orb.speed = FromLegacyUnits(cfg.LightningStaticSpeed());
				orb.charge = std::min(orb.charge * 1.6f, orb.chargeCap);
				orb.mass *= 1.25f;
				orb.arcRange *= 1.25f;
				break;
			case Flavor::kKinetic:
				orb.speed = FromLegacyUnits(cfg.LightningKineticSpeed());
				orb.charge *= 0.55f;
				orb.ricochetsLeft = cfg.LightningRicochets();
				orb.remaining = std::min(orb.remaining, 6.0f);
				break;
			case Flavor::kStorm:
				orb.speed = FromLegacyUnits(cfg.LightningDriftSpeed()) * 1.15f;
				orb.arcWait *= 0.55f;
				orb.arcRange *= 1.15f;
				break;
			case Flavor::kMagnet:
				orb.speed = FromLegacyUnits(cfg.LightningDriftSpeed()) * 0.75f;
				orb.mass *= 1.15f;
				break;
			case Flavor::kMaw:
				orb.speed = FromLegacyUnits(cfg.LightningDriftSpeed()) * 1.4f;
				orb.charge *= 1.25f;
				break;
			case Flavor::kOrbit:
				orb.speed = 0.0f;
				break;
			default:
				break;
			}

			orb.remaining += Spirally::ExtraLife();
			if (a_payloads) {
				for (auto* payload : *a_payloads) {
					if (payload && payload != a_spell) {
						orb.payloads.push_back(payload->GetFormID());
					}
				}
			}
			orb.travel = Travel::ReadMotion(a_spell, a_payloads);
			if (orb.travel.spirally) {
				orb.chargeBody.spirally = true;
			}
			if (a_flavor != Flavor::kOrbit &&
			    a_flavor != Flavor::kStatic &&
			    (orb.chargeBody.grenade || LobbingGrenade::Active())) {
				(void)LobbingGrenade::Launch(orb.dir, orb.speed, orb.grenade, false);
			}
			return orb;
		}

		[[nodiscard]] RE::TESFormID HazardFor(RE::SpellItem* a_spell)
		{
			static std::unordered_map<RE::TESFormID, RE::TESFormID> cache;
			if (!a_spell) {
				return 0;
			}
			const auto key = a_spell->GetFormID();
			if (const auto it = cache.find(key); it != cache.end()) {
				return it->second;
			}

			RE::TESFormID resolved = 0;
			for (const auto& form : Config::Get().Forms()) {
				if (form.hazardEditorID.empty()) {
					continue;
				}
				auto* candidate = SFCF::Forms::ByEditorID(form.spellEditorID);
				if (!candidate || candidate->GetFormID() != key) {
					continue;
				}
				if (auto* hazard = SFCF::Forms::ByEditorID(form.hazardEditorID)) {
					resolved = hazard->GetFormID();
				} else {
					REX::WARN(
						"[LightningOrb] '{}' names hazard '{}', which is not in the load order.",
						form.displayName,
						form.hazardEditorID);
				}
				break;
			}
			cache.emplace(key, resolved);
			return resolved;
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
		if (!cfg.LightningEnabled()) {
			return false;
		}

		auto                flavor = FlavorOf(a_spell);
		if (Orbit::Wanted() && flavor != Flavor::kOrbit) {
			flavor = Flavor::kOrbit;
		}
		const std::uint32_t emitters = std::max<std::uint32_t>(1, a_projectiles);
		const bool          twine = Twining::Active();
		const std::uint32_t need = twine ? 2u : 1u;

		while (g_orbs.size() + need > cfg.LightningMaxLive()) {
			if (g_orbs.empty()) {
				break;
			}
			auto* oldest = g_orbs.front().caster ?
			               RE::TESForm::LookupByID<RE::Actor>(g_orbs.front().caster) :
			               nullptr;
			Break(g_orbs.front(), oldest, false);
			g_orbs.erase(g_orbs.begin());
		}

		const float paid = Construct::LastCost();
		auto        origin = a_caster->GetPosition();
		origin.z += FromLegacyUnits(cfg.LightningLaunchHeight());
		origin = Muzzle::From(a_caster, origin);
		origin = origin + (AimFrom(a_caster, origin) * (FromLegacyUnits(cfg.LightningRadius()) * 1.4f));
		const auto heading = AimFrom(a_caster, origin);

		auto launch = [&](float a_share) {
			auto orb = MakeOrb(
				a_caster,
				a_spell,
				flavor,
				paid * a_share,
				static_cast<float>(emitters),
				origin,
				heading,
				a_payloads);
			orb.mass *= a_share;
			orb.charge *= a_share;
			orb.chargeCap *= a_share;
			return orb;
		};

		if (twine) {
			const float shareA = Twining::ShareA();
			auto        orbA = launch(shareA);
			auto        orbB = launch(1.0f - shareA);
			orbA.twineId = Twining::AllocId();
			orbB.twineId = Twining::AllocId();
			const float pe =
				std::max(orbA.chargeBody.potential, orbB.chargeBody.potential) *
				static_cast<float>(emitters);
			orbA.chargeBody.potential = pe * shareA;
			orbB.chargeBody.potential = pe * (1.0f - shareA);
			Twining::Bind(
				orbA.twineId,
				orbB.twineId,
				origin,
				heading,
				std::sqrt(static_cast<float>(emitters)));
			orbA.loopSound = Audio::Play("lightning_loop", orbA.pos, true);
			orbB.loopSound = Audio::Play("lightning_loop", orbB.pos, true);
			g_orbs.push_back(std::move(orbA));
			g_orbs.push_back(std::move(orbB));
		} else {
			auto orb = launch(1.0f);
			orb.loopSound = Audio::Play("lightning_loop", orb.pos, true);
			g_orbs.push_back(std::move(orb));
		}

		Audio::Play("lightning_spawn", origin, false);

		if (const auto hazard = HazardFor(a_spell)) {
			(void)VmBridge::PlaceHazardAt(hazard, a_caster, origin);
		}
		Construct::Spawn(a_caster, cfg.LightningLifetime());

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[LightningOrb] ball from '{}' flavor {} x{}",
				a_spell->GetFullName(),
				static_cast<int>(flavor),
				emitters);
		}
		return true;
	}

	void Update(float a_seconds)
	{
		if(a_seconds>0 && !bursts.empty()) AdvanceBursts(a_seconds);
		if (g_orbs.empty() || a_seconds <= 0.0f) {
			return;
		}

		const auto& cfg = Config::Get();
		float       tickMax = 0.0f;
		const bool  sustaining = cfg.LightningSustainEssence() > 0.0f && IronSights();

		for (auto it = g_orbs.begin(); it != g_orbs.end();) {
			auto& orb = *it;

			auto* caster = orb.caster ? RE::TESForm::LookupByID<RE::Actor>(orb.caster) : nullptr;
			if (!caster) {
				Break(orb, nullptr, false);
				it = g_orbs.erase(it);
				continue;
			}

			orb.age += a_seconds;
			orb.arcWait -= a_seconds;
			for (auto& entry : orb.immune) {
				entry.remaining -= a_seconds;
			}

			if (orb.forkingGen) {
				Forking::Condition cond = Forking::Condition::Timer;
				if (Forking::PickMidair(orb.age, orb.forkingGen, caster, orb.pos, cond)) {
					EnqueueForkingHeads(orb, caster, cond);
					if (orb.forkingGrew) {
						StopLoop(orb);
						DropTwine(orb);
						orb.chargeBody = {};
						it = g_orbs.erase(it);
						continue;
					}
				}
			}
			if (orb.splitterGen) {
				Splitter::Condition cond = Splitter::Condition::Distance;
				if (Splitter::PickMidair(
						orb.age, orb.splitterGen, caster, orb.pos, orb.age * orb.speed, cond)) {
					EnqueueSplitterHeads(orb, caster, cond);
					if (orb.splitterGrew) {
						StopLoop(orb);
						DropTwine(orb);
						orb.chargeBody = {};
						it = g_orbs.erase(it);
						continue;
					}
				}
			}

			const bool twined = orb.twineId != 0;
			const bool twineLeader = twined && Twining::IsLeader(orb.twineId);

			if (sustaining && (!twined || twineLeader)) {
				const float bill = cfg.LightningSustainEssence() * a_seconds;
				if (Essence::Get(caster) >= bill) {
					Essence::Drain(caster, bill);
					AddCharge(orb, cfg.LightningSustainCharge() * a_seconds);
				}
			}

			orb.remaining -= a_seconds;
			Construct::TickLife(orb.chargeBody, a_seconds, std::max(orb.remaining, 0.0f));

			AddCharge(orb, orb.speed * cfg.LightningMotionCharge() * a_seconds);

			const auto nearbyConductors = Targeting::ActorsNearPoint(
				caster,
				orb.pos,
				orb.arcRange,
				caster);
			for (auto* body : nearbyConductors) {
				if (!body || body->IsDead()) {
					continue;
				}
				const auto faction = FactionOf(caster, body);
				if (faction == HitFaction::kFriendly || faction == HitFaction::kCaster) {
					continue;
				}
				AddCharge(orb, cfg.LightningConductorCharge() * a_seconds);
			}

			if (orb.charge >= orb.chargeCap * cfg.LightningStability() && !orb.overloadFired) {
				orb.overloadFired = true;
				RadialBurst(orb, caster, FromLegacyUnits(cfg.LightningOverloadRadius()), 0.85f, false);
				(void)Construct::Stress(orb.chargeBody, cfg.LightningImpactStress() * 2.0f);
			}

			if (orb.flavor == Flavor::kMaw &&
			    !orb.empFired &&
			    orb.age >= cfg.LightningEmpTime()) {
				orb.empFired = true;
				(void)Construct::Stress(orb.chargeBody, cfg.LightningEmpDurability());
				RadialBurst(orb, caster, FromLegacyUnits(cfg.LightningEmpRadius()), 0.55f, true);
			}

			if (orb.remaining <= 0.0f || !Construct::Alive(orb.chargeBody)) {
				Break(orb, caster, false);
				it = g_orbs.erase(it);
				continue;
			}

			if ((!twined || twineLeader) && orb.flavor == Flavor::kMagnet) {
				MagnetTick(orb, caster, a_seconds);
			}

			if ((!twined || twineLeader) &&
			    orb.flavor != Flavor::kOrbit &&
			    orb.flavor != Flavor::kStatic &&
			    !(orb.flavor == Flavor::kMaw && orb.age >= 1.1f) &&
			    LobbingGrenade::OwnsGravity(orb.grenade)) {
				if (LobbingGrenade::Tick(
						caster,
						orb.pos,
						orb.dir,
						orb.speed,
						a_seconds,
						orb.grenade)) {
					Break(orb, caster, false);
					it = g_orbs.erase(it);
					continue;
				}
			}

			auto from = orb.pos;
			if (twined && twineLeader) orb.pos = orb.center;
			bool relocated = false;
			const auto warp = [&]() {
				relocated = DimRift::Warp(orb.pos, orb.dir, orb.speed, orb.mass, a_seconds);
				return relocated;
			};
			if (twined) {
				if (twineLeader) {
					if (orb.flavor == Flavor::kOrbit) {
						OrbitTick(orb, caster, a_seconds);
					} else if (orb.flavor == Flavor::kMaw && orb.age >= 1.1f) {
						orb.speed = 0.0f;
						orb.bob += cfg.LightningBobRate() * a_seconds;
						orb.pos.z += std::sin(orb.bob) * FromLegacyUnits(cfg.LightningBobAmp()) * a_seconds;
					} else if (orb.flavor == Flavor::kKinetic) {
						orb.speed *= std::exp(-cfg.LightningDrag() * a_seconds);
						if (orb.chargeBody.seeking) {
							(void)Seeking::Tick(
								caster,
								orb.pos,
								orb.dir,
								orb.speed,
								a_seconds,
								orb.seek,
								&orb.chargeBody.arcane);
						}
						Travel::Overlay(
							caster,
							orb.pos,
							orb.dir,
							a_seconds,
							orb.mass,
							FromLegacyUnits(40.0f),
							&orb.chargeBody.arcane,
							orb.helix,
							orb.chargeBody.wild,
							orb.chargeBody.seeking,
							orb.travel);
						if (orb.chargeBody.spirally) {
							Travel::Spin(
								orb.dir,
								orb.helix,
								a_seconds,
								cfg.SpirallySpinRate(),
								cfg.SpirallyRadius(),
								Travel::ChargeMul(orb.chargeBody.arcane, orb.mass),
								&orb.chargeBody.arcane,
								orb.chargeBody.wild);
						}
						if (!warp()) {
							orb.pos = orb.pos + (orb.dir * (orb.speed * a_seconds));
						}
					} else {
						orb.speed *= std::exp(-cfg.LightningDrag() * a_seconds);
						if (orb.flavor == Flavor::kStatic) {
							orb.speed *= std::exp(-cfg.LightningStaticDrag() * a_seconds);
						}
						orb.speed = std::max(orb.speed, FromLegacyUnits(cfg.LightningDriftSpeed()) * 0.35f);
						if (orb.chargeBody.seeking) {
							(void)Seeking::Tick(
								caster,
								orb.pos,
								orb.dir,
								orb.speed,
								a_seconds,
								orb.seek,
								&orb.chargeBody.arcane);
						} else {
							Wander(orb, caster, a_seconds);
						}
						Travel::Overlay(
							caster,
							orb.pos,
							orb.dir,
							a_seconds,
							orb.mass,
							FromLegacyUnits(40.0f),
							&orb.chargeBody.arcane,
							orb.helix,
							orb.chargeBody.wild,
							orb.chargeBody.seeking,
							orb.travel);
						if (orb.chargeBody.spirally) {
							Travel::Spin(
								orb.dir,
								orb.helix,
								a_seconds,
								cfg.SpirallySpinRate(),
								cfg.SpirallyRadius(),
								Travel::ChargeMul(orb.chargeBody.arcane, orb.mass),
								&orb.chargeBody.arcane,
								orb.chargeBody.wild);
						}
						(void)warp();
					}
					orb.center = orb.pos;
				}
				const auto off = Twining::Tick(orb.twineId, orb.center, orb.dir, a_seconds);
				orb.pos = orb.center + off;
			} else if (orb.flavor == Flavor::kOrbit) {
				OrbitTick(orb, caster, a_seconds);
				(void)warp();
			} else if (orb.flavor == Flavor::kMaw && orb.age >= 1.1f) {
				orb.speed = 0.0f;
				orb.bob += cfg.LightningBobRate() * a_seconds;
				orb.pos.z += std::sin(orb.bob) * FromLegacyUnits(cfg.LightningBobAmp()) * a_seconds;
				(void)warp();
			} else if (orb.flavor == Flavor::kKinetic) {
				orb.speed *= std::exp(-cfg.LightningDrag() * a_seconds);
				if (orb.chargeBody.seeking) {
					(void)Seeking::Tick(
						caster,
						orb.pos,
						orb.dir,
						orb.speed,
						a_seconds,
						orb.seek,
						&orb.chargeBody.arcane);
				}
				if (orb.flavor != Flavor::kOrbit) {
					Travel::Overlay(
						caster,
						orb.pos,
						orb.dir,
						a_seconds,
						orb.mass,
						FromLegacyUnits(40.0f),
						&orb.chargeBody.arcane,
						orb.helix,
						orb.chargeBody.wild,
						orb.chargeBody.seeking,
						orb.travel);
				}
				if (orb.chargeBody.spirally) {
					(void)Spirally::Tick(
						caster,
						orb.pos,
						orb.dir,
						orb.speed,
						a_seconds,
						orb.helix,
						&orb.chargeBody.arcane,
						orb.mass,
						orb.chargeBody.wild);
				} else {
					orb.pos = orb.pos + (orb.dir * (orb.speed * a_seconds));
				}
				(void)warp();
			} else {
				orb.speed *= std::exp(-cfg.LightningDrag() * a_seconds);
				if (orb.flavor == Flavor::kStatic) {
					orb.speed *= std::exp(-cfg.LightningStaticDrag() * a_seconds);
				}
				orb.speed = std::max(orb.speed, FromLegacyUnits(cfg.LightningDriftSpeed()) * 0.35f);
				if (orb.chargeBody.seeking) {
					(void)Seeking::Tick(
						caster,
						orb.pos,
						orb.dir,
						orb.speed,
						a_seconds,
						orb.seek,
						&orb.chargeBody.arcane);
				} else {
					Wander(orb, caster, a_seconds);
				}
				if (orb.flavor != Flavor::kOrbit) {
					Travel::Overlay(
						caster,
						orb.pos,
						orb.dir,
						a_seconds,
						orb.mass,
						FromLegacyUnits(40.0f),
						&orb.chargeBody.arcane,
						orb.helix,
						orb.chargeBody.wild,
						orb.chargeBody.seeking,
						orb.travel);
				}
				if (orb.chargeBody.spirally && orb.flavor != Flavor::kOrbit) {
					(void)Spirally::Tick(
						caster,
						orb.pos,
						orb.dir,
						orb.speed,
						a_seconds,
						orb.helix,
						&orb.chargeBody.arcane,
						orb.mass,
						orb.chargeBody.wild);
				}
				(void)warp();
			}

			if (orb.loopSound) {
				Audio::Move(orb.loopSound, orb.pos);
			}

			if (relocated) from = orb.pos;
			const float stepped = from.GetDistance(orb.pos);
			tickMax = std::max(tickMax, stepped);

			if (LobbingGrenade::OwnsGravity(orb.grenade) &&
			    orb.flavor != Flavor::kOrbit &&
			    orb.flavor != Flavor::kStatic &&
			    !(orb.flavor == Flavor::kMaw && orb.age >= 1.1f)) {
				const float drop = LobbingGrenade::FloorDrop();
				if (orb.pos.z <= orb.spawnZ - drop) {
					if (!LobbingGrenade::OnHit(orb.dir, orb.speed, orb.grenade)) {
						orb.pos.z = orb.spawnZ - drop + 6.0f;
					} else {
						Break(orb, caster, false);
						it = g_orbs.erase(it);
						continue;
					}
				}
			}

			if (orb.speed > FromLegacyUnits(8.0f) || orb.flavor != Flavor::kKinetic) {
				const auto midpoint = from + ((orb.pos - from) * 0.5f);
				const auto nearby = Targeting::ActorsNearPoint(
					caster,
					midpoint,
					orb.radius + (stepped * 0.5f) + 2.5f,
					cfg.LightningHurtsCaster() ? nullptr : caster);

				RE::Actor* struck = nullptr;
				double first=2,stop=2;
				for(auto* victim:nearby) {
					if(!victim || victim->IsDead()) continue;
					if(victim!=caster) stop=std::min(stop,AstralFire::OrbContact(victim,from,orb.pos,orb.radius,true));
					if(IsImmune(orb,victim->GetFormID())) continue;
					const auto t=AstralFire::OrbContact(victim,from,orb.pos,orb.radius,false);
					if(t<first || (t==first && struck && victim->GetFormID()<struck->GetFormID())) {
						first=t;
						struck=victim;
					}
				}
				if(stop<=1 && stop<=first) {
					orb.pos=from+(orb.pos-from)*float(stop);
					ArcPath::Flash(orb.pos,BoltMat(orb),.25f);
					StopLoop(orb);
					DropTwine(orb);
					orb.chargeBody={};
					it=g_orbs.erase(it);
					continue;
				}

				if (struck) {
					orb.pos = from + ((orb.pos - from) * static_cast<float>(first));
					const auto faction = FactionOf(caster, struck);
					const bool allyGhost = orb.chargeBody.piercing && caster &&
						!Piercing::MayHitAlly(caster, struck);
					if (!allyGhost) {
						Strike(orb, caster, struck);
					}

					if (!allyGhost && !Construct::Alive(orb.chargeBody)) {
						it = g_orbs.erase(it);
						continue;
					}

					bool spent = true;
					if (orb.chargeBody.piercing) {
						const auto after = Piercing::ConsumeHit(
							caster,
							struck,
							orb.pierceHits,
							orb.speed,
							&orb.chargeBody.potential,
							orb.pos,
							orb.dir);
						spent = after == Piercing::After::Stop;
						if (after == Piercing::After::Ricochet) {
							spent = (orb.flavor == Flavor::kKinetic) ?
								!Ricochet(orb, caster, struck) :
								true;
						}
					} else if (faction != HitFaction::kEnemy) {
						spent = false;
					} else if (orb.flavor == Flavor::kKinetic && orb.ricochetsLeft > 0) {
						spent = !Ricochet(orb, caster, struck);
					}

					if (spent) {
						Break(orb, caster, true);
						it = g_orbs.erase(it);
						continue;
					}
				}
			}

			if (orb.arcWait <= 0.0f) {
				if(orb.relay) ChainJump(orb,caster,a_seconds);
				else ArcTick(orb, caster,a_seconds);
				if(!orb.relay && !orb.leader.tip.target) orb.arcWait = cfg.LightningArcCooldown();
				if (!Construct::Alive(orb.chargeBody)) {
					Break(orb, caster, false);
					it = g_orbs.erase(it);
					continue;
				}
			}

			++it;
		}

		g_tickTravel += tickMax;
	}

	std::size_t Count()
	{
		return g_orbs.size();
	}

	float TotalPotential()
	{
		float total = 0.0f;
		for (const auto& orb : g_orbs) {
			total += Stored(orb);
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
		for (auto& orb : g_orbs) {
			taken += Construct::TakePotential(orb.chargeBody, frac);
			taken += orb.charge * frac;
			orb.charge *= (1.0f - frac);
			const float bleed = Kinetic(orb) * frac;
			orb.speed *= std::sqrt(std::max(0.0f, 1.0f - frac));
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
		for (auto& orb : g_orbs) {
			auto* caster = orb.caster ? RE::TESForm::LookupByID<RE::Actor>(orb.caster) : nullptr;
			Break(orb, caster, false);
		}
		g_orbs.clear();
	}

	void Clear()
	{
		bursts.clear();
		for (auto& orb : g_orbs) {
			StopLoop(orb);
		}
		g_orbs.clear();
		g_tickTravel = 0.0f;
	}
}
