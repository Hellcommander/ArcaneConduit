#pragma once

#include "RE/N/NiPoint.h"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::Orbit
{
	// Grid modifier, not a catalog SPEL and not Flight's Arc_Behavior_Orbit.
	// When a branch carries +Orbit, spawned plugin bodies are captured into a
	// circular path around the caster, combat target, or last hit. Charge,
	// attract/repel, and detonate-on-exit come from other runes on the same
	// branch. Orbiting (extra count) is a different modifier. Hydra pays extra
	// motes into the ring on capture (and on strike/break if capture did not
	// already grow). Not Cluster scatter.

	struct Seed
	{
		RE::Actor*                         caster{ nullptr };
		RE::SpellItem*                     spell{ nullptr };
		const std::vector<RE::SpellItem*>* payloads{ nullptr };
		RE::NiPoint3                       pos;
		RE::NiPoint3                       dir;
		float                              mass{ 28.0f };
		float                              speed{ 0.0f };
		float                              hitRadius{ 36.0f };
		float                              remaining{ 0.0f };
	};

	void BeginCast(std::string_view a_hint, RE::Actor* a_caster, RE::SpellItem* a_spell);

	[[nodiscard]] bool Wanted();

	// True when this SPEL already orbits on its own keyword (Sentinel Motes,
	// Volt Companion). The modifier must not double-capture those.
	[[nodiscard]] bool SpellAlreadyOrbits(RE::SpellItem* a_spell);

	bool Capture(const Seed& a_seed);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	[[nodiscard]] float TotalPotential();
	float               DrainPotential(float a_fraction);

	[[nodiscard]] float ConsumeTravel();

	void Collapse();
	void Clear();
}
