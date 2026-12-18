#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::Voltspike
{
	// Voltspike — discrete electric bolt base delivery.
	//
	// Fast plugin point-mass bolts. Each hit can pierce (contacts left) and
	// chain-hop nearby hostiles. Distinct from Arcbolt (engine CastSpell),
	// Ion Lance (Flight Pierce), and Conductor Stream (hold cascade).
	//
	// Claim: Arc_Behavior_Voltspike and/or Editor ID Arc_Spell_Voltspike
	// (see [Voltspike] CK notes in ArcaneConduit.ini).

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
