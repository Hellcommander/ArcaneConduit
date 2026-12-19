# Assassin: Alchemy Tools

Adds a new thrown weapon type for the Assassin, the Alchemical Bomb, and a second page of 10 skills, Alchemy Tools, behind the Traps tab. Bomb Casings are bought from vendors and mixed in the Horadric Cube with up to three reagents (gems, potions, skulls, runes) into Alchemical Bombs that carry what the reagents give, plus a bonus when reagents react. Each skill is a way of delivering a bomb (hurl, scatter, roll, mine, cluster, ring, mortar, carpet, cord); the mix decides what it does to what it hits. The 30 stock Assassin skills are not changed. Version 0.6.0 (works with the Alchemy plugin 0.4.0).

## Requirements

- D2RMM (this folder sits in `D2RMM Custom 2.0.2\mods`).
- Diablo II: Resurrected 3.x. Works with Reign of the Warlock rules; the expansion is not needed. The mod patches both the Reign of the Warlock tables (`global\excel`) and the classic tables (`global\excel\base`).
- D2RLoader with two plugins:
  - **SkillTab4** 0.4.0 or later, which draws the new page. On the Steam copy of the game use 0.4.1 or later: the loader reports no build name there, and 0.4.0 refuses to load (see `mods\SkillTab4\README.md`).
  - **Alchemy** 0.4.0, which mixes the bombs (`mods\Alchemy\README.md`). Plugin and mod versions go together: the three-reagent reactions need plugin 0.3.0 or later (the `tagc` column), and the stock potion swaps this version writes (`swaps.txt`) need plugin 0.4.0. Without the Alchemy plugin the casings can still be thrown and used with the skills, but not mixed.
- The **SealedAudio** D2RLoader package `sealedaudio-alchemytools.zip` (in `dev\sealed`): the plugin and the sealed archive of this mod's sounds. Without it the bombs are silent. It carries the same `sealedaudio.dll` (1.4.1) as the other sealed mods' packages, so they install side by side.
- The **AssetMerge** D2RLoader plugin for the bombs' own models (option `ownMeshes`, on by default). Without it those models are invisible: turn the option off and the game's potion models are used instead.
- No other mod is required.

## Install

1. In D2RMM: Plugins > Refresh, then enable **SkillTab4**, **Alchemy** and **AssetMerge**. Import `dev\sealed\sealedaudio-alchemytools.zip` (drop it into D2RMM's `d2rloader` folder) for the sounds.
2. Enable **Assassin: Alchemy Tools** in the mod list and set its options.
3. Click Install Mods, then start the game through D2RLoader. Do not click Install Mods while D2RLoader or the game is running: D2RMM deletes the old output first and then fails on the loaded plugin DLLs (`alchemy.dll`), which leaves no mods installed.

Load order: the mod adds rows at the end of the tables, so its position among the other skill-page mods does not matter. If you use **Dual Throw**, install it after this mod.

## Options

| Option | Default | What it does |
|---|---|---|
| Bombs on their own vendor tab (`vendorTab`) | On | Vendors get a fifth tab, Bombs, and Bomb Casings and the stock throwing potions are sold there instead of on the Misc tab. The four stock tabs are made narrower so five fit. Not yet seen in the game: if a vendor window misbehaves, turn this off and the casings go back to the Misc tab. |
| Own bomb models (`ownMeshes`) | On | The two items and every skill's bomb in flight are models of their own (see HD looks). Needs the AssetMerge plugin; off: the game's potion models. |
| Testing: all skills at level 1 (`testMode`) | Off | Every skill on the new page needs only character level 1 and no prerequisite skills, so the tree can be tried on a new character. Turn it off for normal play. |

## Items

| Item | Code | Where it comes from | Thrown damage | Stack |
|---|---|---|---|---|
| Bomb Casing | `abk` | Sold by vendors (below) | 4-9 | 20-80 |
| Alchemical Bomb | `abm` | Mixing casings with reagents | 8-16 | 20-80 |

- Both belong to the new item type Alchemical Bomb (`abom`): a thrown weapon type copied from the throwing potions, for the Assassin only. Both look like the Fulminating Potion.
- Thrown with a plain left click (no skill), a bomb bursts on the first enemy like an exploding potion and carries the character's thrown damage and the bomb's properties.
- The skills also accept the game's own throwing potions (Oil, Exploding, Fulminating, Rancid, Choking and Strangling Gas). With the Alchemy plugin loaded, a skill thrown with one of them also carries that potion's fire or poison, in proportion to the skill's share, and a bursting flask leaves the gas potions' cloud. Javelins and throwing knives do not work with these skills.

### Where casings are sold

- Bomb Casings are in the permanent stock of every vendor the table lists: Akara, Gheed and Charsi (Act 1), Lysander, Elzix and Fara (Act 2), Alkor and Hratli (Act 3), Jamella and Halbu (Act 4), Malah and Larzuk (Act 5).
- The stock throwing potions that no vendor sells yet are added to the same vendors: Fulminating Potion and Strangling Gas Potion from Act 1 on, Exploding Potion and Choking Gas Potion from Act 2 on, Oil Potion and Rancid Gas Potion from Act 3 on.
- With the vendor tab option on, all of these are on the Bombs tab.

### Mixing

Put one stack of Bomb Casings and one to three reagents in the Horadric Cube and right-click the casings. The Alchemy plugin turns the whole stack into Alchemical Bombs, uses up one of each reagent, and gives the bombs:

- what each reagent gives (table below; the same property from several reagents is added up), and
- the bonus of every reaction the mix qualifies for: three reagents can set off up to three pair reactions and one three-reagent reaction.

If anything is wrong (an item that is not a reagent, too many reagents, no room) nothing is used up and the loader's console says why. A mixed bomb cannot be mixed again. A guest in a TCP/IP game cannot mix. The order of the reagents does not matter.

The full list of reagent kinds, rune spells and all 69 reactions (55 pair, 14 three-reagent) is in [COMBOS.md](COMBOS.md).

| Reagent | Kind | Gives |
|---|---|---|
| Rubies | fire | Fire damage 4-8 times g² (g = 1 for chipped to 5 for perfect: 4-8 up to 100-200) |
| Sapphires | cold | Cold damage 3-5 times g², chill (50 + 25 g) frames |
| Topazes | ltng | Lightning damage 1 to 14 times g² |
| Emeralds | pois | 14 times g² poison damage over 3 s |
| Amethysts | force | Physical damage 3-6 times g² |
| Diamonds | arcane | Magic damage 2-4 times g² |
| Skulls | blood | 5 g% open wounds |
| Oil Potion | blast | Knockback, fire damage 5-10 |
| Exploding Potion | blast | Knockback, fire damage 10-20 |
| Fulminating Potion | blast | Knockback, fire damage 20-40 |
| Rancid Gas Potion | gas | Slows target 10%, 20 poison damage over 3 s |
| Choking Gas Potion | gas | Slows target 15%, 50 poison damage over 3 s |
| Strangling Gas Potion | gas | Slows target 20%, 110 poison damage over 3 s |
| Antidote Potion | solvent | -12% target defense |
| Thawing Potion | cold | Freezes target +2 |
| Stamina Potion | gas | Slows target 12% |
| Healing potions, Minor to Super | blood | 1% to 5% life stolen |
| Mana potions, Minor to Super | arcane | 1% to 5% mana stolen |
| Rejuvenation Potion | blood | 3% life and 3% mana stolen |
| Full Rejuvenation Potion | blood | 5% life and 5% mana stolen |
| Runes El to Zod (33) | none | A chance to cast a spell when the bomb hits if that skill exists in the active ruleset (spells, chances and levels in COMBOS.md) |

## Skills

### Using them

- Every active skill needs a bomb (or a stock throwing potion) in hand and uses one up per cast.
- Each skill deals a physical blast of its own that grows with its level, and its missiles carry a share of the bomb's damage and on-hit properties. "Carries N% of the bomb's damage" in a tooltip is that share (100% = all of it).
- Skills marked "right button only" cannot be put on the left mouse button.
- Items with "+X to Traps Skills" also raise the Alchemy Tools skills (SkillTab4 gives the page the bonuses of its parent tab).

### Alchemy Tools (page 11, behind Traps)

Each skill sits in the tree cell of a stock Traps skill and takes its required level, its prerequisites (mapped to the Alchemy Tools skill in that cell) and its icon. Synergies raise the skill's own blast by the given percent per level of the other skill. 1 second = 25 frames.

| Skill | Tree cell | Req. level | What it does | Synergies |
|---|---|---|---|---|
| Hurl Bomb | Fire Trauma | 1 | One bomb lobbed onto the clicked spot, the way Fire Trauma's bomb is: it bursts there, or on the first enemy in its way, and the blast catches everything close. 100% of the bomb. Mana 2. | Scatter Vials 8%, Mortar Shell 8% |
| Scatter Vials | Shock Field | 6, needs Hurl Bomb | The charge split over 3 vials plus 1 per 5 levels (at most 8), thrown as a fan: many small bursts. 50% each. Mana 5. | Hurl Bomb 8%, Bandolier Burst 8% |
| Rolling Bomb | Blade Sentinel | 6 | A heavy bomb bowled slowly along the ground: it goes through everything in its way, hits each enemy once and knocks it back. It never bursts. 75%. Mana 4. | Detonating Cord 8%, Proximity Mine 8% |
| Proximity Mine | Charged Bolt Sentry | 12, needs Scatter Vials | Lobbed onto the clicked spot, it lies armed for (250 + 10 per level) frames and goes off under the first enemy to step on it. 100%. Mana 6, right button only. | Rolling Bomb 10%, Carpet Bombing 10% |
| Cluster Flask | Wake of Fire Sentry | 12, needs Hurl Bomb | A flask lobbed onto the chosen spot breaks open and bomblets run out in every direction. 38% each. Mana 8, right button only. | Hurl Bomb 8%, Mortar Shell 8% |
| Bandolier Burst | Blade Fury | 18, needs Rolling Bomb and Cluster Flask | A full ring of flasks flies out from you, each bursting on the first enemy it meets. 50% each. Mana 14, 1 s delay, right button only. | Scatter Vials 6%, Cluster Flask 6% |
| Master Mixer (passive) | Lightning Sentry | 24, needs Proximity Mine | +4% per level to the fire, cold, lightning and poison damage you deal. | none |
| Mortar Shell | Inferno Sentry | 24, needs Cluster Flask | A shell thrown high comes down on the chosen spot a moment later: a wide blast that stuns for (15 + 1 per 2 levels) frames, at most 50, and knocks back. 150%. Mana 16, 1 s delay, right button only. | Hurl Bomb 8%, Cluster Flask 8% |
| Carpet Bombing | Death Sentry | 30, needs Master Mixer | One bomb broken into a rain of charges: blasts keep going off over the chosen place for (75 + 2 per level) frames. 50% each. Mana 24, 2 s delay, right button only. | Proximity Mine 7%, Bandolier Burst 7% |
| Detonating Cord | Blade Shield | 30, needs Bandolier Burst | A fuse runs out ahead of you and sets off a charge every few paces (every 4 frames); each charge keeps burning for (20 + 1 per level) frames. 31% per charge. Mana 18. | Rolling Bomb 6%, Bandolier Burst 6% |

### What each skill is built from

Every missile a skill uses is a copy under a new name that takes its damage from the new skill. The thrown flasks (Hurl Bomb, Scatter Vials and a plain throw) were given an arrow's collision settings so they burst on the first enemy instead of flying over close targets.

- Hurl Bomb, Scatter Vials: the exploding potion's missile; Scatter Vials throws it as Mephisto's fan of poison balls (PrimePoisonball) does.
- Rolling Bomb: the Regurgitators' thrown corpse (`regurgitatorcorpse`), with the Fulminating Potion's look, slowed, piercing, with knockback.
- Proximity Mine: the catapults' spike (in the air, on the ground, explosion), lying much longer and not set off by allies.
- Cluster Flask: the catapults' charged ball and its bolts, as a flask and bomblets.
- Bandolier Burst: Baal's ring of fire (Baal Nova), as flasks.
- Mortar Shell: the monsters' meteor (HellMeteor), with a stun.
- Carpet Bombing: the cold fissure (Cold Fissure, a Reign of the Warlock skill), its cracks turned into bomb blasts.
- Detonating Cord: the desert turrets' fireball moved the way the plague vines move, shedding the catapults' ground fire as charges.
- Master Mixer: a passive giving the four elemental masteries. Since 0.4.1 it has a state of its own (`aatmmpassive`, a copy of the stock Pierce state with no visuals): the game applies a passive's stats only while its state is on (seen with Blood Magic). Not yet seen in game.

### HD looks

The bombs are models of their own (`dev\build_meshes.py`: every shape built from numbers and every surface painted there; the AssetMerge plugin lists them in the game's model index). In flight they ride the stock potion effects' mesh layer, so they tumble as a thrown potion does:

| Model | Shown as |
|---|---|
| Bomb Casing: black iron sphere, riveted brass bands, cork, coiled fuse | the item on the ground and in hand; a casing thrown plainly |
| Alchemical Bomb: glass sphere of glowing violet and orange brew in an iron cage, brass collar, lit fuse | the item on the ground and in hand; a bomb thrown plainly; Hurl Bomb |
| vial: slim corked vial of brew tied with cord | Scatter Vials, Bandolier Burst |
| rolling bomb: heavy studded iron ball with a burning fuse | Rolling Bomb |
| mine: flat iron disc, pressure plate, studs, a dark glass window | Proximity Mine in the air, and lying armed (a model, with its glow as a small dome over the window) |
| carboy: big round flask of brew in a rope net | Cluster Flask |
| bomblet: small iron ball with a short burning fuse | Cluster Flask's bomblets |
| shell: finned iron shell with a brass nose | Mortar Shell |
| charge: three paper-wrapped cartridges tied with cord | Detonating Cord's charges (under their burning look) |

A skill thrown with one of the game's own throwing potions shows that potion in flight. Stills of every model: `dev\meshes\preview\all.png`.

The blasts use effects made by `dev\build_effects.py`: chemistry instead of fire (fumes and bubbles for flame, a splash for the flash, flying glass for sparks, a ring of droplets for the shockwave), one colour ramp per kind of blast.

| Look | Used by |
|---|---|
| burst | The bursts of plain thrown bombs, Hurl Bomb, Scatter Vials, Bandolier Burst and Cluster Flask |
| shellburst | Mortar Shell's blast |
| mine, mineburst | Proximity Mine lying on the ground and going off |
| carpet | Carpet Bombing's blasts |
| fuse, charge | Detonating Cord's fuse and its burning charges |

### Sounds

Every bomb has sounds of its own: a lob and a volley for the throws, a flask bursting, small pops (vials, bomblets, the ring, the carpet), the rolling bomb, a mine arming and going off, the mortar landing, the burning cord and a gas cloud let out. They are made by `dev\build_audio.py` with the toolkit's asset production tools from the licensed library `D:\assets\audio`: the audio agent picks clips by purpose, each clip used under its own rule from the library index (licence tier own, reference or direct; never the restricted tier), and every sound is rebuilt by plain DSP until it is unlike every clip it used and passes the library-wide copy check. `dev\audio\AUDIO_MANIFEST.json` lists each sound's clips and their rules. The sounds ship only sealed (`dev\sealed\alchemytools.mtsa`, signed with the toolkit's `aamt` key) in the package above.

Sound effects created with NOISE ALCHEMY – NOISEALCHEMY.COM

## Compatibility

- Skill page 11 (layout widget `Tab11`, label "Alchemy Tools" under the Traps tab). Page numbers are shared by all SkillTab4 mods; each is used once (table in `mods\SkillTab4\README.md`).
- Files written whole: the Alchemy plugin's tables `global\excel\d2rloader\alchemy\mixer.txt`, `reagents.txt`, `reactions.txt` and `swaps.txt` (and the same under `global\excel\base\`). Another mod that writes these replaces this mod's rules.
- Everything else is added to, not replaced: rows in `skills.txt`, `skilldesc.txt`, `missiles.txt`, `itemtypes.txt` and `weapons.txt` (both rule sets), the vendor stock columns of the throwing potions, entries in `hd\missiles\missiles.json`, `hd\items\items.json`, `local\lng\strings\skills.json` and `item-names.json`, and the page widgets in `global\ui\layouts\skillstreepanelhd.json`. With the vendor tab option on it also adds a row to `storepage.txt`, moves the throwing potions' item type to that store page, and adds a fifth tab to `global\ui\layouts\vendorpanellayouthd.json`; another mod that changes the vendor tab bar may clash with that.
- The mod stops with an error if one of its skill names, the item type `abom` or the item codes `abk`/`abm` already exist, if a reagent is not an item of the game, or if `weapons.txt` does not number missiles by their row in `missiles.txt`.
- Mods that rework the class trees (total conversions such as Reimagined, VanillaDeluxe or
  Frankenstein, converted with the toolkit's `Convert-D2RDataMod.ps1`) work since 0.4.2: each new
  skill takes its slot skill's tree cell, level, prerequisites and icon; if another mod moved or
  removed that skill, it takes the skill now in the stock cell, else another skill of the parent
  tab, else an empty cell (`placeOnTree`, written into `mod.js` by the toolkit's `TreePlacement.py`;
  the D2RMM log names each such case). Prerequisites that no longer lead to a skill of the page are
  left out. Install the conversion above this mod. On the plain game nothing changes.
- Since 0.4.3 the rows the new skills, descriptions, missiles, states, the bomb item type and the
  two items are copied from are the plain game's (`STOCK_ROWS` in `mod.js`, written by the toolkit's
  `StockRows.py`), so a conversion's edits to those stock rows no longer leak into them. With
  Frankenstein, the Bomb Casing and the Alchemical Bomb used to get its Fulminating Potion's
  `ShowLevel` and `hasinv`. What a bomb takes from the potion a character actually throws it with
  (oil fire, gas clouds) still comes from the installed potions, and the missile numbers in
  weapons.txt follow the installed missile table. The tree placement above still follows the conversion.
- Known conflicts: none recorded.
- Optional: the **Dual Throw** mod (with its D2RLoader plugin) lets the Assassin hold throwing knives (for Assassin: Knife Arts) in the main hand and Alchemical Bombs in the off-hand; the bomb skills then throw from the off-hand. Without it the game does not allow two thrown weapons at once. Install Dual Throw after this mod.
- Graphics: in HD the blasts use the looks above (files under `hd\vfx\particles\aat`, `hd\vfx\textures\aat` and new `hd\missiles\aat_fx_*.json` definitions); the items have inventory pictures of their own (an iron casing with brass bands and a cork; a caged glass bomb glowing violet and orange) and models of their own on the ground and in hand (the Fulminating Potion's with `ownMeshes` off). In classic graphics the missiles use the sprites of the potions, spikes and blasts they were copied from.

## Saves and removal

A character saved with this mod loses its points in the Alchemy Tools skills, and its Bomb Casings and Alchemical Bombs, if it is loaded without the mod. Disabling only the Alchemy plugin keeps the items and skills but stops mixing. Try it on a throwaway character first, with the testing option on if you want every skill at once.

## Status

- 0.6.0 (2026-11-29): own models for the two items and for every skill's bomb in flight, the armed mine and the cord's charges (10 coded meshes via AssetMerge, option `ownMeshes`); a plainly thrown casing is a missile of its own so it can show the casing. Checked offline only (both Granny readers, Test-D2RMod 0 warnings); not seen in game.
- 0.5.0 (2026-11-19): after the user's test (lack of collision with enemies, projectiles not thrown to the mouse target), Hurl Bomb and Proximity Mine are lobbed onto the clicked spot as the stock Fire Trauma bomb is (`lob`, no start function; the javelin start function 4 flew the missile its whole range in a straight line, whatever was clicked), with a range of 50. Ten sealed sounds. Own inventory pictures for the Bomb Casing and the Alchemical Bomb. Checked offline only; not seen in game.
- 0.4.3 (2026-11-14): template rows from the plain game (see Compatibility). Checked offline: on the plain game the output is byte for byte 0.4.2's (test mode and the vendor tab on and off); with Frankenstein above it the new rows equal the plain game's apart from tree placement, max level, InTown and the missile numbers in weapons.txt. Not seen in game.
- The header of `mod.js` says: checked without the game with the toolkit's `Test-D2RMod.ps1`; nothing has run in the game. Listed there as most likely to need work:
  - a skill with `decquant` and an item type of its own on carriers never thrown by hand (the at-target and ring skills);
  - how much of the bomb's damage sub-missiles carry (the mine on the ground, the cluster's bomblets, the carpet's blasts, the cord's charges);
  - properties on a normal-quality thrown item made by the plugin, and "chance to cast" (the rune reagents) going off from a skill's missile;
  - Class = ass on a thrown item type; the casing's place in the vendors' stock.
- A later note in `mod.js`: seen in game on 2026-11-14, flasks with only `CollideType` 3 did not hit units at all; they now carry the same collision flags as an arrow. The fixed flasks are not recorded as seen.
- The vendor tab option is not yet seen in the game.
- The Alchemy plugin's README records that plugin 0.2.0 mixed in the game on 2026-11-13 (BotHarness, console commands): 20 casings with an Antidote and a Thawing Potion became 20 Alchemical Bombs with "-12% Target Defense" and "Freezes Target +2". Mixing by right-clicking the casings and the reaction bonuses had not been tried. The stock potion swaps of plugin 0.4.0 are not recorded as tested.
- The Knife Arts in-game check on 2026-11-14 noted that the bomb skills could not be used with knives in hand, as intended.

## For developers

- The `<stock-rows-code>` and `<stock-rows>` blocks of `mod.js` are written by the toolkit's
  `StockRows.py` (`python "D:\games\Ai assisted toolkit\Tools\DiabloII\StockRows.py" --game <game>
  <this folder>`). It runs the mod on the plain game with every option value to find the rows it
  copies; rerun it after a game patch or when a skill starts from another source skill or missile (`--check` only reports).
- `dev\build_combos.js` generates the mixing rules: the extra reagents (potions, rejuvenations), the rune procs and every reaction. Run `node dev\build_combos.js` from this folder. It rewrites the block between the `<combos>` markers in `mod.js` and `COMBOS.md`. To change the rules, edit the tables in the script and run it again; `mod.js` turns the names (kinds, property codes, skill names) into the numbers the plugin needs. The gems and the base potion reagents are in `mod.js` itself (`GEMS`, `REAGENTS`).
- `dev\build_effects.py` builds the HD blast effects with the toolkit's effect editor (`D:\games\Ai assisted toolkit\Tools\DiabloII\EffectEdit.py`). Run `python dev\build_effects.py` from this folder. It needs numpy, Pillow and the game folder (`D2R_PATH`, default the Steam install). It writes `effect_art\*.png` (drawn textures), `effect_recipes\*.json` (one recipe per edited particle file; open them in the effect editor with `Start-D2REffectEditor.ps1 -OutDir <this mod>` to adjust by hand), `hd\vfx\textures\aat\*`, `hd\vfx\particles\aat\*`, `dev\preview_textures.png` and the `AUTHORED` block in `mod.js` (do not edit it by hand). Which missile wears which look is the `LOOKS` table in `mod.js`.
- `dev\build_audio.py` makes and seals the sounds (see Sounds); `python dev\build_audio.py <name>` remakes one, `--seal-only` repacks. The staged files live outside the mod in `%LOCALAPPDATA%\D2RModAssets\audio_stage\AssassinAlchemyTools`. A remade sound must also pass the copy check against the whole library: the throw sound needed four tries (short whooshes resemble unrelated clips).
- `dev\build_meshes.py` builds the 10 models into `hd\vfx\meshes\aat` (stills in `dev\meshes\preview`) and `model_index.json`; then run the toolkit's `python AssetMerge.py models --mod <this folder>` for the `<assetmerge:models>` block of mod.js, and `dev\build_effects.py` for the mesh looks (`flask*`, `mine`).
- `dev\build_items.py` paints the casing's and bomb's inventory pictures with the local SD 3.5 and cuts them out with BiRefNet (`paint` four seeds each, `sheet` a contact sheet, `build` the seeds in `CHOSEN` into `hd\global\ui\items\weapon\potion\aat_*.sprite`, 98 px and 49 px .lowend). Paintings and cut-outs stay in `dev\item_art`. It takes the toolkit's GPU lease: never run it while the game or another GPU job runs.
- `dev\bot-first-check.txt` is a BotHarness script for a first look in the game (skills, items, screenshots of the page, a tooltip and the inventory; it does not throw or mix): `Invoke-D2RBotTest.ps1 -Script <file> -Character <name>`. Its header still names the old game folder `D:\games\Diablo II Resurrected`, and it uses `cheat item`, which the loader accepts but which creates nothing; use the Alchemy plugin's `console alchemy give <code>[,<quantity>]` instead.
- `needed_files.json` is a list of the game files the mods read, written by the harness's `-Manifest` option during an earlier check (mod 0.1.0).
- Offline check (runs the mod script without the game and checks what it produces):

  ```
  & 'D:\games\Ai assisted toolkit\Tools\DiabloII\Test-D2RMod.ps1' -GamePath 'D:\games\Steam\steamapps\common\Diablo II Resurrected' -Mod 'D:\games\Steam\steamapps\common\Diablo II Resurrected\D2RMM Custom 2.0.2\mods\AssassinAlchemyTools'
  ```

  Add `-Config 'testMode=true'` or `-Config 'vendorTab=false'` to check the options. Pass all skill-page mods to `-Mod` together to catch page clashes.
