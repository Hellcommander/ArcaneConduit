#pragma once

#include "RE/N/NiPoint.h"

#include <cstdint>

namespace RE
{
	class Actor;
	class TESObjectREFR;
}

namespace ARC::WarpStrike
{
	// PHASE WRAP. One spatial hop per TES / Flight shot: leave a local volume
	// (or max travel), vanish, reappear on the far side of the combat target
	// (mirror) or a fixed distance along the aim (forward). Not screen-edge
	// wrap, not Portal (rupture), not Shrinkwarp, not Dimensional Rift.
	// Wrapped shots cannot wrap again. Invalid exits detonate in place.
	//
	// Hull / shield removal is the living-weapon cost (SWP SetDrain). This
	// module only moves the shot and plays the shimmer.

	enum class Kind : std::uint8_t
	{
		None = 0,
		Wrapped,
		Detonate
	};

	struct Outcome
	{
		Kind         kind{ Kind::None };
		RE::NiPoint3 exit{};
		RE::NiPoint3 dir{};
	};

	using DrainFn = void (*)(RE::TESObjectREFR* a_owner);

	void Arm(bool a_on);
	[[nodiscard]] bool Armed();
	void Clear();
	void SetDrain(DrainFn a_fn);

	[[nodiscard]] RE::TESObjectREFR* OwnerOf(RE::Actor* a_caster);

	[[nodiscard]] Outcome Evaluate(
		RE::Actor*          a_caster,
		RE::TESObjectREFR*  a_target,
		const RE::NiPoint3& a_pos,
		const RE::NiPoint3& a_vel,
		float                a_travelled,
		bool                a_wrapped);

	void Commit(
		RE::TESObjectREFR*  a_owner,
		const RE::NiPoint3& a_from,
		const RE::NiPoint3& a_to);
}
