#include "VoidSquid.h"

#include "Aether.h"
#include "Config.h"

#include "Audio.h"
#include "Havok.h"
#include "EmitQueue.h"
#include "MaterialCatalog.h"
#include "Targeting.h"
#include "VisualFx.h"

#include "Mount.h"

#include "Util/FormLookup.h"
#include "Util/MainThread.h"
#include "Util/RefrSidecar.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValues.h"
#include "RE/B/BGSKeyword.h"
#include "RE/N/NiPoint.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <mutex>
#include <unordered_map>

#include <nlohmann/json.hpp>

namespace SWP::VoidSquid
{
	namespace
	{
		namespace fs = std::filesystem;

		struct LivingSquid
		{
			SFCF::RefrSidecar::BoundRefr                   ref;
			std::array<OrganState, kOrganCount>           organs{};
			std::array<TentacleSlot, kTentacleHardCap>    tentacles{};
			int                                           tentacleCount{ 6 };
			float                                         instability{ 0.0f };
			float                                         pulsePhase{ 0.0f };
			float                                         pressure{ 0.55f };
			float                                         pressureTarget{ 0.55f };
			float                                         aether{ 100.0f };
			float                                         aetherMax{ 100.0f };
			float                                         hopCooldown{ 0.0f };
			float                                         lastHull{ 1.0f };
			// Dedicated grasp/beak state — not HostOfChains / DimRift.
			float                                         graspLeft{ 0.0f };
			float                                         beakCooldown{ 0.0f };
			std::uint32_t                                 graspTargetId{ 0 };
			std::uint32_t                                 graspSlotMask{ 0 };
			HullMaterial                                  graspMaterial{ HullMaterial::RiftTar };
			Corruption                                    graspCorruption{ Corruption::None };
		};

		std::mutex                                    g_mutex;
		std::unordered_map<std::uint32_t, LivingSquid> g_hosts;
		bool                                          g_tickInstalled{ false };

		[[nodiscard]] const VoidSquidConfig& Cfg()
		{
			return Config::Get().VoidSquid();
		}

		[[nodiscard]] const AetherConfig& AetherCfg()
		{
			return Config::Get().Aether();
		}

		[[nodiscard]] const OrganRuntimeConfig& OrgansCfg()
		{
			return Config::Get().Organs();
		}

		[[nodiscard]] std::uint32_t IdOf(RE::TESObjectREFR* a_ref)
		{
			return a_ref ? static_cast<std::uint32_t>(a_ref->GetFormID()) : 0u;
		}

		[[nodiscard]] std::uint32_t CatalogId(HullMaterial a_mat)
		{
			if (const auto id = FLP::Catalog::Lookup(HullMaterialName(a_mat))) {
				return *id;
			}
			switch (a_mat) {
			case HullMaterial::LiquidIron:
				return static_cast<std::uint32_t>(FLP::Emit::Material::Iron);
			case HullMaterial::CryoSlush:
				return static_cast<std::uint32_t>(FLP::Emit::Material::Slush);
			case HullMaterial::RiftTar:
				return static_cast<std::uint32_t>(FLP::Emit::Material::Tar);
			case HullMaterial::PlasmaThread:
				return static_cast<std::uint32_t>(FLP::Emit::Material::Plasma);
			default:
				return static_cast<std::uint32_t>(FLP::Emit::Material::Gel);
			}
		}

		[[nodiscard]] float HullPercentOf(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return 1.0f;
			}
			const auto* av = RE::ActorValue::GetSingleton();
			if (!av || !av->health) {
				return 1.0f;
			}
			const float base = a_ref->GetBaseActorValue(*av->health);
			if (base <= 0.0f) {
				return 1.0f;
			}
			return std::clamp(a_ref->GetActorValue(*av->health) / base, 0.0f, 1.0f);
		}

		void HealHull(RE::TESObjectREFR* a_ref, float a_fraction)
		{
			if (!a_ref || a_fraction <= 0.0f) {
				return;
			}
			const auto* av = RE::ActorValue::GetSingleton();
			if (!av || !av->health) {
				return;
			}
			const float base = a_ref->GetBaseActorValue(*av->health);
			if (base <= 0.0f) {
				return;
			}
			const float current = a_ref->GetActorValue(*av->health);
			const float missing = std::max(0.0f, base - current);
			const float heal = std::min(missing, base * a_fraction);
			if (heal > 0.0f) {
				a_ref->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, *av->health, heal);
			}
		}

		[[nodiscard]] RE::NiPoint3 ForwardOf(RE::TESObjectREFR* a_ref)
		{
			if (!a_ref) {
				return { 0.0f, 1.0f, 0.0f };
			}
			const float yaw = a_ref->GetAngleZ();
			const float pitch = a_ref->GetAngleX();
			const float flat = std::cos(pitch);
			RE::NiPoint3 dir{ std::sin(yaw) * flat, std::cos(yaw) * flat, -std::sin(pitch) };
			if (dir.Unitize() <= 0.0f) {
				return { 0.0f, 1.0f, 0.0f };
			}
			return dir;
		}

		[[nodiscard]] RE::NiPoint3 SlotOffset(std::int32_t a_slot, const RE::NiPoint3& a_forward)
		{
			RE::NiPoint3 right{ a_forward.y, -a_forward.x, 0.0f };
			if (right.Unitize() <= 0.0f) {
				right = { 1.0f, 0.0f, 0.0f };
			}
			const float ang = static_cast<float>(a_slot) * 0.95f;
			return right * (std::cos(ang) * 80.0f) + a_forward * (40.0f + static_cast<float>(a_slot) * 12.0f) +
				RE::NiPoint3{ 0.0f, 0.0f, std::sin(ang) * 35.0f };
		}

		void SyncAether(LivingSquid& a_host)
		{
			const float next = Aether::MaxOf(1, 1, AetherCfg());
			if (next > a_host.aetherMax) {
				a_host.aether += next - a_host.aetherMax;
			}
			a_host.aetherMax = next;
			a_host.aether = std::clamp(a_host.aether, 0.0f, a_host.aetherMax);
		}

		float SpendAether(LivingSquid& a_host, float a_amount, float a_instCeil)
		{
			const auto& cfg = AetherCfg();
			if (!cfg.enabled || a_amount <= 0.0f) {
				return 0.0f;
			}
			const float spent = std::min(a_host.aether, a_amount);
			a_host.aether -= spent;
			if (spent > 0.0f) {
				a_host.instability = std::min(a_instCeil, a_host.instability + spent * cfg.instabilityPerSpent);
			}
			return spent;
		}

		[[nodiscard]] float PulseHzOf(const LivingSquid& a_host)
		{
			const auto& heart = a_host.organs[static_cast<std::size_t>(OrganId::Heart)];
			const auto  fx = OrganMaterialFx(OrganId::Heart, heart.material);
			return OrgansCfg().pulseHz * fx.pulseHz * (0.85f + heart.health * 0.30f);
		}

		[[nodiscard]] float RegenOf(const LivingSquid& a_host)
		{
			const auto& heart = a_host.organs[static_cast<std::size_t>(OrganId::Heart)];
			const auto& lungs = a_host.organs[static_cast<std::size_t>(OrganId::Lungs)];
			const auto& glands = a_host.organs[static_cast<std::size_t>(OrganId::Glands)];
			return Aether::RegenPerSecond(
				PulseHzOf(a_host),
				heart.health,
				1.0f,
				a_host.pressure,
				lungs.health,
				glands.health,
				1.0f,
				a_host.instability,
				Aether::Fill(a_host.aether, a_host.aetherMax),
				1.0f,
				AetherCfg());
		}

		void Seed(LivingSquid& a_host)
		{
			const auto& organs = OrgansCfg();
			const auto& cfg = Cfg();
			for (std::size_t i = 0; i < kOrganCount; ++i) {
				auto& o = a_host.organs[i];
				o.material = DefaultMaterialOf(static_cast<OrganId>(i), organs);
				if (static_cast<OrganId>(i) == OrganId::Mantle || static_cast<OrganId>(i) == OrganId::Heart) {
					o.material = HullMaterial::RiftTar;
				}
				o.corruption = Corruption::None;
				o.health = 1.0f;
				o.load = 0.0f;
				o.cooldown = 0.0f;
			}
			a_host.tentacleCount = std::clamp(cfg.tentacleCount, 1, static_cast<int>(kTentacleHardCap));
			for (int i = 0; i < static_cast<int>(kTentacleHardCap); ++i) {
				auto& t = a_host.tentacles[static_cast<std::size_t>(i)];
				t.material = HullMaterial::RiftTar;
				t.corruption = Corruption::None;
				t.health = i < a_host.tentacleCount ? 1.0f : 0.0f;
				t.load = 0.0f;
				t.cooldown = 0.0f;
			}
			a_host.pressure = organs.defaultPressure;
			a_host.pressureTarget = organs.defaultPressure;
			SyncAether(a_host);
			a_host.aether = a_host.aetherMax;
			a_host.lastHull = 1.0f;
		}

		[[nodiscard]] bool EditorHas(RE::TESObjectREFR* a_ref, std::string_view a_token)
		{
			if (!a_ref || a_token.empty()) {
				return false;
			}
			auto has = [a_token](const char* a_edid) {
				return a_edid && std::string_view{ a_edid }.find(a_token) != std::string_view::npos;
			};
			if (has(a_ref->GetFormEditorID())) {
				return true;
			}
			if (const auto base = a_ref->GetBaseObject()) {
				return has(base->GetFormEditorID());
			}
			return false;
		}

		LivingSquid* EnsureLocked(RE::Actor* a_host, bool a_force)
		{
			if (!a_host) {
				return nullptr;
			}
			const auto id = IdOf(a_host);
			if (id == 0) {
				return nullptr;
			}
			auto it = g_hosts.find(id);
			if (it != g_hosts.end()) {
				it->second.ref.Bind(a_host);
				return &it->second;
			}
			if (!a_force && !LooksLike(a_host)) {
				return nullptr;
			}
			LivingSquid living{};
			living.ref.Bind(a_host);
			Seed(living);
			living.lastHull = HullPercentOf(a_host);
			it = g_hosts.emplace(id, std::move(living)).first;
			REX::INFO("[VoidSquid] bound {:#x} tentacles={}", id, it->second.tentacleCount);
			return &it->second;
		}

		[[nodiscard]] float BehaviorCost(TentacleBehavior a_behavior, const LivingSquid& a_host)
		{
			const auto& cfg = Cfg();
			float cost = cfg.lashCost;
			switch (a_behavior) {
			case TentacleBehavior::PhaseWhip:
				cost = cfg.whipCost;
				break;
			case TentacleBehavior::RiftPulse:
				cost = cfg.pulseCost;
				break;
			case TentacleBehavior::ArcaneGrab:
				cost = cfg.grabCost;
				break;
			case TentacleBehavior::SpellChannel:
				cost = cfg.channelCost;
				break;
			case TentacleBehavior::Grasp:
				cost = cfg.graspCost;
				break;
			case TentacleBehavior::Beak:
				cost = cfg.beakCost;
				break;
			default:
				break;
			}
			return cost * (1.0f + a_host.instability * AetherCfg().thrustCostInstability);
		}

		[[nodiscard]] std::int32_t PickSlot(LivingSquid& a_host, std::int32_t a_slot)
		{
			if (a_slot >= 0 && a_slot < a_host.tentacleCount) {
				const auto& t = a_host.tentacles[static_cast<std::size_t>(a_slot)];
				if (t.health >= 0.15f && t.cooldown <= 0.0f) {
					return a_slot;
				}
				return -1;
			}
			for (int i = 0; i < a_host.tentacleCount; ++i) {
				const auto& t = a_host.tentacles[static_cast<std::size_t>(i)];
				if (t.health >= 0.15f && t.cooldown <= 0.0f) {
					return i;
				}
			}
			return -1;
		}

		void WoundActor(RE::Actor* a_actor, float a_amount)
		{
			if (!a_actor || a_amount <= 0.0f) {
				return;
			}
			const auto* av = RE::ActorValue::GetSingleton();
			if (!av || !av->health) {
				return;
			}
			a_actor->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, *av->health, -a_amount);
		}

		[[nodiscard]] float BeakDamageMul(HullMaterial a_mat, Corruption a_corr)
		{
			float mul = ProfileOf(a_mat).arcDamage;
			const auto mut = MutateOf(a_corr);
			mul *= mut.damageMul;
			switch (a_mat) {
			case HullMaterial::LiquidIron:
				mul *= 1.15f;
				break;
			case HullMaterial::PlasmaThread:
				mul *= 1.20f;
				break;
			case HullMaterial::CryoSlush:
				mul *= 1.05f;
				break;
			case HullMaterial::RiftTar:
				mul *= 1.10f;
				break;
			case HullMaterial::ArcaneGel:
				mul *= 0.90f;
				break;
			default:
				break;
			}
			return std::clamp(mul, 0.40f, 2.40f);
		}

		[[nodiscard]] RE::Actor* AcquireGraspTarget(RE::Actor* a_host)
		{
			if (!a_host) {
				return nullptr;
			}
			const auto& cfg = Cfg();
			const auto  origin = a_host->GetPosition();
			const auto  forward = ForwardOf(a_host);
			const float range = std::max(200.0f, cfg.graspRange);
			const float cone = std::clamp(cfg.graspCone, 0.10f, 0.95f);

			auto score = [&](RE::Actor* a_actor) -> float {
				if (!a_actor || a_actor == a_host || a_actor->IsDead()) {
					return -1.0f;
				}
				const auto delta = a_actor->GetPosition() - origin;
				const float distSq = delta.SqrLength();
				const float rangeSq = range * range;
				if (distSq <= 1.0f || distSq > rangeSq) {
					return -1.0f;
				}
				const float dist = std::sqrt(distSq);
				RE::NiPoint3 dir = delta;
				if (dir.Unitize() <= 0.0f) {
					return -1.0f;
				}
				const float dot = dir.x * forward.x + dir.y * forward.y + dir.z * forward.z;
				if (dot < cone) {
					return -1.0f;
				}
				return dot * 1000.0f - dist;
			};

			RE::Actor* best = nullptr;
			float      bestScore = -1.0f;
			if (auto* combat = ARC::Targeting::CombatTarget(a_host)) {
				bestScore = score(combat);
				if (bestScore >= 0.0f) {
					best = combat;
				}
			}
			for (auto* actor : ARC::Targeting::ActorsNearPoint(a_host, origin, range, a_host)) {
				const float s = score(actor);
				if (s > bestScore) {
					bestScore = s;
					best = actor;
				}
			}
			return best;
		}

		[[nodiscard]] RE::Actor* ResolveGraspTarget(LivingSquid& a_living)
		{
			if (a_living.graspTargetId == 0 || a_living.graspLeft <= 0.0f) {
				return nullptr;
			}
			auto* actor = RE::TESForm::LookupByID<RE::Actor>(a_living.graspTargetId);
			if (!actor || actor->IsDead()) {
				a_living.graspLeft = 0.0f;
				a_living.graspTargetId = 0;
				a_living.graspSlotMask = 0;
				return nullptr;
			}
			return actor;
		}

		bool GraspLocked(RE::Actor* a_host, LivingSquid& a_living)
		{
			const auto& cfg = Cfg();
			if (!cfg.enabled || !a_host || a_living.graspLeft > 0.0f) {
				return false;
			}
			const float instCeil = OrgansCfg().catastropheAt + 0.25f;
			const float cost = BehaviorCost(TentacleBehavior::Grasp, a_living);
			if (AetherCfg().enabled && a_living.aether < cost * 0.50f) {
				return false;
			}

			auto* target = AcquireGraspTarget(a_host);
			if (!target) {
				return false;
			}

			const int want = std::clamp(cfg.graspTentacles, 2, a_living.tentacleCount);
			std::uint32_t mask = 0;
			int           used = 0;
			HullMaterial  mat = HullMaterial::RiftTar;
			Corruption    corr = Corruption::None;
			for (int i = 0; i < a_living.tentacleCount && used < want; ++i) {
				auto& tent = a_living.tentacles[static_cast<std::size_t>(i)];
				if (tent.health < 0.15f || tent.cooldown > 0.0f) {
					continue;
				}
				mask |= (1u << static_cast<std::uint32_t>(i));
				if (used == 0) {
					mat = tent.material;
					corr = tent.corruption;
				}
				tent.load = std::min(1.0f, tent.load + 0.55f);
				tent.cooldown = cfg.tentacleCooldown * 1.35f;
				++used;
			}
			if (used < 2) {
				return false;
			}

			(void)SpendAether(a_living, cost, instCeil);
			a_living.graspLeft = cfg.graspDuration;
			a_living.graspTargetId = IdOf(target);
			a_living.graspSlotMask = mask;
			a_living.graspMaterial = mat;
			a_living.graspCorruption = corr;

			const auto pos = a_host->GetPosition();
			const auto dir = ForwardOf(a_host);
			const auto tpos = target->GetPosition();
			ARC::VisualFx::OverlayBurst(pos + dir * 50.0f, CatalogId(mat), 0.85f);
			for (int i = 0; i < a_living.tentacleCount; ++i) {
				if ((mask & (1u << static_cast<std::uint32_t>(i))) == 0) {
					continue;
				}
				const auto tip = pos + SlotOffset(i, dir);
				ARC::VisualFx::OverlayBurst(tip, CatalogId(a_living.tentacles[static_cast<std::size_t>(i)].material), 0.55f);
				ARC::VisualFx::OverlayBurst(tpos, CatalogId(mat), 0.40f);
			}

			// Dedicated pull — Drive impulses only, no Conduit tether modules.
			RE::NiPoint3 toTarget = tpos - pos;
			if (toTarget.Unitize() > 0.0f) {
				(void)ARC::Havok::Drive(a_host, toTarget * (cfg.beakPullImpulse * 0.45f));
				(void)ARC::Havok::Drive(target, toTarget * (-cfg.beakPullImpulse * 0.65f));
			}
			WoundActor(target, 8.0f * BeakDamageMul(mat, corr) * 0.15f);

			a_living.organs[static_cast<std::size_t>(OrganId::Vascular)].load =
				std::min(1.0f, a_living.organs[static_cast<std::size_t>(OrganId::Vascular)].load + 0.30f);
			a_living.organs[static_cast<std::size_t>(OrganId::Mantle)].load =
				std::min(1.0f, a_living.organs[static_cast<std::size_t>(OrganId::Mantle)].load + 0.20f);
			a_living.instability = std::min(instCeil, a_living.instability + 0.06f);
			ARC::Audio::Play("biometal_pulse", tpos, false);
			REX::INFO(
				"[VoidSquid] Grasp target={:#x} tentacles={} A={:.0f}",
				a_living.graspTargetId,
				used,
				a_living.aether);
			return true;
		}

		bool BeakLocked(RE::Actor* a_host, LivingSquid& a_living)
		{
			const auto& cfg = Cfg();
			if (!cfg.enabled || !a_host || a_living.beakCooldown > 0.0f) {
				return false;
			}
			if (a_living.graspLeft <= 0.0f || a_living.graspTargetId == 0) {
				return false;
			}
			if (a_living.instability > cfg.beakMaxInstability) {
				return false;
			}
			auto* target = ResolveGraspTarget(a_living);
			if (!target) {
				return false;
			}

			const float instCeil = OrgansCfg().catastropheAt + 0.25f;
			const float cost = BehaviorCost(TentacleBehavior::Beak, a_living);
			if (AetherCfg().enabled && a_living.aether < cost * 0.50f) {
				return false;
			}
			(void)SpendAether(a_living, cost, instCeil);

			const auto pos = a_host->GetPosition();
			const auto dir = ForwardOf(a_host);
			const auto tpos = target->GetPosition();
			const auto beakPos = pos + dir * 70.0f;
			const float dmgMul = BeakDamageMul(a_living.graspMaterial, a_living.graspCorruption);
			float damage = cfg.beakDamage * dmgMul;

			const auto mut = MutateOf(a_living.graspCorruption);
			if (mut.extraHexes > 0) {
				damage *= 1.0f + 0.12f * static_cast<float>(mut.extraHexes);
			}

			// Pull-in then snap — still no Conduit spell modules.
			RE::NiPoint3 toBeak = beakPos - tpos;
			if (toBeak.Unitize() > 0.0f) {
				(void)ARC::Havok::Drive(target, toBeak * cfg.beakPullImpulse);
				(void)ARC::Havok::Drive(a_host, toBeak * (-cfg.beakPullImpulse * 0.25f));
			}
			ARC::VisualFx::OverlayBurst(beakPos, CatalogId(a_living.graspMaterial), 1.15f);
			ARC::VisualFx::OverlayBurst(tpos, CatalogId(a_living.graspMaterial), 0.75f);
			if (mut.extraHexes > 0) {
				for (std::uint32_t i = 0; i < mut.extraHexes && i < 3u; ++i) {
					ARC::VisualFx::OverlayBurst(beakPos + dir * (30.0f * static_cast<float>(i + 1)), CatalogId(a_living.graspMaterial), 0.45f);
				}
			}
			WoundActor(target, damage);
			if (mut.parasitic) {
				HealHull(a_host, std::min(0.08f, damage * 0.0008f));
			}
			if (mut.voidPhase) {
				(void)ARC::Havok::Drive(a_host, dir * (OrgansCfg().thrustKick * 0.80f));
				a_living.hopCooldown = std::max(a_living.hopCooldown, 0.80f);
			}

			RE::NiPoint3 away = tpos - pos;
			if (away.Unitize() > 0.0f) {
				(void)ARC::Havok::Drive(target, away * (cfg.beakPullImpulse * 0.90f));
			}

			a_living.graspLeft = 0.0f;
			a_living.graspTargetId = 0;
			a_living.graspSlotMask = 0;
			a_living.beakCooldown = cfg.beakCooldown;
			a_living.organs[static_cast<std::size_t>(OrganId::Heart)].load =
				std::min(1.0f, a_living.organs[static_cast<std::size_t>(OrganId::Heart)].load + 0.40f);
			a_living.instability = std::min(instCeil, a_living.instability + 0.10f);
			ARC::Audio::Play("biometal_overload", beakPos, false);
			REX::INFO("[VoidSquid] BeakSnap dmg={:.1f} A={:.0f} I={:.2f}", damage, a_living.aether, a_living.instability);
			return true;
		}

		bool FireLocked(RE::Actor* a_host, LivingSquid& a_living, std::int32_t a_slot, TentacleBehavior a_behavior)
		{
			const auto& cfg = Cfg();
			if (!cfg.enabled || !a_host || a_behavior < TentacleBehavior::VoidLash ||
				a_behavior >= TentacleBehavior::Count) {
				return false;
			}
			if (a_behavior == TentacleBehavior::Grasp) {
				return GraspLocked(a_host, a_living);
			}
			if (a_behavior == TentacleBehavior::Beak) {
				return BeakLocked(a_host, a_living);
			}

			const int slot = PickSlot(a_living, a_slot);
			if (slot < 0) {
				return false;
			}
			auto& tent = a_living.tentacles[static_cast<std::size_t>(slot)];
			const float instCeil = OrgansCfg().catastropheAt + 0.25f;
			const float cost = BehaviorCost(a_behavior, a_living);
			if (AetherCfg().enabled && a_living.aether < cost * 0.50f) {
				return false;
			}
			(void)SpendAether(a_living, cost, instCeil);

			const auto pos = a_host->GetPosition();
			const auto dir = ForwardOf(a_host);
			const auto tip = pos + SlotOffset(slot, dir);
			const auto mat = CatalogId(tent.material);
			const auto mut = MutateOf(tent.corruption);

			bool ok = false;
			switch (a_behavior) {
			case TentacleBehavior::VoidLash: {
				ARC::VisualFx::OverlayBurst(tip, mat, 0.55f + tent.health * 0.35f);
				const float kick = OrgansCfg().thrustKick * 0.55f * cfg.jetMul * tent.health;
				ok = ARC::Havok::Drive(a_host, dir * kick);
				if (auto* prey = AcquireGraspTarget(a_host)) {
					WoundActor(prey, 12.0f * BeakDamageMul(tent.material, tent.corruption) * 0.20f);
					ok = true;
				}
				if (mut.extraHexes > 0) {
					ARC::VisualFx::OverlayBurst(tip + dir * 60.0f, mat, 0.35f);
				}
				break;
			}
			case TentacleBehavior::PhaseWhip: {
				const float kick = std::max(OrgansCfg().thrustKick * 1.4f, 42.0f) * cfg.jetMul;
				ok = ARC::Havok::Drive(a_host, dir * kick);
				a_living.hopCooldown = std::max(a_living.hopCooldown, 1.2f);
				ARC::VisualFx::OverlayBurst(tip, CatalogId(HullMaterial::RiftTar), 0.80f);
				ARC::VisualFx::OverlayBurst(pos + dir * 120.0f, CatalogId(HullMaterial::RiftTar), 0.50f);
				ARC::Audio::Play("biometal_hop", tip, false);
				ok = true;
				break;
			}
			case TentacleBehavior::RiftPulse: {
				ARC::VisualFx::OverlayBurst(pos, CatalogId(HullMaterial::RiftTar), 0.95f);
				for (int i = 0; i < a_living.tentacleCount; ++i) {
					const auto p = pos + SlotOffset(i, dir);
					ARC::VisualFx::OverlayBurst(p, mat, 0.40f);
				}
				ok = true;
				a_living.instability = std::min(instCeil, a_living.instability + 0.08f);
				break;
			}
			case TentacleBehavior::ArcaneGrab: {
				// Single-tip bind pulse (not HostOfChains). Prefer full Grasp for capture.
				ARC::VisualFx::OverlayBurst(tip, CatalogId(HullMaterial::ArcaneGel), 0.70f);
				if (auto* prey = AcquireGraspTarget(a_host)) {
					RE::NiPoint3 toPrey = prey->GetPosition() - tip;
					if (toPrey.Unitize() > 0.0f) {
						(void)ARC::Havok::Drive(prey, toPrey * (-cfg.beakPullImpulse * 0.40f));
					}
					WoundActor(prey, 6.0f);
					ok = true;
				}
				break;
			}
			case TentacleBehavior::SpellChannel: {
				ARC::VisualFx::OverlayBurst(tip, mat, 0.65f);
				a_living.organs[static_cast<std::size_t>(OrganId::Mantle)].load =
					std::min(1.0f, a_living.organs[static_cast<std::size_t>(OrganId::Mantle)].load + 0.35f);
				ok = true;
				break;
			}
			default:
				break;
			}

			tent.load = std::min(1.0f, tent.load + 0.40f);
			tent.cooldown = cfg.tentacleCooldown * (mut.cooldownMul > 0.0f ? mut.cooldownMul : 1.0f);
			a_living.organs[static_cast<std::size_t>(OrganId::Vascular)].load =
				std::min(1.0f, a_living.organs[static_cast<std::size_t>(OrganId::Vascular)].load + 0.22f);
			a_living.organs[static_cast<std::size_t>(OrganId::Mantle)].load =
				std::min(1.0f, a_living.organs[static_cast<std::size_t>(OrganId::Mantle)].load + 0.15f);
			if (mut.voidPhase) {
				a_living.instability = std::min(instCeil, a_living.instability + 0.04f);
			}
			REX::INFO(
				"[VoidSquid] {} slot={} ok={} A={:.0f} I={:.2f}",
				BehaviorName(a_behavior),
				slot,
				ok,
				a_living.aether,
				a_living.instability);
			return ok;
		}

		void TickHost(RE::TESObjectREFR* a_ref, LivingSquid& a_host, float a_dt)
		{
			const auto& organs = OrgansCfg();
			const auto& aetherCfg = AetherCfg();
			const float instCeil = organs.catastropheAt + 0.25f;

			for (auto& o : a_host.organs) {
				o.cooldown = std::max(0.0f, o.cooldown - a_dt);
				o.load = std::max(0.0f, o.load - a_dt * 0.22f);
				o.health = std::clamp(o.health, 0.05f, 1.0f);
			}
			for (int i = 0; i < a_host.tentacleCount; ++i) {
				auto& t = a_host.tentacles[static_cast<std::size_t>(i)];
				t.cooldown = std::max(0.0f, t.cooldown - a_dt);
				t.load = std::max(0.0f, t.load - a_dt * 0.28f);
				t.health = std::clamp(t.health, 0.0f, 1.0f);
			}
			if (a_host.hopCooldown > 0.0f) {
				a_host.hopCooldown = std::max(0.0f, a_host.hopCooldown - a_dt);
			}
			if (a_host.beakCooldown > 0.0f) {
				a_host.beakCooldown = std::max(0.0f, a_host.beakCooldown - a_dt);
			}
			if (a_host.graspLeft > 0.0f) {
				a_host.graspLeft = std::max(0.0f, a_host.graspLeft - a_dt);
				if (auto* hostActor = a_ref->As<RE::Actor>()) {
					if (auto* prey = ResolveGraspTarget(a_host)) {
						const auto& cfg = Cfg();
						const auto  hpos = hostActor->GetPosition();
						const auto  tpos = prey->GetPosition();
						RE::NiPoint3 toPrey = tpos - hpos;
						if (toPrey.Unitize() > 0.0f) {
							(void)ARC::Havok::Drive(hostActor, toPrey * (cfg.beakPullImpulse * 0.12f * a_dt * 60.0f));
							(void)ARC::Havok::Drive(prey, toPrey * (-cfg.beakPullImpulse * 0.18f * a_dt * 60.0f));
						}
						if (std::fmod(a_host.graspLeft, 0.45f) < a_dt) {
							ARC::VisualFx::OverlayBurst(tpos, CatalogId(a_host.graspMaterial), 0.30f);
						}
					}
				}
				if (a_host.graspLeft <= 0.0f) {
					a_host.graspTargetId = 0;
					a_host.graspSlotMask = 0;
				}
			}

			const float meshH = a_host.organs[static_cast<std::size_t>(OrganId::Mesh)].health;
			const float lerp = 1.0f - std::exp(-organs.meshLerp * meshH * a_dt);
			a_host.pressure += (a_host.pressureTarget - a_host.pressure) * lerp;
			a_host.pressure = std::clamp(a_host.pressure, 0.05f, 1.0f);

			SyncAether(a_host);
			if (aetherCfg.enabled) {
				a_host.aether = std::min(a_host.aetherMax, a_host.aether + RegenOf(a_host) * a_dt);
				const float fill = Aether::Fill(a_host.aether, a_host.aetherMax);
				if (fill < aetherCfg.curveLowUntil) {
					a_host.instability = std::min(
						instCeil,
						a_host.instability + aetherCfg.overdriveInstability * a_dt);
				}
			}

			const float hull = HullPercentOf(a_ref);
			if (hull < a_host.lastHull - 0.002f) {
				const float taken = a_host.lastHull - hull;
				a_host.instability = std::min(instCeil, a_host.instability + taken * organs.damageInstability);
				if (aetherCfg.enabled) {
					a_host.aether = std::min(
						a_host.aetherMax,
						a_host.aether + Aether::Absorb(taken, a_host.aetherMax, aetherCfg));
				}
			}
			a_host.lastHull = hull;

			a_host.pulsePhase += PulseHzOf(a_host) * a_dt;
			bool beat = false;
			if (a_host.pulsePhase >= 1.0f) {
				a_host.pulsePhase -= std::floor(a_host.pulsePhase);
				beat = true;
			}
			if (beat) {
				const auto& glands = a_host.organs[static_cast<std::size_t>(OrganId::Glands)];
				const auto  gProf = ProfileOf(glands.material);
				const float fill = Aether::Fill(a_host.aether, a_host.aetherMax);
				const bool dry = aetherCfg.enabled && fill < aetherCfg.repairSkipBelow;
				if (!dry && glands.health > 0.20f) {
					if (aetherCfg.enabled) {
						(void)SpendAether(
							a_host,
							Aether::ThrustCost(Aether::SpendKind::Repair, 1.0f, 0.0f, aetherCfg),
							instCeil);
					}
					const float regen = organs.regenPerPulse * glands.health * gProf.regen;
					HealHull(a_ref, regen);
					for (auto& o : a_host.organs) {
						o.health = std::min(1.0f, o.health + organs.organRegenPerPulse * glands.health * gProf.regen);
					}
					for (int i = 0; i < a_host.tentacleCount; ++i) {
						auto& t = a_host.tentacles[static_cast<std::size_t>(i)];
						t.health = std::min(1.0f, t.health + organs.organRegenPerPulse * glands.health * gProf.regen * 0.85f);
					}
					a_host.instability = std::max(
						0.0f,
						a_host.instability - organs.instabilityRepairPerPulse * glands.health * gProf.regen);
				}
			}

			a_host.instability = std::max(0.0f, a_host.instability - organs.instabilityDecay * a_dt);
		}

		[[nodiscard]] fs::path SavePath()
		{
			fs::path local;
			if (char* buf = nullptr; _dupenv_s(&buf, nullptr, "LOCALAPPDATA") == 0 && buf) {
				local = fs::path(buf);
				std::free(buf);
			}
			if (!local.empty()) {
				return local / "MadScience" / "Saves" / "voidsquid.json";
			}
			return fs::temp_directory_path() / "MadScience" / "voidsquid.json";
		}

		nlohmann::json ToJson(const LivingSquid& a_host)
		{
			nlohmann::json organs = nlohmann::json::array();
			for (std::size_t i = 0; i < kOrganCount; ++i) {
				const auto& o = a_host.organs[i];
				organs.push_back({
					{ "id", i },
					{ "material", HullMaterialName(o.material) },
					{ "corruption", CorruptionName(o.corruption) },
					{ "health", o.health },
				});
			}
			nlohmann::json tentacles = nlohmann::json::array();
			for (int i = 0; i < a_host.tentacleCount; ++i) {
				const auto& t = a_host.tentacles[static_cast<std::size_t>(i)];
				tentacles.push_back({
					{ "id", i },
					{ "material", HullMaterialName(t.material) },
					{ "corruption", CorruptionName(t.corruption) },
					{ "health", t.health },
				});
			}
			return {
				{ "instability", a_host.instability },
				{ "pressure", a_host.pressure },
				{ "aether", a_host.aether },
				{ "aetherMax", a_host.aetherMax },
				{ "tentacleCount", a_host.tentacleCount },
				{ "organs", std::move(organs) },
				{ "tentacles", std::move(tentacles) },
			};
		}

		void FromJson(LivingSquid& a_host, const nlohmann::json& a_json)
		{
			a_host.instability = a_json.value("instability", a_host.instability);
			a_host.pressure = a_json.value("pressure", a_host.pressure);
			a_host.pressureTarget = a_host.pressure;
			SyncAether(a_host);
			a_host.aether = std::clamp(a_json.value("aether", a_host.aetherMax), 0.0f, a_host.aetherMax);
			a_host.tentacleCount = std::clamp(
				a_json.value("tentacleCount", a_host.tentacleCount),
				1,
				static_cast<int>(kTentacleHardCap));
			if (a_json.contains("organs") && a_json["organs"].is_array()) {
				for (const auto& row : a_json["organs"]) {
					const auto idx = row.value("id", 99u);
					if (idx >= kOrganCount) {
						continue;
					}
					auto& o = a_host.organs[idx];
					o.material = ParseHullMaterial(row.value("material", "rift_tar"));
					o.corruption = ParseCorruption(row.value("corruption", "None"));
					o.health = std::clamp(row.value("health", 1.0f), 0.05f, 1.0f);
				}
			}
			if (a_json.contains("tentacles") && a_json["tentacles"].is_array()) {
				for (const auto& row : a_json["tentacles"]) {
					const auto idx = row.value("id", 99);
					if (idx < 0 || idx >= static_cast<int>(kTentacleHardCap)) {
						continue;
					}
					auto& t = a_host.tentacles[static_cast<std::size_t>(idx)];
					t.material = ParseHullMaterial(row.value("material", "rift_tar"));
					t.corruption = ParseCorruption(row.value("corruption", "None"));
					t.health = std::clamp(row.value("health", 1.0f), 0.0f, 1.0f);
				}
			}
		}

		[[nodiscard]] RE::Actor* AsActor(RE::TESObjectREFR* a_ref)
		{
			return a_ref ? a_ref->As<RE::Actor>() : nullptr;
		}
	}

	std::string_view BehaviorName(TentacleBehavior a_behavior) noexcept
	{
		switch (a_behavior) {
		case TentacleBehavior::VoidLash:
			return "VoidLash";
		case TentacleBehavior::PhaseWhip:
			return "PhaseWhip";
		case TentacleBehavior::RiftPulse:
			return "RiftPulse";
		case TentacleBehavior::ArcaneGrab:
			return "ArcaneGrab";
		case TentacleBehavior::SpellChannel:
			return "SpellChannel";
		case TentacleBehavior::Grasp:
			return "Grasp";
		case TentacleBehavior::Beak:
			return "Beak";
		default:
			return "Unknown";
		}
	}

	bool LooksLike(RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return false;
		}
		const auto& cfg = Cfg();
		if (!cfg.keyword.empty()) {
			if (auto* keyword = SFCF::Forms::ByEditorID<RE::BGSKeyword>(cfg.keyword)) {
				if (a_ref->HasKeyword(keyword)) {
					return true;
				}
			}
		}
		return EditorHas(a_ref, "VoidSquid") || EditorHas(a_ref, "BiometalVoidSquid");
	}

	void Install()
	{
		if (g_tickInstalled) {
			return;
		}
		g_tickInstalled = true;

		SFCF::RefrSidecar::RegisterInvalidate([]() {
			std::scoped_lock lock(g_mutex);
			for (auto& [id, host] : g_hosts) {
				(void)id;
				host.ref.Reset();
			}
		});
		SFCF::RefrSidecar::RegisterRebind([]() {
			std::scoped_lock lock(g_mutex);
			for (auto& [id, host] : g_hosts) {
				host.ref.Bind(id);
			}
		});

		if (!SFCF::MainThread::Available()) {
			REX::WARN("[VoidSquid] no SFSE task interface; tick will not run.");
			return;
		}
		SFCF::MainThread::PostPermanent([]() {
			using clock = std::chrono::steady_clock;
			static auto last = clock::now();
			const auto  now = clock::now();
			const float elapsed = std::chrono::duration<float>(now - last).count();
			last = now;
			if (elapsed <= 0.0f || elapsed > 0.25f) {
				return;
			}
			Update(std::clamp(elapsed, 1.0f / 240.0f, 1.0f / 20.0f));
		}, "TASK ShipWeaponPowers VoidSquid");
		REX::INFO("[VoidSquid] runtime tick installed.");
	}

	void Update(float a_seconds)
	{
		if (a_seconds <= 0.0f || !Cfg().enabled) {
			return;
		}

		if (CMT::IsMounted()) {
			if (auto* mount = CMT::CurrentMount()) {
				(void)Bind(mount, false);
			}
		}
		if (auto* player = RE::PlayerCharacter::GetSingleton()) {
			if (auto* target = ARC::Targeting::CombatTarget(player)) {
				if (LooksLike(target)) {
					(void)Bind(target, false);
				}
			}
		}

		std::scoped_lock lock(g_mutex);
		for (auto& [id, living] : g_hosts) {
			(void)id;
			if (auto* refr = living.ref.Get()) {
				TickHost(refr, living, a_seconds);
			}
		}
	}

	void Clear()
	{
		std::scoped_lock lock(g_mutex);
		g_hosts.clear();
	}

	void Flush()
	{
		std::scoped_lock lock(g_mutex);
		nlohmann::json root = nlohmann::json::object();
		nlohmann::json hosts = nlohmann::json::object();
		for (const auto& [id, living] : g_hosts) {
			hosts[std::format("{:08X}", id)] = ToJson(living);
		}
		root["hosts"] = std::move(hosts);
		const auto path = SavePath();
		std::error_code ec;
		fs::create_directories(path.parent_path(), ec);
		std::ofstream out(path);
		if (!out) {
			REX::WARN("[VoidSquid] could not write {}", path.string());
			return;
		}
		out << root.dump(2);
	}

	void Restore()
	{
		const auto path = SavePath();
		std::error_code ec;
		if (!fs::is_regular_file(path, ec)) {
			return;
		}
		std::ifstream in(path);
		if (!in) {
			return;
		}
		nlohmann::json root;
		try {
			in >> root;
		} catch (...) {
			REX::WARN("[VoidSquid] failed to parse {}", path.string());
			return;
		}
		if (!root.contains("hosts") || !root["hosts"].is_object()) {
			return;
		}
		std::scoped_lock lock(g_mutex);
		for (auto& [key, value] : root["hosts"].items()) {
			std::uint32_t id = 0;
			try {
				id = static_cast<std::uint32_t>(std::stoul(key, nullptr, 16));
			} catch (...) {
				continue;
			}
			if (id == 0) {
				continue;
			}
			LivingSquid living{};
			Seed(living);
			FromJson(living, value);
			living.ref.Bind(id);
			g_hosts.insert_or_assign(id, std::move(living));
		}
		REX::INFO("[VoidSquid] restored {} host(s)", g_hosts.size());
	}

	bool Bind(RE::Actor* a_host, bool a_force)
	{
		if (!Cfg().enabled || !a_host) {
			return false;
		}
		std::scoped_lock lock(g_mutex);
		return EnsureLocked(a_host, a_force) != nullptr;
	}

	Snapshot Get(RE::TESObjectREFR* a_host)
	{
		Snapshot snap{};
		std::scoped_lock lock(g_mutex);
		auto* actor = AsActor(a_host);
		auto* living = actor ? EnsureLocked(actor, false) : nullptr;
		if (!living) {
			return snap;
		}
		snap.instability = living->instability;
		snap.pressure = living->pressure;
		snap.aether = living->aether;
		snap.aetherMax = living->aetherMax;
		snap.aetherRegen = RegenOf(*living);
		snap.pulse = living->pulsePhase;
		snap.pulseHz = PulseHzOf(*living);
		snap.graspLeft = living->graspLeft;
		snap.beakCooldown = living->beakCooldown;
		snap.graspActive = living->graspLeft > 0.0f && living->graspTargetId != 0;
		snap.tentacleCount = living->tentacleCount;
		snap.organs = living->organs;
		snap.tentacles = living->tentacles;
		return snap;
	}

	float GetAether(RE::TESObjectREFR* a_host)
	{
		return Get(a_host).aether;
	}

	float GetInstability(RE::TESObjectREFR* a_host)
	{
		return Get(a_host).instability;
	}

	int GetTentacleCount(RE::TESObjectREFR* a_host)
	{
		return Get(a_host).tentacleCount;
	}

	float GetTentacleHealth(RE::TESObjectREFR* a_host, std::int32_t a_slot)
	{
		const auto snap = Get(a_host);
		if (a_slot < 0 || a_slot >= snap.tentacleCount) {
			return 0.0f;
		}
		return snap.tentacles[static_cast<std::size_t>(a_slot)].health;
	}

	float GetTentacleCooldown(RE::TESObjectREFR* a_host, std::int32_t a_slot)
	{
		const auto snap = Get(a_host);
		if (a_slot < 0 || a_slot >= snap.tentacleCount) {
			return 0.0f;
		}
		return snap.tentacles[static_cast<std::size_t>(a_slot)].cooldown;
	}

	std::string Describe(RE::TESObjectREFR* a_host)
	{
		const auto snap = Get(a_host);
		if (snap.tentacleCount <= 0 && snap.aetherMax <= 0.0f) {
			return {};
		}
		const auto grasp = snap.graspActive ? std::format(" GRASP={:.1f}s", snap.graspLeft) : std::string{};
		const auto beak = snap.beakCooldown > 0.0f ? std::format(" BEAK_CD={:.1f}", snap.beakCooldown) : std::string{};
		return std::format(
			"VoidSquid A={:.0f}/{:.0f} ({:+.1f}/s) I={:.0f}% P={:.0f}% tentacles={} pulse={:.2f}Hz{}{}",
			snap.aether,
			snap.aetherMax,
			snap.aetherRegen,
			snap.instability * 100.0f,
			snap.pressure * 100.0f,
			snap.tentacleCount,
			snap.pulseHz,
			grasp,
			beak);
	}

	std::string DescribeTentacle(RE::TESObjectREFR* a_host, std::int32_t a_slot)
	{
		const auto snap = Get(a_host);
		if (a_slot < 0 || a_slot >= snap.tentacleCount) {
			return "Unknown";
		}
		const auto& t = snap.tentacles[static_cast<std::size_t>(a_slot)];
		return std::format(
			"Tentacle{} {} {} hp={:.0f}% load={:.0f}% cd={:.1f}",
			a_slot,
			HullMaterialLabel(t.material),
			CorruptionName(t.corruption),
			t.health * 100.0f,
			t.load * 100.0f,
			t.cooldown);
	}

	bool SetTentacleMaterial(RE::TESObjectREFR* a_host, std::int32_t a_slot, HullMaterial a_mat)
	{
		std::scoped_lock lock(g_mutex);
		auto* actor = AsActor(a_host);
		auto* living = actor ? EnsureLocked(actor, true) : nullptr;
		if (!living || a_slot < 0 || a_slot >= living->tentacleCount) {
			return false;
		}
		living->tentacles[static_cast<std::size_t>(a_slot)].material = a_mat;
		return true;
	}

	bool SetLungPressure(RE::TESObjectREFR* a_host, float a_pressure)
	{
		std::scoped_lock lock(g_mutex);
		auto* actor = AsActor(a_host);
		auto* living = actor ? EnsureLocked(actor, true) : nullptr;
		if (!living) {
			return false;
		}
		living->pressureTarget = std::clamp(a_pressure, 0.05f, 1.0f);
		return true;
	}

	bool PerformTentacle(RE::TESObjectREFR* a_host, std::int32_t a_slot, TentacleBehavior a_behavior)
	{
		std::scoped_lock lock(g_mutex);
		auto* actor = AsActor(a_host);
		auto* living = actor ? EnsureLocked(actor, true) : nullptr;
		if (!living) {
			return false;
		}
		return FireLocked(actor, *living, a_slot, a_behavior);
	}

	bool PerformGrasp(RE::TESObjectREFR* a_host)
	{
		return PerformTentacle(a_host, -1, TentacleBehavior::Grasp);
	}

	bool PerformBeak(RE::TESObjectREFR* a_host)
	{
		return PerformTentacle(a_host, -1, TentacleBehavior::Beak);
	}

	bool HasGrasp(RE::TESObjectREFR* a_host)
	{
		return Get(a_host).graspActive;
	}

	float GetGraspLeft(RE::TESObjectREFR* a_host)
	{
		return Get(a_host).graspLeft;
	}
}
