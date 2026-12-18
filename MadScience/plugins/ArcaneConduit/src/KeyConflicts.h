#pragma once

#include <cstdint>
#include <string>

namespace ARC::KeyConflicts
{
	// Finds other mods bound to the same key as one of our OSF hotkeys (the
	// Spell Grid on F7, the template list on F8) so the grid view can show a
	// button per mod instead of both things firing on one press.
	//
	// Two kinds of mod are found:
	//
	//   osf  A mod with an OSF Settings schema whose "type": "key" entry holds
	//        the same key. Exact, and it carries the mod's title and the
	//        setting's label. OSF reads that key itself, so the press cannot be
	//        kept from the other mod without rewriting its saved setting, which
	//        this never does. The button replays the key with our own handler
	//        muted.
	//
	//   dll  An SFSE plugin that polls the keyboard through GetAsyncKeyState or
	//        GetKeyState and asks about our key. Seen through that DLL's import
	//        table. Here the press is really redirected: the DLL is told the key
	//        is up, and the button tells it the key went down for a moment.
	//        A DLL that asks about many keys is an input layer, not a binding,
	//        and is left alone.
	//
	// Not found: console "hotkey" binds, and plugins that read the game's own
	// input events or resolve the two functions at run time.
	//
	// [KeyConflicts] in ArcaneConduit.ini switches it off or tunes it.

	// Reads the ini, hooks the keyboard imports of the other SFSE plugins and
	// scans once. Call after every plugin DLL is loaded.
	void Init();

	// Binds the arc_keyconflicts natives.
	void RegisterPapyrus();

	// Scans again (schemas, saved values, newly loaded DLLs). Returns the row
	// count.
	std::int32_t Refresh();

	[[nodiscard]] std::int32_t Count();

	// "kind;;mod name;;action label;;key name;;our setting key". kind is "osf"
	// or "dll". Empty for a bad index.
	[[nodiscard]] std::string Row(std::int32_t a_index);

	// Fires row a_index's action after the configured delay. False when the row
	// does not exist or its key has no virtual-key code to send.
	bool Replay(std::int32_t a_index);

	// True while a replayed key press is on its way, so our own hotkey handler
	// can ignore it.
	[[nodiscard]] bool ReplayActive();
}
