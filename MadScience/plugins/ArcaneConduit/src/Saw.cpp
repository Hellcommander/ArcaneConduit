#include "Saw.h"
#include "Caltrops.h"
#include "DynamicForms.h"
#include "DynamicFormsRefs.h"
#include "SaveSidecar.h"
#include "RE/T/TESObjectSTAT.h"
#include "RE/T/TESObjectCELL.h"
#include "SpellCraft.h"
#include "SpellForms.h"
#include "VisualFx.h"
#include "WorldRay.h"
#include "Muzzle.h"

#include "Audio.h"
#include "Config.h"
#include "Construct.h"
#include "Field.h"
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
#include "Targeting.h"
#include "Triggers.h"
#include "VmBridge.h"

#include "RE/A/Actor.h"
#include "RE/E/EffectItem.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace ARC::Saw
{
	namespace
	{
		enum class Path : std::uint8_t
		{
			kScatter,
			kHoming,
			kOrbit,
			kSpiral
		};

		enum class Contact : std::uint8_t
		{
			kHit,
			kBounce,
			kPierce,
			kCluster,
			kEmbed
		};

		struct Immune
		{
			RE::TESFormID id{ 0 };
			float         remaining{ 0.0f };
		};

		struct Blade
		{
			CaltropTrail trail;
			RE::TESFormID trailCell{};
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			RE::TESFormID              host{ 0 };
			std::vector<RE::TESFormID> payloads;
			Path                       path{ Path::kScatter };
			Contact                    contact{ Contact::kHit };
			bool                       pull{ false };
			bool                       phaseSlash{ false };
			bool                       overspinFired{ false };
			bool                       entropyFired{ false };
			bool                       rendFired{ false };
			bool                       echoed{ false };
			bool                       isEcho{ false };
			std::uint32_t              bounceIndex{ 0 };
			std::uint32_t              loopSound{ 0 };
			std::uint32_t              hydraGen{ 0 };
			bool                      hydraGrew{ false };
			std::uint32_t              clusterBombGen{ 0 };
			bool                      clusterBombGrew{ false };
			std::uint32_t              forkingGen{ 0 };
			bool                      forkingGrew{ false };
			bool                       piercing{ false };
			std::uint32_t              pierceHits{ 0 };
			RE::NiPoint3               pos;
			RE::NiPoint3               dir;
			float                      spawnZ{ 0.0f };
			RE::NiPoint3               axisU;
			RE::NiPoint3               axisV;
			RE::NiPoint3               center;
			float                      mass{ 24.0f };
			float                      speed{ 1600.0f };
			float                      omega{ 180.0f };
			float                      radius{ 48.0f };
			float                      remaining{ 0.0f };
			float                      lifespan{ 0.0f };
			float                      phase{ 0.0f };
			float                      grind{ 0.0f };
			std::uint32_t              contactsLeft{ 1 };
			std::uint32_t              splitsLeft{ 0 };
			Construct::Charge          charge{};
			Seeking::Guidance          seek{};
			Spirally::Helix            helix{};
			LobbingGrenade::Fuse       grenade{};
			RE::TESFormID              twineId{ 0 };
			bool                       motionSpiral{ false };
			bool                       motionHoming{ false };
			bool                       motionOrbit{ false };
			bool                       motionSpirally{ false };
			std::vector<Immune>        immune;
		};

		namespace Forms = SFCF::DynamicForms;
		namespace Refs = SFCF::DynamicForms::Refs;
		constexpr auto kMarkerOwner = "ArcaneConduit.Saw.Caltrops";
		constexpr auto kMarkerKey = "d2_fx_akn_razors";
		std::uint64_t g_markerSerial{};

		bool ApplyMarker(RE::TESForm* form, const nlohmann::json& data)
		{
			if (!form || form->GetFormType() != RE::FormType::kSTAT || data != kMarkerKey)
				return false;
			auto* base = static_cast<RE::TESObjectSTAT*>(form);
			base->model = RE::BSFixedString{"ArcaneConduit\\ArendethD2\\d2_fx_akn_razors.nif"};
			return true;
		}

		struct Caltrop {
			RE::TESFormID owner, cell;
			RE::NiPoint3 pos;
			CaltropLife timer;
			MarkerLease marker;
			std::uint32_t material;
		};
		std::vector<Caltrop> g_caltrops;

		RE::TESFormID CellOf(RE::Actor* actor)
		{
			return actor && actor->parentCell ? actor->parentCell->GetFormID() : 0;
		}

		void ParkMarker(const MarkerLease& marker)
		{
			if (!marker.ref) return;
			auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(marker.ref);
			if (ref && Refs::Data(ref) == marker.serial &&
				ref->GetBaseObject().get() == Forms::Find(kMarkerOwner, kMarkerKey))
				(void)Refs::Remove(ref);
		}

		bool PlaceMarker(RE::Actor* caster, const Caltrop& trap, const RE::NiPoint3& normal)
		{
			if (!Forms::Available()) return false;
			auto* base = Forms::Find(kMarkerOwner, kMarkerKey);
			if (!base) {
				base = Forms::CreateNew(kMarkerOwner, RE::FormType::kSTAT, kMarkerKey, kMarkerKey);
				if (!ApplyMarker(base, kMarkerKey)) return false;
			}
			if (base->GetFormType() != RE::FormType::kSTAT) return false;
			Forms::Touch(base);
			Refs::Spot at;
			at.at = caster;
			at.usePosition = true;
			at.persistent = true;  // allow parking after the caster leaves the cell
			at.scale = .65f;
			// The converted NIF is centered, with its bottom 0.3605 m below zero.
			auto origin = trap.pos + normal * (.3605f * at.scale - .04f);
			at.x = origin.x;
			at.y = origin.y;
			at.z = origin.z;
			const auto serial = trap.marker.serial;
			return Refs::Place(kMarkerOwner, base, at, serial, [serial](RE::TESObjectREFR* ref) {
				for (auto& candidate : g_caltrops) {
					if (candidate.marker.serial != serial) continue;
					if (!ref) {
						VisualFx::Overlay(candidate.pos, {0.f,0.f,1.f}, candidate.material,
							5, .15f, candidate.timer.life);
						return;
					}
					if (candidate.marker.Accept(serial, ref->GetFormID())) return;
				}
				if (!ref) return;
				// Already hit, expired, cleared or displaced while the VM was busy.
				if (Refs::Data(ref) == serial) (void)Refs::Remove(ref);
			});
		}

		void DropCaltrops(Blade& blade, RE::Actor* caster, const RE::NiPoint3& from,
			const RE::NiPoint3& to, float seconds)
		{
			if (!blade.trail.left) return;
			if (!caster || caster->IsDead() || !blade.trailCell || CellOf(caster) != blade.trailCell) {
				blade.trail.left = 0;
				return;
			}
			blade.trail.Advance(seconds, [&](float t) {
				if (g_caltrops.size() >= 48) return;
				auto pos = from + (to - from) * t;
				auto below = pos;
				below.z -= 3.f;
				const auto hit = WorldRay::CastFor(caster, pos, below);
				if (!hit.hit || !(hit.normal.z >= .5f)) return;
				pos = hit.point;
				pos = pos + hit.normal * .04f;
				g_caltrops.push_back({blade.caster, blade.trailCell, pos, {}, {++g_markerSerial}, blade.charge.material});
				const bool placed = PlaceMarker(caster, g_caltrops.back(), hit.normal);
				Audio::Play("d2_akn_caltrop", pos, false);
				if (!placed) VisualFx::Overlay(pos, {0.f,0.f,1.f}, blade.charge.material, 5, .15f, 4.2f);
			});
		}

		void UpdateCaltrops(float seconds)
		{
			std::erase_if(g_caltrops, [seconds](Caltrop& trap) {
				const bool expired = !trap.timer.Keep(seconds, [&]() {
					auto* owner = RE::TESForm::LookupByID<RE::Actor>(trap.owner);
					if (!owner || owner->IsDead() || CellOf(owner) != trap.cell) return true;
					const auto targets = Targeting::HostilesNearPoint(owner, trap.pos, .85f);
					if (targets.empty()) return false;
					const auto victimIt = std::ranges::find_if(targets, [&](RE::Actor* actor) {
						return CellOf(actor) == trap.cell;
					});
					if (victimIt == targets.end()) return false;
					auto* victim = *victimIt;
					Kinetics::ApplyDamage(victim, 9.f);
					Kinetics::Track(victim, owner);
					Audio::Play("d2_akn_impact", trap.pos, false);
					return true;
				});
				if (expired) ParkMarker(trap.marker);
				return expired;
			});
		}

		std::vector<Blade> g_blades;
		std::vector<Blade> g_pending;
		float              g_tickTravel{ 0.0f };

		struct EchoWait
		{
			Blade blade;
			float wait{ 0.0f };
		};

		std::vector<EchoWait> g_echoes;

		[[nodiscard]] RE::NiPoint3 Cross(const RE::NiPoint3& a_a, const RE::NiPoint3& a_b)
		{
			return RE::NiPoint3{
				a_a.y * a_b.z - a_a.z * a_b.y,
				a_a.z * a_b.x - a_a.x * a_b.z,
				a_a.x * a_b.y - a_a.y * a_b.x
			};
		}

		void BuildFrame(const RE::NiPoint3& a_dir, RE::NiPoint3& a_outU, RE::NiPoint3& a_outV)
		{
			const RE::NiPoint3 seed = std::abs(a_dir.z) > 0.9f ?
				RE::NiPoint3{ 1.0f, 0.0f, 0.0f } :
				RE::NiPoint3{ 0.0f, 0.0f, 1.0f };

			a_outU = Cross(a_dir, seed);
			if (a_outU.Unitize() <= 0.0f) {
				a_outU = RE::NiPoint3{ 1.0f, 0.0f, 0.0f };
			}
			a_outV = Cross(a_dir, a_outU);
			if (a_outV.Unitize() <= 0.0f) {
				a_outV = RE::NiPoint3{ 0.0f, 1.0f, 0.0f };
			}
		}

		[[nodiscard]] Path PathOf(RE::SpellItem* a_spell)
		{
			if (!a_spell) {
				return Path::kScatter;
			}
			if (a_spell->HasKeywordString(Targeting::kOrbitKeyword)) {
				return Path::kOrbit;
			}
			if (a_spell->HasKeywordString(Targeting::kHomingKeyword)) {
				return Path::kHoming;
			}
			if (a_spell->HasKeywordString(Targeting::kSpiralKeyword)) {
				return Path::kSpiral;
			}
			return Path::kScatter;
		}

		[[nodiscard]] Contact ContactOf(RE::SpellItem* a_spell)
		{
			if (!a_spell) {
				return Contact::kHit;
			}
			if (a_spell->HasKeywordString(Targeting::kEmbedKeyword)) {
				return Contact::kEmbed;
			}
			if (a_spell->HasKeywordString(Targeting::kClusterKeyword)) {
				return Contact::kCluster;
			}
			if (a_spell->HasKeywordString(Targeting::kBounceKeyword)) {
				return Contact::kBounce;
			}
			if (a_spell->HasKeywordString(Targeting::kPierceKeyword)) {
				return Contact::kPierce;
			}
			return Contact::kHit;
		}

		[[nodiscard]] float Inertia(const Blade& a_blade)
		{
			return 0.5f * a_blade.mass * a_blade.radius * a_blade.radius *
			       Config::Get().SawInertiaScale();
		}

		[[nodiscard]] float LinearEnergy(const Blade& a_blade)
		{
			return 0.5f * a_blade.mass * a_blade.speed * a_blade.speed;
		}

		[[nodiscard]] float SpinEnergy(const Blade& a_blade)
		{
			return 0.5f * Inertia(a_blade) * a_blade.omega * a_blade.omega;
		}

		[[nodiscard]] float Energy(const Blade& a_blade)
		{
			return LinearEnergy(a_blade) + SpinEnergy(a_blade);
		}

		void DropTwine(Blade& a_blade)
		{
			if (a_blade.twineId) {
				Twining::OnLost(a_blade.twineId);
				a_blade.twineId = 0;
			}
		}

		void InheritTwinePending(Blade& a_parent, std::uint32_t a_spawned)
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

		void EnqueueHydraBlades(Blade& a_blade, RE::Actor* a_caster, Hydra::Condition a_condition)
		{
			if (!a_caster || a_blade.hydraGrew || !Hydra::CanGrow(a_blade.hydraGen)) {
				return;
			}
			const auto& cfg = Config::Get();
			const auto  heads = Hydra::HeadCount();
			if (!Hydra::PayGrow(a_caster, a_blade.charge.arcane, heads, a_blade.hydraGen)) {
				return;
			}
			const float strength = Hydra::HeadStrength();
			std::vector<RE::NiPoint3> dirs;
			Hydra::FillHeadDirs(
				a_caster,
				a_blade.pos,
				a_blade.dir,
				heads,
				Hydra::ResolvePattern(a_condition),
				dirs);
			std::uint32_t spawned = 0;
			for (const auto& dir : dirs) {
				if (g_blades.size() + g_pending.size() >= cfg.SawMaxLive()) {
					break;
				}
				Blade child = a_blade;
				child.trail = {};
				child.loopSound = 0;
				child.host = 0;
				child.hydraGen = a_blade.hydraGen + 1;
				child.hydraGrew = true;
				child.mass = std::max(1.0f, a_blade.mass * strength);
				child.speed = std::max(80.0f, a_blade.speed * std::sqrt(strength));
				child.omega = std::max(40.0f, a_blade.omega * std::sqrt(strength));
				child.radius = std::max(16.0f, a_blade.radius * std::sqrt(strength));
				child.remaining = std::max(0.20f, a_blade.lifespan * strength);
				child.lifespan = child.remaining;
				child.charge.arcane *= strength;
				child.charge.potential *= strength;
				child.charge.durability *= strength;
				child.charge.maxDurability = child.charge.durability;
				const auto mut = Hydra::MutateHead(a_blade.charge.material, spawned, a_blade.hydraGen);
				child.speed *= mut.speedMul;
				child.radius = std::max(16.0f, child.radius * mut.radiusMul);
				child.charge.durability *= mut.durabilityMul;
				child.charge.maxDurability = child.charge.durability;
				if (mut.material) {
					child.charge.material = mut.material;
				}
				if (mut.seek) {
					child.path = Path::kHoming;
				}
				child.dir = dir;
				BuildFrame(child.dir, child.axisU, child.axisV);
				child.pos = a_blade.pos + dir * (child.radius * 1.5f);
				child.center = child.pos;
				child.twineId = 0;
				g_pending.push_back(std::move(child));
				Hydra::Crackle(g_pending.back().pos, dir, g_pending.back().charge.material);
				++spawned;
			}
			if (spawned > 0) {
				a_blade.hydraGrew = true;
				Hydra::Announce(a_blade.pos);
			}
		}

		void EnqueueClusterBombBlades(
			Blade&                    a_blade,
			RE::Actor*                a_caster,
			ClusterBomb::Condition    a_condition,
			bool                      a_keepParent)
		{
			if (!a_caster || a_blade.clusterBombGrew ||
			    !ClusterBomb::CanSplit(a_blade.clusterBombGen)) {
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
				a_blade.pos,
				a_blade.dir,
				subs,
				ClusterBomb::ResolvePattern(a_condition),
				dirs);
			std::uint32_t spawned = 0;
			for (const auto& dir : dirs) {
				if (g_blades.size() + g_pending.size() >= cfg.SawMaxLive()) {
					break;
				}
				if (spawned >= ClusterBomb::MaxLiveSubs()) {
					break;
				}
				Blade child = a_blade;
				child.trail = {};
				child.loopSound = 0;
				child.host = 0;
				child.clusterBombGen = a_blade.clusterBombGen + 1;
				child.clusterBombGrew = false;
				child.hydraGen = 0;
				child.hydraGrew = true;
				child.mass = std::max(1.0f, a_blade.mass * even);
				child.speed = std::max(80.0f, a_blade.speed * speedShare);
				child.omega = std::max(40.0f, a_blade.omega * speedShare);
				child.radius = std::max(16.0f, a_blade.radius * std::sqrt(even));
				child.remaining = std::max(0.20f, a_blade.lifespan * even);
				child.lifespan = child.remaining;
				child.charge.arcane *= strength;
				child.charge.potential *= strength;
				child.charge.durability *= strength;
				child.charge.maxDurability = child.charge.durability;
				child.dir = dir;
				BuildFrame(child.dir, child.axisU, child.axisV);
				child.pos = a_blade.pos + dir * (child.radius * 1.5f);
				child.center = child.pos;
				child.twineId = 0;
				g_pending.push_back(std::move(child));
				++spawned;
			}
			if (spawned > 0) {
				a_blade.clusterBombGrew = true;
				if (a_keepParent) {
					a_blade.mass = std::max(1.0f, a_blade.mass * even);
					a_blade.speed = std::max(80.0f, a_blade.speed * speedShare);
					a_blade.omega = std::max(40.0f, a_blade.omega * speedShare);
					a_blade.radius = std::max(16.0f, a_blade.radius * std::sqrt(even));
					a_blade.charge.arcane *= strength;
					a_blade.charge.potential *= strength;
					a_blade.charge.durability *= strength;
					a_blade.charge.maxDurability = a_blade.charge.durability;
				}
				ClusterBomb::Announce(a_blade.pos);
			}
		}

		void EnqueueForkingBlades(
			Blade&              a_blade,
			RE::Actor*          a_caster,
			Forking::Condition  a_condition)
		{
			if (!a_caster || a_blade.forkingGrew) {
				return;
			}
			Forking::NativeShare share;
			if (!Forking::PrepareNativeSplit(
					a_caster,
					a_blade.pos,
					a_blade.dir,
					a_blade.forkingGen,
					a_condition,
					share)) {
				return;
			}
			const auto& cfg = Config::Get();
			std::uint32_t spawned = 0;
			for (const auto& dir : share.dirs) {
				if (g_blades.size() + g_pending.size() >= cfg.SawMaxLive()) {
					break;
				}
				if (spawned >= Forking::MaxLiveHeads()) {
					break;
				}
				Blade child = a_blade;
				child.trail = {};
				child.loopSound = 0;
				child.host = 0;
				child.forkingGen = a_blade.forkingGen + 1;
				child.forkingGrew = false;
				child.hydraGen = 0;
				child.hydraGrew = true;
				child.clusterBombGen = 0;
				child.clusterBombGrew = true;
				child.mass = std::max(1.0f, a_blade.mass * share.even);
				child.speed = std::max(80.0f, a_blade.speed * share.speedShare);
				child.omega = std::max(40.0f, a_blade.omega * share.speedShare);
				child.radius = std::max(16.0f, a_blade.radius * std::sqrt(share.even));
				child.remaining = std::max(0.20f, a_blade.lifespan * share.even);
				child.lifespan = child.remaining;
				child.charge.arcane *= share.strength;
				child.charge.potential *= share.strength;
				child.charge.durability *= share.strength;
				child.charge.maxDurability = child.charge.durability;
				child.dir = dir;
				BuildFrame(child.dir, child.axisU, child.axisV);
				child.pos = a_blade.pos + dir * (child.radius * 1.5f);
				child.center = child.pos;
				child.twineId = 0;
				g_pending.push_back(std::move(child));
				++spawned;
			}
			InheritTwinePending(a_blade, spawned);
			if (spawned > 0) {
				a_blade.forkingGrew = true;
			}
		}

		[[nodiscard]] bool IsImmune(const Blade& a_blade, RE::TESFormID a_id);
		void               MakeImmune(Blade& a_blade, RE::TESFormID a_id, float a_seconds);
		void               ConvertLeftover(Blade& a_blade, RE::Actor* a_caster, bool a_kineticSpent);

		[[nodiscard]] float DurabilityFrac(const Blade& a_blade)
		{
			if (a_blade.charge.maxDurability <= 0.0f) {
				return 1.0f;
			}
			return a_blade.charge.durability / a_blade.charge.maxDurability;
		}

		void ReleaseSound(Blade& a_blade)
		{
			Audio::Release(a_blade.loopSound);
		}

		void HurtRadius(
			Blade&      a_blade,
			RE::Actor*  a_caster,
			float       a_radius,
			float       a_damage,
			bool        a_shove)
		{
			if (!a_caster || a_radius <= 0.0f || a_damage <= 0.0f) {
				return;
			}
			const auto& cfg = Config::Get();
			const auto  nearby = Targeting::ActorsNearPoint(
				a_caster,
				a_blade.pos,
				a_radius,
				cfg.SawHurtsCaster() ? nullptr : a_caster);
			bool any = false;
			for (auto* victim : nearby) {
				if (!victim || IsImmune(a_blade, victim->GetFormID())) {
					continue;
				}
				if (!victim->IsHostileToActor(a_caster)) {
					continue;
				}
				Kinetics::ApplyDamage(victim, a_damage);
				if (a_shove) {
					const float shove = std::clamp(a_damage * 0.08f, 1.0f, 20.0f);
					(void)Motion::Shove(a_caster, victim, shove);
					Kinetics::Track(victim, a_caster);
				}
				MakeImmune(a_blade, victim->GetFormID(), cfg.SawHitCooldown());
				any = true;
			}
			if (any) {
				Triggers::ReportImpact();
				Triggers::RememberHit(a_blade.pos);
			}
		}

		void PullTick(Blade& a_blade, RE::Actor* a_caster, float a_seconds)
		{
			if (!a_blade.pull || !a_caster) {
				return;
			}
			const auto& cfg = Config::Get();
			if (cfg.SawPullRange() <= 0.0f || cfg.SawPullForce() <= 0.0f) {
				return;
			}
			const auto nearby = Targeting::ActorsNearPoint(
				a_caster,
				a_blade.pos,
				cfg.SawPullRange(),
				cfg.SawHurtsCaster() ? nullptr : a_caster);
			bool any = false;
			for (auto* victim : nearby) {
				if (!victim || victim->IsDead()) {
					continue;
				}
				if (!victim->IsHostileToActor(a_caster)) {
					continue;
				}
				auto        toDisc = a_blade.pos - victim->GetPosition();
				const float dist = toDisc.Unitize();
				if (dist <= 1.0f) {
					continue;
				}
				const float pull = cfg.SawPullForce() * a_seconds *
				                   std::clamp(1.0f - (dist / cfg.SawPullRange()), 0.2f, 1.0f);
				(void)Motion::Push(victim, toDisc * pull);
				any = true;
			}
			if (any) {
				(void)Construct::TakePotential(
					a_blade.charge,
					std::clamp(cfg.SawPullPotentialDrain() * a_seconds, 0.0f, 1.0f));
				a_blade.omega += cfg.SawOverspinOmega() * 0.12f * a_seconds;
			}
		}

		void TryOverspin(Blade& a_blade, RE::Actor* a_caster)
		{
			if (a_blade.overspinFired || !a_caster) {
				return;
			}
			const auto& cfg = Config::Get();
			if (a_blade.omega < cfg.SawOverspinOmega()) {
				return;
			}
			a_blade.overspinFired = true;
			const float dump = SpinEnergy(a_blade) * cfg.SawOverspinFraction();
			a_blade.omega *= std::sqrt(std::max(0.0f, 1.0f - cfg.SawOverspinFraction()));
			const float damage = std::min(dump * cfg.SawEnergyToDamage(), cfg.SawMaxDamage());
			HurtRadius(a_blade, a_caster, cfg.SawOverspinRadius(), damage, true);
			Audio::Play("saw_overspin", a_blade.pos, false);
			Triggers::SampleSpeed(a_blade.omega * a_blade.radius);
			Triggers::SamplePotential(dump);
		}

		void TryFailing(Blade& a_blade, RE::Actor* a_caster)
		{
			if (!a_caster) {
				return;
			}
			const auto& cfg = Config::Get();
			if (DurabilityFrac(a_blade) > cfg.SawEntropyDurability()) {
				return;
			}

			if (!a_blade.rendFired) {
				a_blade.rendFired = true;
				const float taken = Construct::TakePotential(
					a_blade.charge, cfg.SawRendPotentialFraction());
				const float damage = std::min(
					Energy(a_blade) * cfg.SawRendDamageScale() +
						taken * cfg.SawEnergyToDamage(),
					cfg.SawMaxDamage());
				HurtRadius(a_blade, a_caster, cfg.SawOverspinRadius(), damage, true);
				Audio::Play("saw_hit", a_blade.pos, false);
			}

			if (!a_blade.entropyFired) {
				a_blade.entropyFired = true;
				const float taken = Construct::TakePotential(
					a_blade.charge, cfg.SawEntropyPotentialDrain());
				HurtRadius(
					a_blade,
					a_caster,
					cfg.SawOverspinRadius(),
					std::min(taken * cfg.SawEnergyToDamage(), cfg.SawMaxDamage()),
					false);
				Audio::Play("saw_break", a_blade.pos, false);
				for (const auto id : a_blade.payloads) {
					auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id);
					if (!payload || !Targeting::IsFieldSpell(payload)) {
						continue;
					}
					(void)Field::AtPoint(
						a_caster,
						payload,
						a_blade.pos,
						1,
						nullptr,
						cfg.SawEntropyFieldLife());
				}
			}
		}

		void QueueEcho(const Blade& a_src)
		{
			const auto& cfg = Config::Get();
			if (a_src.isEcho || cfg.SawEchoDelay() <= 0.0f ||
			    cfg.SawEchoEnergyFraction() <= 0.0f) {
				return;
			}
			Blade echo = a_src;
			echo.trail = {};
			echo.isEcho = true;
			echo.host = 0;
			echo.overspinFired = false;
			echo.entropyFired = false;
			echo.rendFired = false;
			echo.echoed = true;
			echo.loopSound = 0;
			echo.grind = 0.0f;
			const float share = std::sqrt(std::max(0.05f, cfg.SawEchoEnergyFraction()));
			echo.speed *= share;
			echo.omega *= share;
			echo.mass *= share;
			echo.charge.arcane *= cfg.SawEchoEnergyFraction();
			echo.charge.potential *= cfg.SawEchoEnergyFraction();
			echo.charge.durability *= cfg.SawEchoEnergyFraction();
			echo.charge.maxDurability *= cfg.SawEchoEnergyFraction();
			echo.remaining = std::max(0.75f, a_src.lifespan * cfg.SawEchoEnergyFraction());
			echo.twineId = 0;
			g_echoes.push_back({ std::move(echo), cfg.SawEchoDelay() });
			Audio::Play("saw_echo", a_src.pos, false);
		}

		void Finish(
			Blade&     a_blade,
			RE::Actor* a_caster,
			bool       a_kineticSpent,
			bool       a_allowEcho)
		{
			EnqueueHydraBlades(a_blade, a_caster, Hydra::Condition::Break);
			EnqueueClusterBombBlades(
				a_blade, a_caster, ClusterBomb::Condition::Break, false);
			EnqueueForkingBlades(a_blade, a_caster, Forking::Condition::Impact);
			DropTwine(a_blade);
			if (a_blade.charge.gravityMatrix || GravityMatrix::Active() || GravityMatrix::Armed()) {
				(void)GravityMatrix::OpenField(
					a_caster,
					a_blade.pos,
					a_blade.charge.arcane,
					a_blade.charge.potential,
					GravityMatrix::Condition::Break,
					a_blade.charge.material,
					false,
					a_blade.charge.gravityVolley);
			}
			if (a_blade.charge.energyLeach || EnergyLeach::Live()) {
				(void)EnergyLeach::HarvestAt(
					a_caster,
					a_blade.pos,
					0.0f,
					a_blade.charge.arcane,
					&a_blade.charge);
			}
			if (a_blade.charge.devouringChaos || DevouringChaos::Active() || DevouringChaos::Armed()) {
				(void)DevouringChaos::OpenField(
					a_caster,
					a_blade.pos,
					a_blade.charge.arcane,
					a_blade.charge.potential,
					DevouringChaos::Condition::Break,
					a_blade.charge.material,
					false);
			}
			ReleaseSound(a_blade);
			const auto& cfg = Config::Get();
			if (a_allowEcho && !a_blade.isEcho &&
			    cfg.SawEchoDelay() > 0.0f && cfg.SawEchoEnergyFraction() > 0.0f) {
				const float keep = cfg.SawEchoEnergyFraction();
				QueueEcho(a_blade);
				const float dumpArcane = a_blade.charge.arcane * (1.0f - keep);
				const float dumpPotential =
					(a_blade.charge.potential + (a_kineticSpent ? 0.0f : Energy(a_blade))) *
					(1.0f - keep);
				if (!Groundburst::TryBurst(
						a_caster, a_blade.pos, &a_blade.charge, dumpPotential, true)) {
					Construct::Dump(a_caster, a_blade.pos, dumpArcane, dumpPotential);
				}
				a_blade.charge = {};
				return;
			}
			ConvertLeftover(a_blade, a_caster, a_kineticSpent);
		}

		[[nodiscard]] float SpellDuration(RE::SpellItem* a_spell)
		{
			if (!a_spell || a_spell->listOfEffects.empty() || !a_spell->listOfEffects.front()) {
				return 0.0f;
			}
			return std::max(0.0f, static_cast<float>(a_spell->listOfEffects.front()->data.duration));
		}

		void MakeImmune(Blade& a_blade, RE::TESFormID a_id, float a_seconds)
		{
			for (auto& entry : a_blade.immune) {
				if (entry.id == a_id) {
					entry.remaining = std::max(entry.remaining, a_seconds);
					return;
				}
			}
			a_blade.immune.push_back({ a_id, a_seconds });
		}

		[[nodiscard]] bool IsImmune(const Blade& a_blade, RE::TESFormID a_id)
		{
			for (const auto& entry : a_blade.immune) {
				if (entry.id == a_id && entry.remaining > 0.0f) {
					return true;
				}
			}
			return false;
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
				aim.z += Config::Get().SawLaunchHeight();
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

		void ApplyPayloads(RE::Actor* a_caster, const Blade& a_blade, RE::Actor* a_victim)
		{
			if (!a_caster || !a_victim || !a_victim->IsHostileToActor(a_caster)) {
				return;
			}
			if (auto* spell = a_blade.spell ?
					RE::TESForm::LookupByID<RE::SpellItem>(a_blade.spell) :
					nullptr) {
				(void)VmBridge::CastSpell(a_caster, spell, a_victim);
			}
			for (const auto id : a_blade.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
		}

		void ConvertLeftover(Blade& a_blade, RE::Actor* a_caster, bool a_kineticSpent)
		{
			const float potential = a_blade.charge.potential +
				(a_kineticSpent ? 0.0f : Energy(a_blade));
			if (!Groundburst::TryBurst(a_caster, a_blade.pos, &a_blade.charge, potential, true)) {
				Construct::Dump(a_caster, a_blade.pos, a_blade.charge.arcane, potential);
			}
			a_blade.charge = {};
		}

		void Strike(Blade& a_blade, RE::Actor* a_caster, RE::Actor* a_victim, bool a_grind)
		{
			const auto& cfg = Config::Get();
			const float energy = Energy(a_blade);
			const float scale = a_grind ? (cfg.SawGrindRate() * a_blade.grind) : 1.0f;
			const float bounceMul =
				1.0f + static_cast<float>(a_blade.bounceIndex) * cfg.SawBounceDamageStep();
			const float phaseMul = a_blade.phaseSlash ? cfg.SawPhaseDamageScale() : 1.0f;
			const float damage = std::min(
				energy * cfg.SawEnergyToDamage() * scale * bounceMul * phaseMul,
				cfg.SawMaxDamage() * (a_grind ? std::min(1.0f, scale) : 1.0f));
			float hurt = damage;
			if (a_blade.piercing) {
				hurt = Piercing::ScaleDamage(a_caster, a_victim, hurt);
			} else {
				if (a_blade.hydraGen) {
					hurt *= Hydra::FriendlyScale(a_caster, a_victim);
				}
				if (a_blade.clusterBombGen) {
					hurt *= ClusterBomb::FriendlyScale(a_caster, a_victim);
				}
				if (a_blade.forkingGen) {
					hurt *= Forking::FriendlyScale(a_caster, a_victim);
				}
			}
			if (a_blade.twineId) {
				hurt *= Twining::Resonance(a_blade.twineId);
			}

			Kinetics::ApplyDamage(a_victim, hurt);
			if (!a_grind) {
				ApplyPayloads(a_caster, a_blade, a_victim);
				const float shove = std::clamp(energy * cfg.SawEnergyToShove(), 1.0f, 20.0f);
				(void)Motion::Shove(a_caster, a_victim, shove);
				Kinetics::Track(a_victim, a_caster);
				MakeImmune(a_blade, a_victim->GetFormID(), cfg.SawHitCooldown());
				if (a_blade.charge.seeking) {
					Seeking::OnHit(a_blade.seek, a_victim);
				}
				if (a_blade.twineId) {
					Twining::OnHit(a_blade.twineId, a_victim->GetPosition());
				}
				Triggers::ReportImpact();
				Triggers::RememberHit(a_blade.pos);
				Audio::Play("saw_hit", a_blade.pos, false);
				if (a_blade.phaseSlash && a_blade.charge.arcane > 0.0f) {
					a_blade.charge.arcane *= std::clamp(1.0f - cfg.SawPhaseArcaneCost(), 0.0f, 1.0f);
				}
			}
			Triggers::SampleSpeed(a_blade.speed);
			Triggers::SamplePotential(energy);

			const float strain = a_grind ?
				(cfg.SawGrindStress() * a_blade.grind) :
				cfg.SawImpactStress();
			if (Construct::Stress(a_blade.charge, strain)) {
				Triggers::ReportBroken();
			}

			if (!a_grind && a_blade.hydraGen && a_caster && a_victim &&
			    a_victim->IsHostileToActor(a_caster)) {
				EnqueueHydraBlades(a_blade, a_caster, Hydra::Condition::Impact);
			}
			if (!a_grind && a_blade.clusterBombGen && a_caster && a_victim &&
			    a_victim->IsHostileToActor(a_caster)) {
				EnqueueClusterBombBlades(
					a_blade, a_caster, ClusterBomb::Condition::Impact, true);
			}
			if (!a_grind && a_blade.forkingGen && a_caster && a_victim &&
			    a_victim->IsHostileToActor(a_caster)) {
				EnqueueForkingBlades(a_blade, a_caster, Forking::Condition::Impact);
				if (a_blade.forkingGrew) {
					a_blade.charge = {};
					a_blade.remaining = 0.0f;
				}
			}

			if (cfg.Verbose() && !a_grind) {
				REX::DEBUG(
					"[Saw] struck '{}' v={:.0f} ω={:.0f} E={:.0f} -> {:.1f} dmg.",
					a_victim->GetDisplayFullName(),
					a_blade.speed,
					a_blade.omega,
					energy,
					hurt);
			}
		}

		void Fracture(const Blade& a_parent, std::vector<Blade>& a_out)
		{
			const auto&         cfg = Config::Get();
			const std::uint32_t count = std::max<std::uint32_t>(2, cfg.SawClusterCount());
			const float         share = 1.0f / std::sqrt(static_cast<float>(count));

			RE::NiPoint3 u;
			RE::NiPoint3 v;
			BuildFrame(a_parent.dir, u, v);
			const float spread = cfg.SawClusterSpread();

			for (std::uint32_t i = 0; i < count; ++i) {
				Blade child = a_parent;
				child.trail = {};
				child.contact = Contact::kHit;
				child.path = Path::kScatter;
				child.host = 0;
				child.splitsLeft = 0;
				child.contactsLeft = 1;
				child.speed = a_parent.speed * share;
				child.omega = a_parent.omega * share;
				child.mass = a_parent.mass / static_cast<float>(count);
				child.remaining = cfg.SawClusterLifetime();
				child.immune = a_parent.immune;

				const float angle = (6.2831853f * static_cast<float>(i)) /
				                    static_cast<float>(count);
				auto        dir = a_parent.dir +
				           ((u * std::cos(angle)) + (v * std::sin(angle))) * spread;
				if (dir.Unitize() > 0.0f) {
					child.dir = dir;
				}
				BuildFrame(child.dir, child.axisU, child.axisV);
				child.center = child.pos;
				child.charge.arcane = a_parent.charge.arcane / static_cast<float>(count);
				child.charge.potential = a_parent.charge.potential / static_cast<float>(count);
				child.charge.durability = a_parent.charge.durability / static_cast<float>(count);
				child.charge.maxDurability = a_parent.charge.maxDurability / static_cast<float>(count);
				child.loopSound = 0;
				child.hydraGrew = true;
				child.clusterBombGrew = true;
				child.twineId = 0;
				a_out.push_back(std::move(child));
			}
		}

		[[nodiscard]] bool SeekBounce(Blade& a_blade, RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();
			const auto  nearby = Targeting::ActorsNearPoint(
				a_caster,
				a_blade.pos,
				cfg.SawBounceRange(),
				cfg.SawHurtsCaster() ? nullptr : a_caster);

			for (auto* candidate : nearby) {
				if (!candidate || IsImmune(a_blade, candidate->GetFormID())) {
					continue;
				}
				if (a_caster && !candidate->IsHostileToActor(a_caster)) {
					continue;
				}
				auto aim = candidate->GetPosition();
				aim.z += cfg.SawLaunchHeight() * 0.5f;
				auto dir = aim - a_blade.pos;
				if (dir.Unitize() <= 0.0f) {
					continue;
				}
				a_blade.dir = dir;
				BuildFrame(a_blade.dir, a_blade.axisU, a_blade.axisV);
				a_blade.center = a_blade.pos;
				return true;
			}
			return false;
		}

		void Steer(Blade& a_blade, RE::Actor* a_caster, float a_seconds)
		{
			const auto& cfg = Config::Get();
			RE::Actor*  target = Targeting::CombatTarget(a_caster);
			if (!target) {
				const auto nearby = Targeting::ActorsNearPoint(
					a_caster,
					a_blade.pos,
					cfg.SawHomingRange(),
					a_caster);
				for (auto* candidate : nearby) {
					if (candidate && (!a_caster || candidate->IsHostileToActor(a_caster))) {
						target = candidate;
						break;
					}
				}
			}
			if (!target) {
				return;
			}

			auto aim = target->GetPosition();
			aim.z += cfg.SawLaunchHeight() * 0.5f;
			auto wanted = aim - a_blade.pos;
			if (wanted.Unitize() <= 0.0f) {
				return;
			}

			const float step = std::clamp(cfg.SawHomingTurnRate() * a_seconds, 0.0f, 1.0f);
			auto        blended = a_blade.dir + ((wanted - a_blade.dir) * step);
			if (blended.Unitize() > 0.0f) {
				a_blade.dir = blended;
			}
		}

		void DropOldest()
		{
			if (g_blades.empty()) {
				return;
			}
			auto* caster = g_blades.front().caster ?
				RE::TESForm::LookupByID<RE::Actor>(g_blades.front().caster) :
				nullptr;
			Finish(g_blades.front(), caster, false, false);
			g_blades.erase(g_blades.begin());
		}
	}

	void InitMarkers()
	{
		Forms::RegisterOwner(kMarkerOwner, ApplyMarker);
		Refs::RegisterTransientOwner(kMarkerOwner);
		// DynamicForms parks the loaded references. Forget the former game's
		// leases without looking up old IDs in the new save.
		SFCF::SaveSidecar::Register(kMarkerOwner, [] { return nlohmann::json{}; },
			[](const nlohmann::json*) {
				g_caltrops.clear();
				for (auto& blade : g_blades) blade.trail = {};
				for (auto& blade : g_pending) blade.trail = {};
				for (auto& echo : g_echoes) echo.blade.trail = {};
			});
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads)
	{
		if (!a_caster || !a_spell || !Config::Get().SawEnabled()) {
			return false;
		}

		const auto&         cfg = Config::Get();
		const std::uint32_t emittersN = std::max<std::uint32_t>(1, a_projectiles);
		const auto          motion = Travel::ReadMotion(a_spell, a_payloads);
		const bool          twine = Twining::Active();
		const std::uint32_t count = twine ? 2u : emittersN;
		while (g_blades.size() + count > cfg.SawMaxLive()) {
			DropOldest();
		}

		float life = SpellDuration(a_spell);
		if (life <= 0.0f) {
			life = cfg.SawLifetime();
		}
		life = std::max(0.25f, life);
		life += Spirally::ExtraLife();

		const float emitters = static_cast<float>(emittersN);
		const float mass = twine ?
			cfg.SawMass() :
			std::max(1.0f, cfg.SawMass() / emitters);

		Blade base;
		base.caster = a_caster->GetFormID();
		base.spell = a_spell->GetFormID();
		base.path = PathOf(a_spell);
		base.contact = ContactOf(a_spell);
		base.motionSpiral = motion.spiral;
		base.motionHoming = motion.homing;
		base.motionOrbit = motion.orbit;
		base.motionSpirally = motion.spirally;
		if (motion.orbit) {
			base.path = Path::kOrbit;
		} else if (motion.homing) {
			base.path = Path::kHoming;
		} else if (motion.spiral || motion.spirally) {
			base.path = Path::kSpiral;
		}
		{
			const auto contact = Travel::ReadContact(a_spell, a_payloads);
			if (contact.cluster) {
				base.contact = Contact::kCluster;
			} else if (contact.bounce) {
				base.contact = Contact::kBounce;
			} else if (contact.pierce) {
				base.contact = Contact::kPierce;
			}
		}
		base.pull = a_spell->HasKeywordString(Targeting::kPullKeyword);
		base.phaseSlash = a_spell->HasKeywordString(Targeting::kPierceKeyword) ||
			Piercing::Active();
		if (Piercing::Active()) {
			base.contact = Contact::kPierce;
			base.piercing = true;
		}
		base.mass = mass;
		const bool scatter = SpellForms::TraitsFor(a_spell).caltrops;
        // Legacy Saw settings are in centimetres. WorldRay expects metres.
        base.speed = scatter ? cfg.SawSpeed() * .01f : cfg.SawSpeed();
		base.omega = cfg.SawOmega();
		base.radius = cfg.SawRadius() * (scatter ? .01f : 1.f);
		base.remaining = life;
		base.lifespan = life;
		base.pos = a_caster->GetPosition();
		base.pos.z += cfg.SawLaunchHeight() * (scatter ? .01f : 1.f);
		base.pos = Muzzle::From(a_caster, base.pos);
		base.spawnZ = base.pos.z;
		base.dir = AimFrom(a_caster, base.pos);
		BuildFrame(base.dir, base.axisU, base.axisV);
		base.center = base.pos;

		switch (base.contact) {
		case Contact::kPierce:
			base.contactsLeft = std::max<std::uint32_t>(1, cfg.SawPierces());
			if (base.piercing) {
				base.contactsLeft = std::max(base.contactsLeft, Piercing::MultiHitCap());
			}
			break;
		case Contact::kBounce:
			base.contactsLeft = std::max<std::uint32_t>(1, cfg.SawBounces());
			break;
		case Contact::kCluster:
			base.splitsLeft = 1;
			break;
		default:
			break;
		}

		if (a_payloads) {
			for (auto* payload : *a_payloads) {
				if (payload && payload != a_spell) {
					base.payloads.push_back(payload->GetFormID());
				}
			}
		}

		RE::NiPoint3 u;
		RE::NiPoint3 v;
		BuildFrame(base.dir, u, v);
		const float spread = cfg.SawSpread();

		for (std::uint32_t i = 0; i < count; ++i) {
			Blade blade = base;
			if (scatter && i == 0) {
				blade.trail.left = 4;
				blade.trailCell = CellOf(a_caster);
			}
			if (!twine && count > 1 && !blade.motionOrbit) {
				const float angle = (6.2831853f * static_cast<float>(i)) / emitters;
				auto        dir = base.dir + ((u * std::cos(angle)) + (v * std::sin(angle))) * spread;
				if (dir.Unitize() > 0.0f) {
					blade.dir = dir;
				}
				BuildFrame(blade.dir, blade.axisU, blade.axisV);
			}
			if (blade.motionOrbit && !twine) {
				blade.phase = (6.2831853f * static_cast<float>(i)) / emitters;
			}
			if (twine) {
				const float share = (i == 0) ?
					Twining::ShareA() :
					(1.0f - Twining::ShareA());
				blade.mass = base.mass * share;
				blade.twineId = Twining::AllocId();
				blade.charge = Construct::Make(Construct::LastCost() * share, blade.mass);
			} else {
				blade.charge = Construct::Make(Construct::LastCost() / emitters, blade.mass);
			}
			if (Hydra::Active() || blade.charge.hydra) {
				blade.hydraGen = 1;
			}
			if (ClusterBomb::Active() || blade.charge.clusterBomb) {
				blade.clusterBombGen = 1;
			}
			if (Forking::Active() || blade.charge.forking) {
				blade.forkingGen = 1;
			}
			if (Seeking::Wanted() || blade.charge.seeking) {
				blade.charge.seeking = true;
				blade.charge.seekTurnMul = Seeking::TurnMulNow();
				blade.seek.turnMul = blade.charge.seekTurnMul;
			}
			if (blade.charge.spirally || blade.motionSpirally || blade.motionSpiral) {
				const float phase = (count > 1 && !twine) ?
					(6.2831853f * static_cast<float>(i) / emitters) :
					0.0f;
				Spirally::Begin(blade.helix, blade.pos, blade.dir, phase);
				if (blade.motionSpirally) {
					blade.charge.spirally = true;
				}
			}
			if (!blade.motionOrbit && (blade.charge.grenade || LobbingGrenade::Active())) {
				(void)LobbingGrenade::Launch(blade.dir, blade.speed, blade.grenade, false);
			}
			if (blade.omega >= cfg.SawSpinSoundThreshold()) {
				blade.loopSound = Audio::Play("saw_loop", blade.pos, true);
			}
			g_blades.push_back(std::move(blade));
		}

		if (twine && g_blades.size() >= 2) {
			auto& strandB = g_blades[g_blades.size() - 1];
			auto& strandA = g_blades[g_blades.size() - 2];
			if (strandA.twineId && strandB.twineId) {
				Twining::Bind(
					strandA.twineId,
					strandB.twineId,
					strandA.pos,
					strandA.dir,
					std::sqrt(emitters));
			}
		}

		Construct::Spawn(a_caster, life);
		Audio::Play("saw_spawn", base.pos, false);

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[Saw] launched {} disc(s) m={:.1f} v={:.0f} ω={:.0f} I={:.0f} E={:.0f}.",
				count,
				mass,
				base.speed,
				base.omega,
				Inertia(base),
				Energy(base));
		}
		return true;
	}

	void Update(float a_seconds)
	{
		if (a_seconds <= 0.0f) {
			return;
		}

		const auto& cfg = Config::Get();
		const auto  cap = cfg.SawMaxLive();
		UpdateCaltrops(a_seconds);
		for (auto& child : g_pending) {
			if (g_blades.size() >= cap) {
				break;
			}
			if (child.omega >= cfg.SawSpinSoundThreshold()) {
				child.loopSound = Audio::Play("saw_loop", child.pos, true);
			}
			g_blades.push_back(std::move(child));
		}
		g_pending.clear();
		if (g_blades.empty() && g_echoes.empty()) {
			return;
		}

		float              tickMax = 0.0f;
		std::vector<Blade> spawned;

		for (auto it = g_echoes.begin(); it != g_echoes.end();) {
			it->wait -= a_seconds;
			if (it->wait > 0.0f) {
				++it;
				continue;
			}
			if (it->blade.omega >= cfg.SawSpinSoundThreshold()) {
				it->blade.loopSound = Audio::Play("saw_loop", it->blade.pos, true);
			}
			spawned.push_back(std::move(it->blade));
			it = g_echoes.erase(it);
		}

		for (auto it = g_blades.begin(); it != g_blades.end();) {
			auto& blade = *it;

			blade.remaining -= a_seconds;
			Construct::TickLife(blade.charge, a_seconds, std::max(blade.remaining, 0.0f));
			auto* caster = blade.caster ? RE::TESForm::LookupByID<RE::Actor>(blade.caster) : nullptr;
			if (caster && blade.forkingGen) {
				Forking::Condition cond = Forking::Condition::Timer;
				const float elapsed = std::max(0.0f, blade.lifespan - blade.remaining);
				if (Forking::PickMidair(elapsed, blade.forkingGen, caster, blade.pos, cond)) {
					EnqueueForkingBlades(blade, caster, cond);
					if (blade.forkingGrew) {
						ReleaseSound(blade);
						DropTwine(blade);
						blade.charge = {};
						it = g_blades.erase(it);
						continue;
					}
				}
			}
			if (!caster || blade.remaining <= 0.0f || !Construct::Alive(blade.charge)) {
				const bool timedOut = caster && blade.remaining <= 0.0f && Construct::Alive(blade.charge);
				if (!Construct::Alive(blade.charge)) {
					Triggers::ReportBroken();
				}
				Finish(blade, caster, false, timedOut);
				it = g_blades.erase(it);
				continue;
			}

			for (auto& entry : blade.immune) {
				entry.remaining -= a_seconds;
			}

			blade.omega *= std::exp(-cfg.SawSpinDrag() * a_seconds);
			if (blade.path == Path::kOrbit) {
				blade.omega = std::max(blade.omega, cfg.SawOmega());
			}
			if (blade.path != Path::kOrbit && blade.host == 0) {
				blade.speed *= std::exp(-cfg.SawDrag() * a_seconds);
			}

			const auto from = blade.pos;

			if (blade.host != 0) {
				auto* host = RE::TESForm::LookupByID<RE::Actor>(blade.host);
				if (!host || host->IsDead()) {
					blade.host = 0;
					blade.contact = Contact::kHit;
					blade.speed = std::max(blade.speed, cfg.SawSpeed() * 0.25f);
				} else {
					blade.pos = host->GetPosition();
					blade.pos.z += cfg.SawLaunchHeight() * 0.35f;
					blade.grind = a_seconds;
					Strike(blade, caster, host, true);
					blade.grind = 0.0f;
					if (!Construct::Alive(blade.charge)) {
						Finish(blade, caster, true, false);
						it = g_blades.erase(it);
						continue;
					}
					Triggers::SampleTension(blade.omega * blade.radius);
					TryFailing(blade, caster);
					Audio::Move(blade.loopSound, blade.pos);
					tickMax = std::max(tickMax, from.GetDistance(blade.pos));
					++it;
					continue;
				}
			}

			const float fuel = Travel::ChargeMul(blade.charge.arcane, blade.mass);
			const bool  twined = blade.twineId != 0;
			const bool  twineLeader = twined && Twining::IsLeader(blade.twineId);
			if (twined && twineLeader) {
				blade.pos = blade.center;
			}

			if ((!twined || twineLeader) && blade.charge.seeking) {
				(void)Seeking::Tick(
					caster,
					blade.pos,
					blade.dir,
					blade.speed,
					a_seconds,
					blade.seek,
					&blade.charge.arcane);
			} else if ((!twined || twineLeader) && blade.motionHoming) {
				(void)Travel::Steer(
					caster,
					blade.pos,
					blade.dir,
					a_seconds,
					cfg.SawHomingTurnRate(),
					cfg.SawHomingRange(),
					cfg.SawLaunchHeight(),
					fuel,
					&blade.charge.arcane);
			}
			if (!blade.motionOrbit &&
			    (!twined || twineLeader) &&
			    LobbingGrenade::OwnsGravity(blade.grenade)) {
				if (LobbingGrenade::Tick(
						caster,
						blade.pos,
						blade.dir,
						blade.speed,
						a_seconds,
						blade.grenade)) {
					Finish(blade, caster, false, false);
					it = g_blades.erase(it);
					continue;
				}
			}
			if (blade.motionOrbit && (!twined || twineLeader)) {
				Travel::Orbit(
					caster,
					blade.pos,
					blade.dir,
					blade.speed,
					a_seconds,
					cfg.SawOrbitRadius(),
					cfg.SawOrbitRate(),
					cfg.SawLaunchHeight(),
					fuel);
			}
			if (twined) {
				if (twineLeader) {
					if (blade.charge.spirally || blade.motionSpirally || blade.motionSpiral) {
						Travel::Spin(
							blade.dir,
							blade.helix,
							a_seconds,
							(blade.charge.spirally || blade.motionSpirally) ?
								cfg.SpirallySpinRate() :
								cfg.SawSpiralRate(),
							(blade.charge.spirally || blade.motionSpirally) ?
								cfg.SpirallyRadius() :
								cfg.SawSpiralRadius(),
							fuel,
							&blade.charge.arcane,
							blade.charge.wild);
					}
					Travel::Step(blade.pos, blade.dir, blade.speed, a_seconds);
					blade.center = blade.pos;
				}
				const auto off = Twining::Tick(
					blade.twineId, blade.center, blade.dir, a_seconds);
				blade.pos = blade.center + off;
			} else if (blade.charge.spirally || blade.motionSpirally) {
				(void)Spirally::Tick(
					caster,
					blade.pos,
					blade.dir,
					blade.speed,
					a_seconds,
					blade.helix,
					&blade.charge.arcane,
					blade.mass,
					blade.charge.wild);
			} else {
				if (blade.motionSpiral) {
					Travel::Spin(
						blade.dir,
						blade.helix,
						a_seconds,
						cfg.SawSpiralRate(),
						cfg.SawSpiralRadius(),
						fuel,
						&blade.charge.arcane,
						blade.charge.wild);
				}
				Travel::Step(blade.pos, blade.dir, blade.speed, a_seconds);
			}

			const float stepped = from.GetDistance(blade.pos);
			tickMax = std::max(tickMax, stepped);
			if (!blade.motionOrbit &&
			    blade.host == 0 &&
			    LobbingGrenade::OwnsGravity(blade.grenade)) {
				const float drop = LobbingGrenade::FloorDrop();
				if (blade.pos.z <= blade.spawnZ - drop) {
					if (!LobbingGrenade::OnHit(blade.dir, blade.speed, blade.grenade)) {
						blade.pos.z = blade.spawnZ - drop + 6.0f;
					} else {
						Finish(blade, caster, false, false);
						it = g_blades.erase(it);
						continue;
					}
				}
			}
			Triggers::SampleSpeed(std::max(blade.speed, blade.omega * blade.radius * 0.01f));
			Triggers::SamplePotential(Energy(blade));
			PullTick(blade, caster, a_seconds);
			TryOverspin(blade, caster);
			TryFailing(blade, caster);
			Audio::Move(blade.loopSound, blade.pos);

			const auto midpoint = from + ((blade.pos - from) * 0.5f);
			const auto nearby = Targeting::ActorsNearPoint(
				caster,
				midpoint,
				blade.radius + (stepped * 0.5f),
				cfg.SawHurtsCaster() ? nullptr : caster);

			if (blade.motionOrbit && blade.contact != Contact::kEmbed) {
				DropCaltrops(blade, caster, from, blade.pos, a_seconds);
				for (auto* victim : nearby) {
					if (!victim || IsImmune(blade, victim->GetFormID())) {
						continue;
					}
					const auto hit = ClosestOnSegment(victim->GetPosition(), from, blade.pos);
					if (hit.distance <= blade.radius) {
						Strike(blade, caster, victim, false);
					}
				}
				if (!Construct::Alive(blade.charge)) {
					Finish(blade, caster, true, false);
					it = g_blades.erase(it);
					continue;
				}
				++it;
				continue;
			}

			RE::Actor* struck = nullptr;
			float      first = 2.0f;
			for (auto* victim : nearby) {
				if (!victim || IsImmune(blade, victim->GetFormID())) {
					continue;
				}
				const auto hit = ClosestOnSegment(victim->GetPosition(), from, blade.pos);
				if (hit.distance <= blade.radius && hit.along < first) {
					first = hit.along;
					struck = victim;
				}
			}

			if (struck) blade.pos = from + ((blade.pos - from) * first);
            DropCaltrops(blade, caster, from, blade.pos, a_seconds * std::min(first,1.f));
            if (struck) {
				const bool allyGhost = blade.piercing && caster &&
					!Piercing::MayHitAlly(caster, struck);
				if (!allyGhost) {
					Strike(blade, caster, struck, false);
				} else {
					MakeImmune(blade, struck->GetFormID(), cfg.SawHitCooldown());
				}

				if (!allyGhost && !Construct::Alive(blade.charge)) {
					Finish(blade, caster, true, false);
					it = g_blades.erase(it);
					continue;
				}

				bool spent = true;
				switch (blade.contact) {
				case Contact::kPierce:
					if (blade.piercing) {
						const float before = blade.speed;
						const auto after = Piercing::ConsumeHit(
							caster,
							struck,
							blade.pierceHits,
							blade.speed,
							&blade.charge.potential,
							blade.pos,
							blade.dir);
						if (before > 0.01f) {
							blade.omega *= blade.speed / before;
						}
						spent = after == Piercing::After::Stop;
						if (after == Piercing::After::Ricochet) {
							spent = !SeekBounce(blade, caster);
						}
					} else {
						blade.speed *= std::clamp(1.0f - cfg.SawPierceLoss(), 0.0f, 1.0f);
						blade.omega *= std::clamp(1.0f - cfg.SawPierceLoss(), 0.0f, 1.0f);
						spent = --blade.contactsLeft == 0;
					}
					break;
				case Contact::kBounce:
					blade.speed *= std::clamp(cfg.SawRestitution(), 0.0f, 1.0f);
					blade.omega *= 1.0f + cfg.SawBounceDamageStep();
					++blade.bounceIndex;
					spent = (--blade.contactsLeft == 0) || !SeekBounce(blade, caster);
					break;
				case Contact::kCluster:
					if (blade.splitsLeft > 0) {
						blade.splitsLeft = 0;
						Fracture(blade, spawned);
					}
					spent = true;
					break;
				case Contact::kEmbed:
					DropTwine(blade);
					blade.host = struck->GetFormID();
					blade.speed = 0.0f;
					spent = false;
					break;
				default:
					break;
				}

				if (spent) {
					Finish(blade, caster, true, false);
					it = g_blades.erase(it);
					continue;
				}
			}

			++it;
		}

		g_blades.insert(g_blades.end(), spawned.begin(), spawned.end());
		g_tickTravel += tickMax;
	}

	std::size_t Count()
	{
		return g_blades.size();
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
		if (g_blades.empty() || a_radius <= 0.0f || a_seconds <= 0.0f) {
			return;
		}
		const float rangeSq = a_radius * a_radius;
		const auto  up = RE::NiPoint3{ 0.0f, 0.0f, 1.0f };
		const bool  skipSiblings = a_skipVolley != 0 && a_skipCaster != 0;
		for (auto& blade : g_blades) {
			if (skipSiblings &&
			    blade.caster == a_skipCaster &&
			    blade.charge.gravityVolley == a_skipVolley) {
				continue;
			}
			auto to = a_origin - blade.pos;
			const float distSq = to.SqrLength();
			if (distSq > rangeSq) {
				continue;
			}
			if (a_kind == NudgeKind::Drag) {
				blade.speed *= std::clamp(1.0f - 1.8f * a_seconds, 0.35f, 1.0f);
				continue;
			}
			if (to.Unitize() <= 0.0f) {
				continue;
			}
			const float fall = 1.0f - std::sqrt(distSq) / std::max(a_radius, 1.0f);
			const float kick = a_accel * fall * a_seconds / std::max(8.0f, blade.mass);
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
			auto vel = blade.dir * blade.speed + dir * (kick * 60.0f);
			const float speed = std::sqrt(vel.SqrLength());
			if (speed > 1.0f && vel.Unitize() > 0.0f) {
				blade.dir = vel;
				blade.speed = std::min(blade.speed + kick * 40.0f, speed);
			}
		}
	}

	float TotalPotential()
	{
		float total = 0.0f;
		for (const auto& blade : g_blades) {
			total += blade.charge.potential;
		}
		return total;
	}

	float DrainPotential(float a_fraction)
	{
		float taken = 0.0f;
		for (auto& blade : g_blades) {
			taken += Construct::TakePotential(blade.charge, a_fraction);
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
		for (auto& blade : g_blades) {
			auto* caster = blade.caster ? RE::TESForm::LookupByID<RE::Actor>(blade.caster) : nullptr;
			Finish(blade, caster, false, false);
		}
		Clear();
	}

	void Clear()
	{
		for (auto& blade : g_blades) {
			Audio::Release(blade.loopSound);
		}
		for (auto& echo : g_echoes) {
			Audio::Release(echo.blade.loopSound);
		}
		g_blades.clear();
		for (const auto& trap : g_caltrops) ParkMarker(trap.marker);
		g_caltrops.clear();
		g_echoes.clear();
		g_pending.clear();
		g_tickTravel = 0.0f;
	}
}
