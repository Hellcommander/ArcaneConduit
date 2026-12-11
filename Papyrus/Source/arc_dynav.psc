ScriptName arc_dynav Native Hidden
{Dynamic actor values, bound by MadScience.dll (SFCF::DynamicAV). See ArcaneConduit/docs/DYNAMIC_ACTOR_VALUES.md.
asName is a dynamic value (declared in Data/SFSE/Plugins/MadScience/ActorValues/*.json or by a C++ module)
or the EditorID of a plugin actor value (AVIF). Names are not case-sensitive.
Console: cgf "arc_dynav.Get" player "Name"}

; Current value. Unknown name: 0. Reference out of the value's scope: its default.
Float Function Get(ObjectReference akRef, String asName) Global Native
; Base value (before modifiers and damage).
Float Function GetBase(ObjectReference akRef, String asName) Global Native
; Set the base value. False when unknown, out of scope, or a read-only function value.
Bool Function Set(ObjectReference akRef, String asName, Float afValue) Global Native
; Add to the permanent modifier.
Bool Function Mod(ObjectReference akRef, String asName, Float afDelta) Global Native
; Damage (afAmount > 0); a value with regen heals it back over time.
Bool Function Damage(ObjectReference akRef, String asName, Float afAmount) Global Native
Bool Function Restore(ObjectReference akRef, String asName, Float afAmount) Global Native

; Is the name a dynamic value or a plugin actor value?
Bool Function Exists(String asName) Global Native
; Is akRef in the value's scope (keyword, list)?
Bool Function AppliesTo(ObjectReference akRef, String asName) Global Native
; The name as declared ("" when unknown).
String Function NameOf(String asName) Global Native

; Dynamic form lists: named runtime lists, saved with the game, no plugin or FLST limits.
Bool Function ListAdd(String asList, Form akForm) Global Native
Bool Function ListRemove(String asList, Form akForm) Global Native
Bool Function ListHas(String asList, Form akForm) Global Native
Int Function ListCount(String asList) Global Native
Form Function ListAt(String asList, Int aiIndex) Global Native
Function ListClear(String asList) Global Native

; Writes every name, value and list to MadScience.log.
Function Dump() Global Native
