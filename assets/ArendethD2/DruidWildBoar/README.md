# Druid: Wild Boar Form

Ten extra Druid skills on another page of the Shape Shifting tab: the Druid becomes the old tusker
of the deep wood, a great bristled wild boar. It gores and rakes with its tusks, ploughs up the
earth, wallows in mud and calls the phantom sounder of the old forest. Shape Shifting is untouched.
Version 0.5.0 (2026-12-05: own legacy sprites). Not yet seen in game.

## 0.5.0: own legacy look

In legacy graphics the form was the Werebear (token TG, monstats2 row `bear`). It now has its own
token `WU`: sprites drawn from the boar's own body and clips by the toolkit's HdToLegacy
(`dev\own_body_files.py`, sheets in `dev\legacy\`), for the 11 modes the form plays (NU WL RN GH A1
A2 BL SC S1 S3 S4), at the Werebear's frame counts, directions and speeds, because the authored clips
are keyed to that timing. The timing reaches animdata through AssetMerge (block
`<assetmerge:animdata>`), and its `monstats2` row is written from empty columns (one part, TR). The
form's monstats row is still the Werebear's: that is its behaviour as a form, not its look.

## 0.4.1: the invisible form

In game (2026-11-30) the Wild Boar form made the player invisible, and the Cindertusk boars,
which use the same kind of body, were invisible too. Every own body built on the Sand Leaper's
container (its tinted material) has never been seen drawn, while the Death Caps on the Hydra's
container were. The body is now rebuilt on the Hydra's container (toolkit `Presets\wild_boar.json`
and `dev\boar_clips.py`: `"template": "hydra1"`, the same mesh, skeleton and clips), and
`dev\own_body_files.py` writes its HD definition from scratch: the boar's own files only, scale 1,
and the layers of the stock Hydra's definition (9), whose mesh layer (8) this container carries.
Not yet confirmed in game.

## 0.4.0: own meshes and overlays

Every mesh the boar's effects draw is now the mod's own, built from numbers in
`dev\build_meshes.py` with its own painted albedo, normal and ORM maps (a stock one-mesh vfx model
is only the file-format container, and its exporter names are renamed). Up to 0.3.0 the stone tusk
and the gore rock were recoloured copies of the stock fire spike and molten boulder, and the
effects drew a dozen more stock meshes (eruption pillars, fire cylinders, the armageddon rock and
its fire cap, lava rocks, the arrow's trail and cone).

| Mesh | Skill (effect it fills) | What it is |
|---|---|---|
| `wb_stonetusks` (+ `_tips`) | Earthen Tusks | five curved tusks of bone-coloured stone bursting from broken earth |
| `wb_earthclod` | Gore | a torn clod of earth with pebbles and root ends |
| `wb_earthspire_a/b/c` | Root Furrow, Stampede's burrow | heaved pillars of packed earth, stones and roots (15-20 tall, as the eruption's pillars) |
| `wb_dustcolumn` | Root Furrow, Stampede (burrow, boar's trail) | a ragged tube of thrown dust |
| `wb_mistcolumn` | Stampede's burrow | a wide wavering tube of mist |
| `wb_mudpool_disc` | Mud Wallow | the wallow: a sunk mud disc with a raised lip and lumps |
| `wb_spurstone`, `wb_spurshroud` | Sinkhole's spurs | a broken block of stone with shards of strata; a ragged dust shroud round it |
| `wb_pebble` | Sinkhole's spurs | small standing stones (in place of the lava rocks) |
| `wb_bowwave` | Stampede | the phantom boar's bow wave: a flared, rippled cone of mist |
| `wb_phantom_boar` | Stampede | the form's own body made one static mesh (it was the skinned body in an effect layer) |

Four overlays of the mod's own (overlay.txt rows `wbshiftinto`, `wbshiftundo`, `wbthrash`,
`wbmired`, with HD definitions in `hd\overlays\common\`):

- **Wild Boar**: shifting in bursts earth and flung bristles; shifting back, the boar's spirit leaves
  as green-grey mist (they were the Werebear's morph flash).
- **Tusk Thrash**: two crescent rakes of the tusks in a kick of dust and clods (it showed nothing).
- **Mired** (Mud Wallow): a band of clinging mud with drips on the enemy (it showed nothing).

The boar body itself: its HD definition used the Sand Leaper's variant table, and its Granny files
still carried the template's Maya paths and mesh name. `dev\own_body_files.py` gives it its own
variant table and renames those strings (same length, in place).

What is still stock, and why: the particle scripts (how the particles move), which every effect
here borrows from a stock effect; the eruption crack's animated mask meshes in Root Furrow's heaves
and Stampede's burrow (skinned to the crack's own skeleton and animation, which a static mesh
cannot replace); the effects' utility maps (distortion, alpha remaps, flat normals); and legacy
graphics (sprites).

## Requirements

- D2RMM.
- Diablo II: Resurrected 3.x with D2RLoader. Reign of the Warlock compatible.
- **SkillTab4** D2RLoader plugin **0.5.0** or later (`<game>\mods\SkillTab4`). The page is
  SkillPage 17; SkillTab4 0.4.x draws pages 4-15 only.

## Install

1. D2RMM, Plugins tab: Refresh (SkillTab4 must show 0.5.0) and enable **SkillTab4** and **Asset
   Merge** (it adds the boar to the list of models the game draws).
2. Mods tab: enable **Druid: Wild Boar Form** (its place next to Quill Rat Druid and Druid: Giant
   Raven Form no longer matters). Install with the game closed.
3. New Druid, skill tree: a **Wild Boar** label sits at the right end of the skill point counter's
   line (Quill Rat's label is at its left end; Natural Disasters, Giant Raven and Venom Calling are
   in the row above). Click it to open the page.

## Options

| Option | Default | What it does |
|---|---|---|
| Item skills usable in forms (`itemSkillsInForm`) | on | Other classes' skills from items (throws, Double Throw, Whirlwind, Leap, Leap Attack, Korlic's Leap Attack, Teleport, Charge) can be used shapeshifted; the boar has its own animation for each. Per skill, so the other forms can use them too. |
| Testing: all skills at level 1 (`testMode`) | off | Every skill needs only character level 1 and no prerequisite skills. Turn it off for normal play. |

## Skills

The skills sit in the Shape Shifting skills' cells and take their level and prerequisites, because
the page shows the Shape Shifting tab picture with its arrows. Tree cell is row,column. Tusks down
the left (Wild Boar form only), mud and earth down the right (any form).

| Skill | Cell (slot) | Level, needs | What it does | Synergies |
|---|---|---|---|---|
| Wild Boar | 1,1 (Werewolf) | 1 | Shapeshift into a great wild boar: walk/run speed (up to 40%), life, physical damage reduced (up to 25%), defense. Lasts 80 s + 20 s per Bristleback level. | Old Tusker +5% life per level |
| Bristleback | 1,2 (Lycanthropy) | 1, Wild Boar | Passive: attackers take damage, defense vs. melee, Wild Boar lasts 20 s longer per level. | - |
| Mud Wallow | 2,3 (Werebear) | 6 | A splash of mud at the target throws out eight pools that lie 5 s. Enemies in them are mired: slower to move and to strike, lower defense, and the mud clings for 2 s+ after they leave. No damage. Any form. | - |
| Gore | 3,1 (Feral Rage) | 12, Wild Boar | Form only. A tusk blow; its force tears on through the foe as 3-8 ragged bursts that fling back whatever stands behind. Physical. | Tusk Thrash 10%, Stampede 6% |
| Root Furrow | 3,3 (Maul) | 12, Mud Wallow | A furrow rips along the ground toward the target; the earth heaves up on every tile it crosses, striking and stunning. Physical. Any form. | Mud Wallow 8%, Sinkhole 8%, Earthen Tusks 6% |
| Tusk Thrash | 4,1 (Rabies) | 18, Gore | Form only. Rakes the tusks through every enemy within 3-7 yards: a weapon blow with attack rating on each. Physical. | Gore 8%, Stampede 6% |
| Earthen Tusks | 4,2 (Fire Claws) | 18, Gore + Root Furrow | Form only. Drives the tusks into the ground: rings of stone tusks burst up and spread outward (16 runners, a tusk every 3 frames). Physical. | Root Furrow 10%, Sinkhole 8% |
| Old Tusker | 5,2 (Hunger) | 24, Earthen Tusks | Passive: crushing blow (up to 40%), open wounds (up to 60%), life after each kill, Wild Boar life +5% per level. | - |
| Sinkhole | 5,3 (Shock Wave) | 24, Root Furrow | The ground at the target caves in for 3 s: those in it are struck every half second and stunned between blows (held fast); when it closes, eight stone spurs burst out and knock them back. Physical. Any form. | Root Furrow 10%, Mud Wallow 6% |
| Stampede | 6,1 (Fury) | 30, Tusk Thrash | Form only. The earth splits at the target and phantom boars burst out of it for 3 s, one every 4 frames, charging off toward random points within 10 tiles, passing through and knocking aside all in their way. Physical. 2 s cooldown. | Gore 8%, Tusk Thrash 8%, Sinkhole 6% |

How each skill is built (the engine's pieces, combined in ways no stock skill uses):

- **Mud Wallow**: a splash put down at the target (skill function 28) that throws out eight sliding
  pools (missile hit 2, the gas potions' clouds); each pool lays the skill's target state on what
  stands in it, again every 10 frames, through missile hit 21 (Battle Cry's state-on-hit). The
  state (`wbmired`) is Decrepify's made a plain debuff: not a curse, so it does not replace one.
- **Gore**: Charged Strike's skill function 11 (a melee blow that releases missiles from the struck
  foe onward, each on a ragged random path) with short physical bursts that knock back.
- **Root Furrow**: a ground runner that leaves a missile on every tile it crosses (the fire wall
  maker's function 6); each heave strikes once with the stunning damage function 7 (Shock Wave's),
  the stun length from the skill.
- **Tusk Thrash**: skill function 142, the engine's area melee (to-hit and weapon damage on every
  enemy in a radius), which no stock skill uses as an active skill (Blade Shield calls it on a timer).
- **Earthen Tusks**: a missile that bursts where it is cast into a ring of runners (missile hit 5),
  each leaving a stone tusk every 3 frames (missile function 26).
- **Sinkhole**: a pit put down at the target (28) that strikes every 12 frames with the stunning
  damage function (stun 14 frames, so the stunned stay held) and bursts into a ring of spurs that
  knock back when it closes (missile hit 29, only at expiry).
- **Stampede**: a burrow put down at the target (28) running Volcano's missile function 28 (spawns at
  random points around it), here sending ground runners instead of lobbed rocks; server and client
  share the parameters, so both draw the same boars.

## The form

- Wild Boar is a copy of the werebear state that turns you into the monster `wbwildboar`.
- Since 0.3.0 the boar in HD is a body of its own, with no stock creature in it (up to 0.2.0 it was
  the town pig reshaped, which read as a farm pig). Mesh, skeleton (34 joints), skin and the base
  clips come from the toolkit's local AI chain (an SD 3.5 picture of a wild boar, TRELLIS.2 mesh,
  UniRig skeleton, clips fitted to Wan2.2 videos of it; the 1024 TRELLIS mesh, `boar3`); `dev\boar_body.py` then gives it two long
  curved ivory tusks of its own rising from the mouth corners, a higher shoulder hump and spine
  crest, and repaints the hide: dark brown-black bristles with grizzled tips, a near-black dorsal
  crest, a dark leathery snout, glowing green eyes, deep green moss on the back, and faint glowing
  green druid spirals on both flanks and a small rune on the brow. About 9 units nose to tail and
  5.7 high (the Werebear's body is about 11 by 6.4). The stock Sand Leaper only lends the file
  format (the Granny container layout, the material slot, the LOD count and the model index record
  AssetMerge copies); since 0.4.0 its variant table and exporter names are gone too
  (`dev\own_body_files.py`). Stills: `dev\body_stills\` (body and head,
  before and after) and `dev\anim_stills\` (every clip).
- Its game timing is the Werebear's; since 0.5.0 its legacy look is its own (token WU).
- Clips (`hd\character\enemy\wb_wild_boar`): from the AI chain, neutral (its idle), fidget_01
  (looking around), walk (its trot), gethit and attack_left (a side-to-side gore); authored on its
  own rig (`dev\boar_clips.py`): run (a gallop), start_run / stop_run, fidget_02 (rooting and a
  head shake), death (rolls onto its side), dead, block, attack (a hooking tusk blow), cast (head
  up, a forehoof stamps), gore, thrash, root, wallow, groundgore, stomp (rears and slams),
  stampede (rears and gives the war-bark), and for item skills: **charge** (a head-down gallop),
  **leap_windup / leap_air / leap_land / leap_strike** (Leap and Leap Attack), spin (Whirlwind) and
  throw.
- The strikes land on the game's hit frame: the form runs on the Werebear's timing, where a plain
  attack hits on frame 7 of 12 and a cast launches on frame 5 of 10, and the authored clips key
  their blow to that moment (attack_left is the AI's own gore, only timed to the attack's length).
- No clip pushes the hooves into the floor: `dev\boar_clips.py --ground` measures the lowest hoof
  on every key of the built body and lifts the hips by the sinking (the AI clips dipped by up to
  0.28 units, the lunges and landings by up to 0.67); `dev\render_stills.py --floor` finds none
  below the floor now.
- The HD state machine is written at install (it needs the skills' row numbers): the boar's own
  skills play their clip in cast or attack mode, Attack2 plays the second gore so plain blows
  alternate, throws play `throw` in Attack1, and Charge, Leap, Leap Attack, Korlic's Leap Attack,
  Whirlwind and Double Throw get a state per sequence step. Like the Werebear's own body it also
  has the mode-100 states `Run_start`, `Run_stop`, `Fidget01` and `Fidget02`.
- The boar's voice (attack grunts, a harsh bark when hit, idle snuffling and champing) comes from
  its own monsounds row.
## Sounds

Twelve sounds of its own: the boar's attack, hit and idle sounds, its shapeshift challenge growl,
and one per skill (mud splash, gore impact, earth tearing, tusk swipes, stone tusks bursting, the
ground caving in, the war-bark that calls the sounder, the stampede). Each is a `sounds.txt` pair as
in the stock game: a legacy row (mono FLAC, `global\sfx\wb\`) redirecting to an HD row (stereo
FLAC, `hd\global\sfx\wb\`).

Since 0.3.0 every sound with the boar's voice in it was remade as a wild boar, not a farm pig: deep
guttural grunts, huffs blown through the snout, champing jaws and clacking tusks, a harsh bark when
hit; the rallying squeal is now a war-bark (`wb_warbark`). They were generated with Stable Audio 3
through the AAMT toolkit's audio stage (`dev\build_audio.py`), conditioned on the toolkit's sound
library in unique mode: library clips were only references, mixed and mutated before generation,
and every shipped file passed the toolkit's copy check.

They ship sealed: `d2rloader\SealedAudio\druidwildboar.mtsa`, served by the SealedAudio D2RLoader
plugin; import `d2rloader\sealedaudio-druidwildboar.zip` in D2RMM's D2RLoader plugin manager.

Sound effects created with NOISE ALCHEMY – NOISEALCHEMY.COM
## Compatibility

- SkillTab4 page 17 (widget `Tab17`), parent tab Shape Shifting (ListRow 2): "+X to Shape Shifting
  Skills" also raises these skills.
- Adds rows to skills, skill descriptions, missiles (both rule sets; the classic table is padded
  to the main table's length first), monsters, monster sounds, sounds and states; adds HD missile
  and monster entries, the layout widgets and strings. Replaces no whole file: the
  boar's model goes into the game's model index through the **AssetMerge** D2RLoader plugin (`<game>\mods\AssetMerge`) (rows in
  `global\excel\d2rloader\assetmerge\models.txt`).
- Cells come from `placeOnTree` (toolkit `TreePlacement.py`): when a total conversion moved the
  Shape Shifting skills, each skill takes the nearest fit and the D2RMM log says so.
- Since 0.1.1 the skill, description, state, monster, sound and monster-sound rows the new ones are
  copied from are the plain game's (`STOCK_ROWS` in `mod.js`, written by the toolkit's
  `StockRows.py`), so a total conversion's edits to those stock rows no longer leak in. With
  Frankenstein, Root Furrow and Earthen Tusks used to get its Bone Spear client volley (`cltdofunc`
  17 and the spear count in `calc1`), Sinkhole and Stampede its 30-frame cooldown, five skills lost
  `KeepCursorStateOnKill`, and the form's body got a larger group and more damage. The cells still
  follow the conversion. Checked offline: on the plain game the output is byte for byte 0.1.0's
  with every option value; with Frankenstein above it the new rows equal the plain game's apart from
  tree placement, max level, InTown and the form state's `gfxclass` (the body's row number).
- With all the skill-page mods (Quill Rat, Venom Calling / Natural Disasters, Giant Raven 0.2.0) the
  Druid has 92 class skills (offline check, 2026-11-14).
- Keyboard and mouse skill tree only: the controller layout has no extra page.
- Effects are HD only; in legacy graphics the missiles draw with stock sprites (the form's body has its own sprites since 0.5.0).

## Saves and removal

A save holds as many class skills as the tables define. A Druid saved with this mod loaded without
it (or the other way round) loses the points of the skills past the cut. Use a new Druid.

## Not yet seen in game (what to look at first)

- Whether page 17 shows (`d2rloader\logs\skilltab4.log`: "SkillPage 4-23").
- The form (0.3.0's new body): whether the game draws a body with its own 34-joint skeleton made
  outside the game (the donor-free import is offline-tested only), the AI and authored clips, its
  size next to the Werebear, Charge and Leap in form, the remade sounds.
- Mud Wallow: whether missile hit 21 lays the state from a lingering pool (it does from Battle
  Cry's moving missile), and whether the pools slide out as the gas clouds do.
- Gore: Charged Strike's bursts follow its zig-zag path; whether the blow itself still deals weapon
  damage with the spear requirement removed.
- Tusk Thrash: skill function 142 as an active skill (no stock skill does this).
- Sinkhole: Size 3 is the largest footprint (Size 4 crashes the game), so the pit holds what stands
  near its middle; how wide that is in play is unknown.
- Stampede: Volcano's spawn function with ground runners, and the phantom boar look.
- Effects (from `dev\build_effects.py` and `dev\build_meshes.py`, not seen in game): the phantom
  boar is a static copy of the form's own body (since 0.4.0; the skinned body up to 0.3.0, the
  stock pig up to 0.2.0) in the magic arrow's mesh layer (`safe_arrow`), wearing a ghost-green copy
  of the body's own albedo at 55% alpha, scaled 0.64 / -0.64 (about 5.8 units long; the negative Z,
  kept from the stock arrow so it flies head first, mirrors it, which a nearly symmetric boar
  hides). It runs at the arrow's flight height, so it may float a little. All other meshes are the
  mod's own (see 0.4.0 above, `hd\vfx\meshes\wb\`, registered through AssetMerge). Their sizes
  match the stock meshes they replace. Not seen: whether the lit ones (tusks, clod, spires, spur,
  pebble) read their own maps, how the dust and mist shells take the layers' fades (their vertex
  colours follow the stock shells'), and the overlays (shift, thrash, mired). The sinkhole is built
  on the Reign of the Warlock abyss hole effect; its border and hole read 4 to 36 times the stock's
  light in the offline audit (stock is nearly black there), so they may look heavy in game.
- Effects audit (another session's renderer, 2026-11-16): the 0.1.x effects had 21 faint layers
  (light below 0.3 of stock) and 5 that changed nothing; 0.2.0 has 1 (the sinkhole's hidden chaos
  streak, on purpose).

## For developers

- The `<stock-rows-code>` and `<stock-rows>` blocks of `mod.js` are written by the toolkit's
  `StockRows.py` (`python "D:\games\Ai assisted toolkit\Tools\DiabloII\StockRows.py" --game <game>
  <this folder>`). It runs the mod on the plain game with every option value to find the rows it
  copies; rerun it after a game patch or when a skill gets another `base` or state `template`
  (`--check` only reports).
- `dev\build_effects.py` (on the toolkit's `EffectLooks.Builder` since 0.2.0): draws the textures
  (`effect_art\`; 2x2 atlas sheets for atlas layers, which the builder checks), writes one recipe per
  effect (`effect_recipes\`) and applies them, giving `hd\vfx\particles\wb\*.particles`,
  `hd\vfx\textures\wb\*.texture` and the ghost copy of the body's albedo in `hd\vfx\textures\wbr\`.
  Its looks draw the meshes of `dev\build_meshes.py` and include the overlays ('@common/<overlay>'
  definitions); `--write-modjs` puts the manifest into the AUTHORED block of
  `mod.js` (also saved as `dev\authored_manifest.json`). Before/after sheets in `dev\effect_sheets\`.
- Meshes: `python dev\build_meshes.py` writes `hd\vfx\meshes\wb\*` (stills in `dev\meshes\preview\`)
  and the rows of `model_index.json`; then `python AssetMerge.py models --mod <this folder>` and
  `python dev\build_effects.py --write-modjs`.
- The body: `dev\boar_body.py` turns the toolkit's AI boar (`Tools\Output\D2RBoar\boar2_anim.glb`)
  into `Tools\Output\D2RBoar\wb_wild_boar_body.glb` (tusks, hump, hide; stills in
  `dev\body_stills\`, renderer `dev\boar_render.py`, no GPU). `dev\boar_clips.py` writes the whole
  toolkit preset `Presets\wild_boar.json` (variant `wb_wild_boar`, no donor, `"template":
  "hydra1"` as file format only, `"import"` = that .glb, and every clip); build with
  `New-ScaledMonster.ps1 -Preset <that> -OutDir <this folder>` (or `ScaledMonster.py` from the Bash
  tool), then `python boar_clips.py --ground` and build again, then `python dev\own_body_files.py`. `dev\render_stills.py` draws the
  clips (`--floor` reports how low each clip takes hooves, head and body).
- `model_index.json` lists the boar's model; its AssetMerge rows (mod.js block
  `<assetmerge:models>`) are rewritten by the preset, `ModelLodDesc.py update --game <game> --mod
  <this folder>` or `AssetMerge.py models --mod <this folder>` when the model changes.
- `dev\build_audio.py`: the sounds (prompts, archetypes and lengths in the file); keeps a take only if
  the toolkit marks it shippable and both game files pass the copy check, else tries the next seed.
  Credits owed are written to `dev\audio\credits.json`. Do not run it while D2R is running (GPU).
- Offline check: `D:\games\Ai assisted toolkit\Tools\DiabloII\Test-D2RMod.ps1 -GamePath
  'D:\games\Steam\steamapps\common\Diablo II Resurrected' -Mod <this folder> -MaxPage 23`. Clean on 2026-11-29 (0.4.0).
