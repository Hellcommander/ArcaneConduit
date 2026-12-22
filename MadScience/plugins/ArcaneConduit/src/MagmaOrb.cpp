#include "MagmaOrb.h"
#include "WeaveSpatial.h"
#include "Muzzle.h"

#include "Audio.h"
#include "Config.h"
#include "Construct.h"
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
#include "Chamber.h"
#include "LobbingGrenade.h"
#include "LiveProjectile.h"
#include "Spirally.h"
#include "Twining.h"
#include "Travel.h"
#include "Field.h"
#include "Kinetics.h"
#include "Liquid.h"
#include "MaterialFx.h"
#include "Motion.h"
#include "Orbit.h"
#include "PlanetContext.h"
#include "SurfaceFlow.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VmBridge.h"
#include "VisualFx.h"

#include "EmitQueue.h"
#include "MaterialCatalog.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "Util/FormLookup.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ARC::MagmaOrb
{
	namespace
	{
		enum class Flavor : std::uint8_t
		{
			kVolcanic,
			kBasaltic,
			kPyroclastic,
			kSulfuric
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
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;

			RE::NiPoint3 pos;
			RE::NiPoint3 dir;
			float        spawnZ{ 0.0f };

			float mass{ 96.0f };
			float speed{ 0.0f };
			float radius{ 48.0f };
			float remaining{ 0.0f };
			float lifeScale{ 1.0f };
			float lifeSpan{ 0.0f };
			float age{ 0.0f };
			float travelled{ 0.0f };
			float dripWait{ 0.0f };
			float heatMul{ 1.0f };
			float poolMul{ 1.0f };
			float slagMul{ 1.0f };
			float novaMul{ 1.0f };
			float heatDOT{ 16.0f };
			// Pressurized interior: lava, liquid iron, and ember as three
			// distinct fluids (not a Composite mix). 1 = fully packed.
			float coreFill{ 1.0f };

			std::uint32_t hydraGen{ 0 };
			std::uint32_t clusterBombGen{ 0 };
			std::uint32_t forkingGen{ 0 };
			bool          forkingGrew{ false };
			std::uint32_t splitterGen{ 0 };
			bool          splitterGrew{ false };
			std::uint32_t pierceHits{ 0 };
			std::uint8_t  generation{ 0 };
			bool          cracked{ false };
			bool          slag{ false };
			std::uint32_t loopSound{ 0 };

			Flavor              flavor{ Flavor::kVolcanic };
			bool                homing{ false };
			bool                spin{ false };
			Construct::Charge   charge{};
			Seeking::Guidance   guide{};
			Spirally::Helix     helix{};
			LobbingGrenade::Fuse grenade{};
			RE::NiPoint3        center{};
			RE::TESFormID       twineId{ 0 };
			std::vector<Immune> immune;
		};

		std::vector<Orb> g_orbs;
		std::vector<Orb> g_pending;
		float            g_tickTravel{ 0.0f };
		RE::NiPoint3     g_lastImpact{};
		bool             g_haveImpact{ false };

		void RememberImpact(const RE::NiPoint3& a_pos)
		{
			g_lastImpact = a_pos;
			g_haveImpact = true;
		}

		[[nodiscard]] Flavor FlavorOf(RE::SpellItem* a_spell)
		{
			if (!a_spell) {
				return Flavor::kVolcanic;
			}
			if (a_spell->HasKeywordString(Targeting::kBounceKeyword)) {
				return Flavor::kBasaltic;
			}
			if (a_spell->HasKeywordString(Targeting::kClusterKeyword)) {
				return Flavor::kPyroclastic;
			}
			if (a_spell->HasKeywordString(Targeting::kFieldKeyword) ||
			    a_spell->HasKeywordString(Targeting::kWellKeyword)) {
				return Flavor::kSulfuric;
			}
			return Flavor::kVolcanic;
		}

		[[nodiscard]] float Kinetic(const Orb& a_orb)
		{
			return 0.5f * a_orb.mass * a_orb.speed * a_orb.speed;
		}

		[[nodiscard]] float Stored(const Orb& a_orb)
		{
			return a_orb.charge.potential + Kinetic(a_orb);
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
				return cfg.MagmaFriendlyDamage();
			case HitFaction::kCaster:
				return cfg.MagmaCasterDamage();
			default:
				return cfg.MagmaNeutralDamage();
			}
		}

		[[nodiscard]] float ShoveScale(HitFaction a_faction)
		{
			const auto& cfg = Config::Get();
			switch (a_faction) {
			case HitFaction::kEnemy:
				return 1.0f;
			case HitFaction::kFriendly:
				return cfg.MagmaFriendlyShove();
			case HitFaction::kCaster:
				return cfg.MagmaCasterShove();
			default:
				return cfg.MagmaNeutralShove();
			}
		}

		[[nodiscard]] bool TriggersAllowed(HitFaction a_faction)
		{
			if (Config::Get().MagmaTriggersOnFriendly()) {
				return true;
			}
			return a_faction == HitFaction::kEnemy;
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

		[[nodiscard]] RE::NiPoint3 AimFrom(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto aim = target->GetPosition();
				aim.z += FromLegacyUnits(Config::Get().MagmaLaunchHeight()) * 0.35f;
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
			if (auto* spell = a_orb.spell ?
					RE::TESForm::LookupByID<RE::SpellItem>(a_orb.spell) :
					nullptr) {
				(void)VmBridge::CastSpell(a_caster, spell, a_victim);
			}
			for (const auto id : a_orb.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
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

		[[nodiscard]] RE::NiPoint3 RandomCone(const RE::NiPoint3& a_dir, float a_spread, std::mt19937& a_rng)
		{
			std::uniform_real_distribution<float> u(-1.0f, 1.0f);
			RE::NiPoint3 jitter{ u(a_rng), u(a_rng), u(a_rng) * 0.55f };
			if (jitter.Unitize() <= 0.0f) {
				return a_dir;
			}
			auto out = a_dir + (jitter * a_spread);
			if (out.Unitize() <= 0.0f) {
				return a_dir;
			}
			return out;
		}

		[[nodiscard]] float DurFrac(const Orb& a_orb)
		{
			if (a_orb.charge.maxDurability <= 0.0f) {
				return 1.0f;
			}
			return std::clamp(a_orb.charge.durability / a_orb.charge.maxDurability, 0.0f, 1.0f);
		}

		[[nodiscard]] std::uint32_t Mat(std::string_view a_name, std::uint32_t a_fallback)
		{
			if (const auto id = FLP::Catalog::Lookup(a_name)) {
				return *id;
			}
			return a_fallback;
		}

		// Dense iron hull. Ember soaks the crust. Not glass.
		[[nodiscard]] std::uint32_t ShellMat()
		{
			return Mat("magma_vessel", Mat("iron", 25));
		}

		[[nodiscard]] std::uint32_t EmberMat()
		{
			return Mat("ember", 21);
		}

		[[nodiscard]] std::uint32_t IronMat()
		{
			return Mat("iron", Mat("liquidiron", 25));
		}

		[[nodiscard]] std::uint32_t LavaMat()
		{
			return Mat("lava", 2);
		}

		[[nodiscard]] float IntactLife()
		{
			const auto& cfg = Config::Get();
			return cfg.MagmaLifetime() * (1.0f - cfg.MagmaCrackFraction());
		}

		[[nodiscard]] float CrackedLife()
		{
			const auto& cfg = Config::Get();
			return cfg.MagmaLifetime() *
			       std::max(0.05f, cfg.MagmaCrackFraction() - cfg.MagmaRuptureFraction());
		}

		[[nodiscard]] float CriticalLife()
		{
			return Config::Get().MagmaLifetime() * Config::Get().MagmaRuptureFraction();
		}

		[[nodiscard]] float LifeSwell(const Orb& a_orb) noexcept
		{
			if (a_orb.lifeScale <= 1.001f || a_orb.lifeSpan <= 0.01f) {
				return 1.0f;
			}
			return Chamber::Lerp(
				1.0f,
				a_orb.lifeScale,
				Chamber::Grow01(a_orb.age, a_orb.lifeSpan));
		}

		[[nodiscard]] float VisualScale(const Orb& a_orb)
		{
			const auto& cfg = Config::Get();
			float       base = 1.0f;
			if (a_orb.slag) {
				base = cfg.MagmaCrackedScale() * 0.55f;
			} else if (!a_orb.cracked) {
				const float t = std::clamp(a_orb.age / std::max(0.08f, IntactLife()), 0.0f, 1.0f);
				base = cfg.MagmaIntactScale() +
				       (cfg.MagmaCrackedScale() - cfg.MagmaIntactScale()) * t;
			} else {
				const float crit = CriticalLife();
				if (a_orb.remaining > crit) {
					const float span = CrackedLife();
					const float into = span - (a_orb.remaining - crit);
					const float t = std::clamp(into / std::max(0.08f, span), 0.0f, 1.0f);
					base = cfg.MagmaCrackedScale() +
					       (cfg.MagmaRuptureScale() - cfg.MagmaCrackedScale()) * t * 0.45f;
				} else {
					const float t = 1.0f - std::clamp(a_orb.remaining / std::max(0.08f, crit), 0.0f, 1.0f);
					base = cfg.MagmaCrackedScale() +
					       (cfg.MagmaRuptureScale() - cfg.MagmaCrackedScale()) * (0.45f + 0.55f * t);
				}
			}
			return base * LifeSwell(a_orb);
		}

		void PinDurability(Orb& a_orb, float a_frac)
		{
			if (a_orb.charge.maxDurability <= 0.0f) {
				return;
			}
			const float target = a_orb.charge.maxDurability * std::clamp(a_frac, 0.0f, 1.0f);
			if (a_orb.charge.durability > target) {
				a_orb.charge.durability = target;
			}
		}

		void EmitLayer(
			const Orb&          a_orb,
			std::uint32_t       a_mat,
			std::uint32_t       a_count,
			const RE::NiPoint3& a_dir,
			float               a_speed,
			float               a_life)
		{
			if (!a_mat || a_count == 0) {
				return;
			}
			(void)FLP::Emit::EmitAt(
				a_orb.pos.x,
				a_orb.pos.y,
				a_orb.pos.z,
				a_dir.x,
				a_dir.y,
				a_dir.z,
				a_mat,
				a_count,
				a_speed,
				a_life);
		}

		// Intact: lava, liquid iron, and ember packed as three IDs inside the
		// hull. Re-spawned on the orb each paint so they travel with it.
		void PackCore(const Orb& a_orb)
		{
			if (a_orb.coreFill <= 0.02f || a_orb.slag) {
				return;
			}
			const float packed = 0.16f + a_orb.coreFill * 0.10f;
			const float life = 0.11f;
			RE::NiPoint3 hold = a_orb.dir;
			if (hold.Unitize() <= 0.0f) {
				hold = { 0.0f, 0.0f, 1.0f };
			}
			hold = hold * 0.02f;
			const auto n = static_cast<std::uint32_t>(
				std::clamp(8.0f + a_orb.coreFill * 6.0f, 8.0f, 32.0f));
			EmitLayer(a_orb, LavaMat(), n, hold, packed, life);
			EmitLayer(a_orb, IronMat(), std::max(4u, (n * 3) / 4), hold, packed * 0.85f, life);
			EmitLayer(a_orb, EmberMat(), std::max(3u, n / 2), hold, packed * 1.05f, life);
		}

		// Crack / rupture: decompress. Each liquid keeps its own material ID.
		void VentCore(Orb& a_orb, float a_share, bool a_final)
		{
			if (a_share <= 0.0f || a_orb.coreFill <= 0.0f) {
				return;
			}
			const float take = std::min(a_orb.coreFill, std::max(0.0f, a_share));
			a_orb.coreFill = std::max(0.0f, a_orb.coreFill - take);
			const float pressure = 0.55f + take * (a_final ? 1.55f : 1.05f);
			auto down = a_orb.dir;
			if (down.Unitize() <= 0.0f) {
				down = { 0.0f, 0.0f, -1.0f };
			}
			down.z -= 0.28f;
			(void)down.Unitize();
			const float lavaSpeed =
				std::max(FLP::Catalog::Speed(LavaMat()), 1.20f) * pressure;
			const float ironSpeed =
				std::max(FLP::Catalog::Speed(IronMat()), 0.90f) * pressure * 0.78f;
			const float emberSpeed =
				std::max(FLP::Catalog::Speed(EmberMat()), 1.40f) * pressure * 1.12f;
			const auto n = static_cast<std::uint32_t>(std::clamp(
				take * (a_final ? 110.0f : 32.0f),
				a_final ? 24.0f : 6.0f,
				a_final ? 220.0f : 48.0f));
			EmitLayer(a_orb, LavaMat(), n, down, lavaSpeed, a_final ? 0.0f : 0.55f);
			(void)FLP::Emit::SplashAt(
				a_orb.pos.x,
				a_orb.pos.y,
				a_orb.pos.z,
				IronMat(),
				std::max(4u, (n * 3) / 4),
				ironSpeed,
				a_final ? 0.0f : 0.70f);
			EmitLayer(
				a_orb,
				EmberMat(),
				std::max(3u, n / 2),
				a_orb.dir,
				emberSpeed,
				a_final ? 0.0f : 0.40f);
		}

		void Paint(Orb& a_orb, float a_energy)
		{
			auto radial = a_orb.dir;
			if (radial.Unitize() <= 0.0f) {
				radial = { 0.0f, 0.0f, 1.0f };
			}
			const float        scale = VisualScale(a_orb);
			const float        radius = a_orb.radius * scale;
			const RE::NiPoint3 wind = radial * (a_orb.speed * 0.12f);
			Liquid::Stir(
				a_orb.pos,
				radius * (a_orb.cracked ? 1.8f : 0.55f),
				wind,
				a_energy * (a_orb.cracked ? 1.0f : 0.45f));
			SurfaceFlow::Stir(
				a_orb.pos,
				radius * (a_orb.cracked ? 1.4f : 0.70f),
				wind,
				a_energy * 0.6f);
			VisualFx::Overlay(
				a_orb.pos,
				a_orb.dir,
				ShellMat(),
				a_orb.cracked ? 5u : 3u,
				std::max(40.0f, a_orb.speed * 0.08f),
				0.16f);
			VisualFx::Overlay(
				a_orb.pos,
				a_orb.dir,
				EmberMat(),
				a_orb.cracked ? 6u : 2u,
				std::max(36.0f, a_orb.speed * 0.07f),
				0.14f);
			if (a_orb.slag) {
				return;
			}
			if (!a_orb.cracked) {
				PackCore(a_orb);
			}
		}

		void Crack(Orb& a_orb)
		{
			if (a_orb.cracked || a_orb.slag) {
				return;
			}
			const auto& cfg = Config::Get();
			a_orb.cracked = true;
			PinDurability(a_orb, cfg.MagmaCrackFraction());
			a_orb.remaining = CrackedLife() + CriticalLife();
			a_orb.speed *= cfg.MagmaCrackSpeedMul();
			Audio::Play("magmaorb_crack", a_orb.pos, false);
			VisualFx::OverlayBurst(a_orb.pos, EmberMat(), 0.55f);
			VisualFx::OverlayBurst(a_orb.pos, ShellMat(), 0.40f);
			VentCore(a_orb, a_orb.coreFill * 0.08f, false);
		}

		void FlushPending()
		{
			if (g_pending.empty()) {
				return;
			}
			const auto& cfg = Config::Get();
			for (auto& pending : g_pending) {
				if (g_orbs.size() >= cfg.MagmaMaxLive()) {
					break;
				}
				g_orbs.push_back(std::move(pending));
			}
			g_pending.clear();
		}

		void EnqueueSlag(const Orb& a_orb, RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();
			if (a_orb.slag || a_orb.generation > 0 || cfg.MagmaSlag() == 0) {
				return;
			}
			const std::uint32_t want = static_cast<std::uint32_t>(std::max(
				1.0f,
				static_cast<float>(cfg.MagmaSlag()) * a_orb.slagMul));
			const float share = Stored(a_orb) * cfg.MagmaSlagShare() /
			                    static_cast<float>(std::max(1u, want));
			std::mt19937 rng{ std::random_device{}() };
			for (std::uint32_t i = 0; i < want; ++i) {
				if (g_orbs.size() + g_pending.size() >= cfg.MagmaMaxLive()) {
					break;
				}
				Orb shard = a_orb;
				shard.generation = 1;
				shard.slag = true;
				shard.cracked = true;
				shard.loopSound = 0;
				shard.immune.clear();
				shard.mass = std::max(8.0f, a_orb.mass * 0.18f);
				shard.radius = std::max(FromLegacyUnits(10.0f), a_orb.radius * 0.35f);
				shard.remaining = std::min(a_orb.remaining, cfg.MagmaLifetime() * 0.40f);
				shard.dir = RandomCone(a_orb.dir, 0.95f, rng);
				shard.speed = std::sqrt(std::max(1.0f, (2.0f * share) / shard.mass)) *
				              cfg.MagmaSlagSpeed();
				shard.heatDOT = a_orb.heatDOT * 0.35f;
				shard.coreFill = a_orb.coreFill * 0.18f;
				const bool tagged = a_orb.charge.seeking;
				shard.charge = Construct::Make(share, shard.mass);
				shard.charge.seeking = tagged;
				shard.charge.gravityVolley = a_orb.charge.gravityVolley;
				if (a_orb.charge.spirally || a_orb.spin) {
					shard.charge.spirally = a_orb.charge.spirally;
					Spirally::Inherit(
						shard.helix,
						a_orb.helix,
						(6.2831853f * static_cast<float>(i)) / static_cast<float>(std::max(1u, want)));
				}
				Seeking::Inherit(shard.guide, a_orb.guide);
				(void)a_caster;
				g_pending.push_back(std::move(shard));
			}
		}

		void EnqueueHydraHeads(const Orb& a_orb, RE::Actor* a_caster)
		{
			if (!a_caster || a_orb.slag || !Hydra::CanGrow(a_orb.hydraGen)) {
				return;
			}
			const auto& cfg = Config::Get();
			const auto  heads = Hydra::HeadCount();
			if (!Hydra::PayGrow(a_caster, a_orb.charge.arcane, heads, a_orb.hydraGen)) {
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
			std::uint32_t spawned = 0;
			for (const auto& dir : dirs) {
				if (g_orbs.size() + g_pending.size() >= cfg.MagmaMaxLive()) {
					break;
				}
				if (spawned >= Hydra::MaxLiveHeads()) {
					break;
				}
				Orb child = a_orb;
				child.hydraGen = a_orb.hydraGen + 1;
				child.generation = 1;
				child.slag = false;
				child.cracked = false;
				child.loopSound = 0;
				child.twineId = 0;
				child.immune.clear();
				child.mass = std::max(12.0f, a_orb.mass * strength);
				child.radius = std::max(FromLegacyUnits(14.0f), a_orb.radius * std::sqrt(strength));
				child.remaining = std::max(0.40f, a_orb.remaining * strength);
				child.speed = std::max(FromLegacyUnits(80.0f), a_orb.speed * std::sqrt(strength));
				child.coreFill = std::max(0.20f, a_orb.coreFill * strength);
				const auto mut = Hydra::MutateHead(a_orb.charge.material, spawned, a_orb.hydraGen);
				child.speed *= mut.speedMul;
				child.radius = std::max(FromLegacyUnits(12.0f), child.radius * mut.radiusMul);
				child.charge.durability *= mut.durabilityMul;
				child.charge.maxDurability = child.charge.durability;
				if (mut.material) {
					child.charge.material = mut.material;
				}
				if (a_orb.charge.seeking) {
					child.charge.seeking = true;
					Seeking::Inherit(child.guide, a_orb.guide);
				}
				if (a_orb.charge.spirally || a_orb.spin) {
					child.charge.spirally = a_orb.charge.spirally;
					Spirally::Inherit(
						child.helix,
						a_orb.helix,
						(6.2831853f * static_cast<float>(spawned)) /
							static_cast<float>(std::max(1u, heads)));
				}
				child.dir = dir;
				child.pos = a_orb.pos + dir * (child.radius * 2.0f);
				child.charge.arcane *= strength;
				child.charge.potential *= strength;
				g_pending.push_back(std::move(child));
				++spawned;
			}
			if (spawned > 0) {
				Hydra::Announce(a_orb.pos);
			}
		}

		void EnqueueClusterBombHeads(const Orb& a_orb, RE::Actor* a_caster)
		{
			if (!a_caster || a_orb.slag || !ClusterBomb::CanSplit(a_orb.clusterBombGen)) {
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
				ClusterBomb::ResolvePattern(ClusterBomb::Condition::Break),
				dirs);
			std::uint32_t spawned = 0;
			for (const auto& dir : dirs) {
				if (g_orbs.size() + g_pending.size() >= cfg.MagmaMaxLive()) {
					break;
				}
				if (spawned >= ClusterBomb::MaxLiveSubs()) {
					break;
				}
				Orb child = a_orb;
				child.clusterBombGen = a_orb.clusterBombGen + 1;
				child.hydraGen = 0;
				child.generation = 1;
				child.slag = false;
				child.cracked = false;
				child.loopSound = 0;
				child.twineId = 0;
				child.immune.clear();
				child.mass = std::max(10.0f, a_orb.mass * even);
				child.radius = std::max(FromLegacyUnits(12.0f), a_orb.radius * std::sqrt(even));
				child.remaining = std::max(0.30f, a_orb.remaining * even);
				child.speed = std::max(FromLegacyUnits(80.0f), a_orb.speed * speedShare);
				child.coreFill = std::max(0.20f, a_orb.coreFill * even);
				child.dir = dir;
				child.pos = a_orb.pos + dir * (child.radius * 2.0f);
				child.charge.arcane *= strength;
				child.charge.potential *= strength;
				child.charge.durability *= strength;
				child.charge.maxDurability = child.charge.durability;
				if (a_orb.charge.spirally || a_orb.spin) {
					child.charge.spirally = a_orb.charge.spirally;
					Spirally::Inherit(
						child.helix,
						a_orb.helix,
						(6.2831853f * static_cast<float>(spawned)) /
							static_cast<float>(std::max(1u, subs)));
				}
				g_pending.push_back(std::move(child));
				++spawned;
			}
			if (spawned > 0) {
				ClusterBomb::Announce(a_orb.pos);
			}
		}

		void EnqueueForkingHeads(Orb& a_orb, RE::Actor* a_caster, Forking::Condition a_condition)
		{
			if (!a_caster || a_orb.forkingGrew || a_orb.slag) {
				return;
			}
			Forking::NativeShare share;
			if (!Forking::PrepareNativeSplit(
					a_caster, a_orb.pos, a_orb.dir, a_orb.forkingGen, a_condition, share)) {
				return;
			}
			const auto& cfg = Config::Get();
			std::uint32_t spawned = 0;
			for (const auto& dir : share.dirs) {
				if (g_orbs.size() + g_pending.size() >= cfg.MagmaMaxLive()) {
					break;
				}
				if (spawned >= Forking::MaxLiveHeads()) {
					break;
				}
				Orb child = a_orb;
				child.forkingGen = a_orb.forkingGen + 1;
				child.forkingGrew = false;
				child.hydraGen = 0;
				child.clusterBombGen = 0;
				child.splitterGen = 0;
				child.generation = 1;
				child.loopSound = 0;
				child.twineId = 0;
				child.immune.clear();
				child.mass = std::max(10.0f, a_orb.mass * share.even);
				child.radius = std::max(FromLegacyUnits(12.0f), a_orb.radius * std::sqrt(share.even));
				child.remaining = std::max(0.25f, a_orb.remaining * share.even);
				child.speed = std::max(FromLegacyUnits(80.0f), a_orb.speed * share.speedShare);
				child.coreFill = std::max(0.18f, a_orb.coreFill * share.even);
				child.dir = dir;
				child.pos = a_orb.pos + dir * (child.radius * 1.6f);
				child.charge.arcane *= share.strength;
				child.charge.potential *= share.strength;
				child.charge.durability *= share.strength;
				child.charge.maxDurability = child.charge.durability;
				if (a_orb.charge.spirally || a_orb.spin) {
					child.charge.spirally = a_orb.charge.spirally;
					Spirally::Inherit(
						child.helix,
						a_orb.helix,
						(6.2831853f * static_cast<float>(spawned)) /
							static_cast<float>(std::max<std::size_t>(1, share.dirs.size())));
				}
				g_pending.push_back(std::move(child));
				++spawned;
			}
			if (spawned >= 2 && a_orb.twineId && Twining::CanInherit(a_orb.twineId)) {
				const auto base = g_pending.size() - spawned;
				for (std::uint32_t i = 0; i < spawned; ++i) {
					g_pending[base + i].twineId = 0;
				}
				auto& strandA = g_pending[base];
				auto& strandB = g_pending[base + 1];
				strandA.twineId = Twining::AllocId();
				strandB.twineId = Twining::AllocId();
				strandA.center = strandA.pos;
				strandB.center = strandB.pos;
				Twining::Inherit(
					a_orb.twineId,
					strandA.twineId,
					strandB.twineId,
					strandA.pos,
					strandA.dir);
			} else {
				for (std::uint32_t i = 0; i < spawned; ++i) {
					g_pending[g_pending.size() - spawned + i].twineId = 0;
				}
			}
			if (spawned > 0) {
				a_orb.forkingGrew = true;
			}
		}

		void EnqueueSplitterChildren(Orb& a_orb, RE::Actor* a_caster, Splitter::Condition a_condition)
		{
			if (!a_caster || a_orb.splitterGrew || a_orb.slag) {
				return;
			}
			Splitter::NativeShare share;
			if (!Splitter::PrepareNativeSplit(
					a_caster, a_orb.pos, a_orb.dir, a_orb.splitterGen, a_condition, share)) {
				return;
			}
			const auto& cfg = Config::Get();
			std::uint32_t spawned = 0;
			for (const auto& dir : share.dirs) {
				if (g_orbs.size() + g_pending.size() >= cfg.MagmaMaxLive()) {
					break;
				}
				if (spawned >= Splitter::MaxLiveChildren()) {
					break;
				}
				Orb child = a_orb;
				child.splitterGen = a_orb.splitterGen + 1;
				child.splitterGrew = false;
				child.hydraGen = 0;
				child.clusterBombGen = 0;
				child.forkingGen = 0;
				child.generation = 1;
				child.loopSound = 0;
				child.travelled = 0.0f;
				child.age = 0.0f;
				child.twineId = 0;
				child.immune.clear();
				child.mass = std::max(10.0f, a_orb.mass * share.even);
				child.radius = std::max(FromLegacyUnits(12.0f), a_orb.radius * std::sqrt(share.even));
				child.remaining = std::max(0.25f, a_orb.remaining * share.even);
				child.speed = std::max(FromLegacyUnits(80.0f), a_orb.speed * share.speedShare);
				child.coreFill = std::max(0.18f, a_orb.coreFill * share.even);
				child.dir = dir;
				child.pos = a_orb.pos + dir * (child.radius * 1.6f);
				child.charge.arcane *= share.strength;
				child.charge.potential *= share.strength;
				child.charge.durability *= share.strength;
				child.charge.maxDurability = child.charge.durability;
				if (Splitter::ChildPierce()) {
					child.charge.piercing = true;
				}
				if (Splitter::ChildSeek()) {
					child.charge.seeking = true;
				}
				if (a_orb.charge.spirally || a_orb.spin) {
					child.charge.spirally = a_orb.charge.spirally;
					Spirally::Inherit(
						child.helix,
						a_orb.helix,
						(6.2831853f * static_cast<float>(spawned)) /
							static_cast<float>(std::max<std::size_t>(1, share.dirs.size())));
				}
				g_pending.push_back(std::move(child));
				++spawned;
			}
			if (spawned >= 2 && a_orb.twineId && Twining::CanInherit(a_orb.twineId)) {
				const auto base = g_pending.size() - spawned;
				auto& strandA = g_pending[base];
				auto& strandB = g_pending[base + 1];
				strandA.twineId = Twining::AllocId();
				strandB.twineId = Twining::AllocId();
				strandA.center = strandA.pos;
				strandB.center = strandB.pos;
				Twining::Inherit(
					a_orb.twineId,
					strandA.twineId,
					strandB.twineId,
					strandA.pos,
					strandA.dir);
			}
			if (spawned > 0) {
				a_orb.splitterGrew = true;
			}
		}

		void FireNova(const Orb& a_orb, RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();
			const float radius = PlanetContext::Radius(FromLegacyUnits(cfg.MagmaNovaRadius())) * a_orb.novaMul;
			const float energy = Stored(a_orb);
			const auto  nearby = Targeting::ActorsNearPoint(
				a_caster,
				a_orb.pos,
				radius,
				cfg.MagmaHurtsCaster() ? nullptr : a_caster);
			for (auto* victim : nearby) {
				if (!victim) {
					continue;
				}
				const float distance = a_orb.pos.GetDistance(victim->GetPosition());
				const float dil = 1.0f - std::clamp(distance / std::max(radius, 1.0f), 0.0f, 1.0f);
				const auto  faction = FactionOf(a_caster, victim);
				const float team = DamageScale(faction);
				const float damage = std::min(
					energy * cfg.MagmaNovaDamageScale() * dil * team,
					cfg.MagmaMaxDamage() * team);
				if (damage > 0.5f) {
					Kinetics::ApplyDamage(victim, damage);
				}
				if (faction == HitFaction::kEnemy) {
					ApplyPayloads(a_caster, a_orb, victim);
					Kinetics::Track(victim, a_caster);
				}
				const float shove = std::clamp(
					energy * cfg.MagmaEnergyToShove() * dil * ShoveScale(faction),
					0.4f,
					22.0f);
				if (shove > 0.4f) {
					(void)Motion::Shove(a_caster, victim, shove);
				}
			}
			VisualFx::OverlayBurst(a_orb.pos, EmberMat(), 1.35f * a_orb.novaMul);
			VisualFx::OverlayBurst(a_orb.pos, IronMat(), 1.10f * a_orb.novaMul);
			VisualFx::OverlayBurst(a_orb.pos, LavaMat(), 0.90f * a_orb.novaMul);
		}

		void LavaPool(const Orb& a_orb, RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();
			if (cfg.MagmaLavaDuration() <= 0.0f || !a_caster || a_orb.slag) {
				return;
			}
			auto* spell = a_orb.spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_orb.spell) : nullptr;
			if (!spell) {
				return;
			}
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
				cfg.MagmaLavaDuration() * a_orb.poolMul);
			Audio::Play("magmaorb_lava", a_orb.pos, false);
		}

		void Break(Orb& a_orb, RE::Actor* a_caster, bool a_kineticSpent)
		{
			StopLoop(a_orb);
			const auto& cfg = Config::Get();
			EnqueueSlag(a_orb, a_caster);
			EnqueueHydraHeads(a_orb, a_caster);
			EnqueueClusterBombHeads(a_orb, a_caster);
			EnqueueForkingHeads(a_orb, a_caster, Forking::Condition::Impact);
			EnqueueSplitterChildren(a_orb, a_caster, Splitter::Condition::Impact);
			DropTwine(a_orb);
			if (a_orb.charge.gravityMatrix || GravityMatrix::Active() || GravityMatrix::Armed()) {
				(void)GravityMatrix::OpenField(
					a_caster,
					a_orb.pos,
					a_orb.charge.arcane,
					a_orb.charge.potential,
					GravityMatrix::Condition::Impact,
					a_orb.charge.material,
					false,
					a_orb.charge.gravityVolley);
			}
			if (a_orb.charge.energyLeach || EnergyLeach::Live()) {
				(void)EnergyLeach::HarvestAt(
					a_caster,
					a_orb.pos,
					0.0f,
					a_orb.charge.arcane,
					&a_orb.charge);
			}
			if (a_orb.charge.devouringChaos || DevouringChaos::Active() || DevouringChaos::Armed()) {
				(void)DevouringChaos::OpenField(
					a_caster,
					a_orb.pos,
					a_orb.charge.arcane,
					a_orb.charge.potential,
					DevouringChaos::Condition::Impact,
					a_orb.charge.material,
					false);
			}

			const float potential = a_orb.charge.potential +
			                        (a_kineticSpent ? 0.0f : Kinetic(a_orb));
			const float arcane = a_orb.charge.arcane * cfg.MagmaBreakArcaneShare();
			if (!Groundburst::TryBurst(a_caster, a_orb.pos, &a_orb.charge, potential, true)) {
				Construct::Dump(a_caster, a_orb.pos, arcane, potential);
			}
			Construct::Wound(cfg.MagmaInstability() * std::min(potential, 400.0f) * 0.02f);

			if (!a_orb.slag) {
				VentCore(a_orb, a_orb.coreFill, true);
				FireNova(a_orb, a_caster);
				LavaPool(a_orb, a_caster);
			}

			RememberImpact(a_orb.pos);
			Triggers::RememberHit(a_orb.pos);
			a_orb.charge = {};
			Audio::Play("magmaorb_rupture", a_orb.pos, false);
		}

		void Strike(Orb& a_orb, RE::Actor* a_caster, RE::Actor* a_victim)
		{
			const auto& cfg = Config::Get();
			const auto  faction = FactionOf(a_caster, a_victim);
			if (a_orb.slag && faction != HitFaction::kEnemy && !cfg.MagmaSlagHitsFriendly()) {
				MakeImmune(a_orb, a_victim->GetFormID(), cfg.MagmaHitCooldown());
				return;
			}

			const float energy = Kinetic(a_orb);
			float scale = DamageScale(faction);
			if (a_orb.forkingGen && faction != HitFaction::kEnemy) {
				scale *= Forking::FriendlyScale(a_caster, a_victim);
			}
			if (a_orb.splitterGen && faction != HitFaction::kEnemy) {
				scale *= Splitter::FriendlyScale(a_caster, a_victim);
			}
			// Outer hull: ½mv² impact plus searing iron/ember shell contact.
			// Heat is its own term so it is not lost under the kinetic cap.
			const float cap = cfg.MagmaMaxDamage();
			const float kinetic = std::min(energy * kLegacyUnitsPerMetre * kLegacyUnitsPerMetre * cfg.MagmaEnergyToDamage(), cap * 0.72f);
			const float shell = std::min(
				cfg.MagmaShellHeat() * a_orb.heatMul * VisualScale(a_orb) *
					(a_orb.cracked ? cfg.MagmaHeatCrackedMul() : 1.0f),
				cap * 0.50f);
			const float damage = std::min((kinetic + shell) * scale, cap * scale);
			const float hurt = a_orb.charge.piercing ?
				Piercing::ScaleDamage(a_caster, a_victim, damage) :
				damage;
			const float resonated = a_orb.twineId ?
				hurt * Twining::Resonance(a_orb.twineId) :
				hurt;

			if (resonated > 0.5f) {
				Kinetics::ApplyDamage(a_victim, resonated);
			}
			if (shell * scale > 0.4f) {
				MaterialFx::Wound(a_victim, shell * scale, EmberMat());
				MaterialFx::Wound(a_victim, shell * scale * 0.55f, IronMat());
				MaterialFx::Soak(a_victim, EmberMat(), shell, false);
			}
			if (faction == HitFaction::kEnemy) {
				ApplyPayloads(a_caster, a_orb, a_victim);
			}

			const float shove = std::clamp(
				energy * cfg.MagmaEnergyToShove() * ShoveScale(faction),
				0.5f,
				24.0f);
			if (shove > 0.5f) {
				(void)Motion::Shove(a_caster, a_victim, shove);
				if (faction == HitFaction::kEnemy && energy >= cfg.MagmaKnockdownImpulse()) {
					(void)Motion::Limp(a_victim);
				}
				if (faction == HitFaction::kEnemy) {
					Kinetics::Track(a_victim, a_caster);
				}
			}

			if (TriggersAllowed(faction)) {
				Triggers::ReportImpact();
			}
			RememberImpact(a_orb.pos);
			Triggers::RememberHit(a_orb.pos);

			const float stress = cfg.MagmaImpactStress() *
			                     ((faction == HitFaction::kEnemy) ? 1.0f : 0.25f);
			if (stress > 0.0f && Construct::Stress(a_orb.charge, stress)) {
				Break(a_orb, a_caster, true);
			} else if (DurFrac(a_orb) <= cfg.MagmaCrackFraction()) {
				Crack(a_orb);
			}

			MakeImmune(a_orb, a_victim->GetFormID(), cfg.MagmaHitCooldown());
			if (a_orb.charge.seeking) {
				Seeking::OnHit(a_orb.guide, a_victim);
			}
			if (a_orb.twineId) {
				Twining::OnHit(a_orb.twineId, a_victim->GetPosition());
			}
			if (a_orb.charge.piercing) {
				++a_orb.pierceHits;
				a_orb.speed *= 0.82f;
			}
		}

		void HeatField(Orb& a_orb, RE::Actor* a_caster, float a_seconds)
		{
			const auto& cfg = Config::Get();
			const float radius = PlanetContext::Radius(FromLegacyUnits(cfg.MagmaHeatFieldRadius())) *
			                     VisualScale(a_orb) *
			                     (a_orb.cracked ? 1.35f : 1.0f);
			const float dps = a_orb.heatDOT * a_orb.heatMul *
			                  (a_orb.cracked ? cfg.MagmaHeatCrackedMul() : 1.0f);
			const auto nearby = Targeting::ActorsNearPoint(
				a_caster,
				a_orb.pos,
				radius,
				cfg.MagmaHurtsCaster() ? nullptr : a_caster);
			for (auto* victim : nearby) {
				if (!victim || IsImmune(a_orb, victim->GetFormID())) {
					continue;
				}
				const auto  faction = FactionOf(a_caster, victim);
				float       team = DamageScale(faction);
				if (faction == HitFaction::kFriendly) {
					team = cfg.MagmaFriendlyLava();
				}
				const float hurt = dps * team * a_seconds;
				if (hurt > 0.05f) {
					Kinetics::ApplyDamage(victim, hurt);
				}
			}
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
			orb.dir = a_dir;
			orb.center = a_origin;
			orb.spawnZ = a_origin.z;
			orb.mass = cfg.MagmaMass() * fatten;
			orb.radius = FromLegacyUnits(cfg.MagmaRadius()) * fatten;
			orb.remaining = cfg.FormLifeSeconds(a_spell) + Spirally::ExtraLife();
			orb.speed = FromLegacyUnits(cfg.MagmaSpeed());
			orb.heatDOT = cfg.MagmaHeatDOT();
			orb.coreFill = cfg.MagmaCoreFill() * fatten;
			orb.heatMul = 1.0f;
			orb.poolMul = 1.0f;
			orb.slagMul = 1.0f;
			orb.novaMul = 1.0f;

			switch (a_flavor) {
			case Flavor::kBasaltic:
				orb.mass *= cfg.MagmaBasaltMassMul();
				orb.heatMul = cfg.MagmaBasaltDOTMul();
				orb.speed *= 0.88f;
				break;
			case Flavor::kPyroclastic:
				orb.slagMul = cfg.MagmaPyroSlagMul();
				orb.novaMul = cfg.MagmaPyroNovaMul();
				break;
			case Flavor::kSulfuric:
				orb.heatMul = cfg.MagmaSulfurDOTMul();
				orb.poolMul = 1.15f;
				break;
			default:
				orb.heatMul = cfg.MagmaVolcanicHeatMul();
				orb.poolMul = cfg.MagmaVolcanicPoolMul();
				break;
			}
			LiveProjectile::ApplyKineticTune(orb.speed, orb.mass);
			orb.lifeSpan = orb.remaining;
			orb.lifeScale = LiveProjectile::TuneLifeScale();
			if (orb.lifeScale < 1.0f) {
				orb.lifeScale = 1.0f;
			}

			orb.charge = Construct::Make(a_share, orb.mass);
			if (cfg.MagmaDurability() > 0.0f) {
				orb.charge.durability = cfg.MagmaDurability() * fatten;
				orb.charge.maxDurability = orb.charge.durability;
			}
			if (a_flavor == Flavor::kPyroclastic) {
				orb.charge.durability *= 0.78f;
				orb.charge.maxDurability = orb.charge.durability;
			}
			if (orb.charge.hydra || Hydra::Active()) {
				orb.hydraGen = 1;
			}
			if (orb.charge.clusterBomb || ClusterBomb::Active()) {
				orb.clusterBombGen = 1;
			}
			if (orb.charge.forking || Forking::Active()) {
				orb.forkingGen = 1;
			}
			if (orb.charge.splitter || Splitter::Active()) {
				orb.splitterGen = 1;
			}
			if (orb.charge.seeking || Seeking::Wanted()) {
				orb.charge.seeking = true;
				orb.charge.seekTurnMul = Seeking::TurnMulNow();
				orb.guide.turnMul = orb.charge.seekTurnMul;
			}
			if (orb.charge.piercing || Piercing::Active()) {
				orb.charge.piercing = true;
			}

			if (a_payloads) {
				for (auto* payload : *a_payloads) {
					if (payload && payload != a_spell) {
						orb.payloads.push_back(payload->GetFormID());
					}
				}
			}
			const auto motion = Travel::ReadMotion(a_spell, a_payloads);
			orb.homing = motion.homing;
			orb.spin = motion.spiral;
			if (motion.spirally) {
				orb.charge.spirally = true;
			}
			if (orb.charge.spirally || orb.spin) {
				Spirally::Begin(orb.helix, orb.pos, orb.dir, 0.0f);
			}
			if (orb.charge.grenade || LobbingGrenade::Active()) {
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
						"[MagmaOrb] '{}' names hazard '{}', which is not in the load order.",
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
		if (!cfg.MagmaEnabled()) {
			return false;
		}

		const auto          flavor = FlavorOf(a_spell);
		const std::uint32_t emitters = std::max<std::uint32_t>(1, a_projectiles);
		const bool          twine = Twining::Active();
		const std::uint32_t need = twine ? 2u : 1u;

		while (g_orbs.size() + need > cfg.MagmaMaxLive() && !g_orbs.empty()) {
			auto* oldest = g_orbs.front().caster ?
			               RE::TESForm::LookupByID<RE::Actor>(g_orbs.front().caster) :
			               nullptr;
			Break(g_orbs.front(), oldest, false);
			g_orbs.erase(g_orbs.begin());
		}

		const float paid = Construct::LastCost();
		auto        origin = a_caster->GetPosition();
		origin.z += FromLegacyUnits(cfg.MagmaLaunchHeight());
		origin = Muzzle::From(a_caster, origin);
		origin = origin + (AimFrom(a_caster, origin) * (FromLegacyUnits(cfg.MagmaRadius()) * 1.6f));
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
			return orb;
		};

		if (twine) {
			const float shareA = Twining::ShareA();
			auto        orbA = launch(shareA);
			auto        orbB = launch(1.0f - shareA);
			orbA.twineId = Twining::AllocId();
			orbB.twineId = Twining::AllocId();
			const float pe =
				std::max(orbA.charge.potential, orbB.charge.potential) *
				static_cast<float>(emitters);
			orbA.charge.potential = pe * shareA;
			orbB.charge.potential = pe * (1.0f - shareA);
			Twining::Bind(
				orbA.twineId,
				orbB.twineId,
				origin,
				heading,
				std::sqrt(static_cast<float>(emitters)));
			orbA.loopSound = Audio::Play("magmaorb_loop", orbA.pos, true);
			orbB.loopSound = Audio::Play("magmaorb_loop", orbB.pos, true);
			g_orbs.push_back(std::move(orbA));
			g_orbs.push_back(std::move(orbB));
		} else {
			auto orb = launch(1.0f);
			Orbit::Seed seed;
			seed.caster = a_caster;
			seed.spell = a_spell;
			seed.payloads = a_payloads;
			seed.pos = orb.pos;
			seed.dir = orb.dir;
			seed.mass = orb.mass;
			seed.speed = orb.speed;
			seed.hitRadius = orb.radius;
			seed.remaining = orb.remaining;
			if (!Orbit::Capture(seed)) {
				orb.loopSound = Audio::Play("magmaorb_loop", orb.pos, true);
				g_orbs.push_back(std::move(orb));
			}
		}

		Audio::Play("magmaorb_spawn", origin, false);
		if (const auto hazard = HazardFor(a_spell)) {
			(void)VmBridge::PlaceHazardAt(hazard, a_caster, origin);
			if (twine) {
				(void)VmBridge::PlaceHazardAt(hazard, a_caster, origin);
			}
		}
		Construct::Spawn(a_caster, cfg.MagmaLifetime());

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[MagmaOrb] from '{}' flavor {} x{}",
				a_spell->GetFullName(),
				static_cast<int>(flavor),
				emitters);
		}
		return true;
	}

	bool LastImpact(RE::NiPoint3& a_out)
	{
		if (!g_haveImpact) {
			return false;
		}
		a_out = g_lastImpact;
		return true;
	}

	void Update(float a_seconds)
	{
		FlushPending();
		if (g_orbs.empty() || a_seconds <= 0.0f) {
			return;
		}

		const auto& cfg = Config::Get();
		float       tickMax = 0.0f;

		for (auto it = g_orbs.begin(); it != g_orbs.end();) {
			auto& orb = *it;
			auto* caster = orb.caster ? RE::TESForm::LookupByID<RE::Actor>(orb.caster) : nullptr;
			if (!caster) {
				Break(orb, nullptr, false);
				it = g_orbs.erase(it);
				continue;
			}

			const float startRadius = orb.radius * VisualScale(orb);
			orb.age += a_seconds;
			orb.remaining -= a_seconds;
			for (auto& entry : orb.immune) {
				entry.remaining -= a_seconds;
			}
			Construct::TickLife(orb.charge, a_seconds, std::max(orb.remaining, 0.0f));

			if (orb.forkingGen) {
				Forking::Condition cond = Forking::Condition::Timer;
				if (Forking::PickMidair(orb.age, orb.forkingGen, caster, orb.pos, cond)) {
					EnqueueForkingHeads(orb, caster, cond);
					if (orb.forkingGrew) {
						StopLoop(orb);
						DropTwine(orb);
						orb.charge = {};
						it = g_orbs.erase(it);
						continue;
					}
				}
			}
			if (orb.splitterGen) {
				Splitter::Condition cond = Splitter::Condition::Distance;
				if (Splitter::PickMidair(
						orb.age, orb.splitterGen, caster, orb.pos, orb.travelled, cond)) {
					EnqueueSplitterChildren(orb, caster, cond);
					if (orb.splitterGrew) {
						StopLoop(orb);
						DropTwine(orb);
						orb.charge = {};
						it = g_orbs.erase(it);
						continue;
					}
				}
			}

			const float frac = DurFrac(orb);
			if (!orb.cracked && (orb.age >= IntactLife() || frac <= cfg.MagmaCrackFraction())) {
				Crack(orb);
			}
			if (orb.cracked && !orb.slag) {
				Construct::AddPotential(orb.charge, cfg.MagmaPressureRate() * a_seconds);
				if (orb.coreFill > 0.0f) {
					const float life = std::max(orb.remaining, 0.15f);
					VentCore(orb, orb.coreFill * (a_seconds / life), false);
				}
			}

			if (orb.remaining <= 0.0f || !Construct::Alive(orb.charge) ||
			    DurFrac(orb) <= cfg.MagmaRuptureFraction()) {
				Break(orb, caster, false);
				it = g_orbs.erase(it);
				continue;
			}

			const auto was = orb.pos;
			const bool twined = orb.twineId != 0;
			const bool twineLeader = twined && Twining::IsLeader(orb.twineId);
			if (twined && twineLeader) {
				orb.pos = orb.center;
			}

			if ((!twined || twineLeader) && orb.charge.seeking) {
				(void)Seeking::Tick(
					caster,
					orb.pos,
					orb.dir,
					orb.speed,
					a_seconds,
					orb.guide,
					&orb.charge.arcane);
			} else if ((!twined || twineLeader) && orb.homing) {
				(void)Travel::Steer(
					caster,
					orb.pos,
					orb.dir,
					a_seconds,
					cfg.FlightHomingTurnRate(),
					cfg.FlightHomingRange(),
					FromLegacyUnits(cfg.MagmaLaunchHeight()),
					Travel::ChargeMul(orb.charge.arcane, orb.mass),
					&orb.charge.arcane);
			}
			if (orb.charge.gravityMatrix) {
				GravityMatrix::Follow(
					caster,
					orb.pos,
					orb.charge.arcane,
					orb.charge.potential,
					orb.charge.material,
					orb.charge.gravityVolley);
			}

			orb.speed = std::max(FromLegacyUnits(40.0f), orb.speed * (1.0f - cfg.MagmaDrag() * a_seconds));
			if (!twined || twineLeader) {
				if (LobbingGrenade::OwnsGravity(orb.grenade)) {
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
				} else {
					orb.dir.z -= (FromLegacyUnits(cfg.MagmaGravity()) / std::max(orb.speed, 1.0f)) * a_seconds;
					if (orb.dir.Unitize() <= 0.0f) {
						orb.dir = { 0.0f, 0.0f, -1.0f };
					}
				}
			}
			if (twined) {
				if (twineLeader) {
					if (orb.charge.spirally || orb.spin) {
						Travel::Spin(
							orb.dir,
							orb.helix,
							a_seconds,
							orb.charge.spirally ? cfg.SpirallySpinRate() : cfg.FlightSpiralRate(),
							orb.charge.spirally ? cfg.SpirallyRadius() : cfg.FlightSpiralRadius(),
							Travel::ChargeMul(orb.charge.arcane, orb.mass),
							&orb.charge.arcane,
							orb.charge.wild);
					}
					orb.pos = orb.pos + (orb.dir * (orb.speed * a_seconds));
					orb.center = orb.pos;
				}
				const auto off = Twining::Tick(orb.twineId, orb.center, orb.dir, a_seconds);
				orb.pos = orb.center + off;
			} else if (orb.charge.spirally) {
				(void)Spirally::Tick(
					caster,
					orb.pos,
					orb.dir,
					orb.speed,
					a_seconds,
					orb.helix,
					&orb.charge.arcane,
					orb.mass,
					orb.charge.wild);
			} else {
				if (orb.spin) {
					Travel::Spin(
						orb.dir,
						orb.helix,
						a_seconds,
						cfg.FlightSpiralRate(),
						cfg.FlightSpiralRadius(),
						Travel::ChargeMul(orb.charge.arcane, orb.mass),
						&orb.charge.arcane,
						orb.charge.wild);
				}
				orb.pos = orb.pos + (orb.dir * (orb.speed * a_seconds));
			}
			const float stepped = was.GetDistance(orb.pos);
			orb.travelled += stepped;
			tickMax = std::max(tickMax, stepped);
			if (orb.loopSound) {
				Audio::Move(orb.loopSound, orb.pos);
			}

			Paint(orb, 2.2f);
			HeatField(orb, caster, a_seconds);

			if (orb.pos.z <= orb.spawnZ - cfg.MagmaGroundDrop()) {
				if (LobbingGrenade::OwnsGravity(orb.grenade) &&
				    !LobbingGrenade::OnHit(orb.dir, orb.speed, orb.grenade)) {
					orb.pos.z = orb.spawnZ - LobbingGrenade::FloorDrop() + 6.0f;
				} else {
					Break(orb, caster, false);
					it = g_orbs.erase(it);
					continue;
				}
			}

			const auto end = orb.pos;
			const float radius = orb.radius * VisualScale(orb);
			const auto nearby = Targeting::ActorsNearPoint(
				caster, (was + end) * 0.5f, std::max(startRadius, radius) + was.GetDistance(end) * 0.5f + WeaveSpatial::torsoOffset,
				cfg.MagmaHurtsCaster() ? nullptr : caster);
			std::vector<WeaveSpatial::Contact> contacts;
			for (auto* victim : nearby) {
				if (!victim || IsImmune(orb, victim->GetFormID())) continue;
				const auto hit = WeaveSpatial::AgainstPoint(WeaveSpatial::Torso(victim->GetPosition()), was, end, startRadius, radius);
				if (hit.Hit()) contacts.push_back({ hit.enter, victim->GetFormID() });
			}
			std::sort(contacts.begin(), contacts.end());
			bool ruptured = false;
			for (const auto& hit : contacts) {
				auto* victim = RE::TESForm::LookupByID<RE::Actor>(hit.id);
				if (!victim || victim->IsDead() || IsImmune(orb, hit.id)) continue;
				orb.pos = was + (end - was) * static_cast<float>(hit.time);
				Strike(orb, caster, victim);
				if (!Construct::Alive(orb.charge)) {
					ruptured = true;
					break;
				}
				if (!orb.charge.piercing) {
					ruptured = true;
					Break(orb, caster, true);
					break;
				}
			}
			if (!ruptured) orb.pos = end;
			if (ruptured) {
				it = g_orbs.erase(it);
				continue;
			}
			++it;
		}

		g_tickTravel = std::max(g_tickTravel, tickMax);
		FlushPending();
	}

	std::size_t Count()
	{
		return g_orbs.size();
	}

	void Nudge(
		const RE::NiPoint3& a_origin,
		float               a_radius,
		float               a_accel,
		float               a_seconds,
		NudgeKind           a_kind,
		std::uint32_t       a_skipCaster,
		std::uint32_t       a_skipVolley)
	{
		if (g_orbs.empty() || a_radius <= 0.0f || a_seconds <= 0.0f) {
			return;
		}
		const float rangeSq = a_radius * a_radius;
		const auto  up = RE::NiPoint3{ 0.0f, 0.0f, 1.0f };
		const bool  skipSiblings = a_skipVolley != 0 && a_skipCaster != 0;
		for (auto& orb : g_orbs) {
			if (skipSiblings &&
			    orb.caster == a_skipCaster &&
			    orb.charge.gravityVolley == a_skipVolley) {
				continue;
			}
			auto to = a_origin - orb.pos;
			const float distSq = to.SqrLength();
			if (distSq > rangeSq) {
				continue;
			}
			if (a_kind == NudgeKind::Drag) {
				orb.speed *= std::clamp(1.0f - 1.8f * a_seconds, 0.35f, 1.0f);
				continue;
			}
			if (to.Unitize() <= 0.0f) {
				continue;
			}
			const float fall = 1.0f - std::sqrt(distSq) / std::max(a_radius, 1.0f);
			const float kick = a_accel * fall * a_seconds / std::max(8.0f, orb.mass);
			RE::NiPoint3 dir = to;
			if (a_kind == NudgeKind::Repel) {
				dir = to * -1.0f;
			} else if (a_kind == NudgeKind::Spin) {
				dir = {
					(to.y * up.z) - (to.z * up.y),
					(to.z * up.x) - (to.x * up.z),
					(to.x * up.y) - (to.y * up.x)
				};
				if (dir.Unitize() <= 0.0f) {
					continue;
				}
				dir = dir + (to * 0.22f);
				if (dir.Unitize() <= 0.0f) {
					continue;
				}
			} else if (a_kind == NudgeKind::Shear) {
				dir = {
					(up.y * to.z) - (up.z * to.y),
					(up.z * to.x) - (up.x * to.z),
					0.0f
				};
				if (dir.Unitize() <= 0.0f) {
					continue;
				}
			}
			auto vel = orb.dir * orb.speed + dir * (kick * 60.0f);
			const float speed = std::sqrt(vel.SqrLength());
			if (speed > 1.0f && vel.Unitize() > 0.0f) {
				orb.dir = vel;
				orb.speed = std::min(orb.speed + kick * 40.0f, speed);
			}
		}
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
			taken += Construct::TakePotential(orb.charge, frac);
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
		g_pending.clear();
	}

	void Clear()
	{
		for (auto& orb : g_orbs) {
			StopLoop(orb);
		}
		g_orbs.clear();
		g_pending.clear();
		g_tickTravel = 0.0f;
		g_haveImpact = false;
	}
}
