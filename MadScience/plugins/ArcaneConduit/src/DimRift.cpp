#include "PassiveStats.h"
#include "RiftVisuals.h"
#include "RiftTransform.h"
#include "WorldRay.h"
#include "DimRift.h"
#include "SpellCraft.h"
#include "SpellForms.h"
#include "FieldContact.h"
#include "RiftAccretion.h"
#include "RiftDetonation.h"
#include "Muzzle.h"

#include "Anchorage.h"
#include "Audio.h"
#include "Config.h"
#include "MaterialCatalog.h"
#include "Construct.h"
#include "Essence.h"
#include "Field.h"
#include "GravityMatrix.h"
#include "EnergyLeach.h"
#include "Kinetics.h"
#include "ShadowVortex.h"
#include "Motion.h"
#include "Spirally.h"
#include "StaticMark.h"
#include "Travel.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VisualFx.h"
#include "VmBridge.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "Util/FormLookup.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ARC::DimRift
{
	namespace
	{
		enum class Mode : std::uint8_t
		{
			kSustained,
			kPulse,
			kLinked,
			kWell
		};

		struct Immune
		{
			RE::TESFormID id{ 0 };
			float         remaining{ 0.0f };
		};

		struct Mouth
		{
			bool intake{};
			float lifetime{};
			float age{};
			bool outlet{};
            bool tracked{};
            RE::NiPoint3 previousChest{};
			RiftAccretion accretion{};
            float growth{1.f};
            SpellForms::FieldContact horizon;
            int masteryRank{};
            float transitBonus{};
            float nextSlow{};
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			RE::NiPoint3               pos;
			RE::NiPoint3               axis{ 0.0f, 0.0f, 1.0f };
			float                      radius{ 300.0f };
			float                      depth{ 200.0f };
			float                      remaining{ 6.0f };
			float                      sinceTick{ 0.0f };
			float                      bandwidthLeft{ 40.0f };
			float                      gravity{ 1.6f };
			float                      timeScale{ 0.7f };
			float                      instability{ 0.0f };
			float                      pullMul{ 1.0f };
			float                      dmgMul{ 1.0f };
			float                      paintAcc{ 0.0f };
			std::uint32_t              pair{ 0 };
			std::uint32_t              loopSound{ 0 };
			std::uint32_t              siphons{ 0 };
			bool                       well{ false };
			bool                       fracture{ false };
			bool                       warned{ false };
			bool                       gravityLatch{ false };
			bool                       chainLatch{ false };
			bool                       shadowLatch{ false };
			bool                       voltLatch{ false };
			bool                       growthLatch{ false };
			bool                       seededChains{ false };
			Mode                       mode{ Mode::kSustained };
			Travel::Motion             travel{};
			Construct::Charge          charge{};
			std::vector<Immune>        immune;
		};

		struct Shard
		{
			RE::TESFormID     caster{ 0 };
			RE::TESFormID     spell{ 0 };
			RE::NiPoint3      pos;
			RE::NiPoint3      dir;
			float             mass{ 8.0f };
			float             speed{ 900.0f };
			float             remaining{ 1.6f };
			Travel::Motion    travel{};
			Construct::Charge charge{};
			Spirally::Helix   helix{};
		};

		std::vector<Mouth> g_mouths;
        struct Implosion {
            RE::NiPoint3 center, axis;
            float radius, age;
        };
        std::vector<Implosion> g_implosions;
		std::vector<Shard> g_shards;
		float              g_tickTravel{ 0.0f };
		RE::NiPoint3       g_lastImpact{};
		bool               g_hasImpact{ false };
		std::uint32_t      g_nextPair{ 1 };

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

		[[nodiscard]] Mode ModeOf(std::string_view a_hint, std::uint32_t a_mouths)
		{
			if (a_mouths >= 2 || ContainsI(a_hint, "Portal") || ContainsI(a_hint, "Link") ||
			    ContainsI(a_hint, "Pair") || ContainsI(a_hint, "Orbiting")) {
				return Mode::kLinked;
			}
			if (ContainsI(a_hint, "Pulse") || ContainsI(a_hint, "OnSnap") ||
			    ContainsI(a_hint, "Shard Burst")) {
				return Mode::kPulse;
			}
			if (ContainsI(a_hint, "Well") || ContainsI(a_hint, "Siphon") ||
			    ContainsI(a_hint, "Leach") || ContainsI(a_hint, "Pull")) {
				return Mode::kWell;
			}
			return Mode::kSustained;
		}

		[[nodiscard]] bool Inside(const Mouth& a_m, const RE::NiPoint3& a_pos)
		{
			const auto d = a_pos - a_m.pos;
			const float axial = (d.x * a_m.axis.x) + (d.y * a_m.axis.y) + (d.z * a_m.axis.z);
			if (std::abs(axial) > a_m.depth * 0.5f) {
				return false;
			}
			const auto radial = d - (a_m.axis * axial);
			return radial.SqrLength() <= (a_m.radius * a_m.radius);
		}

		[[nodiscard]] Mouth* FindMouth(const RE::NiPoint3& a_pos)
		{
			Mouth* best = nullptr;
			float  bestD = 1.0e12f;
			for (auto& m : g_mouths) {
				if (m.outlet || !Inside(m, a_pos)) {
					continue;
				}
				const float d = m.pos.GetDistance(a_pos);
				if (d < bestD) {
					bestD = d;
					best = &m;
				}
			}
			return best;
		}

		[[nodiscard]] Mouth* PairOf(const Mouth& a_m)
		{
			if (a_m.pair == 0) {
				return nullptr;
			}
			for (auto& other : g_mouths) {
				if (&other == &a_m) {
					continue;
				}
				if (other.pair == a_m.pair) {
					return &other;
				}
			}
			return nullptr;
		}

		[[nodiscard]] bool IsImmune(const Mouth& a_m, RE::TESFormID a_id)
		{
			return std::any_of(
				a_m.immune.begin(),
				a_m.immune.end(),
				[a_id](const Immune& a_e) { return a_e.id == a_id && a_e.remaining > 0.0f; });
		}

		void MakeImmune(Mouth& a_m, RE::TESFormID a_id, float a_seconds)
		{
			for (auto& e : a_m.immune) {
				if (e.id == a_id) {
					e.remaining = std::max(e.remaining, a_seconds);
					return;
				}
			}
			a_m.immune.push_back({ a_id, a_seconds });
		}

		[[nodiscard]] RE::TESFormID HazardFor(RE::SpellItem* a_spell)
		{
			return SpellForms::ProfileHazard(a_spell);
		}

		void Feed(Mouth& a_m, float a_energy)
		{
			if (a_energy <= 0.0f) {
				return;
			}
			const auto& cfg = Config::Get();
			++a_m.siphons;
			const float dim = 1.0f / (1.0f + (cfg.DimRiftLeachDiminish() * static_cast<float>(a_m.siphons)));
			const float taken = a_energy * dim;
			a_m.charge.potential += taken;
			a_m.instability += taken / std::max(1.0f, cfg.DimRiftEntropyCap());
		}

		void Remember(const RE::NiPoint3& a_pos)
		{
			g_lastImpact = a_pos;
			g_hasImpact = true;
		}

		void TagPayloads(
			Mouth&                             a_m,
			RE::SpellItem*                     a_spell,
			const std::vector<RE::SpellItem*>* a_payloads)
		{
			auto scan = [&](RE::SpellItem* a_item) {
				if (!a_item) {
					return;
				}
				if (a_item->HasKeywordString(Targeting::kGravityMatrixKeyword)) {
					a_m.gravityLatch = true;
				}
				if (Targeting::IsHostOfChainsSpell(a_item)) {
					a_m.chainLatch = true;
				}
				if (Targeting::IsShadowVortexSpell(a_item)) {
					a_m.shadowLatch = true;
				}
				if (Targeting::IsElectricOrbSpell(a_item) ||
				    Targeting::IsLightningOrbSpell(a_item)) {
					a_m.voltLatch = true;
				}
				if (Targeting::IsBurgeoningGrowthSpell(a_item)) {
					a_m.growthLatch = true;
				}
			};
			scan(a_spell);
			if (a_payloads) {
				for (auto* payload : *a_payloads) {
					scan(payload);
				}
			}
			if (a_m.charge.gravityMatrix) {
				a_m.gravityLatch = true;
			}
		}

		void ApplySynergy(Mouth& a_m)
		{
			if (a_m.gravityLatch || GravityMatrix::Active() || GravityMatrix::Armed()) {
				a_m.gravityLatch = true;
				switch (GravityMatrix::LiveMode()) {
				case GravityMatrix::Mode::Attract:
					a_m.gravity *= 1.45f;
					a_m.pullMul *= 1.35f;
					a_m.well = true;
					break;
				case GravityMatrix::Mode::Repel:
					a_m.gravity = -std::abs(a_m.gravity);
					a_m.pullMul *= 1.20f;
					break;
				case GravityMatrix::Mode::Nullify:
					a_m.gravity = 0.0f;
					a_m.timeScale *= 0.85f;
					break;
				case GravityMatrix::Mode::Spin:
					a_m.timeScale *= 1.15f;
					a_m.pullMul *= 1.10f;
					break;
				case GravityMatrix::Mode::Shear:
					a_m.depth *= 1.20f;
					a_m.pullMul *= 1.15f;
					break;
				}
			}
			if (a_m.chainLatch) {
				a_m.pullMul *= 1.25f;
			}
			if (a_m.shadowLatch) {
				a_m.pullMul *= 1.22f;
				a_m.timeScale *= 0.88f;
				a_m.well = true;
			}
			if (a_m.voltLatch) {
				a_m.timeScale *= 0.85f;
				a_m.dmgMul *= 1.25f;
			}
			if (a_m.growthLatch) {
				a_m.radius *= 1.12f;
				a_m.well = true;
			}
		}

		void LatchGravity(Mouth& a_m, RE::Actor* a_caster)
		{
			if (!a_m.gravityLatch || !a_caster) {
				return;
			}
			(void)GravityMatrix::OpenField(
				a_caster,
				a_m.pos,
				a_m.charge.arcane,
				a_m.charge.potential,
				GravityMatrix::Condition::Impact,
				a_m.charge.material,
				false,
				a_m.charge.gravityVolley);
			if (a_m.charge.energyLeach || EnergyLeach::Live()) {
				(void)EnergyLeach::HarvestAt(
					a_caster, a_m.pos, 0.0f, a_m.charge.arcane, &a_m.charge);
			}
		}

		void Paint(Mouth& a_m, float a_dt)
		{
			a_m.paintAcc += a_dt;
			const float cadence = a_m.warned ? 0.08f : 0.16f;
			if (a_m.paintAcc < cadence) {
				return;
			}
			a_m.paintAcc = 0.0f;
			auto dir = a_m.axis;
			if (dir.Unitize() <= 0.0f) {
				dir = { 0.0f, 0.0f, 1.0f };
			}
			const float spark = 4.0f + a_m.instability * 6.0f;
			VisualFx::Overlay(
				a_m.pos,
				dir,
				a_m.charge.material,
				static_cast<std::uint32_t>(spark),
				8.0f + a_m.bandwidthLeft * 0.02f,
				0.22f);
			if (a_m.warned) {
				VisualFx::OverlayBurst(a_m.pos, a_m.charge.material, 0.35f + a_m.instability * 0.40f);
			}
		}

		void ApplyPayloads(RE::Actor* a_caster, const Mouth& a_m, RE::Actor* a_victim)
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

		bool TransferActor(Mouth& a_from, Mouth& a_to, RE::Actor* a_victim, float a_mass)
		{
			const auto& cfg = Config::Get();
			if (a_from.bandwidthLeft < a_mass) {
				return false;
			}
			auto exit = a_to.pos + (a_to.axis * (a_to.depth * 0.55f + FromLegacyUnits(40.0f)));
            if (a_victim->IsPlayerRef()) {
                const RiftTransform::Basis from(a_from.axis), to(a_to.axis);
                const RE::NiPoint3 chest{0,0,1};
                exit += from.offset(a_victim->GetPosition() + chest - a_from.pos, to);
                if (!WorldRay::Ready() || WorldRay::CastFor(a_victim, a_to.pos, exit).hit) return false;
                const auto floor = WorldRay::CastFor(a_victim, exit, exit - chest*2.5f);
                if (!floor.hit || floor.normal.z < 0.65f ||
                    WorldRay::CastFor(a_victim, floor.point+chest*0.1f, floor.point+chest*2.f).hit) return false;
                exit = floor.point + chest*0.04f;
            }
			a_victim->SetPosition(exit, true);
			(void)Motion::Push(a_victim, a_to.axis * (FromLegacyUnits(cfg.DimRiftEjectSpeed()) * a_from.timeScale));
			a_from.bandwidthLeft -= a_mass;
			MakeImmune(a_from, a_victim->GetFormID(), cfg.DimRiftHitCooldown() * 2.0f);
			MakeImmune(a_to, a_victim->GetFormID(), cfg.DimRiftHitCooldown() * 2.0f);
			Remember(exit);
			if (a_from.spell) Triggers::RememberHit(exit);
			Audio::Play(a_from.intake ? "d2_rfc_eject" : "rift_transfer", exit, false);
			g_tickTravel += a_from.pos.GetDistance(exit);
			return true;
		}

		bool TransferPoint(Mouth& a_from, Mouth& a_to, RE::NiPoint3& a_pos, RE::NiPoint3& a_dir, float a_mass)
		{
			const auto& cfg = Config::Get();
			if (a_from.bandwidthLeft < a_mass) {
				return false;
			}
			const RiftTransform::Basis from(a_from.axis), to(a_to.axis);
            const auto lateral = from.offset(a_pos - a_from.pos, to);
            a_pos = a_to.pos + lateral + to.normal * (a_to.depth * 0.55f + FromLegacyUnits(24.0f));
            a_dir = from.rotate(a_dir, to);
			if (a_dir.Unitize() <= 0.0f) {
				a_dir = { 0.0f, 0.0f, 1.0f };
			}
			a_from.bandwidthLeft -= a_mass;
			Remember(a_pos);
			if (a_from.intake) a_from.accretion.Cross(false);
			Audio::Play(a_from.intake ? "d2_rfc_link" : "rift_transfer", a_pos, false);
			g_tickTravel += a_from.pos.GetDistance(a_to.pos);
			(void)cfg;
			return true;
		}

		void SpawnShards(Mouth& a_m, RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();
			const std::uint32_t n = std::max(1u, cfg.DimRiftShards());
			const float share = (a_m.charge.potential + 40.0f) / static_cast<float>(n);
			for (std::uint32_t i = 0; i < n; ++i) {
				const float ang = 6.2831853f * static_cast<float>(i) / static_cast<float>(n);
				Shard s;
				s.caster = a_m.caster;
				s.spell = a_m.spell;
				s.pos = a_m.pos;
				s.dir = { std::cos(ang), std::sin(ang), 0.18f };
				(void)s.dir.Unitize();
				s.mass = 8.0f;
				s.speed = cfg.DimRiftShardSpeed();
				s.remaining = cfg.DimRiftShardLife();
				s.travel = a_m.travel;
				s.charge = Construct::Make(share, s.mass);
				if (s.travel.spirally) {
					s.charge.spirally = true;
					Spirally::Begin(s.helix, s.pos, s.dir, ang);
				}
				g_shards.push_back(std::move(s));
			}
			(void)a_caster;
			Audio::Play("rift_shard", a_m.pos, false);
		}

		void CollapseMouth(Mouth& a_m, RE::Actor* a_caster)
		{
			Audio::Release(a_m.loopSound);
			const auto& cfg = Config::Get();
			const float leftover = a_m.charge.potential;
			if (a_m.spell) {
				Construct::Dump(a_caster, a_m.pos, a_m.charge.arcane * 0.45f, leftover);
			} else {
				// Preserve the impact material without sampling a later cast's modifiers.
				auto charge = a_m.charge;
				charge.arcane *= 0.45f;
				Construct::Burst(a_caster, a_m.pos, charge);
			}
			if (auto* spell = a_m.spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_m.spell) : nullptr) {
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
					cfg.DimRiftCraterDuration());
			}
			if (a_m.fracture) {
				SpawnShards(a_m, a_caster);
			}
			VisualFx::OverlayBurst(a_m.pos, a_m.charge.material, 0.90f + (a_m.fracture ? 0.35f : 0.0f));
			Audio::Play("rift_collapse", a_m.pos, false);
			Remember(a_m.pos);
			if (a_m.spell) {
				Triggers::ReportImpact();
				Triggers::RememberHit(a_m.pos);
			}
			a_m.remaining = 0.0f;
			a_m.charge = {};
		}

		void TickMouth(Mouth& a_m, float a_seconds)
		{
			auto* caster = a_m.caster ? RE::TESForm::LookupByID<RE::Actor>(a_m.caster) : nullptr;
			if (!caster) {
				a_m.remaining = 0.0f;
				return;
			}
			const auto& cfg = Config::Get();

			for (auto& e : a_m.immune) {
				e.remaining -= a_seconds;
			}
			a_m.bandwidthLeft = std::min(
				cfg.DimRiftBandwidth(),
				a_m.bandwidthLeft + (cfg.DimRiftBandwidth() * a_seconds));
			a_m.sinceTick += a_seconds;
			a_m.remaining -= a_seconds;
			a_m.age += a_seconds;
			auto* partner = (a_m.mode == Mode::kLinked) ? PairOf(a_m) : nullptr;
			if (a_m.intake && partner) {
				a_m.accretion.Tick(a_seconds);
                if (cfg.DimRiftTransfersCaster() && caster->IsPlayerRef() && !caster->IsDead()) {
                    const auto chest = caster->GetPosition() + RE::NiPoint3{0,0,1} - a_m.pos;
                    const RiftTransform::Basis frame(a_m.axis);
                    if (a_m.tracked && partner->remaining > 0.f && a_m.remaining > 0.f &&
                        !IsImmune(a_m, a_m.caster) && chest.GetDistance(a_m.previousChest) < 3.f &&
                        frame.crosses(a_m.previousChest,chest,a_m.radius*0.44f*0.53f)) {
                        (void)TransferActor(a_m,*partner,caster,std::min(80.f,cfg.DimRiftBandwidth()));
                    }
                    a_m.previousChest = chest;
                    a_m.tracked = true;
                } else {
                    a_m.tracked = false;
                }
				if (a_m.remaining <= 0.0f && partner->remaining > 0.0f) {
					const float extra = a_m.accretion.Extend()*a_m.growth;
					a_m.remaining += extra;
					partner->remaining += extra;
				}
			}
			Audio::Move(a_m.loopSound, a_m.pos);
			if (a_m.intake || a_m.outlet) {
                RiftVisuals::Add(a_m.intake ? RiftVisuals::Kind::Intake : RiftVisuals::Kind::Outlet,
                    a_m.pos, a_m.radius * 0.44f, a_m.age, a_m.remaining, a_m.axis);
            }
            Paint(a_m, a_seconds);

			if (a_m.chainLatch && !a_m.seededChains) {
				a_m.seededChains = true;
				Triggers::RememberHit(a_m.pos);
			}

			if (a_m.well && cfg.DimRiftLeachRate() > 0.0f) {
				const float slice = cfg.DimRiftLeachRate() * a_seconds;
				const float taken = Construct::ConsumePotential(slice);
				Feed(a_m, taken);
			}

			if (!a_m.warned && a_m.instability >= cfg.DimRiftWarnThreshold()) {
				a_m.warned = true;
				Audio::Play("rift_warn", a_m.pos, false);
			}
			if (a_m.instability >= 1.0f) {
				a_m.fracture = true;
				CollapseMouth(a_m, caster);
				return;
			}

			const float tick = cfg.DimRiftTickInterval() / std::max(0.15f, a_m.timeScale);
			const bool  pay = a_m.sinceTick >= tick;
			if (pay) {
				a_m.sinceTick = 0.0f;
			}

			// A white hole only ejects. The outer accretion band pulls
			// hostiles but never expands the damage or transfer volume.
			const float reach = a_m.intake && partner ? a_m.radius+(a_m.accretion.Reach(a_m.radius)-a_m.radius)*a_m.growth : a_m.radius;
			const auto nearby = Targeting::ActorsNearPoint(
				caster,
				a_m.pos,
				reach + FromLegacyUnits(40.0f),
				cfg.DimRiftHurtsCaster() ? nullptr : caster);

			for (auto* actor : nearby) {
				if (!actor || actor->IsDead() || IsImmune(a_m, actor->GetFormID())) {
					continue;
				}
				if (a_m.outlet) break;
				const bool inside = Inside(a_m, actor->GetPosition());
				if (!inside && (reach <= a_m.radius || actor->GetPosition().GetDistance(a_m.pos) > reach)) {
					continue;
				}
				const bool isCaster = actor == caster;
				const bool hostile = caster->IsHostileToActor(actor) || actor->IsHostileToActor(caster);
				const bool friendly = caster->IsPlayerRef() &&
				                      actor->boolFlags.all(RE::Actor::BOOL_FLAGS::kIsCommandedActor);

				if (a_m.intake && (isCaster || friendly || !hostile)) continue;
				if (hostile && a_m.intake && a_m.horizon.Bound() && a_m.age>=a_m.nextSlow) {
                    a_m.horizon.Rearm(actor->GetFormID());
                    a_m.horizon.Apply(caster,actor);
                }
                float gScale = a_m.gravity;
				if (a_m.well) {
					gScale *= cfg.DimRiftWellGravityMult();
				}
				RE::NiPoint3 pull = a_m.pos - actor->GetPosition();
				if (gScale < 0.0f) {
					pull = pull * -1.0f;
					pull.z += FromLegacyUnits(40.0f);
				} else {
					pull.z -= FromLegacyUnits(20.0f) * (gScale - 1.0f);
				}
				if (pull.Unitize() > 0.0f) {
					float pullMul = a_m.pullMul;
					if (!a_m.shadowLatch && ShadowVortex::Count() > 0) {
						pullMul *= 1.22f;
					}
					const float force = cfg.DimRiftPull() * std::abs(gScale) * a_m.timeScale * pullMul;
					(void)Motion::Push(actor, pull * force);
				}

				if (!inside) continue;
				if (partner && !isCaster &&
				    (cfg.DimRiftTransfersCaster() || !isCaster) &&
				    (!friendly || cfg.DimRiftTriggersOnFriendly())) {
					if (!isCaster || cfg.DimRiftTransfersCaster()) {
						const float toll = a_m.intake ? std::min(80.0f, cfg.DimRiftBandwidth()) : 80.0f;
						if (toll > 0.0f && TransferActor(a_m, *partner, actor, toll)) {
							if (a_m.intake) {
                                a_m.accretion.Cross(true);
                                if (hostile) {
                                    // A successful transit bypasses the normal damage tick.
                                    // Resolve the outgoing bonuses once at the exit.
                                    const float extra=partner->transitBonus;
                                    if (extra>0)
                                        Kinetics::ApplyDamage(actor,std::min(cfg.DimRiftMaxDamage(),
                                            18.f*cfg.DimRiftEnergyToDamage()*extra*Passive::Vulnerability(actor)));
                                    Passive::MarkTarget(actor,a_m.masteryRank);
                                }
                            }
							if (hostile && a_m.spell) {
								Triggers::ReportImpact();
							}
							continue;
						}
					}
				}

				if (!pay) {
					continue;
				}
				float dmgScale = 1.0f;
				if (friendly) {
					dmgScale = cfg.DimRiftFriendlyDamage();
				} else if (isCaster) {
					dmgScale = cfg.DimRiftCasterDamage();
				} else if (!hostile) {
					dmgScale = cfg.DimRiftNeutralDamage();
				}
				const float energy = a_m.charge.potential * 0.08f + 18.0f;
				const float damage = std::min(
					energy * cfg.DimRiftEnergyToDamage() * dmgScale * a_m.dmgMul,
					cfg.DimRiftMaxDamage() * dmgScale * a_m.dmgMul);
				if (damage > 0.5f) {
					Kinetics::ApplyDamage(actor, damage*Passive::Vulnerability(actor));
				}
				if (hostile) {
					if (a_m.voltLatch) {
						StaticMark::Mark(actor);
					}
					ApplyPayloads(caster, a_m, actor);
					if (a_m.spell) {
						Triggers::ReportImpact();
						Triggers::RememberHit(actor->GetPosition());
					}
					Kinetics::Track(actor, caster);
				}
				MakeImmune(a_m, actor->GetFormID(), cfg.DimRiftHitCooldown());
			}
            if (a_m.horizon.Bound() && a_m.age>=a_m.nextSlow) a_m.nextSlow=a_m.age+.8f;

			if (cfg.DimRiftEssencePerSecond() > 0.0f) {
				(void)Essence::Spend(caster, cfg.DimRiftEssencePerSecond() * a_seconds);
			}

			if (a_m.remaining <= 0.0f) {
				CollapseMouth(a_m, caster);
			}
		}

		void TickShard(Shard& a_s, float a_seconds)
		{
			auto* caster = a_s.caster ? RE::TESForm::LookupByID<RE::Actor>(a_s.caster) : nullptr;
			Travel::Overlay(
				caster,
				a_s.pos,
				a_s.dir,
				a_seconds,
				a_s.mass,
				40.0f,
				&a_s.charge.arcane,
				a_s.helix,
				a_s.charge.wild,
				false,
				a_s.travel);
			if (a_s.charge.spirally) {
				(void)Spirally::Tick(
					caster,
					a_s.pos,
					a_s.dir,
					a_s.speed,
					a_seconds,
					a_s.helix,
					&a_s.charge.arcane,
					a_s.mass,
					a_s.charge.wild);
			} else {
				a_s.pos = a_s.pos + (a_s.dir * (a_s.speed * a_seconds));
			}
			a_s.remaining -= a_seconds;
			g_tickTravel += a_s.speed * a_seconds;
			if (!caster) {
				return;
			}
			const auto& cfg = Config::Get();
			const auto nearby = Targeting::ActorsNearPoint(caster, a_s.pos, 48.0f, caster);
			for (auto* actor : nearby) {
				if (!actor || actor->IsDead() || actor == caster) {
					continue;
				}
				if (!actor->IsHostileToActor(caster)) {
					continue;
				}
				const float ke = 0.5f * a_s.mass * a_s.speed * a_s.speed;
				Kinetics::ApplyDamage(actor, std::min(ke * 0.0004f, cfg.DimRiftMaxDamage() * 0.35f));
				Triggers::ReportImpact();
				Remember(a_s.pos);
				a_s.remaining = 0.0f;
				Audio::Play("rift_shard", a_s.pos, false);
				break;
			}
		}

		[[nodiscard]] RE::NiPoint3 AimFrom(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto aim = target->GetPosition();
				aim.z += FromLegacyUnits(80.0f);
				auto dir = aim - a_origin;
				if (dir.Unitize() > 0.0f) {
					return dir;
				}
			}
			return { 0.0f, 1.0f, 0.0f };
		}
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		std::string_view                   a_hint,
		const RE::NiPoint3*                a_origin)
	{
		if (!a_caster || !a_spell) {
			return false;
		}
		const auto& cfg = Config::Get();
		if (!cfg.DimRiftEnabled()) {
			return false;
		}

		if (g_mouths.size() >= cfg.DimRiftMaxLive()) {
			if (cfg.Verbose()) {
				REX::DEBUG("[DimRift] mouth cap reached; cast refused.");
			}
			return false;
		}

		const std::uint32_t room = static_cast<std::uint32_t>(cfg.DimRiftMaxLive() - g_mouths.size());
		const auto traits = SpellForms::TraitsFor(a_spell);
		const auto component = SpellForms::TuningFor(a_spell, 'Z').variant;
		const bool impact = traits.tuning.projectileImpact;
		if (impact && (!a_origin || (component != "RiftPair" && component != "DimRift"))) return false;
        const bool pairedComponent = component == "RiftPair" || component == "RiftCollapse";
        if (pairedComponent) a_hint = {};  // Recipe names cannot activate extra modifiers.
        const std::uint32_t want = std::min(pairedComponent ? 2u : std::max(1u, a_projectiles), room);

		const bool riftPair = pairedComponent || ContainsI(a_hint, "+Singularity Chain");
		if (riftPair && want < 2) return false;
		const auto mode = ModeOf(a_hint, want);
		const bool fracture = ContainsI(a_hint, "Overload") || ContainsI(a_hint, "Shatter") ||
		                      ContainsI(a_hint, "Collapse") || ContainsI(a_hint, "Fracture");
		const bool well = mode == Mode::kWell || ContainsI(a_hint, "Siphon") ||
		                  ContainsI(a_hint, "Leach");

		auto origin = a_caster->GetPosition();
		origin.z += FromLegacyUnits(cfg.DimRiftLaunchHeight());
		origin = Muzzle::From(a_caster, origin);
		const auto muzzle = origin;
		if (a_origin) {
			origin = *a_origin;
		} else if (auto* target = Targeting::CombatTarget(a_caster)) {
			origin = target->GetPosition();
			origin.z += riftPair ? 1.25f : FromLegacyUnits(40.0f);
		}
		auto heading = AimFrom(a_caster, origin);

		const std::uint32_t pair = (mode == Mode::kLinked && want >= 2) ? g_nextPair++ : 0;
		float duration = cfg.DimRiftDuration();
		if (mode == Mode::kPulse) {
			duration = cfg.DimRiftPulseDuration();
		} else if (const float form = cfg.FormLifeSeconds(a_spell); form > 0.0f) {
			duration = form;
		}
		duration = std::clamp(duration * SpellForms::TuningFor(a_spell, 'Z').secondary, 0.30f, 12.0f);

		const bool accrete = riftPair && want == 2;
		if (accrete) {
			heading = origin - muzzle;
			if (heading.Unitize() < 1.0f) {
				const float yaw = a_caster->GetAngleZ(), pitch = a_caster->GetAngleX();
				heading = { std::sin(yaw) * std::cos(pitch), std::cos(yaw) * std::cos(pitch), -std::sin(pitch) };
				if (!impact) origin = muzzle + heading * (FromLegacyUnits(cfg.DimRiftRadius()) * 2.5f);
			}
		}
		for (std::uint32_t i = 0; i < want; ++i) {
			Mouth m;
			m.intake = accrete && i == 0;
			m.outlet = accrete && i == 1;
			m.caster = a_caster->GetFormID();
			m.spell = impact ? 0 : a_spell->GetFormID();  // Never fire the carrier through its own gate.
			if (a_payloads) {
				for (auto* payload : *a_payloads) {
					if (payload && payload != a_spell) {
						m.payloads.push_back(payload->GetFormID());
					}
				}
			}
			m.pos = origin;
			if (mode == Mode::kLinked && want >= 2 && i == 1) {
				m.pos = a_caster->GetPosition();
				m.pos.z += FromLegacyUnits(cfg.DimRiftLaunchHeight());
				m.pos = Muzzle::From(a_caster, m.pos);
                // Keep the white gate out of the first-person sight line until
                // independently aimed exits are available. Stop at solid geometry.
                if (accrete && WorldRay::Ready()) {
                    const RiftTransform::Basis frame(heading);
                    const auto side = m.pos + frame.right*2.25f + heading*2.8f;
                    if (!WorldRay::CastFor(a_caster,m.pos,side).hit) m.pos=side;
                }
			} else if (i > 0) {
				m.pos = m.pos + (heading * (FromLegacyUnits(cfg.DimRiftRadius()) * 1.6f * static_cast<float>(i)));
			}
			m.axis = heading;
			if (mode == Mode::kLinked && want >= 2 && i == 1) {
				auto back = origin - m.pos;
				if (back.Unitize() > 0.0f) {
					m.axis = back;
				}
			}
			m.radius = FromLegacyUnits(cfg.DimRiftRadius()) * SpellForms::TuningFor(a_spell, 'Z').extent;
			m.depth = FromLegacyUnits(cfg.DimRiftDepth());
			m.remaining = duration;
			m.lifetime = duration;
			m.bandwidthLeft = cfg.DimRiftBandwidth();
			m.gravity = cfg.DimRiftGravityScale();
			m.timeScale = cfg.DimRiftTimeScale();
			m.pair = pair;
			m.well = well;
			m.fracture = fracture;
			m.mode = mode;
			m.travel = Travel::ReadMotion(a_spell, a_payloads);
			if (impact) {
				// The current cast's modifier stack may belong to another spell.
				m.charge.arcane = traits.impactCost / static_cast<float>(want);
				m.charge.material = FLP::Catalog::Lookup(traits.impactMaterial).value_or(0u);
				m.charge.durability = m.charge.maxDurability = std::max(1.f,
					m.charge.arcane * cfg.ConstructDurabilityPerEssence() + 40.f * cfg.ConstructDurabilityPerMass());
			} else {
				m.charge = Construct::Make(Construct::LastCost() / static_cast<float>(want), 40.0f);
			}
			if (m.travel.spirally) {
				m.charge.spirally = true;
			}
			TagPayloads(m, a_spell, a_payloads);
			ApplySynergy(m);
            const auto mask=traits.passives;
            m.masteryRank=Passive::Rank(a_caster,mask,Passive::RiftMastery);
            float lens=std::min(1.5f,.03f*Passive::Rank(a_caster,mask,Passive::Lens));
            m.radius*=1.f+lens;
            const auto multiplier=Passive::Mastery(a_caster,mask)*(m.intake || !lens ? 1.f : 1.2f+lens);
            m.transitBonus=std::max(0.f,multiplier-1.f);
            m.dmgMul*=multiplier;
            m.growth+=std::min(2.f,.05f*Passive::Rank(a_caster,mask,Passive::Accretion));
            if (int rank=Passive::Rank(a_caster,mask,Passive::Horizon))
                m.horizon.Reaction("Arc_MGEF_Slow",Passive::Slow(rank),1);
			m.loopSound = (i == 0) ? Audio::Play("rift_loop", m.pos, true) : 0;
			LatchGravity(m, a_caster);
			g_mouths.push_back(std::move(m));
		}

		if (const auto hazard = HazardFor(a_spell)) {
			if (accrete || impact) {
				(void)VmBridge::PlaceHazardAt(hazard, a_caster, origin);
			} else if (auto* target = Targeting::CombatTarget(a_caster)) {
				(void)VmBridge::PlaceHazard(hazard, target);
			} else {
				(void)VmBridge::PlaceHazardAt(hazard, a_caster, g_mouths.empty() ? a_caster->GetPosition() : g_mouths.back().pos);
			}
		}
		if (!impact) Construct::Spawn(a_caster, duration);
		Audio::Play(accrete ? "d2_rfc_seed" : "rift_open", origin, false);
		VisualFx::OverlayBurst(origin, impact ? FLP::Catalog::Lookup(traits.impactMaterial).value_or(0u) : Construct::LastMaterial(), 0.85f);
		Remember(origin);

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[DimRift] {} mouth(s) from '{}' mode {} for {:.1f}s.",
				want,
				a_spell->GetFullName(),
				static_cast<int>(mode),
				duration);
		}
		return true;
	}

	bool IntakeContact(RE::Actor* caster, const RE::NiPoint3& from, const RE::NiPoint3& to, RE::NiPoint3& contact)
	{
		if (!caster) return false;
		for (const auto& m : g_mouths) {
			if (!RiftDetonation::Owned(m.caster, caster->GetFormID(), m.intake, m.remaining) || !m.pair) continue;
			const auto axial = [&](const RE::NiPoint3& point) {
				auto d = point - m.pos;
				return d.x * m.axis.x + d.y * m.axis.y + d.z * m.axis.z;
			};
			const float t = RiftDetonation::PlaneFraction(axial(from), axial(to));
			if (!Inside(m, to) && (t < 0 || !Inside(m, from + (to - from) * t))) return false;
			contact = m.pos;
			return true;
		}
		return false;
	}

	bool DetonateOrOpen(RE::Actor* caster, const RE::NiPoint3& strike, RE::SpellItem* component)
    {
        if (!caster || !Config::Get().DimRiftEnabled()) return false;
        if (DetonateOwned(caster,component ? Passive::Mastery(caster,SpellForms::TraitsFor(component).passives) : 1.f)) return true;
        // Older impact chains can still seed a pair. Direct Collapse never seeds.
        auto* form = component ? component : SFCF::Forms::ByEditorID<RE::SpellItem>("Arc_Spell_DimensionalRift");
        return form && Fire(caster, form, 2, nullptr, component ? "" : "Dimensional Rift +Singularity Chain", &strike);
    }

    bool DetonateOwned(RE::Actor* caster,float mastery)
    {
		if (!caster || !Config::Get().DimRiftEnabled()) return false;
		const auto owner = caster->GetFormID();
		const auto it = std::find_if(g_mouths.begin(), g_mouths.end(), [&](const Mouth& m) {
			return RiftDetonation::Owned(m.caster, owner, m.intake, m.remaining) && m.pair != 0;
		});
		if (it == g_mouths.end()) return false;

		// Consume exactly one owned pair. Neither the outlet nor other rifts
		// get a second explosion through the normal expiration path.
		const auto pair = it->pair;
		const auto center = it->pos;
		const float radius = it->radius;
		const auto material = it->charge.material;
		const float power = RiftDetonation::Power(it->age, it->lifetime);
        if (g_implosions.size() < 8)
            g_implosions.push_back({center,it->axis,radius*0.55f,0.f});
        REX::INFO("[DimRift] consumed owned pair {} at {:.2f} power",pair,power);
		std::erase_if(g_mouths, [&](Mouth& m) {
			if (m.caster != owner || m.pair != pair) return false;
			Audio::Release(m.loopSound);
			return true;
		});
		Remember(center);
		VisualFx::OverlayBurst(center, material, 0.8f + power);
		Audio::Play("d2_vdm_void_collapse", center, false);
		// One Vacuum Collapse magnitude budget per hostile at the intake.
		for (auto* victim : Targeting::ActorsNearPoint(caster, center, radius, caster)) {
			if (!victim || victim == caster || victim->IsDead() ||
			    victim->boolFlags.all(RE::Actor::BOOL_FLAGS::kIsCommandedActor) ||
			    !(caster->IsHostileToActor(victim) || victim->IsHostileToActor(caster))) continue;
			Kinetics::ApplyDamage(victim, std::min(28.0f * power * mastery * Passive::Vulnerability(victim), Config::Get().DimRiftMaxDamage()));
		}
		return true;
	}

	bool Warp(
		RE::NiPoint3& a_pos,
		RE::NiPoint3& a_dir,
		float&        a_speed,
		float         a_mass,
		float         a_seconds)
	{
		bool relocated = false;
		auto* mouth = FindMouth(a_pos);
		if (mouth && a_seconds > 0.0f) {
			const auto& cfg = Config::Get();
			a_speed *= mouth->timeScale;
			a_speed *= std::exp(-cfg.DimRiftDrag() * a_seconds);

			RE::NiPoint3 vel = a_dir * a_speed;
			vel.z -= cfg.MotionGravity() * (mouth->gravity - 1.0f) * a_seconds;
			if (mouth->well) {
				auto pull = mouth->pos - a_pos;
				if (pull.Unitize() > 0.0f) {
					vel = vel + (pull * (cfg.DimRiftPull() * a_seconds * 12.0f));
				}
			}
			a_speed = vel.Length();
			if (a_speed > 0.01f) {
				a_dir = vel * (1.0f / a_speed);
			}
			Feed(*mouth, 0.5f * a_mass * a_speed * a_speed * cfg.DimRiftLeachRate() * a_seconds * 0.000001f);

			if (mouth->mode == Mode::kLinked && !mouth->outlet) {
				if (auto* partner = PairOf(*mouth)) {
					if (TransferPoint(*mouth, *partner, a_pos, a_dir, std::max(1.0f, a_mass))) {
						relocated = true;
					}
				}
			}
		}
		if (Anchorage::EdgeWarp(a_pos, a_dir, a_speed, a_seconds)) {
			relocated = true;
		} else {
			Anchorage::TeethWarp(a_pos, a_dir, a_speed, a_seconds);
		}
		return relocated;
	}

	bool PrimaryPos(RE::NiPoint3& a_out)
	{
		if (g_mouths.empty()) {
			return false;
		}
		a_out = g_mouths.front().pos;
		return true;
	}

	bool LastImpact(RE::NiPoint3& a_out)
	{
		if (!g_hasImpact) {
			return false;
		}
		a_out = g_lastImpact;
		return true;
	}

	void Update(float a_seconds)
	{
		if (a_seconds <= 0.0f) {
			return;
		}
		g_tickTravel = 0.0f;
        for (auto& burst : g_implosions) {
            burst.age += a_seconds;
            constexpr float duration = 1.4f;
            const float left = duration - burst.age;
            RiftVisuals::Add(RiftVisuals::Kind::Collapse,burst.center,
                burst.radius*(0.25f+0.75f*left/duration),burst.age,left,burst.axis);
        }
        std::erase_if(g_implosions, [](const Implosion& burst){ return burst.age >= 1.4f; });
        bool nearOutlet=false;
        for (auto& m : g_mouths) {
            TickMouth(m, a_seconds);
            if (m.outlet && m.caster==0x14 && m.remaining>0 && m.horizon.Bound()) {
                auto* player=RE::TESForm::LookupByID<RE::Actor>(m.caster);
                if (player && !player->IsDead() && player->GetPosition().GetDistance(m.pos)<=4.f)
                    nearOutlet=true;
            }
        }
        if (nearOutlet!=Passive::outlet.load()) Passive::RefreshNative(nearOutlet);
		g_mouths.erase(
			std::remove_if(
				g_mouths.begin(),
				g_mouths.end(),
				[](const Mouth& a_m) { return a_m.remaining <= 0.0f; }),
			g_mouths.end());
		for (auto& s : g_shards) {
			TickShard(s, a_seconds);
		}
		g_shards.erase(
			std::remove_if(
				g_shards.begin(),
				g_shards.end(),
				[](const Shard& a_s) { return a_s.remaining <= 0.0f; }),
			g_shards.end());
	}

	std::size_t Count()
	{
		return g_mouths.size() + g_shards.size();
	}

	float TotalPotential()
	{
		float total = 0.0f;
		for (const auto& m : g_mouths) {
			total += m.charge.potential;
		}
		for (const auto& s : g_shards) {
			total += s.charge.potential;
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
		for (auto& m : g_mouths) {
			taken += m.charge.potential * frac;
			m.charge.potential *= (1.0f - frac);
		}
		for (auto& s : g_shards) {
			taken += s.charge.potential * frac;
			s.charge.potential *= (1.0f - frac);
		}
		return taken;
	}

	float ConsumeTravel()
	{
		const float travelled = g_tickTravel;
		g_tickTravel = 0.0f;
		return travelled;
	}

	void Collapse(RE::Actor* keepOwner)
    {
        auto* player = Essence::PlayerActor();
        const auto owner = keepOwner ? keepOwner->GetFormID() : 0;
        std::erase_if(g_mouths, [&](Mouth& m) {
            if (owner && m.caster == owner && m.pair && (m.intake || m.outlet) && m.remaining > 0.f)
                return false;
            CollapseMouth(m,player);
            return true;
        });
        g_implosions.clear();
		g_shards.clear();
	}

	void Clear()
	{
        if (Passive::outlet.load()) Passive::RefreshNative(false);
		for (auto& m : g_mouths) {
			Audio::Release(m.loopSound);
		}
		g_mouths.clear();
        g_implosions.clear();
		g_shards.clear();
		g_tickTravel = 0.0f;
		g_hasImpact = false;
	}
}
