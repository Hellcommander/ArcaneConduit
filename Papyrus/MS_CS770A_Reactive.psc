Scriptname MS_CS770A_Reactive Hidden

Function Bash(Actor source, Actor victim, float damage, bool assault, float force, int effectID) Global
    If source == None || victim == None || source != Game.GetPlayer() || source == victim
        Return
    EndIf
    If source.IsDead() || victim.IsDead() || !source.IsWeaponDrawn() || source.GetDistance(victim) > 2.5
        Return
    EndIf
    If !source.HasDirectLOS(victim, "WeaponLeft", "")
        Return
    EndIf
    If assault && !victim.IsHostileToActor(source)
        victim.SendAssaultAlarm()
    EndIf
    victim.DamageValue(Game.GetHealthAV(), damage)
    If !victim.IsDead()
        If Game.IsPluginInstalled("voltaic_legendary_armor_effect.esm") && (effectID == 3 || effectID == 2071 || effectID == 2078)
            Spell reaction = Game.GetFormFromFile(effectID, "voltaic_legendary_armor_effect.esm") as Spell
            If reaction != None
                reaction.Cast(source, victim)
            EndIf
        EndIf
        victim.StartCombat(source)
        source.PushActorAway(victim, force)
    EndIf
EndFunction
