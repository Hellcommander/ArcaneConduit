#include "MagneticTwister.h"
#include "FieldContact.h"
#include "FieldImpact.h"
#include "MaterialCatalog.h"
#include "SpellForms.h"

#include "ArcPath.h"
#include "Audio.h"
#include "BurgeoningGrowth.h"
#include "Config.h"
#include "Construct.h"
#include "DevouringChaos.h"
#include "DimRift.h"
#include "EnergyLeach.h"
#include "Essence.h"
#include "GravityMatrix.h"
#include "Havok.h"
#include "HostOfChains.h"
#include "Kinetics.h"
#include "LobbingGrenade.h"
#include "MaterialFx.h"
#include "Motion.h"
#include "Overheat.h"
#include "Targeting.h"
#include "Triggers.h"
#include "Twining.h"
#include "VisualFx.h"
#include "Wildmagic.h"

#include "EmitQueue.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ARC::MagneticTwister
{
	namespace
	{
		constexpr float kTwoPi = 6.28318530718f;
		constexpr float kDegToRad = 0.01745329252f;
		constexpr float kChest = 1.15f;  // metres

		enum class Mode : std::uint8_t
		{
			kField,
			kSweep,
			kOrbit
		};

		struct Immune
		{
			RE::TESFormID id{ 0 };
			float         remaining{ 0.0f };
		};

		struct MagnetTag
		{
			float stacks{ 0.0f };
			float life{ 0.0f };
			float ripCd{ 0.0f };
		};

		struct PendingHang
		{
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> extras;
			std::uint32_t              projectiles{ 1 };
			std::string                hint;
			float                      life{ 8.0f };
		};

		struct Twister
		{
			SpellForms::FieldContact contact;
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			RE::TESFormID              host{ 0 };
			std::vector<RE::TESFormID> payloads;
			Mode                       mode{ Mode::kSweep };
			RE::NiPoint3               pos;
			RE::NiPoint3               center;
			RE::NiPoint3               dir{ 0.0f, 1.0f, 0.0f };
			float                      radius{ 6.0f };  // metres
			float                      coreR{ 1.5f };
			float                      radiusCap{ 6.0f };
			float                      pull{ 1.5f };
			float                      torque{ 18.0f };
			float                      lift{ 4.0f };
			float                      rotRad{ 2.094f };
			float                      shearDps{ 22.0f };
			float                      affinity{ 1.25f };
			float                      harvestRate{ 6.0f };
			float                      harvestInst{ 0.35f };
			float                      magLife{ 4.0f };
			float                      pulseMul{ 1.4f };
			float                      orbitR{ 3.0f };  // metres
			float                      sweepR{ 2.0f };
			float                      phase{ 0.0f };
			float                      polarity{ 1.0f };
			float                      polarityAcc{ 0.0f };
			float                      life{ 8.0f };
			float                      age{ 0.0f };
			float                      paintAcc{ 0.0f };
			float                      potential{ 0.0f };
			std::uint32_t              loopSound{ 0 };
			std::uint32_t              material{ 0 };
			bool                       twin{ false };
			bool                       chaosTagged{ false };
			bool                       orbitTagged{ false };
			bool                       growthTagged{ false };
			bool                       hostTagged{ false };
			bool                       riftTagged{ false };
			bool                       universal{ false };
			bool                       collapsed{ false };
			Construct::Charge          charge{};
			std::unordered_map<RE::TESFormID, MagnetTag> tagged;
			std::vector<Immune>        immune;
		};

		std::vector<Twister>     g_live;
		std::vector<PendingHang> g_hangs;
		RE::NiPoint3             g_lastImpact{};
		bool                     g_haveImpact{ false };

		[[nodiscard]] bool ContainsI(std::string_view a_hay, std::string_view a_needle)
		{
			if (a_needle.empty() || a_hay.size() < a_needle.size()) {
				return false;
			}
			auto fold = [](unsigned char a_c) {
				return static_cast<char>(std::tolower(a_c));
			};
			for (std::size_t i = 0; i + a_needle.size() <= a_hay.size(); ++i) {
				bool hit = true;
				for (std::size_t j = 0; j < a_needle.size(); ++j) {
					if (fold(static_cast<unsigned char>(a_hay[i + j])) !=
					    fold(static_cast<unsigned char>(a_needle[j]))) {
						hit = false;
						break;
					}
				}
				if (hit) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] bool Enabled()
		{
			return Config::Get().MagneticTwisterEnabled();
		}

		[[nodiscard]] float SignedNoise(float a_t, float a_seed)
		{
			return std::sin(a_t * 1.73f + a_seed) * std::cos(a_t * 0.91f + a_seed * 0.31f);
		}

		[[nodiscard]] std::string FoldEdid(RE::TESForm* a_form)
		{
			if (!a_form) {
				return {};
			}
			const auto* edid = a_form->GetFormEditorID();
			if (!edid || !edid[0]) {
				return {};
			}
			std::string out{ edid };
			for (auto& c : out) {
				c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			}
			return out;
		}

		[[nodiscard]] bool ActorHasKeyword(RE::Actor* a_actor, const char* a_kw)
		{
			if (!a_actor || !a_kw) {
				return false;
			}
			return a_actor->race && a_actor->race->HasKeywordString(a_kw);
		}

		[[nodiscard]] bool IsMetallic(RE::Actor* a_actor)
		{
			if (!a_actor) {
				return false;
			}
			if (ActorHasKeyword(a_actor, "ActorTypeRobot") ||
			    ActorHasKeyword(a_actor, "ActorTypeTurret")) {
				return true;
			}
			const auto race = FoldEdid(a_actor->race);
			const auto npc = FoldEdid(a_actor->GetNPC());
			const auto hay = race + " " + npc;
			return ContainsI(hay, "robot") || ContainsI(hay, "turret") ||
			       ContainsI(hay, "mech") || ContainsI(hay, "drone") ||
			       ContainsI(hay, "synth") || ContainsI(hay, "automaton");
		}

		// Loose world items the field can grab: weapons and ammo always; misc
		// clutter, armour and movable statics when their EDID reads as metal. Actors go through IsMetallic instead.
		[[nodiscard]] bool IsLooseMetal(RE::TESObjectREFR* a_ref, bool a_universal)
		{
			if (!a_ref || a_ref->As<RE::Actor>() || a_ref->IsDisabled() || a_ref->IsDeleted()) {
				return false;
			}
			auto* base = a_ref->GetBaseObject().get();
			if (!base) {
				return false;
			}
			const auto edid = FoldEdid(base);
			if (edid.starts_with("arc_") || ContainsI(edid, "marker")) {
				return false;
			}
			if (base->Is<RE::TESObjectWEAP>() || base->Is<RE::TESAmmo>()) {
				return true;
			}
			if (!base->Is<RE::TESObjectMISC>() && !base->Is<RE::TESObjectARMO>() &&
			    !base->Is<RE::BGSMovableStatic>()) {
				return false;
			}
			if (a_universal) {
				return true;
			}
			const auto& hay = edid;
			static constexpr std::string_view kMetal[] = {
				"metal", "steel", "iron", "alloy", "aluminum", "titanium", "tungsten",
				"copper", "nickel", "cobalt", "beryllium", "wrench", "pipe",
				"bolt", "gear", "toolbox", "scrap", "wire", "canister", "drum",
				"magnet", "battery", "component", "ingot"
			};
			for (const auto word : kMetal) {
				if (ContainsI(hay, word)) {
					return true;
				}
			}
			return false;
		}

		// Drags loose metal items around the field: inward pull plus spin,
		// lifted in the core. a_burst > 0 instead flings them outward once
		// (collapse pulse). Sets body velocity directly via Havok::Drive.
		void SweepLooseMetal(
			const RE::NiPoint3& a_center,
			float               a_radius,
			float               a_coreR,
			float               a_pullU,
			float               a_spinU,
			float               a_liftU,
			float               a_polarity,
			float               a_affinity,
			bool                a_universal,
			RE::TESObjectCELL*  a_cell,
			float               a_burst = 0.0f)
		{
			const auto cap = Config::Get().MagneticTwisterMaxLooseMetal();
			if (!a_cell || cap == 0 || a_radius <= 0.0f) {
				return;
			}
			std::uint32_t moved = 0;
			a_cell->ForEachReferenceInRange(
				RE::NiPoint3A(a_center.x, a_center.y, a_center.z),
				a_radius,
				[&](const RE::NiPointer<RE::TESObjectREFR>& a_ref) {
					if (moved >= cap) {
						return RE::BSContainer::ForEachResult::kStop;
					}
					auto* ref = a_ref.get();
					if (!IsLooseMetal(ref, a_universal) || !Havok::HasBody(ref)) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					auto delta = ref->GetPosition() - a_center;
					float r = delta.Length();
					if (r < 0.015f) {
						delta = { 0.0f, 0.0f, 1.0f };
						r = 0.015f;
					} else {
						delta /= r;
					}
					const float lin = std::clamp(1.0f - (r / a_radius), 0.10f, 1.0f);
					RE::NiPoint3 vel{};
					if (a_burst > 0.0f) {
						vel = delta * (a_burst * lin * a_affinity);
						vel.z += a_burst * 0.25f * lin;
					} else {
						const auto inward = delta * (-a_polarity);
						auto tangent = RE::NiPoint3{ -inward.y, inward.x, 0.0f };
						if (tangent.Unitize() <= 0.0f) {
							tangent = { 0.0f, 1.0f, 0.0f };
						}
						const float core = r <= a_coreR ? 1.0f : lin;
						vel = inward * (a_pullU * core * a_affinity) +
						      tangent * (a_spinU * core * a_affinity * 3.0f);
						if (r <= a_coreR) {
							vel.z += a_liftU * a_affinity * 0.35f;
						}
					}
					if (Havok::Drive(ref, vel)) {
						++moved;
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
		}

		[[nodiscard]] RE::NiPoint3 Facing(RE::Actor* a_caster)
		{
			if (!a_caster) {
				return { 0.0f, 1.0f, 0.0f };
			}
			const float yaw = a_caster->GetAngleZ();
			const float pitch = a_caster->GetAngleX();
			const float flat = std::cos(pitch);
			RE::NiPoint3 dir{ std::sin(yaw) * flat, std::cos(yaw) * flat, -std::sin(pitch) };
			if (dir.Unitize() <= 0.0f) {
				return { 0.0f, 1.0f, 0.0f };
			}
			return dir;
		}

		[[nodiscard]] RE::NiPoint3 ChestOf(RE::Actor* a_actor)
		{
			auto p = a_actor->GetPosition();
			p.z += kChest;
			return p;
		}

		[[nodiscard]] RE::NiPoint3 SpawnOrigin(
			RE::Actor*          a_caster,
			const RE::NiPoint3* a_given,
			float               a_reach)
		{
			if (a_given) {
				auto p = *a_given;
				p.z += 0.17f;
				return p;
			}
			const float reach = std::max(a_reach, 2.0f);
			if (auto* prey = Targeting::CombatTarget(a_caster)) {
				if (prey->GetPosition().GetDistance(a_caster->GetPosition()) <= reach) {
					return ChestOf(prey);
				}
			}
			if (auto* prey = Targeting::NearestHostile(a_caster, reach)) {
				return ChestOf(prey);
			}
			RE::NiPoint3 hit;
			if (Triggers::LastHit(hit) &&
			    hit.GetDistance(a_caster->GetPosition()) <= reach) {
				hit.z += 0.17f;
				return hit;
			}
			auto p = a_caster->GetPosition();
			p.z += kChest;
			return p + (Facing(a_caster) * std::min(reach, 4.0f));
		}

		[[nodiscard]] Mode ParseMode(std::string_view a_text, std::string_view a_hint, bool a_orbitTag)
		{
			if (ContainsI(a_hint, "orbit") || a_orbitTag) {
				return Mode::kOrbit;
			}
			if (ContainsI(a_hint, "field") || ContainsI(a_hint, "stationary") ||
			    ContainsI(a_hint, "anchor")) {
				return Mode::kField;
			}
			if (ContainsI(a_hint, "sweep") || ContainsI(a_hint, "devil") ||
			    ContainsI(a_hint, "moving")) {
				return Mode::kSweep;
			}
			std::string mode{ a_text };
			for (auto& c : mode) {
				c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			}
			if (mode == "orbit") {
				return Mode::kOrbit;
			}
			if (mode == "field") {
				return Mode::kField;
			}
			return Mode::kSweep;
		}

		void Remember(const RE::NiPoint3& a_pos)
		{
			g_lastImpact = a_pos;
			g_haveImpact = true;
		}

		void StopLoop(Twister& a_t)
		{
			if (a_t.loopSound) {
				Audio::Release(a_t.loopSound);
				a_t.loopSound = 0;
			}
		}

		[[nodiscard]] bool IsImmune(const Twister& a_t, RE::TESFormID a_id)
		{
			for (const auto& entry : a_t.immune) {
				if (entry.id == a_id && entry.remaining > 0.0f) {
					return true;
				}
			}
			return false;
		}

		void MakeImmune(Twister& a_t, RE::TESFormID a_id, float a_seconds)
		{
			for (auto& entry : a_t.immune) {
				if (entry.id == a_id) {
					entry.remaining = std::max(entry.remaining, a_seconds);
					return;
				}
			}
			a_t.immune.push_back({ a_id, a_seconds });
		}

		[[nodiscard]] std::size_t MagnetizedCount(const Twister& a_t)
		{
			std::size_t n = 0;
			for (const auto& [_, tag] : a_t.tagged) {
				if (tag.life > 0.0f) {
					++n;
				}
			}
			return n;
		}

		void TagMagnetized(Twister& a_t, RE::Actor* a_victim, float a_dt)
		{
			if (!a_victim) {
				return;
			}
			const auto id = a_victim->GetFormID();
			auto& tag = a_t.tagged[id];
			const bool fresh = tag.life <= 0.0f;
			if (fresh && MagnetizedCount(a_t) >= Config::Get().MagneticTwisterMaxMagnetized()) {
				return;
			}
			tag.life = std::max(tag.life, a_t.magLife);
			tag.stacks = std::min(tag.stacks + a_dt * 2.0f, 6.0f);
			if (fresh && !a_t.contact.projectile) {
				Triggers::RememberHit(a_victim->GetPosition());
			}
		}

		void OnCollapse(Twister& a_t, RE::Actor* a_caster)
		{
			if (a_t.collapsed) {
				return;
			}
			a_t.collapsed = true;
			StopLoop(a_t);
			VisualFx::OverlayBurst(a_t.pos, a_t.material, 0.85f);
			Audio::Play("field_burst", a_t.pos, false);

			const auto& cfg = Config::Get();
			const float pulseR = a_t.radius * a_t.pulseMul;
			const float pulseU = a_t.pull * a_t.pulseMul;
			if (a_caster) {
				const auto nearby = Targeting::ActorsNearPoint(
					a_caster,
					a_t.pos,
					pulseR,
					cfg.MagneticTwisterHurtsCaster() ? nullptr : a_caster);
				for (auto* victim : nearby) {
					if (!victim || victim->IsDead()) {
						continue;
					}
					auto delta = victim->GetPosition() - a_t.pos;
					float r = delta.Length();
					if (r < 0.015f) {
						continue;
					}
					delta /= r;
					const float lin = std::clamp(1.0f - (r / pulseR), 0.15f, 1.0f);
					const bool metal = a_t.universal || IsMetallic(victim);
					const float aff = metal ? a_t.affinity : 0.35f;
					(void)Motion::Push(victim, delta * (-pulseU * lin * aff));
					if (metal && (victim->IsHostileToActor(a_caster) || cfg.MagneticTwisterHurtsFriendly())) {
						const float dmg = std::min(
							a_t.shearDps * 0.55f * lin * aff,
							cfg.MagneticTwisterMaxDamage());
						if (dmg > 0.05f) {
							Kinetics::ApplyDamage(victim, dmg);
							MaterialFx::Wound(victim, dmg * 0.70f, a_t.material);
						}
					}
				}
				SweepLooseMetal(
					a_t.pos, pulseR, a_t.coreR, 0.0f, 0.0f, 0.0f,
					a_t.polarity, a_t.affinity, a_t.universal, a_caster->parentCell,
					pulseU);
			}

			if (a_caster && (a_t.chaosTagged || (!a_t.contact.projectile && (DevouringChaos::Active() || DevouringChaos::Armed())))) {
				(void)DevouringChaos::OpenField(
					a_caster,
					a_t.pos,
					a_t.charge.arcane,
					a_t.potential,
					DevouringChaos::Condition::Break,
					a_t.material,
					false);
			}
			if (!a_t.contact.projectile) {
				Construct::Dump(a_caster, a_t.pos, a_t.charge.arcane, a_t.potential);
				Remember(a_t.pos);
				Triggers::ReportImpact();
				Triggers::RememberHit(a_t.pos);
			}
			a_t.life = 0.0f;
			a_t.potential = 0.0f;
			a_t.tagged.clear();
		}

		void TagPayloads(Twister& a_t, const std::vector<RE::SpellItem*>* a_payloads)
		{
			if (!a_payloads) {
				return;
			}
			for (auto* payload : *a_payloads) {
				if (!payload) {
					continue;
				}
				a_t.payloads.push_back(payload->GetFormID());
				if (payload->HasKeywordString(Targeting::kOrbitKeyword)) {
					a_t.orbitTagged = true;
				}
				if (payload->HasKeywordString(Targeting::kDevouringChaosKeyword) ||
				    payload->HasKeywordString(Targeting::kWildmagicKeyword)) {
					a_t.chaosTagged = true;
				}
				if (payload->HasKeywordString(Targeting::kTwiningKeyword)) {
					a_t.twin = true;
				}
				if (payload->HasKeywordString(Targeting::kEnergyLeachKeyword)) {
					a_t.charge.energyLeach = true;
				}
				if (payload->HasKeywordString(Targeting::kGroundburstKeyword)) {
					a_t.charge.groundburst = true;
				}
				if (Targeting::IsBurgeoningGrowthSpell(payload)) {
					a_t.growthTagged = true;
				}
				if (Targeting::IsHostOfChainsSpell(payload)) {
					a_t.hostTagged = true;
				}
				if (Targeting::IsDimRiftSpell(payload)) {
					a_t.riftTagged = true;
				}
			}
		}

		void TickField(Twister& a_t, RE::Actor* a_caster, float a_dt)
		{
			if (!a_caster || a_dt <= 0.0f) {
				return;
			}
			const auto& cfg = Config::Get();
			const float hitCd = cfg.MagneticTwisterHitCooldown();
			const float pullU = a_t.pull;
			const float spinU = a_t.torque * 0.12f;
			const float liftU = a_t.lift;

			a_t.phase += a_t.rotRad * a_dt;

			if (a_t.mode == Mode::kOrbit) {
				auto* host = a_t.host ? RE::TESForm::LookupByID<RE::Actor>(a_t.host) : a_caster;
				if (host) {
					a_t.center = ChestOf(host);
					a_t.pos = a_t.center + RE::NiPoint3{
						std::cos(a_t.phase) * a_t.orbitR,
						std::sin(a_t.phase) * a_t.orbitR,
						std::sin(a_t.phase * 0.5f) * 0.34f
					};
				}
			} else if (a_t.mode == Mode::kSweep) {
				const float ring = a_t.sweepR * (0.55f + 0.45f * (0.5f + 0.5f * std::sin(a_t.age * 0.85f)));
				a_t.pos = a_t.center + RE::NiPoint3{
					std::cos(a_t.phase) * ring,
					std::sin(a_t.phase) * ring,
					std::sin(a_t.phase * 1.7f) * 0.26f
				};
			}

			if (a_t.twin) {
				a_t.pos = a_t.center + RE::NiPoint3{
					std::cos(a_t.phase + kTwoPi * 0.5f) * a_t.orbitR * 0.55f,
					std::sin(a_t.phase + kTwoPi * 0.5f) * a_t.orbitR * 0.55f,
					0.0f
				};
			}

			if (a_t.chaosTagged || (!a_t.contact.projectile && (Wildmagic::Active()))) {
				a_t.polarityAcc += a_dt;
				if (a_t.polarityAcc >= 1.15f) {
					a_t.polarityAcc = 0.0f;
					a_t.polarity *= -1.0f;
					VisualFx::OverlayBurst(a_t.pos, a_t.material, 0.40f);
					Audio::Play("field_open", a_t.pos, false);
				}
				const float mag = 0.46f * a_dt;  // m/s drift
				a_t.pos.x += SignedNoise(a_t.age, 0.21f) * mag;
				a_t.pos.y += SignedNoise(a_t.age, 1.07f) * mag;
				a_t.pos.z += SignedNoise(a_t.age, 2.13f) * mag * 0.35f;
			}

			if (a_t.growthTagged || BurgeoningGrowth::Count() > 0) {
				a_t.radius = std::min(
					a_t.radius + 0.55f * a_dt,
					a_t.radiusCap);
				a_t.lift *= (1.0f + 0.08f * a_dt);
			}

			RE::NiPoint3 riftPull{};
			bool haveRift = false;
			if (a_t.riftTagged || DimRift::Count() > 0) {
				haveRift = DimRift::LastImpact(riftPull);
			}

			const float essenceCost = cfg.MagneticTwisterEssencePerSecond() * a_dt;
			if (essenceCost > 0.0f && !Essence::Spend(a_caster, essenceCost)) {
				a_t.life = 0.0f;
				return;
			}
			const float inst = cfg.MagneticTwisterInstabilityPerSecond() * a_dt;
			if (inst > 0.0f) {
				(void)Overheat::Add(inst, 1.0f, false);
			}

			const auto nearby = Targeting::ActorsNearPoint(
				a_caster,
				a_t.pos,
				a_t.radius,
				cfg.MagneticTwisterHurtsCaster() ? nullptr : a_caster);

			for (auto& [id, tag] : a_t.tagged) {
				tag.life -= a_dt;
				tag.ripCd = std::max(0.0f, tag.ripCd - a_dt);
			}
			std::erase_if(a_t.tagged, [](const auto& a_e) { return a_e.second.life <= 0.0f; });

			for (auto* victim : nearby) {
				if (!victim || victim->IsDead()) {
					continue;
				}
				const auto id = victim->GetFormID();
				auto delta = victim->GetPosition() - a_t.pos;
				float r = delta.Length();
				if (r < 0.015f) {
					delta = { 0.0f, 1.0f, 0.0f };
					r = 0.015f;
				} else {
					delta /= r;
				}
				const bool metal = a_t.universal || IsMetallic(victim);
				const bool core = r <= a_t.coreR;
				const float lin = std::clamp(1.0f - (r / a_t.radius), 0.10f, 1.0f);
				const float coreLin = core ? 1.0f : lin * 0.45f;

				if (!metal) {
					auto gust = delta * (-pullU * 0.18f * lin * a_t.polarity);
					auto tan = RE::NiPoint3{ -delta.y, delta.x, 0.0f };
					if (tan.Unitize() > 0.0f) {
						gust += tan * (spinU * 0.20f * lin);
					}
					(void)Motion::Push(victim, gust * a_dt);
					continue;
				}

				float magMul = a_t.affinity;
				if (auto it = a_t.tagged.find(id); it != a_t.tagged.end()) {
					magMul *= 1.0f + it->second.stacks * 0.12f;
				}
				auto inward = delta * (-a_t.polarity);
				if (haveRift && core && std::abs(SignedNoise(a_t.age, static_cast<float>(id))) > 0.72f) {
					auto toRift = riftPull - victim->GetPosition();
					if (toRift.Unitize() > 0.0f) {
						inward = inward * 0.45f + toRift * 0.55f;
					}
				}
				auto tangent = RE::NiPoint3{ -inward.y, inward.x, 0.0f };
				if (tangent.Unitize() <= 0.0f) {
					tangent = { 0.0f, 1.0f, 0.0f };
				}
				RE::NiPoint3 force =
					inward * (pullU * coreLin * magMul) +
					tangent * (spinU * coreLin * magMul);
				if (a_t.hostTagged || HostOfChains::Count() > 0) {
					force += inward * (pullU * 0.30f * lin);
				}
				if (core && liftU > 0.007f) {
					force.z += liftU * magMul * 0.35f;
					(void)Havok::Lift(victim, liftU * 0.02f * magMul);
				}
				(void)Motion::Push(victim, force * a_dt);
				TagMagnetized(a_t, victim, a_dt);

				const bool hostile = victim->IsHostileToActor(a_caster);
				if (!hostile && !cfg.MagneticTwisterHurtsFriendly()) {
					continue;
				}
				if (IsImmune(a_t, id)) {
					continue;
				}
				float shear = a_t.shearDps * hitCd * coreLin * magMul;
				if (core) {
					if (auto it = a_t.tagged.find(id);
					    it != a_t.tagged.end() && it->second.stacks >= 3.0f && it->second.ripCd <= 0.0f) {
						shear *= 1.65f;
						it->second.ripCd = 0.90f;
						MaterialFx::Wound(victim, shear, a_t.material);
					}
				}
				if (shear > 0.05f) {
					const float capped = std::min(shear, cfg.MagneticTwisterMaxDamage());
					a_t.contact.Apply(a_caster, victim);
					Kinetics::ApplyDamage(victim, capped);
					MaterialFx::Wound(victim, capped * 0.55f, a_t.material);
					if (a_t.harvestRate > 0.0f) {
						const float harvested = std::min(a_t.harvestRate * a_dt * magMul, 4.0f);
						const float next = std::min(Essence::Max(), Essence::Get(a_caster) + harvested);
						Essence::Set(a_caster, next);
						(void)Overheat::Add(harvested * a_t.harvestInst, 1.0f, false);
					}
					if (a_t.charge.energyLeach || (!a_t.contact.projectile && (EnergyLeach::Live()))) {
						(void)EnergyLeach::OnHit(
							a_caster, victim, victim->GetPosition(), 0.0f, &a_t.charge);
					}
					Kinetics::Track(victim, a_caster);
				}
				MakeImmune(a_t, id, hitCd);
			}

			SweepLooseMetal(
				a_t.pos, a_t.radius, a_t.coreR, pullU, spinU, liftU,
				a_t.polarity, a_t.affinity, a_t.universal, a_caster->parentCell);

			for (auto& entry : a_t.immune) {
				entry.remaining -= a_dt;
			}

			a_t.paintAcc += a_dt;
			if (a_t.paintAcc >= 0.16f) {
				a_t.paintAcc = 0.0f;
				const float rim = a_t.radius * 0.80f;
				for (int i = 0; i < 3; ++i) {
					const float ang = a_t.phase + static_cast<float>(i) * 2.094395f;
					ArcPath::Spec spec;
					spec.from = a_t.pos + RE::NiPoint3{
						std::cos(ang) * rim,
						std::sin(ang) * rim,
						0.57f + std::sin(ang * 0.5f) * 0.26f
					};
					spec.to = a_t.pos;
					spec.material = a_t.material;
					spec.intensity = a_t.polarity < 0.0f ? 0.42f : 0.28f;
					spec.segments = 4;
					spec.instability = Overheat::Fraction();
					spec.seed = static_cast<std::uint32_t>(a_t.age * 17.0f) +
						static_cast<std::uint32_t>(i) * 19u;
					(void)ArcPath::DrawBolt(spec);
				}
			}
			VisualFx::OverlayBurst(a_t.pos, a_t.material, 0.12f);
		}

		bool SpawnOne(
			RE::Actor*                         a_caster,
			RE::SpellItem*                     a_spell,
			std::uint32_t                      a_projectiles,
			const std::vector<RE::SpellItem*>* a_payloads,
			std::string_view                   a_hint,
			const RE::NiPoint3*                a_origin,
			float                              a_phase)
		{
			const auto& cfg = Config::Get();
			const auto  emitters = std::max<std::uint32_t>(1, a_projectiles);
			const auto traits = SpellForms::TraitsFor(a_spell);
			const bool impact = traits.tuning.projectileImpact && traits.tuning.variant == "MagneticTwister";
			if (impact && !a_origin) return false;
			const float cost = impact ? traits.impactCost : Construct::LastCost();
			const float fatten = std::sqrt(static_cast<float>(emitters)) *
				(impact ? 1.f : LobbingGrenade::EnvPayloadMul());

			while (g_live.size() >= cfg.MagneticTwisterMaxLive()) {
				auto* oldest = g_live.front().caster ?
					RE::TESForm::LookupByID<RE::Actor>(g_live.front().caster) :
					nullptr;
				OnCollapse(g_live.front(), oldest);
				g_live.erase(g_live.begin());
			}

			const float reach = cfg.MagneticTwisterRadius() * 2.0f * fatten;
			const auto  origin = SpawnOrigin(a_caster, a_origin, reach);

			Twister t;
			t.caster = a_caster->GetFormID();
			t.spell = impact ? 0u : a_spell->GetFormID();
			t.pos = origin;
			t.center = origin;
			t.dir = Facing(a_caster);
			t.phase = a_phase;
			t.contact.Bind(a_spell);
			t.radius = cfg.MagneticTwisterRadius() * fatten * t.contact.radius;
			t.coreR = cfg.MagneticTwisterCoreRadius() * fatten * t.contact.radius;
			t.radiusCap = std::clamp(t.radius * 1.85f, 3.0f, 22.0f * fatten);
			t.pull = cfg.MagneticTwisterPull() * fatten;
			t.torque = cfg.MagneticTwisterTorque() * fatten;
			t.lift = cfg.MagneticTwisterLift() * fatten;
			t.rotRad = cfg.MagneticTwisterRotation() * kDegToRad;
			t.shearDps = cfg.MagneticTwisterShear() * fatten;
			t.affinity = cfg.MagneticTwisterAffinity();
			t.harvestRate = cfg.MagneticTwisterHarvestRate();
			t.harvestInst = cfg.MagneticTwisterHarvestInstability();
			t.magLife = cfg.MagneticTwisterMagnetizeDuration();
			t.pulseMul = cfg.MagneticTwisterPulse();
			t.orbitR = std::max(2.0f, t.radius * 0.45f);
			t.sweepR = std::max(1.3f, t.radius * 0.38f);
			t.life = t.contact.Bound() ? cfg.MagneticTwisterDuration() * t.contact.duration :
				std::max(cfg.MagneticTwisterDuration(), cfg.FormLifeSeconds(a_spell));
			t.charge = impact ? FieldDelivery::Charge(cost, 8.0f * fatten,
				FLP::Catalog::Lookup(traits.impactMaterial).value_or(0u)) : Construct::Make(cost, 8.0f * fatten);
			t.potential = cost * 0.30f;
			t.material = t.charge.material ?
				t.charge.material :
				static_cast<std::uint32_t>(FLP::Emit::Material::Iron);
			t.universal = cfg.MagneticTwisterUniversal() || ContainsI(a_hint, "universal");
			TagPayloads(t, a_payloads);
			if (!impact && (Twining::Active() || Twining::Armed())) {
				t.twin = true;
			}
			t.mode = impact ? Mode::kField : ParseMode(cfg.MagneticTwisterMode(), a_hint, t.orbitTagged);
			if (t.mode == Mode::kOrbit) {
				if (auto* prey = Targeting::CombatTarget(a_caster)) {
					t.host = prey->GetFormID();
				} else if (auto* near = Targeting::NearestHostile(a_caster, reach)) {
					t.host = near->GetFormID();
				} else {
					t.host = a_caster->GetFormID();
				}
			}
			if (GravityMatrix::Encloses(t.pos)) {
				t.pull *= 1.20f;
				t.radius *= 1.10f;
			}
			if (t.hostTagged || HostOfChains::Count() > 0) {
				t.pull *= 1.18f;
			}
			if (t.growthTagged || BurgeoningGrowth::Count() > 0) {
				t.growthTagged = true;
				t.radiusCap *= 1.15f;
				t.lift *= 1.20f;
			}

			t.contact.Prepare(t.life, cfg.MagneticTwisterHitCooldown());
			g_live.push_back(std::move(t));
			auto& live = g_live.back();
			live.loopSound = Audio::Play("field_loop", live.pos, true);
			Audio::Play("field_open", live.pos, false);
			VisualFx::OverlayBurst(live.pos, live.material, 0.55f);
			Remember(live.pos);
			return true;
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
		if (!Enabled()) {
			return false;
		}

		const auto& cfg = Config::Get();
		const bool ok = SpawnOne(
			a_caster, a_spell, a_projectiles, a_payloads, a_hint, a_origin, 0.0f);
		if (!ok) {
			return false;
		}
		if (!g_live.empty() && g_live.back().twin) {
			(void)SpawnOne(
				a_caster, a_spell, a_projectiles, a_payloads, a_hint, a_origin, kTwoPi * 0.5f);
		}

		const float o2 = cfg.MagneticTwisterOxygenCost();
		if (o2 > 0.0f) {
			Essence::DrainOxygen(a_caster, o2);
		}
		(void)Overheat::Add(
			std::max(1.0f, (SpellForms::TuningFor(a_spell, 'v').projectileImpact ?
				SpellForms::TraitsFor(a_spell).impactCost : Construct::LastCost()) * 0.06f),
			1.0f + cfg.MagneticTwisterInstabilityGain(),
			false);

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[MagneticTwister] '{}' r={:.1f}m pull={:.2f} life={:.2f}s.",
				a_spell->GetFullName(),
				g_live.back().radius,
				g_live.back().pull,
				g_live.back().life);
		}
		return true;
	}

	void Hang(
		RE::Actor*                         a_caster,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		std::string_view                   a_hint)
	{
		if (!a_caster || !a_payloads || !Enabled()) {
			return;
		}
		for (auto* spell : *a_payloads) {
			if (!spell || !Targeting::IsMagneticTwisterSpell(spell)) {
				continue;
			}
			PendingHang hang;
			hang.caster = a_caster->GetFormID();
			hang.spell = spell->GetFormID();
			hang.projectiles = std::max<std::uint32_t>(1, a_projectiles);
			hang.hint = a_hint.empty() ? std::string{ "OnImpact" } : std::string{ a_hint };
			for (auto* extra : *a_payloads) {
				if (extra && extra != spell) {
					hang.extras.push_back(extra->GetFormID());
				}
			}
			g_hangs.push_back(std::move(hang));
			if (Config::Get().Verbose()) {
				REX::DEBUG(
					"[MagneticTwister] hung '{}' on the live delivery (trigger Fire at impact).",
					spell->GetFullName());
			}
		}
	}

	void TryProc(const RE::NiPoint3& a_pos, std::string_view a_hint)
	{
		if (g_hangs.empty()) {
			return;
		}
		auto pending = std::move(g_hangs);
		g_hangs.clear();
		for (auto& hang : pending) {
			auto* caster = hang.caster ? RE::TESForm::LookupByID<RE::Actor>(hang.caster) : nullptr;
			auto* spell = hang.spell ? RE::TESForm::LookupByID<RE::SpellItem>(hang.spell) : nullptr;
			if (!caster || !spell) {
				continue;
			}
			std::vector<RE::SpellItem*> extras;
			extras.reserve(hang.extras.size());
			for (const auto id : hang.extras) {
				if (auto* extra = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					extras.push_back(extra);
				}
			}
			std::string hint = hang.hint;
			if (!a_hint.empty()) {
				if (!hint.empty()) {
					hint.push_back(' ');
				}
				hint.append(a_hint);
			}
			(void)Fire(
				caster,
				spell,
				hang.projectiles,
				extras.empty() ? nullptr : &extras,
				hint,
				&a_pos);
		}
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
		if (a_seconds <= 0.0f) {
			return;
		}
		for (auto& hang : g_hangs) {
			hang.life -= a_seconds;
		}
		std::erase_if(g_hangs, [](const PendingHang& a_h) { return a_h.life <= 0.0f; });
		if (g_live.empty()) {
			return;
		}
		for (auto it = g_live.begin(); it != g_live.end();) {
			if (it->collapsed) {
				it = g_live.erase(it);
				continue;
			}
			auto* caster = it->caster ?
				RE::TESForm::LookupByID<RE::Actor>(it->caster) :
				nullptr;
			it->age += a_seconds;
			it->life -= a_seconds;
			TickField(*it, caster, a_seconds);
			if (it->life <= 0.0f) {
				OnCollapse(*it, caster);
				it = g_live.erase(it);
				continue;
			}
			++it;
		}
	}

	std::size_t Count()
	{
		return g_live.size();
	}

	bool Encloses(const RE::NiPoint3& a_pos)
	{
		for (const auto& t : g_live) {
			const auto d = a_pos - t.pos;
			if (d.SqrLength() <= t.radius * t.radius) {
				return true;
			}
		}
		return false;
	}

	float TotalPotential()
	{
		float total = 0.0f;
		for (const auto& t : g_live) {
			total += t.potential + t.charge.potential;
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
		for (auto& t : g_live) {
			taken += Construct::TakePotential(t.charge, frac);
			taken += t.potential * frac;
			t.potential *= (1.0f - frac);
		}
		return taken;
	}

	float ExtraInstability()
	{
		if (g_live.empty()) {
			return 0.0f;
		}
		const float gain = std::max(0.0f, Config::Get().MagneticTwisterInstabilityGain());
		return gain * (1.0f + static_cast<float>(g_live.size()) * 0.20f);
	}

	float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (!Enabled()) {
			return 0.0f;
		}
		for (auto* spell : a_spells) {
			if (Targeting::IsMagneticTwisterSpell(spell)) {
				return std::max(0.0f, Config::Get().MagneticTwisterInstabilityGain());
			}
		}
		return 0.0f;
	}

	void Collapse()
	{
		for (auto& t : g_live) {
			auto* caster = t.caster ? RE::TESForm::LookupByID<RE::Actor>(t.caster) : nullptr;
			OnCollapse(t, caster);
		}
		g_live.clear();
		g_hangs.clear();
	}

	void Clear()
	{
		for (auto& t : g_live) {
			StopLoop(t);
		}
		g_live.clear();
		g_hangs.clear();
		g_haveImpact = false;
	}
}
