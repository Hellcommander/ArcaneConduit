# Druid: Venom Calling and Natural Disasters

Gives two Druid tabs a second page of 10 new skills each. **Venom Calling**, behind Summoning, is
summoning magic: five creatures as pets, three rooted plants and two passives. **Natural
Disasters**, behind Elemental, is elemental magic: nine spells and a passive. The stock 30 Druid
skills are untouched. No skill is a copy of a player skill: each starts from something a monster
does and changes how it is delivered and its values. Version 1.3.0.

## Requirements

- D2RMM.
- Diablo II: Resurrected 3.x with D2RLoader. Reign of the Warlock compatible; the expansion does
  not have to be owned.
- **SkillTab4** D2RLoader plugin 0.4.0 or later (`<game>\mods\SkillTab4`). 0.3.0 only draws pages
  up to 9, so Natural Disasters (page 10) would not show. On the Steam copy, where the loader
  reports no build name, use 0.4.1 or later; older builds refuse to load there.
- **PetAI** D2RLoader plugin (`<game>\mods\PetAI`), 0.2.1 or later on the Steam copy. Only the
  Venom Hulk's gas cloud needs it; without it the Hulk fights hand to hand only.
- **AssetMerge** D2RLoader plugin (`<game>\mods\AssetMerge`) for the skills' own meshes (1.2.0):
  it adds them to the game's model index. Without it the meshes are not drawn (the game draws
  nothing for a model missing from the index) and only the particle effects show.
- Works alongside Quill Rat Druid (page 4); no load order between the two is needed.

## Install

1. D2RMM, Plugins tab: Refresh, enable **SkillTab4** and **PetAI**.
2. Mods tab: enable **Druid: Venom Calling and Natural Disasters**. For a first look, turn on
   **Testing: all skills at level 1**.
3. Install mods with the game closed, then start the game through D2RLoader.
4. Check `d2rloader\logs`: SkillTab4 should report that SkillPage 4-15 skills show in the layout
   widgets Tab4-Tab15, and PetAI that its rules were loaded.

In the skill tree, **Natural Disasters** is a label under the left (Elemental) tab and **Venom
Calling** a label under the right (Summoning) tab, just above the skill point counter. Each opens
ten skills drawn over the parent tab's picture.

## Options

| Option | Default | What it does |
|---|---|---|
| Testing: all skills at level 1 (`testMode`) | off | Every skill of both new pages needs only character level 1 and no prerequisite skills, so both trees can be tried on a new character. Turn it off for normal play. |

## Skills

Each new skill sits in the cell of a stock skill of the parent tab and takes that skill's level
requirement and icon. Its prerequisites are the new skills in the cells of the stock skill's
prerequisites. "+X to Summoning Skills" also raises Venom Calling, "+X to Elemental Skills" also
raises Natural Disasters.

### Venom Calling (page 9, behind Summoning)

| Skill | Tree cell | Req. level | What it does | Synergies |
|---|---|---|---|---|
| Larva Brood | Raven (1,2) | 1 | Summons 2 to 7 maggot larvae that follow you and bite with poison. | Blight Mastery +8% damage per level (in the damage calc) |
| Thorn Bloom | Poison Creeper (1,3) | 1 | Plants a bloom that shoots 8 + level poisoned thorns at what comes near, then withers. | Gas Spore 10%, Witherbloom 10%, Blight Mastery 8% (poison) |
| Toxic Blood | Oak Sage (2,1) | 6 | Passive: poison resistance (up to 75%) and shorter poison on you (up to 75%). | - |
| Serpent Guard | Summon Spirit Wolf (2,2) | 6 | Summons 1 to 3 tomb vipers that keep their distance and throw javelins trailing poison cloud. | Larva Brood 8%, Bog Toads 8%, Blight Mastery 8% (poison) |
| Gas Spore | Carrion Vine (3,3) | 12 | Plants a spore sac that bursts into a ring of poison gas when enemies come near, a few times. | Thorn Bloom 8%, Witherbloom 8%, Blight Mastery 8% (poison) |
| Itch Swarm | Heart of Wolverine (4,1) | 18 | Summons 1 to 4 insect swarms that follow you and sting with poison. | Blight Mastery +8% damage per level (in the damage calc) |
| Bog Toads | Summon Dire Wolf (4,2) | 18 | Summons 1 to 4 swamp toads whose venom spit knocks enemies back. | Serpent Guard 8%, Venom Hulk 8%, Blight Mastery 8% (poison) |
| Witherbloom | Solar Creeper (5,3) | 24 | Plants a flower that spits 4 + level/3 heavy venom bolts with a long poison. | Thorn Bloom 8%, Gas Spore 8%, Blight Mastery 8% (poison) |
| Blight Mastery | Spirit of Barbs (6,1) | 30 | Passive: +8% poison per level for your creatures and plants, more poison damage, and lowers enemy poison resistance (up to 30%). | - |
| Venom Hulk | Summon Grizzly (6,2) | 30 | Summons one thorned hulk that poisons what it strikes and breathes out a ring of gas when enemies crowd it. | Bog Toads 8%, Itch Swarm 8%, Blight Mastery 8% (poison); Blight Mastery +8% damage |

- **Larva Brood**: from the Sand Maggot Young. Friendly, quicker, fixed life and damage that the
  skill raises (+10% damage, +12% life per level), stronger and shorter poison.
- **Thorn Bloom**: from the Fetish blowgunners' dart, shot by a rooted plant with the skill's own
  poison, slower and with half the reach.
- **Serpent Guard**: from the Tomb Viper and its poison javelin. Slower, longer-reaching javelin,
  shorter-lived cloud.
- **Gas Spore**: from the tombs' poison cloud trap. Planted where you want it, a smaller ring,
  clouds that linger half as long, 3 + level/4 bursts.
- **Itch Swarm**: from the desert Itchies. Poison sting instead of a stamina drain.
- **Bog Toads**: from the Swamp Dweller's poison spit. Never dives, slower and shorter spit,
  always knocks back, short strong poison.
- **Witherbloom**: from Andariel's poison bolt, at two thirds of the speed and reach, without its
  physical blow.
- **Venom Hulk**: from the Thorned Hulk. No frenzy, a poisoned blow instead of a stunning one.
  The gas is the tomb trap's ring, used through a PetAI rule: with two or more enemies within 6,
  about one turn in five, then not again for 6 seconds.
- The plants share one count: 1 + level/5 at once, up to 5. Each creature type has its own count
  and party icon.
- Melee pets (larvae, swarms, Hulk) use the skeletons' AI (NecroPet) so they follow you. Ranged
  pets (vipers, toads) use the configurable GenericPet AI and shoot through a skill of their own.

### Natural Disasters (page 10, behind Elemental)

| Skill | Tree cell | Req. level | What it does | Synergies |
|---|---|---|---|---|
| Tremor | Firestorm (1,1) | 1 | A stone shard runs along the ground and bursts up as jagged ground that cuts for a few seconds. Physical. | Landslide 12%, Rockfall 12% |
| Landslide | Molten Boulder (2,1) | 6 | A fan of 2 to 5 boulders that roll through enemies and knock them back. Physical. | Tremor 10%, Rockfall 10% |
| Flash Flood | Arctic Blast (2,3) | 6 | A front of 4 to 9 waves of cold water that wash through enemies, knock back and chill briefly. Cold. | Hailstorm 10%, Deluge 10% |
| Rockfall | Fissure (3,1) | 12 | A boulder drops on the target spot, stuns and throws back what it hits. Physical, 1 s cast delay. | Landslide 8%, Earthquake 8% |
| Weathered | Cyclone Armor (3,3) | 12 | Passive: +3% fire, cold and lightning resistance per level, up to 45%. | - |
| Thunderhead | Twister (4,2) | 18 | A storm cloud at the target spot strikes lightning again and again for 5 s + 0.2 s per level. 2 s cast delay. | Hailstorm 8%, Deluge 8% (lightning) |
| Wildfire | Volcano (5,1) | 24 | A fan of 2 to 5 tongues of fire that pass through enemies and leave burning ground behind them. Fire. | Tremor 6%, Rockfall 6% (fire) |
| Hailstorm | Tornado (5,2) | 24 | Hail hammers an area again and again and chills. Cold, 2 s cast delay. | Flash Flood 7%, Thunderhead 7% (cold) |
| Earthquake | Armageddon (6,1) | 30 | Shock waves roll out in a full ring around you and stun. Physical, 2 s cast delay. | Tremor 6%, Landslide 6%, Rockfall 6% |
| Deluge | Hurricane (6,2) | 30 | A wave rolls out in every direction, hits each enemy once, knocks back and chills. Cold, 2 s cast delay. | Flash Flood 6%, Hailstorm 6% (cold) |

- **Tremor**: from the shards of the siege catapults' spike ball. No ball, stone instead of fire,
  jagged ground lasts a third as long.
- **Landslide**: from the Corpse Spitter's thrown corpse, drawn as Duriel's falling rocks.
- **Flash Flood**: from the Swamp Dweller's ice spit, as water.
- **Rockfall**: from the River of Flame's lava meteors. A bare boulder that lands five times
  sooner, no fire left behind.
- **Thunderhead**: from Baal's taunt, lightning only (the poison never comes), longer with level.
- **Wildfire**: from the Desert Turret's fireball, at half the speed, given the plague vines'
  "shed something every few frames" movement; it sheds the catapults' meteor fire.
- **Hailstorm**: from the Colossal Ancients' cold fissure. Short strikes from above, twice as
  often over a wider field. In classic-rules games the main table's row is used, because the
  classic table only has an empty row for it.
- **Earthquake**: from Baal's Hoarfrost, thrown as a full ring, stuns instead of knocking back.
- **Deluge**: from Mephisto's frost nova, about half the speed and three times as far.
- Every missile a new skill uses, and every missile those spawn, is copied under a new name and
  takes its damage from the new skill.

## Looks (1.2.0)

Every visible missile of both pages has an HD look of its own: textures drawn by
`dev\build_effects.py`, and since 1.2.0, 19 meshes modelled and painted in code by
`dev\build_meshes.py` (no stock or generated geometry kept). Some are shown straight from the
missile's definition, the way the game shows a thrown javelin. The others replace the stock mesh
inside an effect's mesh layer, so they keep that effect's motion; each of those is fitted to the
box of the stock mesh it replaces.

| Skill | Mesh | How it is shown |
|---|---|---|
| Tremor | stone shards bursting from rubble (`drd_stonespike`) | fire spikes' mesh layer; the glowing tips hidden |
| Landslide | a mossy boulder 2.6 across (`drd_slideboulder`); four kinds of gravel (`drd_gravel_a-d`) | definition; Duriel's rock chunks |
| Rockfall | a boulder (`drd_boulder_fx`) | the meteor rock's mesh layer; its lava glow hidden |
| Flash Flood | a breaking wave 3.6 wide (`drd_floodwave`); a water slug core (`drd_floodslug`) | definition; ice bolt mesh layer |
| Deluge | the same wave, 4.5 wide (`drd_wavecrest`) | definition |
| Earthquake | heaved slabs with turf and rubble (`drd_quakeridge`, trail at 0.6) | definition |
| Hailstorm | columns of hailstones (`drd_hail_a-c`) | the cold fissure's falling-rock layers |
| Wildfire | charred ground, burnt sticks, glowing coals (`drd_scorch`) | definition, under the ground fire |
| Thorn Bloom | a curved barbed thorn, venom at its tip (`drd_thorn`) | definition |
| Serpent Guard | a bound-bone javelin with a fang head (`drd_venomjav`) | definition |
| Witherbloom | a ridged seed pod with thorns and a peeled husk (`drd_witherseed`) | definition |
| Bog Toads | a gob of venom with bubbles (`drd_venomglob`) | frog spit's mesh layer (the game's liquid material) |

No mesh, particles only: Thunderhead (a cloud mesh was tried and read as a heap of pebbles), the
gas clouds and puffs, the lightning.

### Own bodies (1.3.0, option `ownBodies`, default on)

Every pet and plant has a body made for this mod: mesh, painted albedo, skeleton, skin and eight
clips (idle, walk, run, attack, special, hit, death, dead), all written in code
(`dev\coded_bodies.py`; design in `dev\BODIES.md`). No stock creature is in their files: own HD
definition, variant and state machine, own classic-graphics sprites drawn from the bodies' own
clips, monstats2 rows written from empty columns, no stock voice (they are silent for now).

| Creature | Body | Size |
|---|---|---|
| Larva | a pale segmented grub with a dark mandibled head; crawls in a wave, rears to bite, curls up dead | 1.6 ft |
| Serpent Guard | a tomb serpent: coiled tail, raised hooded front; strikes forward to throw the javelin | 6 ft |
| Itch Swarm | sixteen wasps round a centre, each on its own bone; the cloud dives to sting, the wasps drop dead | 5.5 ft |
| Bog Toad | a squat warty toad with bulging eyes and a throat sac that fills before it spits; hops | 3.6 ft |
| Venom Hulk | a bramble brute of twisted thorned vines round a swollen veined venom sac; smashes, breathes gas | 9 ft |
| Thorn Bloom | a barbed red bud on a thorny stalk over a leaf rosette; rears back and snaps to shoot | 4.5 ft |
| Gas Spore | a veined spore sac with chimneys and frills; swells and bursts to release its ring | 3.8 ft |
| Witherbloom | a drooping violet bell flower with bone-white stamens; lifts and spits | 4 ft |

The plants never turn (one direction); the pets have eight. The Serpent Guard used to be a Claw
Viper (a snake-woman); it is now a serpent that rears and strikes the javelin forward. Off: the
bodies of the monsters the pets come from (Sand Maggot Young, Claw Viper, Itchies, Swamp Dweller,
Thorned Hulk, Plague Poppy).

## Compatibility

- Uses SkillTab4 pages 9 and 10 (widgets `Tab9`, `Tab10`). Page numbers are shared by all mods
  that use the plugin; page 4 is Quill Rat Druid.
- No game file is replaced whole. It adds rows to `skills.txt`, `skilldesc.txt`, `missiles.txt`,
  `monstats.txt` and `pettype.txt` (both rule sets), adds the PetAI rules file rows, adds entries
  to `hd\missiles\missiles.json`, `hd\character\monsters.json`, the skill strings and
  `global\ui\layouts\skillstreepanelhd.json`, and copies its own effect files to
  `hd\vfx\particles\drd` and `hd\vfx\textures\drd`.
- If another mod already has a skill with one of these names (Reimagined has its own Hailstorm),
  this mod's skill gets the skills.txt name `<name>_drd` instead and every reference follows; the
  game still shows the same name, and the D2RMM log says so (since 1.1.2). It skips a table set that
  already has this mod's skills.
- Mods that rework the class trees (total conversions such as Reimagined, VanillaDeluxe or
  Frankenstein, converted with the toolkit's `Convert-D2RDataMod.ps1`) work since 1.1.2: each new
  skill takes its slot skill's tree cell, level, prerequisites and icon; if another mod moved or
  removed that skill, it takes the skill now in the stock cell, else another skill of the parent
  tab, else an empty cell (`placeOnTree`, written into `mod.js` by the toolkit's `TreePlacement.py`;
  the D2RMM log names each such case). Prerequisites that no longer lead to a skill of the page are
  left out. Install the conversion above this mod. On the plain game nothing changes.
- Since 1.1.3 the rows the new skills, descriptions, missiles, states, monsters and pet types are
  copied from are the plain game's (`STOCK_ROWS` in `mod.js`, written by the toolkit's
  `StockRows.py`), so a conversion's edits to those stock rows no longer leak into them. With
  Frankenstein, eight of the summons used to get its bigger groups and most of them its lower
  experience. The tree placement above still follows the conversion.
- Classic graphics show the sprites of the missiles each skill starts from (or the one it copies
  its look from). The new effects are HD only. Icons are the parent cell's icons.
- Keyboard and mouse skill tree only: the controller layout has no extra pages.
- With this mod the Druid has 50 class skills, 65 together with Quill Rat Druid's second page.

## Saves and removal

A Druid saved with this mod loses the points in the new skills if it is loaded without it.
Without SkillTab4 the skills still exist, but nothing shows them in the skill tree.

## Status

- 1.3.0 (2026-11-29): own bodies for all eight pets and plants (see Own bodies), option `ownBodies`.
  Checked offline: each body's stills posed by its own clips; ScaledMonster import, every written
  Granny file read back with no problems, no template string left, legacy sprites for every mode the
  monstats2 rows switch on (8 directions for pets, 1 for plants), `Test-D2RMod.ps1` clean with the
  option on and off. Not seen in game: the bodies, their sizes, facing, clip timing against the attack
  events, the legacy sprites; the pets are silent (no own voice yet).

- 1.2.0 (2026-11-29): 19 own meshes (see Looks), AssetMerge rows. Checked offline: each model
  read back by both Granny readers; `Test-D2RMod.ps1` reports no problems, alone and with Quill Rat
  Druid. Not seen in game: none of the meshes, their sizes and heights (`y` in `mod.js`), whether a
  mesh in a definition turns to face the missile's flight, the hidden glow renderers, the wave as a
  ring piece.

- 1.1.3 (2026-11-14): template rows from the plain game (see Compatibility). Checked offline: on the plain game the output is byte for byte 1.1.2's (test mode on and off); with Frankenstein above it the new rows equal the plain game's apart from tree placement, max level and InTown. Not seen in game.
- 1.1.1: the passives Toxic Blood, Blight Mastery and Weathered each have a state of their own (drdtoxicblood, drdblightmastery, drdweathered; copies of the stock Pierce state with no visuals). The game applies a passive's stats only while its state is on (seen with Blood Magic, 2026-11-14); before this they may have done nothing. Not yet seen in game.

The code says: untested, nothing here has run in the game. It has been checked offline with the
toolkit's Test-D2RMod.ps1. What is most likely to need work, from the header of `mod.js`:

- Monster missiles fired by a player or a pet: their functions have only run for monsters.
- The plants: a sentry that fires a plain missile (Thorn Bloom, Witherbloom) or the tomb trap's
  cloud ring (Gas Spore) instead of a sentry's own shot.
- Serpent Guard and Bog Toads: wild monsters on the GenericPet AI with a skill of their own.
  Note: Quill Rat Druid's pack used the same GenericPet setup up to its 1.18; seen in game on
  2026-11-14, those rats ran off and never attacked, and that mod moved them to NecroPet plus a
  PetAI rule.
- Itch Swarm and Venom Hulk on the skeletons' AI; the Hulk's gas through PetAI.
- Blight Mastery raising the pets' and plants' poison through a synergy calc.
- Rockfall, Thunderhead, Hailstorm created at the clicked point.
- Wildfire's shedding movement; Earthquake and Deluge as rings of missiles never thrown as rings.
- Looks: none of the new effects has been seen in game (the same kind of file from the Sorceress
  mod does load and show its drawn textures).
- Label positions (`rect` near the end of `mod.js`) are first guesses.

## For developers

- The `<stock-rows-code>` and `<stock-rows>` blocks of `mod.js` are written by the toolkit's
  `StockRows.py` (`python "D:\games\Ai assisted toolkit\Tools\DiabloII\StockRows.py" --game <game>
  <this folder>`). It runs the mod on the plain game with every option value to find the rows it
  copies; rerun it after a game patch or when a skill starts from another monster skill or missile (`--check` only reports).
- `dev\build_effects.py` (run from the mod folder; needs numpy, Pillow and the game folder) draws
  the textures, edits copies of the game's particle files to use them (toolkit `PopcornBaked.py`),
  and writes `hd\vfx\textures\drd\*.texture`, `hd\vfx\particles\drd\*.particles`,
  `dev\preview_textures.png`, `dev\authored_effects.report.json` and the `AUTHORED` block in
  `mod.js` (between the `authored-manifest` markers; do not edit it by hand). Its default game
  path is `D:\games\Diablo II Resurrected`; set `D2R_PATH` to the Steam folder.
- `dev\build_meshes.py` (run it before `build_effects.py`; needs the toolkit) builds the meshes
  into `hd\vfx\meshes\drd` with stills in `dev\meshes\preview`, and updates `model_index.json`;
  then run `python "D:\games\Ai assisted toolkit\Tools\DiabloII\AssetMerge.py" models --mod <this
  folder>` to rewrite the `<assetmerge:models>` block of `mod.js`. In `build_effects.py`, `mesh`
  swaps an effect's stock mesh for an own one and `hide` hides the glowing overlay on it.
- `needed_files.json` lists the game files the mod reads and writes, as written by Test-D2RMod's
  `-Manifest` option (it still names the old game path).
- Offline check: `D:\games\Ai assisted toolkit\Tools\DiabloII\Test-D2RMod.ps1 -GamePath
  'D:\games\Steam\steamapps\common\Diablo II Resurrected' -Mod <this folder>`. Add Quill Rat Druid
  first in `-Mod` to check both together.
