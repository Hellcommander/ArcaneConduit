#include "Meteorite.h"
#include "Muzzle.h"

#include "Audio.h"
#include "Config.h"
#include "Construct.h"
#include "DimRift.h"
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
#include "Chamber.h"
#include "LobbingGrenade.h"
#include "LiveProjectile.h"
#include "Spirally.h"
#include "Travel.h"
#include "Twining.h"
#include "Field.h"
#include "Kinetics.h"
#include "Motion.h"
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
#include <cctype>
#include <cmath>
#include <random>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ARC::Meteorite
{
	namespace
	{
		enum class Flavor : std::uint8_t
		{
			kVolley,
			kHail,
			kIron,
			kRain,
			kSeeker,
			kSeed,
			kMagnet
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

		struct Meteor
		{
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;

			RE::NiPoint3 pos;
			RE::NiPoint3 dir;
			float        spawnZ{ 0.0f };

			float mass{ 28.0f };
			float speed{ 0.0f };
			float radius{ 36.0f };
			float remaining{ 0.0f };
			float lifeScale{ 1.0f };
			float lifeSpan{ 0.0f };
			float thermal{ 18.0f };

			std::uint32_t ricochetsLeft{ 0 };
			std::uint32_t bounces{ 0 };
			std::uint8_t  generation{ 0 };
			std::uint32_t hydraGen{ 0 };
			std::uint32_t clusterBombGen{ 0 };
			std::uint32_t forkingGen{ 0 };
			bool          forkingGrew{ false };
			std::uint32_t splitterGen{ 0 };
			bool          splitterGrew{ false };
			float         age{ 0.0f };
			std::uint32_t pierceHits{ 0 };
			bool          seed{ false };
			bool          seek{ false };
			Travel::Motion travel{};
			std::uint32_t burstLeft{ 0 };
			Flavor        flavor{ Flavor::kVolley };

			Construct::Charge   charge{};
			Seeking::Guidance   guide{};
			Spirally::Helix     helix{};
			LobbingGrenade::Fuse grenade{};
			RE::TESFormID       twineId{ 0 };
			RE::NiPoint3        center;
			std::vector<Immune> immune;
		};

		std::vector<Meteor> g_meteors;
		std::vector<Meteor> g_pending;
		float               g_tickTravel{ 0.0f };
		float               g_overheat{ 1.0f };
		RE::NiPoint3        g_lastImpact{};
		bool                g_haveImpact{ false };

		[[nodiscard]] float ContactRadius(const Meteor& a_m) noexcept
		{
			if (a_m.lifeScale <= 1.001f || a_m.lifeSpan <= 0.01f) {
				return a_m.radius;
			}
			return a_m.radius * Chamber::Lerp(
				1.0f,
				a_m.lifeScale,
				Chamber::Grow01(a_m.age, a_m.lifeSpan));
		}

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

		void RememberImpact(const RE::NiPoint3& a_pos)
		{
			g_lastImpact = a_pos;
			g_haveImpact = true;
		}

		[[nodiscard]] bool IronSights()
		{
			auto* camera = RE::PlayerCamera::GetSingleton();
			if (!camera || !camera->currentState) {
				return false;
			}
			return camera->QCameraEquals(RE::CameraState::kIronSights);
		}

		[[nodiscard]] Flavor FlavorFromSpell(RE::SpellItem* a_spell)
		{
			if (!a_spell) {
				return Flavor::kVolley;
			}
			if (a_spell->HasKeywordString(Targeting::kBloomKeyword)) {
				return Flavor::kSeed;
			}
			if (a_spell->HasKeywordString(Targeting::kWellKeyword) ||
			    a_spell->HasKeywordString(Targeting::kFieldKeyword) ||
			    a_spell->HasKeywordString(Targeting::kOrbitKeyword)) {
				return Flavor::kRain;
			}
			if (a_spell->HasKeywordString(Targeting::kPullKeyword)) {
				return Flavor::kMagnet;
			}
			if (a_spell->HasKeywordString(Targeting::kClusterKeyword)) {
				return Flavor::kHail;
			}
			if (a_spell->HasKeywordString(Targeting::kBounceKeyword)) {
				return Flavor::kIron;
			}
			if (a_spell->HasKeywordString(Targeting::kHomingKeyword)) {
				return Flavor::kSeeker;
			}
			return Flavor::kVolley;
		}

		[[nodiscard]] bool HasHoming(
			RE::SpellItem*                     a_spell,
			const std::vector<RE::SpellItem*>* a_payloads)
		{
			if (a_spell && a_spell->HasKeywordString(Targeting::kHomingKeyword)) {
				return true;
			}
			if (a_payloads) {
				for (auto* payload : *a_payloads) {
					if (payload && payload->HasKeywordString(Targeting::kHomingKeyword)) {
						return true;
					}
				}
			}
			return false;
		}

		[[nodiscard]] Flavor FlavorOf(
			RE::SpellItem*                     a_spell,
			const std::vector<RE::SpellItem*>* a_payloads,
			std::string_view                   a_hint,
			bool                               a_fromImpact)
		{
			// Named grid runes win. Cluster Seed on an impact child is the
			// burst itself (a volley at the hit), not another seed.
			if (ContainsI(a_hint, "Hailstorm")) {
				return Flavor::kHail;
			}
			if (ContainsI(a_hint, "Iron Shot")) {
				return Flavor::kIron;
			}
			if (ContainsI(a_hint, "Molten Rain")) {
				return Flavor::kRain;
			}
			if (ContainsI(a_hint, "Seeker Cores") && !ContainsI(a_hint, "Hailstorm")) {
				return Flavor::kSeeker;
			}
			if (ContainsI(a_hint, "Cluster Seed") && !a_fromImpact) {
				return Flavor::kSeed;
			}

			if (auto flavor = FlavorFromSpell(a_spell); flavor != Flavor::kVolley) {
				return flavor;
			}
			if (a_payloads) {
				for (auto* payload : *a_payloads) {
					if (auto flavor = FlavorFromSpell(payload); flavor != Flavor::kVolley) {
						return flavor;
					}
				}
			}
			return Flavor::kVolley;
		}

		[[nodiscard]] float Energy(const Meteor& a_m)
		{
			return 0.5f * a_m.mass * a_m.speed * a_m.speed;
		}

		void DropTwine(Meteor& a_m)
		{
			if (a_m.twineId) {
				Twining::OnLost(a_m.twineId);
				a_m.twineId = 0;
			}
		}

		void InheritTwinePending(Meteor& a_parent, std::uint32_t a_spawned)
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
				return cfg.MeteorFriendlyDamage();
			case HitFaction::kCaster:
				return cfg.MeteorCasterDamage();
			default:
				return cfg.MeteorNeutralDamage();
			}
		}

		[[nodiscard]] float ShoveScale(HitFaction a_faction)
		{
			const auto& cfg = Config::Get();
			switch (a_faction) {
			case HitFaction::kEnemy:
				return 1.0f;
			case HitFaction::kFriendly:
				return cfg.MeteorFriendlyShove();
			case HitFaction::kCaster:
				return cfg.MeteorCasterShove();
			default:
				return cfg.MeteorNeutralShove();
			}
		}

		[[nodiscard]] bool TriggersAllowed(HitFaction a_faction)
		{
			if (Config::Get().MeteorTriggersOnFriendly()) {
				return true;
			}
			return a_faction == HitFaction::kEnemy;
		}

		[[nodiscard]] bool IsImmune(const Meteor& a_m, RE::TESFormID a_id)
		{
			return std::any_of(
				a_m.immune.begin(),
				a_m.immune.end(),
				[a_id](const Immune& a_entry) {
					return a_entry.id == a_id && a_entry.remaining > 0.0f;
				});
		}

		void MakeImmune(Meteor& a_m, RE::TESFormID a_id, float a_seconds)
		{
			for (auto& entry : a_m.immune) {
				if (entry.id == a_id) {
					entry.remaining = std::max(entry.remaining, a_seconds);
					return;
				}
			}
			a_m.immune.push_back({ a_id, a_seconds });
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
				aim.z += Config::Get().MeteorLaunchHeight() * 0.5f;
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
				}
				break;
			}
			cache.emplace(key, resolved);
			return resolved;
		}

		void ApplyPayloads(RE::Actor* a_caster, const Meteor& a_m, RE::Actor* a_victim)
		{
			if (!a_caster || !a_victim) {
				return;
			}
			if (auto* spell = a_m.spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_m.spell) : nullptr) {
				(void)VmBridge::CastSpell(a_caster, spell, a_victim);
			}
			for (const auto id : a_m.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
		}

		void Crater(Meteor& a_m, RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();
			if (cfg.MeteorCraterDuration() <= 0.0f || !a_caster) {
				return;
			}
			auto* spell = a_m.spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_m.spell) : nullptr;
			if (!spell) {
				return;
			}
			std::vector<RE::SpellItem*> payloads;
			for (const auto id : a_m.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					payloads.push_back(payload);
				}
			}
			(void)Field::AtPoint(
				a_caster,
				spell,
				a_m.pos,
				1,
				payloads.empty() ? nullptr : &payloads,
				cfg.MeteorCraterDuration() *
					(a_m.flavor == Flavor::kRain ? cfg.MeteorRainCraterMult() : 1.0f));
			Audio::Play("meteor_crater", a_m.pos, false);
		}

		void EnqueueShards(const Meteor& a_m, RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();
			if (a_m.generation > 0 || cfg.MeteorShards() == 0) {
				return;
			}
			if (a_m.flavor == Flavor::kSeed) {
				return;
			}

			const std::uint32_t want = static_cast<std::uint32_t>(std::max(
				1.0f,
				static_cast<float>(cfg.MeteorShards()) *
					(a_m.flavor == Flavor::kIron ? cfg.MeteorIronShardMult() : 1.0f)));
			const float         share = Energy(a_m) * cfg.MeteorShardShare() /
			                    static_cast<float>(std::max(1u, want));
			std::mt19937 rng{ std::random_device{}() };
			for (std::uint32_t i = 0; i < want; ++i) {
				if (g_meteors.size() + g_pending.size() >= cfg.MeteorMaxLive()) {
					break;
				}
				Meteor shard = a_m;
				shard.generation = 1;
				shard.seed = false;
				shard.burstLeft = 0;
				shard.mass = std::max(4.0f, a_m.mass * 0.28f);
				shard.radius = std::max(12.0f, a_m.radius * 0.45f);
				shard.remaining = std::min(a_m.remaining, cfg.MeteorLifetime() * 0.45f);
				shard.ricochetsLeft = 1;
				shard.dir = RandomCone(a_m.dir, 0.85f, rng);
				const float speed = std::sqrt(std::max(1.0f, (2.0f * share) / shard.mass)) *
				                    cfg.MeteorShardSpeed();
				shard.speed = speed;
				shard.thermal = a_m.thermal * 0.4f;
				const bool tagged = a_m.charge.seeking;
				shard.charge = Construct::Make(share, shard.mass);
				shard.charge.seeking = tagged;
				Seeking::Inherit(shard.guide, a_m.guide);
				if (a_m.charge.spirally || a_m.travel.spirally || a_m.travel.spiral) {
					shard.charge.spirally = a_m.charge.spirally || a_m.travel.spirally;
					Spirally::Inherit(
						shard.helix,
						a_m.helix,
						(6.2831853f * static_cast<float>(i)) / static_cast<float>(std::max(1u, want)));
				}
				(void)a_caster;
				shard.twineId = 0;
				shard.center = shard.pos;
				g_pending.push_back(std::move(shard));
			}
			Audio::Play("meteor_shatter", a_m.pos, false);
		}

		void EnqueueHydraHeads(const Meteor& a_m, RE::Actor* a_caster)
		{
			if (!a_caster || !Hydra::CanGrow(a_m.hydraGen)) {
				return;
			}
			const auto& cfg = Config::Get();
			const auto  heads = Hydra::HeadCount();
			if (!Hydra::PayGrow(a_caster, a_m.charge.arcane, heads, a_m.hydraGen)) {
				return;
			}
			const float strength = Hydra::HeadStrength();
			std::vector<RE::NiPoint3> dirs;
			Hydra::FillHeadDirs(
				a_caster,
				a_m.pos,
				a_m.dir,
				heads,
				Hydra::ResolvePattern(Hydra::Condition::Impact),
				dirs);
			std::uint32_t spawned = 0;
			for (const auto& dir : dirs) {
				if (g_meteors.size() + g_pending.size() >= cfg.MeteorMaxLive()) {
					break;
				}
				if (spawned >= Hydra::MaxLiveHeads()) {
					break;
				}
				Meteor child = a_m;
				child.hydraGen = a_m.hydraGen + 1;
				child.generation = 1;
				child.seed = false;
				child.burstLeft = 0;
				child.mass = std::max(4.0f, a_m.mass * strength);
				child.radius = std::max(10.0f, a_m.radius * std::sqrt(strength));
				child.remaining = std::max(0.20f, a_m.remaining * strength);
				child.speed = std::max(80.0f, a_m.speed * std::sqrt(strength));
				child.thermal = a_m.thermal * strength;
				const auto mut = Hydra::MutateHead(a_m.charge.material, spawned, a_m.hydraGen);
				child.speed *= mut.speedMul;
				child.radius = std::max(10.0f, child.radius * mut.radiusMul);
				child.charge.durability *= mut.durabilityMul;
				child.charge.maxDurability = child.charge.durability;
				if (mut.material) {
					child.charge.material = mut.material;
				}
				child.seek = child.seek || mut.seek;
				if (a_m.charge.seeking) {
					child.charge.seeking = true;
					Seeking::Inherit(child.guide, a_m.guide);
				}
				if (a_m.charge.spirally || a_m.travel.spirally || a_m.travel.spiral) {
					child.charge.spirally = a_m.charge.spirally || a_m.travel.spirally;
					Spirally::Inherit(
						child.helix,
						a_m.helix,
						(6.2831853f * static_cast<float>(spawned)) /
							static_cast<float>(std::max(1u, heads)));
				}
				child.dir = dir;
				child.pos = a_m.pos + dir * (child.radius * 2.0f);
				child.center = child.pos;
				child.twineId = 0;
				child.charge.arcane *= strength;
				child.charge.potential *= strength;
				g_pending.push_back(std::move(child));
				++spawned;
			}
			if (spawned > 0) {
				Hydra::Announce(a_m.pos);
			}
		}

		void EnqueueClusterBombHeads(const Meteor& a_m, RE::Actor* a_caster)
		{
			if (!a_caster || !ClusterBomb::CanSplit(a_m.clusterBombGen)) {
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
				a_m.pos,
				a_m.dir,
				subs,
				ClusterBomb::ResolvePattern(ClusterBomb::Condition::Break),
				dirs);
			std::uint32_t spawned = 0;
			for (const auto& dir : dirs) {
				if (g_meteors.size() + g_pending.size() >= cfg.MeteorMaxLive()) {
					break;
				}
				if (spawned >= ClusterBomb::MaxLiveSubs()) {
					break;
				}
				Meteor child = a_m;
				child.clusterBombGen = a_m.clusterBombGen + 1;
				child.hydraGen = 0;
				child.generation = 1;
				child.seed = false;
				child.burstLeft = 0;
				child.mass = std::max(4.0f, a_m.mass * even);
				child.radius = std::max(10.0f, a_m.radius * std::sqrt(even));
				child.remaining = std::max(0.20f, a_m.remaining * even);
				child.speed = std::max(80.0f, a_m.speed * speedShare);
				child.thermal = a_m.thermal * strength;
				child.dir = dir;
				child.pos = a_m.pos + dir * (child.radius * 2.0f);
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
				ClusterBomb::Announce(a_m.pos);
			}
		}

		void EnqueueForkingHeads(Meteor& a_m, RE::Actor* a_caster, Forking::Condition a_condition)
		{
			if (!a_caster || a_m.forkingGrew) {
				return;
			}
			Forking::NativeShare share;
			if (!Forking::PrepareNativeSplit(
					a_caster, a_m.pos, a_m.dir, a_m.forkingGen, a_condition, share)) {
				return;
			}
			const auto& cfg = Config::Get();
			std::uint32_t spawned = 0;
			for (const auto& dir : share.dirs) {
				if (g_meteors.size() + g_pending.size() >= cfg.MeteorMaxLive()) {
					break;
				}
				if (spawned >= Forking::MaxLiveHeads()) {
					break;
				}
				Meteor child = a_m;
				child.forkingGen = a_m.forkingGen + 1;
				child.forkingGrew = false;
				child.hydraGen = 0;
				child.clusterBombGen = 0;
				child.generation = 1;
				child.seed = false;
				child.burstLeft = 0;
				child.mass = std::max(4.0f, a_m.mass * share.even);
				child.radius = std::max(10.0f, a_m.radius * std::sqrt(share.even));
				child.remaining = std::max(0.20f, a_m.remaining * share.even);
				child.speed = std::max(80.0f, a_m.speed * share.speedShare);
				child.thermal = a_m.thermal * share.strength;
				child.age = 0.0f;
				child.dir = dir;
				child.pos = a_m.pos + dir * (child.radius * 2.0f);
				child.center = child.pos;
				child.twineId = 0;
				child.charge.arcane *= share.strength;
				child.charge.potential *= share.strength;
				child.charge.durability *= share.strength;
				child.charge.maxDurability = child.charge.durability;
				g_pending.push_back(std::move(child));
				++spawned;
			}
			InheritTwinePending(a_m, spawned);
			if (spawned > 0) {
				a_m.forkingGrew = true;
			}
		}

		void EnqueueSplitterChildren(Meteor& a_m, RE::Actor* a_caster, Splitter::Condition a_condition)
		{
			if (!a_caster || a_m.splitterGrew) {
				return;
			}
			Splitter::NativeShare share;
			if (!Splitter::PrepareNativeSplit(
					a_caster, a_m.pos, a_m.dir, a_m.splitterGen, a_condition, share)) {
				return;
			}
			const auto& cfg = Config::Get();
			std::uint32_t spawned = 0;
			for (const auto& dir : share.dirs) {
				if (g_meteors.size() + g_pending.size() >= cfg.MeteorMaxLive()) {
					break;
				}
				if (spawned >= Splitter::MaxLiveChildren()) {
					break;
				}
				Meteor child = a_m;
				child.splitterGen = a_m.splitterGen + 1;
				child.splitterGrew = false;
				child.hydraGen = 0;
				child.clusterBombGen = 0;
				child.forkingGen = 0;
				child.generation = 1;
				child.seed = false;
				child.burstLeft = 0;
				child.mass = std::max(4.0f, a_m.mass * share.even);
				child.radius = std::max(10.0f, a_m.radius * std::sqrt(share.even));
				child.remaining = std::max(0.20f, a_m.remaining * share.even);
				child.speed = std::max(80.0f, a_m.speed * share.speedShare);
				child.thermal = a_m.thermal * share.strength;
				child.age = 0.0f;
				child.dir = dir;
				child.pos = a_m.pos + dir * (child.radius * 2.0f);
				child.center = child.pos;
				child.twineId = 0;
				child.charge.arcane *= share.strength;
				child.charge.potential *= share.strength;
				child.charge.durability *= share.strength;
				child.charge.maxDurability = child.charge.durability;
				g_pending.push_back(std::move(child));
				++spawned;
			}
			InheritTwinePending(a_m, spawned);
			if (spawned > 0) {
				a_m.splitterGrew = true;
			}
		}

		void EnqueueBurst(const Meteor& a_seed)
		{
			const auto& cfg = Config::Get();
			const std::uint32_t want = std::max(1u, a_seed.burstLeft);
			std::mt19937        rng{ std::random_device{}() };
			const float         share = (a_seed.charge.potential + Energy(a_seed)) /
			                    static_cast<float>(want);
			for (std::uint32_t i = 0; i < want; ++i) {
				if (g_meteors.size() + g_pending.size() >= cfg.MeteorMaxLive()) {
					break;
				}
				Meteor child = a_seed;
				child.seed = false;
				child.seek = false;
				child.burstLeft = 0;
				child.generation = 0;
				child.flavor = Flavor::kVolley;
				child.mass = std::max(4.0f, a_seed.mass / static_cast<float>(want));
				child.radius = std::max(12.0f, a_seed.radius * 0.55f);
				child.dir = RandomCone(a_seed.dir, 0.95f, rng);
				child.speed = cfg.MeteorSpeed() * cfg.MeteorShardSpeed();
				child.remaining = cfg.MeteorLifetime() * 0.7f;
				child.thermal = a_seed.thermal * 0.7f;
				child.charge = Construct::Make(share, child.mass);
				if (a_seed.charge.seeking) {
					child.charge.seeking = true;
					Seeking::Inherit(child.guide, a_seed.guide);
				}
				if (child.travel.spirally || a_seed.travel.spiral) {
					child.charge.spirally = child.travel.spirally;
					Spirally::Inherit(
						child.helix,
						a_seed.helix,
						(6.2831853f * static_cast<float>(i)) / static_cast<float>(std::max(1u, want)));
				}
				child.twineId = 0;
				child.center = child.pos;
				g_pending.push_back(std::move(child));
			}
			Audio::Play("meteor_spawn", a_seed.pos, false);
		}

		void Break(Meteor& a_m, RE::Actor* a_caster, bool a_kineticSpent)
		{
			const auto& cfg = Config::Get();
			if (a_m.seed && a_m.burstLeft > 0) {
				EnqueueBurst(a_m);
			} else {
				EnqueueShards(a_m, a_caster);
			}
			EnqueueHydraHeads(a_m, a_caster);
			EnqueueClusterBombHeads(a_m, a_caster);
			EnqueueForkingHeads(a_m, a_caster, Forking::Condition::Impact);
			EnqueueSplitterChildren(a_m, a_caster, Splitter::Condition::Impact);
			DropTwine(a_m);
			if (a_m.charge.gravityMatrix || GravityMatrix::Active() || GravityMatrix::Armed()) {
				(void)GravityMatrix::OpenField(
					a_caster,
					a_m.pos,
					a_m.charge.arcane,
					a_m.charge.potential,
					GravityMatrix::Condition::Impact,
					a_m.charge.material,
					false,
					a_m.charge.gravityVolley);
			}
			if (a_m.charge.energyLeach || EnergyLeach::Live()) {
				(void)EnergyLeach::HarvestAt(
					a_caster, a_m.pos, 0.0f, a_m.charge.arcane, &a_m.charge);
			}
			if (a_m.charge.devouringChaos || DevouringChaos::Active() || DevouringChaos::Armed()) {
				(void)DevouringChaos::OpenField(
					a_caster,
					a_m.pos,
					a_m.charge.arcane,
					a_m.charge.potential,
					DevouringChaos::Condition::Impact,
					a_m.charge.material,
					false);
			}

			const float potential = a_m.charge.potential +
			                        (a_kineticSpent ? 0.0f : Energy(a_m));
			const float arcane = a_m.charge.arcane * cfg.MeteorBreakArcaneShare() *
			                     (a_m.flavor == Flavor::kIron ? 1.6f : 1.0f);
			if (!Groundburst::TryBurst(a_caster, a_m.pos, &a_m.charge, potential, true)) {
				Construct::Dump(a_caster, a_m.pos, arcane, potential);
			}

			const float durFrac =
				(a_m.charge.maxDurability > 0.0f) ?
					(a_m.charge.durability / a_m.charge.maxDurability) :
					0.0f;
			if (durFrac <= cfg.MeteorEntropyThreshold()) {
				Crater(a_m, a_caster);
			} else if (cfg.MeteorCraterDuration() > 0.0f) {
				Crater(a_m, a_caster);
			}

			a_m.charge = {};
			Audio::Play("meteor_break", a_m.pos, false);
		}

		void Strike(Meteor& a_m, RE::Actor* a_caster, RE::Actor* a_victim)
		{
			const auto& cfg = Config::Get();
			const auto  faction = FactionOf(a_caster, a_victim);
			const float energy = Energy(a_m);
			const float bounce = 1.0f + (static_cast<float>(a_m.bounces) * cfg.MeteorRicochetBonus());
			float scale = DamageScale(faction);
			if (a_m.forkingGen && faction != HitFaction::kEnemy) {
				scale *= Forking::FriendlyScale(a_caster, a_victim);
			}
			if (a_m.splitterGen && faction != HitFaction::kEnemy) {
				scale *= Splitter::FriendlyScale(a_caster, a_victim);
			}
			const float damage = std::min(
				((energy * cfg.MeteorEnergyToDamage() * bounce) +
				 (a_m.thermal * g_overheat)) *
					scale,
				cfg.MeteorMaxDamage() * scale);
			const float hurt = a_m.charge.piercing ?
				Piercing::ScaleDamage(a_caster, a_victim, damage) :
				damage;
			const float resonated = a_m.twineId ?
				hurt * Twining::Resonance(a_m.twineId) :
				hurt;

			if (resonated > 0.5f) {
				Kinetics::ApplyDamage(a_victim, resonated);
			}
			if (faction == HitFaction::kEnemy) {
				ApplyPayloads(a_caster, a_m, a_victim);
			}

			const float shove = std::clamp(
				energy * cfg.MeteorEnergyToShove() * ShoveScale(faction) * bounce *
					(a_m.flavor == Flavor::kIron ? cfg.MeteorIronShoveMult() : 1.0f),
				0.5f,
				24.0f);
			if (shove > 0.5f) {
				(void)Motion::Shove(a_caster, a_victim, shove);
				float knockdown = cfg.MeteorKnockdownImpulse();
				if (a_m.flavor == Flavor::kHail) {
					knockdown *= cfg.MeteorHailKnockdownMult();
				}
				if (faction == HitFaction::kEnemy && energy >= knockdown) {
					(void)Motion::Limp(a_victim);
				}
				if (faction == HitFaction::kEnemy) {
					Kinetics::Track(a_victim, a_caster);
				}
			}

			if (TriggersAllowed(faction)) {
				Triggers::ReportImpact();
			}
			RememberImpact(a_m.pos);
			Triggers::RememberHit(a_m.pos);
			Audio::Play("meteor_hit", a_m.pos, false);

			const float stress = cfg.MeteorImpactStress() *
			                     ((faction == HitFaction::kEnemy) ? 1.0f : 0.25f);
			if (stress > 0.0f && Construct::Stress(a_m.charge, stress)) {
				Break(a_m, a_caster, true);
			}

			MakeImmune(a_m, a_victim->GetFormID(), cfg.MeteorHitCooldown());
			if (a_m.charge.seeking) {
				Seeking::OnHit(a_m.guide, a_victim);
			}
			if (a_m.twineId) {
				Twining::OnHit(a_m.twineId, a_victim->GetPosition());
			}
		}

		[[nodiscard]] bool Ricochet(Meteor& a_m, RE::Actor* a_caster, RE::Actor* a_victim)
		{
			const auto& cfg = Config::Get();
			auto        normal = a_m.pos - a_victim->GetPosition();
			normal.z *= 0.35f;
			if (normal.Unitize() <= 0.0f) {
				normal = { -a_m.dir.x, -a_m.dir.y, 0.2f };
				(void)normal.Unitize();
			}

			const float dot = a_m.dir.Dot(normal);
			a_m.dir = a_m.dir - (normal * (2.0f * dot));
			if (a_m.dir.Unitize() <= 0.0f) {
				return false;
			}

			a_m.speed *= std::clamp(cfg.MeteorRestitution(), 0.0f, 1.0f);
			if (a_m.ricochetsLeft == 0) {
				return false;
			}
			--a_m.ricochetsLeft;
			++a_m.bounces;

			if (TriggersAllowed(FactionOf(a_caster, a_victim))) {
				Triggers::ReportImpact();
			}
			return true;
		}

		void Steer(Meteor& a_m, RE::Actor* a_caster, float a_seconds)
		{
			if (!a_m.seek) {
				return;
			}
			const auto& cfg = Config::Get();
			float       turn = cfg.MeteorHomingTurn();
			if (a_m.flavor == Flavor::kSeeker || a_m.seek) {
				turn = std::max(turn, cfg.MeteorSeekerTurn());
			}
			if (turn <= 0.0f) {
				return;
			}

			RE::Actor* target = nullptr;
			float      best = cfg.MeteorHomingRange();
			const auto nearby = Targeting::ActorsNearPoint(
				a_caster,
				a_m.pos,
				cfg.MeteorHomingRange(),
				a_caster);
			for (auto* candidate : nearby) {
				if (!candidate || !candidate->IsHostileToActor(a_caster)) {
					continue;
				}
				const float dist = a_m.pos.GetDistance(candidate->GetPosition());
				if (dist < best) {
					best = dist;
					target = candidate;
				}
			}
			if (!target) {
				target = Targeting::CombatTarget(a_caster);
			}
			if (!target) {
				return;
			}

			auto wanted = target->GetPosition() - a_m.pos;
			wanted.z += cfg.MeteorLaunchHeight() * 0.25f;
			if (wanted.Unitize() <= 0.0f) {
				return;
			}
			const float step = std::clamp(turn * a_seconds, 0.0f, 1.0f);
			auto        blended = a_m.dir + ((wanted - a_m.dir) * step);
			if (blended.Unitize() > 0.0f) {
				a_m.dir = blended;
			}
		}

		void MagnetTick(Meteor& a_m, RE::Actor* a_caster, float a_seconds)
		{
			if (a_m.flavor != Flavor::kMagnet) {
				return;
			}
			const auto& cfg = Config::Get();
			const auto  nearby = Targeting::ActorsNearPoint(
				a_caster,
				a_m.pos,
				cfg.MeteorPullRange(),
				nullptr);
			for (auto* actor : nearby) {
				if (!actor || actor == a_caster) {
					continue;
				}
				(void)Motion::Yank(actor, a_caster, cfg.MeteorPullForce() * a_seconds);
				a_m.mass += cfg.MeteorPullMassGain() * a_seconds;
			}
		}

		void DensityPull(RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();
			if (cfg.MeteorPullDensity() == 0 || g_meteors.size() < cfg.MeteorPullDensity()) {
				return;
			}

			RE::NiPoint3 centroid{};
			for (const auto& m : g_meteors) {
				centroid = centroid + m.pos;
			}
			centroid = centroid * (1.0f / static_cast<float>(g_meteors.size()));

			std::uint32_t packed = 0;
			for (const auto& m : g_meteors) {
				if (m.pos.GetDistance(centroid) <= cfg.MeteorPullRange()) {
					++packed;
				}
			}
			if (packed < cfg.MeteorPullDensity()) {
				return;
			}

			const auto nearby = Targeting::ActorsNearPoint(
				a_caster,
				centroid,
				cfg.MeteorPullRange(),
				a_caster);
			for (auto* actor : nearby) {
				if (!actor || !actor->IsHostileToActor(a_caster)) {
					continue;
				}
				(void)Motion::Yank(actor, a_caster, cfg.MeteorPullForce());
			}
			for (auto& m : g_meteors) {
				(void)Construct::TakePotential(m.charge, 0.08f);
			}
		}

		void FlushPending()
		{
			for (auto& m : g_pending) {
				if (g_meteors.size() >= Config::Get().MeteorMaxLive()) {
					break;
				}
				g_meteors.push_back(std::move(m));
			}
			g_pending.clear();
		}

		Meteor MakeMeteor(
			RE::Actor*                         a_caster,
			RE::SpellItem*                     a_spell,
			Flavor                             a_flavor,
			float                              a_share,
			const RE::NiPoint3&                a_origin,
			const RE::NiPoint3&                a_dir,
			const std::vector<RE::SpellItem*>* a_payloads,
			float                              a_speedJitter)
		{
			const auto& cfg = Config::Get();
			Meteor      m;
			m.caster = a_caster->GetFormID();
			m.spell = a_spell->GetFormID();
			m.flavor = a_flavor;
			m.pos = a_origin;
			m.center = a_origin;
			m.spawnZ = a_origin.z;
			m.dir = a_dir;
			m.mass = cfg.MeteorMass();
			m.speed = cfg.MeteorSpeed() * a_speedJitter;
			m.radius = cfg.MeteorRadius();
			m.remaining = cfg.FormLifeSeconds(a_spell);
			m.thermal = cfg.MeteorThermalDamage();
			m.ricochetsLeft = cfg.MeteorRicochets();

			switch (a_flavor) {
			case Flavor::kHail:
				m.mass *= cfg.MeteorHailMassMult();
				m.speed *= cfg.MeteorHailSpeedMult();
				m.radius *= 0.7f;
				m.remaining *= 0.75f;
				m.ricochetsLeft = std::max(1u, m.ricochetsLeft / 2);
				break;
			case Flavor::kIron:
				m.mass *= cfg.MeteorIronMassMult();
				m.speed *= cfg.MeteorIronSpeedMult();
				m.radius *= 1.25f;
				m.ricochetsLeft += 2;
				m.thermal *= 0.7f;
				break;
			case Flavor::kRain:
				m.thermal *= 1.6f;
				m.speed *= 0.55f;
				m.ricochetsLeft = 0;
				break;
			case Flavor::kSeeker:
				m.speed *= 0.9f;
				break;
			case Flavor::kMagnet:
				m.mass *= 1.15f;
				m.speed *= 0.85f;
				break;
			default:
				break;
			}
			LiveProjectile::ApplyKineticTune(m.speed, m.mass);
			m.remaining += Spirally::ExtraLife();
			m.lifeSpan = m.remaining;
			m.lifeScale = LiveProjectile::TuneLifeScale();
			if (m.lifeScale < 1.0f) {
				m.lifeScale = 1.0f;
			}

			if (a_payloads) {
				for (auto* payload : *a_payloads) {
					if (payload && payload != a_spell) {
						m.payloads.push_back(payload->GetFormID());
					}
				}
			}
			m.charge = Construct::Make(a_share, m.mass);
			if (a_flavor == Flavor::kHail) {
				m.charge.maxDurability *= cfg.MeteorHailDurabilityMult();
				m.charge.durability = m.charge.maxDurability;
			}
			if (m.charge.hydra || Hydra::Active()) {
				m.hydraGen = 1;
			}
			if (m.charge.clusterBomb || ClusterBomb::Active()) {
				m.clusterBombGen = 1;
			}
			if (m.charge.forking || Forking::Active()) {
				m.forkingGen = 1;
			}
			if (m.charge.splitter || Splitter::Active()) {
				m.splitterGen = 1;
			}
			if (m.charge.seeking || Seeking::Wanted()) {
				m.charge.seeking = true;
				m.charge.seekTurnMul = Seeking::TurnMulNow();
				m.guide.turnMul = m.charge.seekTurnMul;
			}
			if (m.charge.piercing || Piercing::Active()) {
				m.charge.piercing = true;
			}
			m.travel = Travel::ReadMotion(a_spell, a_payloads);
			if (m.travel.spirally) {
				m.charge.spirally = true;
			}
			if (a_flavor != Flavor::kRain &&
			    (m.charge.grenade || LobbingGrenade::Active())) {
				(void)LobbingGrenade::Launch(m.dir, m.speed, m.grenade, false);
			}
			return m;
		}
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		std::string_view                   a_flavorHint,
		const RE::NiPoint3*                a_origin)
	{
		if (!a_caster || !a_spell) {
			return false;
		}

		const auto& cfg = Config::Get();
		if (!cfg.MeteorEnabled()) {
			return false;
		}

		const bool          fromImpact = a_origin != nullptr;
		const auto          flavor = FlavorOf(a_spell, a_payloads, a_flavorHint, fromImpact);
		const bool          seek = flavor == Flavor::kSeeker ||
		                  ContainsI(a_flavorHint, "Seeker Cores") ||
		                  HasHoming(a_spell, a_payloads);
		const std::uint32_t emitters = std::max<std::uint32_t>(1, a_projectiles);
		float               countMul = 1.0f;
		if (flavor == Flavor::kHail) {
			countMul = cfg.MeteorHailCountMult();
		} else if (flavor == Flavor::kIron) {
			countMul = cfg.MeteorIronCountMult();
		}

		std::uint32_t want = static_cast<std::uint32_t>(
			std::max(1.0f, static_cast<float>(emitters * cfg.MeteorPerEmitter()) * countMul));
		if (flavor == Flavor::kSeed) {
			want = 1;
		}
		const bool twine = Twining::Active() && flavor != Flavor::kSeed;
		if (twine) {
			want = 2;
		}
		want = std::min(want, static_cast<std::uint32_t>(cfg.MeteorMaxLive()));

		while (g_meteors.size() + want > cfg.MeteorMaxLive()) {
			if (g_meteors.empty()) {
				break;
			}
			auto* oldest = g_meteors.front().caster ?
			               RE::TESForm::LookupByID<RE::Actor>(g_meteors.front().caster) :
			               nullptr;
			Break(g_meteors.front(), oldest, false);
			g_meteors.erase(g_meteors.begin());
		}
		FlushPending();

		if (g_meteors.size() + want > cfg.MeteorMaxLive()) {
			return false;
		}

		const float paid = Construct::LastCost();
		const float share = paid / static_cast<float>(std::max(1u, want));
		auto        origin = a_caster->GetPosition();
		origin.z += cfg.MeteorLaunchHeight();
		origin = Muzzle::From(a_caster, origin);
		auto heading = AimFrom(a_caster, origin);

		if (flavor == Flavor::kRain) {
			if (fromImpact) {
				origin = *a_origin;
			} else if (auto* target = Targeting::CombatTarget(a_caster)) {
				origin = target->GetPosition();
			} else {
				origin = origin + (heading * 600.0f);
				origin.z = a_caster->GetPosition().z;
			}
			origin.z += cfg.MeteorRainHeight();
			heading = { 0.0f, 0.0f, -1.0f };
		} else if (fromImpact) {
			origin = *a_origin;
			heading = { 0.0f, 0.0f, 1.0f };
		}

		std::mt19937                          rng{ std::random_device{}() };
		std::uniform_real_distribution<float> speedJitter(0.86f, 1.14f);
		float spread = cfg.MeteorConeSpread();
		if (flavor == Flavor::kRain) {
			spread *= cfg.MeteorRainSpreadMult();
		} else if (seek) {
			spread *= cfg.MeteorSeekerSpreadMult();
		} else if (fromImpact) {
			spread = std::max(spread, 0.85f);
		}

		const std::uint32_t burst = static_cast<std::uint32_t>(
			std::max(1.0f, static_cast<float>(emitters * cfg.MeteorPerEmitter()) * countMul));

		auto launch = [&](float a_share, const RE::NiPoint3& a_spawn, const RE::NiPoint3& a_dir, float a_jitter) {
			auto m = MakeMeteor(
				a_caster,
				a_spell,
				flavor,
				a_share,
				a_spawn,
				a_dir,
				a_payloads,
				a_jitter);
			m.seek = seek;
			if (flavor == Flavor::kSeed) {
				m.seed = true;
				m.burstLeft = burst;
				m.speed *= 0.75f;
				m.mass *= 1.8f;
			}
			return m;
		};

		if (twine) {
			const float shareA = Twining::ShareA();
			auto        mA = launch(paid * shareA, origin, heading, 1.0f);
			auto        mB = launch(paid * (1.0f - shareA), origin, heading, 1.0f);
			mA.mass *= shareA;
			mB.mass *= (1.0f - shareA);
			mA.twineId = Twining::AllocId();
			mB.twineId = Twining::AllocId();
			const float pe =
				std::max(mA.charge.potential, mB.charge.potential) *
				static_cast<float>(emitters);
			mA.charge.potential = pe * shareA;
			mB.charge.potential = pe * (1.0f - shareA);
			Twining::Bind(
				mA.twineId,
				mB.twineId,
				origin,
				heading,
				std::sqrt(static_cast<float>(emitters)));
			g_meteors.push_back(std::move(mA));
			g_meteors.push_back(std::move(mB));
		} else {
			for (std::uint32_t i = 0; i < want; ++i) {
				auto spawn = origin;
				if (flavor == Flavor::kRain && want > 1) {
					const float ring = 280.0f * spread * static_cast<float>(emitters);
					const float ang = (6.2831853f * static_cast<float>(i)) /
					                  static_cast<float>(want);
					spawn.x += std::cos(ang) * ring;
					spawn.y += std::sin(ang) * ring;
				}
				auto m = launch(
					share,
					spawn,
					RandomCone(heading, spread, rng),
					speedJitter(rng));
				Orbit::Seed seed;
				seed.caster = a_caster;
				seed.spell = a_spell;
				seed.payloads = a_payloads;
				seed.pos = m.pos;
				seed.dir = m.dir;
				seed.mass = m.mass;
				seed.speed = m.speed;
				seed.hitRadius = m.radius;
				seed.remaining = m.remaining;
				if (!Orbit::Capture(seed)) {
					g_meteors.push_back(std::move(m));
				}
			}
		}

		if (const auto hazard = HazardFor(a_spell)) {
			(void)VmBridge::PlaceHazardAt(hazard, a_caster, origin);
		}
		Construct::Spawn(a_caster, cfg.MeteorLifetime());
		Audio::Play("meteor_spawn", origin, false);

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[Meteorite] {} from '{}' flavor {} x{}",
				want,
				a_spell->GetFullName(),
				static_cast<int>(flavor),
				emitters);
		}
		return true;
	}

	void Update(float a_seconds)
	{
		if (g_meteors.empty() || a_seconds <= 0.0f) {
			return;
		}

		const auto& cfg = Config::Get();
		g_overheat = 1.0f;
		if (cfg.MeteorSustainEssence() > 0.0f && IronSights()) {
			auto* player = Essence::PlayerActor();
			if (player && Essence::Spend(player, cfg.MeteorSustainEssence() * a_seconds)) {
				g_overheat = cfg.MeteorOverheatMult();
			}
		}

		float tickMax = 0.0f;
		RE::Actor* pullCaster = nullptr;

		for (auto it = g_meteors.begin(); it != g_meteors.end();) {
			auto& m = *it;
			m.remaining -= a_seconds;
			m.age += a_seconds;
			Construct::TickLife(m.charge, a_seconds, std::max(m.remaining, 0.0f));

			auto* casterEarly = m.caster ? RE::TESForm::LookupByID<RE::Actor>(m.caster) : nullptr;
			if (casterEarly && m.forkingGen) {
				Forking::Condition cond = Forking::Condition::Timer;
				if (Forking::PickMidair(m.age, m.forkingGen, casterEarly, m.pos, cond)) {
					EnqueueForkingHeads(m, casterEarly, cond);
					if (m.forkingGrew) {
						DropTwine(m);
						m.charge = {};
						it = g_meteors.erase(it);
						continue;
					}
				}
			}
			if (casterEarly && m.splitterGen) {
				Splitter::Condition cond = Splitter::Condition::Distance;
				if (Splitter::PickMidair(
						m.age, m.splitterGen, casterEarly, m.pos, m.age * m.speed, cond)) {
					EnqueueSplitterChildren(m, casterEarly, cond);
					if (m.splitterGrew) {
						DropTwine(m);
						m.charge = {};
						it = g_meteors.erase(it);
						continue;
					}
				}
			}

			if (m.remaining <= 0.0f || !Construct::Alive(m.charge)) {
				auto* caster = m.caster ? RE::TESForm::LookupByID<RE::Actor>(m.caster) : nullptr;
				Break(m, caster, false);
				it = g_meteors.erase(it);
				continue;
			}

			auto* caster = RE::TESForm::LookupByID<RE::Actor>(m.caster);
			if (!caster) {
				Break(m, nullptr, false);
				it = g_meteors.erase(it);
				continue;
			}
			pullCaster = caster;

			for (auto& entry : m.immune) {
				entry.remaining -= a_seconds;
			}

			const bool twined = m.twineId != 0;
			const bool twineLeader = twined && Twining::IsLeader(m.twineId);
			if (twined && twineLeader) {
				m.pos = m.center;
			}

			if ((!twined || twineLeader) && m.charge.seeking) {
				(void)Seeking::Tick(
					caster,
					m.pos,
					m.dir,
					m.speed,
					a_seconds,
					m.guide,
					&m.charge.arcane);
			} else if (!twined || twineLeader) {
				Steer(m, caster, a_seconds);
			}
			if (!twined || twineLeader) {
				MagnetTick(m, caster, a_seconds);

				if (LobbingGrenade::OwnsGravity(m.grenade)) {
					if (LobbingGrenade::Tick(
							caster,
							m.pos,
							m.dir,
							m.speed,
							a_seconds,
							m.grenade)) {
						Break(m, caster, false);
						it = g_meteors.erase(it);
						continue;
					}
				} else {
					auto vel = m.dir * m.speed;
					vel.z -= cfg.MeteorGravity() * a_seconds;
					m.speed = vel.Length();
					if (m.speed > 0.01f) {
						m.dir = vel * (1.0f / m.speed);
					}
				}

				Travel::Overlay(
					caster,
					m.pos,
					m.dir,
					a_seconds,
					m.mass,
					cfg.MeteorLaunchHeight(),
					&m.charge.arcane,
					m.helix,
					m.charge.wild,
					m.seek || m.charge.seeking,
					m.travel);
			}
			m.speed *= std::exp(-cfg.MeteorDrag() * a_seconds);

			const auto from = m.pos;
			if (twined) {
				if (twineLeader) {
					if (m.charge.spirally) {
						Travel::Spin(
							m.dir,
							m.helix,
							a_seconds,
							cfg.SpirallySpinRate(),
							cfg.SpirallyRadius(),
							Travel::ChargeMul(m.charge.arcane, m.mass),
							&m.charge.arcane,
							m.charge.wild);
					}
					if (!DimRift::Warp(m.pos, m.dir, m.speed, m.mass, a_seconds)) {
						m.pos = m.pos + (m.dir * (m.speed * a_seconds));
					}
					m.center = m.pos;
				}
				const auto off = Twining::Tick(m.twineId, m.center, m.dir, a_seconds);
				m.pos = m.center + off;
			} else if (m.charge.spirally) {
				(void)Spirally::Tick(
					caster,
					m.pos,
					m.dir,
					m.speed,
					a_seconds,
					m.helix,
					&m.charge.arcane,
					m.mass,
					m.charge.wild);
				(void)DimRift::Warp(m.pos, m.dir, m.speed, m.mass, a_seconds);
			} else if (!DimRift::Warp(m.pos, m.dir, m.speed, m.mass, a_seconds)) {
				m.pos = m.pos + (m.dir * (m.speed * a_seconds));
			}
			const float stepped = from.GetDistance(m.pos);
			tickMax = std::max(tickMax, stepped);

			bool ground = m.pos.z < (m.spawnZ - cfg.MeteorGroundDrop());
			if (m.flavor == Flavor::kRain) {
				ground = ground || (m.dir.z < -0.2f && m.pos.z < (m.spawnZ - cfg.MeteorRainHeight() * 0.85f));
			}

			const float contact = ContactRadius(m);
			const auto midpoint = from + ((m.pos - from) * 0.5f);
			const auto nearby = Targeting::ActorsNearPoint(
				caster,
				midpoint,
				contact + (stepped * 0.5f),
				cfg.MeteorHurtsCaster() ? nullptr : caster);

			RE::Actor* struck = nullptr;
			float      first = 2.0f;
			for (auto* victim : nearby) {
				if (!victim || victim->IsDead() || IsImmune(m, victim->GetFormID())) {
					continue;
				}
				const auto hit = ClosestOnSegment(victim->GetPosition(), from, m.pos);
				if (hit.distance <= contact && hit.along < first) {
					first = hit.along;
					struck = victim;
				}
			}

			if (struck) {
				m.pos = from + ((m.pos - from) * first);
				const auto faction = FactionOf(caster, struck);
				const bool allyGhost = m.charge.piercing && caster &&
					!Piercing::MayHitAlly(caster, struck);
				if (!allyGhost) {
					Strike(m, caster, struck);
				}

				if (!allyGhost && !Construct::Alive(m.charge)) {
					it = g_meteors.erase(it);
					continue;
				}

				bool spent = true;
				if (m.seed) {
					spent = true;
				} else if (m.charge.piercing) {
					if (caster && !Piercing::MayHitAlly(caster, struck)) {
						MakeImmune(m, struck->GetFormID(), cfg.MeteorHitCooldown());
					}
					const auto after = Piercing::ConsumeHit(
						caster,
						struck,
						m.pierceHits,
						m.speed,
						&m.charge.potential,
						m.pos,
						m.dir);
					spent = after == Piercing::After::Stop;
					if (after == Piercing::After::Ricochet) {
						spent = !Ricochet(m, caster, struck);
					}
				} else if (faction != HitFaction::kEnemy && !cfg.MeteorShatterOnFriendly()) {
					spent = false;
				} else if (m.ricochetsLeft > 0) {
					spent = !Ricochet(m, caster, struck);
				}
				if (spent) {
					Break(m, caster, true);
					it = g_meteors.erase(it);
					continue;
				}
			} else if (ground) {
				if (LobbingGrenade::OwnsGravity(m.grenade) &&
				    !LobbingGrenade::OnHit(m.dir, m.speed, m.grenade)) {
					m.pos.z = m.spawnZ - cfg.MeteorGroundDrop() + 6.0f;
				} else {
					RememberImpact(m.pos);
					Break(m, caster, false);
					it = g_meteors.erase(it);
					continue;
				}
			}

			++it;
		}

		if (pullCaster) {
			DensityPull(pullCaster);
		}
		FlushPending();
		g_tickTravel += tickMax;
	}

	std::size_t Count()
	{
		return g_meteors.size();
	}

	float TotalPotential()
	{
		float total = 0.0f;
		for (const auto& m : g_meteors) {
			total += m.charge.potential;
			total += Energy(m);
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
		for (auto& m : g_meteors) {
			taken += Construct::TakePotential(m.charge, frac);
			const float bleed = Energy(m) * frac;
			m.speed *= std::sqrt(std::max(0.0f, 1.0f - frac));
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
		for (auto& m : g_meteors) {
			auto* caster = m.caster ? RE::TESForm::LookupByID<RE::Actor>(m.caster) : nullptr;
			Break(m, caster, false);
		}
		g_meteors.clear();
		FlushPending();
		g_meteors.clear();
	}

	void Clear()
	{
		g_meteors.clear();
		g_pending.clear();
		g_tickTravel = 0.0f;
		g_overheat = 1.0f;
		g_haveImpact = false;
	}

	bool LastImpact(RE::NiPoint3& a_out)
	{
		if (!g_haveImpact) {
			return false;
		}
		a_out = g_lastImpact;
		return true;
	}
}
