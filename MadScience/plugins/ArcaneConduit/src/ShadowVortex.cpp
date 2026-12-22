#include "ShadowVortex.h"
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
#include "RE/A/ActorValues.h"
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

namespace ARC::ShadowVortex
{
	namespace
	{
		constexpr float kTwoPi = 6.28318530718f;
		constexpr float kChest = 1.15f;  // metres

		enum class Anchor : std::uint8_t
		{
			kField,
			kOrb,
			kOrbit
		};

		struct Shroud
		{
			float original{ 0.0f };
			bool  applied{ false };
		};

		struct Immune
		{
			RE::TESFormID id{ 0 };
			float         remaining{ 0.0f };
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

		struct Vortex
		{
			SpellForms::FieldContact contact;
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			RE::TESFormID              host{ 0 };
			std::vector<RE::TESFormID> payloads;
			Anchor                     anchor{ Anchor::kField };
			RE::NiPoint3               pos;
			RE::NiPoint3               center;
			RE::NiPoint3               dir{ 0.0f, 1.0f, 0.0f };
			float                      radius{ 6.0f };  // metres
			float                      radiusCap{ 6.0f };
			float                      pull{ 18.0f };
			float                      shearDps{ 45.0f };
			float                      growth{ 0.40f };
			float                      visReduce{ 0.40f };
			float                      instAmp{ 4.0f };
			float                      orbSpeed{ 4.0f };
			float                      orbitR{ 3.0f };
			float                      phase{ 0.0f };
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
			bool                       collapsed{ false };
			Construct::Charge          charge{};
			std::unordered_map<RE::TESFormID, Shroud> shroud;
			std::vector<Immune>        immune;
		};

		std::vector<Vortex>      g_vortices;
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
			return Config::Get().ShadowVortexEnabled();
		}

		[[nodiscard]] float SignedNoise(float a_t, float a_seed)
		{
			return std::sin(a_t * 1.73f + a_seed) * std::cos(a_t * 0.91f + a_seed * 0.31f);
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

		[[nodiscard]] Anchor ParseAnchor(std::string_view a_text, std::string_view a_hint, bool a_orbitTag)
		{
			if (ContainsI(a_hint, "orbit") || a_orbitTag) {
				return Anchor::kOrbit;
			}
			if (ContainsI(a_hint, "orb") || ContainsI(a_hint, "moving")) {
				return Anchor::kOrb;
			}
			if (ContainsI(a_hint, "cloak") || ContainsI(a_hint, "self")) {
				return Anchor::kOrbit;
			}
			if (ContainsI(a_hint, "field") || ContainsI(a_hint, "stationary")) {
				return Anchor::kField;
			}
			std::string mode{ a_text };
			for (auto& c : mode) {
				c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
			}
			if (mode == "orbit") {
				return Anchor::kOrbit;
			}
			if (mode == "orb") {
				return Anchor::kOrb;
			}
			return Anchor::kField;
		}

		void Remember(const RE::NiPoint3& a_pos)
		{
			g_lastImpact = a_pos;
			g_haveImpact = true;
		}

		void StopLoop(Vortex& a_v)
		{
			if (a_v.loopSound) {
				Audio::Release(a_v.loopSound);
				a_v.loopSound = 0;
			}
		}

		[[nodiscard]] bool IsImmune(const Vortex& a_v, RE::TESFormID a_id)
		{
			for (const auto& entry : a_v.immune) {
				if (entry.id == a_id && entry.remaining > 0.0f) {
					return true;
				}
			}
			return false;
		}

		void MakeImmune(Vortex& a_v, RE::TESFormID a_id, float a_seconds)
		{
			for (auto& entry : a_v.immune) {
				if (entry.id == a_id) {
					entry.remaining = std::max(entry.remaining, a_seconds);
					return;
				}
			}
			a_v.immune.push_back({ a_id, a_seconds });
		}

		void RestoreShroud(Vortex& a_v, RE::TESFormID a_id)
		{
			auto it = a_v.shroud.find(a_id);
			if (it == a_v.shroud.end() || !it->second.applied) {
				return;
			}
			auto* actor = RE::TESForm::LookupByID<RE::Actor>(a_id);
			auto* av = RE::ActorValue::GetSingleton();
			if (actor && av && av->sneak) {
				actor->SetActorValue(*av->sneak, it->second.original);
			}
			it->second.applied = false;
		}

		void RestoreAll(Vortex& a_v)
		{
			for (auto& [id, _] : a_v.shroud) {
				RestoreShroud(a_v, id);
			}
			a_v.shroud.clear();
		}

		void ApplyShroud(Vortex& a_v, RE::Actor* a_actor)
		{
			if (!a_actor || a_v.visReduce <= 0.001f) {
				return;
			}
			auto* av = RE::ActorValue::GetSingleton();
			if (!av || !av->sneak) {
				return;
			}
			const auto id = a_actor->GetFormID();
			auto& entry = a_v.shroud[id];
			if (!entry.applied) {
				entry.original = a_actor->GetActorValue(*av->sneak);
				entry.applied = true;
			}
			a_actor->SetActorValue(*av->sneak, entry.original + a_v.visReduce * 50.0f);
		}

		void OnCollapse(Vortex& a_v, RE::Actor* a_caster)
		{
			if (a_v.collapsed) {
				return;
			}
			a_v.collapsed = true;
			StopLoop(a_v);
			RestoreAll(a_v);
			VisualFx::OverlayBurst(a_v.pos, a_v.material, 0.70f);
			Audio::Play("rift_collapse", a_v.pos, false);
			if (a_caster && (a_v.chaosTagged || (!a_v.contact.projectile && (DevouringChaos::Active() || DevouringChaos::Armed())))) {
				(void)DevouringChaos::OpenField(
					a_caster,
					a_v.pos,
					a_v.charge.arcane,
					a_v.potential,
					DevouringChaos::Condition::Break,
					a_v.material,
					false);
			}
			if (!a_v.contact.projectile) {
				Construct::Dump(a_caster, a_v.pos, a_v.charge.arcane, a_v.potential);
				Remember(a_v.pos);
				Triggers::ReportImpact();
				Triggers::RememberHit(a_v.pos);
			}
			a_v.life = 0.0f;
			a_v.potential = 0.0f;
		}

		void TagPayloads(Vortex& a_v, const std::vector<RE::SpellItem*>* a_payloads)
		{
			if (!a_payloads) {
				return;
			}
			for (auto* payload : *a_payloads) {
				if (!payload) {
					continue;
				}
				a_v.payloads.push_back(payload->GetFormID());
				if (payload->HasKeywordString(Targeting::kOrbitKeyword)) {
					a_v.orbitTagged = true;
				}
				if (payload->HasKeywordString(Targeting::kDevouringChaosKeyword) ||
				    payload->HasKeywordString(Targeting::kWildmagicKeyword)) {
					a_v.chaosTagged = true;
				}
				if (payload->HasKeywordString(Targeting::kTwiningKeyword)) {
					a_v.twin = true;
				}
				if (payload->HasKeywordString(Targeting::kEnergyLeachKeyword)) {
					a_v.charge.energyLeach = true;
				}
				if (payload->HasKeywordString(Targeting::kGroundburstKeyword)) {
					a_v.charge.groundburst = true;
				}
				if (Targeting::IsBurgeoningGrowthSpell(payload)) {
					a_v.growthTagged = true;
				}
			}
		}

		void TickField(Vortex& a_v, RE::Actor* a_caster, float a_dt)
		{
			if (!a_caster || a_dt <= 0.0f) {
				return;
			}
			const auto& cfg = Config::Get();
			const float pullU = a_v.pull;
			const float hitCd = cfg.ShadowVortexHitCooldown();
			const float spinU = 2.4f;

			if (a_v.anchor == Anchor::kOrbit) {
				auto* host = a_v.host ? RE::TESForm::LookupByID<RE::Actor>(a_v.host) : a_caster;
				if (host) {
					a_v.center = ChestOf(host);
					a_v.phase += a_dt * 1.15f;
					const float ang = a_v.phase;
					a_v.pos = a_v.center + RE::NiPoint3{
						std::cos(ang) * a_v.orbitR,
						std::sin(ang) * a_v.orbitR,
						std::sin(ang * 0.5f) * 0.34f
					};
				}
			} else if (a_v.anchor == Anchor::kOrb) {
				a_v.pos += a_v.dir * (a_v.orbSpeed * a_dt);
			}

			if (a_v.twin) {
				a_v.phase += a_dt * 1.40f;
				const float ang = a_v.phase;
				a_v.pos = a_v.center + RE::NiPoint3{
					std::cos(ang) * a_v.orbitR * 0.55f,
					std::sin(ang) * a_v.orbitR * 0.55f,
					0.0f
				};
			}

			if (a_v.chaosTagged || (!a_v.contact.projectile && (Wildmagic::Active()))) {
				const float mag = 0.4f * a_dt;  // m/s drift
				a_v.pos.x += SignedNoise(a_v.age, 0.21f) * mag;
				a_v.pos.y += SignedNoise(a_v.age, 1.07f) * mag;
				a_v.pos.z += SignedNoise(a_v.age, 2.13f) * mag * 0.35f;
			}

			if (a_v.growth > 0.0f) {
				const float growMul =
					(a_v.growthTagged || BurgeoningGrowth::Count() > 0) ? 1.50f : 1.0f;
				a_v.radius = std::min(
					a_v.radius + a_v.growth * growMul * a_dt,
					a_v.radiusCap);
			}

			RE::NiPoint3 riftPull{};
			bool haveRift = false;
			if (DimRift::Count() > 0) {
				haveRift = DimRift::LastImpact(riftPull);
			}

			const auto nearby = Targeting::ActorsNearPoint(
				a_caster,
				a_v.pos,
				a_v.radius,
				cfg.ShadowVortexHurtsCaster() ? nullptr : a_caster);
			std::unordered_set<RE::TESFormID> inside;
			auto* player = Essence::PlayerActor();

			for (auto* victim : nearby) {
				if (!victim || victim->IsDead()) {
					continue;
				}
				const auto id = victim->GetFormID();
				inside.insert(id);
				ApplyShroud(a_v, victim);

				auto delta = victim->GetPosition() - a_v.pos;
				float r = delta.Length();
				if (r < 0.015f) {
					delta = { 0.0f, 1.0f, 0.0f };
					r = 0.015f;
				} else {
					delta /= r;
				}
				const float lin = std::clamp(1.0f - (r / a_v.radius), 0.12f, 1.0f);
				auto inward = delta * -1.0f;
				if (haveRift) {
					auto toRift = riftPull - victim->GetPosition();
					if (toRift.Unitize() > 0.0f) {
						inward = inward * 0.70f + toRift * 0.30f;
					}
				}
				auto tangent = RE::NiPoint3{ -inward.y, inward.x, 0.0f };
				if (tangent.Unitize() <= 0.0f) {
					tangent = { 0.0f, 1.0f, 0.0f };
				}
				RE::NiPoint3 force = inward * (pullU * lin) + tangent * (spinU * lin);
				if (HostOfChains::Count() > 0) {
					force += inward * (pullU * 0.35f * lin);
				}
				(void)Motion::Push(victim, force * a_dt);

				if (player && victim == player && a_v.instAmp > 0.0f) {
					(void)Overheat::Add(a_v.instAmp * 0.06f * a_dt, 1.0f, false);
				}

				const bool hostile = victim->IsHostileToActor(a_caster);
				if (!hostile && !cfg.ShadowVortexHurtsFriendly()) {
					continue;
				}
				if (IsImmune(a_v, id)) {
					continue;
				}
				const float shear = a_v.shearDps * hitCd * lin;
				if (shear > 0.05f) {
					const float capped = std::min(shear, cfg.ShadowVortexMaxDamage());
					a_v.contact.Apply(a_caster, victim);
					Kinetics::ApplyDamage(victim, capped);
					MaterialFx::Wound(victim, capped * 0.70f, a_v.material);
					if (a_v.charge.energyLeach || (!a_v.contact.projectile && (EnergyLeach::Live()))) {
						(void)EnergyLeach::OnHit(
							a_caster, victim, victim->GetPosition(), 0.0f, &a_v.charge);
					}
					Kinetics::Track(victim, a_caster);
				}
				MakeImmune(a_v, id, hitCd);
			}

			for (auto it = a_v.shroud.begin(); it != a_v.shroud.end();) {
				if (inside.contains(it->first)) {
					++it;
					continue;
				}
				RestoreShroud(a_v, it->first);
				it = a_v.shroud.erase(it);
			}

			for (auto& entry : a_v.immune) {
				entry.remaining -= a_dt;
			}

			a_v.paintAcc += a_dt;
			if (a_v.paintAcc >= 0.18f) {
				a_v.paintAcc = 0.0f;
				const float rim = a_v.radius * 0.85f;
				for (int i = 0; i < 3; ++i) {
					const float ang = a_v.age * 2.2f + static_cast<float>(i) * 2.094395f;
					ArcPath::Spec spec;
					spec.from = a_v.pos + RE::NiPoint3{
						std::cos(ang) * rim,
						std::sin(ang) * rim,
						std::sin(ang * 0.5f) * 0.26f
					};
					spec.to = a_v.pos;
					spec.material = a_v.material;
					spec.intensity = 0.28f;
					spec.segments = 4;
					spec.instability = Overheat::Fraction();
					spec.seed = static_cast<std::uint32_t>(a_v.age * 17.0f) +
						static_cast<std::uint32_t>(i) * 19u;
					(void)ArcPath::DrawBolt(spec);
				}
			}
			VisualFx::OverlayBurst(a_v.pos, a_v.material, 0.10f);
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
			const bool impact = traits.tuning.projectileImpact && traits.tuning.variant == "ShadowVortex";
			if (impact && !a_origin) return false;
			const float cost = impact ? traits.impactCost : Construct::LastCost();
			const float fatten = std::sqrt(static_cast<float>(emitters)) *
				(impact ? 1.f : LobbingGrenade::EnvPayloadMul());

			while (g_vortices.size() >= cfg.ShadowVortexMaxLive()) {
				auto* oldest = g_vortices.front().caster ?
					RE::TESForm::LookupByID<RE::Actor>(g_vortices.front().caster) :
					nullptr;
				OnCollapse(g_vortices.front(), oldest);
				g_vortices.erase(g_vortices.begin());
			}

			const float reach = cfg.ShadowVortexRadius() * 2.0f * fatten;
			const auto  origin = SpawnOrigin(a_caster, a_origin, reach);

			Vortex v;
			v.caster = a_caster->GetFormID();
			v.spell = impact ? 0u : a_spell->GetFormID();
			v.pos = origin;
			v.center = origin;
			v.dir = Facing(a_caster);
			v.phase = a_phase;
			v.contact.Bind(a_spell);
			v.radius = cfg.ShadowVortexRadius() * fatten * v.contact.radius;
			v.growth = cfg.ShadowVortexGrowth();
			v.radiusCap = std::clamp(
				v.radius + cfg.ShadowVortexGrowth() * cfg.ShadowVortexTime(),
				3.0f,
				25.0f * fatten);
			v.pull = cfg.ShadowVortexPull() * fatten;
			v.shearDps = cfg.ShadowVortexShearDps() * fatten;
			v.visReduce = cfg.ShadowVortexVisibility();
			v.instAmp = cfg.ShadowVortexInstabilityAmp();
			v.orbSpeed = cfg.ShadowVortexOrbSpeed();
			v.orbitR = std::max(2.0f, v.radius * 0.45f);
			v.life = v.contact.Bound() ? cfg.ShadowVortexTime() * v.contact.duration :
				std::max(cfg.ShadowVortexTime(), cfg.FormLifeSeconds(a_spell));
			v.charge = impact ? FieldDelivery::Charge(cost, 8.0f * fatten,
				FLP::Catalog::Lookup(traits.impactMaterial).value_or(0u)) : Construct::Make(cost, 8.0f * fatten);
			v.potential = cost * 0.30f;
			v.material = v.charge.material ?
				v.charge.material :
				static_cast<std::uint32_t>(FLP::Emit::Material::Mist);
			TagPayloads(v, a_payloads);
			if (!impact && (Twining::Active() || Twining::Armed())) {
				v.twin = true;
			}
			v.anchor = impact ? Anchor::kField : ParseAnchor(cfg.ShadowVortexAnchor(), a_hint, v.orbitTagged);
			if (v.anchor == Anchor::kOrbit) {
				if (auto* prey = Targeting::CombatTarget(a_caster)) {
					v.host = prey->GetFormID();
				} else if (ContainsI(a_hint, "cloak") || ContainsI(a_hint, "self")) {
					v.host = a_caster->GetFormID();
				} else if (auto* near = Targeting::NearestHostile(a_caster, reach)) {
					v.host = near->GetFormID();
				} else {
					v.host = a_caster->GetFormID();
				}
			}
			if (GravityMatrix::Encloses(v.pos)) {
				v.pull *= 1.25f;
				v.radius *= 1.12f;
			}
			if (HostOfChains::Count() > 0) {
				v.pull *= 1.20f;
			}
			if (v.growthTagged || BurgeoningGrowth::Count() > 0) {
				v.growthTagged = true;
				v.radiusCap *= 1.15f;
			}

			v.contact.Prepare(v.life, cfg.ShadowVortexHitCooldown());
			g_vortices.push_back(std::move(v));
			auto& live = g_vortices.back();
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
		if (!g_vortices.empty() && g_vortices.back().twin) {
			(void)SpawnOne(
				a_caster, a_spell, a_projectiles, a_payloads, a_hint, a_origin, kTwoPi * 0.5f);
		}

		const float o2 = cfg.ShadowVortexOxygenCost();
		if (o2 > 0.0f) {
			Essence::DrainOxygen(a_caster, o2);
		}
		(void)Overheat::Add(
			std::max(1.0f, (SpellForms::TuningFor(a_spell, 'v').projectileImpact ?
				SpellForms::TraitsFor(a_spell).impactCost : Construct::LastCost()) * 0.06f),
			1.0f + cfg.ShadowVortexInstabilityGain(),
			false);

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[ShadowVortex] '{}' r={:.1f}m pull={:.1f} life={:.2f}s.",
				a_spell->GetFullName(),
				g_vortices.back().radius,
				g_vortices.back().pull,
				g_vortices.back().life);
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
			if (!spell || !Targeting::IsShadowVortexSpell(spell)) {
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
					"[ShadowVortex] hung '{}' on the live delivery (trigger Fire at impact).",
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
		if (g_vortices.empty()) {
			return;
		}
		for (auto it = g_vortices.begin(); it != g_vortices.end();) {
			if (it->collapsed) {
				it = g_vortices.erase(it);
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
				it = g_vortices.erase(it);
				continue;
			}
			++it;
		}
	}

	std::size_t Count()
	{
		return g_vortices.size();
	}

	bool Encloses(const RE::NiPoint3& a_pos)
	{
		for (const auto& v : g_vortices) {
			const auto d = a_pos - v.pos;
			if (d.SqrLength() <= v.radius * v.radius) {
				return true;
			}
		}
		return false;
	}

	float TotalPotential()
	{
		float total = 0.0f;
		for (const auto& v : g_vortices) {
			total += v.potential + v.charge.potential;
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
		for (auto& v : g_vortices) {
			taken += Construct::TakePotential(v.charge, frac);
			taken += v.potential * frac;
			v.potential *= (1.0f - frac);
		}
		return taken;
	}

	float ExtraInstability()
	{
		if (g_vortices.empty()) {
			return 0.0f;
		}
		const float gain = std::max(0.0f, Config::Get().ShadowVortexInstabilityGain());
		return gain * (1.0f + static_cast<float>(g_vortices.size()) * 0.20f);
	}

	float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells)
	{
		if (!Enabled()) {
			return 0.0f;
		}
		for (auto* spell : a_spells) {
			if (Targeting::IsShadowVortexSpell(spell)) {
				return std::max(0.0f, Config::Get().ShadowVortexInstabilityGain());
			}
		}
		return 0.0f;
	}

	void Collapse()
	{
		for (auto& v : g_vortices) {
			auto* caster = v.caster ? RE::TESForm::LookupByID<RE::Actor>(v.caster) : nullptr;
			OnCollapse(v, caster);
		}
		g_vortices.clear();
		g_hangs.clear();
	}

	void Clear()
	{
		for (auto& v : g_vortices) {
			StopLoop(v);
			RestoreAll(v);
		}
		g_vortices.clear();
		g_hangs.clear();
		g_haveImpact = false;
	}
}
