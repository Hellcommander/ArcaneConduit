# Segmented weapon build and mesh contact

Run from the Starfield workspace. This is an overlay on Arcane Conduit. It needs the base models, FLP, the local WeaveSkin and WeaveAttachments catalogs and the existing Aetherguard animation setup. Keep one matching MadScience.dll. The main ZIP includes the Aetherguard and whip workbench plugins and replaces the earlier whip test overlay.

## Mouse gesture modifier

Hold Left Alt and Attack, move the mouse, then release Attack. You can also add Alt while holding Attack. Only movement sampled within one uninterrupted modifier hold counts. Release Alt to clear an incomplete stroke. A recognized direction stays selected until the attack resolves. Keep Alt down through both legs of a down-then-left gesture. The same rules apply to follow-ups in recovery. Camera look stays available.

Right selects slash, left wave, up hook, down crack, down-left cut, and down then left reap. Without a recognized stroke the existing tap, follow-up and 0.32 second hold actions still apply. The modifier alone never starts a move.

ArcaneConduit.ini defaults

```ini
[Aetherguard]
iWhipGestureModifier=56
fWhipGestureDegrees=3.5
```

Use a keyboard scan code or mouse button macro distinct from Attack. Left Alt is 56 and Right Alt is 184. Zero disables directional recognition. Avoid keys reserved for form selection. This binding observes the key and leaves its normal game action available.

### Direct attacks and guard

The modifier and threshold above also apply to direct gestures. Choose a modifier distinct from Attack, Auxiliary and Guard. Hold the modifier before pressing Attack, or use Auxiliary for limb moves when a primary weapon is equipped. Moving past the threshold commits one command immediately. Releasing the trigger or modifier early, or waiting 320 ms without a direction, uses the regular action. Without the modifier there is no added wait.

Each sector covers 45 degrees of camera motion. The default layout uses the following commands.

| Direction | Limb | Blade | Guard | Segmented |
| --- | --- | --- | --- | --- |
| U | High | Slash | High | Hook |
| UR | High kick | Slash | High | Slash |
| R | Kick | Slash | Manual | Slash |
| DR | Low kick | Cut | Low | Reap |
| D | Low | Cut | Low | Crack |
| DL | Low punch | Cut | Low | Cut |
| L | Punch | Cut | Manual | Wave |
| UL | High punch | Slash | High | Wave |

Horizontal strokes keep the Low selector. Vertical strokes keep the Kick selector. A boots-only setup stays on kicks. The selected combat style and current combo window resolve the command. Provider-controlled swings and native style keep their own inputs. These directions select existing animations.

Hold Guard and the modifier, then move down for low guard or up for high guard. Move again to switch height without releasing Guard. Releasing the modifier restores the manual Low selector. The first block, guard cancel and simultaneous chain inputs are immediate. With Guard held, counters use its height. These controls require an available guard in the current loadout.

### Per-style gesture files

Place UTF-8 files ending in `.gestures` alongside the `.aeg` files in `Data/SFSE/Plugins/ArcaneConduit/Aetherguard/Movesets`. Restart after editing. Each line uses the exact style ID, context, direction code from the table and action, separated by pipes. Use no surrounding spaces. Blank lines and lines starting with # are ignored. The included taekwondo.gestures selects high and low kicks on U and D.

Example for a separate installed style named mypack:style

```text
mypack:style|limb|UR|highPunch
mypack:style|blade|UR|cut
mypack:style|guard|R|low
mypack:style|segment|DL|hook
```

| Context | Accepted actions |
| --- | --- |
| limb | punch, kick, high, low, highPunch, lowPunch, highKick, lowKick |
| blade | cut, slash |
| guard | manual, high, low |
| segment | cut, slash, crack, wave, hook, reap |

Missing rows inherit defaults. Duplicate valid rows for the same style, context and direction restore just that slot to its default, independent of load order. Unknown styles, malformed rows and unsupported actions are logged and ignored. A down stroke followed by a separate left stroke still gives reap when D maps to crack. Other directions assigned crack do not start that sequence. The gesture database selects existing combat inputs, so each style retains its existing guard windows, combo routes and equipment rules.

## Weapon combination styles

Aetherguard reads UTF-8 .combos files from Data/SFSE/Plugins/ArcaneConduit/Aetherguard/Movesets on startup. Each row selects a loaded style for a matching equipment layout. That style supplies its existing movements, combo routes, gesture overrides and timings. Equipment eligibility, native attack ownership and damage attribution remain separate. A rule cannot equip a missing weapon or enable a second conventional attack channel.

Use one row per layout with no surrounding spaces. For example, a higher priority sword pairing can select Tai Chi only with a left fist, right sword and both foot cores.

```text
# priority|left hand|right hand|foot cores|overlay|style ID
10|fist|sword|both|*|ag_tai:yang
10|sword|fist|both|*|ag_tai:yang
```

- Hand entries accept empty, fist, sword, knife, impact, long, melee (generic grip), ranged, shield, whip, chain, flail, nunchaku and rope. A shield must be reported as an equipped weapon with MS_CombatShield. Existing primary grip overrides apply. Use a second row for mirrored hands.
- Foot entries accept none, left, right, both and any. Any requires at least one actual foot core. Overlay accepts yes or no. An asterisk in any equipment field accepts all values, including empty.
- Higher signed integer priority wins. At equal priority each exact field scores two points, any scores one and an asterisk scores zero. A tie between different winning styles uses the normal equipment default. Invalid rows and missing styles are skipped with a warning. The bundled examples use priority zero.
- Each actor remembers manual choices by lead item or primary weapon, both hand types, foot layout and overlay presence. Older single-item selections remain a fallback until reset for that combination. Send reset on Aetherguard.Style.Select to restore automatic selection for the equipped layout. Native remains available. The NPC basic kick fallback does not enable these rules.
- Use the exact style ID from an installed .aeg file. Pair it with a .gestures file for alternate directions. The bundled aetherguard.combos contains the starter pairings. Remove that optional file to use only equipment defaults and third-party rules.

## Equipment-specific technique packs

A .combos file selects an initial style. A .techniques file restricts individual transitions within a style even if an actor selected it manually. Put both alongside the .aeg movesets. Restart after edits.

Start each file with a pack namespace. Prefix every route or melee_link with require, left hand, right hand, foot cores and overlay using the same selectors as .combos. A pack must specify at least one condition per row. Invalid requirements or missing dependencies reject the pack as a unit. Keep unrelated dependencies in separate files.

```text
pack|1|example
require|fist|sword|*|*|melee_link|example:turn|ag_gate:iron_gate|high_punch|ag_gate:forearm-turn|315|135|285|25
require|empty|ranged|any|*|route|example:space|ag_tkd:taekwondo|ag_tkd:ap-chagi|low_kick|ag_tkd:mireo-chagi|250|395|hit|25
```

The first example accepts high punch for 315 ms after confirmed melee contact. A confirmed forearm turn can return to the weapon 135 to 285 ms after the strike begins. The second accepts low kick 250 to 395 ms after starting a successful front kick. Ranged fire does not count as melee contact. Normal priority and timing rules still apply. Gates protect the transition itself. The same destination can remain accessible through other routes. Gear changes cancel ongoing and queued actions. Dual knife and shield examples require both weapon slots to be visible to the runtime. They do not drive an independent offhand attack.

The standard AdaptiveSegments-MO2.zip contains the reduced whip behavior archive. It lacks the complete pairing events. After staging it, run python -B ArcaneConduit/tools/aetherguard/whip/paired_graphs.py to generate AdaptiveSegments-Paired-MO2.zip as a separate experimental build using the existing animation sources in Build/Aetherguard-Whip/Animations. Use only one build. The paired version changes melee and gun graphs for both player views and NPCs. Earlier full graph builds failed during game loading. Offline bank verification does not establish game compatibility.

## Stage

1. Build the existing Build/Aetherguard-Whip stage and retain its manifest, grips.txt and Animations/motion files. Keep the original four non-whip NIFs and sidecars in the base Data tree.
2. Build MadScience in SFCoreFixes with Xmake, staging to Build/Data. Save the successful output in Build/AdaptiveSegments/native.log.
3. Run `python -B ArcaneConduit/tools/aetherguard/whip/segments.py`. It verifies the base stage and writes and reads back Build/AdaptiveSegments/AdaptiveSegments-MO2.zip. The original whip package command alone omits the other rigs and collision catalog.
4. From Build/AdaptiveSegments in an x64 MSVC developer shell, run `cl /std:c++latest /EHsc /O2 /utf-8 ../../ArcaneConduit/tools/aetherguard/whip/segments_check.cpp`, then `.\segments_check.exe`. Leave assertions enabled. Run segments_review.py with the preview dependencies to render the two common motion inputs at half speed.

## NPC tactics and kick physics

Under [Aetherguard] in ArcaneConduit.ini, bBasicNpcKicks defaults to 1. Set it to 0 to restrict autonomous kicks to equipped fighters. bNpcTactics=0 disables both autonomous modes. The overlay uses defaults when the keys are absent and leaves the installed INI alone.

Ordinary human combat NPCs can try the default low kick within 1.35 m, with a 2.5 second cooldown during the encounter. The base stats are 8 damage and 18 oxygen before move and impact scaling. No held weapon upgrades, guard, chain or return attacks are granted by this mode. Player kick controls and equipment eligibility are unchanged. Both player and NPC kicks use the same impact calculation.

The AI compares legal moves on both sides. It uses current divided by permanent arm and leg condition, treating missing or uninitialized maxima as unknown and unrestricted. High kicks require a stronger supporting leg. Two-handed melee attacks check both arms. Oxygen, CO2, projected overflow, distance, target visibility and incoming threats affect choices. This controls attacks requested by Aetherguard. Ordinary engine AI and independently scripted actions remain separate.

At contact the system samples posed foot and target triangles. It interpolates vertex motion at the contact point and projects the relative velocity onto the target surface normal. A stationary foot or a purely tangential pass deals no kick damage. The model uses an effective mass of 4 kg, normal speed in m/s, 98 J as the reference energy and a cap of 1.6 times reference. Below 1 m/s normal speed no impact is accepted. The transfer estimates are 0.48 for bare feet, 0.68 for clothing, 0.88 for a spacesuit and 1.0 for a guard. Clothing and suit keywords approximate footwear stiffness. Actual sole materials and tissue deformation are unknown.

If a guard surface is missing, a core can still hit with the visible foot. The fallback requires posed triangles weighted predominantly to the corresponding Foot or Toe bones. Missing geometry yields no hit. Tactical distance never awards damage. The native boot instance retains its upgrades and receives the impact multiplier once. Use bTraceMeshMelee=1 to inspect measured normal speed and scale. In game, compare the same animation against a still, approaching and retreating opponent. Test bare feet, clothing, suit, upgraded guards and an unsupported outfit.

## Punches, rigid weapons and segmented impacts

The damage controller compares swept contact times across visible striking surfaces for each victim. Shields take priority. Stationary overlaps below the 1 m/s normal speed threshold cannot consume a damaging strike. At equal times the faster normal impact wins. Sweeps sample indexed vertices, so the result is an approximation for thin features. Motion is interpolated from nearby posed vertices including rotation. Contact-only spell and animation-provider checks retain their own damage rules.

The scale is transferred kinetic energy divided by the reference energy, capped at 1.6. The equipped instance supplies baseWeight in game mass units treated as kilograms. Missing or nonpositive weight defaults to 1 kg. These are tuning assumptions.

- Fists use 2 kg effective arm mass plus the gauntlet, with 73.5 J as reference. Visible weighted hand triangles can stand in for a missing glove mesh.
- Registered rigid swings use 32 J. Density times posed triangle area determines the center of mass and inertia. The effective fraction is I / (I + m r^2), with r the lever arm perpendicular to the normal. The shell model assumes equal thickness and a free grip.
- The five segmented profiles use 18 J. Each seat has its own material catalog density, weighted by tipMass at the head. All seats including the grip share the equipped mass budget. A mesh on that seat uses its record hardness unless explicitly overridden. An AW_Edge can cut while the braid and core stay blunt by default.

### Contact materials

The captured or posed geometry name selects the struck layer. Helmet and armor plates, suits, boots, clothing and unknown surfaces have different defaults in ImpactMaterial.h. Unknown geometry adds no penetration resistance. Native armor and perks still resolve independently. The extra layer can reduce damage further on an armored target. Compare against native health loss when tuning.

Eight samples on a 3 mm ring in the target tangent plane estimate edge exposure. Nearby metal within 0.45 mm reduces the cutting bonus. A bevel or point leaves more space. This approximation can mistake mesh boundaries for edges. Names identify candidate blades and handles. Single-piece models may inherit blade classification from the editor ID. A unified mesh cannot reliably distinguish every material or a dull spine from a cutting edge.

Hardness relative to the layer reduces effective sharpness. Density and hardness affect transfer. The contact angle increases the work needed to penetrate. Normal energy drives a continuous penetration fraction, with some blunt transfer even at low energy. The material-adjusted scale is capped at 1.6 before move and fitting factors. These are gameplay estimates without deformation, permanent armor damage or a second native damage packet.

Place optional UTF-8 files without BOM ending in .impact next to provider .bin files under Data/SFSE/Plugins/ArcaneConduit/MeleeMeshes. Restart after edits. Use exact case-sensitive owner and geometry names, one entry per line. For example,

```text
MySword|Blade|7.8 0.8 0.95 0
MySword|Handle|1.2 0.3 0 0
@armor|CustomPlate:0|4.5 0.9 0 95
```

Fields are editor ID or @armor, geometry name, then space-separated relative density (0.01-30), hardness (0-1), edge quality (0-1) and nominal penetration work (0-10000 J). Only target layers use work. A segment override changes surface transfer while its seat mass still uses the underlying segment catalog. Armor names apply globally to matching geometry. Lines starting with # are comments. Invalid rows are ignored and duplicate pairs fall back to inferred values.

The rigid route checks the original call at 101670 + 0x61B. A changed site disables owned rigid damage. While dispatching the matching actor, target, hand and weapon instance, the wrapper scales the native builder result once and records the mesh point before native dispatch. Other calls pass through. Use bTraceMeshMelee to compare speed, effective mass and multiplier for glancing and direct hits, ordinary links and tips, and light and heavy equipped copies. Check native perks and health loss in game.

## Other melee weapons

Run `python -B ArcaneConduit/tools/aetherguard/whip/segments.py --plugin "path/to/MyWeapons.esm"`. The importer reads loose files and matching Main BA2 archives beside the plugin. For custom paths, use `--provider MyWeapons.json` with this structure.

```json
{"data":"./Data","weapons":{"MySword":["Meshes/MyMod/MySword.nif"]}}
```

The generated Build/AdaptiveSegments/Providers directory is a private Data overlay. Keep these caches local. Regenerate after changing the winning NIF or mesh. Use one provider per weapon and unique geometry names. Conflicting surface registrations disable that weapon group. A missing registration keeps native melee events.

### Damage ownership

With the Aetherguard plugin and graphs loaded, [Aetherguard] bMeshWeaponDamage defaults to true in ArcaneConduit.ini. A registered primary weapon with damage data and a matching visible world socket takes over player attack input while drawn. The weapon alone enables damage. Aetherguard gear still unlocks the martial arts links. The native style returns control to the provider. Setting bMeshWeaponDamage=false leaves native damage and retains mesh checks for registered combo links.

The controller plays the existing left or right cut and reverse slash animation layers. It avoids starting an engine attack for the same press. Graph rejection restores native control for subsequent attacks. NPCs use this route for Aetherguard-requested swings. Independent AI attacks and other mods' scripted hits remain outside this controller.

The active interval starts 85 ms before the clip marker and ends 100 ms after it. One contact consumes the swing. A shield or custom Aetherguard guard intercepts the hit. Ordinary blocks, target defenses, weapon damage types, perks and on-hit effects go through Starfield's own melee impact function. Only a matching unblocked damage event opens a combo. Oxygen accrues through the swing.

The native handoff covers registered non-segmented primary melee swings. The controller pins the equipped instance when the animation starts, rechecks the same actor, hand, form and instance at contact, and sends the selected victim to the game once. A replacement with another copy of the same weapon cancels the hit. An unsupported runtime or unresolved native binding leaves ordinary game attacks in control. Independent scripted damage remains outside the controller.

### Segmented weapons and Aetherguard limbs

Each armor-weapon has a damage-bearing WEAP core. The ARMO overlay supplies wearable coverage and fit. A fist occupies its corresponding hand. A kick uses the left or right foot core and rejects both hand indices. Database providers use the fist or foot role for the core and overlay for armor. Only registered limb weapons qualify for unindexed stack handling. A segmented weapon with a two-handed equip type can use its primary hand only if the native getter returns the same form and instance.

The five segmented weapons and four equipped limb weapons pass their own WEAP and instance to the native hit builder (104846). This keeps a boot kick tied to the boot even while holding a gun. The controller checks the source again at contact and cancels a stale strike. The builder runs between construction (104838) and destruction (104840). The controller supplies the mesh point, scales the native damage fields once for move, power and fitting bonuses, preserves the block fraction and submits the hit through 99967. Nonlethal strikes redirect the amount to pressure. Bare strikes without a weapon record and unsupported builds retain the previous custom calculation.

The actor's equip index is independent of animation side. The game resolves the inventory slot with 63538 and indexes the actor's race slots with 63537. The base HumanRace (347D) omits RightLeg (49BE1) and LeftLeg (49BE2) from its QNAM array. Unindexed weapons retain the native unset index (FFFFFFFF). For these hits a thread-local context at the builder's 101703 call supplies the native 48517 value read from the matching equipped inventory item. Other calls use the original game function. A changed call site leaves the other plugin in control and disables the unindexed path. No temporary weapon swap occurs.

When health has not dropped at dispatch, the controller waits up to 300 ms of gameplay during the active move for an unblocked TESHitEvent with positive health damage. It checks event order, attacker, victim, form, instance identity, slot and impact coordinates. An event can satisfy one receipt. No second damage submission occurs. A follow-up entered inside its route window can wait up to the existing 190 ms input buffer. Interrupts and action completion end the wait. Segmented hits save fitting, edge and tip eligibility at contact. Unattributed damage over time, projectile events and scripts that only modify health cannot confirm a delayed hit.

For live checks use different conditional effects on a rifle and each boot. Fire the rifle, then kick with each side and repeat with an upgraded copy of the same boot. Check effect ownership and damage separately. Compare the trace source, instance and slot and watch for an unexpected rifle effect. Swap equipment during windup, interrupt before confirmation, and try a buffered sword return after a delayed kick. Verify tip disarm, elemental bonuses, chain jumps, pull, push and the crescent return separately. Check guard and armor, including a fully blocked hit. Effects tied to the outer attack wrapper or scripts that query only the held slot need separate integration.

### Native binding and live checks

Run `python -B ArcaneConduit/tools/aetherguard/whip/verify_native_melee.py` from the Starfield root with pefile installed. This compares the Address Library bindings and hit scaling instructions against the local 1.16.244 executable. Both non-projectile branches in 101669 select a victim and call 101670 with a null fourth argument. The latter looks up the equipped instance (101697), builds the hit (104846, including calls to perk handler 67378), and calls the target hit processor (99967). The contact multiplier applies to the builder result before dispatch.

For an in-game test, set bTraceMeshMelee=true under [Aetherguard] in ArcaneConduit.ini and inspect the [MeshMelee] lines. A contact records the intended dispatch. Event lines report the native hit fields for non-projectile weapons, including independent attacks. Match attacker, target, weapon and timing. Confirm actual health loss separately. Turn the trace off after testing.

Compare native style and mesh mode using the same actor, target and weapon. Test a clean hit and a miss, armored and unarmored targets, a damage perk, an upgraded copy with the same base ID and a legendary effect with a known trigger. Repeat with both hands. Swapping copies during windup must cancel the hit. Compare the effect itself as well as health. Effects that depend on a particular native animation event, power attack state, hit location or independent provider script need live verification. For registered primary swings, check that the final event carries the mesh point.

For a live check, equip one cached weapon without guards and test a clean miss, a glancing hit beyond nominal reach, a held overlap and a shield. Compare target health before and after each swing. Then equip a boot and verify a hit opens the kick and the return swing. Switch to native style and check the provider's regular attacks. Repeat with an NPC using Aetherguard tactics.

## Verification boundaries

### Live comparison on 2026-12-31

Use the fresh QASmoke scenario `aetherguard_adaptive_whip`. Its 44 steps exercise the inputs and capture both cameras. Check MadScience.log for rejected graph events during the run. Neither a successful input nor a visible weapon proves that a particular custom clip played. The scenario has no damage target.

| Archive and runtime | Evidence under SFCoreFixes/tools/modbot/runs | Observed result |
|---|---|---|
| Reduced before Gyre | `aetherguard_adaptive_whip_20261231-185714/result.json` | 44 passed, zero failed or skipped, no abort. Both views show the whip. Live log showed rejected right-hand crack, wave, high guard and reap events. |
| Paired with Gyre | `mcp-0d1b6f70a1ba48fe.log` | Crashed during data loading before the scenario started. No steps or result JSON. Keep the paired archive experimental. |
| Reduced with Gyre | `aetherguard_adaptive_whip_20261231-224651/result.json` | 44 passed, zero failed or skipped, no abort. Same Gyre DLL as paired. The graph rejected six cracks, four reaps, two waves and four high guards. |

The paired dump `Starfield_01-01-03-39.dmp` lists the Gyre copy of MadScience.dll. Its exception code was `0xC000000D` with a zero exception address. The saved instruction pointer was at `Starfield.exe+0x34CB8CB`, matching dumps `Starfield_12-31-04-43.dmp` and `Starfield_12-31-04-48.dmp`. This identifies a recurring failure signature. Isolate graph and bank changes before assigning a root cause.

### Long whip candidate

Run `aetherguard_adaptive_whip_20261231-225901` passed 44 steps with no failures, skips or abort. In `Build/AdaptiveSegments/long-events.log` all 12 rejected attacks started through the fallback (five cracks, four reaps, two waves and one slash). Four high guards were also rejected. No hook start was logged. The third-person reap screenshot shows the lash extended to the side. The custom arm transitions and actual target damage remain unverified.

`Build/AdaptiveSegments/AdaptiveSegments-LongWhip-MO2.zip` changes only the DLL from the reduced ZIP. Its DLL must win in MO2, including over older Gyre copies. Its ten flexible spans extend to 435 mm each, up from 338 mm. Grip, coil, guard and short cut retain their original lengths. The deployment delay at the tip increased by 18 ms after the longer tip crossed a target too early at 144 FPS. Offline primary reach measured 4.47 m and Sky Lash measured 4.83 m from grip to tip joint. The moving mesh test counted one hit at each of 120, 144 and 240 FPS. These measurements do not set damage radius.

When the whip graph rejects a stroke, the bound whip can continue its articulated stroke while the arm is free. No native attack or unmatched animation exit is sent. This fallback provides no replacement arm clip. Check for `mesh-only stroke` in the log and verify actual mesh contact and resource drain separately.

The five profiles in SegmentedSolver.h define the length of each physical link. Broad bounds reject distant geometry. Hits use posed triangle intersections and up to 24 swept vertex samples per surface between frames. Fast thin contacts can still escape the samples. The rig supplies the main hand world pose and mirrors it for first person. The articulated solver uses substeps no longer than 1/240 second during normal updates.

Offline tests use synthetic targets and real weapon surfaces. The preview uses a common animated grip, simplified shading and the smooth configuration. In game, check each weapon against exposed and shielded targets, test partial wall obstruction, verify a weapon to boot to weapon combo with a provider, and profile crowded fights at 120, 144 and 240 FPS. Check first-person alignment, tip disarm and casting separately.

## Combined player graphs and Spacer test

Run `python -B ArcaneConduit/tools/aetherguard/whip/combined.py --dll PATH --sha256 HASH` from the game folder to pin the shared runtime. The local overlay combines Gyre and the reduced whip. Keep base Arcane Conduit and DualWield installed. The two loose melee roots extend DualWield. The loose event table and Aetherguard subgraph must win along with them. Rebuild if the upstream roots change. Do not redistribute the locally merged game data.

The first Spacer run (20261231-233411) encountered Address Library ID zero. The NPC airborne check now reads bIsInAir with a ground probe fallback. Subsequent complete runs included 20270101-000040. The twelve player attacks started without a graph rejection, but the target kept 1200 HP throughout. In 20270101-035137 eleven health comparisons also showed no damage before an already-held input interrupted capture. The socket had been writing a zero matrix after a fresh bind. The next build only writes socket translation and also searches the cell for combatants missing from ProcessLists.

Use `reach_report.py RUN_DIRECTORY` to check each sequence and target ID against before/after health. A pre-input range is not the distance at impact. Inspect both views for grip and wrist timing separately.

The combined candidate with DLL SHA256 516DD64574F916705772133666EF18BD0AB40D331CDF294473DC84A7F6B6AAD0 compiled and passed package checks. Both offline test programs passed. The corrected live retest was refused at the game claim because another scenario was active. All 155 whip paths and the pre-retest Gyre DLL were verified on restoration. Keep combat damage, visibility and Gyre equip stability open until tested in game.

## Whip impact revision

The 20270101-123727 reach run tested the Finish assets with Whip View Fix (865D2161). The driver logged 112 successful steps before losing focus, without a result.json. The first-person target died without a matched WhipDamage or AdaptiveWhip contact record. Later trials reused a dead target. The whip appeared overexposed relative to the violet and cyan concepts. Inspect the camera grip and gaps between links.

Use aetherguard_adaptive_whip_isolated next. It uses separate targets and the updated reach_report.py requires positive native packets and health loss for both views. The first launch was denied at the game claim. The 189-file Aetherguard-Gyre-Impact-MO2.zip contains the new BAF3FBB1 runtime and CE1332DD collision catalog, staged only.

During an active damage window the primary whip groups decorative surfaces by physical link. It tests the previous mesh intersection to reject continuing overlap. Separation permits another impact in the same phase. A qualifying body strike needs at least 2 m/s both into the surface and relative to it. A stationary target or weapon cannot supply missing weapon speed. This threshold is provisional. Native damage is weighted by link mass share with an 18 J per-seat reference. External effects triggered independently by other plugins remain outside that scaling. Shield checks still run first. Check weapon instance, hit receipts, armor, upgrades, and repeated contacts on living Spacers before release.
