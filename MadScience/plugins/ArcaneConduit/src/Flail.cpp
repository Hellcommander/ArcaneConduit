#include "ChainUnits.h"
#include "ChainSpan.h"
#include "Flail.h"
#include "Muzzle.h"

#include "Config.h"
#include "Construct.h"
#include "EnergyLeach.h"
#include "Kinetics.h"
#include "Host.h"
#include "Liquid.h"
#include "MaterialFx.h"
#include "Motion.h"
#include "SurfaceFlow.h"
#include "Targeting.h"
#include "Triggers.h"
#include "Twining.h"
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

namespace ARC::Flail
{
	namespace
	{
		float Metric(float value)
        {
            return ChainUnits::metres(value, Config::Get().FlailLength());
        }

        struct Immune
		{
			RE::TESFormID id{ 0 };
			float         remaining{ 0.0f };
		};

		struct Core
		{
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			RE::NiPoint3               pos;
			RE::NiPoint3               vel;
			float                      mass{ 80.0f };
			float                      length{ 5.0f };
			float                      radius{ 0.70f };
			float                      pull{ 0.0f };
			float                      remaining{ 0.0f };
			float                      sinceTrail{ 0.0f };
			std::uint32_t              emitters{ 1 };
			bool                       singularity{ false };
			RE::TESFormID              twineId{ 0 };
			RE::NiPoint3               center;
			RE::NiPoint3               dir{ 0.0f, 1.0f, 0.0f };
			std::vector<Immune>        immune;
			std::vector<RE::TESFormID> wrapped;
			std::uint32_t              heldMat{ 0 };
			float                      absorbCool{ 0.0f };
			bool                       energyLeach{ false };
            ChainDynamics::Span cable{};
		};

		std::vector<Core> g_cores;
		float             g_tickTravel{ 0.0f };

		[[nodiscard]] bool IronSights()
		{
			auto* camera = RE::PlayerCamera::GetSingleton();
			if (!camera || !camera->currentState) {
				return false;
			}
			return camera->QCameraEquals(RE::CameraState::kIronSights);
		}

		[[nodiscard]] float LengthOf(const RE::NiPoint3& a_v)
		{
			return std::sqrt(a_v.x * a_v.x + a_v.y * a_v.y + a_v.z * a_v.z);
		}

		[[nodiscard]] float Kinetic(const Core& a_core)
		{
			const float speed = LengthOf(a_core.vel);
			return ChainUnits::impactEnergy(a_core.mass, speed);
		}

		void DropTwine(Core& a_core)
		{
			if (a_core.twineId) {
				Twining::OnLost(a_core.twineId);
				a_core.twineId = 0;
			}
		}

		void ConvertLeftover(Core& a_core, RE::Actor* a_caster)
		{
			DropTwine(a_core);
			if (a_core.energyLeach && !EnergyLeach::Active()) {
				(void)EnergyLeach::HarvestAt(
					a_caster, a_core.pos, LengthOf(a_core.vel), 0.0f, nullptr);
			}
			Construct::Dump(a_caster, a_core.pos, 0.0f, Kinetic(a_core));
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
						"[Flail] '{}' names hazard '{}', which is not in the load order.",
						form.displayName,
						form.hazardEditorID);
				}
				break;
			}
			cache.emplace(key, resolved);
			return resolved;
		}

		[[nodiscard]] RE::TESFormID ImpactExplosion()
		{
			static bool          tried = false;
			static RE::TESFormID id = 0;
			if (!tried) {
				tried = true;
				const auto& edid = Config::Get().FlailImpactExplosion();
				if (!edid.empty()) {
					if (auto* form = SFCF::Forms::ByEditorID(edid)) {
						id = form->GetFormID();
					} else {
						REX::WARN("[Flail] explosion '{}' not found; impacts will be silent.", edid);
					}
				}
			}
			return id;
		}

		[[nodiscard]] RE::NiPoint3 AimFrom(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto aim = target->GetPosition();
				aim.z += Metric(Config::Get().FlailLaunchHeight());
				auto dir = aim - a_origin;
				if (dir.Unitize() > 0.0f) {
					return dir;
				}
			}

			const auto angle = a_caster->GetAngle();
			const float yaw = -angle.z;
			const float pitch = -angle.x;
			const float cp = std::cos(pitch);
			RE::NiPoint3 dir;
			dir.x = std::sin(yaw) * cp;
			dir.y = std::cos(yaw) * cp;
			dir.z = std::sin(pitch);
			if (dir.Unitize() <= 0.0f) {
				dir = { 0.0f, 1.0f, 0.0f };
			}
			return dir;
		}

		[[nodiscard]] RE::NiPoint3 AnchorOf(RE::Actor* a_caster)
		{
			auto pos = a_caster->GetPosition();
			pos.z += Metric(Config::Get().FlailLaunchHeight());
			pos = Muzzle::From(a_caster, pos);
			return pos;
		}

		[[nodiscard]] bool IsImmune(const Core& a_core, RE::TESFormID a_id)
		{
			for (const auto& entry : a_core.immune) {
				if (entry.id == a_id && entry.remaining > 0.0f) {
					return true;
				}
			}
			return false;
		}

		void MarkImmune(Core& a_core, RE::TESFormID a_id, float a_seconds)
		{
			for (auto& entry : a_core.immune) {
				if (entry.id == a_id) {
					entry.remaining = a_seconds;
					return;
				}
			}
			a_core.immune.push_back({ a_id, a_seconds });
		}

		void ApplyPayloads(RE::Actor* a_caster, const Core& a_core, RE::Actor* a_victim)
		{
			auto* spell = a_core.spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_core.spell) : nullptr;
			if (spell) {
				(void)VmBridge::CastSpell(a_caster, spell, a_victim);
			}
			for (const auto id : a_core.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
		}

		void Wrap(Core& a_core, RE::Actor* a_caster, RE::Actor* a_victim)
		{
			const auto id = a_victim->GetFormID();
			if (std::find(a_core.wrapped.begin(), a_core.wrapped.end(), id) != a_core.wrapped.end()) {
				return;
			}
			a_core.wrapped.push_back(id);

			if (Config::Get().TetherShaders()) {
				if (auto* shader = SFCF::Forms::ByEditorID(Config::Get().HookedShader())) {
					(void)VmBridge::PlayShader(
						shader->GetFormID(),
						a_victim,
						Config::Get().FlailDuration());
				}
			}

			if (Config::Get().Verbose()) {
				REX::DEBUG("[Flail] wrapped '{}'.", a_victim->GetDisplayFullName());
			}
			(void)a_caster;
		}

		void Strike(Core& a_core, RE::Actor* a_caster, RE::Actor* a_victim, const RE::NiPoint3& a_normal)
		{
			const auto& cfg = Config::Get();
			const float speed = LengthOf(a_core.vel);
			const float energy = ChainUnits::impactEnergy(a_core.mass, speed);
			float       damage = std::min(energy * cfg.ChainEnergyToDamage(), cfg.FlailMaxDamage());
			if (a_core.twineId) {
				damage *= Twining::Resonance(a_core.twineId);
			}

			Kinetics::ApplyDamage(a_victim, damage);

			if (a_core.energyLeach || EnergyLeach::Live()) {
				(void)EnergyLeach::OnHit(
					a_caster, a_victim, a_core.pos, speed, nullptr);
			}

			if (a_core.cable.ready() && a_victim->IsHostileToActor(a_caster)) {
				ApplyPayloads(a_caster, a_core, a_victim);

				// Extra emitters jump the payload to nearby hostiles -- a
				// conductive chain, not extra balls. The kinetic hit stays on
				// the body that was actually struck.
				if (a_core.emitters > 1) {
					const auto nearby = Targeting::HostilesInRange(a_victim, Metric(cfg.FlailJumpRange()));
					std::uint32_t jumped = 0;
					for (auto* other : nearby) {
						if (!other || other == a_victim || other == a_caster) {
							continue;
						}
						ApplyPayloads(a_caster, a_core, other);
						if (++jumped >= a_core.emitters - 1) {
							break;
						}
					}
				}
			}

			(void)Motion::Limp(a_victim);
			const float shove = std::clamp(speed, 1.0f, 20.0f);
			(void)Motion::Shove(a_caster, a_victim, shove);
			Kinetics::Track(a_victim, a_caster);
			Wrap(a_core, a_caster, a_victim);

			if (const auto explosion = ImpactExplosion()) {
				(void)VmBridge::PlaceExplosion(explosion, a_victim);
			}

			// Elastic-ish bounce off the contact normal so a swing can hit
			// more than one body instead of embedding in the first.
			const float radial = a_core.vel.Dot(a_normal);
			if (radial < 0.0f) {
				a_core.vel = a_core.vel - (a_normal * (radial * (1.0f + cfg.FlailRestitution())));
			}

			MarkImmune(a_core, a_victim->GetFormID(), cfg.FlailHitCooldown());
			Triggers::ReportImpact();
			if (a_core.twineId) {
				Twining::OnHit(a_core.twineId, a_victim->GetPosition());
			}

			if (cfg.Verbose()) {
				REX::DEBUG(
					"[Flail] struck '{}' at {:.0f} u/s, m={:.0f}, E={:.0f} -> {:.1f} damage.",
					a_victim->GetDisplayFullName(),
					speed,
					a_core.mass,
					energy,
					damage);
			}
		}

		void SweepHits(Core& a_core, RE::Actor* a_caster, const RE::NiPoint3& a_from, const RE::NiPoint3& a_to)
		{
			const auto& cfg = Config::Get();
			const auto  mid = (a_from + a_to) * 0.5f;
			const float reach = a_from.GetDistance(a_to) * 0.5f + a_core.radius + 1.35f;
			const auto  nearby = Targeting::ActorsNearPoint(
				a_caster,
				mid,
				reach,
				cfg.FlailHurtsCaster() ? nullptr : a_caster);

			for (auto* victim : nearby) {
				if (!victim || IsImmune(a_core, victim->GetFormID())) {
					continue;
				}
				const auto torso = victim->GetPosition() + RE::NiPoint3{0,0,.9f};
				const auto hit = ClosestOnSegment(torso, a_from, a_to);
				if (hit.distance > a_core.radius + 0.40f) {
					continue;
				}
				auto normal = a_core.pos - torso;
				if (normal.Unitize() <= 0.0f) {
					normal = a_core.vel;
					if (normal.Unitize() <= 0.0f) {
						normal = { 0.0f, 1.0f, 0.0f };
					}
				}
				Strike(a_core, a_caster, victim, normal);
			}
		}

		void Trail(Core& a_core, RE::Actor* a_caster)
		{
			if (a_core.payloads.empty()) {
				return;
			}

			const auto& cfg = Config::Get();
			const auto  origin = AnchorOf(a_caster);
			const auto  mid = (origin + a_core.pos) * 0.5f;
			const auto& joints = a_core.cable.line.joints;
            float reach = origin.GetDistance(a_core.pos) * 0.5f;
            for (const auto& j : joints) reach = std::max(reach, mid.GetDistance(j.p));
            reach += Metric(cfg.FlailTrailRadius()) + .9f;
			const auto  nearby = Targeting::ActorsNearPoint(a_caster, mid, reach, a_caster);

			for (auto* victim : nearby) {
				if (!victim || !victim->IsHostileToActor(a_caster)) {
					continue;
				}
				const auto torso = victim->GetPosition() + RE::NiPoint3{0,0,.9f};
                // Follow the actual cable around a bend. Never charge a target
                // just because it lies on the chord through the obstacle.
                const auto radius = Metric(cfg.FlailTrailRadius());
                bool touching = joints.empty() && ClosestOnSegment(torso, origin, a_core.pos).distance <= radius;
                for (size_t k=1; k<joints.size() && !touching; ++k) {
                    if (joints[k].broken || joints[k-1].broken) break;
                    touching = ClosestOnSegment(torso, joints[k-1].p, joints[k].p).distance <= radius;
                }
                if (!touching) {
					continue;
				}
				for (const auto id : a_core.payloads) {
					if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
						(void)VmBridge::CastSpell(a_caster, payload, victim);
					}
				}
			}
		}

		void DragWrapped(Core& a_core, RE::Actor* a_caster, float a_seconds)
		{
			const auto& cfg = Config::Get();
			const float force = cfg.FlailWrapPull() * a_seconds;
			if (force <= 0.0f) {
				return;
			}

			for (auto it = a_core.wrapped.begin(); it != a_core.wrapped.end();) {
				auto* victim = RE::TESForm::LookupByID<RE::Actor>(*it);
				if (!victim || victim->IsDead()) {
					it = a_core.wrapped.erase(it);
					continue;
				}
				(void)Motion::Limp(victim);
				(void)Motion::Yank(victim, a_caster, force);
				Kinetics::Track(victim, a_caster);
				if (a_core.heldMat) {
					MaterialFx::Soak(victim, a_core.heldMat, 6.0f, MaterialFx::WantsDetach(a_core.heldMat));
				}
				++it;
			}
		}

		void Drink(Core& a_core, RE::Actor* a_caster, float a_seconds)
		{
			a_core.absorbCool = std::max(0.0f, a_core.absorbCool - a_seconds);
			if (a_core.absorbCool > 0.0f) {
				return;
			}
			std::uint32_t mat = 0;
			float         mass = 0.0f;
			if (!Liquid::AbsorbAt(a_core.pos, a_core.radius + 0.40f, mat, mass)) {
				if (!SurfaceFlow::AbsorbAt(a_core.pos, a_core.radius + 0.40f, mat, mass)) {
					if (!Host::AbsorbAt(a_core.pos, a_core.radius + 0.40f, mat, mass)) {
						return;
					}
				}
			}
			a_core.heldMat = mat;
			a_core.mass += mass * 28.0f;
			a_core.absorbCool = 0.32f;
			MaterialFx::EmitDebris(a_core.pos, mat, 0.40f);
			MaterialFx::HitWorld(a_core.pos, mat, a_core.radius, 24.0f * mass);
			if (a_caster) {
				for (const auto id : a_core.wrapped) {
					if (auto* victim = RE::TESForm::LookupByID<RE::Actor>(id)) {
						MaterialFx::Soak(victim, mat, 18.0f * mass, MaterialFx::WantsDetach(mat));
					}
				}
			}
			if (Config::Get().Verbose()) {
				REX::DEBUG("[Flail] absorbed mat {} mass {:.2f} -> core {:.0f}", mat, mass, a_core.mass);
			}
		}

		void Pull(Core& a_core, RE::Actor* a_caster, float a_seconds)
		{
			if (a_core.pull <= 0.0f) {
				return;
			}

			const auto& cfg = Config::Get();
			const float radius = a_core.radius * (a_core.singularity ? 3.0f : 1.6f);
			const auto  caught = Targeting::ActorsNearPoint(
				a_caster,
				a_core.pos,
				radius,
				cfg.FlailHurtsCaster() ? nullptr : a_caster);

			if (caught.size() < 2) {
				if (!caught.empty()) {
					(void)Motion::Limp(caught.front());
				}
				return;
			}

			auto* anchor = caught.front();
			(void)Motion::Limp(anchor);
			for (std::size_t i = 1; i < caught.size(); ++i) {
				auto* victim = caught[i];
				if (!victim) {
					continue;
				}
				(void)Motion::Limp(victim);
				const float dist = victim->GetPosition().GetDistance(a_core.pos);
				const float falloff = radius > 0.0f
					? std::clamp(1.0f - (dist / radius), 0.0f, 1.0f)
					: 1.0f;
				const float force = a_core.pull * falloff * a_seconds;
				if (force > 0.0f) {
					(void)Motion::Yank(victim, anchor, force);
					Kinetics::Track(victim, a_caster);
				}
			}
		}

		void Constrain(Core& a_core, const RE::NiPoint3& a_anchor)
		{
			auto        delta = a_core.pos - a_anchor;
			const float dist = LengthOf(delta);
			if (dist <= a_core.length || dist <= 0.0001f) {
				return;
			}
			delta = delta * (1.0f / dist);
			a_core.pos = a_anchor + (delta * a_core.length);
			const float outward = a_core.vel.Dot(delta);
			if (outward > 0.0f) {
				a_core.vel = a_core.vel - (delta * outward);
				// The chain going taut is the yank: the outward speed it just
				// killed is what kOnTension compares (Config.h: "a tether/well/
				// flail yank this frame exceeded threshold").
				Triggers::SampleTension(outward);
			}
		}
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads, const RE::NiPoint3* contact)
	{
		if (!a_caster || !a_spell) {
			return false;
		}

		const auto& cfg = Config::Get();
		for (auto& core : g_cores) {
			auto* caster = core.caster ? RE::TESForm::LookupByID<RE::Actor>(core.caster) : nullptr;
			ConvertLeftover(core, caster);
		}
		g_cores.clear();

		const bool          twine = Twining::Active();
		const std::uint32_t emitters = std::max<std::uint32_t>(1, a_projectiles);
		const float         charges = static_cast<float>(emitters);
		const auto          origin = AnchorOf(a_caster);
		const auto          heading = AimFrom(a_caster, origin);
		const auto          spawn = contact ? *contact : origin + (heading * Metric(cfg.FlailSpawnOffset()));
		const auto          launchVel = contact ? RE::NiPoint3{} : heading * Metric(cfg.FlailLaunchSpeed());

		auto make = [&](float a_share) {
			Core core;
			core.caster = a_caster->GetFormID();
			core.spell = a_spell->GetFormID();
			core.emitters = emitters;
			core.mass = cfg.FlailMass() * (twine ? a_share : charges);
			core.length = Metric(cfg.FlailLength()) * (1.0f + 0.12f * (charges - 1.0f));
			core.radius = Metric(cfg.FlailRadius()) * std::cbrt(charges);
			core.pull = cfg.FlailPull() * (twine ? a_share : charges);
			core.remaining = cfg.FlailDuration();
			core.energyLeach = EnergyLeach::Active();
			if (a_payloads) {
				for (auto* payload : *a_payloads) {
					if (payload && payload != a_spell) {
						core.payloads.push_back(payload->GetFormID());
						if (Targeting::IsWellSpell(payload)) {
							core.singularity = true;
						}
						if (EnergyLeach::SpellHasEnergyLeach(payload)) {
							core.energyLeach = true;
						}
					}
				}
			}
			if (core.singularity) {
				core.pull *= cfg.FlailSingularityBonus();
			}
			core.pos = spawn;
			core.center = spawn;
			core.dir = heading;
			core.vel = launchVel;
			return core;
		};

		if (twine) {
			const float shareA = Twining::ShareA();
			auto        coreA = make(shareA);
			auto        coreB = make(1.0f - shareA);
			coreA.twineId = Twining::AllocId();
			coreB.twineId = Twining::AllocId();
			Twining::Bind(
				coreA.twineId,
				coreB.twineId,
				spawn,
				heading,
				std::sqrt(charges));
			g_cores.push_back(std::move(coreA));
			g_cores.push_back(std::move(coreB));
		} else {
			g_cores.push_back(make(1.0f));
		}

		if (const auto hazard = HazardFor(a_spell)) {
			(void)VmBridge::PlaceHazardAt(hazard, a_caster, spawn);
		}

		if (cfg.Verbose()) {
			const auto& live = g_cores.back();
			REX::DEBUG(
				"[Flail] launched {} m={:.0f} L={:.0f} ({} emitter(s){}{}).",
				a_spell->GetFullName(),
				live.mass,
				live.length,
				live.emitters,
				live.singularity ? ", singularity" : "",
				twine ? ", twined" : "");
		}

		Construct::Spawn(a_caster, cfg.FlailDuration());
		return true;
	}

	void Update(float a_seconds)
	{
		if (g_cores.empty() || a_seconds <= 0.0f) {
			return;
		}

		const auto& cfg = Config::Get();
		const bool  spinning = cfg.FlailSpinOnIronSights() && IronSights();
		float       tickMax = 0.0f;
		RE::NiPoint3 pairVel{};
		bool         havePairVel = false;

		for (auto it = g_cores.begin(); it != g_cores.end();) {
			auto& core = *it;
			core.remaining -= a_seconds;
			if (core.remaining <= 0.0f) {
				auto* caster = core.caster ? RE::TESForm::LookupByID<RE::Actor>(core.caster) : nullptr;
				ConvertLeftover(core, caster);
				it = g_cores.erase(it);
				continue;
			}

			auto* caster = core.caster ? RE::TESForm::LookupByID<RE::Actor>(core.caster) : nullptr;
			if (!caster) {
				ConvertLeftover(core, nullptr);
				it = g_cores.erase(it);
				continue;
			}

			for (auto& entry : core.immune) {
				entry.remaining -= a_seconds;
			}

			const bool twined = core.twineId != 0;
			const bool twineLeader = twined && Twining::IsLeader(core.twineId);
			if (twined && twineLeader) {
				core.pos = core.center;
			}

			const auto from = core.pos;
			const auto anchor = AnchorOf(caster);
			if (!twined || twineLeader) {
				auto radial = core.pos - anchor;
				radial.z = 0.0f;
				if (radial.Unitize() > 0.0f) {
					if (spinning) {
						const RE::NiPoint3 tangent{ -radial.y, radial.x, 0.0f };
						core.vel = core.vel + (tangent * (Metric(cfg.FlailSpinAccel()) * a_seconds));
						const float dist = from.GetDistance(anchor);
						if (dist < core.length * 0.9f) {
							core.vel = core.vel + (radial * (Metric(cfg.FlailSpinAccel()) * 0.35f * a_seconds));
						}
					}
				}

				core.vel.z -= Metric(cfg.FlailGravity()) * a_seconds;
				core.vel = core.vel * std::exp(-cfg.FlailDamping() * a_seconds);

				const float speed = LengthOf(core.vel);
				if (speed > Metric(cfg.FlailMaxSpeed()) && speed > 0.0f) {
					core.vel = core.vel * (Metric(cfg.FlailMaxSpeed()) / speed);
				}

				core.pos = core.pos + (core.vel * a_seconds);
				Constrain(core, anchor);
				core.center = core.pos;
				const float dirSpeed = LengthOf(core.vel);
				if (dirSpeed > 0.0001f) {
					core.dir = core.vel * (1.0f / dirSpeed);
				}
				if (twineLeader) {
					pairVel = core.vel;
					havePairVel = true;
				}
			}

			if (twined) {
				const auto off = Twining::Tick(core.twineId, core.center, core.dir, a_seconds);
				core.pos = core.center + off;
				if (!twineLeader && havePairVel) {
					core.vel = pairVel;
				}
			}

			if(!LiveProjectile::AdvanceSpan(core.cable,caster,anchor,core.pos,a_seconds,core.length,core.heldMat)) {
                ConvertLeftover(core,caster);
                it=g_cores.erase(it);
                continue;
            }
            if(core.cable.line.wrapped)
                core.vel=core.vel*std::exp(-a_seconds*core.cable.load*2.f);
            tickMax = std::max(tickMax, from.GetDistance(core.pos));

			SweepHits(core, caster, from, core.pos);
			Drink(core, caster, a_seconds);
			Pull(core, caster, a_seconds);
			DragWrapped(core, caster, a_seconds);

			core.sinceTrail += a_seconds;
			if (core.sinceTrail >= cfg.FlailTrailInterval()) {
				core.sinceTrail = 0.0f;
				Trail(core, caster);
			}

			++it;
		}

		g_tickTravel += tickMax;
	}

	std::size_t Count()
	{
		return g_cores.size();
	}

	float ConsumeTravel()
	{
		const float travelled = g_tickTravel;
		g_tickTravel = 0.0f;
		return travelled;
	}

	void Clear()
	{
		for (auto& core : g_cores) {
			DropTwine(core);
		}
		g_cores.clear();
		g_tickTravel = 0.0f;
	}

	void Collapse()
	{
		for (auto& core : g_cores) {
			auto* caster = core.caster ? RE::TESForm::LookupByID<RE::Actor>(core.caster) : nullptr;
			ConvertLeftover(core, caster);
		}
		Clear();
	}
}
