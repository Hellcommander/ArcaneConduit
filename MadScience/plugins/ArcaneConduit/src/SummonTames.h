#pragma once

#include <cstdint>
#include <string_view>

namespace RE
{
	class Actor;
	class TESNPC;
}

// Flux tames (user design, 2026-12-14). Summons give access to creatures that no longer exist or
// are made by magic. Each creature has its own tier, base power and Essence cost curve; the spell
// or trigger that summons it sets access and the cast's power. Data: SummonTames.json (MadScience
// folder, else ArcaneConduit/spells in the game folder).
//
// Level classes: a summon spawns as a session-only copy of its creature with the class level
// (SFCF::DynamicForms::Engine::CloneTemporary). Xeno Master reads that level when it catches the
// summon and keeps only the number, plus race, scale and skin from the original records, so a
// caught companion never depends on the copy (user rule: a captured copy gives its original form).
namespace ARC::SummonTames
{
	struct Plan
	{
		bool          valid{ false };
		bool          clone{ true };
		float         power{ 1.f };
		std::uint16_t level{ 0 };
		float         health{ 0.f };
		float         damage{ 1.f };
		float         armor{ 0.f };
		float         essence{ 0.f };
	};

	// a_key: SummonActors body name (spell key); a_npc: the creature's NPC EditorID; a_castMult:
	// the cast's damage multiplier (charge, modifier runes, trigger shot patch).
	[[nodiscard]] Plan For(std::string_view a_key, std::string_view a_npc, float a_castMult);

	// The base to spawn for a plan: a session copy of a_source at the plan's level (reused per
	// source and level), or a_source when the creature is not cloned or the copy fails.
	[[nodiscard]] RE::TESNPC* BaseFor(RE::TESNPC* a_source, const Plan& a_plan);

	// The original record of a copy made by BaseFor; a_npc itself otherwise.
	[[nodiscard]] RE::TESNPC* SourceOf(RE::TESNPC* a_npc);

	// Health, attack damage and armour of the plan, applied once to the spawned summon.
	void Apply(RE::Actor* a_body, const Plan& a_plan);

	// Re-read SummonTames.json on the next use.
	void Reload();
}
