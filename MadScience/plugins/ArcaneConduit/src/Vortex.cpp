#include "RiftVisuals.h"
#include "Vortex.h"

#include "Audio.h"
#include "Config.h"
#include "Construct.h"
#include "FrameBudget.h"
#include "Havok.h"
#include "Host.h"
#include "Kinetics.h"
#include "Liquid.h"
#include "Flight.h"
#include "MagmaOrb.h"
#include "MaterialFx.h"
#include "Motion.h"
#include "PlanetContext.h"
#include "Saw.h"
#include "SurfaceFlow.h"
#include "Targeting.h"
#include "VisualFx.h"
#include "WaveField.h"

#include "RE/A/Actor.h"
#include "RE/B/BSContainer.h"
#include "RE/N/NiPoint.h"
#include "RE/P/Projectile.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectCELL.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

namespace ARC::Vortex
{
	namespace
	{
		constexpr float kChest = 80.0f;

		struct Caught
		{
			RE::TESFormID id{ 0 };
			float         orbitR{ 0.0f };
			float         angle{ 0.0f };
			float         speed{ 0.0f };
		};

		struct Entity
		{
			RE::TESFormID caster{ 0 };
			RE::TESFormID spell{ 0 };
			RE::NiPoint3  pos;
			RE::NiPoint3  velocity;
			float         inner{ 210.0f };
			float         outer{ 700.0f };
			float         strength{ 90.0f };
			float         alpha{ 1.6f };
			float         omegaMax{ 6.0f };
			float         epsilon{ 8.0f };
			float         maxImpulse{ 180.0f };
			float         age{ 0.0f };
			float         life{ 3.0f };
			float         rampUp{ 0.30f };
			float         decay{ 0.70f };
			float         damage{ 0.0f };
			float         boltWait{ 0.0f };
			float         boltInterval{ 0.55f };
			float         paintAcc{ 0.0f };
			std::uint32_t flags{ 0 };
			std::uint32_t material{ 0 };
			std::uint32_t loopSound{ 0 };
			bool          live{ false };
			std::vector<Caught> caught;
		};

		std::vector<Entity> g_pool;
		float                g_acc{ 0.0f };

		[[nodiscard]] RE::NiPoint3 Cross(const RE::NiPoint3& a_a, const RE::NiPoint3& a_b)
		{
			return {
				a_a.y * a_b.z - a_a.z * a_b.y,
				a_a.z * a_b.x - a_a.x * a_b.z,
				a_a.x * a_b.y - a_a.y * a_b.x
			};
		}

		[[nodiscard]] float Length2D(const RE::NiPoint3& a_v)
		{
			return std::sqrt(a_v.x * a_v.x + a_v.y * a_v.y);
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

		[[nodiscard]] bool HasFlag(std::uint32_t a_flags, Flag a_bit)
		{
			return (a_flags & static_cast<std::uint32_t>(a_bit)) != 0;
		}

		[[nodiscard]] float RampFactor(float a_age, float a_life, float a_up, float a_down)
		{
			if (a_life <= 0.0f) {
				return 0.0f;
			}
			const float up = (std::max)(0.05f, a_up);
			const float down = (std::max)(0.05f, a_down);
			if (a_age < up) {
				return std::clamp(a_age / up, 0.0f, 1.0f);
			}
			const float tail = a_life - a_age;
			if (tail < down) {
				return std::clamp(tail / down, 0.0f, 1.0f);
			}
			return 1.0f;
		}

		[[nodiscard]] bool MayYank(RE::Actor* a_caster, RE::Actor* a_actor, bool a_hurtsCaster)
		{
			if (!a_caster || !a_actor || a_actor->IsDead()) {
				return false;
			}
			if (a_actor == a_caster) {
				return a_hurtsCaster;
			}
			return a_actor->IsHostileToActor(a_caster);
		}

		[[nodiscard]] float Resist(float a_mass)
		{
			const float ref = (std::max)(8.0f, Config::Get().VortexMassRef());
			return ref / (ref + (std::max)(8.0f, a_mass));
		}

		[[nodiscard]] RE::NiPoint3 ClampImpulse(RE::NiPoint3 a_kick, float a_max)
		{
			const float cap = (std::max)(1.0f, a_max);
			const float len = a_kick.Length();
			if (len > cap) {
				a_kick *= cap / len;
			}
			return a_kick;
		}

		[[nodiscard]] float RadialGain(
			float a_r,
			float a_inner,
			float a_outer,
			float a_alpha,
			float a_eps,
			bool  a_linear)
		{
			if (a_outer <= 1.0f || a_r > a_outer) {
				return 0.0f;
			}
			if (a_linear) {
				return std::clamp(1.0f - (a_r / a_outer), 0.0f, 1.0f);
			}
			const float core = (std::max)(1.0f, a_inner);
			const float denom = std::pow((std::max)(a_r, 0.001f) + a_eps, (std::max)(1.0f, a_alpha));
			float gain = 1.0f / (std::max)(denom, 0.001f);
			const float rim = 1.0f / std::pow(a_outer + a_eps, (std::max)(1.0f, a_alpha));
			gain = (std::max)(0.0f, gain - rim);
			const float peak = 1.0f / std::pow(core + a_eps, (std::max)(1.0f, a_alpha));
			if (peak > rim) {
				gain /= (peak - rim);
			}
			if (a_r < a_inner && a_inner > 1.0f) {
				gain = (std::max)(gain, 0.85f);
			}
			return std::clamp(gain, 0.0f, 1.0f);
		}

		[[nodiscard]] RE::NiPoint3 LobeOffset(const Entity& a_v, std::uint32_t a_i, float a_phase)
		{
			const float ang = (6.28318530718f / 3.0f) * static_cast<float>(a_i) + a_phase;
			const float r = a_v.outer * 0.32f;
			return { std::cos(ang) * r, std::sin(ang) * r, 0.0f };
		}

		void NudgePluginRounds(const ForceDesc& a_desc, float a_accel)
		{
			const auto skip = 0u;
			Flight::Nudge(
				a_desc.pos, a_desc.outerRadius, a_accel, a_desc.dt, Flight::NudgeKind::Attract, skip, skip);
			Flight::Nudge(
				a_desc.pos, a_desc.outerRadius, a_accel * 0.55f, a_desc.dt, Flight::NudgeKind::Spin, skip, skip);
			MagmaOrb::Nudge(
				a_desc.pos, a_desc.outerRadius, a_accel, a_desc.dt, MagmaOrb::NudgeKind::Attract, skip, skip);
			Saw::Nudge(
				a_desc.pos, a_desc.outerRadius, a_accel, a_desc.dt, Saw::NudgeKind::Attract, skip, skip);
			Saw::Nudge(
				a_desc.pos, a_desc.outerRadius, a_accel * 0.45f, a_desc.dt, Saw::NudgeKind::Spin, skip, skip);
		}

		void PullActors(RE::Actor* a_caster, const ForceDesc& a_desc, float a_phase)
		{
			const auto caught = Targeting::ActorsNearPoint(
				a_caster, a_desc.pos, a_desc.outerRadius, a_desc.hurtsCaster ? nullptr : a_caster);
			const auto budget = FrameBudget::ScaleCount(
				static_cast<std::uint32_t>(Config::Get().VortexMaxObjects()), 2);
			const float height = a_desc.outerRadius * 0.55f;
			const auto  up = RE::NiPoint3{ 0.0f, 0.0f, 1.0f };
			float       omegaSign = 1.0f;
			if (HasFlag(a_desc.flags, Flag::Chaotic)) {
				omegaSign = (std::sin(a_phase * 11.0f) >= 0.0f) ? 1.0f : -1.0f;
			}

			std::uint32_t n = 0;
			for (auto* actor : caught) {
				if (n >= budget) {
					break;
				}
				if (!MayYank(a_caster, actor, a_desc.hurtsCaster)) {
					continue;
				}
				auto delta = a_desc.pos - actor->GetPosition();
				const float vertical = std::abs(delta.z);
				if (vertical > height) {
					continue;
				}
				const float r = Length2D(delta);
				if (r > a_desc.outerRadius) {
					continue;
				}
				delta.z *= 0.35f;
				if (delta.Unitize() <= 0.0f) {
					continue;
				}
				const float gain = RadialGain(
					r, a_desc.innerRadius, a_desc.outerRadius, a_desc.alpha, a_desc.epsilon, a_desc.linearFalloff);
				if (gain <= 0.0f) {
					continue;
				}
				const float mass = Kinetics::MassOf(actor);
				const float radial = a_desc.strength * gain * Resist(mass);
				auto tangent = Cross(up, delta);
				if (tangent.Unitize() <= 0.0f) {
					tangent = { 0.0f, 0.0f, 0.0f };
				}
				const float spin = a_desc.omegaMax * omegaSign * (1.0f - std::clamp(r / a_desc.outerRadius, 0.0f, 1.0f));
				auto kick = (delta * radial) + (tangent * spin * 18.0f);
				kick *= a_desc.dt;
				kick = ClampImpulse(kick, a_desc.maxImpulse);
				if (kick.Length() <= 0.0f) {
					continue;
				}
				Motion::Limp(actor);
				Motion::Push(actor, kick);
				Kinetics::Track(actor, a_caster);
				if (HasFlag(a_desc.flags, Flag::Parasitic) && a_desc.damage > 0.0f) {
					MaterialFx::Wound(actor, a_desc.damage * gain * a_desc.dt * 0.35f, a_desc.material);
				}
				++n;
			}
		}

		void SteerProjectile(RE::Projectile* a_proj, const ForceDesc& a_desc, float a_omegaSign)
		{
			if (!a_proj) {
				return;
			}
			auto delta = a_desc.pos - a_proj->GetPosition();
			delta.z *= 0.25f;
			const float r = Length2D(delta);
			if (r > a_desc.outerRadius || delta.Unitize() <= 0.0f) {
				return;
			}
			const float gain = RadialGain(
				r, a_desc.innerRadius, a_desc.outerRadius, a_desc.alpha, a_desc.epsilon, a_desc.linearFalloff);
			auto tangent = Cross(RE::NiPoint3{ 0.0f, 0.0f, 1.0f }, delta);
			if (tangent.Unitize() <= 0.0f) {
				tangent = {};
			}
			const float drag = 1.0f - std::clamp(0.55f * gain * a_desc.dt * 8.0f, 0.0f, 0.85f);
			auto vel = a_proj->velocity;
			vel *= drag;
			vel += (delta * (a_desc.strength * gain * 0.08f) + tangent * (a_desc.omegaMax * a_omegaSign * 12.0f)) * a_desc.dt;
			a_proj->velocity = vel;
			a_proj->movementDirection = vel;
			if (vel.Unitize() > 0.0f) {
				a_proj->movementDirection = vel;
			}
		}

		void PullProjectiles(RE::Actor* a_caster, const ForceDesc& a_desc, float a_phase)
		{
			if (!a_caster || !a_desc.projectiles) {
				return;
			}
			auto* cell = a_caster->parentCell;
			if (!cell) {
				return;
			}
			float omegaSign = 1.0f;
			if (HasFlag(a_desc.flags, Flag::Chaotic)) {
				omegaSign = (std::sin(a_phase * 11.0f) >= 0.0f) ? 1.0f : -1.0f;
			}
			const auto budget = FrameBudget::ScaleCount(
				static_cast<std::uint32_t>(Config::Get().VortexMaxObjects()), 2);
			std::uint32_t n = 0;
			cell->ForEachReferenceInRange(
				RE::NiPoint3A(a_desc.pos.x, a_desc.pos.y, a_desc.pos.z),
				a_desc.outerRadius,
				[&](const RE::NiPointer<RE::TESObjectREFR>& a_ref) {
					if (!a_ref || n >= budget) {
						return RE::BSContainer::ForEachResult::kStop;
					}
					auto* proj = a_ref->As<RE::Projectile>();
					if (proj && !proj->IsDisabled() && !proj->IsDeleted()) {
						SteerProjectile(proj, a_desc, omegaSign);
						++n;
						return RE::BSContainer::ForEachResult::kContinue;
					}
					if (!a_desc.debris || FrameBudget::SkipCosmetic()) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					if (a_ref->As<RE::Actor>() || !Havok::HasBody(a_ref.get())) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					auto delta = a_desc.pos - a_ref->GetPosition();
					const float r = Length2D(delta);
					if (r > a_desc.outerRadius || delta.Unitize() <= 0.0f) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					const float gain = RadialGain(
						r,
						a_desc.innerRadius,
						a_desc.outerRadius,
						a_desc.alpha,
						a_desc.epsilon,
						a_desc.linearFalloff);
					auto kick = delta * (a_desc.strength * gain * 0.25f * a_desc.dt);
					kick = ClampImpulse(kick, a_desc.maxImpulse);
					(void)Havok::Drive(a_ref.get(), kick);
					++n;
					return RE::BSContainer::ForEachResult::kContinue;
				});
		}

		void CaptureTick(Entity& a_v, float a_dt, float a_phase)
		{
			auto* caster = a_v.caster ? RE::TESForm::LookupByID<RE::Actor>(a_v.caster) : nullptr;
			if (!caster) {
				return;
			}
			auto* cell = caster->parentCell;
			if (!cell) {
				return;
			}
			const float capture = Config::Get().VortexCaptureSpeed();
			cell->ForEachReferenceInRange(
				RE::NiPoint3A(a_v.pos.x, a_v.pos.y, a_v.pos.z),
				a_v.inner * 1.15f,
				[&](const RE::NiPointer<RE::TESObjectREFR>& a_ref) {
					if (!a_ref || a_v.caught.size() >= Config::Get().VortexMaxCaught()) {
						return RE::BSContainer::ForEachResult::kStop;
					}
					auto* proj = a_ref->As<RE::Projectile>();
					if (!proj || proj->IsDisabled() || proj->IsDeleted()) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					const auto id = proj->GetFormID();
					for (const auto& held : a_v.caught) {
						if (held.id == id) {
							return RE::BSContainer::ForEachResult::kContinue;
						}
					}
					float speed = proj->velocity.Length();
					if (speed <= 1.0f) {
						speed = proj->movementDirection.Length();
					}
					if (speed > capture) {
						return RE::BSContainer::ForEachResult::kContinue;
					}
					Caught held;
					held.id = id;
					auto off = a_ref->GetPosition() - a_v.pos;
					held.orbitR = (std::max)(24.0f, Length2D(off));
					held.angle = std::atan2(off.y, off.x);
					held.speed = speed;
					if (HasFlag(a_v.flags, Flag::VoidTouched)) {
						auto hop = RE::NiPoint3{
							std::sin(a_phase * 7.1f) * 80.0f,
							std::cos(a_phase * 5.3f) * 80.0f,
							0.0f
						};
						proj->velocity += hop;
					}
					a_v.caught.push_back(held);
					Audio::Play("field_open", a_ref->GetPosition(), false);
					return RE::BSContainer::ForEachResult::kContinue;
				});

			const float omega = a_v.omegaMax * (HasFlag(a_v.flags, Flag::Chaotic) ? -1.0f : 1.0f);
			for (auto it = a_v.caught.begin(); it != a_v.caught.end();) {
				auto* proj = RE::TESForm::LookupByID<RE::Projectile>(it->id);
				if (!proj || proj->IsDisabled() || proj->IsDeleted()) {
					it = a_v.caught.erase(it);
					continue;
				}
				it->orbitR = (std::max)(12.0f, it->orbitR - 48.0f * a_dt);
				it->angle += omega * a_dt;
				const auto want = a_v.pos + RE::NiPoint3{
					std::cos(it->angle) * it->orbitR,
					std::sin(it->angle) * it->orbitR,
					12.0f
				};
				auto vel = (want - proj->GetPosition()) * (1.0f / (std::max)(a_dt, 0.008f));
				vel = ClampImpulse(vel, a_v.maxImpulse * 4.0f);
				proj->velocity = vel;
				if (vel.Unitize() > 0.0f) {
					proj->movementDirection = vel;
				}
				++it;
			}
		}

		void ReleaseCaught(Entity& a_v, bool a_destroyWeak)
		{
			auto* caster = a_v.caster ? RE::TESForm::LookupByID<RE::Actor>(a_v.caster) : nullptr;
			for (auto& held : a_v.caught) {
				auto* proj = RE::TESForm::LookupByID<RE::Projectile>(held.id);
				if (!proj) {
					continue;
				}
				auto radial = proj->GetPosition() - a_v.pos;
				if (radial.Unitize() <= 0.0f) {
					radial = { 0.0f, 1.0f, 0.0f };
				}
				auto tangent = Cross(RE::NiPoint3{ 0.0f, 0.0f, 1.0f }, radial);
				if (tangent.Unitize() <= 0.0f) {
					tangent = { 0.0f, 1.0f, 0.0f };
				}
				const float dump = a_v.strength * 0.35f + (HasFlag(a_v.flags, Flag::VoidTouched) ? 40.0f : 0.0f);
				auto vel = (tangent * (a_v.omegaMax * 40.0f)) + (radial * dump);
				proj->velocity = vel;
				if (a_destroyWeak && held.speed < Config::Get().VortexCaptureSpeed() * 0.35f) {
					const auto pos = proj->GetPosition();
					(void)proj->TurnOff(caster, true);
					MaterialFx::HitWorld(pos, a_v.material, 48.0f, a_v.damage * 0.40f);
				}
			}
			a_v.caught.clear();
		}

		void BoltTick(Entity& a_v, float a_dt, float a_phase)
		{
			if (a_v.damage <= 1.0f || a_v.outer < a_v.inner * 1.8f) {
				return;
			}
			a_v.boltWait -= a_dt;
			if (a_v.boltWait > 0.0f) {
				return;
			}
			a_v.boltWait = a_v.boltInterval;
			auto* caster = a_v.caster ? RE::TESForm::LookupByID<RE::Actor>(a_v.caster) : nullptr;
			if (!caster) {
				return;
			}
			const auto victims = Targeting::ActorsNearPoint(caster, a_v.pos, a_v.outer, caster);
			for (auto* actor : victims) {
				if (!MayYank(caster, actor, false)) {
					continue;
				}
				const float mul = HasFlag(a_v.flags, Flag::VoidTouched) ? 1.30f : 1.0f;
				MaterialFx::Wound(actor, a_v.damage * 0.22f * a_phase * mul, a_v.material);
				if (!FrameBudget::SkipCosmetic()) {
					VisualFx::OverlayBurst(actor->GetPosition(), a_v.material, 0.35f);
				}
				break;
			}
		}

		void Paint(Entity& a_v, float a_dt, float a_phase)
		{
			if (FrameBudget::SkipCosmetic()) {
				Audio::Move(a_v.loopSound, a_v.pos);
				return;
			}
			a_v.paintAcc += a_dt;
			if (a_v.paintAcc >= 0.12f) {
				a_v.paintAcc = 0.0f;
				const auto count = FrameBudget::ScaleCount(
					static_cast<std::uint32_t>(10.0f * a_phase * FrameBudget::ParticleMul()), 2);
				VisualFx::Overlay(
					a_v.pos,
					RE::NiPoint3{ 0.0f, 0.0f, 1.0f },
					a_v.material ? a_v.material : 7u,
					count,
					70.0f,
					0.40f);
			}
			Audio::Move(a_v.loopSound, a_v.pos);
		}

		void StirWorld(const RE::NiPoint3& a_pos, float a_radius, float a_dt, float a_phase)
		{
			RE::NiPoint3 wind{ 48.0f, 22.0f, -40.0f };
			const float energy = 90.0f * a_dt * a_phase;
			Liquid::Stir(a_pos, a_radius, wind, energy);
			SurfaceFlow::Stir(a_pos, a_radius, wind, energy);
			Host::Stir(a_pos, a_radius, wind, energy);
			if (WaveField::Active() && !FrameBudget::SkipCosmetic()) {
				WaveField::Ingest(a_pos.x, a_pos.y, 0, 0.85f * a_phase);
			}
		}

		void Deactivate(Entity& a_v)
		{
			ReleaseCaught(a_v, true);
			Audio::Release(a_v.loopSound);
			if (!FrameBudget::SkipCosmetic()) {
				VisualFx::OverlayBurst(a_v.pos, a_v.material ? a_v.material : 7u, 0.90f);
				Audio::Play("rift_collapse", a_v.pos, false);
			}
			a_v.live = false;
			a_v.caught.clear();
		}

		[[nodiscard]] Entity* Acquire()
		{
			const auto cap = (std::max)(std::size_t{ 1 }, Config::Get().VortexMaxLive());
			for (auto& slot : g_pool) {
				if (!slot.live) {
					return &slot;
				}
			}
			if (g_pool.size() < cap) {
				g_pool.emplace_back();
				return &g_pool.back();
			}
			auto* oldest = &g_pool.front();
			for (auto& slot : g_pool) {
				if (slot.age > oldest->age) {
					oldest = &slot;
				}
			}
			Deactivate(*oldest);
			return oldest;
		}

		void StepEntity(Entity& a_v, float a_dt)
		{
			a_v.age += a_dt;
			if (a_v.age >= a_v.life) {
				Deactivate(a_v);
				return;
			}
			auto* caster = a_v.caster ? RE::TESForm::LookupByID<RE::Actor>(a_v.caster) : nullptr;
			if (!caster) {
				Deactivate(a_v);
				return;
			}
			a_v.pos = a_v.pos + (a_v.velocity * a_dt);
			const float phase = RampFactor(a_v.age, a_v.life, a_v.rampUp, a_v.decay);
			const float S = a_v.strength * phase;

			ForceDesc desc;
			desc.pos = a_v.pos;
			desc.innerRadius = a_v.inner;
			desc.outerRadius = a_v.outer;
			desc.strength = S;
			desc.alpha = a_v.alpha;
			desc.omegaMax = a_v.omegaMax;
			desc.epsilon = a_v.epsilon;
			desc.maxImpulse = a_v.maxImpulse;
			desc.dt = a_dt;
			desc.damage = a_v.damage;
			desc.flags = a_v.flags;
			desc.material = a_v.material;
			desc.hurtsCaster = Config::Get().VortexHurtsCaster();
			desc.projectiles = true;
			desc.debris = !FrameBudget::SkipCosmetic();

			auto* player = caster;
			const float lod = player->GetPosition().GetDistance(a_v.pos);
			const bool distant = lod > a_v.outer * 4.0f;
			if (HasFlag(a_v.flags, Flag::Fractured)) {
				const float wobble = a_v.age * 3.2f;
				for (std::uint32_t i = 0; i < 3; ++i) {
					desc.pos = a_v.pos + LobeOffset(a_v, i, wobble);
					desc.strength = S * 0.55f;
					if (!distant) {
						ApplyForces(caster, desc);
					}
				}
			} else if (!distant) {
				ApplyForces(caster, desc);
			}

			if (!distant) {
				CaptureTick(a_v, a_dt, a_v.age);
				BoltTick(a_v, a_dt, phase);
			}
			StirWorld(a_v.pos, a_v.outer, a_dt, phase);
			RiftVisuals::Add(RiftVisuals::Kind::Vortex, a_v.pos, FromLegacyUnits(a_v.inner), a_v.age, a_v.life - a_v.age, {0,0,1});
            Paint(a_v, a_dt, phase);
		}
	}

	void ApplyForces(RE::Actor* a_caster, const ForceDesc& a_desc)
	{
		if (!a_caster || a_desc.dt <= 0.0f || a_desc.outerRadius <= 1.0f || a_desc.strength <= 0.0f) {
			return;
		}
		NudgePluginRounds(a_desc, a_desc.strength);
		PullActors(a_caster, a_desc, a_desc.dt);
		if (a_desc.projectiles) {
			PullProjectiles(a_caster, a_desc, a_desc.dt);
		}
	}

	Params Defaults()
	{
		const auto& cfg = Config::Get();
		Params p;
		p.innerRadius = cfg.VortexInnerRadius();
		p.outerRadius = cfg.VortexOuterRadius();
		p.strength = cfg.VortexStrength();
		p.alpha = cfg.VortexAlpha();
		p.omegaMax = cfg.VortexOmegaMax();
		p.lifetime = cfg.VortexLifetime();
		p.rampUp = cfg.VortexRampUp();
		p.decay = cfg.VortexDecay();
		p.maxImpulse = cfg.VortexMaxImpulse();
		p.travelSpeed = cfg.VortexTravelSpeed();
		return p;
	}

	bool Spawn(RE::Actor* a_caster, RE::SpellItem* a_spell, const RE::NiPoint3& a_pos, const Params& a_params)
	{
		if (!a_caster) {
			return false;
		}
		auto* slot = Acquire();
		if (!slot) {
			return false;
		}
		*slot = Entity{};
		slot->live = true;
		slot->caster = a_caster->GetFormID();
		slot->spell = a_spell ? a_spell->GetFormID() : 0;
		slot->pos = a_pos;
		slot->pos.z += FromLegacyUnits(12.0f);
		slot->velocity = a_params.velocity;
		slot->inner = (std::max)(24.0f, a_params.innerRadius);
		slot->outer = (std::max)(slot->inner + 8.0f, a_params.outerRadius);
		slot->strength = PlanetContext::Impulse((std::max)(1.0f, a_params.strength));
		slot->alpha = std::clamp(a_params.alpha, 1.0f, 2.4f);
		slot->omegaMax = a_params.omegaMax;
		slot->epsilon = (std::max)(1.0f, a_params.epsilon);
		slot->maxImpulse = (std::max)(8.0f, a_params.maxImpulse);
		slot->life = (std::max)(0.40f, a_params.lifetime);
		slot->rampUp = (std::max)(0.05f, a_params.rampUp);
		slot->decay = (std::max)(0.05f, a_params.decay);
		slot->damage = a_params.damage;
		slot->boltInterval = (std::max)(0.18f, a_params.boltInterval);
		slot->boltWait = slot->boltInterval * 0.50f;
		slot->flags = a_params.flags;
		slot->material = a_params.material ? a_params.material : Construct::LastMaterial();
		if (a_params.travelSpeed > 1.0f && slot->velocity.Length() <= 1.0f) {
			slot->velocity = Facing(a_caster) * a_params.travelSpeed;
		}
		Audio::Play("field_open", slot->pos, false);
		slot->loopSound = Audio::Play("field_loop", slot->pos, true);
		VisualFx::OverlayBurst(slot->pos, slot->material ? slot->material : 7u, 0.70f);
		if (Config::Get().Verbose()) {
			REX::DEBUG(
				"[Vortex] spawn r={:.0f}/{:.0f} life={:.1f}s flags={:#x}",
				slot->inner,
				slot->outer,
				slot->life,
				slot->flags);
		}
		return true;
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>*,
		const RE::NiPoint3*                a_origin)
	{
		if (!a_caster) {
			return false;
		}
		const auto& cfg = Config::Get();
		Params p;
		p.innerRadius = cfg.VortexInnerRadius();
		p.outerRadius = cfg.VortexOuterRadius();
		p.strength = cfg.VortexStrength();
		p.alpha = cfg.VortexAlpha();
		p.omegaMax = cfg.VortexOmegaMax();
		p.lifetime = cfg.VortexLifetime();
		p.rampUp = cfg.VortexRampUp();
		p.decay = cfg.VortexDecay();
		p.maxImpulse = cfg.VortexMaxImpulse();
		p.travelSpeed = cfg.VortexTravelSpeed();
		const float emitters = static_cast<float>((std::max)(1u, a_projectiles));
		p.outerRadius = PlanetContext::Radius(p.outerRadius * std::sqrt(emitters));
		p.innerRadius = PlanetContext::Radius(p.innerRadius * std::sqrt(emitters));
		p.lifetime = (std::max)(0.40f, p.lifetime / (1.0f + 0.15f * (emitters - 1.0f)));
		p.boltInterval = (std::max)(0.18f, p.boltInterval / (1.0f + 0.35f * (emitters - 1.0f)));
		RE::NiPoint3 pos = a_origin ? *a_origin : a_caster->GetPosition();
		if (!a_origin) {
			if (auto* prey = Targeting::CombatTarget(a_caster)) {
				pos = prey->GetPosition();
			} else {
				pos = a_caster->GetPosition() + Facing(a_caster) * 120.0f;
			}
		}
		pos.z += FromLegacyUnits(kChest) * 0.15f;
		return Spawn(a_caster, a_spell, pos, p);
	}

	void Update(float a_seconds)
	{
		if (a_seconds <= 0.0f) {
			return;
		}
		bool any = false;
		for (const auto& slot : g_pool) {
			if (slot.live) {
				any = true;
				break;
			}
		}
		if (!any) {
			g_acc = 0.0f;
			return;
		}
		g_acc += a_seconds;
		const float step = FrameBudget::FixedStep();
		int          guard = 0;
		while (g_acc >= step && guard < 4) {
			g_acc -= step;
			++guard;
			for (auto& slot : g_pool) {
				if (slot.live) {
					StepEntity(slot, step);
				}
			}
		}
	}

	std::size_t Count()
	{
		std::size_t n = 0;
		for (const auto& slot : g_pool) {
			if (slot.live) {
				++n;
			}
		}
		return n;
	}

	bool Encloses(const RE::NiPoint3& a_pos)
	{
		for (const auto& slot : g_pool) {
			if (!slot.live) {
				continue;
			}
			const float r = slot.outer;
			if (r <= 1.0f) {
				continue;
			}
			auto d = a_pos - slot.pos;
			d.z *= 0.55f;
			if (d.SqrLength() <= r * r) {
				return true;
			}
		}
		return false;
	}

	void Collapse()
	{
		Clear();
	}

	void Clear()
	{
		for (auto& slot : g_pool) {
			if (slot.live) {
				Audio::Release(slot.loopSound);
			}
		}
		g_pool.clear();
		g_acc = 0.0f;
	}
}
