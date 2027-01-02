# Aetherguard combat core

This native C++20 library runs the combat and moveset logic outside Starfield. It consumes named input actions and emits gameplay events through Combat.h. The default style leads with the equipped side. Both sides use the same bindings and timing, and the animation host receives the side on every action.

## Martial arts

The [style guide and source credits](STYLES.md) lists the inputs, counters and Chain Lunge arrivals for Centerline, Kyokushin, Muay Thai, Iron Gate, Yang-style Tai Chi, Hapkido, Jow Ga, Standing MMA, Turning Gate and Taekwondo. Load the Movesets directory with `Catalog::Load` and select a style with `Combat::Equip` or a weapon mapping. The included packs share the base lunge. The offline checker runs each new route with both leads.

See [equipment, oxygen and guard cancels](EQUIPMENT.md) for mixed weapons, auxiliary controls, NPC inputs, per-actor style selection, DynamicAV and third-party pack examples.

## Mixed weapon combos

With a melee weapon and Aetherguard gear, chain a native melee hit into a timed kick or off-hand punch and return to the weapon on hit. See [inputs, timing and add-on rows](EQUIPMENT.md#mixed-combo-rows).

## Default routes

- High punch links to low punch on a timed cancel.
- A landed low punch links to a low sweep or high roundhouse.
- All four strikes can cancel into Chain Lunge after a confirmed hit. Chain Lunge is also available from neutral or guard.
- During the pull, the player can buffer any of the four strikes or hold either guard. The follow-up starts when the movement host confirms arrival. A declined target, blocked pull, lost target, timeout, or interruption must never count as arrival.
- The lunge profile requests an 18 m acquisition range, a 1.3 m stop distance, an 850 ms timeout and a 2.2 s cooldown. These are starting tuning values. Ordinary attack inputs buffer for up to 190 ms. A pull retains the latest strike until it resolves.
- High and low guard cover the equipped side at the selected height. The host can query GuardCovers for each incoming contact. Releasing one resumes the other if it is still held.

Strike startup, cancel windows, outcomes, and lunge timings are in Movesets/aetherguard.aeg.

## Add-on database

A pack starts with `pack|1|author_namespace`. Move, style and route IDs must use the declared namespace. Lines starting with a hash are comments. The base pack includes the field order for each row.

Add a pack as a separate .aeg file beside the base pack at load time. To extend a style, add a route referencing its existing style ID. The route can point to a new move from the same pack. The loader checks references and timing, retries packs that reference an earlier unresolved dependency, and reports skipped packs without partially loading them.

The optional example-knee.aeg adds a knee on the lunge's high-kick arrival input. It keeps the roundhouse as the default. PreferRoute can choose the knee by its stable ID. Without a preference, the highest numeric priority wins and ties resolve by ID. A game adapter can persist this preference by ID and ignore stale preferences when an add-on is removed.

To associate another mod's item with a style, add a row in the form `weapon|YourPlugin.esm|0xLOCALFORMID|aetherguard:default|left`. Replace the placeholder with a hexadecimal local FormID and specify left or right. The adapter supplies the owning plugin name and local ID from the equipped record. Database-only extensions require no override of the base moveset or new ESM record.

### Guard counter routes

`blocked` means the opponent stopped an outgoing strike. Use `guarded` for a successful defense by the player. The following row in a pack named `example` gives the default style a high-kick response after a low block.

```text
route|example:counter|aetherguard:default|aetherguard:guard-low|high_kick|aetherguard:roundhouse|0|240|guarded|0
```

Use the style's high or low guard as the source and a strike as the destination. The window is inclusive, in milliseconds after the latest confirmed contact. A fresh strike press in that window selects the counter. Any other attack uses the usual neutral mapping. The window ends when the guard ends.

## Starfield adapter

The [MadScience adapter](../../../MadScience/plugins/ArcaneConduit/src/Aetherguard.cpp) loads `Data/SFSE/Plugins/ArcaneConduit/Aetherguard/Movesets` at data load. It resolves weapon mappings through the loaded plugin list. The [equipment builder](../../../tools/build_aetherguard.py) stages the weapon-only master and `aetherguard-gear.aeg`. The right and left fist weapons use `0x800` and `0x801`. Right and left foot weapons use `0x804` and `0x805`. Each prototype recipe uses one Caelumite, two Zero Wire and one Isocentered Magnet. Use the [wearable build](../../../tools/aetherguard/README.md) for the expanded master, fits and animation archive.

### Defaults while a mapped kit is drawn

| Action | Keyboard and mouse | Controller |
|---|---|---|
| Punch | Left mouse | RT |
| Kick | Left Shift + left mouse | RB + RT |
| Low attack or low guard | Hold left Ctrl | Hold LB |
| Guard | Right mouse | LT |
| Chain Lunge | Middle mouse | Right stick click |
| Next style while idle | V | D-pad left |
| Auxiliary attack with primary or feet only | Mouse 5 | Pad code 266 |

Configure SFSE InputMap codes in the `[Aetherguard]` section of [ArcaneConduit.ini](../../../MadScience/plugins/ArcaneConduit/ArcaneConduit.ini). Guard passes through to native melee block, so match the game's block binding. Each device needs seven distinct controls. The optional `sWeaponEditorID`, `sStyle` and `bLeftLead` keys associate a test weapon with the adapter. A database weapon row takes precedence.

Style cycling follows sorted style IDs and shows the choice on the HUD. With DynamicForms enabled, the shared save sidecar stores choices per weapon. Missing styles fall back to the kit mapping. For global route preferences, add a stable route ID as a key under `[AetherguardRoutes]`, for example `example_knee:arrival-knee=1` with the example pack installed. Unknown route IDs log a warning.

### Animation events

The [animation build](../../../tools/aetherguard/README.md#animation-behaviors) links ten custom graphs. The combat controller selects the move, checks contact and spends effort. The graph selects a clip and blends its tracks over the weapon pose. Database extensions can reuse existing cues without additional graph files. New cues require matching AF/AFX tracks and a graph rebuild.

For a fist with a melee primary, an ordinary jab uses `Aetherguard_Free_L_jab_high` on the left. Its completion event is `Aetherguard_Free_L_jab_high_End`. This layer also handles guards and counter punches. A weapon hit uses the grip-specific layer for the linked move. A matching follow-up after a successful strike can keep the link and open its own return window.

[Chain Lunge with a melee weapon](EQUIPMENT.md#chain-lunge-with-a-melee-weapon) uses `Aetherguard_Chain_L_chain_lunge` for the left gauntlet and `Aetherguard_Chain_R_chain_lunge` for the right. A successful pull releases that cue with its own `_End` event. The first strike starts from the braced pose, for example `Aetherguard_Chain_L_jab_high`. Its contact can open the usual links. A held guard uses the free-arm layer. Without a melee weapon the original full-body clip still plays.

For a left-lead Taekwondo side kick following a sword hit, the controller sends `Aetherguard_Boot_L_ag_tkd_yeop_chagi_FromMeleeSword`. The other [weapon profiles](EQUIPMENT.md#weapon-animation-profiles) substitute `Knife`, `Impact`, `Long` or an empty suffix. A confirmed return sends `Aetherguard_ToMelee`. Expiry sends `Aetherguard_Boot_L_ag_tkd_yeop_chagi_End`. A legal guard cancel sends `Aetherguard_GuardCancel` before the guard starts. An equipment or style interruption uses `Aetherguard_Interrupt`. All layers also recognize the game's `ActionInterrupt`. Linked punches omit `Boot_`. Partner reactions use separate NPC events.

The player controls each weapon swing. NPCs request `MeleeAttack01` and `MeleeAttack02` for the opener and return through NPC_MeleeAttacks. A rejected custom start is logged and cancels the action before impact, expenditure or movement. Acceptance by the engine alone does not prove a visible animation or a weapon hit.

### Live validation still required

- The host emits `Aetherguard_L_<cue>` or `Aetherguard_R_<cue>` for full-body moves and appends `_End` for normal action completion. Check both views, the original right-arm cast and each paired cast. The left glove needs a visible chain origin.
- Strikes select a visible hostile in the forward arc, check the target graph's `IsBlocking` variable and apply physical pressure once. A health decrease confirms contact. Check the graph variable and damage response on actual actors.
- Native blocked hit events with positive `percentBlocked` are matched to the guard side and height using the impact position. The provisional height split is 1.05 m above the feet. A matching guard ticket opens the counter on the next gameplay tick. Check crouched and alternate bodies and verify what the engine blocks before tuning protection.
- Chain Lunge uses same-cell target tracking, line-of-sight, floor and clearance rays, and capped player movement steps. Confirm safe stopping and exclusive movement control in game. A true capsule sweep, uneven terrain, moving targets and collision with thin props need further work.

## Build and verify

Run CMake from this folder with the installed C++ compiler. On the current machine the library and scenario checker build with the Visual Studio 18 2026 x64 generator.

```powershell
$out = "../../../../Build/Aetherguard-Combat-Styles"
cmake -S . -B $out -G "Visual Studio 18 2026" -A x64
cmake --build $out --config Release
ctest --test-dir $out -C Release --output-on-failure
```

This library builds without game headers. The scenario checker exercises the normal C++ entry points with a simulated gameplay host.

From the same folder, stage the shared MadScience build and base equipment under the game's `Build/Data` directory. Then follow the [wearable build](../../../tools/aetherguard/README.md#rebuild-from-the-starfield-root) to assemble the full overlay. Run the last command from this folder after that step.

```powershell
& "../../../MadScience/build.ps1"
python -B "../../../tools/build_aetherguard.py"
& "$out/Release/aetherguard_combat_check.exe" Movesets "../../../../Build/Aetherguard-Wear/Stage/Data/SFSE/Plugins/ArcaneConduit/Aetherguard/Movesets"
```

