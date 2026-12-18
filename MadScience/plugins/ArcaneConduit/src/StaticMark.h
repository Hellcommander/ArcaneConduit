#pragma once

namespace RE
{
	class Actor;
	class SpellItem;
	class TESObjectREFR;
}

namespace ARC::StaticMark
{
	// Short-lived shock/static latch on an actor. Voltaics hits, the Shock
	// element, plasma/shock material wounds, and EM stun all write it.
	// Volt Latch reads it to grant a conditional bounce.

	void Update(float a_seconds);
	void Clear();

	void Mark(RE::Actor* a_actor);
	void NoteSpell(RE::SpellItem* a_spell, RE::TESObjectREFR* a_target);

	[[nodiscard]] bool Has(RE::Actor* a_actor);
}
