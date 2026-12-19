# Sorceress: Wind, Arcane and Poison

Gives each of the Sorceress's three skill tabs a second page of 10 new skills: **Wind Spells** behind Cold
(physical damage, knockback and stun), **Poison Spells** behind Lightning, and **Arcane Spells** behind
Fire (magic damage, checked against magic resistance). The stock 30 skills are untouched; the Sorceress
then has 60 class skills. Version 2.7.2.

Every new skill starts from something a monster does (Baal's Hoarfrost and mana rift, Diablo's lightning
and ring of fire, the Finger Mage's spiders, Andariel's spray, the siege catapults' bombs, the Arach's
webs, ...) and changes how it is delivered and its numbers. None is a copy of a player skill or of a
monster skill as the monster casts it. Every missile is copied under a new name and takes its damage from
the new skill, so it grows with skill level and synergies.

## Requirements

- D2RMM with D2RLoader plugin support (written for the D2RMM Custom 2.0.2 install).
- Diablo II: Resurrected 3.x. Reign of the Warlock compatible (mod.json); both the Reign of the Warlock
  tables (`global\excel`) and the classic-rules tables (`global\excel\base`) are patched.
- D2RLoader plugin **SkillTab4 0.3.0 or later** (mod.json and mod.js). 0.3.0 draws pages 4-9, which
  covers this mod's pages 5-7; 0.4.0 (pages 4-15) is the current build and is needed when page 10-15
  mods are installed too. The SkillTab4 README notes that on the Steam copy of the game, builds that
  insisted on build name 95032 refused to load, and that since 0.4.1 the build name is only logged. Docs:
  `D:\games\Steam\steamapps\common\Diablo II Resurrected\mods\SkillTab4\README.md`.
  Without the plugin the skills exist but nothing shows them.
- Optional: the **PetAI** D2RLoader plugin. With 0.7.0 or later the Brood spiders play trapper: they
  weave web trails across your enemies' path, lie in wait while you are near, and pounce on whoever
  gets caught (`tactics.txt`, option `petTactics`). Older PetAI versions: they lay a web now and then.
  With 0.8.0 or later the Bound Caster kites.
  Without PetAI they follow and bite.
- The **AssetMerge** D2RLoader plugin (since 2.11.0): it puts this mod's own meshes in the game's
  model index. Without it the meshes are not drawn.

## 2.13.0 (2026-11-30)

- The Bound Caster's spiders are its own: the pet casts `SwaCasterSpider`, a copy of the Finger Mage's
  skill with the same behaviour and damage. That skill fires a copy of the spider missile
  (`swabcxfingermagespider`), which the mod can give its own look: a spider of violet crystal
  (`swa_arcane_spider`, coded in `dev\build_meshes.py`) over a hot star spark and a ring of broken
  arcs. The stock spider is hidden.
- The Seeker Motes' crystal heart now floats just over its ground ring (it was set far above it).

## 2.12.0 (2026-11-29)

- Own pet bodies (option `ownBodies`, on by default; needs AssetMerge). Both are made entirely in
  code: mesh, paint, skeleton, skin and eight clips (`dev\coded_bodies.py`, then
  `dev\make_body_preset.py`, the toolkit's ScaledMonster.py and `dev\own_body_files.py`). No stock
  creature is left in their files.
  - **Bound Caster** (was the Finger Mage): a hovering hooded robe of violet cloth with a bone mask
    and glowing eye slits. Shackles and broken chains hang from its wrists, and a rune ring turns
    round its waist. It glides leaning forward, thrusts its hands out to loose its spiders, and
    collapses into its robe when it dies.
  - **Brood Spider** (was the giant spider): a bloated venom spider with acid chevrons, eggs on its
    back and eight glowing eyes. It walks on an alternating gait, rears up to bite, crouches to lay
    its web, and curls its legs when it dies.
  - Each has its own HD definition, variant and state machine, and its own legacy sprites (tokens QP
    and QR, drawn from its own model and clips). Each has a monstats2 row written from empty columns
    and no stock voice.
  - What they still take from the Finger Mage and the giant spider is behaviour only: stats and
    skills. The caster's spiders are still the stock Finger Mage spider missile.

## 2.11.0 (2026-11-29)

- Own meshes, made entirely in code (`dev\build_meshes.py`, `hd\vfx\meshes\swa`, 16 models). No stock
  shape is drawn any more:
  - Grinding Skull is a stone skull with glowing eyes in a toothed grinding ring (it was
    Mephisto's horned skull).
  - Rift Wave throws twisting rift-glass blades, and Ring of Annihilation broken rings of force
    (both were Baal's tentacles).
  - Seeker Motes are crystal hearts in crossed rings (the Finger Mage's spider is hidden).
  - Starfall Orb is a star-metal orb.
  - Gust is a cup of wind blades with a knot of air ribbons.
  - Gale Stream carries spinning lances of wind (the ice shard was hidden before).
  - The tornadoes throw up leaves and twigs instead of bone chips.
  - Toad Spit is a bubbling venom gob, and Venom Spray throws barbed fangs.
  - Web Trail shoots silk-wound balls and lays a sagging web.
  - Plague Bomb is a blistered plague pod.
- Creeping Vines no longer uses the game's plague vine: each sprout is an own thorned bramble with
  venom drops, and a withered bramble when the trail ends.
- Rotting Breath has an HD look at last. The game's own version of it drew nothing in HD; now it is a
  rolling rot of fog, bubbles and cloud in the Festering Ground colours.
- Needs the AssetMerge plugin (see Requirements).

## 2.9.1 (2026-11-16)

- tactics.txt rows carry PetAI 0.10.0's 17 columns (`pick`, `stance`); no behaviour change.

## 2.9.0 (2026-11-16)

- The Bound Caster kites (PetAI 0.8.0 tactics; the option is now `petTactics` and covers both pets).
  In order, the first that fits: anything within 4 -> kite 7; three or more within 8 -> kite 8; an
  enemy within 13 -> its spiders at it; the nearest 14-24 away -> close in to 11 from it. Kiting runs
  to the safest free spot: away from every enemy near, no wall in the way and not past an enemy, at
  most 20 from you, leaning towards you; cornered, it fights. Not seen in game.

## 2.8.0 (2026-11-16)

- Brood spiders' trap play (PetAI 0.7.0 tactics, option `petTactics` since 2.9.0, on by default). SpiderLay
  lays webs wherever the spider moves while its `spiderlay` state lasts, and the webs put `slowed`
  on enemies. In order, the first that fits:
  1. a webbed enemy within 10: run up and bite it (chosen over a nearer free one);
  2. an enemy within 12 and no web trail on: SpiderLay (60 %, then 6 s);
  3. trail on and a free enemy 4-12 away: run across its path, 5 to its side (70 %, then 2 s);
  4. a free enemy 5-14 away and you within 12: lie still a moment (70 % of the turns), so enemies
     walk into the webs; the other turns, and enemies closer than 5, go to the pet AI.
  The old web rule stays as the fallback (and is all older PetAI versions use).
- Skill text: "they weave webs across your enemies' path, lie in wait and pounce on what gets caught".
- Not seen in game; harness clean with and without the option.

## Install

1. Put the `SorceressSecondPages` folder in D2RMM's `mods` folder and enable
   **Sorceress: Wind, Arcane and Poison**.
2. In D2RMM: Plugins > Refresh, enable **SkillTab4** (and **PetAI** if wanted).
3. Install mods with the game closed, then launch.
4. Check `d2rloader\logs\skilltab4.log`: it must say the skill tree was patched.

Load order: install after any mod that replaces `skills.txt`, `skilldesc.txt`, `missiles.txt`,
`monstats.txt`, `pettype.txt` or `skillstreepanelhd.json` whole; this mod appends rows to whatever
tables it finds. Running it twice is harmless (it skips tables that already have its skills). The PetAI
rules it writes (`d2rloader\petai\rules.txt`) store skill and monster row numbers, so mods that insert or
remove rows in `skills.txt` or `monstats.txt` must run before it.

## Options

| Option | Default | What it does |
|---|---|---|
| Testing: all skills at level 1 (`testMode`) | off | Every skill of the three new pages needs only character level 1 and no prerequisite skills, so the whole tree can be tried on a new character. Turn it off for normal play. |

## Skills

Each skill sits in the tree cell of a stock skill of the parent tab and takes that skill's level
requirement; its prerequisites are the new skills in the cells the stock skill's prerequisites use.
Durations are in frames in the code; 25 frames = 1 second. "Right only" skills cannot be put on the left
mouse button. "WM" = Wind Mastery.

### Wind Spells (page 5, behind Cold)

| Skill | Tree cell | Req. level | Needs | What it does | Synergies |
|---|---|---|---|---|---|
| Gust | Ice Bolt | 1 | - | A whirling gust that passes through every enemy in its path and knocks them back. Physical. | Wind Shear 12%, Gale Burst 12%, WM 6% |
| Windborne | Frozen Armor | 1 | - | Passive: faster run/walk (4 + 2 per level %, max 40) and +15 defense vs. missiles per level. | - |
| Gale Burst | Frost Nova | 6 | - | A ring of blasts thrown out around you. Physical. | Gust 10%, Wind Shear 10%, WM 6% |
| Wind Shear | Ice Blast | 6 | Gust | A fan of wind fronts (1 at first, up to 3) that leave short blasts behind. Physical. | Gale Burst 8%, Dervishes 8%, WM 6% |
| Updraft | Shiver Armor | 12 | Wind Shear, Windborne | A tornado bursts from the ground where you point; every hit stuns. Lasts 40 + 3/level frames. Right only. | Dervishes 8%, Gale Burst 8%, WM 6% |
| Dervishes | Glacial Spike | 18 | Wind Shear | 2 to 6 whirling twisters that wander through enemies and stun. | Wind Shear 8%, Maelstrom 8%, WM 6% |
| Maelstrom | Blizzard | 24 | Gale Burst, Dervishes | A storm over the chosen spot: small whirlwinds touch down across it again and again. 2 s casting delay. Right only. | Dervishes 7%, Updraft 7%, WM 6% |
| Gale Stream | Chilling Armor | 24 | Updraft | Hold to blow a stream of gusts that knock enemies back (channelled, mana per second). | Gust 6%, Wind Shear 6%, WM 6% |
| Wind Wall | Frozen Orb | 30 | Maelstrom | A wall of whirlwinds that knocks back whatever touches it; 10 s + 0.2 s/level. Right only. | Dervishes 6%, Wind Shear 6%, WM 6% |
| Wind Mastery | Cold Mastery | 30 | - | Passive: +6% damage per level to every damaging Wind skill (as a synergy) and enemy physical resistance -2% per level (max 30). | - |

### Poison Spells (page 6, behind Lightning)

| Skill | Tree cell | Req. level | Needs | What it does | Synergies |
|---|---|---|---|---|---|
| Toad Spit | Charged Bolt | 1 | - | A glob of venom: short, strong poison and knockback. | Venom Spray 12%, Creeping Vines 12% |
| Venom Spray | Static Field | 6 | - | A close fan of 5 to 12 piercing venom sprays. | Toad Spit 10%, Rolling Miasma 10% |
| Web Trail | Telekinesis | 6 | - | For a time you lay webs behind you; enemies that walk into them are slowed (25 + 2/level %, max 60). No damage. Right only. | - |
| Plague Bomb | Nova | 12 | Venom Spray | A plague ball drops on the chosen spot and bursts into rings of poison clouds. Right only. | Venom Spray 8%, Festering Ground 8% |
| Creeping Vines | Lightning | 12 | Toad Spit | 2 to 4 poisonous vines in a fan; they poison and slow by 40%. | Toad Spit 8%, Plague Bomb 8% |
| Rolling Miasma | Chain Lightning | 18 | Creeping Vines | A ring of fog rolls outward from you, poisoning everything it passes over. Right only. | Plague Bomb 7%, Rotting Breath 7% |
| Rotting Breath | Teleport | 18 | Web Trail | Hold to breathe a slow cloud of rot (channelled). | Rolling Miasma 6%, Creeping Vines 6% |
| Festering Ground | Thunder Storm | 24 | Plague Bomb, Rolling Miasma | Curses a patch of ground: poison clouds erupt from it again and again for 4 s + 0.12 s/level. 2 s casting delay. Right only. | Plague Bomb 6%, Rolling Miasma 6% |
| Brood | Energy Shield | 24 | Rotting Breath, Rolling Miasma | Summons 2 to 6 spiders that follow you and bite with poison; with PetAI 0.7.0 they weave webs across enemies' path, lie in wait and pounce on the webbed. Damage +12%/level, life +15%/level. Right only. | - |
| Poison Mastery | Lightning Mastery | 30 | - | Passive: +poison damage (20% + 6% per level after the first) and enemy poison resistance -2% per level (max 30). | - |

### Arcane Spells (page 7, behind Fire)

| Skill | Tree cell | Req. level | Needs | What it does | Synergies |
|---|---|---|---|---|---|
| Seeker Motes | Fire Bolt | 1 | - | 2 to 8 slow motes of magic that hunt down enemies. | Grinding Skull 12%, Starfall Orb 12% |
| Mana Well | Warmth | 1 | - | Passive: max mana +(5 + 2/level)% (max 60) and magic resistance +2% per level (max 40). | - |
| Grinding Skull | Inferno | 6 | - | A slow, wide skull that grinds through every enemy in its path and leaves a damaging wake. | Seeker Motes 10%, Rift Wave 10% |
| Rift Wave | Blaze | 12 | Grinding Skull | 1 to 3 tears in the air that gather speed and pass through everything. | Grinding Skull 8%, Ring of Annihilation 8% |
| Starfall Orb | Fire Ball | 12 | Seeker Motes | An orb drops on the chosen spot and bursts into 5 to 16 piercing magic bolts. Right only. | Seeker Motes 8%, Creeping Sigils 8% |
| Creeping Sigils | Fire Wall | 18 | Rift Wave | 1 to 5 lines of burning sigils creep away from you and stay on the ground (6 s + 0.2 s/level). | Rift Wave 8%, Arcane Torrent 8% |
| Bound Caster | Enchant | 18 | Mana Well, Starfall Orb | Summons up to 3 Storm Casters that hover near you and loose their spiders. Damage +12%/level, life +15%/level. Right only. | - |
| Arcane Torrent | Meteor | 24 | Starfall Orb, Creeping Sigils | Hold to pour out a torrent of magic that passes through enemies (channelled). | Creeping Sigils 6%, Grinding Skull 6% |
| Arcane Mastery | Fire Mastery | 30 | - | Passive: +magic damage (20% + 6% per level after the first) and enemy magic resistance -2% per level (max 30). | - |
| Ring of Annihilation | Hydra | 30 | Bound Caster | A ring of force rushes outward to the edge of sight, with knockback. 2 s casting delay. Right only. | Rift Wave 5%, Starfall Orb 5% |

### Notes per skill

What each skill is built from (from the comments in `mod.js`):

- **Gust**: the Overseer's healing vortex, turned into an attack that passes through and knocks back.
- **Gale Burst**: the blasts Baal's Hoarfrost leaves behind, thrown as a ring (Baal Nova).
- **Wind Shear**: Baal's Hoarfrost, sent as a fan of slower fronts.
- **Updraft**: the Death Mauler's ground eruption, as a tornado placed where you point, with the stun of
  the Ancients' twisters.
- **Dervishes**: the Colossal Ancients' fire twisters, as wind.
- **Maelstrom**: the Colossal Ancients' cold fissure, with whirlwinds instead of ice cracks.
- **Gale Stream**: the Frozen Horror's breath, held as the Sorceress's channel.
- **Wind Wall**: the Countess's fire wall, as whirlwinds.
- **Toad Spit**: the tentacle beast's spit.
- **Venom Spray**: Andariel's spray, as one fan.
- **Web Trail**: the Arach's webs (SpiderLay); the slow is partial and grows with level.
- **Plague Bomb**: the siege catapults' plague ball, dropped where you point.
- **Creeping Vines**: the vine beast's attack, as a fan.
- **Rolling Miasma**: the Maggot Queen's death cloud, cast as a ring.
- **Rotting Breath**: the Greater Mummy's breath, held as a channel.
- **Festering Ground**: Baal's taunt, erupting only poison.
- **Brood**: Arachs as pets, on the skeletons' pet AI, with a poison bite the wild ones do not have.
- **Seeker Motes**: the Finger Mage's spiders, several at once, magic damage, no drain.
- **Grinding Skull**: Mephisto's skull, slowed down, piercing, shedding a wake.
- **Rift Wave**: Baal's mana rift, as single waves in a fan, no mana drain.
- **Starfall Orb**: the siege catapults' charged ball, dropped where you point.
- **Creeping Sigils**: Diablo's running line of flame, as slow lines that stay.
- **Bound Caster**: a Storm Caster as a pet.
- **Arcane Torrent**: Diablo's lightning, as magic, held as a channel.
- **Ring of Annihilation**: Diablo's ring of fire, as magic, drawn with Baal's rift tears.

Item bonuses: "+X to Cold Skills" also raises Wind, "+X to Lightning Skills" Poison, "+X to Fire Skills"
Arcane (SkillTab4 gives a page the bonuses of the tab named in its skilldesc `ListRow`).

## Compatibility

- Uses SkillTab4 pages **5, 6 and 7** (widgets `Tab5`-`Tab7`). Page numbers are shared by all mods; see
  the table in the SkillTab4 README.
- No game file is replaced whole. Tables, `hd\missiles\missiles.json`, `hd\character\monsters.json`,
  the string files and `global\ui\layouts\skillstreepanelhd.json` are read and extended. The files in
  this folder's `hd\` are new files (`swa_*` names, or `sw*` copies of particle files and gradients next to
  the game's own), so they do not overwrite game files.
- Adds 30 skills, 2 monsters (`swacaster`, `swabrood`), 2 pet types and appends rows to the PetAI tables
  `d2rloader\petai\rules.txt` and `tactics.txt`, which other mods may share.
- Stops with an error if a skill with one of its names already exists.
- Mods that rework the class trees (total conversions such as Reimagined, VanillaDeluxe or
  Frankenstein, converted with the toolkit's `Convert-D2RDataMod.ps1`) work since 2.7.3: each new
  skill takes its slot skill's tree cell, level, prerequisites and icon; if another mod moved or
  removed that skill, it takes the skill now in the stock cell, else another skill of the parent
  tab, else an empty cell (`placeOnTree`, written into `mod.js` by the toolkit's `TreePlacement.py`;
  the D2RMM log names each such case). Prerequisites that no longer lead to a skill of the page are
  left out. Install the conversion above this mod. On the plain game nothing changes.
- Since 2.7.4 the rows the new skills, descriptions, missiles, states, monsters and pet types are
  copied from are the plain game's (`STOCK_ROWS` in `mod.js`, written by the toolkit's
  `StockRows.py`), so a conversion's edits to those stock rows no longer leak into them. With
  Frankenstein, all 30 skills used to lose `KeepCursorStateOnKill` and Bound Caster and Brood got its
  bigger groups and lower experience. The tree placement above still follows the conversion.
- Graphics: the new looks are HD effects (built in `hd\missiles\swa_fx_*.json`). Every page has drawn
  looks of its own (`AUTHORED_HD` in `mod.js`); Creeping Vines and Rotting Breath still use the monsters'
  own HD effects, and the pets use their monsters' HD bodies. With classic graphics the missiles show the
  classic sprites of the monster missiles they come from. Only the HD skill tree layout
  (`skillstreepanelhd.json`) gets the new tabs.
- Keyboard and mouse layout only: the controller layout does not get the tabs (SkillTab4 does not handle
  the controller tab cycle).
- Icons are existing Sorceress icons, reused.

## Saves and removal

A Sorceress saved with this mod loses her points in the new skills if she is loaded without it. A
Sorceress saved with version 1 of this mod should be remade: the 30 new skills are different ones now
(mod.json).

## Status

- 2.7.4 (2026-11-14): template rows from the plain game (see Compatibility). Checked offline: on the plain game the output is byte for byte 2.7.3's (default options, test mode on and off); with Frankenstein above it the new rows equal the plain game's apart from tree placement, max level and InTown. Not seen in game.
- 2.7.2: the passives Windborne, Wind Mastery, Mana Well, Arcane Mastery and Poison Mastery each have a state of their own (swawindborne, swawindmastery, swamanawell, swaarcanemastery, swapoisonmastery; copies of the stock Pierce state with no visuals). The game applies a passive's stats only while its state is on (seen with Blood Magic, 2026-11-14); before this they may have done nothing. Not yet seen in game.

The header of `mod.js` says "Untested (nothing here has run in the game)", but the code records one
in-game result: a missile size of 4 made the game assert (`nSize < NUM_COLLISION_SIZES`, Collisn.cpp,
named in `d2rloader.log`; user saw it 2026-11-13, per `dev\validate.js`). That made Grinding Skull die
where it was cast in versions 2.5.0 - 2.6.1; it now uses size 3. Nothing else is recorded as seen.

Listed in `mod.js` as most likely to need work:

- Monster missiles fired by a player (their missile functions have only run for monsters).
- Updraft, Maelstrom, Starfall Orb, Plague Bomb, Festering Ground: the missile is simply created at the
  target point (as Meteor does) where the monster versions arrive from a catapult or from Baal.
- Web Trail and Creeping Vines: the slow comes from the missiles' own hit functions.
- Bound Caster and Brood: monsters turned into pets.
- Updraft: the Death Mauler's eruption with the twisters' stun function.
- Arcane Torrent and Rotting Breath: the Sorceress's channel cast with monster missiles.
- Wind Mastery's `passive_dmg_pierce` stat is taken to be physical pierce by its name.
- Position of the page labels (the `rect` near the end of `mod.js`).
- All numbers are first guesses.

## For developers

- The `<stock-rows-code>` and `<stock-rows>` blocks of `mod.js` are written by the toolkit's
  `StockRows.py` (`python "D:\games\Ai assisted toolkit\Tools\DiabloII\StockRows.py" --game <game>
  <this folder>`). It runs the mod on the plain game with every option value to find the rows it
  copies; rerun it after a game patch or when the mod copies other rows (`--check` only reports).
- `dev\build_effects.py` builds the drawn HD effects with the toolkit's effect editor core
  (`D:\games\Ai assisted toolkit\Tools\DiabloII\EffectEdit.py`, plus `HdTexture.py`). Run it from the mod
  folder: `python dev\build_effects.py`. Needs numpy, Pillow and the game folder in `D2R_PATH` (its
  default, `D:\games\Diablo II Resurrected`, is not a game folder). It writes:
  - `effect_art\*.png`: the drawn textures,
  - `effect_recipes\*.json`: one recipe per effect, which open in the effect editor
    (`Start-D2REffectEditor.ps1 -OutDir <this mod>`) for hand adjustment,
  - `hd\vfx\textures\swa\*` and `hd\vfx\particles\swa\*`: what the game loads,
  - `dev\effect_sheets\*.png`: before/after pictures of every changed layer,
  - the `AUTHORED` / `AUTHORED_HD` block in `mod.js` (do not edit it by hand).
- The recoloured wind effects (`RECOLORED` block, `sw*` files under `hd\vfx\...\missiles` and
  `hd\vfx\textures\gradient`, `recolored_effects.report.json`) come from the toolkit:
  `New-RecoloredEffect.ps1 -Preset Presets\sorceress_wind_effects.json -OutDir <this mod folder> -PatchMod`.
- `dev\validate.js` runs `mod.js` against the vanilla tables with a mock D2RMM and checks every
  reference (skills, missiles, states, stats, monsters, strings, tree cells, both table sets):
  `node dev\validate.js <mod folder>`. It reads vanilla files from `dev\vanilla` or `D2R_VANILLA`,
  dumped by `python dev\dump_vanilla.py <out folder>` (that script has the game path
  `D:\games\Diablo II Resurrected` written into it).
- Offline check with the toolkit harness:

  ```powershell
  & 'D:\games\Ai assisted toolkit\Tools\DiabloII\Test-D2RMod.ps1' -GamePath 'D:\games\Steam\steamapps\common\Diablo II Resurrected' -Mod '<D2RMM>\mods\SorceressSecondPages'
  ```

## Sounds

The 25 active skills have their own cast sounds (option `ownSounds`), made with the AAMT toolkit's audio stage from
the licensed library, each asset used only as its licence tier allows, and shipped only sealed: import
`<game>\mods\SorceressSecondPages\dist\sealedaudio-sorceresssecondpages.zip` in D2RMM's D2RLoader plugin manager.
Needs SealedAudio 1.4.1 or later (1.4.0 silenced every sound effect, see the toolkit's SealedAudio notes).

Sound effects created with NOISE ALCHEMY – NOISEALCHEMY.COM
