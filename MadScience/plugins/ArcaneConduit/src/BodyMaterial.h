#pragma once

#include <cstdint>
#include <optional>

namespace RE
{
	class Actor;
}

namespace ARC::BodyMaterial
{
	// Creature / race MaterialID sidecar. Stamp a Catalog name on an NPC or
	// race (INI or hardcoded xeno defaults). Hits drip/soak that reagent;
	// death runs AfterBreak (DeathOf) and split debris that keeps the ID.
	// Not a VFX overlay — GPU emit + mesh morph.

	void Load();
	void Init();
	void Install();
	void Update(float a_seconds);
	void Clear();

	// NPC editor ID, race editor ID, then BodyKeywords. No mesh extra-data.
	[[nodiscard]] std::optional<std::uint32_t> OfRecord(RE::Actor* a_actor);

	// OfRecord, then MorphDrive nif/segment tags if the mesh was authored.
	[[nodiscard]] std::optional<std::uint32_t> Of(RE::Actor* a_actor);
	void OnHit(RE::Actor* a_victim, float a_damage);
	void OnDeath(RE::Actor* a_actor);
}
