#pragma once

#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::FieldDelivery { struct Impact; }

namespace ARC::ChainTether
{
	// Anchorchain: hook the nearest hostile, jump to more, and wrench each link
	// toward the one before it. The hooks then stay attached so the player can
	// reel them in (see Tether), which is where most of the damage comes from.
	//
	// a_projectiles is the branch's projectile count. Every extra projectile is
	// another tether on the same bodies, and tether impulses superpose, so the
	// count raises the force on each link rather than merely repeating the hit.
	// It also widens the hook budget, so a multi-projectile chain reaches
	// further into a crowd.
	//
	// a_payloads are extra SPELs applied to every hooked body alongside
	// a_spell. This is how a dual-cast mutation reaches the chain's victims:
	// the chain supplies the delivery, and the other loadout's element rides
	// along on each link. Fusing a fire loadout into a chain one is what makes
	// the chains burn, and it needs no new records because the element was
	// always a separate spell from the delivery.
	//
	// Returns true if at least the first hook landed. The SPEL still applies to
	// every hooked target so the visual and status payload is not skipped.
	bool Fire(
		RE::Actor*                          a_caster,
		RE::SpellItem*                      a_spell,
		std::uint32_t                       a_projectiles = 1,
		const std::vector<RE::SpellItem*>*  a_payloads = nullptr,
		const FieldDelivery::Impact*         impact = nullptr,
		RE::Actor*                          struck = nullptr);
}
