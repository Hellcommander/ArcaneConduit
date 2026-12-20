Scriptname arc_summoncapture Hidden

; Read-only helpers for the Flux -> Xeno Master capture bot test (flux_xm_capture.json).
; Everything is looked up with GetFormFromFile, so nothing here needs Xeno Master as a master.
; The catch itself is Xeno Master's own effect, cast by the bot through
; Arc_Spell_XM_FluxDebugCatch (FluxSummons_XenoMaster.esm, effect bound by MadScience.dll).

; Xeno Master's count of filled slots (aaXM_CurrentSlotsCount), -1 without Xeno Master.
Float Function SlotCount() Global
    GlobalVariable count = Game.GetFormFromFile(0x2082, "G231_XenoMaster.esm") as GlobalVariable
    If !count
        Return -1.0
    EndIf
    Return count.GetValue()
EndFunction

; Xeno Master's box size (aaXM_MaximumSlotsCount), -1 without Xeno Master.
Float Function SlotLimit() Global
    GlobalVariable limit = Game.GetFormFromFile(0x2081, "G231_XenoMaster.esm") as GlobalVariable
    If !limit
        Return -1.0
    EndIf
    Return limit.GetValue()
EndFunction

; True when the actor carries Xeno Master's modded-creature keyword (set at load by the DLL).
Bool Function IsXenoSpecies(Actor body) Global
    Keyword modded = Game.GetFormFromFile(0x989, "G231_XenoMaster.esm") as Keyword
    Return body && modded && body.HasKeyword(modded)
EndFunction

; The level Xeno Master reads at the catch (GetLevel), -1 for None.
Int Function LevelOf(Actor body) Global
    If !body
        Return -1
    EndIf
    Return body.GetLevel()
EndFunction

; True when Xeno Master marked the actor as just caught.
Bool Function WasCaught(Actor body) Global
    MagicEffect caught = Game.GetFormFromFile(0x189A, "G231_XenoMaster.esm") as MagicEffect
    Return body && caught && body.HasMagicEffect(caught)
EndFunction
