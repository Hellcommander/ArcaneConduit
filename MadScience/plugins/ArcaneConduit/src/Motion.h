#pragma once

#include "RE/B/BSCoreTypes.h"
#include "RE/N/NiPoint.h"

#include <cstddef>
#include <cstdint>

namespace RE
{
	class Actor;
	class TESObjectREFR;
}

namespace ARC::Motion
{
	// Native impulse delivery.
	//
	// Every push in the mod -- the tether's reel, the flail's slam, a bloom
	// detonation, a ward's return, a construct bursting -- used to be a Papyrus
	// dispatch to ApplyHavokImpulse or PushActorAway, one VM call per body per
	// tick. This module delivers those pushes in the plugin instead.
	//
	// The engine's impulse entry points are not in the Address Library, so they
	// cannot be called by address. But Actor::SetPosition is *virtual*, which
	// costs no address at all -- the object carries its own vtable -- and the
	// plugin already computes the mass, the impulse and the energy in Kinetics.
	// Mass plus impulse is a velocity, and a velocity plus a frame time is a
	// position, so the plugin has everything an integrator needs and can carry
	// the body itself rather than asking a script to ask Havok.
	//
	// What that buys, beyond dropping the script:
	//   - Pushes superpose properly. Two tethers pulling the same body add
	//     their velocities, which is what Kinetics::Solve already prices.
	//   - Collisions are observed rather than inferred from a timer. The
	//     integrator asks for a position and reads back where the body
	//     actually ended up; a body that did not arrive hit something.
	//   - Drag and gravity are ours, so a long throw is genuinely weaker
	//     instead of nominally so.
	//
	// Ragdolling is the exception and stays on Papyrus. Going limp means
	// changing an actor's life state, and the value that means "ragdoll" is not
	// documented anywhere we can check -- guessing it risks killing actors
	// outright. Limp() is here anyway so that every push in the mod goes
	// through one seam.

	// Reads [Motion] and clears any carried bodies. Call after Config::Load.
	void Init();

	// Pulls a_victim toward a_toward with an impulse in engine units, the same
	// quantity Kinetics::Solve returns. Velocity added is J/m, so a heavy body
	// moves less for the same pull.
	//
	// Returns whether the push was delivered by either path. Falls back to the
	// Papyrus dispatch when native delivery is off or refuses this body, so
	// callers do not branch.
	bool Yank(RE::Actor* a_victim, RE::TESObjectREFR* a_toward, float a_impulse);

	// Adds a_velocity directly, for hold points that are not a reference -- a
	// telekinetic hover, a downward slam, a throw along aim. Native only:
	// the script impulse entry points need a from/toward pair, and inventing
	// one would pull the body the wrong way. Returns false when the body is
	// not carryable so the caller can fall back to Yank toward the caster.
	bool Push(RE::Actor* a_victim, const RE::NiPoint3& a_velocity);

	// Knocks a_actor directly away from a_from. a_force is PushActorAway's
	// designer-facing 1-20 number rather than an impulse, because that is what
	// every existing caller already computes; fShoveSpeed converts it back to
	// the speed it was standing in for.
	bool Shove(RE::TESObjectREFR* a_from, RE::Actor* a_actor, float a_force);

	// Goes limp, so an animated actor stops overriding its own motion. Always
	// the Papyrus path -- see the note above.
	bool Limp(RE::Actor* a_victim);

	// Integrates every carried body and hands it back to the engine once it has
	// slowed below fMinSpeed, run out of fMaxSeconds, or hit something.
	void Update(float a_seconds);

	// Bodies currently carried by the plugin. Exposed to Papyrus so a HUD or a
	// debug script can see which path pushes are taking.
	[[nodiscard]] std::size_t Count();

	[[nodiscard]] bool Carrying(RE::TESFormID a_id);

	void Clear();
}
