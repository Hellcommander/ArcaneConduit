#include "SpiralCold.h"
#include "MouthInput.h"
#include "Muzzle.h"

#include "Audio.h"
#include "Chamber.h"
#include "Config.h"
#include "Construct.h"
#include "Essence.h"
#include "MaterialFx.h"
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
#include "Field.h"
#include "DimRift.h"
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
#include <iterator>
#include <random>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ARC::SpiralCold
{
	namespace
	{
		enum class Flavor : std::uint8_t
		{
			kHelix,
			kNeedles,
			kCyclone,
			kAnchor,
			kMagnet,
			kBurst,
			kBind,
			kOverload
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

		struct Bind
		{
			std::uint32_t stacks{ 0 };
			float         remaining{ 0.0f };
		};

		struct Icicle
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

			std::uint8_t generation{ 0 };
			std::uint32_t hydraGen{ 0 };
			std::uint32_t clusterBombGen{ 0 };
			std::uint32_t forkingGen{ 0 };
			bool          forkingGrew{ false };
			std::uint32_t splitterGen{ 0 };
			bool          splitterGrew{ false };
			std::uint32_t pierceHits{ 0 };
			bool         seek{ false };
			bool         burstOnHit{ false };
			float        frostMul{ 1.0f };
			Travel::Motion travel{};
			Flavor       flavor{ Flavor::kHelix };

			Construct::Charge    charge{};
			Seeking::Guidance    guide{};
			Spirally::Helix      helix{};
			LobbingGrenade::Fuse grenade{};
			std::vector<Immune> immune;
		};

		struct Spiral
		{
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;

			RE::NiPoint3 origin;
			float        theta{ 0.0f };
			float        omega{ 2.2f };
			float        radius{ 420.0f };
			float        height{ 280.0f };
			float        growth{ 0.0f };
			float        build{ 1.2f };
			float        remaining{ 8.0f };
			float        icicleAcc{ 0.0f };
			float        vortexAcc{ 0.0f };

			std::uint32_t segments{ 10 };
			float         segmentMass{ 18.0f };
			float         icicleRate{ 6.0f };
			float         icicleMass{ 12.0f };
			float         icicleSpeed{ 1600.0f };
			float         pullMult{ 1.0f };
			float         sustainMult{ 1.0f };
			bool          seek{ false };
			bool          burstOnHit{ false };
			bool          bindOnHit{ false };
			bool          frostshard{ false };
			float         holdAge{ 0.0f };
			float         chargeFrac{ 0.0f };
			Travel::Motion travel{};
			std::uint32_t hydraGen{ 0 };
			std::uint32_t clusterBombGen{ 0 };
			std::uint32_t forkingGen{ 0 };
			std::uint32_t splitterGen{ 0 };
			Flavor        flavor{ Flavor::kHelix };

			Construct::Charge                      charge{};
			std::uint32_t                          loopSound{ 0 };
			std::unordered_map<RE::TESFormID, Bind> binds;
		};

		std::vector<Spiral> g_spirals;
		std::vector<Icicle> g_icicles;
		std::vector<Icicle> g_pending;
		float               g_tickTravel{ 0.0f };
		RE::NiPoint3        g_lastImpact{};
		RE::NiPoint3        g_lastDir{ 0.0f, 0.0f, 1.0f };
		bool                g_haveImpact{ false };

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

		void RememberImpact(const RE::NiPoint3& a_pos, const RE::NiPoint3& a_dir)
		{
			g_lastImpact = a_pos;
			g_lastDir = a_dir;
			g_haveImpact = true;
			Triggers::RememberHit(a_pos);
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
				return Flavor::kHelix;
			}
			if (a_spell->HasKeywordString(Targeting::kWellKeyword) ||
			    a_spell->HasKeywordString(Targeting::kFieldKeyword) ||
			    a_spell->HasKeywordString(Targeting::kOrbitKeyword)) {
				return Flavor::kAnchor;
			}
			if (a_spell->HasKeywordString(Targeting::kPullKeyword)) {
				return Flavor::kMagnet;
			}
			if (a_spell->HasKeywordString(Targeting::kClusterKeyword)) {
				return Flavor::kNeedles;
			}
			if (a_spell->HasKeywordString(Targeting::kBounceKeyword)) {
				return Flavor::kCyclone;
			}
			if (a_spell->HasKeywordString(Targeting::kHomingKeyword)) {
				return Flavor::kHelix;
			}
			return Flavor::kHelix;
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
			if (ContainsI(a_hint, "Shard Burst") && a_fromImpact) {
				return Flavor::kBurst;
			}
			if (ContainsI(a_hint, "Cryo Overload") && a_fromImpact) {
				return Flavor::kOverload;
			}
			if (ContainsI(a_hint, "Frostbind") && a_fromImpact) {
				return Flavor::kBind;
			}
			if (ContainsI(a_hint, "Thermal Shock") && a_fromImpact) {
				return Flavor::kOverload;
			}
			if (ContainsI(a_hint, "Spiral of Needles") || ContainsI(a_hint, "Hailstorm")) {
				return Flavor::kNeedles;
			}
			if (ContainsI(a_hint, "Shard Cyclone") || ContainsI(a_hint, "Iron Shot")) {
				return Flavor::kCyclone;
			}
			if (ContainsI(a_hint, "Glacial Anchor") || ContainsI(a_hint, "Molten Rain")) {
				return Flavor::kAnchor;
			}
			if (ContainsI(a_hint, "Magnetic Ice")) {
				return Flavor::kMagnet;
			}
			if (ContainsI(a_hint, "Frost Helix")) {
				return Flavor::kHelix;
			}

			if (auto flavor = FlavorFromSpell(a_spell); flavor != Flavor::kHelix) {
				return flavor;
			}
			if (a_payloads) {
				for (auto* payload : *a_payloads) {
					if (auto flavor = FlavorFromSpell(payload); flavor != Flavor::kHelix) {
						return flavor;
					}
				}
			}
			return Flavor::kHelix;
		}

		[[nodiscard]] float Energy(const Icicle& a_ice)
		{
			return 0.5f * a_ice.mass * a_ice.speed * a_ice.speed;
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
				return cfg.SpiralFriendlyDamage();
			case HitFaction::kCaster:
				return cfg.SpiralCasterDamage();
			default:
				return cfg.SpiralNeutralDamage();
			}
		}

		[[nodiscard]] float ShoveScale(HitFaction a_faction)
		{
			const auto& cfg = Config::Get();
			switch (a_faction) {
			case HitFaction::kEnemy:
				return 1.0f;
			case HitFaction::kFriendly:
				return cfg.SpiralFriendlyShove();
			case HitFaction::kCaster:
				return cfg.SpiralCasterShove();
			default:
				return cfg.SpiralNeutralShove();
			}
		}

		[[nodiscard]] bool TriggersAllowed(HitFaction a_faction)
		{
			if (Config::Get().SpiralTriggersOnFriendly()) {
				return true;
			}
			return a_faction == HitFaction::kEnemy;
		}

		[[nodiscard]] bool IsImmune(const Icicle& a_ice, RE::TESFormID a_id)
		{
			return std::any_of(
				a_ice.immune.begin(),
				a_ice.immune.end(),
				[a_id](const Immune& a_entry) {
					return a_entry.id == a_id && a_entry.remaining > 0.0f;
				});
		}

		void MakeImmune(Icicle& a_ice, RE::TESFormID a_id, float a_seconds)
		{
			for (auto& entry : a_ice.immune) {
				if (entry.id == a_id) {
					entry.remaining = std::max(entry.remaining, a_seconds);
					return;
				}
			}
			a_ice.immune.push_back({ a_id, a_seconds });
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

		[[nodiscard]] RE::NiPoint3 AimFrom(RE::Actor* a_caster)
		{
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto dir = target->GetPosition() - a_caster->GetPosition();
				if (dir.Unitize() > 0.0f) {
					return dir;
				}
			}
			const float yaw = a_caster->GetAngleZ();
			const float pitch = a_caster->GetAngleX();
			const float flat = std::cos(pitch);
			return RE::NiPoint3{ std::sin(yaw) * flat, std::cos(yaw) * flat, -std::sin(pitch) };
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

		void ApplyPayloads(RE::Actor* a_caster, const Icicle& a_ice, RE::Actor* a_victim)
		{
			if (!a_caster || !a_victim) {
				return;
			}
			if (auto* spell = a_ice.spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_ice.spell) : nullptr) {
				(void)VmBridge::CastSpell(a_caster, spell, a_victim);
			}
			for (const auto id : a_ice.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
		}

		void Crater(RE::Actor* a_caster, RE::SpellItem* a_spell, const RE::NiPoint3& a_pos,
			const std::vector<RE::TESFormID>& a_payloads, float a_duration)
		{
			if (a_duration <= 0.0f || !a_caster || !a_spell) {
				return;
			}
			std::vector<RE::SpellItem*> payloads;
			for (const auto id : a_payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					payloads.push_back(payload);
				}
			}
			(void)Field::AtPoint(
				a_caster,
				a_spell,
				a_pos,
				1,
				payloads.empty() ? nullptr : &payloads,
				a_duration);
		}

		void FlushPending()
		{
			if (g_pending.empty()) {
				return;
			}
			g_icicles.insert(g_icicles.end(),
				std::make_move_iterator(g_pending.begin()),
				std::make_move_iterator(g_pending.end()));
			g_pending.clear();
		}

		void EnqueueShards(const Icicle& a_ice, float a_shareMul)
		{
			const auto& cfg = Config::Get();
			if (a_ice.generation > 0 || cfg.SpiralShards() == 0) {
				return;
			}
			const std::uint32_t want = std::max(1u, cfg.SpiralShards());
			const float         share = Energy(a_ice) * cfg.SpiralShardShare() * a_shareMul /
			                    static_cast<float>(want);
			std::mt19937 rng{ std::random_device{}() };
			auto         heading = a_ice.dir;
			if (heading.Unitize() <= 0.0f) {
				heading = g_lastDir;
			}
			for (std::uint32_t i = 0; i < want; ++i) {
				if (g_icicles.size() + g_pending.size() >= cfg.SpiralMaxIcicles()) {
					break;
				}
				Icicle shard = a_ice;
				shard.generation = 1;
				shard.burstOnHit = false;
				shard.mass = std::max(3.0f, a_ice.mass * 0.28f);
				shard.radius = std::max(10.0f, a_ice.radius * 0.45f);
				shard.remaining = std::min(a_ice.remaining, cfg.SpiralIcicleLifetime() * 0.45f);
				shard.dir = RandomCone(heading, 0.90f, rng);
				shard.speed = std::sqrt(std::max(1.0f, (2.0f * share) / shard.mass)) *
				              cfg.SpiralShardSpeed();
				const bool tagged = a_ice.charge.seeking;
				shard.charge = Construct::Make(share, shard.mass);
				shard.charge.seeking = tagged;
				Seeking::Inherit(shard.guide, a_ice.guide);
				if (a_ice.charge.spirally || a_ice.travel.spirally) {
					shard.charge.spirally = true;
					Spirally::Inherit(
						shard.helix,
						a_ice.helix,
						(6.2831853f * static_cast<float>(i)) / static_cast<float>(std::max(1u, want)));
				}
				g_pending.push_back(std::move(shard));
			}
			Audio::Play("spiral_crack", a_ice.pos, false);
		}

		void EnqueueHydraIcicles(Icicle& a_ice, RE::Actor* a_caster)
		{
			if (!a_caster || !Hydra::CanGrow(a_ice.hydraGen)) {
				return;
			}
			const auto& cfg = Config::Get();
			const auto  heads = Hydra::HeadCount();
			if (!Hydra::PayGrow(a_caster, a_ice.charge.arcane, heads, a_ice.hydraGen)) {
				return;
			}
			const float strength = Hydra::HeadStrength();
			std::vector<RE::NiPoint3> dirs;
			Hydra::FillHeadDirs(
				a_caster,
				a_ice.pos,
				a_ice.dir,
				heads,
				Hydra::ResolvePattern(Hydra::Condition::Break),
				dirs);
			std::uint32_t spawned = 0;
			for (const auto& dir : dirs) {
				if (g_icicles.size() + g_pending.size() >= cfg.SpiralMaxIcicles()) {
					break;
				}
				Icicle child = a_ice;
				child.hydraGen = a_ice.hydraGen + 1;
				child.generation = 1;
				child.mass = std::max(4.0f, a_ice.mass * strength);
				child.radius = std::max(8.0f, a_ice.radius * std::sqrt(strength));
				child.remaining = std::max(0.15f, a_ice.remaining * strength);
				child.speed = std::max(80.0f, a_ice.speed * std::sqrt(strength));
				const auto mut = Hydra::MutateHead(a_ice.charge.material, spawned, a_ice.hydraGen);
				child.speed *= mut.speedMul;
				child.radius = std::max(8.0f, child.radius * mut.radiusMul);
				child.charge.durability *= mut.durabilityMul;
				child.charge.maxDurability = child.charge.durability;
				if (mut.material) {
					child.charge.material = mut.material;
				}
				child.seek = child.seek || mut.seek;
				if (a_ice.charge.seeking) {
					child.charge.seeking = true;
					Seeking::Inherit(child.guide, a_ice.guide);
				}
				if (a_ice.charge.spirally || a_ice.travel.spirally) {
					child.charge.spirally = a_ice.charge.spirally;
					Spirally::Inherit(
						child.helix,
						a_ice.helix,
						(6.2831853f * static_cast<float>(spawned)) /
							static_cast<float>(std::max(1u, heads)));
				}
				child.dir = dir;
				child.pos = a_ice.pos + dir * (child.radius * 2.0f);
				child.charge.arcane *= strength;
				child.charge.potential *= strength;
				g_pending.push_back(std::move(child));
				++spawned;
			}
			if (spawned > 0) {
				Hydra::Announce(a_ice.pos);
			}
		}

		void EnqueueClusterBombIcicles(Icicle& a_ice, RE::Actor* a_caster)
		{
			if (!a_caster || !ClusterBomb::CanSplit(a_ice.clusterBombGen)) {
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
				a_ice.pos,
				a_ice.dir,
				subs,
				ClusterBomb::ResolvePattern(ClusterBomb::Condition::Break),
				dirs);
			std::uint32_t spawned = 0;
			for (const auto& dir : dirs) {
				if (g_icicles.size() + g_pending.size() >= cfg.SpiralMaxIcicles()) {
					break;
				}
				if (spawned >= ClusterBomb::MaxLiveSubs()) {
					break;
				}
				Icicle child = a_ice;
				child.clusterBombGen = a_ice.clusterBombGen + 1;
				child.hydraGen = 0;
				child.generation = 1;
				child.mass = std::max(4.0f, a_ice.mass * even);
				child.radius = std::max(8.0f, a_ice.radius * std::sqrt(even));
				child.remaining = std::max(0.15f, a_ice.remaining * even);
				child.speed = std::max(80.0f, a_ice.speed * speedShare);
				child.dir = dir;
				child.pos = a_ice.pos + dir * (child.radius * 2.0f);
				child.charge.arcane *= strength;
				child.charge.potential *= strength;
				child.charge.durability *= strength;
				child.charge.maxDurability = child.charge.durability;
				g_pending.push_back(std::move(child));
				++spawned;
			}
			if (spawned > 0) {
				ClusterBomb::Announce(a_ice.pos);
			}
		}

		void EnqueueForkingIcicles(Icicle& a_ice, RE::Actor* a_caster, Forking::Condition a_condition)
		{
			if (!a_caster || a_ice.forkingGrew) {
				return;
			}
			Forking::NativeShare share;
			if (!Forking::PrepareNativeSplit(
					a_caster, a_ice.pos, a_ice.dir, a_ice.forkingGen, a_condition, share)) {
				return;
			}
			const auto& cfg = Config::Get();
			std::uint32_t spawned = 0;
			for (const auto& dir : share.dirs) {
				if (g_icicles.size() + g_pending.size() >= cfg.SpiralMaxIcicles()) {
					break;
				}
				if (spawned >= Forking::MaxLiveHeads()) {
					break;
				}
				Icicle child = a_ice;
				child.forkingGen = a_ice.forkingGen + 1;
				child.forkingGrew = false;
				child.hydraGen = 0;
				child.clusterBombGen = 0;
				child.generation = 1;
				child.mass = std::max(4.0f, a_ice.mass * share.even);
				child.radius = std::max(8.0f, a_ice.radius * std::sqrt(share.even));
				child.remaining = std::max(0.15f, a_ice.remaining * share.even);
				child.speed = std::max(80.0f, a_ice.speed * share.speedShare);
				child.dir = dir;
				child.pos = a_ice.pos + dir * (child.radius * 2.0f);
				child.charge.arcane *= share.strength;
				child.charge.potential *= share.strength;
				child.charge.durability *= share.strength;
				child.charge.maxDurability = child.charge.durability;
				g_pending.push_back(std::move(child));
				++spawned;
			}
			if (spawned > 0) {
				a_ice.forkingGrew = true;
			}
		}

		void EnqueueSplitterIcicles(Icicle& a_ice, RE::Actor* a_caster, Splitter::Condition a_condition)
		{
			if (!a_caster || a_ice.splitterGrew) {
				return;
			}
			Splitter::NativeShare share;
			if (!Splitter::PrepareNativeSplit(
					a_caster, a_ice.pos, a_ice.dir, a_ice.splitterGen, a_condition, share)) {
				return;
			}
			const auto& cfg = Config::Get();
			std::uint32_t spawned = 0;
			for (const auto& dir : share.dirs) {
				if (g_icicles.size() + g_pending.size() >= cfg.SpiralMaxIcicles()) {
					break;
				}
				if (spawned >= Splitter::MaxLiveChildren()) {
					break;
				}
				Icicle child = a_ice;
				child.splitterGen = a_ice.splitterGen + 1;
				child.splitterGrew = false;
				child.hydraGen = 0;
				child.clusterBombGen = 0;
				child.forkingGen = 0;
				child.generation = 1;
				child.mass = std::max(4.0f, a_ice.mass * share.even);
				child.radius = std::max(8.0f, a_ice.radius * std::sqrt(share.even));
				child.remaining = std::max(0.15f, a_ice.remaining * share.even);
				child.speed = std::max(80.0f, a_ice.speed * share.speedShare);
				child.dir = dir;
				child.pos = a_ice.pos + dir * (child.radius * 2.0f);
				child.charge.arcane *= share.strength;
				child.charge.potential *= share.strength;
				child.charge.durability *= share.strength;
				child.charge.maxDurability = child.charge.durability;
				g_pending.push_back(std::move(child));
				++spawned;
			}
			if (spawned > 0) {
				a_ice.splitterGrew = true;
			}
		}

		void BreakIcicle(Icicle& a_ice, RE::Actor* a_caster, bool a_kineticSpent)
		{
			const auto& cfg = Config::Get();
			EnqueueShards(a_ice, 1.0f);
			EnqueueHydraIcicles(a_ice, a_caster);
			EnqueueClusterBombIcicles(a_ice, a_caster);
			EnqueueForkingIcicles(a_ice, a_caster, Forking::Condition::Impact);
			EnqueueSplitterIcicles(a_ice, a_caster, Splitter::Condition::Impact);
			if (a_ice.charge.gravityMatrix || GravityMatrix::Active() || GravityMatrix::Armed()) {
				(void)GravityMatrix::OpenField(
					a_caster,
					a_ice.pos,
					a_ice.charge.arcane,
					a_ice.charge.potential,
					GravityMatrix::Condition::Impact,
					a_ice.charge.material,
					false,
					a_ice.charge.gravityVolley);
			}
			if (a_ice.charge.energyLeach || EnergyLeach::Live()) {
				(void)EnergyLeach::HarvestAt(
					a_caster, a_ice.pos, 0.0f, a_ice.charge.arcane, &a_ice.charge);
			}
			if (a_ice.charge.devouringChaos || DevouringChaos::Active() || DevouringChaos::Armed()) {
				(void)DevouringChaos::OpenField(
					a_caster,
					a_ice.pos,
					a_ice.charge.arcane,
					a_ice.charge.potential,
					DevouringChaos::Condition::Impact,
					a_ice.charge.material,
					false);
			}
			const float potential = a_ice.charge.potential +
			                        (a_kineticSpent ? 0.0f : Energy(a_ice));
			if (!Groundburst::TryBurst(a_caster, a_ice.pos, &a_ice.charge, potential, true)) {
				Construct::Dump(
					a_caster,
					a_ice.pos,
					a_ice.charge.arcane * cfg.SpiralBreakArcaneShare(),
					potential);
			}
			a_ice.charge = {};
			a_ice.remaining = 0.0f;
		}

		void ApplyBind(Spiral& a_sp, RE::Actor* a_caster, RE::Actor* a_victim)
		{
			if (!a_sp.bindOnHit || !a_caster || !a_victim) {
				return;
			}
			const auto& cfg = Config::Get();
			const auto  id = a_victim->GetFormID();
			auto&       bind = a_sp.binds[id];
			++bind.stacks;
			bind.remaining = 4.0f;
			auto inward = a_sp.origin - a_victim->GetPosition();
			if (inward.Unitize() > 0.0f) {
				const float chill = cfg.SpiralVortexPull() * a_sp.pullMult *
				                    (0.35f + (0.15f * static_cast<float>(bind.stacks)));
				(void)Motion::Push(a_victim, inward * chill);
			}
			if (bind.stacks >= cfg.SpiralBindStacks()) {
				bind.stacks = 0;
				if (cfg.SpiralBindEssence() > 0.0f) {
					(void)Essence::Spend(a_caster, cfg.SpiralBindEssence());
				}
				(void)Motion::Limp(a_victim);
				Audio::Play("spiral_crack", a_victim->GetPosition(), false);
			}
		}

		void Strike(Icicle& a_ice, RE::Actor* a_caster, RE::Actor* a_victim, Spiral* a_parent)
		{
			const auto& cfg = Config::Get();
			const auto  faction = FactionOf(a_caster, a_victim);
			const float energy = Energy(a_ice);
			const float scale = DamageScale(faction);
			const float damage = std::min(
				energy * cfg.SpiralEnergyToDamage() * scale,
				cfg.SpiralMaxDamage() * scale);
			const float hurt = (a_ice.charge.piercing ?
				Piercing::ScaleDamage(a_caster, a_victim, damage) :
				damage) * std::max(0.01f, a_ice.frostMul);

			if (hurt > 0.5f) {
				Kinetics::ApplyDamage(a_victim, hurt);
			}
			if (faction == HitFaction::kEnemy) {
				ApplyPayloads(a_caster, a_ice, a_victim);
				constexpr std::uint32_t kIce = 8;
				const std::uint32_t mat =
					(a_ice.charge.material != 0 && a_ice.charge.material != 14) ?
						a_ice.charge.material :
						kIce;
				MaterialFx::Soak(
					a_victim, mat, cfg.FrostshardChill(), MaterialFx::WantsDetach(mat));
			}

			const float shove = std::clamp(
				energy * cfg.SpiralEnergyToShove() * ShoveScale(faction),
				0.5f,
				24.0f);
			if (shove > 0.5f) {
				(void)Motion::Shove(a_caster, a_victim, shove);
				if (faction == HitFaction::kEnemy && energy >= cfg.SpiralKnockdownImpulse()) {
					(void)Motion::Limp(a_victim);
				}
				if (faction == HitFaction::kEnemy) {
					Kinetics::Track(a_victim, a_caster);
				}
			}

			if (TriggersAllowed(faction)) {
				Triggers::ReportImpact();
			}
			RememberImpact(a_ice.pos, a_ice.dir);
			Audio::Play("spiral_hit", a_ice.pos, false);

			if (a_parent && faction == HitFaction::kEnemy) {
				ApplyBind(*a_parent, a_caster, a_victim);
			}

			if (a_ice.burstOnHit && faction == HitFaction::kEnemy) {
				EnqueueShards(a_ice, 1.35f);
			}

			const float stress = cfg.SpiralImpactStress() *
			                     ((faction == HitFaction::kEnemy) ? 1.0f : 0.25f);
			if (stress > 0.0f && Construct::Stress(a_ice.charge, stress)) {
				BreakIcicle(a_ice, a_caster, true);
			} else if (a_ice.flavor == Flavor::kNeedles && !a_ice.charge.piercing) {
				a_ice.remaining = 0.0f;
			} else if (a_ice.charge.piercing) {
				const auto after = Piercing::ConsumeHit(
					a_caster,
					a_victim,
					a_ice.pierceHits,
					a_ice.speed,
					&a_ice.charge.potential,
					a_ice.pos,
					a_ice.dir);
				if (after == Piercing::After::Stop) {
					a_ice.remaining = 0.0f;
				}
			}

			MakeImmune(a_ice, a_victim->GetFormID(), cfg.SpiralHitCooldown());
			if (a_ice.charge.seeking) {
				Seeking::OnHit(a_ice.guide, a_victim);
			}
		}

		void Steer(Icicle& a_ice, RE::Actor* a_caster, float a_seconds)
		{
			if (a_ice.charge.seeking) {
				(void)Seeking::Tick(
					a_caster,
					a_ice.pos,
					a_ice.dir,
					a_ice.speed,
					a_seconds,
					a_ice.guide,
					&a_ice.charge.arcane);
				return;
			}
			if (!a_ice.seek) {
				return;
			}
			const auto& cfg = Config::Get();
			const float turn = cfg.SpiralHomingTurn();
			if (turn <= 0.0f) {
				return;
			}

			RE::Actor* target = nullptr;
			float      best = cfg.SpiralHomingRange();
			const auto nearby = Targeting::ActorsNearPoint(
				a_caster,
				a_ice.pos,
				cfg.SpiralHomingRange(),
				a_caster);
			for (auto* candidate : nearby) {
				if (!candidate || !candidate->IsHostileToActor(a_caster)) {
					continue;
				}
				const float dist = a_ice.pos.GetDistance(candidate->GetPosition());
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

			auto wanted = target->GetPosition() - a_ice.pos;
			wanted.z += 40.0f;
			if (wanted.Unitize() <= 0.0f) {
				return;
			}
			const float step = std::clamp(turn * a_seconds, 0.0f, 1.0f);
			auto        blended = a_ice.dir + ((wanted - a_ice.dir) * step);
			if (blended.Unitize() > 0.0f) {
				a_ice.dir = blended;
			}
		}

		[[nodiscard]] RE::NiPoint3 SegmentPos(const Spiral& a_sp, std::uint32_t a_i)
		{
			const float n = static_cast<float>(std::max(1u, a_sp.segments));
			const float t = (static_cast<float>(a_i) + 0.5f) / n;
			const float ang = a_sp.theta + (kTau * t * 1.75f);
			const float r = a_sp.radius * std::max(0.08f, a_sp.growth);
			RE::NiPoint3 pos = a_sp.origin;
			pos.x += std::cos(ang) * r;
			pos.y += std::sin(ang) * r;
			pos.z += a_sp.height * t * std::max(0.08f, a_sp.growth);
			return pos;
		}

		[[nodiscard]] RE::NiPoint3 TangentAt(const Spiral& a_sp, std::uint32_t a_i)
		{
			const float n = static_cast<float>(std::max(1u, a_sp.segments));
			const float t = (static_cast<float>(a_i) + 0.5f) / n;
			const float ang = a_sp.theta + (kTau * t * 1.75f);
			RE::NiPoint3 dir{ -std::sin(ang), std::cos(ang), 0.12f };
			if (dir.Unitize() <= 0.0f) {
				return { 0.0f, 0.0f, 1.0f };
			}
			return dir;
		}

		void BakeFrost(Icicle& a_ice, bool a_armed, float a_frac)
		{
			a_ice.frostMul = 1.0f;
			if (!a_armed || !Config::Get().FrostshardEnabled()) {
				return;
			}
			const auto& cfg = Config::Get();
			const float frac = std::clamp(a_frac, 0.0f, 1.0f);
			a_ice.frostMul = Chamber::Lerp(cfg.FrostshardDmgLo(), cfg.FrostshardDmgHi(), frac);
			a_ice.remaining *= Chamber::Lerp(
				cfg.FrostshardRangeLo(), cfg.FrostshardRangeHi(), frac);
		}

		[[nodiscard]] float LiveFrostFrac(RE::TESFormID a_caster)
		{
			for (const auto& sp : g_spirals) {
				if (sp.caster == a_caster && sp.frostshard) {
					return sp.chargeFrac;
				}
			}
			return 0.0f;
		}

		void SpawnIcicle(Spiral& a_sp, RE::Actor* a_caster, const RE::NiPoint3& a_pos,
			const RE::NiPoint3& a_dir, float a_speedMul)
		{
			const auto& cfg = Config::Get();
			if (g_icicles.size() + g_pending.size() >= cfg.SpiralMaxIcicles()) {
				return;
			}
			Icicle ice;
			ice.caster = a_sp.caster;
			ice.spell = a_sp.spell;
			ice.payloads = a_sp.payloads;
			ice.pos = a_pos;
			ice.dir = a_dir;
			ice.spawnZ = a_pos.z;
			ice.mass = a_sp.icicleMass;
			ice.speed = a_sp.icicleSpeed * a_speedMul;
			ice.radius = cfg.SpiralIcicleRadius();
			ice.remaining = cfg.SpiralIcicleLifetime();
			BakeFrost(ice, a_sp.frostshard, a_sp.chargeFrac);
			ice.seek = a_sp.seek;
			ice.burstOnHit = a_sp.burstOnHit;
			ice.flavor = a_sp.flavor;
			ice.travel = a_sp.travel;
			ice.hydraGen = a_sp.hydraGen;
			ice.clusterBombGen = a_sp.clusterBombGen;
			ice.forkingGen = a_sp.forkingGen;
			ice.splitterGen = a_sp.splitterGen;
			ice.charge = Construct::Make(
				Construct::LastCost() / static_cast<float>(std::max(8u, a_sp.segments)),
				ice.mass);
			if (a_sp.charge.piercing || Piercing::Active()) {
				ice.charge.piercing = true;
			}
			if (a_sp.charge.seeking || Seeking::Wanted()) {
				ice.charge.seeking = true;
				ice.charge.seekTurnMul = Seeking::TurnMulNow();
				ice.guide.turnMul = ice.charge.seekTurnMul;
				ice.seek = true;
			}
			if (a_sp.travel.spirally) {
				ice.charge.spirally = true;
			}
			bool captured = false;
			if (Orbit::Wanted()) {
				auto* spell = ice.spell ? RE::TESForm::LookupByID<RE::SpellItem>(ice.spell) : nullptr;
				std::vector<RE::SpellItem*> payloads;
				for (const auto id : ice.payloads) {
					if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
						payloads.push_back(payload);
					}
				}
				Orbit::Seed seed;
				seed.caster = a_caster;
				seed.spell = spell;
				seed.payloads = payloads.empty() ? nullptr : &payloads;
				seed.pos = ice.pos;
				seed.dir = ice.dir;
				seed.mass = ice.mass;
				seed.speed = ice.speed;
				seed.hitRadius = ice.radius;
				seed.remaining = ice.remaining;
				captured = Orbit::Capture(seed);
			}
			if (!captured) {
				if (ice.charge.grenade || LobbingGrenade::Active()) {
					(void)LobbingGrenade::Launch(ice.dir, ice.speed, ice.grenade, false);
				}
				g_pending.push_back(std::move(ice));
			}
			Audio::Play("spiral_icicle", a_pos, false);
			(void)a_caster;
		}

		void CollapseSpiral(Spiral& a_sp, RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();
			Audio::Release(a_sp.loopSound);

			auto* spell = a_sp.spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_sp.spell) : nullptr;
			const float leftover = a_sp.charge.potential;
			Construct::Dump(
				a_caster,
				a_sp.origin,
				a_sp.charge.arcane * cfg.SpiralBreakArcaneShare(),
				leftover);

			Icicle seed;
			seed.caster = a_sp.caster;
			seed.spell = a_sp.spell;
			seed.payloads = a_sp.payloads;
			seed.pos = a_sp.origin;
			seed.dir = g_lastDir;
			seed.mass = a_sp.icicleMass;
			seed.speed = a_sp.icicleSpeed;
			seed.radius = cfg.SpiralIcicleRadius();
			seed.remaining = cfg.SpiralIcicleLifetime() * 0.5f;
			seed.flavor = a_sp.flavor;
			seed.charge = a_sp.charge;
			EnqueueShards(seed, 1.0f);

			if (spell) {
				Crater(a_caster, spell, a_sp.origin, a_sp.payloads, cfg.SpiralCraterDuration());
			}
			Audio::Play("spiral_break", a_sp.origin, false);
			a_sp.charge = {};
			a_sp.remaining = 0.0f;
		}

		void VortexTick(Spiral& a_sp, RE::Actor* a_caster, float a_seconds)
		{
			const auto& cfg = Config::Get();
			const float rv = cfg.SpiralVortexRadius() *
			                 (a_sp.flavor == Flavor::kAnchor ? cfg.SpiralAnchorVortexMult() : 1.0f);
			if (rv <= 1.0f) {
				return;
			}
			const float smax = cfg.SpiralSlowMax();
			float       pull = cfg.SpiralVortexPull() * a_sp.pullMult * a_sp.sustainMult;
			if (a_sp.flavor == Flavor::kMagnet) {
				pull *= cfg.SpiralMagnetPullMult();
			}
			if (a_sp.flavor == Flavor::kAnchor) {
				pull *= cfg.SpiralAnchorVortexMult();
			}

			const auto nearby = Targeting::ActorsNearPoint(a_caster, a_sp.origin, rv, nullptr);
			float      extraMass = 0.0f;
			for (auto* actor : nearby) {
				if (!actor || actor->IsDead()) {
					continue;
				}
				const auto faction = FactionOf(a_caster, actor);
				if (faction == HitFaction::kCaster && !cfg.SpiralHurtsCaster()) {
					continue;
				}
				auto        delta = a_sp.origin - actor->GetPosition();
				const float r = delta.Unitize();
				if (r <= 0.0f || r > rv) {
					continue;
				}
				const float s = smax * (1.0f - (r / rv)) * (1.0f - (r / rv));
				const float scale = (faction == HitFaction::kEnemy) ? 1.0f : ShoveScale(faction);
				(void)Motion::Push(actor, delta * (pull * (1.0f + s) * scale * a_seconds));
				if (a_sp.flavor == Flavor::kMagnet && faction == HitFaction::kEnemy) {
					extraMass += 8.0f;
				}
			}
			if (extraMass > 0.0f) {
				a_sp.icicleMass = std::min(a_sp.icicleMass + (extraMass * 0.02f), a_sp.icicleMass * 2.5f);
			}

			a_sp.vortexAcc += a_seconds;
			if (a_sp.vortexAcc >= 1.4f) {
				a_sp.vortexAcc = 0.0f;
				Audio::Play("spiral_vortex", a_sp.origin, false);
			}
			(void)a_seconds;
		}

		void TickSpiral(Spiral& a_sp, float a_seconds)
		{
			auto* caster = a_sp.caster ? RE::TESForm::LookupByID<RE::Actor>(a_sp.caster) : nullptr;
			if (!caster) {
				a_sp.remaining = 0.0f;
				return;
			}

			if (a_sp.build > 0.0f && a_sp.growth < 1.0f) {
				a_sp.growth = std::min(1.0f, a_sp.growth + (a_seconds / a_sp.build));
			} else {
				a_sp.growth = 1.0f;
				a_sp.remaining -= a_seconds;
			}

			a_sp.theta += a_sp.omega * a_seconds;
			const float tang = a_sp.omega * a_sp.radius * std::max(0.08f, a_sp.growth);
			const float rotKe = 0.5f * a_sp.segmentMass *
			                    static_cast<float>(a_sp.segments) * tang * tang;
			a_sp.charge.potential += rotKe * a_seconds * 0.000002f;

			if (Mouth::Held(caster->GetFormID(),IronSights()) && Config::Get().SpiralSustainEssence() > 0.0f) {
				if (Essence::Spend(caster, Config::Get().SpiralSustainEssence() * a_seconds)) {
					a_sp.sustainMult = Config::Get().SpiralSustainPullMult();
					a_sp.omega *= 1.0f + (0.12f * a_seconds);
				} else {
					a_sp.sustainMult = 1.0f;
				}
			} else {
				a_sp.sustainMult = 1.0f;
			}

			if (a_sp.frostshard && Config::Get().FrostshardEnabled()) {
				const float chargeSec = Config::Get().FrostshardChargeSeconds();
				if (Mouth::Held(caster->GetFormID(),IronSights())) {
					a_sp.holdAge = std::min(chargeSec, a_sp.holdAge + a_seconds);
				} else {
					a_sp.holdAge = std::max(0.0f, a_sp.holdAge - (0.35f * chargeSec * a_seconds));
				}
				a_sp.chargeFrac = Chamber::Grow01(a_sp.holdAge, chargeSec);
			}

			VortexTick(a_sp, caster, a_seconds);
			Audio::Move(a_sp.loopSound, a_sp.origin);

			const float rate = a_sp.icicleRate * std::max(0.15f, a_sp.growth);
			a_sp.icicleAcc += a_seconds * rate;
			while (a_sp.icicleAcc >= 1.0f) {
				a_sp.icicleAcc -= 1.0f;
				const std::uint32_t i = static_cast<std::uint32_t>(
					std::fmod(a_sp.theta * 4.0f, static_cast<float>(std::max(1u, a_sp.segments))));
				auto dir = TangentAt(a_sp, i);
				const float inherit = 1.0f + (0.15f * a_sp.omega * 0.2f);
				SpawnIcicle(a_sp, caster, SegmentPos(a_sp, i), dir, inherit);
			}

			for (auto& bind : a_sp.binds) {
				bind.second.remaining -= a_seconds;
			}

			if (a_sp.charge.maxDurability > 0.0f && a_sp.charge.durability <= 0.0f) {
				CollapseSpiral(a_sp, caster);
			} else if (a_sp.remaining <= 0.0f) {
				CollapseSpiral(a_sp, caster);
			}
		}

		void TickIcicle(Icicle& a_ice, float a_seconds)
		{
			auto* caster = a_ice.caster ? RE::TESForm::LookupByID<RE::Actor>(a_ice.caster) : nullptr;
			if (!caster) {
				a_ice.remaining = 0.0f;
				return;
			}

			for (auto& entry : a_ice.immune) {
				entry.remaining -= a_seconds;
			}

			Steer(a_ice, caster, a_seconds);

			if (LobbingGrenade::OwnsGravity(a_ice.grenade)) {
				if (LobbingGrenade::Tick(
						caster,
						a_ice.pos,
						a_ice.dir,
						a_ice.speed,
						a_seconds,
						a_ice.grenade)) {
					BreakIcicle(a_ice, caster, false);
					return;
				}
			}

			const auto& cfg = Config::Get();
			Travel::Overlay(
				caster,
				a_ice.pos,
				a_ice.dir,
				a_seconds,
				a_ice.mass,
				40.0f,
				&a_ice.charge.arcane,
				a_ice.helix,
				a_ice.charge.wild,
				a_ice.seek || a_ice.charge.seeking,
				a_ice.travel);

			if (a_ice.forkingGen) {
				Forking::Condition cond = Forking::Condition::Timer;
				const float elapsed = std::max(0.0f, cfg.SpiralIcicleLifetime() - a_ice.remaining);
				if (Forking::PickMidair(elapsed, a_ice.forkingGen, caster, a_ice.pos, cond)) {
					EnqueueForkingIcicles(a_ice, caster, cond);
					if (a_ice.forkingGrew) {
						a_ice.charge = {};
						a_ice.remaining = 0.0f;
						return;
					}
				}
			}
			if (a_ice.splitterGen) {
				Splitter::Condition cond = Splitter::Condition::Distance;
				const float elapsed = std::max(0.0f, cfg.SpiralIcicleLifetime() - a_ice.remaining);
				if (Splitter::PickMidair(
						elapsed, a_ice.splitterGen, caster, a_ice.pos, elapsed * a_ice.speed, cond)) {
					EnqueueSplitterIcicles(a_ice, caster, cond);
					if (a_ice.splitterGrew) {
						a_ice.charge = {};
						a_ice.remaining = 0.0f;
						return;
					}
				}
			}
			a_ice.speed *= std::max(0.0f, 1.0f - (cfg.SpiralIcicleDrag() * a_seconds));
			const float step = a_ice.speed * a_seconds;
			g_tickTravel += step;

			const auto from = a_ice.pos;
			if (a_ice.charge.spirally) {
				(void)Spirally::Tick(
					caster,
					a_ice.pos,
					a_ice.dir,
					a_ice.speed,
					a_seconds,
					a_ice.helix,
					&a_ice.charge.arcane,
					a_ice.mass,
					a_ice.charge.wild);
				(void)DimRift::Warp(a_ice.pos, a_ice.dir, a_ice.speed, a_ice.mass, a_seconds);
			} else if (!DimRift::Warp(a_ice.pos, a_ice.dir, a_ice.speed, a_ice.mass, a_seconds)) {
				a_ice.pos = a_ice.pos + (a_ice.dir * step);
			}
			a_ice.remaining -= a_seconds;

			Spiral* parent = nullptr;
			for (auto& sp : g_spirals) {
				if (sp.caster == a_ice.caster && sp.spell == a_ice.spell) {
					parent = &sp;
					break;
				}
			}

			const auto nearby = Targeting::ActorsNearPoint(
				caster,
				a_ice.pos,
				std::max(a_ice.radius * 4.0f, step + a_ice.radius),
				cfg.SpiralHurtsCaster() ? nullptr : caster);
			for (auto* actor : nearby) {
				if (!actor || actor->IsDead() || IsImmune(a_ice, actor->GetFormID())) {
					continue;
				}
				const auto hit = ClosestOnSegment(actor->GetPosition(), from, a_ice.pos);
				if (hit.distance > a_ice.radius + 48.0f) {
					continue;
				}
				Strike(a_ice, caster, actor, parent);
				if (a_ice.remaining <= 0.0f) {
					return;
				}
			}

			if (LobbingGrenade::OwnsGravity(a_ice.grenade)) {
				const float drop = LobbingGrenade::FloorDrop();
				if (a_ice.pos.z <= a_ice.spawnZ - drop) {
					if (!LobbingGrenade::OnHit(a_ice.dir, a_ice.speed, a_ice.grenade)) {
						a_ice.pos.z = a_ice.spawnZ - drop + 6.0f;
					} else {
						if (TriggersAllowed(HitFaction::kEnemy)) {
							Triggers::ReportImpact();
						}
						RememberImpact(a_ice.pos, a_ice.dir);
						BreakIcicle(a_ice, caster, false);
						return;
					}
				}
			} else if (a_ice.pos.z < caster->GetPosition().z - 80.0f) {
				if (TriggersAllowed(HitFaction::kEnemy)) {
					Triggers::ReportImpact();
				}
				RememberImpact(a_ice.pos, a_ice.dir);
				BreakIcicle(a_ice, caster, false);
			}
		}

		void CopyPayloads(Icicle& a_ice, RE::SpellItem* a_spell,
			const std::vector<RE::SpellItem*>* a_payloads)
		{
			if (a_spell) {
				a_ice.spell = a_spell->GetFormID();
			}
			if (!a_payloads) {
				return;
			}
			for (auto* payload : *a_payloads) {
				if (payload) {
					a_ice.payloads.push_back(payload->GetFormID());
				}
			}
		}

		void FireBurst(
			RE::Actor*                         a_caster,
			RE::SpellItem*                     a_spell,
			const std::vector<RE::SpellItem*>* a_payloads,
			const RE::NiPoint3&                a_origin,
			Flavor                             a_flavor,
			bool                               a_seek,
			bool                               a_frostshard)
		{
			const auto& cfg = Config::Get();
			const std::uint32_t want = std::max(3u, cfg.SpiralShards() + 2);
			std::mt19937        rng{ std::random_device{}() };
			auto                heading = g_lastDir;
			if (heading.Unitize() <= 0.0f) {
				heading = { 0.0f, 0.0f, 1.0f };
			}
			const float share = Construct::LastCost() / static_cast<float>(want);
			for (std::uint32_t i = 0; i < want; ++i) {
				if (g_icicles.size() + g_pending.size() >= cfg.SpiralMaxIcicles()) {
					break;
				}
				Icicle ice;
				ice.caster = a_caster->GetFormID();
				CopyPayloads(ice, a_spell, a_payloads);
				ice.pos = a_origin;
				ice.dir = RandomCone(heading, 0.95f, rng);
				ice.spawnZ = a_origin.z;
				ice.mass = cfg.SpiralIcicleMass() * 0.45f;
				ice.speed = cfg.SpiralIcicleSpeed() * cfg.SpiralShardSpeed();
				ice.radius = cfg.SpiralIcicleRadius() * 0.7f;
				ice.remaining = cfg.SpiralIcicleLifetime() * 0.7f;
				BakeFrost(ice, a_frostshard, LiveFrostFrac(a_caster->GetFormID()));
				ice.seek = a_seek;
				ice.burstOnHit = false;
				ice.flavor = a_flavor;
				ice.charge = Construct::Make(share, ice.mass);
				if (Piercing::Active()) {
					ice.charge.piercing = true;
				}
				if (Seeking::Wanted()) {
					ice.charge.seeking = true;
					ice.charge.seekTurnMul = Seeking::TurnMulNow();
					ice.guide.turnMul = ice.charge.seekTurnMul;
					ice.seek = true;
				}
				ice.travel = Travel::ReadMotion(a_spell, a_payloads);
				if (ice.travel.spirally) {
					ice.charge.spirally = true;
				}
				if (ice.charge.grenade || LobbingGrenade::Active()) {
					(void)LobbingGrenade::Launch(ice.dir, ice.speed, ice.grenade, false);
				}
				g_pending.push_back(std::move(ice));
			}
			FlushPending();
			Audio::Play("spiral_spawn", a_origin, false);
			if (a_flavor == Flavor::kOverload) {
				std::vector<RE::TESFormID> ids;
				if (a_payloads) {
					for (auto* payload : *a_payloads) {
						if (payload) {
							ids.push_back(payload->GetFormID());
						}
					}
				}
				Crater(a_caster, a_spell, a_origin, ids, cfg.SpiralCraterDuration() * 1.2f);
				Construct::Dump(
					a_caster,
					a_origin,
					Construct::LastCost() * 0.25f,
					share * static_cast<float>(want) * 0.4f);
				Audio::Play("spiral_overload", a_origin, false);
			}
		}
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		std::string_view                   a_flavorHint,
		const RE::NiPoint3*                a_origin,
		bool                               a_frostshard)
	{
		const auto& cfg = Config::Get();
		if (!cfg.SpiralEnabled() || !a_caster) {
			return false;
		}

		const bool   fromImpact = a_origin != nullptr;
		const Flavor flavor = FlavorOf(a_spell, a_payloads, a_flavorHint, fromImpact);
		const bool   seek = HasHoming(a_spell, a_payloads) || ContainsI(a_flavorHint, "Seeker");
		const std::uint32_t emitters = std::max(1u, a_projectiles);

		RE::NiPoint3 origin;
		if (fromImpact) {
			origin = *a_origin;
        } else if (Mouth::Ship(a_caster)) {
            RE::NiPoint3 axis;
            if(!Muzzle::Mouth(a_caster,origin,axis)) return false;
		} else if (auto* target = Targeting::CombatTarget(a_caster)) {
			origin = target->GetPosition();
		} else {
			origin = a_caster->GetPosition() + (AimFrom(a_caster) * 700.0f);
			origin.z = a_caster->GetPosition().z;
		}

		if (fromImpact && (flavor == Flavor::kBurst || flavor == Flavor::kOverload)) {
			FireBurst(a_caster, a_spell, a_payloads, origin, flavor, seek, a_frostshard);
			Construct::Spawn(a_caster, cfg.SpiralIcicleLifetime());
			return true;
		}

		if (g_spirals.size() >= cfg.SpiralMaxLive()) {
			CollapseSpiral(g_spirals.front(), a_caster);
			g_spirals.erase(g_spirals.begin());
		}

		Spiral sp;
		sp.caster = a_caster->GetFormID();
		if (a_spell) {
			sp.spell = a_spell->GetFormID();
		}
		if (a_payloads) {
			for (auto* payload : *a_payloads) {
				if (payload) {
					sp.payloads.push_back(payload->GetFormID());
				}
			}
		}
		sp.origin = origin;
		sp.flavor = flavor;
		sp.seek = seek;
		const auto hasBloom = [](RE::SpellItem* a_item) {
			return a_item && a_item->HasKeywordString(Targeting::kBloomKeyword);
		};
		bool bloom = hasBloom(a_spell);
		if (!bloom && a_payloads) {
			for (auto* payload : *a_payloads) {
				if (hasBloom(payload)) {
					bloom = true;
					break;
				}
			}
		}
		sp.burstOnHit = bloom || ContainsI(a_flavorHint, "Shard Burst") || flavor == Flavor::kBurst;
		sp.bindOnHit = flavor == Flavor::kBind || ContainsI(a_flavorHint, "Frostbind");
		sp.frostshard = a_frostshard && cfg.FrostshardEnabled();
		sp.segments = std::max(4u, static_cast<std::uint32_t>(
			static_cast<float>(cfg.SpiralSegments()) * std::sqrt(static_cast<float>(emitters))));
		sp.segmentMass = cfg.SpiralSegmentMass();
		sp.omega = cfg.SpiralOmega();
		sp.radius = cfg.SpiralRadius();
		sp.height = cfg.SpiralHeight();
		sp.build = cfg.SpiralBuild();
		sp.remaining = cfg.FormLifeSeconds(a_spell) + Spirally::ExtraLife();
		sp.icicleRate = cfg.SpiralIcicleRate() * std::sqrt(static_cast<float>(emitters));
		sp.icicleMass = cfg.SpiralIcicleMass();
		sp.icicleSpeed = cfg.SpiralIcicleSpeed();
		sp.pullMult = 1.0f;

		if (flavor == Flavor::kNeedles) {
			sp.icicleRate *= cfg.SpiralNeedlesRateMult();
			sp.icicleMass *= cfg.SpiralNeedlesMassMult();
			sp.icicleSpeed *= cfg.SpiralNeedlesSpeedMult();
			sp.segments = std::max(6u, static_cast<std::uint32_t>(
				static_cast<float>(sp.segments) * 1.25f));
		} else if (flavor == Flavor::kCyclone) {
			sp.omega *= cfg.SpiralCycloneOmegaMult();
			sp.segmentMass *= cfg.SpiralCycloneMassMult();
			sp.icicleRate *= cfg.SpiralCycloneRateMult();
			sp.icicleMass *= cfg.SpiralCycloneMassMult();
		} else if (flavor == Flavor::kAnchor) {
			sp.omega *= cfg.SpiralAnchorOmegaMult();
			sp.remaining *= cfg.SpiralAnchorLifeMult();
			sp.radius *= 1.25f;
		} else if (flavor == Flavor::kBind) {
			sp.bindOnHit = true;
			sp.remaining *= 0.65f;
			sp.radius *= 0.7f;
		}

		const float mass = sp.segmentMass * static_cast<float>(sp.segments);
		float       durMul = 1.0f;
		if (flavor == Flavor::kNeedles) {
			durMul = cfg.SpiralNeedlesDurMult();
		}
		sp.charge = Construct::Make(Construct::LastCost(), mass * durMul);
		if (durMul < 1.0f && sp.charge.maxDurability > 0.0f) {
			sp.charge.durability *= durMul;
			sp.charge.maxDurability *= durMul;
		}
		sp.travel = Travel::ReadMotion(a_spell, a_payloads);
		if (sp.travel.spirally) {
			sp.charge.spirally = true;
		}
		if (sp.charge.hydra || Hydra::Active()) {
			sp.hydraGen = 1;
		}
		if (sp.charge.clusterBomb || ClusterBomb::Active()) {
			sp.clusterBombGen = 1;
		}
		if (sp.charge.forking || Forking::Active()) {
			sp.forkingGen = 1;
		}
		if (sp.charge.splitter || Splitter::Active()) {
			sp.splitterGen = 1;
		}
		if (sp.charge.seeking || Seeking::Wanted()) {
			sp.charge.seeking = true;
			sp.charge.seekTurnMul = Seeking::TurnMulNow();
		}
		if (sp.charge.piercing || Piercing::Active()) {
			sp.charge.piercing = true;
		}

		sp.loopSound = Audio::Play("spiral_loop", origin, true);
		Audio::Play("spiral_spawn", origin, false);

		if (const auto hazard = HazardFor(a_spell)) {
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				(void)VmBridge::PlaceHazard(hazard, target);
			} else {
				(void)VmBridge::PlaceHazardAt(hazard, a_caster, origin);
			}
		}
		Construct::Spawn(a_caster, sp.remaining + sp.build);

		g_spirals.push_back(std::move(sp));
		FlushPending();

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[SpiralCold] {} from '{}' flavor {} segments {}",
				a_spell ? a_spell->GetFormEditorID() : "?",
				std::string(a_flavorHint),
				static_cast<int>(flavor),
				g_spirals.back().segments);
		}
		return true;
	}

	void Update(float a_seconds)
	{
		if (a_seconds <= 0.0f) {
			return;
		}
		g_tickTravel = 0.0f;

		for (auto& sp : g_spirals) {
			TickSpiral(sp, a_seconds);
		}
		g_spirals.erase(
			std::remove_if(
				g_spirals.begin(),
				g_spirals.end(),
				[](const Spiral& a_sp) { return a_sp.remaining <= 0.0f; }),
			g_spirals.end());

		for (auto& ice : g_icicles) {
			TickIcicle(ice, a_seconds);
		}
		g_icicles.erase(
			std::remove_if(
				g_icicles.begin(),
				g_icicles.end(),
				[](const Icicle& a_ice) { return a_ice.remaining <= 0.0f; }),
			g_icicles.end());
		FlushPending();
	}

	std::size_t Count()
	{
		return g_spirals.size() + g_icicles.size();
	}

	float TotalPotential()
	{
		float total = 0.0f;
		for (const auto& sp : g_spirals) {
			total += sp.charge.potential;
		}
		for (const auto& ice : g_icicles) {
			total += ice.charge.potential;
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
		for (auto& sp : g_spirals) {
			const float slice = sp.charge.potential * frac;
			sp.charge.potential -= slice;
			taken += slice;
		}
		for (auto& ice : g_icicles) {
			const float slice = ice.charge.potential * frac;
			ice.charge.potential -= slice;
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
		for (auto& sp : g_spirals) {
			CollapseSpiral(sp, player);
		}
		for (auto& ice : g_icicles) {
			BreakIcicle(ice, player, false);
		}
		g_spirals.clear();
		g_icicles.clear();
		g_pending.clear();
	}

	void Clear()
	{
		for (auto& sp : g_spirals) {
			Audio::Release(sp.loopSound);
		}
		g_spirals.clear();
		g_icicles.clear();
		g_pending.clear();
		g_tickTravel = 0.0f;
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
