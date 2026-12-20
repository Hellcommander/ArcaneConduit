#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>
#include <string_view>

namespace RE
{
	class Actor;
	class NiPoint3;
	class SpellItem;
}

namespace ARC::FluxRuntime
{
	// FluxRuntime — SFSE home for MagicPlus / CustomRaceClassCreator ports.
	//
	// Flux is tile / turn-based. These SPELs are rewritten as real-time Conduit
	// gun deliveries in C++ (not Papyrus). One module claims Arc_Behavior_Flux;
	// per-spell profiles in ImportedSpellProfiles.json pick bolt / field / beam /
	// breath / bloom / cloak / ward / summon. Unique MaterialID + HAZD come
	// from the [Spells] tray.
	//
	// Distinct from Flight (shape keywords only) and from family modules like
	// VineOrb / DragonBreath (single authored fantasy).

	void Init();
	bool SummonAt(RE::Actor* caster, std::string_view id, const RE::NiPoint3& point);

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	// The spell's ImportedSpellProfiles.json mode: "bolt", "field", "beam", "breath", "bloom",
	// "cloak", "ward" or "summon". Only "beam" reads the held trigger (Behaviour.cpp).
	[[nodiscard]] const char* ModeName(RE::SpellItem* a_spell);

	void Collapse();
	void Clear();
}
