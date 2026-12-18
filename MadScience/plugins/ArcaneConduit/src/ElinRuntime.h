#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::ElinRuntime
{
	// ElinRuntime — SFSE home for MagicPlus / CustomRaceClassCreator ports.
	//
	// Elin is tile / turn-based. These SPELs are rewritten as real-time Conduit
	// gun deliveries in C++ (not Papyrus). One module claims Arc_Behavior_Elin;
	// per-spell profiles in ElinProfiles.json pick bolt / field / beam /
	// breath / bloom / cloak / ward / summon. Unique MaterialID + HAZD come
	// from the [Spells] tray.
	//
	// Distinct from Flight (shape keywords only) and from family modules like
	// VineOrb / DragonBreath (single authored fantasy).

	void Init();

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	// The spell's ElinProfiles.json mode: "bolt", "field", "beam", "breath", "bloom",
	// "cloak", "ward" or "summon". Only "beam" reads the held trigger (Behaviour.cpp).
	[[nodiscard]] const char* ModeName(RE::SpellItem* a_spell);

	void Collapse();
	void Clear();
}
