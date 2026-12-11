Scriptname arc_keyconflicts Native Hidden
{Other mods bound to the key that opens one of the Arcane Conduit menus
(KeyConflicts.cpp in the plugin). The Spell Grid view shows one button per row.}

; Scans again and returns the number of rows.
Int Function Refresh() Global Native
Int Function GetCount() Global Native

; "kind;;mod name;;action label;;key name;;our setting key". kind is "osf" (a mod
; with an OSF Settings key on the same key) or "dll" (an SFSE plugin that polls
; the key itself).
String Function GetRow(Int aiIndex) Global Native

; Fires that mod's action a moment later. Close the menu first.
Bool Function Replay(Int aiIndex) Global Native

; True while a replayed key press is on its way; our own hotkey ignores it.
Bool Function IsReplayActive() Global Native
