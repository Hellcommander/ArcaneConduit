Scriptname arc_constructbody extends ObjectReference
{DEST body for a live Conduit spell.

 Cloned from a vanilla destructible activator, so gunfire, explosions and
 DamageObject all chew the same health the Creation Kit already uses for
 windows and tanks. OnDestroyed is the last stage; leftover essence is
 converted by the plugin, because DEST does not know how much arcane was
 still bound in the spell.}

Event OnDestroyed(ObjectReference akDestroyer)
    arc_conduitbridge.NotifyConstructBroken(Self)
EndEvent
