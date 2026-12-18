#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::ConductorStream
{
	// Conductor Stream — superior Tesla Cannon channel.
	//
	// Hold-to-channel muzzle current solved by ARC::ArcPath (jagged polyline
	// + branches + MaterialID / instability). Chain-hops conductive-biased
	// hostiles each tick. Distinct from Wave Beam (Sustained Arc clean line)
	// and from Lightning Orb (drifting ball). Electric Orb stays trigger-only.
	//
	// Claim: Arc_Behavior_ConductorStream keyword, and/or Editor ID match
	// (default Arc_Spell_ConductorStream). Author the KYWD + SPEL in CK;
	// C++ routes by keyword or Editor ID so a Beam-tagged SPEL can still
	// be claimed here if Spells checks this module before Wave.

	void Init();

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	void Collapse();
	void Clear();
}
