# Darkness Magic Necromancer

Gives the Necromancer ten extra skills, **Darkness Magic**, on a second page of the Poison and Bone tab.
Poison and Bone itself is untouched; the Necromancer then has 40 class skills. Version 3.3.0.

Every skill is its own idea, not a copy of a player or monster skill. Each is put together from the
engine's generic pieces (how a missile moves, what happens when it hits or expires, what it leaves
behind) in a combination no stock skill uses, and each has an HD effect of its own, drawn for it with the
toolkit's effect editor. Shadow and bone (magic damage) run down the middle of the page, poison down the
left, the dark arts and the dead on the right.

Version 3 replaces all ten skills of version 2 (which were monster spells with new numbers and recoloured
effects). A Necromancer made with version 2 should be remade.

## Requirements

- D2RMM with D2RLoader plugin support (written for the D2RMM Custom 2.0.2 install).
- Diablo II: Resurrected 3.x. Reign of the Warlock compatible (mod.json); both the Reign of the Warlock
  tables (`global\excel`) and the classic-rules tables (`global\excel\base`) are patched.
- D2RLoader plugin **SkillTab4 0.3.0 or later** (mod.json and mod.js). 0.3.0 draws pages 4-9, which
  covers this mod's page 8; 0.4.0 (pages 4-15) is the current build and is needed when page 10-15 mods
  are installed too. The SkillTab4 README notes that on the Steam copy of the game, builds that insisted
  on build name 95032 refused to load, and that since 0.4.1 the build name is only logged. Docs:
  `D:\games\Steam\steamapps\common\Diablo II Resurrected\mods\SkillTab4\README.md`.
  Without the plugin the skills exist but nothing shows them.
- D2RLoader plugin **AssetMerge** (since 3.3.0): the skills' own 3D models reach the game's model index
  through it (`global\excel\d2rloader\assetmerge\models.txt`). Without it the effects show no model
  where one should be.

## Install

1. Put the `DarknessMagicNecro` folder in D2RMM's `mods` folder and enable **Darkness Magic Necromancer**.
2. In D2RMM: Plugins > Refresh, enable **SkillTab4** and **AssetMerge**.
3. For the skills' own sounds: import the package `dev\sealed\sealedaudio-darknessmagic.zip` in D2RMM's D2RLoader plugin
   manager (a copy sits in D2RMM's `d2rloader` folder) and enable **SealedAudio**, or turn the Own sounds
   option off.
4. Install mods with the game closed, then launch.
5. Check `d2rloader\logs\skilltab4.log`: it must say the skill tree was patched.
6. Use a new Necromancer (see "Saves and removal").

Load order: install after any mod that replaces `skills.txt`, `skilldesc.txt`, `missiles.txt`,
`states.txt` or `skillstreepanelhd.json` whole; this mod appends rows to whatever tables it finds.
Running it twice is harmless (it skips tables that already have its skills).

## Options

| Option | Default | What it does |
|---|---|---|
| Own sounds (`ownSounds`) | on | The skills use their own sounds, which ship sealed (see Sounds); the package must be imported or they are silent. Off: the stock sounds. |
| Testing: all skills at level 1 (`testMode`) | off | Every skill of this tree needs only character level 1 and no prerequisite skills, so the whole tree can be tried on a new character. Turn it off for normal play. |

## Skills

### Darkness Magic (page 8, behind Poison and Bone)

Each skill sits in the cell of a stock Poison and Bone skill and takes its level requirement and
prerequisites (mapped to the new skills), because the page shows that tab's picture. Numbers are at skill
level 1; 25 frames = 1 second.

| Skill | Tree cell | Req. level | Needs | What it does | Synergies |
|---|---|---|---|---|---|
| Gloom Mote | Teeth | 1 | - | A slow mote of darkness drifts about 3 s toward the cursor, through enemies (walls stop it). Every 12 frames it strikes everything within 3 yards of it. Magic 3-5 a strike. | Gravecleft 8%, Eclipse 8% |
| Dark Pact | Bone Armor | 1 | - | Self buff for 90 s + 15 s/level: you lose 2 + 1/level life a second (it stops at 1 life), mana regeneration +40 + 10/level %, magic and poison skill damage +8 + 3/level % (max 60). | - |
| Black Bile | Poison Dagger | 6 | - | A glob of bile that bursts on its first enemy or where its flight ends; eight pools slide outward from the burst for 2 s, poisoning what they wash over (3 s poison). | Spreading Stain 10%, Rot Tide 10% |
| Gravecleft | Corpse Explosion | 6 | Gloom Mote | A crack runs along the ground toward the cursor and leaves a bone claw on every tile it crosses; each claw stays 1 s and strikes what stands on it twice. Longer with level. Magic 6-9. | Gloom Mote 10%, Eclipse 8% |
| Withering Dark | Bone Wall | 12 | Dark Pact | Curse, 12 s + 2 s/level, radius 4 + 1/level: magic and poison resistance -15 - 2/level % (max 45), and the cursed rot, losing 6 + 4/level life a second. | - |
| Spreading Stain | Poison Explosion | 18 | Black Bile, Gravecleft | A stain at the target for 3 s that sheds a creeping pool every 3 frames, turning as it goes, so 25 pools crawl out in a spiral (4 s poison). | Black Bile 10%, Rot Tide 8% |
| Eclipse | Bone Spear | 18 | Gravecleft | A black sun forms at the target; after 1.2 s it collapses into 16 bone shards flying outward through everything. Magic 16-24. | Gloom Mote 8%, Gravecleft 8% |
| Restless Dead | Bone Prison | 24 | Eclipse, Withering Dark | Eight shades burst from you and drift outward for 2 s through your enemies; every enemy a shade strikes gives you the damage back as life. Magic 10-14. | Gloom Mote 6%, Charnel Bloom 6% |
| Rot Tide | Poison Nova | 30 | Spreading Stain | Sixteen waves of rot roll out from you; each leaves a festering patch every 6 frames that stays 3 s and poisons what stands in it once a second (4 s poison). | Black Bile 8%, Spreading Stain 8% |
| Charnel Bloom | Bone Spirit | 30 | Eclipse | Uses a corpse: it bursts into eight spinning bone blades that fly out through everything, each dropping a bone spike every 7 frames; a spike stays 4 s and impales the first enemy that steps on it. Magic 26-36. | Gravecleft 6%, Eclipse 6%, Restless Dead 6% |

There are no passive skills on this page. "+X to Poison and Bone Skills" items also raise the Darkness
Magic skills.

### How each skill is built

The engine pieces each one uses, named after the stock skill that also uses them (only the piece is
shared, never the whole skill):

- **Gloom Mote**: a plain thrown missile with missile function 27 (the tornado's area pulse: Param1 =
  frames between strikes, Param2 = radius) and the skill's area filter.
- **Dark Pact**: a self buff (skill function 18) whose stats are negative life regeneration (`hpregen`),
  mana regeneration and the magic and poison mastery stats.
- **Black Bile**: a colliding bolt with hit function 2 (the plague javelin's pools thrown around the
  burst); the pools slide at their own Param1 speed.
- **Gravecleft**: missile function 6 (the fire wall's maker: a sub-missile on every tile crossed); the
  claws have `Collision`, so a missile that does not move still strikes what is in it.
- **Withering Dark**: a curse (skill function 30) with resistance and negative `hpregen` stats. A monster
  at full life only starts rotting once something hurts it (the engine stops its regeneration event at
  full life).
- **Spreading Stain**: missile function 15 (the frozen orb's turning sub-missiles) on a missile that does
  not move, put down at the target (skill function 28).
- **Eclipse**: put down at the target; hit function 29 (the frozen orb's end burst, 64/4 = 16 shards) runs
  when its 30 frames run out.
- **Restless Dead** and **Rot Tide**: a missile that expires at once at your feet and bursts with hit
  function 29 (8 shades / 16 waves; a nova would make 64). The shades have hit function 31 (life returned
  to the caster); the waves have missile function 26 (a sub-missile every Param1 frames).
- **Charnel Bloom**: skill function 63 (the poison explosion's ring of eight missiles out of a corpse); the
  blades have missile function 26 for the spikes, which reads the same Param1 as their speed.

### Effects

Eighteen looks in `hd\vfx\particles\dmv\` and twenty-two drawn textures in `hd\vfx\textures\dmv\`, made by
`dev\build_effects.py` with the toolkit's `EffectLooks` builder (see "For developers"). The particle files
are the game's own, with their pictures replaced by drawn art, their colours changed (the colour
constants, and since 3.1.0 also the colours a script builds from three numbers) and, since 3.3.0, every
mesh they draw swapped for one of the mod's own models (see Meshes); how their particles move is the
source effect's.

| Look | Shows | Motion taken from |
|---|---|---|
| mote | a torn void shell and a twisting void tail, bone motes, violet rim | the overseers' vortex |
| claw, crack | hooked bone talons bursting from a violet crack | fire spikes on the ground, web decal |
| eclipse, umbra | a thorn-crowned black sun in a violet corona, a rune ring under it | frozen orb, web decal |
| shard | an ivory bone chip with a dark trail | teeth |
| shade | crimson wraiths around wailing skulls | Mephisto's orb |
| blade, spike | three serrated rib blades spinning; barbed bone spikes in the ground | throwing star, fire spikes on the ground |
| bile, bilepool | a black glob with a ropy tail; a bile splash | the frog demons' spit, web decal |
| stain, stainpool | a black stain with tendrils; creeping bile smoke | web decal, poison smoke puff |
| rotwave, rotpatch | a wave of rot; festering ground | poison nova, web decal |
| wither | the withering sigil (the curse's cast mark) | curse cast mark |
| pact | bleeding crimson-violet trails around you while Dark Pact holds | the Blood Mana curse's trails |
| withering | the withering sigil over a cursed enemy, sickly green, violet light | Decrepify's mark |

The last two are state overlays (3.1.0): two new rows in `overlay.txt` (`dmdarkpact`, `dmwithering`,
copies of `blood_mana` and `cursedecrepify`) with HD definitions `hd\overlays\common\dm*.json`, shown by the
`darkpact` and `witheringdark` states. Before 3.1.0 Dark Pact showed nothing and the curse showed the
Finger Mage's mark.

What 3.1.0 changed in the existing looks:

- Colours a script builds from three numbers are recoloured too: the mote's particles (were green), the
  shade's head (pale blue, now magenta-crimson), the eclipse's glow and flash (were ice blue, now
  violet), the shard's trail (pale blue, now bone-white) and the creeping smoke's glow (were bright green).
  Where the script uses one of the numbers for something else too, that number is left alone (the
  toolkit reports it), so a few of these colours only half change.
- Layers that read their texture through a 2x2 atlas grid no longer get drawn art in those slots (the
  shade's head smoke, the eclipse's dust): 3.0 put single pictures there, which the atlas cut into
  quarters.
- The shard's camera-facing card shows a round bone chip instead of a long splinter (a card that always
  faces the camera cannot point along the flight), and its blends are soft so the art does not vanish.
- After an effect audit by another session (2026-11-16, the editor's stills; "light" = the stills'
  brightness against the stock effect's): the bone tusks' glow layer (claw 0.15 -> 0.46, spike 0.32 ->
  0.77) and the pact's trail (0.05 -> 0.52) were too faint, the curse's cast mark lost the thin sigil in
  its fade (now a soft violet-green body, 0.15 -> 0.51), the rot and bile smoke ramps were too dark in
  their lower half (rot wave 0.24 -> 0.61), and the bile's goo chunks changed nothing the stills show
  (they now take a drawn bile droplet shape and bile speckles; a liquid's colour is its tint constants,
  which the stills do not show). Dark on purpose: the eclipse's black sphere and the mote's void wisps.

### Meshes

Since 3.3.0 every model the skills show is the mod's own: fifteen models in `hd\vfx\meshes\dmv\`, each
built from numbers and painted by `dev\build_meshes.py` (albedo, normal and ORM maps beside each model).
No stock or generated geometry is kept; a stock one-mesh model is only the file-format template. They
reach the game through the AssetMerge plugin (the `<assetmerge:models>` block in `mod.js`).

Shown straight from the missile definition, as the stock javelin shows its javelin (lit, the model's
own maps, no particle file; they move and turn with the missile):

| Model | Skill | Shows |
|---|---|---|
| dm_mote | Gloom Mote | a lumpy knot of void with six bone splinters circling it in a tilted ring |
| dm_shard | Eclipse (shards) | a curved bone splinter with a smaller one fused along it |
| dm_stainblot | Spreading Stain (seed) | a low black blot with nine root tendrils creeping out, forking |
| dm_bilepuddle | Black Bile (pools) | a lumpy slick of bile with three bubbles |
| dm_rotcrest | Rot Tide (waves) | a curling crest of rot sludge carrying bone splinters |
| dm_pustules | Rot Tide (patches) | rotten crust plates and pustules, one burst open |

In the mesh layers of the authored effects, sized like the stock mesh each replaces (they keep that
layer's motion: the throwing star's spin, the orb's turn, the spikes' rise):

| Model | Look | Replaces | Shows |
|---|---|---|---|
| dm_voidshell | mote #2 | the healing missile's shell | a torn shell of three spiral blades |
| dm_voidtail | mote #8 | the goo ball | a void head with three strands twisting out of it |
| dm_bileglob | bile #4 | the goo ball | a heavy black glob drawn into a ropy tail, two drips |
| dm_claw | claw #1 | the caltrop (3.0-3.2: the bone wall's tusk) | a bone knuckle with four talons hooking inward |
| dm_spike | spike #1 | the caltrop (3.0-3.2: the tusk) | a barbed bone spike with splinters round its foot |
| dm_eclipsesun | eclipse #4 | the frozen orb (3.0-3.2: the goo ball) | a black sun with a crown of fourteen bone thorns |
| dm_shadeskull | shade #5 | Mephisto's ram skull (3.0-3.2: the bone wall's skull) | a long human skull wailing, jaw dropped, spirit strands streaming back |
| dm_blade | blade #1 | the bladefury star (3.0-3.2: the tusk) | three serrated rib blades round a vertebra hub |
| dm_grounddish | the five ground decals #1 | the web decal's dish | the low dish the decal art lies on, mapped straight down as the stock one |

Left stock: the frozen orb's two flat polar disks (layers #2 and #16 of the eclipse), whose rim fade is
vertex alpha that the toolkit's model writer does not write. Previews: `dev\meshes\preview\*.png`.

## Sounds

Eleven sounds of its own (3.2.0): the mote's hum, the pact, the bile's spit and splash, the crack, the
curse, the stain's seep, the eclipse, the shades, the rot tide and the corpse bursting. Each is a
`sounds.txt` pair as in the stock game: a legacy row (mono FLAC, `global\sfx\dm\`) redirecting to an HD row
(stereo FLAC, `hd\global\sfx\dm\`), copied from the stock bone cast or corpse explosion rows.

They were made with Stable Audio 3 through the AAMT toolkit's audio stage (`dev\build_audio.py`),
conditioned on the toolkit's indexed sound library in unique mode. Every reference used was of the
library's `reference` tier (allowed as generation input only, never shipped), and every shipped clip
passed the toolkit's copy check (similarity to every library clip at most 0.20 for the legacy files and
0.14 for the HD ones; the bar is 0.22).

**The sounds ship sealed**, never as loose files: `dev\sealed\darknessmagic.mtsa` (MTSA2, signed with the
toolkit's shared `aamt` key), packed with the SealedAudio D2RLoader plugin as
`dev\sealed\sealedaudio-darknessmagic.zip`. Import that zip in D2RMM's D2RLoader plugin manager (a copy was
put in D2RMM's `d2rloader` folder on 2026-11-19); the plugin serves the sounds to the game from the archive.
Without the package they are silent: turn the **Own sounds** option off to use the stock sounds instead.
The package carries the same `sealedaudio.dll` as the other sealed mods' packages (1.4.1), as D2RMM requires.

Sound effects created with NOISE ALCHEMY – NOISEALCHEMY.COM

## Compatibility

- Uses SkillTab4 page **8** (widget `Tab8`). Page numbers are shared by all mods; see the table in the
  SkillTab4 README.
- No game file is replaced whole. Tables, `hd\missiles\missiles.json`, `local\lng\strings\skills.json` and
  `global\ui\layouts\skillstreepanelhd.json` are read and extended. The files in this folder's `hd\` have
  new names under `dmv` folders; each new missile gets its own `hd\missiles\dm_*.json`.
- Adds 15 models (rows in AssetMerge's `models.txt`, after other mods' rows), 10 skills, 17 missiles, two states (`darkpact`, `witheringdark`), two overlays (`dmdarkpact`,
  `dmwithering`) and eleven sounds (`dm_*` and `dm_*_hd` in `sounds.txt`, option Own sounds).
- Stops with an error if a skill or missile with one of its names already exists.
- Total conversions (such as Frankenstein, converted with the toolkit's `Convert-D2RDataMod.ps1`; install
  it above this mod): since 3.0.1 the skill, description and state rows the new ones are copied from
  are the plain game's (`STOCK_ROWS` in `mod.js`, written by the toolkit's `StockRows.py`), so the
  conversion's edits to those stock rows no longer leak in. With Frankenstein, Gloom Mote, Black Bile,
  Gravecleft, Restless Dead and Rot Tide used to get its Bone Spear volley (`srvdofunc` 8, `cltdofunc`
  17, a second client missile, the spear count in `calc1`), Spreading Stain and Eclipse its 30-frame
  cooldown, and every skill lost `KeepCursorStateOnKill`. The cells stay where `mod.js` puts them.
- Graphics: the drawn looks are HD only. With classic graphics the missiles show the classic sprites named
  in their rows. Only the HD skill tree layout (`skillstreepanelhd.json`) gets the new tab.
- Keyboard and mouse layout only: the controller layout does not get the tab.

## Saves and removal

A save is written with as many class skills as the tables define. Use a new Necromancer: do not load an
older Necromancer with this mod on, or a Darkness Magic one with it off (mod.json). A Necromancer saved
with the mod and loaded without it loses its points in the new skills.

## Status

3.3.0 (2026-11-29): own meshes (see Meshes) and six missiles that show a model straight from their
definition; skills and numbers unchanged. Harness clean alone. Not seen in the game. Things to look at:
the models' size and height in flight (the mote and the shards fly at the javelin's height), whether the
skull, claw, spike and blade sit the right way up in their layers (built to the stock meshes' frames),
and whether the ground decals still show their art on the new dish. If a model is missing, check that the
AssetMerge plugin is enabled.

Version 3.0.0 (2026-11-14) has not been seen in the game. The offline harness passes with this mod alone
and with all eight skill-page mods together. 3.0.1 (same day) only changes where the template rows come
from (see Compatibility): on the plain game its output is byte for byte 3.0.0's (test mode on and off),
and with Frankenstein above it the new rows equal the plain game's apart from max level and InTown.
3.2.0 (2026-11-19): the eleven sounds, sealed (see Sounds), and the Own sounds option; offline harness passes
with the option on and off. Not heard in the game yet. If they are silent, check that the package was
imported and read `d2rloader\logs\SealedAudio.log`.

3.1.0 (2026-11-16) is an asset update only: the same skills and numbers, effects rebuilt with the
toolkit's newer effect builder, two state overlays and the sound wiring (see Effects and Sounds). The
harness passes with this mod alone and with Quill Rat Druid, the Sorceress pages, Priest of Rathma, Skill
Page Icons and Skill Tab Layout. Not seen in the game. Things to look at first:

- The two overlays: Dark Pact should trail crimson-violet around you for as long as it holds, and a cursed
  enemy should carry the green sigil. New overlay rows have worked before in the user's mods (The Abyss).
- Restless Dead and Rot Tide: if nothing comes out, the burst of a missile that expires at once did not run.
- Dark Pact: the life drain is a negative regeneration stat; check that the drain happens and how the
  character screen shows it.
- Withering Dark: the rot needs the monster to be hurt first (see above).
- Charnel Bloom: whether the client draws the eight blades (the corpse ring's client function).
- Every look: the effect stills in `dev\effect_sheets` are the editor's rough picture, not the game's.

## For developers

- `dev\build_effects.py` (run from the mod folder, needs numpy, Pillow and the game) draws the textures
  into `effect_art\`, turns each look (a list of rules on a game effect: swap a texture, swap a mesh,
  change a colour constant or a colour a script builds) into a recipe in `effect_recipes\` through the
  toolkit's `EffectLooks.Builder`, builds the particle files and textures into `hd\`, removes ones no look
  uses, writes before/after stills into `dev\effect_sheets\` and a texture sheet into
  `dev\preview_textures.png`, and rewrites the `AUTHORED` block in `mod.js`. A look's definition written
  `@<folder>/<name>` is a game overlay (`hd\overlays\<folder>\<name>.json`) instead of a missile.
- `dev\build_meshes.py [name ...]` builds the fifteen models (shapes and paint in the file; helpers from
  NecromancerAcidMagic's), checks each with both Granny readers, writes previews into
  `dev\meshes\preview\` and `model_index.json`; then rebuild the mod.js block with the toolkit's
  `python AssetMerge.py models --mod <this folder>` and run `dev\build_effects.py` (the looks name the
  models).
- `dev\build_audio.py` makes the sounds with Stable Audio 3 through the toolkit's audio stage (prompts,
  archetypes and lengths in the file), keeps a take only when the toolkit marks it shippable and both game
  files pass its copy check, and leaves a sound that gets no usable take on its stock sound. No audio
  file goes into this folder: takes and game files are staged in
  `%LOCALAPPDATA%\D2RModAssets\audio_stage\DarknessMagicNecro`, the take records in `dev\audio\*.meta.json`,
  the credits in `dev\audio\credits.json`. It then seals the staged files with the toolkit's
  `Seal-LocalAudio.ps1 -KeyName aamt -Map ... -Package ... -Dll <toolkit sealedaudio.dll>` into
  `dev\sealed\` and rewrites the `OWN_SOUNDS` block. `--seal-only` seals and packs again (after a SealedAudio
  rebuild, so every mod's package carries the new DLL); `--manifest-only` rewrites `OWN_SOUNDS`. Do not
  run it while D2R or an image batch holds the GPU. Rerun `StockRows.py` after the sound list changes.
- The `<stock-rows-code>` and `<stock-rows>` blocks of `mod.js` are written by the toolkit's
  `StockRows.py` (`python "D:\games\Ai assisted toolkit\Tools\DiabloII\StockRows.py" --game <game>
  <this folder>`). It runs the mod on the plain game to find the rows it copies; rerun it after a game
  patch or when a skill gets another `base`, a state or overlay `template`, or sounds (`--check` only
  reports).
- The missile rows are written out in full in `mod.js` (`MISSILES`); their HD definitions are built at
  install time from the vanilla effects listed in each row's `hd`, with the particle files swapped for the
  authored ones. The overlays' HD definitions are built the same way from the template overlay's.
- Offline check with the toolkit harness:

  ```powershell
  & 'D:\games\Ai assisted toolkit\Tools\DiabloII\Test-D2RMod.ps1' -GamePath 'D:\games\Steam\steamapps\common\Diablo II Resurrected' -Mod '<D2RMM>\mods\DarknessMagicNecro'
  ```
