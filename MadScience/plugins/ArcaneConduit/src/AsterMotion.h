#pragma once
#include "ConduitVisuals.h"
#include <algorithm>
#include <cmath>

namespace ARC::ConduitVisuals
{
	// The eight ray meshes start at the fully-open pivots. Never show a ray
	// until all hinges reach full travel. Keep both endpoints fixed thereafter.
	struct AsterMotion
	{
		// Hinge travel in radians at Hinge() == 1. At rest the petals form a
		// closed bud; full travel lays them out into the open flower. The art
		// exporter (conduit_orrery.ASTER_TRAVEL) checks sight clearance and
		// places the ray tips for this same value.
		static constexpr float kPetalTravel = 1.6f;

		float progress{}, rays{}, focus{}, phase{}, age{}, start{}, energy{};
		float recall{}, guard{}, marker{};
		float spin{}, speed{}, cage{}, flow{}, drive{}, recoil{};
		bool staged{};

		// Pivot gap is 39 mm. A 7 mm upper bound per side leaves the
		// wavy rims separated even on a fully charged composite.
		float RingOffset(float side) const
		{
			return side * (.007f * Ease(progress / .85f) - .003f * guard)
				- .005f * recoil - .004f * recall;
		}
		float RingAngle(float side) const
		{
			return side * (.32f * std::sin(flow) + 1.16f * progress +
				.40f * guard + .36f * recoil + (fused ? .32f * rays : 0.f));
		}
		float LensOffset() const
		{
			return -.010f * progress - .008f * recall + .004f * recoil;
		}
		float DialAngle() const { return -.52f * cage + 1.3f * progress - .48f * recall; }

		struct Spark { float x, y, z, scale; };
		Spark Particle(int i) const
		{
			const float turn = flow / 6.2831853f + (i % 3) / 3.f;
			float t = turn - std::floor(turn);
			if (recall > 0 || (casting && (kind == Pattern::Self || kind == Pattern::Cloak))) t = 1.f - t;
			const float dir = i < 3 ? 1.f : -1.f;
			const float a = (fused ? dir : 1.f) * (t * 5.3f + flow);
			const float radius = .022f + .008f * std::sin(3.14159265f*t);
			return {dir*radius*std::cos(a), .161f*t, dir*radius*std::sin(a),
				drive*Ease(t/.16f)*Ease((1.f-t)/.16f)};
		}
		bool casting{}, channel{}, fused{};
		Pattern kind{ Pattern::Outward };

		static float Ease(float x)
		{
			x = std::clamp(x, 0.f, 1.f);
			return x * x * (3.f - 2.f * x);
		}

		void Begin(Pattern pattern, float load, bool composite)
		{
			// Repeated ticks of the same stream must not restart the flower.
			if (!(channel && pattern == Pattern::Channel)) {
				start = progress;
				age = 0.f;
			}
			kind = pattern;
			energy = std::clamp(load, 0.f, 1.f);
			casting = true;
			channel = pattern == Pattern::Channel;
			fused = composite;
		}

		void Tick(float dt, bool locked, bool held, bool charging, float charge,
			bool aiming, bool ward, bool cloak, float cadence, bool pairing = false, float moduleCharge = -1.f)
		{
			dt = std::clamp(dt, 0.f, 0.1f);
			if (locked) {
				// Keep orientation when the loom trips. Collapse without firing.
				const float angle = spin, rotation = cage, drift = flow;
				const float fold = std::max(0.f, std::min(.6f, progress) - dt*4.f);
				*this = {};
				spin = angle;
				cage = rotation;
				flow = drift;
				progress = fold;
				return;
			}
			if (staged && moduleCharge < 0.f && casting) {
				// The module just released its construct. Even a short hold
				// finishes drawing the strands before recovery.
				start = progress;
				age = 0.f;
				channel = false;
			}
			staged = moduleCharge >= 0.f && casting;
			phase = std::fmod(phase + dt * cadence, 6.2831853f);
			if (channel && !held && !staged) {
				channel = false;
				age = std::min(age, (1.f - start) * .21f + .09f);
			}
			marker = aiming ? std::min(1.f, marker + dt * 7.f) : 0.f;
			guard += ((ward || cloak ? 1.f : 0.f) - guard) * (1.f - std::exp(-12.f * dt));
			recall = 0.f;
			if (staged) {
				age = 0.f;
				progress = std::clamp(moduleCharge,0.f,1.f);
			} else if (charging || aiming) {
				casting = channel = false;
				fused = charging && pairing && !aiming;
				progress = aiming ? 0.39f * marker : std::clamp(charge, 0.f, 1.f);
			} else if (casting) {
				age += dt;
				const float gather = (1.f - start) * (kind == Pattern::Creature ? .32f :
					kind == Pattern::Turret ? .28f : kind == Pattern::Place ? .26f : .21f);
				const float elapsed = age - gather;
				const float dwell = kind == Pattern::Turret ? .19f : kind == Pattern::Creature ? .15f : .09f;
				if (elapsed < 0.f) {
					progress = start + (1.f - start) * age / gather;
				} else if (channel || elapsed < dwell) {
					progress = 1.f;
				} else {
					// Retract the strands before the hinges move. For self casts
					// the central spell travels back down the chamber.
					const bool inward = kind == Pattern::Self || kind == Pattern::Cloak;
					const float close = (elapsed - dwell) / (inward ? .36f : .22f);
					if (inward) recall = Ease(close);
					progress = .6f * (1.f - Ease(close));
					if (close >= 1.f) casting = fused = false;
				}
			} else {
				fused = false;
				progress = std::max(0.f, std::min(.60f, progress) - dt * 5.f);
			}
			// Rotate the entire flower as a rigid assembly. Ease down when the
			// focus locks, then coast to rest without snapping to a new angle.
			const float torque = Ease(progress / .55f) * (1.f - .85f * Ease((progress - .72f) / .28f));
			const float gear = kind == Pattern::Turret ? .22f * (1.f - Ease(progress / .6f)) :
				kind == Pattern::Creature ? 1.32f : 1.f;
			const float target = (charging || casting || aiming) ? gear * torque * (.9f + .22f * cadence) : 0.f;
			speed += (target - speed) * (1.f - std::exp(-15.f * dt));
			spin = std::fmod(spin + dt * speed, 6.2831853f);
			const float activity = std::max({progress, .36f * marker, .22f * guard,
				casting ? .35f * energy : 0.f});
			drive += (activity - drive) * (1.f - std::exp(-13.f * dt));
			const float impulse = casting && !channel && !staged && kind == Pattern::Outward && progress >= .99f ? 1.f : 0.f;
			recoil += (impulse - recoil) * (1.f - std::exp(-(impulse > 0 ? 32.f : 14.f)*dt));
			flow = std::fmod(flow + dt*(1.15f + drive*(4.f + .36f*cadence)), 6.2831853f);
			cage = std::fmod(cage + dt*(.34f + drive*(1.8f + .13f*cadence)), 157.0796327f);
			rays = Ease((progress - .60f) / .26f);
			focus = Ease((progress - .86f) / .14f);
			if (recall > 0.f) focus = 1.f - Ease((recall - .56f) / .44f);
			if (charging && !aiming && progress >= 1.f) focus *= .94f + .06f * std::cos(phase);
			if (channel && !staged) focus *= .86f + .14f * std::cos(phase);
			if (casting && !channel) focus *= .70f + .30f * energy;
		}

		float Hinge(int i, bool closeView, bool cloak, int order) const
		{
			const int bank = fused ? i % 2 : (i * order) % 4;
			// Opposed pairs lock into a cross, while spirits unfurl in a wave.
			// All hinges still reach the ray pivots at 60% progress.
			const float lag = kind == Pattern::Turret ? (i % 2) * (closeView ? .16f : .28f) :
				kind == Pattern::Creature ? (i % 8) * (closeView ? .017f : .036f) :
				(closeView ? .009f : .024f) * bank;
			const float aperture = Ease((progress - lag) / (.60f - lag));
			const float ripple = cloak ? .19f + .08f * std::sin(phase + .78539816f * i) : .43f;
			return std::max(aperture, guard * ripple);
		}

		float Strand(int i) const
		{
			// Alternate the two banks during composite assembly. Both arrive
			// before the core appears, even when a full charge is held.
			if ((fused || kind == Pattern::Turret) && (i % 2))
				return Ease((progress - .68f) / .18f);
			if (kind == Pattern::Creature) {
				const float lag = .012f * (i % 8);
				return Ease((progress - .60f - lag) / (.26f - lag));
			}
			return rays;
		}
	};
}
