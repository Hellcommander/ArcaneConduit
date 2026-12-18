#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::Imbue
{
	// Coat a melee/bash (or Magi-Tech launcher shot) with the branch payload.
	//
	// TESHitEvent::GetEventSource is Address Library ID 64141 (same TLS
	// singleton shape as TESLoadGameEvent). Vanilla Conduit gun shots carry
	// a projectile FormID and are ignored; bash does not. Magi-Tech melee
	// (KW_MagitechMelee) spends on the same bash path. Magi-Tech launcher
	// (KW_MagitechLauncher) spends on the projectile hit — the ammo is the
	// lob. Dual-cast payloads ride each strike. Extra emitters are extra
	// charges that split LastCost; leftover essence TickLife's so a
	// waited-out coat is a whimper and a mid-fight swap is a bang.

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr);

	void Install();
	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	void Collapse();
	void Clear();
}
