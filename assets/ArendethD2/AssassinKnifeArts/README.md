# Assassin: Knife Arts

Adds a second page of 10 skills, Knife Arts, behind the Assassin's Martial Arts tab. Every active skill needs throwing knives in hand and uses one knife per cast. The skills are weapon skills: each throw carries a share of the knife's own damage and on-hit properties, plus a physical blow of its own that grows with the skill level. Each skill has its own HD look: the mod's own knife, blade and wake meshes, built from numbers, inside edited particle effects with drawn art and its own settings. Every skill has its own sounds, shipped sealed. The 30 stock Assassin skills are not changed. Version 0.4.0.

## Requirements

- D2RMM (this folder sits in `D2RMM Custom 2.0.2\mods`).
- Diablo II: Resurrected 3.x. Works with Reign of the Warlock rules; the expansion is not needed. The mod patches both the Reign of the Warlock tables (`global\excel`) and the classic tables (`global\excel\base`).
- D2RLoader with the **SkillTab4** plugin 0.4.0 or later, which draws the new page. On the Steam copy of the game use 0.4.1 or later: the loader reports no build name there, and 0.4.0 refuses to load (see `mods\SkillTab4\README.md`).
- The **AssetMerge** D2RLoader plugin (one of the toolkit's own plugins): it adds this mod's 19 meshes to the HD model index at load time. Without it the knives, blades and wakes are invisible in HD.
- The **SealedAudio** D2RLoader package `sealedaudio-knifearts.zip` (in `dev\sealed`): the plugin and the sealed archive of this mod's sounds. Without it the skills are silent.
- No other mod is required.

## Install

1. In D2RMM: Plugins > Refresh, then enable **SkillTab4**.
2. Enable **Assassin: Knife Arts** in the mod list and set its options.
3. Click Install Mods, then start the game through D2RLoader. Do not click Install Mods while D2RLoader or the game is running: D2RMM deletes the old output first and then fails on the loaded plugin DLLs, which leaves no mods installed.

Load order: the mod adds rows at the end of the tables and does not replace files, so its position among the other skill-page mods does not matter. If you use **Dual Throw**, install it after this mod.

## Options

| Option | Default | What it does |
|---|---|---|
| Testing: all skills at level 1 (`testMode`) | Off | Every skill on the new page needs only character level 1 and no prerequisite skills, so the tree can be tried on a new character. Turn it off for normal play. |

## Skills

### Using them

- Throwing knives are item type `tkni`: Throwing Knife, Balanced Knife, Battle Dart, War Dart, Flying Knife and Winged Knife. Javelins, throwing axes and throwing potions do not work.
- Each active skill uses up one knife per cast.
- "Carries N% of the knife's damage" in a tooltip is the share of the knife's damage and on-hit properties each missile carries (100% = all of it).
- Skills marked "right button only" cannot be put on the left mouse button.
- In the current UI the number keys 1-8 cast a bound skill at the cursor at once.
- Items with "+X to Martial Arts Skills" also raise the Knife Arts skills (SkillTab4 gives the page the bonuses of its parent tab).

### Knife Arts (page 12, behind Martial Arts)

Each skill sits in the tree cell of a stock Martial Arts skill and takes its required level, its prerequisites (mapped to the Knife Arts skill in that cell) and its icon. Synergies raise the skill's own physical blow by the given percent per level of the other skill. 1 second = 25 frames.

| Skill | Tree cell | Req. level | What it does | Synergies |
|---|---|---|---|---|
| Skewer | Tiger Strike | 1 | A flat throw that goes through every enemy in its line, hitting each once. 75% of the knife. Mana 2. | Staggering Throw 8%, Peacock Fan 8% |
| Knife Juggler (passive) | Dragon Talon | 1 | Only with throwing knives in hand: attack speed +(8 + 3 per level)% and a (10 + 3 per level)% chance to keep the knife; both stop at 60%. | none |
| Skittering Blades | Fists of Fire | 6 | 2 knives plus 1 per 3 levels (at most 9) skitter along the ground on wandering paths and cut what they run into. 38% each. Mana 4. | Circle of Steel 6%, Razor Wake 6% |
| Hunting Blade | Dragon Claw | 6, needs Knife Juggler | A knife that turns in the air and follows its target. 125%. Mana 5. | Skewer 8%, Staggering Throw 8% |
| Splinter Blade | Cobra Strike | 12, needs Skewer | Breaks on the first enemy it hits (100%); its shards fly on in every direction (38% each). A steel flash where it breaks. Mana 6. | Skewer 8%, Circle of Steel 8% |
| Circle of Steel | Claws of Thunder | 18, needs Skittering Blades | A ring of knives thrown outward from you, short reach; each goes through what it hits and knocks it back. 63% each. Mana 10, 0.8 s delay, right button only. | Skittering Blades 6%, Peacock Fan 6% |
| Steel Rain | Dragon Tail | 18, needs Hunting Blade | Knives keep falling on the chosen spot for (60 + 4 per level) frames, with a steel flash where each lands. 50% each. Mana 14, 2 s delay, right button only. | Hunting Blade 7%, Razor Wake 7% |
| Razor Wake | Blades of Ice | 24, needs Circle of Steel | A low knife that goes through what it meets and drops a caltrop every few paces (every 4 frames). A caltrop lies for (100 + 5 per level) frames and cuts the first enemy that steps on it. Knife 75%, caltrop 38%. Mana 12. | Skittering Blades 6%, Steel Rain 6% |
| Staggering Throw | Dragon Flight | 24, needs Steel Rain | A heavy hilt-first throw: stuns for (20 + 1 per level) frames, at most 60, and knocks the target back; a cracked ring shows where it hits. 150%. Mana 8. | Skewer 8%, Hunting Blade 8% |
| Peacock Fan | Royal Strike | 30, needs Splinter Blade and Razor Wake | A wide fan of 5 knives plus 1 per 4 levels (at most 13), each going through what it meets. 75% each. Mana 16, 0.6 s delay. | Skewer 6%, Splinter Blade 6%, Circle of Steel 6% |

### What each skill is built from

Each skill starts from a monster's skill or missile, not from a player skill, and changes how it is delivered and its numbers. Every missile a skill uses is a copy under a new name that takes its damage from the new skill.

- Skewer: the Rogue archers' arrow, no longer stopped by what it hits.
- Skittering Blades: the Imps' charged bolts (ImpBolt), as knives, shorter lived.
- Hunting Blade: the undead mages' bone spirit (MonBoneSpirit), faster, physical, no burst at the end.
- Splinter Blade: the catapults' charged ball, thrown by hand at an enemy instead of landing on a spot.
- Circle of Steel: Baal's ring of fire (Baal Nova), as knives with knockback.
- Steel Rain: the monsters' ice storm (MonBlizzard), physical.
- Razor Wake: the desert turrets' fireball moved the way the plague vines move, shedding the catapults' ground spikes as caltrops.
- Staggering Throw: the Rogue arrow with the stun of the falling meteors.
- Peacock Fan: Mephisto's fan of poison balls (PrimePoisonball), physical, wider and faster.
- Knife Juggler: a passive with its own state (`akn_juggler`, a copy of the stock Pierce state with no visuals), added in 0.2.0 so its stats apply.

### HD looks

Made by `dev\build_meshes.py` and `dev\build_effects.py` (see For developers). Since 0.4.0 no game knife, dagger,
rock or spike model is drawn: every mesh a look shows is the mod's own, every texture a layer reads is drawn by the
mod (only the game's default, distortion and alpha-curve tables are kept), and each look has its own colours, sizes,
spin rates and counts. A stock effect is only the carrier of the layer structure and motion:

| Look | Used by | Own meshes | Carrier (motion) and own numbers |
|---|---|---|---|
| A needle stiletto on a thin cold rifled wake | Skewer | stiletto, rifled wake, four-bladed shock cone | guided arrow; thinner, longer wake and glow, fewer flecks |
| A hooked hunter's knife with a glowing blood groove, blood-red marks, dripping drops | Hunting Blade | hunter's knife, rifled wake, shock cone | guided arrow; drops fall 3x faster |
| A leaf knife with teal enamel and peacock feathers on a petal wake, glitter | Peacock Fan | peacock knife, petal wake, shock cone | guided arrow; wide fan wake, more glitter |
| A heavy chisel blade with an amber-hot edge on a churning wake, grit | Staggering Throw | heavy blade, churning wake, shock cone | guided arrow; broad wake, brighter light |
| A cracked ring in the ground, steel grit | Staggering Throw (where it hits) | - | Druid shockwave; wider ring, fewer claws |
| A kunai with a red ribbon, spinning fast | Skittering Blades | kunai | throwing star; 2x spin, thin ribbon |
| Two crescent blades round a grip ring, turning slowly | Circle of Steel | crescent ring | throwing star; 0.6x spin, wide polished ribbon |
| A knife cracked in three, white light in the cracks | Splinter Blade | cracked knife | throwing star; 1.5x spin |
| Three jagged fragments tumbling | Splinter Blade shards | fragments | throwing star; 2.5x spin |
| Steel slivers, sparks, a ring of sparks | Splinter Blade (burst) | slivers (lit) | ice arrow burst; heavier fall |
| A toothed razor disc buzzing | Razor Wake | razor disc | throwing star; 3x spin |
| Seven knife blades springing out of broken ground, a moving sheen | Razor Wake's caltrops | blades, sheen copy | fire spikes; rise from deeper, cold steel light |
| A dagger with a red tassel falling point first on a twisting trail | Steel Rain | dagger (brightness-coded), twisting trail | ice storm falling bolt; dimmer light, fewer puffs |
| Broken knives flung, steel dust and grit | Steel Rain (where a knife strikes) | broken knife (lit) | ice storm impact; smaller, slower pieces |

Notes on the carriers:
- The guided arrow's layers are all ribbons or meshes (no billboard), so its drawings run lengthwise: a round
  picture there stretches into a big shape (the 2026-11-16 effect audit found the hunter's mark doing that).
- The guided arrow's trail mesh, its shock cone and the ice storm's smoke trail fade out along their length by a
  vertex colour. The own wakes are written into copies of those files with each vertex given the stock colour for
  its height, so the fade stays. The noise on the trail mesh is drawn, then given the stock noise's brightness
  distribution (drawn art there came out at x0.09 in the 0.3.0 audit).
- The ice storm's falling bolt recolours its mesh through a gradient map by brightness: the dagger's texture paints
  each part in its own brightness band and the matching ramp gives back leather, tassel, iron and steel.

### Sounds

Made by `dev\build_audio.py` (see For developers) from the toolkit's sound library, never copied from it:

| Sound | Plays when |
|---|---|
| `akn_flick` | any throw without a sound of its own (Skewer, Skittering Blades, Hunting Blade, Splinter Blade, Razor Wake) |
| `akn_heavy` | Staggering Throw is thrown |
| `akn_fan` | Peacock Fan is thrown |
| `akn_ring` | Circle of Steel is thrown |
| `akn_rain` | Steel Rain is cast |
| `akn_impact` | a knife, shard, caltrop or falling knife hits an enemy |
| `akn_shatter` | Splinter Blade breaks |
| `akn_stagger` | Staggering Throw hits |
| `akn_caltrop` | Razor Wake drops a caltrop |
| `akn_skitter` | Skittering Blades run off |
| `akn_hunt` | Hunting Blade turns in the air |

Each has a legacy row (mono, `global\sfx\akn`) redirecting to an HD row (stereo, `hd\global\sfx\akn`), with the
channel and 3D settings of Blade Fury's throw or hit. The files ship only sealed: the SealedAudio plugin serves them from
`knifearts.mtsa` at those paths, and no loose sound file is in the mod.

Sound effects created with NOISE ALCHEMY – NOISEALCHEMY.COM

## Compatibility

- Skill page 12 (layout widget `Tab12`, label "Knife Arts" under the Martial Arts tab). Page numbers are shared by all SkillTab4 mods; each is used once (table in `mods\SkillTab4\README.md`).
- No file is replaced whole. The mod adds rows to `skills.txt`, `skilldesc.txt`, `missiles.txt` and `states.txt` (both rule sets), entries to `hd\missiles\missiles.json` and `local\lng\strings\skills.json`, and the page widgets to `global\ui\layouts\skillstreepanelhd.json`. It reads `itemtypes.txt` to check that `tkni` exists.
- It stops with an error if a skill with one of its names already exists, and skips a table set that it has already patched.
- Mods that rework the class trees (total conversions such as Reimagined, VanillaDeluxe or
  Frankenstein, converted with the toolkit's `Convert-D2RDataMod.ps1`) work since 0.2.2: each new
  skill takes its slot skill's tree cell, level, prerequisites and icon; if another mod moved or
  removed that skill, it takes the skill now in the stock cell, else another skill of the parent
  tab, else an empty cell (`placeOnTree`, written into `mod.js` by the toolkit's `TreePlacement.py`;
  the D2RMM log names each such case). Prerequisites that no longer lead to a skill of the page are
  left out. Install the conversion above this mod. On the plain game nothing changes.
- Since 0.2.3 the rows the new skills, descriptions, missiles and states are copied from are the
  plain game's (`STOCK_ROWS` in `mod.js`, written by the toolkit's `StockRows.py`), so a
  conversion's edits to those stock rows cannot leak into them (Frankenstein leaves them alone, so
  nothing changes with it). The tree placement above still follows the conversion.
- Known conflicts: none recorded.
- Optional: the **Dual Throw** mod (with its D2RLoader plugin) lets the Assassin hold throwing knives in the main hand and Alchemical Bombs from Assassin: Alchemy Tools in the off-hand; the bomb skills then throw from the off-hand. Without it the game does not allow two thrown weapons at once. Install Dual Throw after this mod.
- Graphics: in HD each skill uses the looks above (files under `hd\vfx\particles\akn`, `hd\vfx\textures\akn`, `hd\vfx\meshes\akn` and new `hd\missiles\akn_fx_*.json` definitions). The meshes reach the HD model index through rows the mod appends to `global\excel\d2rloader\assetmerge\models.txt` (the AssetMerge plugin merges every mod's rows); no `model_lod_desc.bin` is shipped. In classic graphics every knife missile uses the stock throwing knife sprite, and flashes, rings and caltrops use the sprites of the missiles they were copied from.

## Saves and removal

A character saved with this mod loses its points in the Knife Arts skills if it is loaded without the mod. The mod adds no items, so nothing else is lost. Try it on a throwaway character first, with the testing option on if you want every skill at once.

## Status

- 0.2.3 (2026-11-14): template rows from the plain game (see Compatibility). Checked offline: on the plain game the output is byte for byte 0.2.2's (test mode on and off); with Frankenstein above it the new rows equal the plain game's apart from tree placement, max level and InTown. Not seen in game.
- Seen in game on 2026-11-14 (version 0.1.0, BotHarness run, an Assassin with the testing option on, skills at level 5): page 12 opens from its label and shows the ten skills with their tooltips; with throwing knives in hand all nine active skills are usable (the Alchemy Tools bomb skills are not), each one uses up a knife and kills Fallen; Circle of Steel shows its ring of knives and Razor Wake its caltrops.
- Seen in game on 2026-11-14 (version 0.2.0): the knife models draw inside the edited effects: Circle of Steel's ring of spinning knives, Skittering Blades, Razor Wake, Hunting Blade's red mark and Staggering Throw.
- 0.2.1: the glint on Skewer's and Staggering Throw's head glow and in the steel flash drew as a huge white star, so those now use the streak and the sparks. Not yet seen in game.
- 0.3.0 (2026-11-16): own sounds (sealed) and the effect-audit fixes above. Not yet seen or heard in game.
- 0.4.0 (2026-11-29): own meshes and effects (see HD looks): 14 own models and 5 own wakes, 31 drawn textures, own numbers per look; dependencies of the stock models and textures no look shows any more are dropped from the definitions. Checked offline (harness clean, every model read back with both Granny readers, AssetMerge rows checked against the game's index). Not seen in game: neither these meshes nor any mesh written into a vertex-coloured donor have been seen drawn yet.
- Still open:
  - Skittering Blades, Circle of Steel, Steel Rain and Peacock Fan (the skills built on a monster skill) show no knife count on their skill button; the plain throws do.
  - How much of the knife's damage the sub-missiles carry (Splinter Blade's shards, Razor Wake's caltrops, Steel Rain's knives) has not been checked.
  - Knife Juggler's new state (0.2.0) is not recorded as seen working.
  - None of the 0.4.0 looks is seen in game. Worth a look first: the knives' facing in the guided-arrow layer (it scales by (3, 3, -1.5); the knives are built tip +z and divided by (3, 3, 1.5), as the Rogue page's arrows) and the wakes' fade.

## For developers

- The `<stock-rows-code>` and `<stock-rows>` blocks of `mod.js` are written by the toolkit's
  `StockRows.py` (`python "D:\games\Ai assisted toolkit\Tools\DiabloII\StockRows.py" --game <game>
  <this folder>`). It runs the mod on the plain game with every option value to find the rows it
  copies; rerun it after a game patch or when a skill starts from another source skill or missile (`--check` only reports).
- `dev\build_meshes.py` builds the 19 own meshes (run it before `build_effects.py`): every shape from numbers and every
  albedo painted (helpers as in AssassinRogue's mesh builder; a stock one-mesh vfx model is only the file template).
  The five wakes are written into copies of the stock vertex-coloured trail meshes (`WAKES`), each vertex coloured from
  the donor's colour at its height. Writes `hd\vfx\meshes\akn\*`, `dev\meshes\built.json`, previews in
  `dev\meshes\preview` and `model_index.json`; then rebuild the AssetMerge rows in `mod.js` with
  `python "D:\games\Ai assisted toolkit\Tools\DiabloII\AssetMerge.py" models --mod <this folder>`.
- `dev\build_effects.py` builds the HD looks with the toolkit's shared look builder (`EffectLooks.py`, on top of the effect editor `EffectEdit.py`, both in `D:\games\Ai assisted toolkit\Tools\DiabloII`). Since 0.3.0; it gives the same files as the old built-in loop, byte for byte. After building it removes particle files, recipes and drawn textures an earlier run left that no look uses now. Run `python dev\build_effects.py` from this folder. It needs numpy, Pillow and the game folder (`D2R_PATH`, default the Steam install). It writes:
  - `effect_art\*.png`, the drawn textures (streaks, marks, feather, sparks, shards, flecks, puffs, noises, crack ring, colour ramps, the rain dagger's coded albedo);
  - `effect_recipes\*.json`, one recipe per edited particle file;
  - `hd\vfx\textures\akn\*` and `hd\vfx\particles\akn\*`, the files the game loads;
  - `dev\preview_textures.png`, all drawn textures on one sheet;
  - the `AUTHORED` block in `mod.js` (between the `<authored-manifest>` markers; do not edit it by hand), with per look the
    stock models and textures its edits removed (`drop`), which `buildHdMissile` takes out of the definition's dependencies.
  - It ends by listing the game textures the written effects still name (defaults, distortion and alpha-curve tables).
- `dev\build_audio.py` makes and seals the sounds with the toolkit's asset production tools (`Tools\Shared`):
  - the audio agent (`audio_agent.py`) finds clips for each sound in the indexed library `D:\assets\audio`, from the own,
    reference and direct tiers only (never the restricted tier). The index gives every clip its rule (licence tier,
    whether AI tools may touch it); both are recorded per sound with the clips in `dev\audio\AUDIO_MANIFEST.json`,
    together with the credits owed;
  - `audio_rebuild.py` rebuilds each sound by plain DSP until it is under the 22% similarity bar against every clip it
    uses; the listener scores only the renders. `audio_pipeline.py check` then compares the results with the whole
    library (it caught one sound close to an unrelated clip; that one was remade from other clips);
  - the game files are staged outside the mod (`%LOCALAPPDATA%\D2RModAssets\audio_stage\AssassinKnifeArts`) and sealed
    with `Tools\SealedAudio\hosts\d2rloader\Seal-LocalAudio.ps1` into `dev\sealed\knifearts.mtsa` (signed with the
    toolkit's `aamt` signing key, which never ships) and the D2RMM package `dev\sealed\sealedaudio-knifearts.zip`.
    The script refuses to finish if any loose sound or key file is left in the mod.
  - `python dev\build_audio.py` makes missing sounds, `<names>` or `--all` remakes, `--seal-only` reseals. Afterwards
    import the new zip in D2RMM (drop it into D2RMM's `d2rloader` folder).
- After changing a look, run the script again and reinstall through D2RMM. The look a missile wears is set in the `LOOKS` table in `mod.js`.
- Offline check (runs the mod script without the game and checks what it produces):

  ```
  & 'D:\games\Ai assisted toolkit\Tools\DiabloII\Test-D2RMod.ps1' -GamePath 'D:\games\Steam\steamapps\common\Diablo II Resurrected' -Mod 'D:\games\Steam\steamapps\common\Diablo II Resurrected\D2RMM Custom 2.0.2\mods\AssassinKnifeArts'
  ```

  Add `-Config 'testMode=true'` to check the testing option. Pass all skill-page mods to `-Mod` together to catch page clashes.
- In-game bot tests: the loader's `cheat item` creates nothing; the Alchemy plugin's console command can hand out knives (`console alchemy give tkf,60` in a BotHarness script).
