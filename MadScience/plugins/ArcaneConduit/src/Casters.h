#pragma once

#include "SpellGrid.h"

#include <string>
#include <string_view>

namespace RE
{
	class Actor;
}

namespace ARC::Casters
{
	// NPC Conduit users: companions / hired guns holding Arc_Weap_Conduit, and
	// xenos that cast without the WEAP (this plugin's Myconidra, Hydromeycel,
	// IronShell, SporeFlier, plus anything tagged Arc_XenoCaster).
	//
	// The loadout is a text string — a template id (`npc`, `xeno_predatrix`)
	// or a compact arcane-conduit-template JSON blob. The player authors that
	// string (F7 grid / F8 template), then Give() writes it onto the actor as
	// sidecar data keyed by FormID. SFSE has no cosave; this is the same
	// Saves/{playerID}/ pattern as the live grid. A given string always beats
	// the INI EditorID map.

	void Init();
	void Update(float a_seconds);
	void Clear();
	void Flush();
	void Restore();

	[[nodiscard]] bool IsCaster(RE::Actor* a_actor);
	[[nodiscard]] bool IsXeno(RE::Actor* a_actor);
	[[nodiscard]] bool HoldsConduit(RE::Actor* a_actor);

	// Compact JSON of the player's current grid, ready to Give().
	[[nodiscard]] std::string EncodeCurrent();

	// Writes a_kit onto a_actor. a_kit is a template id or JSON. False when
	// the string does not compile.
	bool Give(RE::Actor* a_actor, std::string_view a_kit);
	bool GiveCurrent(RE::Actor* a_actor);
	bool ClearKit(RE::Actor* a_actor);

	[[nodiscard]] std::string Kit(RE::Actor* a_actor);

	// Compiles that actor's kit without touching the player hex.
	[[nodiscard]] Grid::CompiledSpell Compile(RE::Actor* a_actor);
}
