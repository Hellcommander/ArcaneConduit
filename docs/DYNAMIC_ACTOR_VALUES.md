# Dynamic actor values (design 2026-12-09; first version built 2026-12-09, untested in game)

Code: `SFCoreFixes/src/DynamicAV.h/.cpp` (registry, store, lists, sidecar, regen tick), `DynamicAVFormula.h/.cpp`
(formula language), `DynamicAVPapyrus.cpp` (script `arc_dynav`), `DynamicAVApi.cpp` + `Util/DynamicAVApi.h`
(C interface for other DLLs). Script source: `ArcaneConduit/Papyrus/Source/arc_dynav.psc`. INI: `[DynamicAV]` in
MadScience.ini. See "As built" at the end for what differs from the design below.

A MadScience module that gives our mods actor values without plugin records: stored per actor, or computed on
demand. Scripts, the brain, the UI and other SFSE plugins reach them by name.

## Clean-room note

The idea comes from the Skyrim SKSE mod **Actor Value Generator** (NoahBoddie, Nexus SSE 84743, GPL). This design was
written from two sources:
- that mod's public Nexus description;
- the user's own short summary, in their words, of the comments in its API, i.e. what its functions do:
  - name and ID lookups and the value's script name;
  - get and set on actors and references;
  - storing values and reloading them with the save;
  - registering function-value formulas;
  - dynamic form lists and aliases that ignore plugin and form-list limits;
  - dynamic values never created as plugin records.

That is functional information (what it does), which is fine to use. No comment text, code, identifiers, data layouts
or tables from it were seen by the designer or are used here. Whoever builds this module must not open that source
repository, and must not copy text from it into this project. The rule is the author's: no third-party code in our
source (same rule as PluginForge vs the Creation Kit). The current license for
MadScience's native source is documented in [MadScience's license notice](../MadScience/README.md#license-and-credits).
The audio and the keys for encrypted sound files are separate data, never in the source, and
are not covered by it.

## Decision (user, 2026-12-09)

- No port of Actor Value Generator, and no use of it as a dependency. As of 2026-12-09 no Starfield version of it
  exists.
- Our own version is built differently, on the systems MadScience already has:
  - the EditorID index for names;
  - a per-save sidecar for storage (not the save), built like `SFCF::DynamicForms`;
  - SFCF::Bus for change events;
  - its own slow main-thread tick for regeneration (there is no shared "brain tick": XenoBrain and the kitten
    each run their own);
  - our own formula syntax and C++ evaluators.

## Why Starfield needs less of it than Skyrim

- Skyrim's actor values are a fixed, hard-coded list, which is why that mod exists. In Starfield actor values are
  ordinary `AVIF` records: any plugin can add as many as it needs (ArcaneConduit_RoboKitten.esm has 21).
- What Starfield lacks: generic spare slots (no `Variable01`), values that cost no plugin record, values that are
  computed instead of stored, and storage that survives without touching the save.

## What it provides

| Piece | Behaviour |
|---|---|
| **Name lookup** | name -> value handle, handle -> name, script-facing name. Plugin AVIFs resolve through MadScience's EditorID index (`SFCF::EditorIDIndex`; the engine drops most EditorIDs). Dynamic values resolve through the module's own registry. |
| **Get / set / modify** | One API for both kinds: `Get(actor, av)`, `GetBase`, `Set`, `Mod` (add), `Damage` / `Restore` for stored values. Works on actors and on plain references (stored per reference). |
| **Stored values** | A value per reference, a default for references that never had one, and optional regeneration (rate and delay after damage, evaluated on the brain tick, never per frame for idle actors). |
| **Functional values** | A name bound to an evaluator: computed when read, nothing stored. The formula language is ours: constants, globals, other actor values (plugin or dynamic), item counts, distance and line of sight to a ref, and native C++ evaluators that other modules register. Read-only unless the module defines a setter. |
| **Exclusive values** | Stored for the player, functional for everyone else (e.g. a player resource that NPCs compute). |
| **Persistence** | A per-save sidecar file (`%LOCALAPPDATA%/MadScience/DynAV/<save stem>.json`), not the save's own data or the SFSE cosave: saves stay loadable if the mod is removed, there are no change-form records per value, and nothing runs into form-count limits. Written on save, read back on load (`kPostLoadGame`), cleared on new game. (`RefrSidecar` and `ChangeFormSidecar` cannot hold values: the first is FormID helpers and load hooks, the second a reference pool and override overflow.) |
| **Registration** | Values are declared in JSON (`Data/SFSE/Plugins/MadScience/ActorValues/*.json`) and by C++ modules at load. Never as plugin records. A declaration can scope a value to a plugin and the plugins that depend on it, or to forms with a keyword. |
| **Dynamic form lists / aliases** | Runtime lists for formulas and scoping that ignore plugin load order and FLST size limits (e.g. "every kitten the player owns"). |

## Where it cannot replace plugin records

The engine's own systems only see real `AVIF` records:
- package and perk conditions (`CTDA GetValue`), magic effect archetypes, and the engine's built-in modifiers.

Anything those must read stays a plugin actor value. Example: `Arc_AV_KittenFollowOn` (FE00082C) gates the kitten's
follow package, so it must remain an `AVIF` in ArcaneConduit_RoboKitten.esm.

Optional later step: an "AVIF proxy" that lets a plugin record mirror a dynamic value. The module writes the dynamic
value into the record's per-actor slot on a schedule, so conditions can read it a tick late. Only if a real need
appears.

## Interfaces

- **Papyrus** natives on `arc_dynav` (`Get`, `Set`, `Mod`, `Damage`, `Restore`, `Exists`, `NameOf`).
- **Console**: `dav get|set <ref> <name> [value]`, for bot tests and debugging.
- **C++**: a header for MadScience modules and an SFSE messaging interface, so separate DLLs (SFMAG, FollowerFixes)
  can register evaluators and read values by name.
- **SFCF::Bus** topics for value changes, for the UI and the kitten brain.

## First uses (candidates)

1. Robo-Kitten brain state the UI and scripts can read without Papyrus `SetValue` round trips: mode, mission phase,
   distance to target, sight state (head / tail sensor), reserve charge for tail weapons.
2. Kitten tail-weapon reserve (designed: ranged tail attacks draw from reserves and debuff the kitten). A stored
   value with regeneration.
3. MAG absorption state (SFMAG diaper design), per worn item or actor, instead of extra plugin AVs.
4. Journal counters (kills, worlds, missions, finds) could move from plugin AVs to dynamic ones, freeing records.
   Keep the plugin ones until saves migrate.

## Testing

- ModBot scenario: set and get a stored value, save, load, read it back; a functional value reads the right
  distance as an actor moves (spawned actors only; never move the player).
- Remove the module's JSON: values read as default, and a save made with them still loads.

## Open questions

- The formula syntax, and how much of it is worth having versus native C++ evaluators.
- Thread safety: reads from job threads, e.g. the kitten hook. Lock-free snapshot per actor vs a mutex.
- Whether functional values should be cached per frame.

## As built (2026-12-09)

Builds clean (`xmake build -y MadScience`). Installed 2026-12-09: the DLL (01:29, by another session's
rebuild of the same tree), `arc_dynav.pex` and the declaration files (02:02). First game start (01:31): the module
loaded, bound its natives and reported ready (0 values: the declaration folder was not installed yet). Values,
formulas, regen and the sidecar are not yet exercised in game.

- Declaration sources: `SFCoreFixes/plugins/ArcaneConduit/ActorValues/` (`ArcaneConduit_RoboKitten.json`: tail
  reserve with regen, drain debuff from it, distance to player; `ZZ_DynAVTest.json`: test values only, leave it out
  of releases). The build does not stage them (`xmake.lua` untouched): copy to
  `Build/Data/SFSE/Plugins/MadScience/ActorValues/` and install with `tools/install_build.py`.
- Test: ModBot scenario `tools/modbot/scenarios/dynav.json` (defaults, set/mod/damage, regen, clamp, list scope,
  plugin AVIF passthrough, save, change, load, read back). Not run yet. The player is never moved.
- First user: the Robo-Kitten brain (RoboKitten.cpp, wired 2026-12-09 by the kitten session). Six values in
  `ArcaneConduit_RoboKitten.json`: TailReserve (Damage per laser pulse / flamer spray, Restore from the siphon),
  Drain (debuff), TailKind and TailOwned (set by `arc_robokitten.FitTail` through `arc_dynav`), Supercharge (stored
  0..50), DistToPlayer. It also uses plugin AVIF passthrough (Mod on SpeedMult / UnarmedDamage, GetBase on
  UnarmedDamage) and `Find` on other mods' shield AVIFs (`[RoboKitten] sSiphonShields`).
- First in-game read (bot run 2026-12-09 04:12, QASmoke, runs/kitten_content_20261209-041153): all six declared
  and loaded, `cgf "arc_dynav.Set" <kitten> "Arc_DAV_KittenTailKind" N` worked, `arc_dynav.Dump` logged the table.
  Not yet exercised: Damage/Restore on the reserve, regen, the sidecar save/load, Mod/GetBase on plugin AVIFs.

### Declaration file

`Data/SFSE/Plugins/MadScience/ActorValues/*.json`, read once at data load in file-name order (comments allowed). The
build does not stage this folder: copy files there by hand or through the mod package. The names below are
examples, not records that exist.

```json
{
  "lists": [
    { "name": "Arc_OwnedKittens", "forms": [ "Arc_NPC_RoboKitten", "ArcaneConduit_RoboKitten.esm|0x800" ] }
  ],
  "values": [
    { "name": "Arc_DAV_KittenTailReserve", "type": "stored", "default": 100, "min": 0, "max": 100,
      "regen": { "rate": 5, "delay": 3 },
      "scope": { "requires": "ArcaneConduit_RoboKitten.esm", "list": "Arc_OwnedKittens" } },
    { "name": "Arc_DAV_KittenDistToPlayer", "type": "function", "formula": "dist(player)" },
    { "name": "Arc_DAV_Focus", "type": "exclusive", "default": 50, "formula": "av(Health) * 0.5" }
  ]
}
```

- `type`: `stored` (default), `function`, `exclusive` (stored for the player, the formula for everyone else).
- Stored values keep base, modifier and damage per reference: current = clamp(base + mod - damage, min, max).
  `Set` sets the base, `Mod` adds to the modifier, `Damage` / `Restore` move the damage. Regen heals damage at `rate`
  per second once `delay` seconds have passed since the last damage (real time, 4 checks a second; it does not stop
  in menus).
- A function value is read-only unless a C++ module gives it a setter (`SetSetter`). It can use a native
  evaluator instead of a formula: `"evaluator": "name"`.
- `scope`: `requires` (plugin or list of plugins; the declaration is skipped when one is missing), `keyword` (actor
  NPC or race keyword EditorID), `list` (the reference or its base form is in that dynamic list). Out of scope: `Get`
  returns the default, writes return false.
- `persist: false` keeps a stored value out of the sidecar.
- A name that is already a plugin AVIF EditorID is refused: the plugin value wins.
- List entries: an EditorID, `Plugin.esm|0xLOCAL`, or a runtime `0xFORMID`.

### Formula language

Numbers, `pi`, `true`, `false`; `+ - * / %`, unary `-` and `!`, `< <= > >= == !=`, `&& ||`, `c ? a : b`;
`min max clamp abs floor ceil round sqrt pow if`. Subject: `av(Name)` or a bare `Name`, `base(Name)`, `pav(Name)`
(the player), `isplayer()`, `haskw(Keyword)`. World: `global(Glob)`, `items(Item)` / `pitems(Item)`,
`dist(player|RefEditorID)` (straight-line, world units, -1 when unknown). Lists: `inlist(List)`, `listcount(List)`.
Any other `name(args)` calls a native evaluator registered from C++. Names with odd characters go in "quotes".
Division by zero gives 0; a value that reads itself through more than 16 levels returns its default and logs a
warning.

### Interfaces as built

- Papyrus `arc_dynav`: `Get GetBase Set Mod Damage Restore Exists AppliesTo NameOf`, lists `ListAdd ListRemove
  ListHas ListCount ListAt ListClear`, and `Dump` (to MadScience.log).
- Console: no `dav` command (MadScience hooks no console commands). Use `cgf`, e.g.
  `cgf "arc_dynav.Set" player "Arc_DAV_KittenTailReserve" 40` and `cgf "arc_dynav.Get" player "..."`.
- C++ in MadScience: `SFCF::DynamicAV` (`Find`, `Get`..., `Declare`, `DeclareJson`, `RegisterEvaluator`,
  `SetSetter`, lists).
- Other DLLs: `MS_GetDynamicAVV1` export (`Util/DynamicAVApi.h`), FormIDs and names only.
- Bus: `Actor.Value.Changed` (form = reference, value = handle, x = new, y = old, text = name) for stored dynamic
  values, only when something subscribes.

### Persistence as built

- Driven by the game's SaveLoadEvent (fixed 2026-12-09 after the DynamicForms bot runs on 1.16.244 / SFSE 0.2.17:
  `kPreLoadGame` never arrives, save ops never report `kSaveCompleted`, the manager has no save name at load begin
  on a cold launch). Save: state captured at save begin, written on the next save status that is not `kFailed`,
  named after the manager's save or the newest `.sfs`. Load: values cleared at load begin, restored at load success
  from the `.sfs` the game opened (`SFCF::SaveFileSpy`, shared with DynamicForms). The SFSE messages are still
  handled in case a later SFSE sends them. New game: any change of character id once a game is known, including to
  0 (fresh `coc` games have id 0). Not yet verified in game.
- Rows for values no longer declared are kept and written back, so removing a JSON file loses nothing; they come
  back when the declaration returns. Rows that equal the default are not written. Created (FF) references that no
  longer exist are dropped at save.

### Not built (yet)

- Dynamic aliases. "Scope to a plugin and the plugins that depend on it" became `requires` (the natives do not know
  which plugin's script is calling).
- Line of sight in formulas (register a native evaluator for it when a module has an LOS check).
- The AVIF proxy, and per-frame caching of functional values.
- Keyword scope for non-actor references.

### Untested assumptions

- That SFSE's `kPreSaveGame` data is the save name (MadScience already assumes it for `kPreLoadGame`).
- `GetBaseActorValue` and a positive damage modifier for `Restore` on plugin AVIFs: no other MadScience code uses
  them yet. `Get`, `Set`, `Mod` and `Damage` use the same calls as Boost.cpp.
- Whether the character id also changes on NG+ (if it does, stored values reset there too).
- Threads: stored values and lists are safe from any thread. A name the module has not seen yet may fall back to an
  engine EditorID lookup, so look names up on the main thread first and keep the handle.
