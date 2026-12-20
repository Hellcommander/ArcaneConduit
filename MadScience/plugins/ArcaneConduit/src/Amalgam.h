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

namespace ARC::Amalgam
{
	// Corrupted construct fused from consumed corpses. Arc_Behavior_Amalgam.
	//
	// Conjuration by fabrication, not necromancy: no Actor is spawned and no
	// reanimate archetype is touched. Fire eats one corpse per emitter --
	// one on a bare cast, more only when spell mods add projectiles --
	// nearest first inside the effect area. Inventory is spilled as world
	// items on that spot and stays there. Only the corpse is Disable+Deleted
	// (quest refs still refuse delete). The body is allied to the caster: it
	// seeks and strikes only actors hostile to the player, never the caster
	// or friendlies.
	//
	// Extra projectile mods on this SPEL are more donors, not more creatures.
	// A bare cast welds those donors into one body. Dual-cast fusion is the
	// mutator: the same corpses fragment into a conjoined swarm (one node per
	// donor, at least three) that stay linked by tissue cords, share one
	// health pool, and hunt as a pack. Instability climbs with body count:
	// the pack fractures a new node, then blinks a minion toward prey, then
	// tightens cords. Hits bleed a sliver of essence. They are not extra
	// independent summons and not Actors. LastMaterial / LastSchool and
	// dual-cast payloads overlay the blend. Innate SPELs are harvested from
	// each donor's TESSpellList plus a school / identity mapping. A later
	// trigger Fire absorbs more corpses into the running organism. Death is
	// a mote burst with no corpse.
	//
	// Tick split: TES / Papyrus / MaterialFx stay on the game thread.
	// Steering, merge, split geometry, and durability math run on
	// SFCF::Jobs (snapshot in, command list out). Cached Catalog floats
	// ride the snapshot so the worker never calls into the engine.

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr,
		const FieldDelivery::Impact* impact = nullptr);

	void Update(float a_seconds);
	void Install();
	void Clear();
	void Collapse();

	[[nodiscard]] std::size_t Count();
	[[nodiscard]] float TotalPotential();
	float               DrainPotential(float a_fraction);
}
