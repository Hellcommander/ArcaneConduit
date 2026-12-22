Scriptname arc_livingpilot Native Hidden
bool Function BindPart(ObjectReference ship, ObjectReference part) Global Native
float Function SurfaceShot(ObjectReference ship, Weapon gun) Global Native
; MadScience keeps these bindings only for the loaded session.
Function Track(Actor body, ObjectReference ship, bool airborne) Global Native
Function Release(Actor body) Global Native
Function Pulse(Actor body, int command) Global Native


float[] Function TailPose(Actor body) Global Native

int Function Surface(Actor body, ObjectReference deck, ObjectReference home, int mode, float dt) Global Native
