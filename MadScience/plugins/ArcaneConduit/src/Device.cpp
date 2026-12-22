#include "Device.h"
#include "DeviceDelivery.h"
#include "WaveDelivery.h"
#include "MaterialCatalog.h"
#include "WorldRay.h"
#include "SpellForms.h"
#include "SpellCraft.h"
#include "SummonMotion.h"
#include "Muzzle.h"

#include "Audio.h"
#include "Config.h"
#include "Construct.h"
#include "EnergyLeach.h"
#include "FrameBudget.h"
#include "Groundburst.h"
#include "Host.h"
#include "Kinetics.h"
#include "Liquid.h"
#include "PlaceAim.h"
#include "LiveProjectile.h"
#include "MaterialFx.h"
#include "Motion.h"
#include "PhantomStrike.h"
#include "Apotheosis.h"
#include "PlanetContext.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VisualFx.h"
#include "VmBridge.h"
#include "Vortex.h"
#include "WaveField.h"
#include "Wetness.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValues.h"
#include "RE/B/BSContainer.h"
#include "RE/N/NiAVObject.h"
#include "RE/N/NiNode.h"
#include "RE/N/NiQuaternion.h"
#include "RE/N/NiPoint.h"
#include "RE/N/NiTransform.h"
#include "RE/P/Projectile.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectCELL.h"
#include "RE/T/TESObjectREFR.h"

#include "Util/FormLookup.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ARC::Device
{
	namespace
	{
		enum class Kind : std::uint8_t
		{
			kMine,
			kTurret,
			kDrone,
			kAlly,
			kSphere
		};

		struct Unit
		{
			Kind                       kind{ Kind::kMine };
			bool                       impact{ false };
			bool                       fluxBody{ false };
			float                      sweepTime{ 0.f };
			float                      facing{ 0.f };
			float                      focusTime{ 0.f };
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			RE::TESFormID              stickHost{ 0 };
			std::vector<RE::TESFormID> payloads;
			RE::NiPoint3               pos;
			RE::NiPoint3               dir;
			RE::NiPoint3               velocity;
			RE::NiPoint3               hold;
			float                      radius{ 0.0f };
			float                      triggerR{ 0.0f };
			float                      energy{ 0.0f };
			float                      damage{ 0.0f };
			float                      remaining{ 0.0f };
			float                      life0{ 0.0f };
			float                      armLeft{ 0.0f };
			float                      sinceTick{ 0.0f };
			float                      tickIv{ 0.80f };
			float                      speed{ 0.0f };
			float                      mass{ 28.0f };
			float                      floorZ{ 0.0f };
			float                      paintAcc{ 0.0f };
			RE::TESFormID              meshRef{ 0 };
			RE::TESFormID              requestedBody{ 0 };
			std::uint32_t              stack{ 1 };
			std::uint32_t              flags{ 0 };
			std::uint32_t              generation{ 0 };
			std::uint32_t              bounces{ 0 };
			Construct::Charge          charge{};
			bool                       flying{ false };
			bool                       recall{ false };
			bool                       live{ true };
			std::uint32_t              shellHits{ 0 };
			std::uint32_t              loopSound{ 0 };
		};

		struct Dart
		{
			bool                       impact{ false };
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			RE::TESFormID              victim{ 0 };
			RE::TESFormID              meshRef{ 0 };
			RE::NiPoint3               pos;
			RE::NiPoint3               dir;
			float                      speed{ 2400.0f };
			float                      damage{ 0.0f };
			float                      remaining{ 1.40f };
			float                      splash{ 0.0f };
			float                      splashR{ 0.0f };
			std::uint32_t              material{ 7 };
			bool                       live{ true };
		};

		std::vector<Unit> g_live;
		std::vector<Dart> g_darts;
		std::vector<MineParams> g_pending;
		std::vector<RE::TESFormID> g_pendingCaster;
		std::vector<RE::TESFormID> g_pendingSpell;
		std::vector<RE::NiPoint3> g_pendingPos;
		float             g_tickTravel{ 0.0f };
		float             g_acc{ 0.0f };

		[[nodiscard]] bool HasFlag(std::uint32_t a_flags, MineFlag a_bit)
		{
			return (a_flags & static_cast<std::uint32_t>(a_bit)) != 0;
		}

		[[nodiscard]] bool HasFlag(std::uint32_t a_flags, AllyFlag a_bit)
		{
			return (a_flags & static_cast<std::uint32_t>(a_bit)) != 0;
		}

		[[nodiscard]] bool HasFlag(std::uint32_t a_flags, TurretFlag a_bit)
		{
			return (a_flags & static_cast<std::uint32_t>(a_bit)) != 0;
		}

		[[nodiscard]] bool HasFlag(std::uint32_t a_flags, BroodFlag a_bit)
		{
			return (a_flags & static_cast<std::uint32_t>(a_bit)) != 0;
		}

		[[nodiscard]] bool IsOrbit(const Unit& a_unit)
		{
			return a_unit.kind == Kind::kDrone && HasFlag(a_unit.flags, BroodFlag::Orbit);
		}

		[[nodiscard]] std::size_t CountOrbit(RE::TESFormID a_caster = 0)
		{
			return static_cast<std::size_t>(std::count_if(
				g_live.begin(),
				g_live.end(),
				[a_caster](const Unit& a_unit) {
					if (!a_unit.live || !IsOrbit(a_unit)) {
						return false;
					}
					return a_caster == 0 || a_unit.caster == a_caster;
				}));
		}

		[[nodiscard]] std::size_t CountTurrets(RE::TESFormID a_caster = 0)
		{
			return static_cast<std::size_t>(std::count_if(
				g_live.begin(),
				g_live.end(),
				[a_caster](const Unit& a_unit) {
					if (!a_unit.live || a_unit.kind != Kind::kTurret) {
						return false;
					}
					return a_caster == 0 || a_unit.caster == a_caster;
				}));
		}

		[[nodiscard]] std::size_t CountSeekers()
		{
			return static_cast<std::size_t>(std::count_if(
				g_live.begin(),
				g_live.end(),
				[](const Unit& a_unit) {
					return a_unit.live && a_unit.kind == Kind::kDrone && !IsOrbit(a_unit);
				}));
		}

		[[nodiscard]] std::size_t CountSpheres(RE::TESFormID a_caster = 0)
		{
			return static_cast<std::size_t>(std::count_if(
				g_live.begin(),
				g_live.end(),
				[a_caster](const Unit& a_unit) {
					if (!a_unit.live || a_unit.kind != Kind::kSphere) {
						return false;
					}
					return a_caster == 0 || a_unit.caster == a_caster;
				}));
		}

		[[nodiscard]] Kind KindOf(RE::SpellItem* a_spell)
		{
			if (!a_spell) {
				return Kind::kMine;
			}
			const auto* id = SpellForms::ProfileEditorID(a_spell);
			if ((id && SummonMotion::IsDeployment(id)) || a_spell->HasKeywordString(Targeting::kTurretKeyword)) {
				return Kind::kTurret;
			}
			if (a_spell->HasKeywordString(Targeting::kDroneKeyword)) {
				return Kind::kDrone;
			}
			return Kind::kMine;
		}

		[[nodiscard]] std::size_t CountKind(Kind a_kind)
		{
			return static_cast<std::size_t>(std::count_if(
				g_live.begin(),
				g_live.end(),
				[a_kind](const Unit& a_unit) { return a_unit.live && a_unit.kind == a_kind; }));
		}

		[[nodiscard]] RE::TESFormID HazardFor(RE::SpellItem* a_spell)
		{
			return SpellForms::ProfileHazard(a_spell);
		}

		void PlaceBody(Unit& a_unit, RE::Actor* a_caster);
		void PaintBody(Unit& a_unit, float a_seconds, float a_interval);
		void DiscardMesh(Unit& a_unit);
		void SyncMesh(Unit& a_unit);
		bool FireVolley(
			Unit&          a_unit,
			RE::Actor*     a_caster,
			RE::Actor*     a_victim,
			float          a_damage,
			std::uint32_t a_count,
			float          a_splash,
			float          a_splashR);
		void TickDarts(float a_seconds);

		[[nodiscard]] RE::NiPoint3 AimFrom(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto aim = target->GetPosition();
				aim.z += Config::Get().DeviceLaunchHeight();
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

		[[nodiscard]] RE::NiPoint3 Placement(RE::Actor* a_caster, Kind a_kind)
		{
			const auto& cfg = Config::Get();
			if (a_kind == Kind::kDrone) {
				auto pos = a_caster->GetPosition();
				pos.z += cfg.DeviceLaunchHeight();
				pos = Muzzle::From(a_caster, pos);
				return pos;
			}

			// Two-pull aim marker (PlaceAim): the confirmed floor point wins.
			if (RE::NiPoint3 marked; (a_caster->IsPlayerRef() || PlaceAim::mouthPoint) && PlaceAim::TakePoint(marked)) {
				return marked;
			}

			if (auto* target = Targeting::CombatTarget(a_caster)) {
				const float reach = (a_kind == Kind::kTurret) ?
					cfg.DeviceTurretRange() :
					cfg.DevicePlaceRange();
				if (a_caster->GetPosition().GetDistance(target->GetPosition()) <= reach) {
					return target->GetPosition();
				}
			}

			auto pos = a_caster->GetPosition();
			const auto dir = AimFrom(a_caster, pos);
			return pos + (dir * cfg.DeviceSpawnOffset());
		}

		void ApplyPayloads(
			RE::Actor*                       a_caster,
			RE::TESFormID                    a_spell,
			const std::vector<RE::TESFormID>& a_payloads,
			RE::Actor*                       a_victim)
		{
			if (!a_caster || !a_victim) {
				return;
			}
			if (auto* spell = a_spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_spell) : nullptr) {
				(void)VmBridge::CastSpell(a_caster, spell, a_victim);
			}
			for (const auto id : a_payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
		}

		void ApplyPayloads(RE::Actor* a_caster, const Unit& a_unit, RE::Actor* a_victim)
		{
			ApplyPayloads(a_caster, a_unit.spell, a_unit.payloads, a_victim);
		}

		[[nodiscard]] float LeftoverWarhead(const Unit& a_unit)
		{
			if (a_unit.recall) {
				return a_unit.energy;
			}
			if (a_unit.life0 <= 0.0f) {
				return a_unit.energy;
			}
			return a_unit.energy * std::clamp(a_unit.remaining / a_unit.life0, 0.0f, 1.0f);
		}

		[[nodiscard]] float Kinetic(const Unit& a_unit)
		{
			if (!a_unit.flying) {
				return 0.0f;
			}
			return 0.5f * a_unit.mass * a_unit.speed * a_unit.speed;
		}

		// Stored warhead + unused essence + leftover drone inertia. The
		// working payload (element) is applied separately so a fused cryo
		// mine still freezes whoever the blast caught.
		// An impact device owns its warhead. Avoid Construct::Dump, which
		// samples the current cast and could generate another spell's children.
		void FinishImpact(Unit& unit, RE::Actor* caster)
		{
			unit.live = false;
			const auto& cfg = Config::Get();
			const auto mat = unit.charge.material;
			if (!FrameBudget::SkipCosmetic()) MaterialFx::EmitDebris(unit.pos, mat, .85f);
			if (!caster || unit.kind == Kind::kTurret) return;
			const float radius = unit.kind == Kind::kDrone ?
				std::max(unit.radius, FromLegacyUnits(cfg.DeviceBlastFloor())) : unit.radius;
			for (auto* victim : Targeting::ActorsNearPoint(caster, unit.pos, radius,
				cfg.DeviceHurtsCaster() ? nullptr : caster)) {
				if (!victim || victim->IsDead()) continue;
				auto dir = victim->GetPosition() - unit.pos;
				const float distance = dir.Unitize();
				const float fall = Delivery::Falloff(distance, radius);
				if (fall <= 0.f) continue;
				MaterialFx::Wound(victim, unit.damage * fall, mat);
				Kinetics::Track(victim, caster);
				if (distance > 0.f) {
					(void)Motion::Limp(victim);
					(void)Motion::Push(victim, dir * (FromLegacyUnits(cfg.DeviceMineImpulse()) * fall));
				}
				Wetness::Splash(victim, mat, .35f * fall);
			}
			MaterialFx::HitWorld(unit.pos, mat, radius, unit.damage);
		}

		void Detonate(Unit& a_unit, RE::Actor* a_caster)
		{
			DiscardMesh(a_unit);
			Audio::Play(
				(a_unit.kind == Kind::kMine || a_unit.kind == Kind::kSphere) ? "mine_blast" : "drone_blast",
				a_unit.pos,
				false);
			Audio::Release(a_unit.loopSound);
			if (a_unit.impact) {
				FinishImpact(a_unit, a_caster);
				return;
			}
			const auto& cfg = Config::Get();
			const float warhead = LeftoverWarhead(a_unit);
			if (a_unit.charge.energyLeach && !EnergyLeach::Active()) {
				(void)EnergyLeach::HarvestAt(
					a_caster,
					a_unit.pos,
					a_unit.speed,
					a_unit.charge.arcane + warhead,
					&a_unit.charge);
			}
			const float leftover = a_unit.charge.arcane + warhead +
				a_unit.charge.potential + Kinetic(a_unit);
			const auto  mat = (a_unit.impact || a_unit.charge.material) ? a_unit.charge.material : 7u;
			if (!Groundburst::TryBurst(a_caster, a_unit.pos, &a_unit.charge, leftover, true)) {
				Construct::Dump(
					a_caster,
					a_unit.pos,
					a_unit.charge.arcane + warhead,
					a_unit.charge.potential + Kinetic(a_unit));
			}
			a_unit.charge = {};
			a_unit.energy = 0.0f;

			if (!a_caster) {
				a_unit.live = false;
				return;
			}

			const float radius = std::max(a_unit.radius, cfg.DeviceBlastFloor());
			const auto  caught = Targeting::ActorsNearPoint(
				a_caster,
				a_unit.pos,
				radius,
				cfg.DeviceHurtsCaster() ? nullptr : a_caster);

			if (!caught.empty()) {
				Triggers::ReportImpact();
			}
			for (auto* victim : caught) {
				if (!victim) {
					continue;
				}
				if (!cfg.DeviceHurtsCaster() && victim == a_caster) {
					continue;
				}
				const auto offset = victim->GetPosition() - a_unit.pos;
				const float dist = std::sqrt(offset.x * offset.x + offset.y * offset.y + offset.z * offset.z);
				const float fall = std::clamp(1.0f - (dist / (std::max)(radius, 1.0f)), 0.0f, 1.0f);
				if ((a_unit.kind == Kind::kMine || a_unit.kind == Kind::kSphere) && a_unit.damage > 0.0f) {
					float dmg = a_unit.damage * fall;
					if (Wetness::Of(victim) > 0.35f) {
						dmg *= 1.0f + Wetness::ShockMul(victim) * 0.35f;
					}
					if (HasFlag(a_unit.flags, MineFlag::Parasitic)) {
						dmg *= 1.12f;
					}
					MaterialFx::Wound(victim, dmg, mat);
					auto kick = offset;
					if (kick.Unitize() > 0.0f) {
						kick *= cfg.DeviceMineImpulse() * fall;
						Motion::Limp(victim);
						Motion::Push(victim, kick);
					}
					Kinetics::Track(victim, a_caster);
					Wetness::Splash(victim, mat, 0.35f * fall);
				}
				if (a_caster && victim->IsHostileToActor(a_caster)) {
					ApplyPayloads(a_caster, a_unit, victim);
				}
			}
				if (a_unit.kind == Kind::kMine || a_unit.kind == Kind::kSphere) {
				MaterialFx::HitWorld(a_unit.pos, mat, radius, a_unit.damage + leftover);
				Liquid::Stir(a_unit.pos, radius, RE::NiPoint3{ 0.0f, 0.0f, 55.0f }, 70.0f);
				Host::Stir(a_unit.pos, radius, RE::NiPoint3{ 0.0f, 0.0f, 55.0f }, 70.0f);
				if (WaveField::Active()) {
					WaveField::Ingest(a_unit.pos.x, a_unit.pos.y, mat, 1.10f);
				}
				if (!FrameBudget::SkipCosmetic()) {
					VisualFx::OverlayBurst(a_unit.pos, mat, 0.85f);
				}
				if (HasFlag(a_unit.flags, MineFlag::VoidTouched) && a_unit.generation == 0) {
					Vortex::Params pulse = Vortex::Defaults();
					pulse.outerRadius = radius * 0.85f;
					pulse.innerRadius = pulse.outerRadius * 0.30f;
					pulse.lifetime = 1.10f;
					pulse.rampUp = 0.12f;
					pulse.decay = 0.35f;
					pulse.damage = a_unit.damage * 0.35f;
					pulse.material = mat;
					pulse.flags = static_cast<std::uint32_t>(Vortex::Flag::VoidTouched);
					(void)Vortex::Spawn(a_caster, nullptr, a_unit.pos, pulse);
				}
				const bool shards = a_unit.generation == 0 &&
					(HasFlag(a_unit.flags, MineFlag::Fractured) ||
						(cfg.DeviceMineShrapnel() > 0 && !HasFlag(a_unit.flags, MineFlag::ImpactOnly)));
				if (shards) {
					const auto n = FrameBudget::ScaleCount(
						HasFlag(a_unit.flags, MineFlag::Fractured) ?
							3u :
							cfg.DeviceMineShrapnel(),
						1);
					for (std::uint32_t i = 0; i < n && g_pending.size() < 8; ++i) {
						MineParams child;
						child.radius = a_unit.radius * 0.45f;
						child.armDelay = 0.18f;
						child.lifetime = 1.40f;
						child.energy = leftover * 0.12f;
						child.damage = a_unit.damage * 0.28f;
						child.flags = a_unit.flags &
							~(static_cast<std::uint32_t>(MineFlag::Fractured) |
								static_cast<std::uint32_t>(MineFlag::ImpactOnly));
						child.generation = a_unit.generation + 1;
						child.material = mat;
						const float ang = (6.2831853f * static_cast<float>(i)) / (std::max)(1u, n);
						child.velocity = {
							std::cos(ang) * 280.0f,
							std::sin(ang) * 280.0f,
							80.0f
						};
						g_pending.push_back(child);
						g_pendingCaster.push_back(a_unit.caster);
						g_pendingSpell.push_back(a_unit.spell);
						g_pendingPos.push_back(a_unit.pos);
					}
				}
			}
			if (a_unit.kind == Kind::kAlly && HasFlag(a_unit.flags, AllyFlag::VoidTouched)) {
				Vortex::Params pulse = Vortex::Defaults();
				pulse.outerRadius = (std::max)(a_unit.radius * 0.45f, 80.0f);
				pulse.innerRadius = pulse.outerRadius * 0.30f;
				pulse.lifetime = 0.85f;
				pulse.rampUp = 0.10f;
				pulse.decay = 0.28f;
				pulse.damage = a_unit.damage * 0.28f;
				pulse.material = (a_unit.impact || a_unit.charge.material) ? a_unit.charge.material : 7u;
				pulse.flags = static_cast<std::uint32_t>(Vortex::Flag::VoidTouched);
				(void)Vortex::Spawn(a_caster, nullptr, a_unit.pos, pulse);
			}
			a_unit.live = false;
		}

		void Steer(Unit& a_unit, RE::Actor* a_caster, float a_seconds)
		{
			const auto& cfg = Config::Get();
			RE::Actor*  target = a_unit.impact ? nullptr : Targeting::CombatTarget(a_caster);
			if (!target) {
				const auto nearby = Targeting::ActorsNearPoint(
					a_caster,
					a_unit.pos,
					a_unit.impact ? FromLegacyUnits(cfg.DeviceDroneSeekRange()) : cfg.DeviceDroneSeekRange(),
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

			auto wanted = target->GetPosition() - a_unit.pos;
			wanted.z += (a_unit.impact ? FromLegacyUnits(cfg.DeviceLaunchHeight()) : cfg.DeviceLaunchHeight()) * 0.35f;
			if (a_unit.impact && a_unit.sinceTick == 0.f) {
				a_unit.dir = Wave::Delivery::Direction(wanted, a_unit.dir);
				a_unit.sinceTick = 1.f;
			}
			if (wanted.Unitize() <= 0.0f) {
				return;
			}

			const float step = std::clamp(cfg.DeviceDroneTurnRate() * a_seconds, 0.0f, 1.0f);
			auto        blended = a_unit.dir + ((wanted - a_unit.dir) * step);
			if (blended.Unitize() > 0.0f) {
				a_unit.dir = blended;
			}
		}

		void SteerRecall(Unit& a_unit, RE::Actor* a_caster, float a_seconds)
		{
			if (!a_caster) {
				return;
			}
			const auto& cfg = Config::Get();
			auto        hold = a_caster->GetPosition();
			hold.z += cfg.DeviceLaunchHeight();
			auto offset = AimFrom(a_caster, hold);
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto to = target->GetPosition() - hold;
				if (to.Unitize() > 0.0f) {
					offset = to;
				}
			}
			hold = hold + (offset * cfg.DeviceRecallHold());
			auto wanted = hold - a_unit.pos;
			if (wanted.Unitize() <= 0.0f) {
				return;
			}
			const float step = std::clamp(cfg.DeviceDroneTurnRate() * a_seconds, 0.0f, 1.0f);
			auto        blended = a_unit.dir + ((wanted - a_unit.dir) * step);
			if (blended.Unitize() > 0.0f) {
				a_unit.dir = blended;
			}
		}

		// Swallow one hostile engine PROJ this tick. Player / companion shots
		// (LiveProjectile::Ours) pass through. TurnOff is silent — no unique HAZD.
		[[nodiscard]] bool SwallowShot(Unit& a_unit, RE::Actor* a_caster)
		{
			if (!a_caster || a_unit.shellHits == 0) {
				return a_unit.shellHits == 0;
			}
			auto* cell = a_caster->parentCell;
			if (!cell) {
				return false;
			}
			bool ate = false;
			cell->ForEachReferenceInRange(
				RE::NiPoint3A(a_unit.pos.x, a_unit.pos.y, a_unit.pos.z),
				a_unit.radius,
				[&](const RE::NiPointer<RE::TESObjectREFR>& a_ref) {
					if (ate || !a_ref) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					auto* proj = a_ref->As<RE::Projectile>();
					if (!proj || proj->IsDisabled() || proj->IsDeleted()) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					if (LiveProjectile::Ours(proj)) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					const auto pos = proj->GetPosition();
					if (pos.GetDistance(a_unit.pos) > a_unit.radius) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					(void)proj->TurnOff(a_caster, true);
					--a_unit.shellHits;
					ate = true;
					VisualFx::OverlayBurst(pos, a_unit.charge.material, 0.28f);
					return RE::BSContainer::ForEachResult::kStop;
				});
			return a_unit.shellHits == 0;
		}

		[[nodiscard]] bool Proximity(const Unit& a_unit, RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();
			const float r = a_unit.triggerR > (a_unit.impact ? 0.f : 1.f) ? a_unit.triggerR : a_unit.radius;
			const auto  caught = Targeting::ActorsNearPoint(
				a_caster,
				a_unit.pos,
				r,
				cfg.DeviceHurtsCaster() ? nullptr : a_caster);
			for (auto* actor : caught) {
				if (!actor || actor->IsDead()) {
					continue;
				}
				if (actor->IsHostileToActor(a_caster)) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] RE::Actor* PickBroodPrey(const Unit& a_unit, RE::Actor* a_caster);

		void TurretTick(Unit& a_unit, RE::Actor* a_caster)
		{
			RE::Actor* victim = nullptr;
			if (a_unit.impact) {
				for (auto* candidate : Targeting::HostilesNearPoint(a_caster, a_unit.pos, a_unit.radius)) {
					auto aim = candidate->GetPosition();
					aim.z += .6f;
					if (WorldRay::Ready()) {
						auto block = WorldRay::CastFor(a_caster, a_unit.pos, aim);
						if (block.hit && block.point.GetDistance(aim) > 1.f) continue;
					}
					victim = candidate;
					break;
				}
			} else {
				victim = PickBroodPrey(a_unit, a_caster);
			}
			if (!victim) {
				return;
			}
			if (a_unit.fluxBody) {
				const auto delta = victim->GetPosition() - a_unit.pos;
				if (delta.x != 0.f || delta.y != 0.f)
					a_unit.facing = std::atan2(-delta.x, delta.y);
				a_unit.focusTime = 0.4f;
			}
			if (!a_unit.impact) Triggers::ReportImpact();
			const auto mat = (a_unit.impact || a_unit.charge.material) ? a_unit.charge.material : 7u;
			float dmg = a_unit.damage > 0.0f ? a_unit.damage : a_unit.energy;
			if (HasFlag(a_unit.flags, TurretFlag::WarMachine)) {
				dmg *= 1.12f;
			}
			if (HasFlag(a_unit.flags, TurretFlag::Parasitic)) {
				dmg *= 1.10f;
			}
			const float splash = HasFlag(a_unit.flags, TurretFlag::WarMachine) ? 0.55f : 0.32f;
			const float splashR = a_unit.radius * (HasFlag(a_unit.flags, TurretFlag::WarMachine) ? 0.45f : 0.22f);
			if (!FireVolley(a_unit, a_caster, victim, dmg, 1u, splash, splashR)) {
				ApplyPayloads(a_caster, a_unit, victim);
				MaterialFx::Wound(victim, dmg, mat);
				Kinetics::Track(victim, a_caster);
				if (HasFlag(a_unit.flags, TurretFlag::WarMachine)) {
					const auto& cfg = Config::Get();
					const auto nearby = Targeting::ActorsNearPoint(
						a_caster,
						victim->GetPosition(),
						splashR,
						cfg.DeviceHurtsCaster() ? nullptr : a_caster);
					for (auto* actor : nearby) {
						if (!actor || actor == victim || actor->IsDead()) {
							continue;
						}
						if (actor->IsHostileToActor(a_caster)) {
							MaterialFx::Wound(actor, dmg * 0.40f, mat);
						}
					}
				}
				MaterialFx::HitWorld(victim->GetPosition(), mat, splashR, dmg * splash);
				if (!FrameBudget::SkipCosmetic()) {
					VisualFx::OverlayBurst(a_unit.pos, mat, 0.32f);
				}
			}
			Audio::Play("turret_tick", a_unit.pos, false);
		}

		[[nodiscard]] RE::Actor* PickBroodPrey(const Unit& a_unit, RE::Actor* a_caster)
		{
			if (!a_caster) {
				return nullptr;
			}
			if (auto* focus = Targeting::CombatTarget(a_caster)) {
				if (!focus->IsDead() && focus->IsHostileToActor(a_caster)) {
					return focus;
				}
			}
			const auto& cfg = Config::Get();
			const auto aroundPlayer = Targeting::ActorsNearPoint(
				a_caster,
				a_caster->GetPosition(),
				a_unit.radius * 1.80f,
				cfg.DeviceHurtsCaster() ? nullptr : a_caster);
			for (auto* actor : aroundPlayer) {
				if (actor && actor->IsHostileToActor(a_caster) && !actor->IsDead()) {
					return actor;
				}
			}
			const auto aroundDrone = Targeting::ActorsNearPoint(
				a_caster,
				a_unit.pos,
				(std::max)(a_unit.radius, cfg.DeviceDroneSeekRange() * 0.45f),
				cfg.DeviceHurtsCaster() ? nullptr : a_caster);
			for (auto* actor : aroundDrone) {
				if (actor && actor->IsHostileToActor(a_caster) && !actor->IsDead()) {
					return actor;
				}
			}
			return nullptr;
		}

		[[nodiscard]] RE::Actor* PickAllyPrey(const Unit& a_unit, RE::Actor* a_caster)
		{
			if (!a_caster) {
				return nullptr;
			}
			if (auto* focus = Targeting::CombatTarget(a_caster)) {
				if (!focus->IsDead() && focus->IsHostileToActor(a_caster)) {
					const float reach = a_unit.radius * 1.80f;
					if (a_unit.pos.GetDistance(focus->GetPosition()) <= reach) {
						return focus;
					}
				}
			}
			const auto& cfg = Config::Get();
			const auto aroundPlayer = Targeting::ActorsNearPoint(
				a_caster,
				a_caster->GetPosition(),
				a_unit.radius * 1.40f,
				cfg.DeviceHurtsCaster() ? nullptr : a_caster);
			for (auto* actor : aroundPlayer) {
				if (actor && actor->IsHostileToActor(a_caster) && !actor->IsDead()) {
					return actor;
				}
			}
			const auto aroundAlly = Targeting::ActorsNearPoint(
				a_caster,
				a_unit.pos,
				a_unit.radius,
				cfg.DeviceHurtsCaster() ? nullptr : a_caster);
			for (auto* actor : aroundAlly) {
				if (actor && actor->IsHostileToActor(a_caster) && !actor->IsDead()) {
					return actor;
				}
			}
			return nullptr;
		}

		void AllyTick(Unit& a_unit, RE::Actor* a_caster)
		{
			auto* victim = PickAllyPrey(a_unit, a_caster);
			if (!victim) {
				return;
			}
			Triggers::ReportImpact();
			const auto n = FrameBudget::ScaleCount((std::max)(1u, a_unit.stack), 1);
			const auto mat = (a_unit.impact || a_unit.charge.material) ? a_unit.charge.material : 7u;
			float dmg = a_unit.damage > 0.0f ? a_unit.damage : a_unit.energy;
			if (HasFlag(a_unit.flags, AllyFlag::Guardian)) {
				dmg *= 0.78f;
			}
			if (HasFlag(a_unit.flags, AllyFlag::Interceptor)) {
				dmg *= 1.18f;
			}
			if (HasFlag(a_unit.flags, AllyFlag::Parasitic)) {
				dmg *= 1.10f;
			}
			if (!FireVolley(a_unit, a_caster, victim, dmg, n, 0.0f, 0.0f)) {
				for (std::uint32_t i = 0; i < n; ++i) {
					ApplyPayloads(a_caster, a_unit, victim);
					MaterialFx::Wound(victim, dmg / static_cast<float>(n), mat);
				}
				Kinetics::Track(victim, a_caster);
				if (!FrameBudget::SkipCosmetic()) {
					auto toPrey = victim->GetPosition() - a_unit.pos;
					VisualFx::Overlay(a_unit.pos, toPrey, mat, 12u, 1.45f, 0.12f);
				}
			}
			Audio::Play("turret_tick", a_unit.pos, false);
		}

		void SteerAlly(Unit& a_unit, RE::Actor* a_caster, float a_seconds)
		{
			if (!a_caster) {
				return;
			}
			const auto& cfg = Config::Get();
			auto        hold = a_caster->GetPosition();
			hold.z += cfg.DeviceLaunchHeight();
			auto forward = AimFrom(a_caster, hold);
			RE::NiPoint3 right{ -forward.y, forward.x, 0.0f };
			if (right.Unitize() <= 0.0f) {
				right = { 1.0f, 0.0f, 0.0f };
			}
			hold = hold + (forward * a_unit.hold.x) + (right * a_unit.hold.y);
			if (HasFlag(a_unit.flags, AllyFlag::Guardian)) {
				hold = hold + (forward * -40.0f);
			}
			if (auto* prey = PickAllyPrey(a_unit, a_caster);
				prey && HasFlag(a_unit.flags, AllyFlag::Interceptor)) {
				auto to = prey->GetPosition() - hold;
				if (to.Unitize() > 0.0f) {
					hold = hold + (to * 180.0f);
				}
			}
			if (Vortex::Encloses(a_unit.pos)) {
				hold.z += 60.0f;
			}
			auto wanted = hold - a_unit.pos;
			if (wanted.Unitize() <= 0.0f) {
				return;
			}
			const float turn = cfg.DeviceDroneTurnRate() *
				(HasFlag(a_unit.flags, AllyFlag::Interceptor) ? 1.35f : 1.00f);
			const float step = std::clamp(turn * a_seconds, 0.0f, 1.0f);
			auto        blended = a_unit.dir + ((wanted - a_unit.dir) * step);
			if (blended.Unitize() > 0.0f) {
				a_unit.dir = blended;
			}
		}

		void SteerTurret(Unit& a_unit, RE::Actor* a_caster, float a_seconds)
		{
			if (!a_caster || !HasFlag(a_unit.flags, TurretFlag::Mobile)) {
				return;
			}
			const auto& cfg = Config::Get();
			auto origin = a_caster->GetPosition();
			origin.z += cfg.DeviceLaunchHeight() * 0.35f;
			auto hold = origin;
			auto offset = AimFrom(a_caster, origin);
			if (auto* prey = PickBroodPrey(a_unit, a_caster)) {
				auto to = prey->GetPosition() - origin;
				if (to.Unitize() > 0.0f) {
					offset = to;
				}
			}
			const float follow = (std::max)(80.0f, a_unit.hold.x);
			hold = origin + (offset * follow);
			if (Vortex::Encloses(a_unit.pos)) {
				hold.z += 40.0f;
			}
			auto wanted = hold - a_unit.pos;
			if (wanted.Unitize() <= 0.0f) {
				return;
			}
			const float crawl = (std::max)(20.0f, a_unit.speed);
			a_unit.pos = a_unit.pos + (wanted * (crawl * a_seconds));
			a_unit.dir = wanted;
		}

		void BroodTick(Unit& a_unit, RE::Actor* a_caster)
		{
			auto* victim = PickBroodPrey(a_unit, a_caster);
			if (!victim) {
				return;
			}
			Triggers::ReportImpact();
			const auto n = FrameBudget::ScaleCount((std::max)(1u, a_unit.stack), 1);
			const auto mat = (a_unit.impact || a_unit.charge.material) ? a_unit.charge.material : 7u;
			float dmg = a_unit.damage > 0.0f ? a_unit.damage : a_unit.energy;
			if (HasFlag(a_unit.flags, BroodFlag::Guard)) {
				dmg *= 0.82f;
			}
			if (HasFlag(a_unit.flags, BroodFlag::Assault)) {
				dmg *= 1.16f;
			}
			if (HasFlag(a_unit.flags, BroodFlag::Parasitic)) {
				dmg *= 1.10f;
			}
			if (!FireVolley(a_unit, a_caster, victim, dmg, n, 0.0f, 0.0f)) {
				for (std::uint32_t i = 0; i < n; ++i) {
					ApplyPayloads(a_caster, a_unit, victim);
					MaterialFx::Wound(victim, dmg / static_cast<float>(n), mat);
				}
				Kinetics::Track(victim, a_caster);
				if (!FrameBudget::SkipCosmetic()) {
					auto toPrey = victim->GetPosition() - a_unit.pos;
					VisualFx::Overlay(a_unit.pos, toPrey, mat, 8u, 1.25f, 0.10f);
				}
			}
			Audio::Play("turret_tick", a_unit.pos, false);
		}

		void SteerBrood(Unit& a_unit, RE::Actor* a_caster, float a_seconds)
		{
			if (!a_caster) {
				return;
			}
			const auto& cfg = Config::Get();
			a_unit.hold.y += 1.65f * a_seconds;
			const float orbit = (std::max)(120.0f, a_unit.hold.x);
			auto origin = a_caster->GetPosition();
			origin.z += cfg.DeviceLaunchHeight();
			auto forward = AimFrom(a_caster, origin);
			RE::NiPoint3 right{ -forward.y, forward.x, 0.0f };
			if (right.Unitize() <= 0.0f) {
				right = { 1.0f, 0.0f, 0.0f };
			}
			const float c = std::cos(a_unit.hold.y);
			const float s = std::sin(a_unit.hold.y);
			auto hold = origin + (right * (c * orbit)) + (forward * (s * orbit * 0.55f));
			hold.z += 36.0f;
			if (auto* prey = PickBroodPrey(a_unit, a_caster)) {
				auto to = prey->GetPosition() - origin;
				if (to.Unitize() > 0.0f) {
					if (HasFlag(a_unit.flags, BroodFlag::Assault)) {
						hold = hold + (to * (orbit * 0.55f));
					}
					if (HasFlag(a_unit.flags, BroodFlag::Guard)) {
						hold = origin + (to * (orbit * 0.55f));
					}
					if (HasFlag(a_unit.flags, BroodFlag::Predator) && a_unit.shellHits <= 1) {
						hold = prey->GetPosition();
						a_unit.speed = (std::max)(a_unit.speed, cfg.DeviceDroneSpeed() * 0.55f);
					}
				}
			}
			if (Vortex::Encloses(a_unit.pos)) {
				hold.z += 50.0f;
			}
			auto wanted = hold - a_unit.pos;
			if (wanted.Unitize() <= 0.0f) {
				return;
			}
			const float turn = cfg.DeviceDroneTurnRate() *
				(HasFlag(a_unit.flags, BroodFlag::Assault) ? 1.40f : 1.00f);
			const float step = std::clamp(turn * a_seconds, 0.0f, 1.0f);
			auto        blended = a_unit.dir + ((wanted - a_unit.dir) * step);
			if (blended.Unitize() > 0.0f) {
				a_unit.dir = blended;
			}
		}

		void DropOldest(Kind a_kind)
		{
			for (auto it = g_live.begin(); it != g_live.end(); ++it) {
				if (!it->live || it->kind != a_kind) {
					continue;
				}
				if (a_kind == Kind::kDrone && IsOrbit(*it)) {
					continue;
				}
				auto* caster = it->caster ? RE::TESForm::LookupByID<RE::Actor>(it->caster) : nullptr;
				Detonate(*it, caster);
				return;
			}
		}

		[[nodiscard]] bool HitByProjectile(const Unit& a_unit, RE::Actor* a_caster)
		{
			if (!a_caster) {
				return false;
			}
			auto* cell = a_caster->parentCell;
			if (!cell) {
				return false;
			}
			bool hit = false;
			cell->ForEachReferenceInRange(
				RE::NiPoint3A(a_unit.pos.x, a_unit.pos.y, a_unit.pos.z),
				a_unit.triggerR > 1.0f ? a_unit.triggerR : a_unit.radius,
				[&](const RE::NiPointer<RE::TESObjectREFR>& a_ref) {
					if (hit || !a_ref) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					auto* proj = a_ref->As<RE::Projectile>();
					if (!proj || proj->IsDisabled() || proj->IsDeleted()) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					if (LiveProjectile::Ours(proj)) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					hit = true;
					return RE::BSContainer::ForEachResult::kStop;
				});
			return hit;
		}

		[[nodiscard]] bool HitByOurs(Unit& a_unit, RE::Actor* a_caster)
		{
			if (!a_caster) {
				return false;
			}
			auto* cell = a_caster->parentCell;
			if (!cell) {
				return false;
			}
			bool hit = false;
			const float r = a_unit.triggerR > 1.0f ? a_unit.triggerR : a_unit.radius;
			cell->ForEachReferenceInRange(
				RE::NiPoint3A(a_unit.pos.x, a_unit.pos.y, a_unit.pos.z),
				r,
				[&](const RE::NiPointer<RE::TESObjectREFR>& a_ref) {
					if (hit || !a_ref) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					auto* proj = a_ref->As<RE::Projectile>();
					if (!proj || proj->IsDisabled() || proj->IsDeleted()) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					if (!LiveProjectile::Ours(proj)) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					const auto pos = proj->GetPosition();
					if (pos.GetDistance(a_unit.pos) > r) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					(void)proj->TurnOff(a_caster, true);
					hit = true;
					return RE::BSContainer::ForEachResult::kStop;
				});
			return hit;
		}

		void Discharge(Unit& a_unit, RE::Actor* a_caster, float a_damage)
		{
			const auto& cfg = Config::Get();
			const float dmg0 = (std::max)(a_damage, 1.0f);
			const float radius = (std::max)(a_unit.radius, cfg.DeviceBlastFloor());
			const auto  mat = (a_unit.impact || a_unit.charge.material) ? a_unit.charge.material : 7u;
			Audio::Play("mine_blast", a_unit.pos, false);
			const auto caught = Targeting::ActorsNearPoint(
				a_caster,
				a_unit.pos,
				radius,
				cfg.DeviceHurtsCaster() ? nullptr : a_caster);
			if (!caught.empty()) {
				Triggers::ReportImpact();
			}
			float healed = 0.0f;
			for (auto* victim : caught) {
				if (!victim) {
					continue;
				}
				if (!cfg.DeviceHurtsCaster() && victim == a_caster) {
					continue;
				}
				const auto offset = victim->GetPosition() - a_unit.pos;
				const float dist = offset.Length();
				const float fall = std::clamp(1.0f - (dist / (std::max)(radius, 1.0f)), 0.0f, 1.0f);
				float dmg = dmg0 * fall;
				if (Wetness::Of(victim) > 0.35f) {
					dmg *= 1.0f + Wetness::ShockMul(victim) * 0.35f;
				}
				if (HasFlag(a_unit.flags, MineFlag::Parasitic)) {
					dmg *= 1.12f;
					healed += dmg * 0.18f;
				}
				MaterialFx::Wound(victim, dmg, mat);
				auto kick = offset;
				if (kick.Unitize() > 0.0f) {
					kick *= cfg.DeviceMineImpulse() * fall;
					Motion::Limp(victim);
					Motion::Push(victim, kick);
				}
				Kinetics::Track(victim, a_caster);
				Wetness::Splash(victim, mat, 0.35f * fall);
				if (a_caster && victim->IsHostileToActor(a_caster)) {
					ApplyPayloads(a_caster, a_unit, victim);
				}
			}
			if (HasFlag(a_unit.flags, MineFlag::Parasitic) && healed > 0.0f && a_caster) {
				const auto* av = RE::ActorValue::GetSingleton();
				if (av && av->health) {
					a_caster->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, *av->health, healed);
				}
			}
			MaterialFx::HitWorld(a_unit.pos, mat, radius, dmg0);
			Liquid::Stir(a_unit.pos, radius, RE::NiPoint3{ 0.0f, 0.0f, 55.0f }, 70.0f);
			Host::Stir(a_unit.pos, radius, RE::NiPoint3{ 0.0f, 0.0f, 55.0f }, 70.0f);
			if (WaveField::Active()) {
				WaveField::Ingest(a_unit.pos.x, a_unit.pos.y, mat, 1.10f);
			}
			if (!FrameBudget::SkipCosmetic()) {
				VisualFx::OverlayBurst(a_unit.pos, mat, 0.85f);
			}
			if (HasFlag(a_unit.flags, MineFlag::VoidTouched)) {
				Vortex::Params pulse = Vortex::Defaults();
				pulse.outerRadius = radius * 0.85f;
				pulse.innerRadius = pulse.outerRadius * 0.30f;
				pulse.lifetime = 0.90f;
				pulse.rampUp = 0.10f;
				pulse.decay = 0.28f;
				pulse.damage = dmg0 * 0.28f;
				pulse.material = mat;
				pulse.flags = static_cast<std::uint32_t>(Vortex::Flag::VoidTouched);
				(void)Vortex::Spawn(a_caster, nullptr, a_unit.pos, pulse);
			}
			if (HasFlag(a_unit.flags, MineFlag::Fractured) && a_unit.generation == 0) {
				const auto n = FrameBudget::ScaleCount(3u, 1);
				for (std::uint32_t i = 0; i < n && g_pending.size() < 8; ++i) {
					MineParams child;
					child.radius = a_unit.radius * 0.40f;
					child.armDelay = 0.12f;
					child.lifetime = 1.20f;
					child.energy = dmg0 * 0.18f;
					child.damage = dmg0 * 0.28f;
					child.flags = a_unit.flags &
						~(static_cast<std::uint32_t>(MineFlag::Fractured) |
							static_cast<std::uint32_t>(MineFlag::ImpactOnly));
					child.generation = 1;
					child.material = mat;
					const float ang = (6.2831853f * static_cast<float>(i)) / (std::max)(1u, n);
					child.velocity = { std::cos(ang) * 260.0f, std::sin(ang) * 280.0f, 70.0f };
					g_pending.push_back(child);
					g_pendingCaster.push_back(a_unit.caster);
					g_pendingSpell.push_back(a_unit.spell);
					g_pendingPos.push_back(a_unit.pos);
				}
			}
		}

		bool TryDischarge(Unit& a_unit, RE::Actor* a_caster, float a_damage, float a_interval)
		{
			if (a_unit.armLeft > 0.0f || a_unit.bounces == 0) {
				return false;
			}
			if (a_unit.sinceTick < a_interval) {
				return false;
			}
			--a_unit.bounces;
			a_unit.sinceTick = 0.0f;
			Discharge(a_unit, a_caster, a_damage);
			return true;
		}

		void HarvestInto(Unit& a_sphere, RE::TESFormID a_caster)
		{
			const auto cap = (std::max)(1u, a_sphere.stack);
			for (auto& unit : g_live) {
				if (a_sphere.bounces >= cap) {
					break;
				}
				if (!unit.live || &unit == &a_sphere || unit.caster != a_caster) {
					continue;
				}
				if (unit.kind == Kind::kSphere) {
					continue;
				}
				a_sphere.energy += LeftoverWarhead(unit);
				a_sphere.damage = (std::max)(a_sphere.damage, unit.damage);
				++a_sphere.bounces;
				Audio::Release(unit.loopSound);
				unit.loopSound = 0;
				unit.live = false;
			}
			a_sphere.bounces = (std::min)(a_sphere.bounces, cap);
		}

		void FollowStick(Unit& a_unit)
		{
			if (!a_unit.stickHost) {
				return;
			}
			if (auto* host = RE::TESForm::LookupByID<RE::Actor>(a_unit.stickHost)) {
				if (!host->IsDead()) {
					a_unit.pos = host->GetPosition();
					a_unit.flying = false;
					a_unit.velocity = {};
					return;
				}
			}
			a_unit.stickHost = 0;
		}

		void StepMinePhysics(Unit& a_unit, RE::Actor* a_caster, float a_dt)
		{
			const auto& cfg = Config::Get();
			if (a_unit.stickHost) {
				FollowStick(a_unit);
				return;
			}
			if (Vortex::Encloses(a_unit.pos)) {
				a_unit.flying = true;
				a_unit.velocity.z += 40.0f * a_dt;
			}
			if (!a_unit.flying) {
				return;
			}
			const float g = PlanetContext::GravityAccel(980.0f);
			if (g > 80.0f) {
				a_unit.velocity.z -= g * a_dt;
			} else {
				a_unit.velocity *= (std::max)(0.0f, 1.0f - 1.80f * a_dt);
			}
			a_unit.pos = a_unit.pos + (a_unit.velocity * a_dt);
			if (g > 80.0f && a_unit.pos.z < a_unit.floorZ) {
				a_unit.pos.z = a_unit.floorZ;
				a_unit.velocity.z = -a_unit.velocity.z * cfg.DeviceMineRestitution();
				a_unit.velocity.x *= 0.70f;
				a_unit.velocity.y *= 0.70f;
				++a_unit.bounces;
			}
			const float speed = a_unit.velocity.Length();
			a_unit.speed = speed;
			const float settle = HasFlag(a_unit.flags, MineFlag::Magnetic) ?
				cfg.DeviceMineSettleSpeed() * 1.60f :
				cfg.DeviceMineSettleSpeed();
			if (speed < settle && (a_unit.bounces > 0 || g <= 80.0f)) {
				a_unit.flying = false;
				a_unit.velocity = {};
			} else if (speed > 1.0f) {
				auto facing = a_unit.velocity;
				if (facing.Unitize() > 0.0f) {
					a_unit.dir = facing;
				}
			}
			if (HasFlag(a_unit.flags, MineFlag::Magnetic) && a_caster) {
				const auto nearby = Targeting::ActorsNearPoint(a_caster, a_unit.pos, a_unit.triggerR, a_caster);
				for (auto* actor : nearby) {
					if (actor && actor->IsHostileToActor(a_caster)) {
						a_unit.stickHost = actor->GetFormID();
						a_unit.flying = false;
						break;
					}
				}
			}
		}

		[[nodiscard]] Unit* Acquire(Kind a_kind)
		{
			const auto& cfg = Config::Get();
			std::size_t cap = cfg.DeviceMaxMines();
			if (a_kind == Kind::kTurret) {
				cap = cfg.DeviceMaxTurrets();
			} else if (a_kind == Kind::kDrone) {
				cap = cfg.DeviceMaxDrones();
			} else if (a_kind == Kind::kAlly) {
				cap = cfg.DeviceMaxAllies();
			}
			if (a_kind == Kind::kDrone) {
				while (CountSeekers() >= cap) {
					DropOldest(a_kind);
				}
			} else if (a_kind == Kind::kTurret) {
				if (CountTurrets() >= cap) {
					return nullptr;
				}
			} else if (a_kind == Kind::kSphere) {
				if (CountSpheres() >= 1) {
					return nullptr;
				}
			} else {
				while (CountKind(a_kind) >= cap) {
					DropOldest(a_kind);
				}
			}
			for (auto& slot : g_live) {
				if (!slot.live) {
					slot = Unit{};
					slot.live = true;
					slot.kind = a_kind;
					return &slot;
				}
			}
			g_live.emplace_back();
			g_live.back().live = true;
			g_live.back().kind = a_kind;
			return &g_live.back();
		}

		[[nodiscard]] Unit* AcquireOrbit()
		{
			if (CountOrbit() >= Config::Get().DeviceMaxDrones()) {
				return nullptr;
			}
			for (auto& slot : g_live) {
				if (!slot.live) {
					slot = Unit{};
					slot.live = true;
					slot.kind = Kind::kDrone;
					return &slot;
				}
			}
			g_live.emplace_back();
			g_live.back().live = true;
			g_live.back().kind = Kind::kDrone;
			return &g_live.back();
		}

		void PlaceHazardIfAny(RE::Actor* a_caster, RE::SpellItem* a_spell)
		{
			if (const auto hazard = HazardFor(a_spell)) {
				auto* anchor = Targeting::CombatTarget(a_caster);
				(void)VmBridge::PlaceHazard(
					hazard,
					anchor ? static_cast<RE::TESObjectREFR*>(anchor) : a_caster);
			}
		}

		constexpr auto kFluxBody = "Arc_Hazd_FluxSentryBody";
		[[nodiscard]] const char* BodyEdid(const Unit& a_unit)
		{
			if (a_unit.fluxBody) return kFluxBody;
			if (a_unit.kind == Kind::kSphere) {
				return "Arc_Hazd_Sphere";
			}
			if (a_unit.kind == Kind::kAlly) {
				return "Arc_Hazd_Ally";
			}
			if (a_unit.kind == Kind::kMine) {
				return "Arc_Hazd_Mine";
			}
			if (a_unit.kind == Kind::kTurret) {
				return "Arc_Hazd_Turret";
			}
			if (IsOrbit(a_unit)) {
				return "Arc_Hazd_Brood";
			}
			return nullptr;
		}

		[[nodiscard]] RE::TESObjectREFR* MeshOf(const Unit& a_unit)
		{
			if (!a_unit.meshRef) {
				return nullptr;
			}
			return RE::TESForm::LookupByID<RE::TESObjectREFR>(a_unit.meshRef);
		}

		[[nodiscard]] RE::NiAVObject* MeshRoot3D(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return nullptr;
			}
			const auto  lock = a_ref->loadedData.LockRead();
			const auto* data = *lock;
			return data ? data->data3D.get() : nullptr;
		}

		void MoveMeshRef(RE::TESObjectREFR* a_ref, const RE::NiPoint3& a_pos, const RE::NiPoint3& a_dir)
		{
			if (!a_ref) {
				return;
			}
			a_ref->data.location = a_pos;
			auto dir = a_dir;
			if (dir.Unitize() > 0.0f) {
				a_ref->data.angle.z = std::atan2(dir.x, dir.y);
			}
			auto* root = MeshRoot3D(a_ref);
			if (!root) {
				return;
			}
			if (auto* parent = root->parent) {
				RE::NiTransform world = root->world;
				world.translate = a_pos;
				root->local = parent->world.Inverse() * world;
			} else {
				root->local.translate = a_pos;
			}
			root->world.translate = a_pos;
			a_ref->Set3DUpdateFlag(1u);
		}

		void DiscardMesh(Unit& a_unit)
		{
			if (auto* ref = MeshOf(a_unit)) {
				(void)VmBridge::DeleteConstruct(ref);
			}
			a_unit.meshRef = 0;
		}

		// Exported with identity rest transforms, Z up and +Y forward.
		// The central pivot is shared by the crown and lens. The base stays planted.
		void PoseFluxBody(RE::NiAVObject* obj, const RE::NiMatrix3& turn,
			float lift, float pulse, unsigned depth = 0)
		{
			if (!obj || depth > 8) return;
			const auto* raw = obj->name.c_str();
			const std::string_view name = raw ? raw : "";
			if (name == "FluxTurret_1" || name == "FluxTurret_2") {
				obj->local.rotate = turn;
				obj->local.translate = turn * RE::NiPoint3{0.f, name == "FluxTurret_2" ? -pulse : 0.f, lift};
				return;
			}
			if (auto* node = obj->GetAsNiNode())
				for (auto& child : node->Children())
					PoseFluxBody(child.get(), turn, lift, pulse, depth + 1);
		}

		void SyncMesh(Unit& a_unit)
		{
			auto* ref = MeshOf(a_unit);
			if (!ref) {
				if (a_unit.meshRef) {
					a_unit.meshRef = 0;
				}
				return;
			}
			MoveMeshRef(ref, a_unit.pos, a_unit.dir);
			if (a_unit.fluxBody) {
				const float scan = std::sin(3.141593f * a_unit.sweepTime);
				const float focus = std::sin(7.853982f * a_unit.focusTime);
				RE::NiQuaternion q;
				q.FromAngleAxis(a_unit.facing + (a_unit.focusTime > 0.f ? 0.f : .4f * scan),
					RE::NiPoint3{0.f, 0.f, 1.f});
				RE::NiMatrix3 turn;
				q.ToMatrix(turn);
				PoseFluxBody(MeshRoot3D(ref), turn,
					-.09f * (std::min)(1.f, a_unit.armLeft * 2.5f) + .006f * scan,
					.087f * focus * focus);
			}
		}

		void PlaceBody(Unit& a_unit, RE::Actor* a_caster)
		{
			if (!a_caster) {
				return;
			}
			const auto* edid = BodyEdid(a_unit);
			if (!edid) {
				return;
			}
			auto* haz = SFCF::Forms::ByEditorID(edid);
			// Only accept a variant of the same device. Payload spells can also
			// name unrelated hazards, and Flux sentries have a dedicated body.
			if (!a_unit.fluxBody && a_unit.spell &&
			    (a_unit.kind == Kind::kMine || a_unit.kind == Kind::kTurret)) {
				const auto* prefix = a_unit.kind == Kind::kMine ?
					"Arc_Hazd_SV_Mine_" : "Arc_Hazd_SV_Turret_";
				for (const auto& form : Config::Get().Forms()) {
					if (!form.hazardEditorID.starts_with(prefix)) {
						continue;
					}
					auto* spell = SFCF::Forms::ByEditorID(form.spellEditorID);
					if (spell && spell->GetFormID() == a_unit.spell) {
						if (auto* variant = SFCF::Forms::ByEditorID(form.hazardEditorID)) {
							haz = variant;
						}
						break;
					}
				}
			}
			if (!haz) {
				return;
			}
			a_unit.requestedBody = haz->GetFormID();
			(void)VmBridge::PlaceTrackedHazardAt(haz->GetFormID(), a_caster, a_unit.pos);
		}

		void PaintBody(Unit& a_unit, float a_seconds, float a_interval)
		{
			if (a_unit.meshRef) {
				return;
			}
			if (FrameBudget::SkipCosmetic() || a_seconds <= 0.0f) {
				return;
			}
			a_unit.paintAcc += a_seconds;
			if (a_unit.paintAcc < a_interval) {
				return;
			}
			a_unit.paintAcc = 0.0f;
			const auto mat = (a_unit.impact || a_unit.charge.material) ? a_unit.charge.material : 7u;
			if (a_unit.kind == Kind::kSphere) {
				VisualFx::OverlayBurst(a_unit.pos, mat, 0.55f);
				return;
			}
			auto dir = a_unit.dir;
			if (dir.Unitize() <= 0.0f) {
				dir = { 0.0f, 0.0f, 1.0f };
			}
			const auto n = a_unit.kind == Kind::kAlly ? 12u : 7u;
			VisualFx::Overlay(a_unit.pos, dir, mat, n, 1.20f, 0.14f);
		}

		constexpr auto kBoltEdid = "Arc_Hazd_LivingBolt";
		constexpr std::size_t kMaxDarts = 16;

		[[nodiscard]] RE::TESObjectREFR* MeshOf(const Dart& a_dart)
		{
			if (!a_dart.meshRef) {
				return nullptr;
			}
			return RE::TESForm::LookupByID<RE::TESObjectREFR>(a_dart.meshRef);
		}

		void DiscardMesh(Dart& a_dart)
		{
			if (auto* ref = MeshOf(a_dart)) {
				(void)VmBridge::DeleteConstruct(ref);
			}
			a_dart.meshRef = 0;
		}

		void SyncMesh(Dart& a_dart)
		{
			auto* ref = MeshOf(a_dart);
			if (!ref) {
				if (a_dart.meshRef) {
					a_dart.meshRef = 0;
				}
				return;
			}
			MoveMeshRef(ref, a_dart.pos, a_dart.dir);
		}

		void StrikeDart(Dart& a_dart, RE::Actor* a_caster, RE::Actor* a_victim)
		{
			if (!a_dart.live) {
				return;
			}
			const auto mat = (a_dart.impact || a_dart.material) ? a_dart.material : 7u;
			if (a_caster && a_victim) {
				ApplyPayloads(a_caster, a_dart.spell, a_dart.payloads, a_victim);
				MaterialFx::Wound(a_victim, a_dart.damage, mat);
				Kinetics::Track(a_victim, a_caster);
				if (a_dart.splash > 0.0f && a_dart.splashR > 1.0f) {
					MaterialFx::HitWorld(a_victim->GetPosition(), mat, a_dart.splashR, a_dart.damage * a_dart.splash);
					const auto& cfg = Config::Get();
					const auto nearby = Targeting::ActorsNearPoint(
						a_caster,
						a_victim->GetPosition(),
						a_dart.splashR,
						cfg.DeviceHurtsCaster() ? nullptr : a_caster);
					for (auto* actor : nearby) {
						if (!actor || actor == a_victim || actor->IsDead()) {
							continue;
						}
						if (actor->IsHostileToActor(a_caster)) {
							MaterialFx::Wound(actor, a_dart.damage * 0.40f, mat);
						}
					}
				}
			}
			if (!FrameBudget::SkipCosmetic()) {
				VisualFx::OverlayBurst(a_dart.pos, mat, 0.22f);
			}
			DiscardMesh(a_dart);
			a_dart.live = false;
		}

		void TickDarts(float a_seconds)
		{
			if (a_seconds <= 0.0f || g_darts.empty()) {
				return;
			}
			const auto& cfg = Config::Get();
			const float legacyHitR = (std::max)(24.0f, cfg.DeviceBoltHitR());
			for (auto& dart : g_darts) {
				if (!dart.live) {
					continue;
				}
				const float hitR = dart.impact ? FromLegacyUnits(legacyHitR) : legacyHitR;
				float travel = dart.speed * a_seconds;
				dart.remaining -= a_seconds;
				auto* caster = dart.caster ? RE::TESForm::LookupByID<RE::Actor>(dart.caster) : nullptr;
				auto* victim = dart.victim ? RE::TESForm::LookupByID<RE::Actor>(dart.victim) : nullptr;
				if (victim && (victim->IsDead() || !caster)) {
					victim = nullptr;
				}
				if (victim) {
					auto wanted = victim->GetPosition() - dart.pos;
					wanted.z += dart.impact ? FromLegacyUnits(24.f) : 24.f;
					if (dart.impact) travel = std::min(travel, wanted.Length());
					if (wanted.Unitize() > 0.0f) {
						const float step = std::clamp(12.0f * a_seconds, 0.0f, 1.0f);
						auto blended = dart.dir + ((wanted - dart.dir) * step);
						if (blended.Unitize() > 0.0f) {
							dart.dir = blended;
						}
					}
				}
				dart.pos = dart.pos + (dart.dir * travel);
				SyncMesh(dart);
				if (!caster) {
					DiscardMesh(dart);
					dart.live = false;
					continue;
				}
				if (dart.remaining <= 0.0f) {
					DiscardMesh(dart);
					dart.live = false;
					continue;
				}
				RE::Actor* hit = nullptr;
				if (victim && dart.pos.GetDistance(victim->GetPosition()) <= hitR) {
					hit = victim;
				} else {
					const auto nearby = Targeting::ActorsNearPoint(
						caster,
						dart.pos,
						hitR,
						cfg.DeviceHurtsCaster() ? nullptr : caster);
					for (auto* actor : nearby) {
						if (actor && actor->IsHostileToActor(caster) && !actor->IsDead()) {
							hit = actor;
							break;
						}
					}
				}
				if (hit) {
					StrikeDart(dart, caster, hit);
				}
			}
			g_darts.erase(
				std::remove_if(
					g_darts.begin(),
					g_darts.end(),
					[](const Dart& a_dart) { return !a_dart.live; }),
				g_darts.end());
		}

		bool FireVolley(
			Unit&          a_unit,
			RE::Actor*     a_caster,
			RE::Actor*     a_victim,
			float          a_damage,
			std::uint32_t a_count,
			float          a_splash,
			float          a_splashR)
		{
			if (!a_caster || !a_victim || a_count == 0) {
				return false;
			}
			auto* haz = SFCF::Forms::ByEditorID(kBoltEdid);
			if (!haz) {
				return false;
			}
			auto toPrey = a_victim->GetPosition() - a_unit.pos;
			toPrey.z += a_unit.impact ? FromLegacyUnits(24.f) : 24.f;
			if (toPrey.Unitize() <= 0.0f) {
				return false;
			}
			while (g_darts.size() >= kMaxDarts) {
				DiscardMesh(g_darts.front());
				g_darts.erase(g_darts.begin());
			}
			const auto& cfg = Config::Get();
			const auto n = (std::max)(1u, a_count);
			const float each = a_damage / static_cast<float>(n);
			for (std::uint32_t i = 0; i < n && g_darts.size() < kMaxDarts; ++i) {
				const float yaw = (static_cast<float>(i) - (static_cast<float>(n) - 1.0f) * 0.5f) * 0.10f;
				const float c = std::cos(yaw);
				const float s = std::sin(yaw);
				Dart dart;
				dart.impact = a_unit.impact;
				dart.caster = a_unit.caster;
				dart.spell = a_unit.spell;
				dart.payloads = a_unit.payloads;
				dart.victim = a_victim->GetFormID();
				dart.pos = a_unit.pos;
				dart.dir = { toPrey.x * c - toPrey.y * s, toPrey.x * s + toPrey.y * c, toPrey.z };
				if (dart.dir.Unitize() <= 0.0f) {
					dart.dir = toPrey;
				}
				dart.speed = a_unit.impact ? FromLegacyUnits(cfg.DeviceBoltSpeed()) : cfg.DeviceBoltSpeed();
				dart.damage = each;
				dart.remaining = cfg.DeviceBoltLife();
				dart.splash = a_splash;
				dart.splashR = a_splashR;
				dart.material = (a_unit.impact || a_unit.charge.material) ? a_unit.charge.material : 7u;
				g_darts.push_back(std::move(dart));
				(void)VmBridge::PlaceTrackedHazardAt(haz->GetFormID(), a_caster, a_unit.pos);
			}
			return true;
		}
	}

	void BindMesh(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return;
		}
		auto*       base = a_ref->GetBaseObject().get();
		auto*       bolt = SFCF::Forms::ByEditorID(kBoltEdid);
		const bool  isBolt = base && bolt && base->GetFormID() == bolt->GetFormID();
		if (isBolt) {
			for (auto it = g_darts.rbegin(); it != g_darts.rend(); ++it) {
				if (!it->live || it->meshRef != 0) {
					continue;
				}
				it->meshRef = a_ref->GetFormID();
				MoveMeshRef(a_ref, it->pos, it->dir);
				if (Config::Get().Verbose()) {
					REX::DEBUG("[Device] bound bolt mesh {:08X}.", it->meshRef);
				}
				return;
			}
			return;
		}
		auto* flux = SFCF::Forms::ByEditorID(kFluxBody);
		const bool fluxRef = base && flux && base->GetFormID() == flux->GetFormID();
		for (auto it = g_live.rbegin(); it != g_live.rend(); ++it) {
			if (!it->live || it->meshRef != 0 || !BodyEdid(*it)) {
				continue;
			}
			if (it->fluxBody != fluxRef) continue;
			if (it->requestedBody && (!base || base->GetFormID() != it->requestedBody)) continue;
			it->meshRef = a_ref->GetFormID();
			MoveMeshRef(a_ref, it->pos, it->dir);
			if (Config::Get().Verbose()) {
				REX::DEBUG("[Device] bound construct mesh {:08X}.", it->meshRef);
			}
			return;
		}
	}

	bool SpawnMine(
		RE::Actor*          a_caster,
		RE::SpellItem*      a_spell,
		const RE::NiPoint3& a_pos,
		const MineParams&   a_params)
	{
		if (!a_caster || !Config::Get().DeviceEnabled()) {
			return false;
		}
		const auto& cfg = Config::Get();
		auto* slot = Acquire(Kind::kMine);
		if (!slot) {
			return false;
		}
		slot->caster = a_caster->GetFormID();
		slot->spell = a_spell ? a_spell->GetFormID() : 0;
		slot->pos = a_pos;
		slot->pos.z += 8.0f;
		slot->floorZ = a_pos.z - 48.0f;
		slot->radius = (std::max)(48.0f, a_params.radius);
		slot->triggerR = slot->radius * (std::max)(0.60f, a_params.triggerMul > 0.0f ? a_params.triggerMul : cfg.DeviceMineTriggerMul());
		slot->energy = (std::max)(1.0f, a_params.energy);
		slot->damage = (std::max)(a_params.damage, slot->energy);
		slot->remaining = (std::max)(0.40f, a_params.lifetime);
		if (HasFlag(a_params.flags, MineFlag::Chaotic)) {
			slot->remaining *= 0.70f + (static_cast<float>(slot->caster % 40) * 0.01f);
		}
		slot->life0 = slot->remaining;
		slot->armLeft = (std::max)(0.05f, a_params.armDelay);
		slot->flags = a_params.flags;
		slot->generation = a_params.generation;
		slot->mass = 22.0f;
		slot->charge = Construct::Make(slot->energy, slot->mass);
		if (a_params.material) {
			slot->charge.material = a_params.material;
		}
		slot->velocity = a_params.velocity;
		if (slot->velocity.Length() <= 1.0f && a_params.throwSpeed > 1.0f) {
			slot->velocity = AimFrom(a_caster, a_caster->GetPosition()) * a_params.throwSpeed;
		}
		slot->flying = slot->velocity.Length() > 8.0f;
		slot->speed = slot->velocity.Length();
		if (slot->speed > 1.0f) {
			auto facing = slot->velocity;
			if (facing.Unitize() > 0.0f) {
				slot->dir = facing;
			}
		}
		if (a_params.generation == 0) {
			PlaceBody(*slot, a_caster);
		}
		Audio::Play("mine_arm", slot->pos, false);
		slot->loopSound = Audio::Play("mine_loop", slot->pos, true);
		Construct::SpawnAt(a_caster, slot->pos, slot->life0);
		if (cfg.Verbose()) {
			REX::DEBUG(
				"[Device] hex mine r={:.0f} life={:.1f}s arm={:.2f} flags={:#x}",
				slot->radius,
				slot->remaining,
				slot->armLeft,
				slot->flags);
		}
		return true;
	}

	bool SpawnSphere(
		RE::Actor*           a_caster,
		RE::SpellItem*      a_spell,
		const RE::NiPoint3& a_pos,
		const SphereParams& a_params)
	{
		if (!a_caster || !Config::Get().DeviceEnabled()) {
			return false;
		}
		const auto& cfg = Config::Get();
		if (CountSpheres(a_caster->GetFormID()) >= 1) {
			for (auto& unit : g_live) {
				if (unit.live && unit.kind == Kind::kSphere && unit.caster == a_caster->GetFormID()) {
					HarvestInto(unit, a_caster->GetFormID());
					return true;
				}
			}
			return true;
		}
		auto* slot = Acquire(Kind::kSphere);
		if (!slot) {
			return false;
		}
		slot->caster = a_caster->GetFormID();
		slot->spell = a_spell ? a_spell->GetFormID() : 0;
		slot->pos = a_pos;
		slot->pos.z += 16.0f;
		slot->radius = (std::max)(120.0f, a_params.radius > 1.0f ? a_params.radius : cfg.DeviceSphereRadius());
		slot->triggerR = slot->radius;
		slot->energy = (std::max)(cfg.DeviceSphereEnergy(), a_params.energy);
		slot->damage = (std::max)(a_params.damage, slot->energy);
		slot->remaining = 1.0f;
		slot->life0 = 0.0f;
		slot->armLeft = (std::max)(0.12f, a_params.armDelay > 0.0f ? a_params.armDelay : cfg.DeviceSphereArm());
		slot->flags = a_params.flags;
		slot->mass = 48.0f;
		slot->flying = false;
		slot->tickIv = cfg.DeviceSphereTrigger();
		slot->sinceTick = cfg.DeviceSphereTrigger();
		slot->stack = (std::max)(1u, a_params.maxCharges > 0 ? a_params.maxCharges : cfg.DeviceSphereMaxCharges());
		if (a_params.extraHexes > 0) {
			slot->stack = (std::min)(cfg.DeviceSphereMaxCharges(), slot->stack + a_params.extraHexes);
		}
		slot->bounces = 0;
		slot->shellHits = (std::max)(1u, cfg.DeviceSphereHits());
		slot->charge = Construct::Make(slot->energy, slot->mass);
		if (a_params.material) {
			slot->charge.material = a_params.material;
		}
		HarvestInto(*slot, slot->caster);
		if (slot->bounces < 1) {
			slot->bounces = 1;
		}
		slot->velocity = a_caster->GetPosition();
		if (auto* ship = a_caster->GetSpaceship()) {
			slot->velocity = ship->GetPosition();
		}
		Audio::Play("mine_arm", slot->pos, false);
		slot->loopSound = Audio::Play("mine_loop", slot->pos, true);
		Construct::SpawnAt(a_caster, slot->pos, slot->armLeft);
		PlaceBody(*slot, a_caster);
		if (cfg.Verbose()) {
			REX::DEBUG(
				"[Device] demolition sphere r={:.0f} charges={}/{} arm={:.1f} hull={} flags={:#x}",
				slot->radius,
				slot->bounces,
				slot->stack,
				slot->armLeft,
				slot->shellHits,
				slot->flags);
		}
		return true;
	}

	bool SpawnAlly(
		RE::Actor*          a_caster,
		RE::SpellItem*      a_spell,
		const RE::NiPoint3& a_pos,
		const AllyParams&   a_params)
	{
		if (!a_caster || !Config::Get().DeviceEnabled()) {
			return false;
		}
		const auto& cfg = Config::Get();
		auto* slot = Acquire(Kind::kAlly);
		if (!slot) {
			return false;
		}
		slot->caster = a_caster->GetFormID();
		slot->spell = a_spell ? a_spell->GetFormID() : 0;
		slot->pos = a_pos;
		slot->pos.z += cfg.DeviceLaunchHeight() * 0.45f;
		slot->radius = (std::max)(180.0f, a_params.radius);
		slot->energy = (std::max)(1.0f, a_params.energy);
		slot->damage = (std::max)(a_params.damage, slot->energy);
		slot->remaining = (std::max)(4.0f, a_params.lifetime);
		if (HasFlag(a_params.flags, AllyFlag::Guardian)) {
			slot->remaining *= 1.35f;
		}
		if (HasFlag(a_params.flags, AllyFlag::Interceptor)) {
			slot->remaining *= 0.78f;
		}
		if (HasFlag(a_params.flags, AllyFlag::Chaotic)) {
			slot->remaining *= 0.85f + (static_cast<float>(slot->caster % 20) * 0.01f);
		}
		slot->life0 = slot->remaining;
		slot->armLeft = (std::max)(0.15f, a_params.armDelay);
		slot->flags = a_params.flags;
		slot->mass = 36.0f;
		slot->flying = true;
		slot->speed = (std::max)(180.0f, a_params.speed);
		if (HasFlag(a_params.flags, AllyFlag::Interceptor)) {
			slot->speed *= 1.35f;
		}
		if (HasFlag(a_params.flags, AllyFlag::Guardian)) {
			slot->speed *= 0.82f;
		}
		slot->tickIv = (std::max)(0.12f, a_params.tickInterval);
		if (HasFlag(a_params.flags, AllyFlag::Interceptor)) {
			slot->tickIv *= 0.62f;
		}
		if (HasFlag(a_params.flags, AllyFlag::Guardian)) {
			slot->tickIv *= 1.35f;
		}
		slot->stack = (std::max)(1u, a_params.volley);
		slot->hold = a_params.offset;
		if (slot->hold.Length() <= 1.0f) {
			slot->hold = { (std::max)(80.0f, a_params.hold), 90.0f, 0.0f };
		}
		slot->dir = AimFrom(a_caster, slot->pos);
		slot->charge = Construct::Make(slot->energy, slot->mass);
		if (a_params.material) {
			slot->charge.material = a_params.material;
		}
		slot->shellHits = HasFlag(a_params.flags, AllyFlag::Guardian) ? 3u : 0u;
		Audio::Play("drone_launch", slot->pos, false);
		slot->loopSound = Audio::Play("drone_loop", slot->pos, true);
		Construct::SpawnAt(a_caster, slot->pos, slot->life0);
		PlaceBody(*slot, a_caster);
		if (cfg.Verbose()) {
			REX::DEBUG(
				"[Device] companion r={:.0f} life={:.1f}s arm={:.2f} flags={:#x}",
				slot->radius,
				slot->remaining,
				slot->armLeft,
				slot->flags);
		}
		return true;
	}

	bool SpawnBrood(
		RE::Actor*          a_caster,
		RE::SpellItem*      a_spell,
		const RE::NiPoint3& a_pos,
		const BroodParams&  a_params)
	{
		if (!a_caster || !Config::Get().DeviceEnabled()) {
			return false;
		}
		const auto& cfg = Config::Get();
		auto* slot = AcquireOrbit();
		if (!slot) {
			return false;
		}
		slot->caster = a_caster->GetFormID();
		slot->spell = a_spell ? a_spell->GetFormID() : 0;
		slot->pos = a_pos;
		slot->pos.z += cfg.DeviceLaunchHeight() * 0.40f;
		slot->radius = (std::max)(160.0f, a_params.radius);
		slot->energy = (std::max)(cfg.DeviceBroodEnergy(), a_params.energy);
		slot->damage = (std::max)(a_params.damage, slot->energy);
		const float life = a_params.lifetime > 0.0f ? a_params.lifetime : cfg.DeviceBroodDuration();
		const bool persist = life <= 0.0f;
		if (persist) {
			slot->remaining = 1.0f;
			slot->life0 = 0.0f;
		} else {
			slot->remaining = (std::max)(4.0f, life);
			if (HasFlag(a_params.flags, BroodFlag::Guard)) {
				slot->remaining *= 1.25f;
			}
			if (HasFlag(a_params.flags, BroodFlag::Assault)) {
				slot->remaining *= 0.88f;
			}
			if (HasFlag(a_params.flags, BroodFlag::Predator)) {
				slot->remaining *= 0.82f;
			}
			if (HasFlag(a_params.flags, BroodFlag::Chaotic)) {
				slot->remaining *= 0.85f + (static_cast<float>(slot->caster % 20) * 0.01f);
			}
			slot->life0 = slot->remaining;
		}
		slot->armLeft = (std::max)(0.12f, cfg.DeviceBroodArm());
		slot->flags = a_params.flags | static_cast<std::uint32_t>(BroodFlag::Orbit);
		slot->mass = (std::max)(16.0f, cfg.DeviceDroneMass());
		slot->flying = true;
		slot->speed = (std::max)(160.0f, a_params.speed > 1.0f ? a_params.speed : cfg.DeviceBroodSpeed());
		if (HasFlag(slot->flags, BroodFlag::Assault)) {
			slot->speed *= 1.28f;
		}
		if (HasFlag(slot->flags, BroodFlag::Guard)) {
			slot->speed *= 0.88f;
		}
		slot->tickIv = (std::max)(0.12f, cfg.DeviceBroodTick());
		if (HasFlag(slot->flags, BroodFlag::Assault)) {
			slot->tickIv *= 0.70f;
		}
		if (HasFlag(slot->flags, BroodFlag::Guard)) {
			slot->tickIv *= 1.20f;
		}
		slot->stack = (std::max)(1u, a_params.volley);
		slot->hold = { (std::max)(120.0f, a_params.orbit > 1.0f ? a_params.orbit : cfg.DeviceBroodOrbit()), a_params.phase, 0.0f };
		slot->dir = AimFrom(a_caster, slot->pos);
		slot->charge = Construct::Make(slot->energy, slot->mass);
		if (a_params.material) {
			slot->charge.material = a_params.material;
		}
		slot->shellHits = (std::max)(1u, cfg.DeviceBroodHits());
		if (HasFlag(slot->flags, BroodFlag::Assault)) {
			slot->shellHits = (std::max)(1u, slot->shellHits - 1u);
		}
		if (HasFlag(slot->flags, BroodFlag::Guard)) {
			slot->shellHits += 2;
		}
		if (HasFlag(slot->flags, BroodFlag::Pulse)) {
			slot->shellHits = (std::max)(slot->shellHits, 1u);
		}
		Audio::Play("drone_launch", slot->pos, false);
		slot->loopSound = Audio::Play("drone_loop", slot->pos, true);
		Construct::SpawnAt(a_caster, slot->pos, persist ? 5.0f : slot->life0);
		PlaceBody(*slot, a_caster);
		if (cfg.Verbose()) {
			REX::DEBUG(
				"[Device] brood r={:.0f} orbit={:.0f} persist={} arm={:.2f} hull={} flags={:#x}",
				slot->radius,
				slot->hold.x,
				persist ? 1 : 0,
				slot->armLeft,
				slot->shellHits,
				slot->flags);
		}
		return true;
	}

	static Unit* CreateTurret(
		RE::Actor*          a_caster,
		RE::SpellItem*      a_spell,
		const RE::NiPoint3& a_pos,
		const TurretParams& a_params, bool anchored)
	{
		if (!a_caster || !Config::Get().DeviceEnabled()) {
			return nullptr;
		}
		const auto& cfg = Config::Get();
		auto* slot = Acquire(Kind::kTurret);
		if (!slot) {
			return nullptr;
		}
		const auto* spellID = SpellForms::ProfileEditorID(a_spell);
		slot->fluxBody = spellID && SummonMotion::IsDeployment(spellID) && SFCF::Forms::ByEditorID(kFluxBody);
		slot->caster = a_caster->GetFormID();
		slot->spell = a_spell ? a_spell->GetFormID() : 0;
		slot->pos = a_pos;
		slot->radius = (std::max)(160.0f, a_params.radius > 1.0f ? a_params.radius : cfg.DeviceTurretRange());
		slot->energy = (std::max)(cfg.DeviceTurretEnergy(), a_params.energy);
		slot->damage = (std::max)(a_params.damage, slot->energy);
		slot->flags = a_params.flags;
		if (!anchored && !HasFlag(slot->flags, TurretFlag::PointDefense)) {
			slot->flags |= static_cast<std::uint32_t>(TurretFlag::Mobile);
		}
		float hull = (std::max)(8.0f, cfg.DeviceTurretHull() * SpellForms::TuningFor(a_spell, 'D').secondary);
		float degen = cfg.DeviceTurretDegen();
		if (HasFlag(slot->flags, TurretFlag::PointDefense)) {
			hull *= 1.40f;
			degen *= 0.72f;
		}
		if (HasFlag(slot->flags, TurretFlag::WarMachine)) {
			degen *= 1.18f;
		}
		if (HasFlag(slot->flags, TurretFlag::Intercept)) {
			degen *= 1.08f;
		}
		if (HasFlag(slot->flags, TurretFlag::Chaotic)) {
			degen *= 1.22f;
		}
		slot->remaining = hull;
		slot->life0 = hull;
		slot->hold = { cfg.DeviceTurretFollow(), 0.0f, degen };
		slot->armLeft = (std::max)(0.12f, cfg.DeviceTurretArm());
		slot->tickIv = (std::max)(0.12f, cfg.DeviceTurretTickInterval());
		if (HasFlag(slot->flags, TurretFlag::WarMachine)) {
			slot->tickIv *= 0.82f;
		}
		if (HasFlag(slot->flags, TurretFlag::Intercept)) {
			slot->tickIv *= 0.90f;
		}
		slot->stack = (std::max)(1u, a_params.volley > 0 ? a_params.volley : cfg.DeviceTurretVolley());
		if (HasFlag(slot->flags, TurretFlag::WarMachine)) {
			slot->stack = (std::min)(8u, slot->stack + 2u);
		}
		slot->bounces = 0;
		slot->mass = HasFlag(slot->flags, TurretFlag::PointDefense) ? 64.0f : 48.0f;
		slot->flying = false;
		slot->speed = cfg.DeviceTurretCrawl();
		slot->dir = AimFrom(a_caster, slot->pos);
		slot->charge = Construct::Make(slot->energy, slot->mass);
		if (a_params.material) {
			slot->charge.material = a_params.material;
		}
		slot->shellHits = (std::max)(1u, cfg.DeviceTurretHits());
		if (HasFlag(slot->flags, TurretFlag::PointDefense)) {
			slot->shellHits += 2;
		}
		if (HasFlag(slot->flags, TurretFlag::Intercept)) {
			slot->shellHits = (std::max)(slot->shellHits, 8u);
		}
		PlaceBody(*slot, a_caster);
		Audio::Play("turret_arm", slot->pos, false);
		slot->loopSound = Audio::Play("turret_loop", slot->pos, true);
		Construct::SpawnAt(a_caster, slot->pos, 8.0f);
		if (cfg.Verbose()) {
			REX::DEBUG(
				"[Device] hardpoint r={:.0f} hull={:.0f} degen={:.2f} arm={:.2f} volley={} flags={:#x}",
				slot->radius,
				slot->remaining,
				slot->hold.z,
				slot->armLeft,
				slot->stack,
				slot->flags);
		}
		return slot;
	}

	bool SpawnTurret(
		RE::Actor*          a_caster,
		RE::SpellItem*      a_spell,
		const RE::NiPoint3& a_pos,
		const TurretParams& a_params)
	{
		return CreateTurret(a_caster, a_spell, a_pos, a_params, false) != nullptr;
	}

	bool ImpactAt(RE::Actor* caster, const SpellCraft::Traits& traits,
		const RE::NiPoint3& point, const RE::NiPoint3& velocity)
	{
		const auto& cfg = Config::Get();
		const auto& tune = traits.tuning;
		if (!caster || !cfg.DeviceEnabled() || !tune.projectileImpact) return false;
		Kind kind;
		switch (Delivery::Resolve(tune.variant)) {
		case Delivery::Kind::Mine: kind = Kind::kMine; break;
		case Delivery::Kind::Drone: kind = Kind::kDrone; break;
		case Delivery::Kind::Turret: kind = Kind::kTurret; break;
		default: return false;
		}
		if ((kind == Kind::kMine && !cfg.DeviceMaxMines()) ||
			(kind == Kind::kDrone && !cfg.DeviceMaxDrones())) return false;
		auto* unit = Acquire(kind);
		if (!unit) return false;
		unit->impact = true;
		unit->caster = caster->GetFormID();
		unit->pos = point;
		unit->dir = Wave::Delivery::Direction(velocity, point - caster->GetPosition());
		unit->charge.material = FLP::Catalog::Lookup(traits.impactMaterial).value_or(0u);
		if (kind == Kind::kMine) {
			unit->mass = 22.f;
			unit->radius = FromLegacyUnits(cfg.DeviceMineRadius()) * tune.extent;
			unit->triggerR = unit->radius * cfg.DeviceMineTriggerMul();
			unit->remaining = cfg.DeviceMineDuration() * tune.secondary;
			unit->armLeft = cfg.DeviceMineArm();
			unit->energy = cfg.DeviceMineEnergy();
			PlaceBody(*unit, caster);
			Audio::Play("mine_arm", point, false);
			unit->loopSound = Audio::Play("mine_loop", point, true);
		} else if (kind == Kind::kDrone) {
			unit->mass = cfg.DeviceDroneMass();
			unit->flying = true;
			unit->radius = FromLegacyUnits(cfg.DeviceDroneRadius());
			unit->speed = FromLegacyUnits(cfg.DeviceDroneSpeed()) * tune.extent;
			unit->remaining = cfg.DeviceDroneLifetime() * tune.secondary;
			unit->energy = cfg.DeviceDroneEnergy();
			Audio::Play("drone_launch", point, false);
			unit->loopSound = Audio::Play("drone_loop", point, true);
		} else {
			unit->mass = 48.f;
			unit->radius = FromLegacyUnits(cfg.DeviceTurretRange()) * tune.extent;
			unit->remaining = std::max(8.f, cfg.DeviceTurretHull() * tune.secondary);
			unit->hold = {0.f, 0.f, cfg.DeviceTurretDegen()};
			unit->armLeft = std::max(.12f, cfg.DeviceTurretArm());
			unit->tickIv = std::max(.12f, cfg.DeviceTurretTickInterval());
			unit->stack = std::max(1u, cfg.DeviceTurretVolley());
			unit->energy = cfg.DeviceTurretEnergy();
			PlaceBody(*unit, caster);
			Audio::Play("turret_arm", point, false);
			unit->loopSound = Audio::Play("turret_loop", point, true);
		}
		unit->life0 = unit->remaining;
		unit->damage = unit->energy;
		return true;
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		bool                               a_recall)
	{
		if (!a_caster || !a_spell) {
			return false;
		}

		const auto& cfg = Config::Get();
		if (!cfg.DeviceEnabled()) {
			return false;
		}

		auto                kind = KindOf(a_spell);
		const std::uint32_t stack = std::max<std::uint32_t>(1, a_projectiles);
		const float         emitters = static_cast<float>(stack);
		if (a_recall) {
			kind = Kind::kDrone;
		}

		std::size_t cap = cfg.DeviceMaxMines();
		if (kind == Kind::kTurret) {
			cap = cfg.DeviceMaxTurrets();
		} else if (kind == Kind::kDrone) {
			cap = cfg.DeviceMaxDrones();
		}

		const std::uint32_t adding = (kind == Kind::kDrone) ? stack : 1u;
		if (kind == Kind::kDrone) {
			while (CountSeekers() + adding > cap) {
				DropOldest(kind);
			}
		} else if (kind != Kind::kTurret) {
			while (CountKind(kind) + adding > cap) {
				DropOldest(kind);
			}
		}

		auto fill = [&](Unit& a_unit) {
			a_unit.kind = kind;
			a_unit.caster = a_caster->GetFormID();
			a_unit.spell = a_spell->GetFormID();
			a_unit.stack = stack;
			a_unit.recall = a_recall;
			if (a_payloads) {
				for (auto* payload : *a_payloads) {
					if (payload && payload != a_spell) {
						a_unit.payloads.push_back(payload->GetFormID());
						if (EnergyLeach::SpellHasEnergyLeach(payload)) {
							a_unit.charge.energyLeach = true;
						}
						if (Groundburst::SpellHasGroundburst(payload)) {
							a_unit.charge.groundburst = true;
						}
					}
				}
			}
			if (EnergyLeach::Active()) {
				a_unit.charge.energyLeach = true;
			}
			if (Groundburst::Active()) {
				a_unit.charge.groundburst = true;
			}
		};

		if (kind == Kind::kDrone) {
			const float share = Construct::LastCost() / emitters;
			auto        origin = Placement(a_caster, kind);
			const auto  heading = AimFrom(a_caster, origin);
			const float spread = cfg.DeviceSpread();

			const auto tuning = SpellForms::TuningFor(a_spell, 'd');
			float life = a_recall ? cfg.DeviceRecallLife() : cfg.DeviceDroneLifetime() * tuning.secondary;
			if (a_recall) {
				if (const float form = cfg.FormLifeSeconds(a_spell); form >= 0.25f) {
					life = std::min(life, form);
				}
				life = std::clamp(life, 0.50f, 8.0f);
			}

			for (std::uint32_t i = 0; i < stack; ++i) {
				auto* drone = Acquire(Kind::kDrone);
				fill(*drone);
				drone->flying = true;
				drone->mass = cfg.DeviceDroneMass();
				drone->speed = a_recall ? cfg.DeviceRecallSpeed() : cfg.DeviceDroneSpeed() * tuning.extent;
				drone->radius = a_recall ? cfg.DeviceRecallRadius() : cfg.DeviceDroneRadius();
				drone->energy = a_recall ? cfg.DeviceRecallWarhead() : cfg.DeviceDroneEnergy();
				drone->remaining = life;
				drone->life0 = drone->remaining;
				drone->shellHits = a_recall ? cfg.DeviceRecallHits() : 0;
				drone->pos = origin;
				drone->dir = heading;
				drone->charge = Construct::Make(share, drone->mass);

				if (stack > 1) {
					const float angle = (6.2831853f * static_cast<float>(i)) / emitters;
					RE::NiPoint3 right{ -heading.y, heading.x, 0.0f };
					if (right.Unitize() <= 0.0f) {
						right = { 1.0f, 0.0f, 0.0f };
					}
					auto dir = heading + (right * (std::cos(angle) * spread));
					dir.z += std::sin(angle) * spread * 0.25f;
					if (dir.Unitize() > 0.0f) {
						drone->dir = dir;
					}
				}

				Audio::Play("drone_launch", drone->pos, false);
				drone->loopSound = Audio::Play("drone_loop", drone->pos, true);
			}

			if (cfg.Verbose()) {
				REX::DEBUG(
					"[Device] {} {} from '{}' E {:.0f} each.",
					stack,
					a_recall ? "recall automate(s)" : "seeker(s)",
					a_spell->GetFullName(),
					a_recall ? cfg.DeviceRecallWarhead() : cfg.DeviceDroneEnergy());
			}
			return true;
		}

		if (kind == Kind::kMine) {
			MineParams p;
			const auto tuning = SpellForms::TuningFor(a_spell, 'm');
			p.radius = cfg.DeviceMineRadius() * std::cbrt(emitters) * tuning.extent;
			p.energy = cfg.DeviceMineEnergy() * emitters;
			p.lifetime = cfg.DeviceMineDuration() * tuning.secondary;
			p.armDelay = cfg.DeviceMineArm();
			p.throwSpeed = cfg.DeviceMineThrowSpeed();
			p.triggerMul = cfg.DeviceMineTriggerMul();
			p.damage = p.energy;
			auto origin = Placement(a_caster, kind);
			p.velocity = AimFrom(a_caster, a_caster->GetPosition()) * p.throwSpeed;
			if (!SpawnMine(a_caster, a_spell, origin, p)) {
				return false;
			}
			for (auto it = g_live.rbegin(); it != g_live.rend(); ++it) {
				if (it->live && it->kind == Kind::kMine && it->caster == a_caster->GetFormID()) {
					fill(*it);
					break;
				}
			}
			return true;
		}

		TurretParams p;
		p.radius = cfg.DeviceTurretRange() * SpellForms::TuningFor(a_spell, 'D').extent * std::sqrt(emitters);
		p.energy = cfg.DeviceTurretEnergy() * emitters;
		p.lifetime = cfg.DeviceTurretDuration();
		p.armDelay = cfg.DeviceTurretArm();
		p.tickInterval = cfg.DeviceTurretTickInterval();
		p.damage = p.energy;
		auto origin = Placement(a_caster, kind);
		// A reused slot can precede older live turrets. Bind the payload
		// to exactly the unit that was allocated for this cast.
		const auto* id = SpellForms::ProfileEditorID(a_spell);
		auto* turret = CreateTurret(a_caster, a_spell, origin, p, id && SummonMotion::IsDeployment(id));
		if (!turret) return false;
		fill(*turret);
		return true;
	}

	void Update(float a_seconds)
	{
		if (a_seconds <= 0.0f) {
			return;
		}

		bool any = !g_pending.empty() || !g_darts.empty();
		for (const auto& unit : g_live) {
			if (unit.live) {
				any = true;
				break;
			}
		}
		if (!any) {
			g_acc = 0.0f;
			return;
		}

		const auto& cfg = Config::Get();
		g_acc += a_seconds;
		const float step = FrameBudget::FixedStep();
		int         guard = 0;
		float       tickMax = 0.0f;

		while (g_acc >= step && guard < 4) {
			g_acc -= step;
			++guard;

			for (auto& unit : g_live) {
				if (!unit.live) {
					continue;
				}

				const bool persistBrood = IsOrbit(unit) && unit.life0 <= 0.0f;
				const bool persistTurret = unit.kind == Kind::kTurret && unit.hold.z > 0.0f;
				const bool persistSphere = unit.kind == Kind::kSphere && unit.life0 <= 0.0f;
				if (!persistBrood && !persistSphere) {
					if (persistTurret) {
						float degen = unit.hold.z;
						if (Vortex::Encloses(unit.pos)) {
							degen *= 1.55f;
						}
						if (!unit.impact || unit.armLeft <= 0.f) unit.remaining -= degen * step;
					} else {
						unit.remaining -= step;
					}
				}
				if (!unit.impact) Construct::TickLife(unit.charge, step, (persistBrood || persistSphere) ? 1.0f : (std::max)(unit.remaining, 0.0f));
				if (unit.armLeft > 0.0f) {
					unit.armLeft = (std::max)(0.0f, unit.armLeft - step);
					if (unit.kind == Kind::kTurret && unit.armLeft <= 0.0f && unit.bounces == 0) {
						unit.bounces = (std::max)(1u, unit.stack);
						unit.sinceTick = 0.0f;
					}
					if (unit.kind == Kind::kSphere && unit.armLeft <= 0.0f) {
						unit.sinceTick = unit.tickIv;
					}
				}

				auto* caster = unit.caster ? RE::TESForm::LookupByID<RE::Actor>(unit.caster) : nullptr;
				if (!caster || (!persistBrood && !persistSphere && unit.remaining <= 0.0f)) {
					Detonate(unit, caster);
					continue;
				}

				if (unit.kind == Kind::kDrone) {
					if (HasFlag(unit.flags, BroodFlag::Orbit)) {
						SteerBrood(unit, caster, step);
						const auto from = unit.pos;
						unit.pos = unit.pos + (unit.dir * (unit.speed * step));
						tickMax = (std::max)(tickMax, from.GetDistance(unit.pos));
						PaintBody(unit, step, 0.18f);
						if (unit.shellHits > 0) {
							const auto before = unit.shellHits;
							if (SwallowShot(unit, caster) && unit.shellHits == 0) {
								if (HasFlag(unit.flags, BroodFlag::Pulse) && before > 0) {
									const auto mat = unit.charge.material ? unit.charge.material : 7u;
									MaterialFx::HitWorld(unit.pos, mat, unit.radius, unit.damage * 0.65f);
								}
								Detonate(unit, caster);
								continue;
							}
							if (HasFlag(unit.flags, BroodFlag::Pulse) && unit.shellHits < before) {
								const auto mat = unit.charge.material ? unit.charge.material : 7u;
								MaterialFx::HitWorld(unit.pos, mat, unit.radius, unit.damage * 0.65f);
							}
						}
						const bool diving = HasFlag(unit.flags, BroodFlag::Predator) &&
							unit.shellHits <= 1;
						if (diving) {
							const auto nearby = Targeting::ActorsNearPoint(
								caster,
								unit.pos,
								(std::max)(48.0f, unit.radius * 0.35f),
								cfg.DeviceHurtsCaster() ? nullptr : caster);
							for (auto* victim : nearby) {
								if (victim && victim->IsHostileToActor(caster)) {
									Detonate(unit, caster);
									break;
								}
							}
							if (!unit.live) {
								continue;
							}
						} else if (unit.armLeft <= 0.0f) {
							unit.sinceTick += step;
							const float interval = (std::max)(0.08f, unit.tickIv);
							if (unit.sinceTick >= interval) {
								unit.sinceTick = 0.0f;
								BroodTick(unit, caster);
							}
						}
					} else if (unit.recall) {
						SteerRecall(unit, caster, step);
						const auto from = unit.pos;
						unit.pos = unit.pos + (unit.dir * (unit.speed * step));
						tickMax = (std::max)(tickMax, from.GetDistance(unit.pos));
						if (SwallowShot(unit, caster)) {
							Detonate(unit, caster);
							continue;
						}
					} else {
						Steer(unit, caster, step);
						const auto from = unit.pos;
						unit.pos = unit.pos + (unit.dir * (unit.speed * step));
						if (unit.impact) {
							// Clip before testing actors so a seeker cannot strike through a wall.
							const auto block = WorldRay::Ready() ? WorldRay::CastFor(caster, from, unit.pos) : WorldRay::Hit{};
							if (block.hit) unit.pos = block.point;
							// Sweep the seeker's path even on a long fixed step.
							const float distance = from.GetDistance(unit.pos);
							const auto mid = (from + unit.pos) * .5f;
							for (auto* actor : Targeting::HostilesNearPoint(caster, mid, distance*.5f + unit.radius + .5f)) {
								auto offset = actor->GetPosition() - from;
								offset.z += .45f;
								const auto along = std::clamp(offset.Dot(unit.dir), 0.f, distance);
								if ((offset - unit.dir * along).Length() <= unit.radius) {
									unit.pos = from + unit.dir * along;
									Detonate(unit, caster);
									break;
								}
							}
							if (!unit.live) continue;
							if (block.hit) {
								Detonate(unit, caster);
								continue;
							}
							PaintBody(unit, step, .10f);
						}
						tickMax = (std::max)(tickMax, from.GetDistance(unit.pos));
						const auto nearby = Targeting::ActorsNearPoint(
							caster,
							unit.pos,
							unit.radius,
							cfg.DeviceHurtsCaster() ? nullptr : caster);
						bool hit = false;
						for (auto* victim : nearby) {
							if (victim && victim->IsHostileToActor(caster)) {
								hit = true;
								break;
							}
						}
						if (hit) {
							Detonate(unit, caster);
							continue;
						}
					}
				} else if (unit.kind == Kind::kAlly) {
					SteerAlly(unit, caster, step);
					const auto from = unit.pos;
					unit.pos = unit.pos + (unit.dir * (unit.speed * step));
					tickMax = (std::max)(tickMax, from.GetDistance(unit.pos));
					PaintBody(unit, step, 0.16f);
					if (HasFlag(unit.flags, AllyFlag::Guardian) && unit.shellHits > 0) {
						(void)SwallowShot(unit, caster);
					}
					if (unit.armLeft <= 0.0f) {
						unit.sinceTick += step;
						const float interval = (std::max)(0.08f, unit.tickIv);
						if (unit.sinceTick >= interval) {
							unit.sinceTick = 0.0f;
							AllyTick(unit, caster);
						}
					}
				} else if (unit.kind == Kind::kMine) {
					if (!unit.impact) StepMinePhysics(unit, caster, step);
					if (unit.armLeft <= 0.0f) {
						bool boom = false;
						if (unit.stickHost && !HasFlag(unit.flags, MineFlag::ImpactOnly)) {
							boom = true;
						} else if (HasFlag(unit.flags, MineFlag::ImpactOnly)) {
							boom = (unit.flying && Proximity(unit, caster)) ||
								(!FrameBudget::OverBudget() && HitByProjectile(unit, caster));
						} else {
							boom = Proximity(unit, caster) ||
								(!FrameBudget::OverBudget() && HitByProjectile(unit, caster));
						}
						if (boom) {
							Detonate(unit, caster);
							continue;
						}
					}
				} else if (unit.kind == Kind::kSphere) {
					const auto& scfg = Config::Get();
					PaintBody(unit, step, unit.armLeft > 0.0f ? 0.28f : 0.40f);
					if (unit.armLeft <= 0.0f) {
						unit.sinceTick += step;
						const auto beforeHits = unit.shellHits;
						if (SwallowShot(unit, caster) || unit.shellHits < beforeHits) {
							TryDischarge(unit, caster, unit.damage, unit.tickIv);
							if (unit.shellHits == 0) {
								Detonate(unit, caster);
								continue;
							}
						} else if (!FrameBudget::OverBudget() && HitByOurs(unit, caster)) {
							TryDischarge(unit, caster, unit.damage, unit.tickIv);
						}

						RE::TESObjectREFR* body = caster;
						if (auto* ship = caster->GetSpaceship()) {
							body = ship;
						}
						const auto now = body->GetPosition();
						const auto travel = now - unit.velocity;
						const float dist = travel.Length();
						if (dist <= scfg.ImpactTeleportDistance()) {
							const float speed = dist / (std::max)(step, 0.001f);
							const float gap = now.GetDistance(unit.pos);
							const float reach = unit.radius + scfg.DeviceSphereCrashPad();
							const bool  close = gap <= reach;
							const bool  fast = unit.speed >= scfg.DeviceSphereCrashSpeed() &&
								speed >= scfg.DeviceSphereCrashSpeed();
							const bool  slammed = speed <= unit.speed * 0.70f || gap <= reach * 0.55f;
							if (close && fast && slammed && !Apotheosis::Phased(body)) {
								float crash = unit.speed * scfg.PhantomStrikeCrashMul();
								crash = (std::min)(crash, scfg.PhantomStrikeCrashMax());
								crash *= PhantomStrike::CrashDealtMul(body);
								const float speedFactor = std::clamp(
									unit.speed / (std::max)(scfg.DeviceSphereSpeedScale(), 1.0f),
									0.0f,
									1.0f);
								const float aug = unit.damage +
									crash * scfg.DeviceSphereCrashMul() *
										(1.0f + speedFactor * scfg.DeviceSphereSpeedMul());
								TryDischarge(unit, caster, aug, unit.tickIv);
							}
							unit.speed = speed;
						} else {
							unit.speed = 0.0f;
						}
						unit.velocity = now;
					}
				} else if (unit.kind == Kind::kTurret) {
					if (unit.fluxBody) {
						unit.sweepTime = std::fmod(unit.sweepTime + step, 2.f);
						unit.focusTime = (std::max)(0.f, unit.focusTime - step);
					}
					if (!unit.impact && Vortex::Encloses(unit.pos)) {
						unit.pos.z += 18.0f * step;
					}
					if ((HasFlag(unit.flags, TurretFlag::Intercept) ||
							HasFlag(unit.flags, TurretFlag::PointDefense)) &&
						unit.shellHits > 0) {
						if (SwallowShot(unit, caster) && unit.shellHits == 0) {
							Detonate(unit, caster);
							continue;
						}
					}
					if (unit.armLeft > 0.0f) {
						unit.sinceTick += step;
						if (unit.sinceTick >= 0.40f) {
							unit.sinceTick = 0.0f;
							if (!unit.meshRef && !FrameBudget::SkipCosmetic()) {
								const auto mat = unit.charge.material ? unit.charge.material : 7u;
								VisualFx::OverlayBurst(unit.pos, mat, 0.20f);
							}
						}
					} else {
						SteerTurret(unit, caster, step);
						if (unit.bounces > 0) {
							unit.sinceTick += step;
							const float intra = (std::max)(0.04f, cfg.DeviceTurretIntra());
							if (unit.sinceTick >= intra) {
								unit.sinceTick = 0.0f;
								--unit.bounces;
								TurretTick(unit, caster);
							}
						} else {
							unit.sinceTick += step;
							const float interval = (std::max)(
								0.12f,
								unit.tickIv > 0.12f ? unit.tickIv : cfg.DeviceTurretTickInterval());
							if (unit.sinceTick >= interval) {
								unit.sinceTick = 0.0f;
								unit.bounces = (std::max)(1u, unit.stack);
							}
						}
					}
				}

				SyncMesh(unit);
				Audio::Move(unit.loopSound, unit.pos);
			}
			TickDarts(step);
		}

		g_tickTravel += tickMax;

		const auto pending = std::move(g_pending);
		const auto casters = std::move(g_pendingCaster);
		const auto spells = std::move(g_pendingSpell);
		const auto origins = std::move(g_pendingPos);
		g_pending.clear();
		g_pendingCaster.clear();
		g_pendingSpell.clear();
		g_pendingPos.clear();
		for (std::size_t i = 0; i < pending.size(); ++i) {
			auto* caster = casters[i] ? RE::TESForm::LookupByID<RE::Actor>(casters[i]) : nullptr;
			auto* spell = spells[i] ? RE::TESForm::LookupByID<RE::SpellItem>(spells[i]) : nullptr;
			if (caster) {
				(void)SpawnMine(caster, spell, origins[i], pending[i]);
			}
		}
	}

	std::size_t Count()
	{
		std::size_t n = 0;
		for (const auto& unit : g_live) {
			if (unit.live) {
				++n;
			}
		}
		return n;
	}

	float TotalPotential()
	{
		float total = 0.0f;
		for (const auto& unit : g_live) {
			if (!unit.live) {
				continue;
			}
			total += unit.charge.potential;
			total += unit.energy;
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
		for (auto& unit : g_live) {
			if (!unit.live) {
				continue;
			}
			taken += Construct::TakePotential(unit.charge, frac);
			const float fuel = (std::max)(0.0f, unit.energy) * frac;
			unit.energy -= fuel;
			taken += fuel;
		}
		return taken;
	}

	float ConsumeTravel()
	{
		const float travelled = g_tickTravel;
		g_tickTravel = 0.0f;
		return travelled;
	}

	std::size_t CountTurret(RE::Actor* a_caster)
	{
		return CountTurrets(a_caster ? a_caster->GetFormID() : 0);
	}

	bool RecallTurret(RE::Actor* a_caster)
	{
		if (!a_caster) {
			return false;
		}
		const auto id = a_caster->GetFormID();
		bool         any = false;
		for (auto& unit : g_live) {
			if (!unit.live || unit.kind != Kind::kTurret || unit.caster != id) {
				continue;
			}
			Audio::Release(unit.loopSound);
			unit.loopSound = 0;
			if (!FrameBudget::SkipCosmetic()) {
				const auto mat = unit.charge.material ? unit.charge.material : 7u;
				VisualFx::OverlayBurst(unit.pos, mat, 0.22f);
			}
			DiscardMesh(unit);
			unit.live = false;
			any = true;
		}
		return any;
	}

	std::size_t CountBrood(RE::Actor* a_caster)
	{
		return CountOrbit(a_caster ? a_caster->GetFormID() : 0);
	}

	bool RecallBrood(RE::Actor* a_caster)
	{
		if (!a_caster) {
			return false;
		}
		const auto id = a_caster->GetFormID();
		bool         any = false;
		for (auto& unit : g_live) {
			if (!unit.live || !IsOrbit(unit) || unit.caster != id) {
				continue;
			}
			Audio::Release(unit.loopSound);
			unit.loopSound = 0;
			if (!FrameBudget::SkipCosmetic()) {
				const auto mat = unit.charge.material ? unit.charge.material : 7u;
				VisualFx::OverlayBurst(unit.pos, mat, 0.22f);
			}
			DiscardMesh(unit);
			unit.live = false;
			any = true;
		}
		return any;
	}

	std::size_t CountSphere(RE::Actor* a_caster)
	{
		return CountSpheres(a_caster ? a_caster->GetFormID() : 0);
	}

	bool RecallSphere(RE::Actor* a_caster)
	{
		if (!a_caster) {
			return false;
		}
		const auto id = a_caster->GetFormID();
		bool         any = false;
		for (auto& unit : g_live) {
			if (!unit.live || unit.kind != Kind::kSphere || unit.caster != id) {
				continue;
			}
			Audio::Release(unit.loopSound);
			unit.loopSound = 0;
			if (!FrameBudget::SkipCosmetic()) {
				const auto mat = unit.charge.material ? unit.charge.material : 7u;
				VisualFx::OverlayBurst(unit.pos, mat, 0.22f);
			}
			DiscardMesh(unit);
			unit.live = false;
			any = true;
		}
		return any;
	}

	void Clear()
	{
		for (auto& unit : g_live) {
			DiscardMesh(unit);
			Audio::Release(unit.loopSound);
		}
		for (auto& dart : g_darts) {
			DiscardMesh(dart);
		}
		g_live.clear();
		g_darts.clear();
		g_pending.clear();
		g_pendingCaster.clear();
		g_pendingSpell.clear();
		g_pendingPos.clear();
		g_tickTravel = 0.0f;
		g_acc = 0.0f;
	}

	void Collapse()
	{
		for (auto& unit : g_live) {
			if (!unit.live) {
				continue;
			}
			auto* caster = unit.caster ? RE::TESForm::LookupByID<RE::Actor>(unit.caster) : nullptr;
			Detonate(unit, caster);
		}
		Clear();
	}
}
