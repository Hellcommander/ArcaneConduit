# Druid: Earth Magic

## 0.4.1 (2026-11-29): trade-offs picked by right-click

- The 22 trade-off modifiers are no longer node cells in columns 4-7: **right-click a spell** on the
  tree to pick its trade-off (needs **SkillModifiers 0.8.0+** and **SkillTab4 0.16.0+**; Alt+click
  the spell still cycles). Their rows keep their names but are classless hidden rows (no cell,
  strings or icons); the Druid has 22 fewer class skills. Behaviour unchanged.
- Harness-clean, not seen in game.

Eleven extra Druid skills on **page 71**, another page of the **Elemental** tab: physical damage,
stuns, knockback, ground control and stone summons. The design is the user's ("new earth magic
skill tree ... with spikes of earth": five tiers of two skills and an ultimate). Version 0.1.0,
2026-11-19. **Not yet seen in game.**

Needs the SkillTab4 D2RLoader plugin 0.7.0 or later. Optional: PetAI (the Living Stone's provoke
rule). Use a new Druid: the mod adds 11 class skills to the save.

Three names differ from the design because other installed pages already have them (the harness
stops on a clash): Tremor -> **Earth Tremor**, Earthquake -> **Great Earthquake**, Cataclysm ->
**Earthen Cataclysm** (Natural Disasters has Tremor and Earthquake; Berserker and Warlock
Archetypes have Cataclysm).

## 0.2.2 (2026-11-20): OnHit rules

The game image shows that missile server hit functions 11 and 23 always answer "stop, no damage"
and 17 answers "no damage" for monsters, so this mod's missiles on them dealt no damage where they
struck, and the ones meant to pass through enemies stopped at the first. The mod now writes rules
for the **OnHit** D2RLoader plugin (`<game>\mods\OnHit`, 0.2.0+; `d2rloader\onhit\hits.txt`):
1 missiles, 1 deal their damage again, 1 fly on through enemies: `crystalshard` (damage + pass).
The row's own hit function still runs first (marks, curses, sub-missiles as before). A rule is only
written where the row has hit 11/17/23 in that install and no other mod covers it. Without the plugin
nothing changes; option `onHit` (default on) leaves the rules out. Not seen in game.

## 0.4.0 (2026-11-26): Fracture, combos and trade-off nodes

The user's verdict on 0.3.0 after the first game test: the spells did not do what they said and
were "too simple" ("simple stuff would make it pointless over just using weapons or skills the
game already has"). 0.4.0 is the design in `DESIGN.md` (approved: "Build it as written"); its
section 10 lists every place the build differs and why.

- **Fracture**: every earth spell cracks what it hits (Weather graded marks, 0-10 stacks, -3%
  physical resistance and -4% defense each, 6 s). At 10 the enemy **Shatters** (petrified 1 s,
  a stone burst that cracks its neighbours; chains in packs).
- **Secondary effects**: Impale (root + bleed: Stone Spike, Jagged Earth), Shaken (Tremor),
  Crystal Cut (-15% defense), Rubble (slowing ground: boulders, quake boulders, fallen wardens),
  Petrified (Petrify, Shatter).
- **Combos**: Bedrock (Earthen Armor: +1 crack to every spell), Rumbling (after Earth Tremor:
  quakes and boulders crack deeper, wardens slam), Resonance (after Crystal Shards: Shatters
  grow geodes), Stone Burst (a petrified enemy that dies bursts, OnKill), the Living Stone's bond
  (Shatters twice as wide near it), Fault Collapse (Earthen Cataclysm strikes once per 2 cracks).
- **Nodes**: 22 trade-off nodes, two per spell (Skill Modifiers), page columns 4-7 (the page
  scrolls); option `nodes`. (0.4.1: picked by right-clicking the spell instead.)
- **Plugins**: Weather **0.4.0** (2048 rules; `<game>\mods\Weather\dist`), OnHit 0.2.0, OnKill
  0.1.0, Skill Modifiers 0.4.0+, PetAI 0.10.0+ (the wardens' and the Living Stone's tactics).
- Checked offline: harness clean alone and with every Druid page mod, every Weather user and
  SkillTabLayout; every plugin row decoded back to names and compared with the design; no new
  name clashes with the installed game. **Not seen in game.** First things to look at in game:
  `weather.log` (`grade:` / `mark:` / `harvest:` lines), `onhit.log`, `onkill.log`, `petai.log`.

## 0.3.1 (2026-11-26), after the first game test (2026-11-22)

- **Stone Wall crashed the game** (assert "control", `animation_controller.cpp:643`, when the
  wardens appear). The own-rig body files named their Granny model and skeleton after the first
  bone (`stone_root`, `bone_0`); the game plays clips through the track group named like the
  skeleton's model, which is `root` in every stock file, so no play control was made. Both bodies
  (Stone Warden, Living Stone: skeleton and every LOD model) are renamed `root`, bones untouched
  (toolkit `MeshImport.root_named_skeleton`; originals in `dev\rootname-backup\`). The toolkit
  writes `root` from now on.
- **Earthen Armor did nothing**: its defense stat was `item_armor_percent`, which works only on
  items (and pets' passives); a state on a player counts `skill_armor_percent` (Frozen Armor's), and
  the state names it. The melee stagger (event function 3, Shiver Armor's) delivers the row's
  elemental damage, so the stun now carries 2-4 damage (+1-4/level); with none nothing landed.
- **The spells did not do what they say** (user, same test): five of them dealt their damage
  through missiles that stand still and wait for collision (Stone Spike's spike, Crystal Shards'
  crystals, Boulder Storm's boulders, Jagged Earth's spikes, Earthen Cataclysm's spikes). The game
  only tests the tiles a missile crosses, so a missile that does not move never strikes. Now:
  Stone Spike and the boulders strike everything on their spot once as they peak / land (hit 13,
  Glacial Spike's area strike; the spike stuns 10 frames), and the crystals, the jagged field and
  the fissure spikes strike around themselves on a timer (function 27 as Great Earthquake's core:
  every 25 / 15 / 20 frames within 2 of their skill's `calc4` / `aurarangecalc`, enemies by
  `aurafilter`). Stone Spike now strikes after 8 frames instead of standing for 14.
- Not yet seen in game.

## The page

Own picture (`hd\global\ui\spells\skill_trees\emskilltree`, from `dev\em_skill_page.json`).

| Lvl | Left (spikes) | Middle (quakes) | Right (stone) |
|---|---|---|---|
| 1 | Stone Spike | | Earthen Armor |
| 6 | | Earth Tremor | Stone Wall |
| 12 | Crystal Shards | Great Earthquake | |
| 18 | | Boulder Storm | Petrify |
| 24 | Jagged Earth | | Living Stone |
| 30 | | Earthen Cataclysm | |

## The skills and the engine pieces they are made of

No skill copies a player or monster skill; each combines generic pieces differently.

| Skill | What it does | Pieces |
|---|---|---|
| Stone Spike | A spike bursts up under the cursor: physical damage and a 0.4 s stun. Cheap, no delay. | skill routine 28 (place at the cursor) + one standing missile with `Collision`, damage type `stun` |
| Earthen Armor | Defense +48% (+8/level), physical resist 9% (+1, at most 35%), 132 s (+12). Melee attackers are staggered. Stacks with Cyclone Armor. | routine 18 self buff, own state outside the armour group, event `attackedinmelee` -> event function 3 with a stun as the row's damage |
| Earth Tremor | Enemies around you move and attack 17% slower (+2, at most 50%) for 5 s (+1). Not a curse, so it stacks with curses. | a missile that expires at your feet; its expiry runs the curse routine as the missile (missile hit 23 -> routine 30); client ring of crack decals |
| Stone Wall | A wall of Stone Wardens: 50% resistant to blows, and whatever strikes them takes 12-24 damage. 20 s. | the wall routine 60 with its own maker missile and monster; `monprop` thorns |
| Great Earthquake | An epicentre at the cursor batters everything near it every 0.8 s for 4 s (knockback), then throws 8 boulders outward. 2 s delay. | routine 28 + missile function 27 (area pulse, at speed 0) + missile hit 29 (ring at expiry) |
| Crystal Shards | 8 crystals fly out around you through enemies (physical + magic); a crystal sprouts wherever one strikes or lands and cuts at half damage for 2 s. | launcher + hit 29 ring; shards with missile hit 11 (sub-missile at the hit point) |
| Petrify | A ring of dust waves stuns what it touches (1.7 s, growing; bosses ignore stuns), and every enemy near you is slowed 27% (+2, at most 60%) for 6 s (+1), bosses too. | seed with missile function 26 shedding a launcher (hit 29 ring of stun waves) + its own expiry hit 23 -> routine 30 |
| Boulder Storm | Rocks fall in rings spreading from the cursor (about 40 boulders in 1.2 s), each crushing and hurling back what it lands on. 1.8 s delay. | routine 28 + hit 29 ring of unseen sowers + missile function 26 (drop on a timer); boulders use `Activate` to strike only on landing |
| Jagged Earth | An eight-armed star of spikes at the cursor, staying 4.2 s (+0.2/level), cutting what stands in it every 0.6 s. | routine 28 + hit 29 ring of unseen runners + missile function 6 (a spike on every tile crossed) |
| Living Stone | One earth elemental: 400 life (+12%/level), 50% physical resist, slow. With PetAI it provokes a nearby enemy every 3 s. | Druid summon routine 119, own monster + pet type; classless skill `EM Stone Provoke` (Taunt's routine) through a PetAI rule |
| Earthen Cataclysm | For 5 s fissures sweep around the cursor like clock hands, raising spikes; then the ground throws 16 boulders outward. 10 s delay. | routine 28 + missile function 15 (shed in a turning direction, at speed 0) + function 6 trails + hit 29 ring |

Synergies: Stone Spike <- Jagged Earth 10%, Crystal Shards 6%. Great Earthquake <- Stone Spike
10%, Earth Tremor 8%, Living Stone +5% radius. Crystal Shards <- Stone Spike 8%, Jagged Earth 8%.
Boulder Storm <- Great Earthquake 8%, Stone Wall 6%. Jagged Earth <- Stone Spike 8%, Crystal
Shards 8%. Earthen Cataclysm <- Great Earthquake 8%, Boulder Storm 6%, Jagged Earth 6%. Stone
Wall life <- Earthen Armor 10%. Living Stone life <- Stone Wall 8%.

## Where it differs from the design

- "Small chance to stun" (Stone Spike), "chance to knock down" (Earthquake): the tables have no
  chance for these, so the spike always stuns briefly and the quake's pulses knock back.
- "Tremor -> +5% Petrify duration": Petrify's slow is applied by the curse routine running as a
  missile, where skill levels cannot be read, so this synergy is not there.

## Own sounds and icons (2026-11-19)

- **Sounds**: 13, made with Stable Audio 3 through the toolkit (`dev\build_audio.py`; library clips
  are references only, every take is marked shippable and passed the copy check). They ship
  sealed: `dev\sealed\sealedaudio-earthmagic.zip` (signer aamt, the shared sealedaudio.dll
  632719ca) must be imported in D2RMM's D2RLoader plugin manager, or the sounds are silent; the
  option **Own sounds** off gives stock sounds. Sound effects created with NOISE ALCHEMY –
  NOISEALCHEMY.COM
- **Icons**: 11 painted with the local SD 3.5 (`dev\paint_icons.py`, pictures in `dev\icon_art`),
  set into a skill icon frame by `dev\build_icons.py` (sheet: `dev\icons_sheet.png`). Since 0.2.1
  they are drawn by the **IconSheets** D2RLoader plugin from the Druid's icon **sheet 71**
  (`hd\global\ui\spells\druid\drskillicon_s71`, 22 frames; a row per skill in
  `d2rloader\iconsheets\icons.txt`), prebuilt in three looks (`icons\stock|original|dark-gothic`)
  and picked from the Custom Icon Pack's settings. The class atlas is not touched, so the pack (any
  theme), Skill Page Icons (sheets from 1) and Hydromancy (sheet 76) all work beside it. `IconCel`
  is a stock Druid frame: without the plugin the skills show that stand-in. (0.2.0 shipped a whole
  126-frame Druid atlas with squeezed frames; gone. The legacy graphics icon file is no longer
  built: in legacy mode the skills show the stand-ins.)
- With several Druid page mods on, the page labels' fallback places collide (all are taken):
  use the Skill Tab Layout mod, which puts them in the tab column.
- **Creature sounds** (2026-11-20): 6 more (Living Stone attack / hit / death / footstep, Stone
  Warden hit / break), same pipeline and package; each monster gets its own monsounds.txt row.
- **Pet portrait**: `hd\global\ui\hireables\emlivingstone.sprite` (from the Living Stone icon in
  the stock portrait border) + legacy `global\ui\hireables\emlivingstone.dc6`; pettype `baseicon`.

## Own bodies (2026-11-20)

- **Stone Warden** (`emstonewall`): an AI-made standing stone, no stock donor (SD 3.5 picture ->
  TRELLIS.2 mesh -> `dev\bodies\warden_rig.py`: cut into 4 blocks, one bone each; clips idle /
  hit / death (the top blocks topple) / dead). `hd\character\enemy\em_stone_warden.json` + folder,
  model index rows through the **AssetMerge** plugin (block `<assetmerge:models>`, from
  `model_index.json`). Legacy sprites: token **ES** (`global\monsters\es`, rendered from the HD
  body by `HdToLegacy.py`, timing copied from the Bone Wall's, animdata rows in
  `<assetmerge:animdata>`); monstats `Code` ES, `MonStatsEx` bonewall. (Token EW was the first try:
  the stock Exploding Cow object uses it in animdata.)
- **Living Stone** (`emlivingstone`): an AI-made boulder golem with amber eyes and moss, no stock
  donor (SD 3.5 picture -> TRELLIS.2 mesh -> the toolkit's animate stage: UniRig skeleton, clips
  idle / idle2 / move / attack / attack2 / hit / death / special filmed with Wan2.2, plus a held
  `dead` pose), about 7 ft tall. `hd\character\enemy\em_living_stone.json` + folder (built with
  `ScaledMonster.py --preset dev\bodies\earth_bodies.json`). Modes: NU idle, WL / RN move, A1
  attack, A2 attack2, GH hit, S1 special, DT death, DD dead; its own monstats2 row `emlivingstone`
  (the Clay Golem's with A2, GH and RN on, 8-direction death and skill). Legacy sprites: token
  **EM** (`global\monsters\em`, timing from the Clay Golem where it has the mode). The death ends
  slumped on its knees rather than as a flat pile of rubble.
- Toolkit fixes found on the way (`Tools\DiabloII`): `MeshImport.weld` now compares skins with
  their bone slots sorted (UniRig writes the same skin in different slot orders per corner, so
  60,000 corners never merged into 26,506 points and the mesh overflowed the 16-bit indices), and
  `ScaledMonster.py` welds imported meshes as `MeshImport.import_body` does.

## Legacy graphics (HD off, 2026-11-20)

`dev\build_legacy.py` draws every visible missile's sprite (`global\missiles\em\*.dcc`), both state
overlays (`global\overlays\em\*.dcc`, Trans 5 = solid) and the pet portrait from scratch; mod.js
sets each row's `CelFile` / frames / speed / Trans (`LEGACY_MISSILES`, `LEGACY_OVERLAY`). Sheets in
`dev\legacy\`. That the game finds them in the `em` subfolder is inferred from the archive layout.

## Own effect meshes (2026-11-20)

Every 3D mesh the skill effects draw is the mod's own (local SD 3.5 picture -> TRELLIS.2 ->
`dev\build_meshes.py`: cleaned, simplified, placed like the stock mesh it replaces, own UVs and
baked albedo, written as `hd\vfx\meshes\em\<name>_lod0.model` on a stock static model as the file
format only; listed for the game through the AssetMerge plugin like the bodies). Stills in
`dev\meshes\preview\` (own mesh above the stock one).

| Mesh | Triangles | Used by (look) |
|---|---|---|
| em_spike | 900 | Stone Spike, Jagged Earth, the Cataclysm's fissures (`spike`, upright, the caltrop tilt removed) |
| em_crystal | 1299 | Crystal Shards' growths (`crystal`) |
| em_shard | 500 | the flying crystal shard (`crystalshard`) |
| em_boulder | 900 | rolling boulders (`rollrock`), Boulder Storm's falling boulder (`boulderfall`) |
| em_chunk1-3 | 105-231 | landing debris (`impact`) |
| em_armor | 1600 | Earthen Armor's floating stone slabs, instead of the armour shrine's shield (`stoneskin`) |

The GPU steps after the 2026-11-20 GPU loss ran from `dev\finish_gpu.bat` / `dev\finish_meshes.bat`
(the reference pictures CLIP-only: with T5 a 1024 px picture ran out of the 11 GB card).

## What to check first in game

1. The page label "Earth Magic" and the picture with 11 frames.
2. Stone Spike: appears at the cursor, hits once, stuns (the `stun` damage type on a missile).
3. Earth Tremor / Petrify: the slow lands (missile hit 23 -> routine 30) and Petrify's ring shows.
4. Crystal Shards: growths appear where shards strike (missile hit 11 is the least certain piece).
5. Great Earthquake: pulses hit with the core at speed 0; boulders at the end.
6. Boulder Storm: boulders do not hurt before they land (`Activate`).
7. Earthen Armor: the stagger on melee attackers; Stone Wall: wardens stand in their own stone
   body and topple when broken (needs the AssetMerge plugin; without it they are invisible).
8. Living Stone: summons in its own boulder body, follows, attacks with both clips, and (PetAI log)
   uses `EM Stone Provoke`.
9. Legacy graphics (HD off): the missiles, overlays, wardens and the Living Stone show their own
   sprites.
10. The own meshes draw (spikes upright from the ground, the shard pointing the way it flies, the
    armour slabs around you); invisible pieces mean the AssetMerge plugin is not loaded.

## Rebuilding

- Effects: `python dev\build_effects.py` (draws `effect_art`, writes `hd\vfx\...\em` and the
  AUTHORED block in mod.js).
- Page picture: `python SkillTreeArt.py draw --game <game> --class dr --spec dev\em_skill_page.json --out hd --name emskilltree`.
- Stock rows after changing a template: `python StockRows.py --game <game> <this folder>`.
- Check: `Test-D2RMod.ps1 -GamePath <game> -Mod <this folder>` (clean alone and with all Druid
  page mods, 2026-11-19).
