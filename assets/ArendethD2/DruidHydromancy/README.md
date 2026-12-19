# Druid: Hydromancy 0.4.1

Arendeth's Soulash 2 skill **Hydromancy** (`<Steam>\Soulash 2\data\mods\arendeth_hydromancy`, 2.16.3)
as a Diablo II: Resurrected skill page for the Druid, behind **Elemental** (page 76). The loop is the
Soulash one: **Soak** enemies, cut them with **Hydraulic Laceration**, drag them together, then drop
a **Waterfall Blast** that tears every Laceration open.

**Status (2026-11-19):** built and checked with the toolkit's `Test-D2RMod.ps1` (alone, with
`testMode`, with `ownIcons` off, with the other Druid page mods and Skill Tab Layout, and with all 31 page
mods). 0.2.0 added the skills' own icons; 0.3.0 draws them through the IconSheets plugin; 0.4.0
(2026-11-29) gives every spell its own water meshes and drawn effects and both elementals bodies of
their own (below). **Nothing here has run in the game.** Not enabled in D2RMM.

## 0.4.1 (2026-11-30): the elementals are drawn

First game test of 0.4.0 (2026-11-30): Summon Greater Water Elemental "summons nothing". The game
made the pet (FormCasting's log: "a summon of skill 4050 made") but drew nothing: 0.4.0 put both
bodies' HD model on the spirit layer alone (`visibleLayers` 1 << 30) for a see-through look. In the
stock files that layer carries only effect shells with their own material (Spirit of Barbs and
Mephisto's spirit keep their bodies on layer 1) and the Gloam, whose material is made for it; a
normal lit body there is not drawn. Both bodies are on layer 1 now (opaque water in HD; the legacy
sprites stay half see-through). The Water Elemental had the same setting. Not yet seen in game.

## 0.4.0 (2026-11-29): own water assets

No stock projectile, creature or effect texture is shown any more:

- **12 own water meshes** (`dev\build_meshes.py`, coded and painted, AssetMerge rows): the Water
  Bolt's churning orb with its teardrop tail (also the Tide Pact bolt), Water Splash's flung drops,
  Water Jet's braided stream with a spray head, Great Deluge's curling wave crests, the Whirlpool's
  spiral bands and spout, the Soaked Ground puddle, the Geyser's column on a crown splash, the
  Waterfall's torrent, the Deluge crash's double crown, and three drop meshes flung from every
  splash. Flying and standing pieces are drawn straight from the missiles' definitions (as the
  javelin).
- **9 drawn effect looks** (`dev\build_effects.py`, 15 drawn textures and normal maps): the bolts'
  wake in the game's liquid shader (drawn water, drops and normal maps, water colours, our drop as
  its liquid ball), splashes, spray, rolling water, the Undertow/Whirlpool spiral, wet mist, flung
  drops, and two overlays: **Brine Skin** shows a shell of brine crystals, **Soaked** enemies stand
  in rings of water.
- **Columns that stand a moment** (Geyser Burst, Waterfall Blast, the Deluge crash): the server's
  burst lives one frame, so the client draws a separate visual missile (`hydgeyservis`,
  `hydfallvis`, `hyddelugevis`: 24-30 frames, no logic) made by the seed's client copy in place of the
  burst. The bursts themselves draw nothing.
- **Both elementals have bodies of their own** (`dev\water_body.py`): coded meshes, a ten-bone rig
  and nine clips (idle, walk, run, a lash, a two-arm slam, cast, hit, a death that collapses into a
  spreading puddle, dead); the Greater one has splash shoulders, a crown of spray and a curling wave
  on its back. Finished donor-free by `dev\own_body_files.py`: own HD definitions, variants and
  15-mode state machines, Granny files named `root`, legacy sprites under the free tokens **H3** and
  **H4** (drawn from the bodies' own clips, half see-through; the HD model is opaque, see 0.4.1),
  own monstats2 rows and an own voice row (`hydelemental`). Only the Sand Leaper's Granny file
  layout and its model index record (AssetMerge's donor) remain from the container.
- **13 own sounds** (option `ownSounds`, section Sounds below), sealed; the elementals' own voice row
  plays `hyd_splash` as they fall apart.

## 0.3.1 (2026-11-20): OnHit rules

The game image shows that missile server hit functions 11 and 23 always answer "stop, no damage"
and 17 answers "no damage" for monsters, so this mod's missiles on them dealt no damage where they
struck, and the ones meant to pass through enemies stopped at the first. The mod now writes rules
for the **OnHit** D2RLoader plugin (`<game>\mods\OnHit`, 0.2.0+; `d2rloader\onhit\hits.txt`):
4 missiles, 4 deal their damage again, 2 fly on through enemies: `hydtidebolt` (damage), `hydsplashdrop` (damage + pass), `hydwaterbolt` (damage), `hydwaterjet` (damage + pass).
The row's own hit function still runs first (marks, curses, sub-missiles as before). A rule is only
written where the row has hit 11/17/23 in that install and no other mod covers it. Without the plugin
nothing changes; option `onHit` (default on) leaves the rules out. Not seen in game.

## Needs

| Plugin | For |
|---|---|
| **SkillTab4 0.11.0+** | the page, and scrolling it (6 columns wide; 0.13.0 scrolls by drag, arrow keys and wheel) |
| **Weather 0.2.0** (`<game>\mods\Weather`) | routines 172 Mark and 186 Harvest: Soak and Laceration stacks, the marks, the Saturation Burst, Water Bolt's splash, Waterfall Blast's ruptures. Without it the skills still deal their own damage, knock back and pull; nothing is soaked, lacerated, dazed, pinned or detonated |
| **Skill Limits 0.2.0+** | only when the Druid ends up with more than 255 class skills. With every Druid page mod installed this page takes the Druid from 239 to 261: such a Druid's save only loads again with that plugin |
| **IconSheets 0.1.0** (`<game>\mods\IconSheets`) | the skills' own icons (option `ownIcons`); without it they show stock Druid icons |
| **SealedAudio** (package `sealedaudio-druidhydromancy.zip`, import in D2RMM) | the 13 own sounds (option `ownSounds`); without it those skills are silent, so turn the option off |
| **AssetMerge** (`<game>\mods\AssetMerge`) | the own water meshes and the elementals' bodies (14 models in `d2rloader\assetmerge\models.txt`) and the elementals' legacy timing (`animdata.txt`). Without it those models are not in the game's model index: the spells show only their effects and the elementals are not drawn in HD |
| Skill Tab Layout (last in the list) | the tab column; this is the Druid's twelfth extra tab, so the column scrolls (11 slots) |

Use a new Druid: the page adds 22 Druid class skills.

## How a strike works

- **Mark**: a Hydromancy missile runs the Weather plugin's routine 172 where it strikes or as it ends
  (missile hit function 23), or once a second while it stands (movement routine 14). The plugin
  looks up the rows of the skill that made the missile in `d2rloader\weather\rules.txt`: one row per
  stack the strike adds, one per plain mark.
- **Soak** (Soulash: 12 stacks, 6 turns): counted by the plugin per enemy, 6 seconds since the last
  stack. A soaked enemy moves 9-25% slower, has 11-30% less attack rating, 12-45% less lightning
  resistance and 6-25% less cold resistance (by the level of the skill that soaked it). The
  **twelfth stack bursts** (Saturation Burst: physical 8-14 + 4-16 a level within 3, a stun of
  1-2 seconds) and the count starts again.
- **Hydraulic Laceration**: counted the same way (8 seconds since the last stack), and a bleed:
  2 + 3 a level life a second while the mark is on. Nothing spends the stacks but **Waterfall
  Blast**: one rupture (magic 10-16 + 6-20 a level, within 2) per two stacks, at least one, six at
  most, on every lacerated enemy within 7 of the column. A thirtieth stack ruptures by itself.
- **Marks** are hidden skills run through the stock curse routine (30) by the plugin. Their states
  are copies of Pierce (Laceration: of Open Wounds, which shows the bleeding), not curses, so
  several sit on one enemy and they stack with real curses.
- **Area bursts** use the Warlock Abyss's routine (missile movement 39) on a one-frame missile, as
  the stock `abyssexplode` row: it takes its result flags from the row, which is where knockback
  (8) and the game's own **pull** (64, towards the missile) come from. The pull works once per
  missile, so the whirlpool sheds a new one every pulse.
- **Magic Power is Energy**: +1% damage per 2 Energy on every skill of the page (shown on each).

## Abilities (columns 1-3)

No skill is a copy of a player or monster skill; each combines engine pieces in a way no stock
skill does. Soulash unlock levels (1-50) are scaled to the six level rows.

| Level | Skill | Mana | What it does | Pieces |
|---|---|---|---|---|
| 1 | **Water Splash** | 3 | a fan of 3-7 droplets, physical 2-4 each, knockback, +1 Soak | the fan routine (8) with droplets that pass through and run Mark at every enemy |
| 6 | **Water Bolt** | 5+ | physical 5-9 and knockback on the first enemy; +4 Soak and a daze (attack rating -17-60%, 4 s) on everything within 4, and a splash (physical 2-4) on each | a bolt that stops at the first enemy; Mark there; the splash is a one-stack counter whose "break" missile the plugin puts on every enemy in reach |
| 6 | **Geyser Burst** | 9+ | at the cursor: physical 6-10 within 5, knockback, +2 Soak, +2 Laceration, physical resistance -6-25% for 5 s; 2 s delay | routine 28 places a seed: one movement-39 burst with the knockback flag, then Mark |
| 6 | **Splash Step** | 8 | move to the cursor; the landing deals physical 3-6 within 3, +1 Soak, daze; 2 s delay | the teleport routine (27), then the row's own missile (the game launches a row's `srvmissile` after any routine): a seed at your new feet |
| 12 | **Water Jet** | 6+ | physical 8-13 through a line of enemies, +3 Laceration each | a fast lance with Bone Spear's pass-through collision; Mark at every enemy |
| 12 | **Undertow** | 9 | every enemy within 8-12 is dragged to you, takes physical 6-10, is pinned 1-3 s (cannot walk, attack rating -20%), +1 Soak; 3 s delay | a seed at your feet: one movement-39 burst with the pull flag, then Mark |
| 12 | **Brine Skin** | 10 | 34 s + 4 s a level: damage reduced by 2 + level, attackers take 4 + 3 a level, your attack rating -10% | the self buff routine (18) with its own state, outside the armour group (it stacks with Cyclone Armor) |
| 18 | **Whirlpool Blast** | 10+ | at the cursor, 3 s: every 0.6 s enemies within 6 are dragged to the middle, take physical 5-8, +1 Soak, daze; 4 s delay | a standing core sheds a pulse every 15 frames (missile function 26); each pulse is a fresh pull burst, then Mark |
| 18 | **Summon Water Elemental** | 30 | a melee pet: 240 life (+12% a level), damage 8-16 (+30% +10% a level) plus cold | the Druid summon routine (119) with its own monster and pet type; cold damage from the row's passive stats |
| 24 | **Waterfall Blast** | 10+ | at the cursor: magic 20-32 within 5, stun 1-2 s, +5 Soak, and the ruptures (above); 4 s delay | a seed sheds the crash (Glacial Spike's area hit, 13, with a stun); a reaper then runs Mark and, as it ends, Harvest (186) |
| 24 | **Fog Bank** | 10 | at the cursor, 8.4 s + 0.4 s a level: every second enemies within 7 get +1 Soak, attack rating -17-60%, movement -11-35%; 10 s delay | one standing missile on the Grim Ward's movement routine (14), which runs Mark from the missile |
| 30 | **Great Deluge** | 16+ | at the cursor: physical 30-48 within 7 with knockback, then 16 waves roll outward (half damage, knockback), +5 Soak; 8 s delay | a chain of seeds: the movement-39 crash, a ring of waves (missile hit 29), Mark |
| 30 | **Summon Greater Water Elemental** | 45 | 560 life (+12% a level), damage 16-32 (+37% +12% a level) plus more cold | as the lesser, with its own pet type: both can be out |

Synergies are on each tooltip; **Hydraulic Pressure** (+4% a level) counts on every damaging skill.

## Passives (columns 4-6, scroll right)

Each has its own passive state (a copy of Pierce). Passives that change a spell do it through a calc
the spell's missile reads from its owner (as the Warlock's Enhanced Entropy changes Miasma clouds).

| Level | Passive | What it does |
|---|---|---|
| 6 | Soaked Ground | Whirlpool Blast and Great Deluge leave a puddle for 3.4 s + 0.4 s a level that runs their Mark again every second (Soak; the whirlpool's also dazes) |
| 12 | Hydraulic Pressure | all Hydromancy damage +4% a level |
| 12 | Fluid Body | faster hit recovery +3% a level (45% at most), magic damage reduced by 1 a level |
| 12 | Ebb and Flow | mana regeneration +4% a level, 1 life a second a level |
| 18 | Hydromancy Mastery | Strength, Dexterity, Vitality and Energy +2% of your base a level (30% at most) |
| 18 | Mistform | Splash Step and Geyser Burst leave a patch of mist for 2.2 s + 0.2 s a level that runs their Mark again every second |
| 24 | Deep Saturation | Saturation Burst damage +8% a level |
| 24 | Pressurized Core | rupture damage +8% a level |
| 30 | Tide Pact | every spell placed on the ground (Geyser Burst, Whirlpool Blast, Waterfall Blast, Fog Bank, Great Deluge) also throws a free Water Bolt at that spot, at the cast spell's level; Water Bolt damage +5% a level |

## Where it departs from Soulash

| Soulash | Here | Why |
|---|---|---|
| Soak is stronger per stack | one strength while soaked (by skill level); the twelfth stack bursts | the plugin counts stacks itself; no stat carries the count. The burst gives the count a point (it is Saturation Burst and Riptide Detonation folded together) |
| Laceration grows with the damage dealt | stacks per strike, a bleed by skill level | no table piece reads the damage of a hit |
| Undertow pulls one target 2 tiles | pulls everything near you to your feet | the game's pull is towards the missile that deals it; a missile at your feet is the only way to pull towards you |
| Deluge | **Great Deluge** | the Natural Disasters page has a Deluge |
| Water / Greater Water Core items for the summons | no item cost | |
| Mistform, Tide Pact, Soaked Ground fire on your attacks; Fluid Body when you are hit | they ride on the page's own spells (above); Fluid Body is plain stats | "on attack, cast a spell" is not a table piece; a plugin would have to do it |
| Deflect Pulse | left out | it only existed for Fluid Body's trigger |
| the 22 amplifiers | not built | see "Open" |
| stamina, cooldowns in turns | mana, casting delays | |

## Icons (option `ownIcons`, on by default; needs the IconSheets plugin)

The 22 skills show **the Soulash mod's own icons** (`assets\abilities.png` and
`assets\passive_skills.png`, picked by each ability's `image` number), set into a skill icon frame
by `dev\build_icons.py`; `dev\icons_sheet.png` shows them.

They are drawn by the **IconSheets** D2RLoader plugin (`<game>\mods\IconSheets`): the mod copies
the Druid's icon **sheet 76** (`hd\global\ui\spells\druid\drskillicon_s76.sprite`, 44 frames, two per
skill) and writes a row per skill to `d2rloader\iconsheets\icons.txt` (skill, sheet 76, frame
0-42). The Druid's class icon atlas is **not touched**, so this works with the Custom Icon Pack (any
theme, DLC ones too), Skill Page Icons (its sheets are numbered from 1) and Earth Magic. `IconCel`
keeps a stock Druid frame (0-42): without the plugin the skills show that stand-in, nothing breaks.

The frame matches the Custom Icon Pack's settings, as Skill Page Icons picks it: the pack's
**Original** or **Dark Gothic** frame while its custom icons are on (a DLC theme gets Original), the
game's own frame otherwise. All three looks are prebuilt in `icons\<look>\`.

Why not the class atlas: an atlas is one row of frames and a texture is at most 16384 px wide
(124 frames), and the game reads `IconCel` as a byte. Version 0.2.0 shipped its own Druid atlas;
0.3.0 moved to the sheet. Rebuild: `python dev\build_icons.py`.
## Looks and sounds

| Piece | HD look |
|---|---|
| Water Bolt, Tide Pact bolt | own orb mesh + liquid wake |
| Water Splash | own drops mesh + liquid wake |
| Water Jet | own braided stream + liquid wake |
| Geyser Burst | own column on a crown splash, spray, rolling ring, flung drops (client visual) |
| Splash Step, Saturation Burst, Laceration rupture, Water Bolt's splash | drawn splash + flung drops (the splash alone for the bolt's) |
| Undertow, Whirlpool pulses | drawn spiral of water |
| Whirlpool Blast | own whirlpool mesh + wet mist |
| Waterfall Blast | own torrent on a crown splash, splash, spray, drops (client visual) |
| Fog Bank, Mistform patch | wet mist |
| Soaked Ground | own puddle mesh |
| Great Deluge | own crown crash, splash, rolling ring, drops (client visual); 16 own wave crests |
| Brine Skin / Soaked | own overlays: brine shell / rings of water |
| Water Elemental, Greater Water Elemental | own bodies (above) |

Legacy (non-HD) mode keeps the old cel files for the missiles; the elementals have their own sprites.
Sounds: the page's own 13 (next section); off, the stock ones.

## Sounds (option `ownSounds`, on by default)

Version 0.4.0 gives the page 13 sounds of its own: splashes, the bolt, the jet, the cast, the geyser, the undertow, the whirlpool, brine, the elementals rising, the waterfall, fog, the deluge and the saturation burst
(`SKILL_SOUNDS` in `mod.js` says which skill uses which). `dev\build_audio.py` makes them with the AAMT
toolkit's audio stage (Stable Audio 3) from the indexed library `D:\assets\audio`, following each
reference clip's licence tier from the index: only AI-allowed tiers (Noise Alchemy / Dark Fantasy
Studio as DNA in unique mode, own clips) condition the model; licensed "direct" and "restricted" packs
never reach it. A take ships only if its metadata says shippable and its game files pass the
toolkit's copy check; the CLAP listener picks among three seeds. The whole run holds the toolkit's
GPU lease. The takes' metadata (references and their tiers) is in `dev\audio\`.

No audio ships loose: the game files are staged outside the mod
(`%LOCALAPPDATA%\D2RModAssets\audio_stage\DruidHydromancy`) and sealed with `Seal-LocalAudio.ps1 -Map`
(signed MTSA2, signer `aamt`, the key the shared plugin is pinned to; no `-Pin`) into
`dev\sealed\druidhydromancy.mtsa`, packed with the toolkit's `sealedaudio.dll` (identical in every mod's
package, or D2RMM refuses the install) as `dev\sealed\sealedaudio-druidhydromancy.zip`; a copy is in
D2RMM's `d2rloader` folder. **Import it in D2RMM's D2RLoader plugin manager**: without the package
these skills are silent, so turn `ownSounds` off to keep the stock sounds. `sounds.txt` gets a legacy
row (`global\sfx\hyd\<name>.flac`) redirecting to an HD row (`hd\global\sfx\hyd\<name>_hd.flac`)
per sound, copied from the stock `druid_shockwave` pair; `OWN_SOUNDS` (written by the script) lists
the sounds that exist. Remake: `python dev\build_audio.py <name> --redo`; repack after a plugin
rebuild: `python dev\build_audio.py --seal-only`. Not yet heard in game.

**Credit:** Sound effects created with NOISE ALCHEMY – NOISEALCHEMY.COM (13 of the 13 sounds use reference-tier clips from Noise Alchemy / Dark Fantasy Studio packs as DNA).

## What the mod writes

- `global\excel` and `global\excel\base`: skills (22 Druid rows, 12 hidden), skilldesc, missiles
  (37; the base table padded to the main table's length first), overlay (2), states (18), monstats
  (2), monstats2 (2, from empty columns), monsounds (1, from empty columns), pettype (2). Template
  rows come from the plain game (`StockRows.py`).
- `hd\vfx\meshes\hyd`, `hd\vfx\particles\hyd`, `hd\vfx\textures\hyd`, `hd\character\enemy\hyd_*`,
  `hd\overlays\common\hyd*.json`, `global\monsters\h3`, `global\monsters\h4`; AssetMerge rows
  (`d2rloader\assetmerge\models.txt`, `animdata.txt`).
- `d2rloader\weather\rules.txt` (34 rows, in both folders, each with its own row numbers) and
  `d2rloader\skilltab4\plusskills.txt`; with `ownIcons`, `d2rloader\iconsheets\icons.txt` (22 rows)
  and the Druid icon sheet `drskillicon_s76` in the chosen look.
- Strings (ids from `getNextStringID`), the layout widgets `Tab76` / `TextTab76` (with
  `PageArt_1_0` to `PageArt_3_0` for the scrolled windows), HD missile and monster entries, the two
  pictures.

Rebuild after changes:

```powershell
$g = 'D:\games\Steam\steamapps\common\Diablo II Resurrected'; $m = "$g\D2RMM Custom 2.0.2\mods\DruidHydromancy"; $t = 'D:\games\Ai assisted toolkit\Tools\DiabloII'
python "$t\SkillTreeArt.py" draw --game $g --class dr --spec "$m\dev\hyd_skill_page.json" --out "$m\hd" --name hydskilltree
python "$t\SkillTreeArt.py" draw --game $g --class dr --spec "$m\dev\hydgrid.json" --out "$m\hd" --name hydgrid
python "$t\StockRows.py" --game $g $m
& "$t\Test-D2RMod.ps1" -GamePath $g -Mod $m
```

The water assets (CPU only):

```powershell
python "$m\dev\build_meshes.py"          # the 12 meshes, model_index.json
python "$m\dev\build_effects.py"         # drawn textures, particle files, the AUTHORED block in mod.js
python "$m\dev\water_body.py"            # the elementals' glb (mesh, rig, clips) in %LOCALAPPDATA%\D2RModAssets\bodies\DruidHydromancy
python "$m\dev\make_body_preset.py"
python "$t\ScaledMonster.py" --preset "$m\dev\bodies.json" --game $g --out $m
python "$t\AssetMerge.py" models --mod $m --game $g
python "$m\dev\own_body_files.py"        # donor-free definitions, state machines, legacy sprites H3/H4
```

(the picture tool also writes a `.png` preview beside the sprites; move it to `dev\`). The harness
prints five expected warnings per rule folder: the placed spells' `srvmissile` (the Tide Pact bolt)
takes its damage from Water Bolt.

## Not certain to work in the game (check these first)

1. **Movement 39 on new rows**: the one-frame bursts (Geyser, Splash Step, Undertow, Whirlpool,
   Great Deluge). Known from the game image: it deals area damage in the row's `Radius` with the
   row's result flags. Not known: that the damage comes from the row's `Skill`, how far one pull
   moves a monster, and that a one-frame missile's effect is drawn.
2. **A row's `srvmissile` after another routine**: Splash Step's landing splash (after the teleport;
   its client copy may be drawn where you left) and the Tide Pact bolt (after routine 28).
3. **Lifetimes from a passive** (`Range` = `(skill('Mistform'.blvl)>0)?..:1`): the stock Miasma
   rows do this with Enhanced Entropy. Without the passive a patch lives one frame and may flash.
4. **Waterfall Blast**: the crash's stun (missile `EType` stun with hit 13), that Harvest runs once
   (the reaper's end), and that Mark ran before it.
5. **Mark from a passing missile** (Water Splash, Water Jet): hit function 23 at every enemy.
6. **Water Bolt's splash**: a Weather rule with `maxstacks` 1 (a break on every call).
7. Monsters the game cannot knock back (act bosses and the like) are neither thrown nor pulled.
8. The elementals' own bodies on the clay golem's pet AI: walking and turning, the lash (A1) and
   slam (A2) landing on frames 8 / 9, the body visible on a summon (0.4.1), the dead
   puddle. A crash on summon would point at the state machine or the Granny names (own-rig root
   name, mode 14).
9. **The client visuals** (geyser, waterfall, Deluge crash): that the seed's client copy makes
   `CltSubMissile1` (its column), and that a one-frame burst the client never makes changes nothing
   on the server. If the columns do not show, the bursts need their looks back.
10. **Own models on flying missiles** at the javelin's height (`y` 4.5-5) and size; the liquid wake
    (the goo missile's liquid shader with our textures and drop mesh) behind them.

## In-game checklist

1. `d2rloader.log` / `weather.log`: `weather` 0.2.0 loaded, its rules read; `skilltab4` loaded.
2. New Druid (turn `testMode` on for a first look): the **Hydromancy** tab, 13 skills on the
   picture with arrows; scroll right: the 9 passives. **Icons:** every Hydromancy skill shows its blue
   water icon in the tree, on the skill buttons and in the skill selection, and the 30 stock Druid
   skills still show theirs. `iconsheets.log` lists the switches ("tree: skill N -> sheet 76 frame F").
3. Water Splash on a pack: knockback; `weather.log` shows `mark:` lines. Twelve stacks: the burst.
4. Water Jet three times on one enemy (it bleeds), then Waterfall Blast on it: `harvest:` in the
   log, several ruptures.
5. Undertow next to a pack, Whirlpool Blast on one: monsters slide in.
6. Each other ability against the table; casting delays; both elementals out together.
7. Passives: Soaked Ground / Mistform patches after the listed spells, the Tide Pact bolt.
8. Save, exit, reload: points stay.

## Open

- **Amplifiers**: the 22 Soulash amplifiers are not built. About half can be Skill Modifiers nodes
  read by calcs (Water Power, Trickle Power, Tidal Expansion, Mistguard, Brine Thorns, Soak Linger,
  Hydrostatic Sustain, Rivulet); the rest (extra stacks, chains, knockback and pull strength, cast
  time) need the Weather plugin to read a per-caster switch, or a plugin of their own.
- **On-attack passives** as Soulash has them (Tide Pact, Mistform, Soaked Ground, Fluid Body): a
  plugin hook.
- **Per-stack Soak strength**: a Weather plugin change (stacks into a stat the mark's calc reads).
- Legacy (non-HD) missile sprites of their own (the missiles still name stock cel files there).
- PetAI abilities for the elementals.
