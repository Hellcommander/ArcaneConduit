#pragma once

namespace ARC::FieldDelivery { struct Impact; }

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::Boost
{
	// Native BoostpackEffect (archetype 48) as a Conduit delivery.
	//
	// The engine effect is the suit's thrust ability: it keys BoostpackFuel
	// and the high/low-g dampening AVs. CombatMagicCasterDash is the AI
	// proof that a dash caster already exists. This module does not invent
	// a new archetype ID.
	//
	//   Arc_Behavior_Dash   tap: TranslateTo along aim (dash-cast). Iron
	//                       sights: hold altitude and tick a beam along
	//                       look (hover-beam). Dual-cast payloads ride the
	//                       wake and the beam. Recast replaces.
	//
	// Motion::Push is not used on the player -- SetPosition fights the
	// camera -- so the body is flown with ObjectReference.TranslateTo, the
	// same native interpolation the engine already uses. High-g worlds
	// shorten the dash via BoostpackHighGravityDampeningMult; low-g via
	// the low-g sibling. Essence pays the cast; BoostpackFuel drains only
	// when the actor actually has some.

	void Init();

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr,
		const FieldDelivery::Impact* impact = nullptr);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	void Collapse();
	void Clear();
}
