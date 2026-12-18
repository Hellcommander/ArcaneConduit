#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::Ward
{
	// Timed warding: a short native window that catches incoming shot energy
	// and sends that same energy back.
	//
	// This cannot live in Papyrus. A parry window is a few hundred milliseconds;
	// a quest timer or OnHit script runs on the VM's cadence, which is already
	// late by the time the health has been taken. The plugin samples the
	// caster's health every graphics frame on the SFSE main-thread tick, restores
	// what it can still afford, and applies that amount to the attacker through
	// Kinetics -- no script is in that loop.
	//
	// Starfield's leftover TES ward (WardPower, CombatMagicCasterWard) absorbs
	// *spell* magnitude. Combat here is guns, so that pipeline would catch
	// nothing. Health-delta is the shot energy the engine actually applied.
	//
	// Honesty:
	//   redirected damage <= health the plate restored
	// Extra emitters thicken the budget linearly and widen the window as sqrt.
	// Recasting replaces the plate; there is only one.
	// Dual-cast payloads ride the return hit, which is how a fire loadout fused
	// into a ward burns whoever just shot you.
	// Iron sights hold the window open by paying essence, same as the flail.
	// Overheat sear is not caught -- that drawback has to land.

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr);

	// Per-frame. Must be the SFSE tick, not the Papyrus fallback.
	void Update(float a_seconds);

	// A shield cloak also catches the opening hit. Only the cloak pays for ADS upkeep.
	void OpenShieldWindow(RE::Actor* a_caster, RE::SpellItem* a_spell, std::uint32_t a_projectiles);

	[[nodiscard]] std::size_t Count();

	void Collapse();
	void Clear();
}
