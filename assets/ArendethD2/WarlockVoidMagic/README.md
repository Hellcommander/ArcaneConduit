# Warlock: Void Magic

Version **0.7.2**, 2026-11-30. The Soulash 2 skill **Void Magic**
(`<Soulash 2>\data\mods\arendeth_void_magic`) as a page of the Warlock's skill tree.

## 0.7.2 (2026-11-30): Death Caps on the normal layer

The Death Caps' HD body is drawn on the normal layer (`visibleLayers` 1) again, not on the spirit
layer (bit 30) alone. A normal lit body on the spirit layer alone is not drawn at all: found
2026-11-30 with Druid: Hydromancy's Greater Water Elemental (summoned, logged as made, invisible).
Stock spirit looks keep the body on layer 1 and add only a VFX shell model on bit 30 (Spirit of
Barbs, Mephisto's spirit), or have a torso material made for that layer (the Gloam). The HD caps
are now solid; the legacy sprites stay half see-through (COF draw effect 1). Harness-clean, not
seen in game.

- The caps' meshes were still on render layer 8 (`meshRenderLayer` in each mesh's ExtendedData,
  left from the Hydra's file container; the stock `hydra1.json` shows `visibleLayers` 9 = 1|8 for
  it). A mesh on a layer its definition does not show may not be drawn, so `dev\own_body_files.py`
  now sets every cap mesh (all five LODs, both caps) to layer 1, as stock bodies on layer 1 (Fallen,
  bear) have. Pointed out by the Wild Boar session; not confirmed in game.
- Open: see-through HD caps would need a separate shell model on bit 30 with a material made for
  it (as the stock spirits do), not the body itself on that layer.

## 0.7.1 (2026-11-29): amplifiers by right-click

The twelve amplifiers are no page nodes any more: right-click the owner skill on the tree to pick
them (needs SkillModifiers 0.8.0+ and SkillTab4 0.16.0+). Their rows are classless hidden skills
(names unchanged), so the Warlock has 12 class skills fewer, and the page no longer scrolls.
Harness-clean, not seen in game.

## 0.7.0 (2026-11-29): the spells' own meshes and cast mark

The spells were still stock effects in new colours: every bolt was the unholy bolt's glow, and Wail
of the Hollow drew the Bone Spirit's skull (a stock mesh, and a bone the school does not have).
Now nine meshes of their own, built from numbers in `dev\build_meshes.py` (no generated or stock
geometry), are shown straight from the missile definitions, as the stock javelin shows its
javelin, with the old glow kept smaller as a trail:

| Mesh | Shown by | What it is |
|---|---|---|
| `vdm_voidspore` | the caps' bolt, Void Relay, Corruption Chain and its strands | a ribbed void spore with a glowing nose and five curling tendrils |
| `vdm_sporepod` | Spore Lash, Toxic Backlash | a clump of toxic puffballs shedding spores |
| `vdm_hollowring` | Soul Drain | a pale ring, empty in the middle, three hooked barbs trailing |
| `vdm_chillshard` | Heat Leach | three shards of void frost |
| `vdm_bloombud` | the Void Bloom's seed | a closed death cap bud with glowing gills and a spore knot |
| `vdm_hollowmask` | Wail of the Hollow (replaces the Bone Spirit) | an empty mask, deep sockets, a wailing mouth, wisps streaming |
| `vdm_capring` | every poison pool (the caps', Void Relay's, the Bloom's) | a fairy ring of small death caps round the cloud |
| `vdm_collapse` | Void Collapse and its wait | obsidian void shards leaning in to the fold |
| `vdm_unmake` | Unmake's mark | a ring of thorns hanging over the target, pointing down |

Every skill of the page that shows a cast mark now shows its own (`vdmcastfx`: the Warlock's
shadow cast redrawn in void violet rising into spore green, a body of spores; look `voidcast`).
The meshes need the **AssetMerge** plugin (their rows are written whatever the options; without
the plugin the missiles show only their trail glow). Stills: `dev\meshes\preview\*.png`.
Harness-clean with all options and with the body and amplifiers off. Not seen in game.

## 0.6.1 (2026-11-28): the legacy sprites are installed

Up to 0.6.0 the install never copied the mod's `global` folder, so the Death Caps' own legacy
sprites (tokens `VQ` / `VX`, 30 COF and DCC files in `global\monsters`) never reached the game:
with HD graphics off the caps had no sprites. The install now copies `global\monsters` when
"Death Cap body" is on (the only case that uses those tokens).

## 0.6.0 (2026-11-26): mobile Death Caps, their own creature, Void Spawn crash fixed

**Their own AI** (the user: "give them their own ai", "its lazy to give them anothers ai
package"). PetAI 0.12.0 has a coded AI for them (`d2rloader\petai\ais.txt`, AI 1 "swarm
caster"), which takes every turn: run back when more than 20 from the Warlock; target her own
target when it is an enemy near her, else the nearest enemy within 16; burst (Cap Burst) when an
enemy is within 6, then not for 12 s; challenge (Cap Taunt) about one turn in five, then not for
6 s; shoot the Cap Bolt from 9 or nearer, else swarm in, each cap on its own side of the enemy;
with no enemy, drift in a loose ring round her. Orders (Void Relay, Chain Reaction, Spore Mend)
still come first. This replaces the older `rules.txt` burst and taunt rows. The monstats AI under
it (the Skeleton Mage's NecroPet, below) only runs when PetAI is not loaded.

**Mobile pets.** The user: "death caps are meant to be mobile summons not hydras". The caps now
take the Skeleton Mage's behaviour row (AI NecroPet: they follow the Warlock, shoot the Cap Bolt
at range, warp along, show on the party bar), without its skeleton type, undead flag or cold
resistance, and creep a little slower (walk 7, run 11). Skills still place them where they land
(the timed-summon routine, three rows per kind, petmax). The Hydra AI was what ended its pets on
time; the **PetAI** plugin does that now (0.11.0, new `d2rloader\petai\lifetimes.txt`): Death
Caps live Void Spawn's 250 frames + 5 per level, Eternal Death Caps Eternal Spawning's 1500 + 50.
Caps called by Spore Lash, Corruption Chain or Death Cap Feed (125 + 3 before) now live as long
as Void Spawn's, since a lifetime row is per monster. Without PetAI 0.11.0 a cap lives until it
is killed (petmax still caps the count). New authored clips `walk` and `run` (the knot creeps
and squashes, the stalks lean and bob; `dev\deathcap_body.py`) and legacy WL / RN sprites. Own
pet type rows with no stock creature's icon or name.

**The crash.** The first game run (2026-11-22) crashed on Void Spawn (`BC_ASSERT: control`,
`D2Render\src\animation_controller.cpp:643`), and Earth Magic's Stone Warden crashed the same
way. Cause: the toolkit's own-rig `.skeleton` named its model after its first bone (`bone_0`);
the game plays clips through the animation's track group named like that model, and every
track group is `root` / `group_torso`, so no play control was made. Toolkit fixed
(`MeshImport.own_skeleton_file` keeps `root`; `root_named_skeleton` repairs old files) and the
caps' skeletons renamed. (An earlier guess, the template's empty `Hydra_Missile_Attack1` state,
was wrong: the stock Hydra has it too.)

**Game run 2026-11-26** (throwaway Warlock `vdmtest`, the 11-24 install with the rebuilt cap
files copied in): Void Spawn no longer crashes and a cap appears. What it showed, fixed since:
- **Corrosive Pulse showed nothing.** Its client start routine (`cltstfunc 19`, Teeth's bone
  cast) launches `cltmissilec`, which this mod clears (no stock bone flash), so the client
  asserted `nMissile >= 0` (`D2Client\src\Skills\SkillsNec.cpp:164`) and skipped the cast.
  mod.js now drops routine 19 from its own rows that have no `cltmissilec`.
- **The caps blocked the view** (the user): twice the Warlock's height, and dead caps stayed as
  wide wilted piles. Now drawn at 0.45 (Eternal 0.55), no corpse (`SpawnUniqueMod hidedead`,
  as the stock timed pet had), smaller selection box.
- **Semi-transparent** (the user): HD model on the spirit render layer (`visibleLayers` bit 30;
  undone in 0.7.2: a body on that layer alone is not drawn); legacy sprites with COF draw effect 1
  (half; the toolkit's `LegacySprite.encode_cof` / HdToLegacy `"trans"` are new for this).
- A `Sequence` state (mode 14) without a skill index made the game assert
  `skillIndex != INVALID_SKILL`; the caps' state machine has no mode 14 now.
- Still open: the user saw no visible cap attacks, only curse effects. The bolt's missile row and
  HD look check out offline; to be looked at with the mobile caps installed.

### Own creature (2026-11-22)

The user: "it was meant to have unique assets not a pasted over hydra". The Hydra template
still showed through: its fire particles hung on Hydra bones the cap's rig does
not have, fire missiles were preloaded, `hydra1_variant.json`, the Hydra's legacy sprites (token
`HX`), a monstats2 row copied from the Hydra's, the Gloam's voice, and Hydra names and source
paths inside the Granny files. `dev\own_body_files.py` now replaces all of that:

- own HD definition (model, skeleton, textures, state machine, variant; no particles, no
  preloads), own variant table, own state machine with a state for every mode 0-15, each bound to
  a cap clip;
- the Granny files' template strings (mesh name, Maya source paths, texture file names) renamed
  in place;
- own legacy sprites drawn from the caps' own models and clips: tokens `VQ` (Death Cap) and `VX`
  (Eternal), modes NU WL RN GH A1 DT DD, eight directions, A1 12 frames with the bolt on frame 8
  (`global\monsters\vq`, `vx`; timing through AssetMerge `<assetmerge:animdata>`);
- monstats2 rows and a monsounds row (`vdmcap`: the spore burst as its death, a quiet hit)
  written from empty columns.

What still comes from the Hydra is file layout only, not looks, sound or behaviour: the Granny
container layout the toolkit writes a body into, and the model index record AssetMerge copies flags and LOD
distances from (its `models.txt` needs a donor). The toolkit's `ScaledMonster.py` also no longer
leaves template states unbound. Not seen in game.

0.5.0 gives the Death Caps an entirely new body: own mesh, texture, skeleton, skin and clips (see
"Assets"). No stock monster is in its lineage.

0.4.0 gave the page its own assets (see "Assets"): icons, drawn effects, a Death Cap body and
sealed sounds.

0.2.0 added the Soulash mod's twelve amplifiers as Skill Modifiers nodes (see "Amplifiers"; since 0.7.1 picked by right-click).
0.3.0 moves six of them onto the Skill Modifiers plugin's new effects table (plugin 0.4.0):
Overchannel builds Toxic Strain that erupts as Toxic Backlash, Choir of Caps raises spells per
Death Cap near you, Death Cap Feed makes more spells call caps, and the three debuff amplifiers
fit every corroding spell. **Plugin 0.4.0 is built but not staged in D2RMM.**

The harness passes: alone, with each option, and together with Warlock Archetypes, Riftcaller,
Eldritch Horror, Skill Modifiers and Skill Tab Layout (192 Warlock class skills in that stack). **Nothing has been seen in game.** The mod is not enabled in
D2RMM.

## 0.5.2 (2026-11-20): OnHit rules

The game image shows that missile server hit functions 11 and 23 always answer "stop, no damage"
and 17 answers "no damage" for monsters, so this mod's missiles on them dealt no damage where they
struck, and the ones meant to pass through enemies stopped at the first. The mod now writes rules
for the **OnHit** D2RLoader plugin (`<game>\mods\OnHit`, 0.2.0+; `d2rloader\onhit\hits.txt`):
2 missiles, 2 deal their damage again, 2 fly on through enemies: `vdmpulse` (damage + pass), `vdmchainstrand` (damage + pass).
The row's own hit function still runs first (marks, curses, sub-missiles as before). A rule is only
written where the row has hit 11/17/23 in that install and no other mod covers it. Without the plugin
nothing changes; option `onHit` (default on) leaves the rules out. Not seen in game.

## What it is

A summoner-hybrid school of death and poison. Poison is physical corrosion; death is metaphysical
corrosion (Magic damage here). No corpses, no undead, no rot, as the Soulash notes ask.

Page **77** (`Tab77`), behind the **Demonology** tab. "+X to Demonology Skills" raises the skills.

| Row | Level | Death Caps | Corrosion | Hollow |
|---|---|---|---|---|
| 1 | 1 | Void Spawn | Spore Lash | Soul Drain |
| 2 | 6 | Empowered Death Caps | Corrosive Pulse | Void Vigil |
| 3 | 12 | Void Relay | Corruption Chain | Wail of the Hollow |
| 4 | 18 | Chain Reaction | Void Collapse | Unmake |
| 5 | 24 | Spore Mend | Toxic Ascendance | Slip Into Nothing |
| 6 | 30 | Eternal Spawning | Void Bloom | Heat Leach |

Each column is a chain from top to bottom.

## Needs

| Plugin | Version | Why |
|---|---|---|
| SkillTab4 | 0.7.0 or later | draws page 77 |
| SkillTab4 | 0.16.0 or later | the page, and the right-click amplifier picker |
| Skill Modifiers | 0.8.0 | the amplifiers (right-click the owner skill), free, one of each group at a time, and their effects (`effects.txt`). Without the plugin the amplifiers do nothing |
| AssetMerge | 0.2.0 or later | lists the Death Cap body's and the spells' own models in the game's model index. Without it the Death Caps are not drawn at all (turn "Death Cap body" off) and the spells show only their trail glow |
| SealedAudio | the package's own | `dev\sealed\sealedaudio-voidmagic.zip`, imported in D2RMM's D2RLoader plugin manager, carries the sounds. Without it the 18 own sounds are silent: turn "Own sounds" off |
| PetAI | 0.6.0 or later | the caps' arrival burst and taunt, and the three orders: **Void Relay, Chain Reaction and Spore Mend do nothing without it** (skill routine 179). Everything else works without it. |
| SkillLimits | optional | with several Warlock page mods installed these skills sit past row 511 of skills.txt, where "+X to (one skill)" items cannot name them without it |

No plugin of its own. Use a new Warlock.

## Options

| Option | Default | |
|---|---|---|
| Death Cap bursts, taunts and orders | on | Writes the PetAI rules and orders. |
| Amplifiers | on | The twelve amplifiers (classless hidden rows) and their rows in the Skill Modifiers table. |
| Own skill icons | on | Needs the IconSheets plugin (sheet 77). Off, or without the plugin: stock icons. |
| Death Cap body | on | Off: the Gloam's body (no AssetMerge needed). |
| Own sounds | on | Off: stock sounds (no sealed package needed). |
| +Skill scaling for bigger trees | on | As in the other page mods. |
| Testing: all skills at level 1 | off | As in the other page mods. |

## The loop, and how it differs from Soulash

Soulash: a damage spell turns its damage into Death Cap Stacks, the stacks call Void Spawn, and
one Death Cap appears per stack (ten alive at most, ten turns each).

Here: **Spore Lash, Corruption Chain and Void Bloom strike and call three Death Caps where they
were aimed**; Void Spawn and Eternal Spawning call them directly. A skill row runs its routine
and then launches its missile, so one cast does both. The caps are called by the cast, not by the
damage: a missed bolt still calls them. The number alive is the cap (3, +1 per three levels of
Void Spawn, 10 at most); past it the oldest go.

A missile cannot summon in this engine (the pet would belong to the missile), and tables cannot
count damage. Stacks from real damage would need a plugin; see "Left out".

## Death Caps

Timed pets on the stock timed-summon routine (144): three per cast, each with an end frame.
Six monster rows (three Death Caps, three Eternal Death Caps) and two pet types.

| Soulash | Here |
|---|---|
| Temporary, 10 turns | 10 s from Void Spawn and Void Bloom (+0.2 s per level), 5 s from Spore Lash and Corruption Chain |
| Lingering / Enduring / Eternal tiers: weaker, longer | Eternal Spawning: three Eternal caps for 60 s and more, three times the life, bolt at half Void Spawn's level, their own count of 3 |
| Ranged spell | Their attack: a Magic bolt (Void Spawn's damage line), about every second turn at what is within reach |
| Arrival Burst (cooldown 12) | PetAI rule: with an enemy within 6 a cap bursts at once, then not for 12 s. Area Magic damage and a pool of poison (Chain Reaction's damage line) |
| Challenger | PetAI rule: one turn in five it taunts its target (the stock taunt routine) |
| Death Cap Burst + Chain Primer + Chain Reaction | **Chain Reaction** is an order: every cap bursts where it is. The caps survive, as in Soulash |
| Void Relay: cast through the caps, stronger per cap | **Void Relay** is an order: every cap fires a blast at your target, so it is exactly as strong as the swarm |
| Spore Mend (35% on a burst) | **Spore Mend** is an order: every cap puts a regeneration state on your side around it for 4 s |
| Empowered Death Caps: caps scale each other | A passive: +8% Magic and Poison damage of every cap per level. Not per cap alive (see "Left out") |
| Poison Ward | Caps are immune to poison |
| Drift (kite), Swap Attack | Not built: the timed pet's AI stands still |
| Non-collidable, semi-transparent glyph | The Gloam's body as a stand-in |

The caps' damage is worked out on the cap, which does not have the Warlock's skills, so those
three damage lines have no synergies. The caps do get the Warlock's own Magic and Poison damage
and pierce bonuses.

## Amplifiers

Twelve free amplifiers. Each belongs to a skill, needs one point in it, and is a trade. One of a
group is on at a time. Right-click the owning skill on the tree to pick them; Alt+click it cycles
its group.

| Group | Belongs to | Amplifiers | | |
|---|---|---|---|---|
| 1 | Void Spawn (the swarm) | Death Cap Empowerment | Void Surge | Death Cap Feed |
| 2 | Corrosive Pulse | Void Poison Surge | Corruption Spread | Corrosion Convergence |
| 3 | Corruption Chain | Death Resonance | Death Pressure | Overchannel |
| 4 | Void Spawn (utility) | Void Tempo | Toxic Reach | Choir of Caps |

| Amplifier | Soulash | Here: gives | takes |
|---|---|---|---|
| Death Cap Empowerment | +1 damage per cap near, +3% damage | caps +30% Magic and Poison damage | two fewer caps alive |
| Void Surge | 3 more summons, +2 stamina | three more caps alive | caps -15% damage |
| Death Cap Feed | half the damage becomes cap stacks | * Corrosive Pulse, Void Collapse and Unmake also call three Death Caps where they are aimed | those three -20% damage |
| Void Poison Surge | +2 poison, poison +15% | +25% Poison skill damage | -10% Magic skill damage |
| Corruption Spread | chains to 2 more, +1 poison | Corrosive Pulse: two more clouds | its poison -15% |
| Corrosion Convergence | +1 area, half the damage becomes corrosion, poison +25% | Void Corrosion half again as deep and long (Corrosive Pulse; * also Corruption Chain and Unmake) | Corrosive Pulse: one cloud fewer |
| Death Resonance | damage becomes death, -30% death resistance, 6 turns longer | Void Corrosion strips 15% more Magic resistance, 6 s longer (Corruption Chain; * also Corrosive Pulse and Unmake) | no Poison resistance stripped |
| Death Pressure | damage becomes death, vulnerable | Void Corrosion also strips 15% Physical resistance and 30% Defense (Corruption Chain; * also Corrosive Pulse and Unmake) | the corrosion lasts half as long |
| Overchannel | +25% damage, +4 cooldown, Toxic Strain, Toxic Backlash at 10 | +25% Magic and Poison skill damage; * every Void spell adds 2 Toxic Strain, at 10 it erupts as Toxic Backlash (a ring of Magic damage from you) | -25% cast rate |
| Void Tempo | faster, shorter cooldown | +20% cast rate | -10% Magic and Poison skill damage |
| Toxic Reach | +2 range, +1 area | Wail of the Hollow's fear radius and the ghost form's chill radius +3 | both -15% damage |
| Choir of Caps | +1 Magic Power per cap near, a stack per cast, +3 cooldown | * Corrosive Pulse, Void Collapse and Unmake are cast 1 level higher per 2 Death Caps near you, at most +5 | caps -20% damage |

\* = through the plugin's effects table (0.4.0).

How they act:
- Calcs the game works out on the Warlock, with `skill('<amplifier>'.blvl)`: the swarm row's limits and
  damage, Corruption Spread, Toxic Reach, and every "takes" that is a damage loss.
- Passive amplifiers with their own states: Void Poison Surge, Overchannel, Void Tempo. The Warlock's
  own damage bonuses are copied to the caps, so these reach the caps too.
- Mode 3 rows and hit effects: the three debuff amplifiers change what a missile leaves where it
  strikes, where the Warlock's skills cannot be read. Each has a copy of every corroding skill's
  row with the changed debuff (`VDM <name> hit <skill>`). With two of them on, a skill's own
  amplifier goes first (Corrosive Pulse: Convergence; Corruption Chain: its row's), then the
  first in the table.
- Effects: Death Cap Feed runs a summoning row (`VDM Feed Caps`) after the spell. Choir of Caps
  counts your live Death Caps and Eternal Death Caps within 25 and casts the spell that much
  higher (more clouds too, for Corrosive Pulse). Overchannel's strain is counted by the plugin
  across Spore Lash, Corrosive Pulse, Corruption Chain, Void Collapse, Void Bloom, Wail of the
  Hollow and Unmake, lapses 10 s after the last of them, and erupts as `VDM Toxic Backlash`
  (the nova routine with its own missile, at the level of the cast that set it off).

The page no longer scrolls (since 0.7.1); the `vdmgrid` picture is no longer used.

Still simplified: Toxic Strain does not slow you per stack (the flat cast rate loss stands for
it), Death Cap Empowerment is a flat bonus, and Death Cap Feed is by the cast, not by the damage.

## The skills and what they are built from

| Skill | What it does | Pieces |
|---|---|---|
| Void Spawn | Three Death Caps at the cursor | timed summon (144) |
| Empowered Death Caps | Passive: cap damage | passive state, read by every row that calls caps |
| Void Relay | Every cap blasts your target | PetAI order (179); cap skill = bolt that leaves an area strike and a poison pool (hit 11) |
| Chain Reaction | Every cap bursts | PetAI order; cap skill = launcher with an area strike (39) and a poison pool |
| Spore Mend | Every cap heals around it | PetAI order; cap skill = warcry routine (68) with a regeneration state |
| Eternal Spawning | Three long-lived caps | timed summon with its own rows and pet type |
| Spore Lash | Poison bolt, caps where aimed | timed summon + the row's missile |
| Corrosive Pulse | A fan of 3 to 7 slow clouds through enemies: poison and Void Corrosion | fan (8); passing missiles whose strike runs the curse routine at the victim (hit 23 -> 30) |
| Corruption Chain | Magic bolt; six strands leap from its victim and corrode what they pass through; caps | timed summon + missile; ring of sub-missiles on the strike (hit 5); strands run the curse routine |
| Void Collapse | At the cursor: drags everything to the centre, then strikes again half a second later | placed (28); area strike with the pull flag (39, result flags 69), then a waiting mark, then a second strike |
| Toxic Ascendance | Passive: poison resistance and its ceiling, poison damage and pierce | passive stats |
| Void Bloom | A slow seed; where it lands: wide Magic strike, poison pool, fear; caps | timed summon + missile; three sub-missiles (hit 11): strike, pool, curse routine with the stock fear state |
| Soul Drain | Fast Magic bolt that heals you by its damage | bolt with the leech hit (31) |
| Void Vigil | Passive: life, poison and magic resistance | passive stats |
| Wail of the Hollow | A wide wave through enemies to the cursor; what stands there flees | curse routine (30) at the cursor + the row's missile |
| Unmake | At the cursor: a mark, then one heavy strike in a small radius and a deep Void Corrosion | placed (28); mark, then strike and curse routine (hit 11) |
| Slip Into Nothing | Ghost form, 20 s and more: speed, physical and cold resistance, a chill that strikes everything within reach every 0.8 s, and a life drain | timed-aura routine (124) with its stats; a copy of its stock state without the client effect |
| Heat Leach | Ghost form only: a step's reach, heavy cold damage, heals you by it | usable only in the form's state (restrict 2); short bolt with the leech hit |

**Void Corrosion** is one state (no curse flag: it stays on under a curse): less poison and magic
resistance, from Corrosive Pulse, Corruption Chain and, deeper, Unmake. The newest one replaces
the one before.

Soulash's ghost form chills you with frostbite and Heat Leach triggers Void Purge to clean it.
Here the chill on yourself is the life drain, and Heat Leach's healing is the purge.

## Left out, and why

- **Death Cap Stacks from damage dealt**, **caps stronger per cap alive**, **Eternal Spawning as a
  12% chance on a cast**, **Toxic Echo** (8% repeat), **Death Cap Hunger** (stamina when a
  poisoned target dies), **Void Detonation** (poison on a critical hit), **Overchannel / Toxic
  Strain / Toxic Backlash**: all need code that counts or reacts (a hit or kill hook). No skill
  routine slot is free any more (172-190 are taken), so such a plugin would work through a
  missile movement slot or a hook.
- **Void Corrosion stacks** (20, +10% poison each): one state here. The Weather plugin counts
  stacks on enemies and could carry this.
- **Amplifiers slotted per ability**: in Soulash every ability has its own amplifier slots. Here an
  amplifier belongs to one skill and its effect is fixed.
- **Lingering Spawns I-V**: the timed-summon routine reads the life from the row's fixed numbers,
  so a passive cannot lengthen it. Void Spawn's own level does.
- **Void Corrosion Beam** (weapon damage), **Void Drift** (the Riftcaller page has the space
  magic), **Void Fade** (the game has no invisibility), **Void Purge** (folded into Heat Leach),
  **Ghostform Ranged Attack**, **Void Magic Mastery** (+10% attributes), **Hollow Step**.
- **Spore Mend consuming the caps**: a pet takes one order per cast, so it heals and stays.

## Assets

Nothing here was generated with a model in this pass: no GPU was used.

**Icons** (`dev\build_icons.py`, `icons\<look>\hd`). The 18 skills use the
Soulash mod's own tiles (`assets\abilities.png`, `passive_skills.png`, `amplifiers.png`), set into a
skill icon frame. Since 0.5.1 they are drawn by the **IconSheets** D2RLoader plugin from the
Warlock's icon **sheet 77** (`hd\global\ui\spells\warlock\waskillicon_s77`, 60 frames, the amplifier frames unused since
0.7.1; a row per skill in `d2rloader\iconsheets\icons.txt`), prebuilt in three looks
(`icons\stock|original|dark-gothic`) and picked from the Custom Icon Pack's settings. The Warlock
atlas is not touched, so the pack (any theme) and Skill Page Icons (sheets from 1) work beside it.
`IconCel` is a stock Warlock frame: without the plugin the skills show that stand-in. (0.4.0-0.5.0
shipped a whole 120-frame Warlock atlas instead.) Preview: `dev\icons_sheet.png`.

**Effects** (`dev\build_effects.py`, `hd\vfx`). Fourteen looks from ten drawn textures (spores,
void tendrils, void cloud, a ring of gills, a tear, corroded pits; four colour ramps) on stock
effects, for 21 missiles and three state overlays:

| Look | On | Used by |
|---|---|---|
| void bolt | the unholy bolt | the caps' bolt, Corruption Chain and its strands, Void Relay, the Bloom's seed |
| drain bolt, chill bolt, spore bolt | the unholy bolt | Soul Drain; Heat Leach; Spore Lash, Toxic Backlash |
| spore cloud | the poison nova's cloud | Corrosive Pulse, every poison pool |
| void burst | the Abyss explosion | every burst (caps, relay, collapse, unmake) |
| cap seal, rift mark | the spider web ground decal | where caps burst and the Bloom opens; Unmake's mark, the fold of Void Collapse |
| void rift | Fissure's crack | Void Collapse |
| bloom | Frost Nova | Void Bloom |
| corroded | the Decrepify overlay | Void Corrosion on enemies |
| ghost chill, spore mend | the armour shrine's shell | the ghost form on you; Spore Mend on your side |

Preview of the drawn textures: `dev\preview_textures.png`.

**Death Cap body** (`hd\character`). A new creature, made for this mod from the ground up with the
toolkit's local AI chain; no stock monster's mesh, skeleton, skin or clip is in it:

1. `dev\make_deathcap_ai.py ref`: SD 3.5 (with T5) painted four reference pictures of a Death Cap
   from the Soulash description (`dev\deathcap_refs.png`); picture 4421 was chosen: two capped
   stalks of twisted tendrils rising from a black spore knot.
2. `mesh`: TRELLIS.2 at 1024 made a textured mesh of it (6 minutes); `fix`: loose bits dropped,
   turned a quarter so both caps face the front.
3. `anim`: UniRig gave it a skeleton and skin, and seven clips were fitted to Wan2.2 videos
   (idle, idle2, attack, attack2, hit, death, special; all prompted to stay rooted).
4. `dev\deathcap_body.py`: UniRig's skeleton was one straight chain up the middle, so the caps
   could only move as one block. The script welds the mesh (83,812 corner vertices -> 25,672),
   gives each stalk-and-cap a chain of three joints of its own (12 joints in all) and moves the
   vertices above the knot to them, layers stalk motion on every clip (idle sway, a wind-up and
   whip forward, alternating lashes, a shudder, spreading apart), replaces the fitted death (it
   toppled the body and tore it against the stalks) with an authored wilt, adds a `dead` clip,
   and lifts the dark AI texture. The Eternal Death Cap is the same body repainted paler and
   bluer and drawn a third larger.
5. `dev\make_body_preset.py` + the toolkit's `ScaledMonster.py`: the game files, written into
   the Hydra's (`hydra1`) file containers.
6. `dev\own_body_files.py` (0.6.0): takes the Hydra back out. Own definition, variant and state
   machine, template strings renamed inside the Granny files, own legacy sprites (`VQ`, `VX`)
   with their timing (the bolt fires on frame 8 of the 12-frame A1, at the stalks' whip). Sheets
   of the drawn sprites: `dev\legacy\vq_*.png`, `vx_*.png`.

Stills of the written game files posed by their own clips: `dev\deathcap_game_clips.png`. The
models need the AssetMerge plugin (rows in mod.js, rebuilt with the toolkit's
`AssetMerge.py models --mod <this folder>`). The intermediate files (pictures, AI mesh, rig work
folder) are in `%LOCALAPPDATA%\D2RModAssets\bodies\WarlockVoidMagic`.

**Sounds** (`dev\build_audio.py`, `dev\sealed`). Eighteen sounds, 36 files, from the Soulash mod's
own ability sounds (`assets\sfx`), trimmed and levelled, checked against the audio library and
sealed (`sealedaudio-voidmagic.zip`, signer `aamt`). Fifteen skills have their own cast sound; the
caps have a bolt, a burst and a taunt sound. Three Soulash clips failed the library's copy check
and are **not** used: `corrosive_pulse.ogg` and `heat_leach.ogg` (too close to Dark Fantasy Studio
clips) and `void_purge.ogg` (to a Noise Alchemy clip); Corrosive Pulse uses the corrosion beam's
clip and Heat Leach the ghost form's chill. The Soulash mod itself still ships those three clips.

Sound effects created with NOISE ALCHEMY - NOISEALCHEMY.COM (the Soulash mod's changelog records that its sounds were
made with Stable Audio from Noise Alchemy / Dark Fantasy Studio reference sounds).

**Meshes and cast mark** (0.7.0, `dev\build_meshes.py`, `hd\vfx\meshes\vdm`): see the 0.7.0 notes at the top.

Still stock: the cast animations, Toxic Backlash's and the pools' sounds. The caps'
hit is quiet (no own hit sound yet).

## Not known until tried

- The engine facts come from the reference source (a reconstruction of an older game version) and
  from stock rows. In particular: that the timed-summon routine in this game gives the pet the
  row's `sumskill` skills (the stock row lists them; the reference only gives it the summoning
  skill). If it does not, the caps' skills stay at level 1.
- Whether the new body draws and plays its clips in game (AssetMerge has not been seen in game
  either; the clips were checked by posing the written files offline). Without AssetMerge the
  Death Caps are not drawn: turn "Death Cap body" off.
- Hit 5 (ring on a strike) and the curse routine run from the strands.
- Whether the warcry routine from a pet reaches the Warlock.
- Slip Into Nothing without the stock state's client effect: the server strike should still run.
- All numbers. Nothing is balanced against play.

## What to look for in game

1. Skill tree: a "Void Magic" tab with eighteen icons on its own picture.
2. Void Spawn: three Death Caps (two capped stalks over a black spore knot) at the cursor that whip
   forward and fire violet bolts
   and vanish after about 10 s. (Only caps and no stalks: AssetMerge is not loaded.)
   With PetAI: they burst when a monster comes close.
3. Spore Lash at a monster: poison on it, three caps near it for about 5 s.
4. Cast past the cap limit: the oldest caps go.
5. Void Relay with caps out: each fires at the monster under the cursor.
6. Chain Reaction: every cap bursts and leaves a green pool.
7. Spore Mend while hurt, standing among caps: life comes back for 4 s.
8. Corrosive Pulse: clouds in a fan; struck monsters get the mark and take more poison.
9. Corruption Chain into a pack: strands from the first victim.
10. Void Collapse: the pack is dragged together, then struck again.
11. Void Bloom: burst, pool, monsters flee, caps appear.
12. Soul Drain: the life globe rises on a hit.
13. Wail of the Hollow: damage along the line, monsters at the cursor run.
14. Unmake: a mark, then a heavy hit most of a second later.
15. Slip Into Nothing: faster, the life globe drains, monsters near you take cold damage.
    Heat Leach is greyed out before and usable now; a hit refills life.
16. Right-click Void Spawn: the picker lists its amplifiers. Pick one: it is taken without
    spending a point; pick another of the same group: the first is dropped.
17. Void Surge on, then cast past the old limit: three more caps stay. Corruption Spread on:
    Corrosive Pulse throws two more clouds. Void Tempo on: you cast visibly faster.
18. Death Resonance on: monsters struck by Corruption Chain's strands show the mark longer; so
    do those struck by Corrosive Pulse and Unmake (plugin 0.4.0).
18a. Death Cap Feed on: Corrosive Pulse, Void Collapse and Unmake leave three caps where aimed.
18b. Overchannel on: the fifth Void spell in a row sends a ring of bolts out from you.
18c. Choir of Caps on, six caps out: Corrosive Pulse throws more clouds than without caps.
19. `d2rloader\logs\petai.log`: "rule used for the first time" and "command rule obeyed" lines
    for the cap rows.

## Rebuild

```
$g = '<game>'; $m = '<this folder>'; $t = '<toolkit>\Tools\DiabloII'
python "$t\StockRows.py" --game $g $m
python "$t\SkillTreeArt.py" draw --game $g --class wa --spec "$m\dev\vdm_skill_page.json" --out "$m\hd" --name vdmskilltree --ref-page 1 --top 1,3 --bottom 6,3 --arrow 1,3
python "$m\dev\build_icons.py"
python "$m\dev\build_effects.py"
python "$m\dev\build_meshes.py"         # the spells' own meshes; then AssetMerge.py models (below)
python "$m\dev\make_deathcap_ai.py" ref   # then mesh --ref 4421, fix, anim: GPU, one stage at a time, cached
python "$m\dev\deathcap_body.py"
python "$m\dev\make_body_preset.py"       # then, from Bash: python ScaledMonster.py --preset "$m\dev\deathcap_bodies.json" --game $g --out $m
python "$m\dev\own_body_files.py"         # after ScaledMonster: no template left in the caps' files
python "$t\AssetMerge.py" models --mod $m --game $g
python "$m\dev\build_audio.py"            # --seal-only after a SealedAudio plugin rebuild
python "$t\SkillTreeArt.py" draw --game $g --class wa --spec "$m\dev\vdm_grid.json" --out "$m\hd" --name vdmgrid --ref-page 1 --top 1,3 --bottom 6,3 --arrow 1,3
& "$t\Test-D2RMod.ps1" -GamePath $g -Mod $m
```

Two harness warnings are expected: the caps' bolt takes its damage from Void Spawn (the same
arrangement as the stock timed pet).
