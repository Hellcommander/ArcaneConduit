# Necromancer: Priest of Rathma

## 0.3.0 (2026-11-29): own meshes and overlays

- 24 own meshes, coded and painted in `dev\build_meshes.py` (no stock geometry or texture; Bone
  Wall's tusk and skull are gone): see Effects. They reach the game through the **AssetMerge**
  plugin (rows in mod.js `<assetmerge:models>`, from `model_index.json`).
- Sanguine Undertow and Soul Maelstrom's rift were retinted stock effects; both now show own meshes.
- 8 own overlays (orbits of the mod's own pieces on a Blade Shield carrier) replace the stock state
  looks: Bloodmark, Red Mist, Corpse Tendrils, Charnel Host, and the skill modifiers' marks and buffs
  (blood or bone by page; they showed nothing before). Bloodmark and Corpse Tendrils lose the stock
  curse cast flash.
- Missiles that show an own mesh carry their own light (blood, bone, rot).

## 0.2.5 (2026-11-29): modifiers by right-click

The modifier nodes are gone from the pages: right-click a skill on the tree to pick its modifiers
(needs SkillModifiers 0.8.0+ and SkillTab4 0.16.0+; Alt+click still switches). Every modifier and
what it does is unchanged; the 57 modifier rows (same names) are now classless hidden rows with no
page cell, and the scrolled-window grid picture is no longer used. Harness-clean, not seen in game.

Diablo IV's Necromancer as inspiration for the Diablo II Necromancer (source:
https://diablo4.wiki.fextralife.com/Necromancer): three new skill pages and optional upgrades of stock
skills. Version 0.2.5 (2026-11-29: modifiers by right-click; 0.2.4 2026-11-26; 2026-11-16: Blood Orbs; 0.2.1: works below Reimagined; 0.2.2: Diablo IV skill
modifiers, see "Skill modifiers"). **Not yet run in game**; checked with the toolkit's
`Test-D2RMod.ps1` alone, with every option changed, and with all skill-page mods together.

| Page | Behind | SkillPage | Skills |
|---|---|---|---|
| Blood | Curses | 40 | 10 |
| Macabre | Poison and Bone (Darkness Magic is page 8) | 41 | 10 |
| Book of the Dead | Summoning | 42 (own tree picture) | 13 |

The Necromancer then has 63 class skills (73 with Darkness Magic). Use a new Necromancer.

## 0.2.4 (2026-11-26): casts show again

Sanguine Undertow, Splinter Volley, Defile, Sever, Soul Maelstrom and RAT Bone Burst (and the `ratm ... hit` modifier rows) were copied from Teeth and kept its client start routine (`cltstfunc 19`, the
Necromancer bone cast) while this mod clears `cltmissilec` (no stock bone flash). Routine 19
launches that missile, so the client asserts `nMissile >= 0` (`D2Client\src\Skills\SkillsNec.cpp:164`)
and skips the cast's client side: no visible missiles (seen in game on Void Magic's Corrosive
Pulse, 2026-11-26). mod.js now drops routine 19 from the rows it writes or changes that have no
`cltmissilec`, right before skills.txt is written; other mods' rows are left alone. Data only;
harness-clean, not seen in game.

## 0.2.3 (2026-11-20): OnHit rules

The game image shows that missile server hit functions 11 and 23 always answer "stop, no damage"
and 17 answers "no damage" for monsters, so this mod's missiles on them dealt no damage where they
struck, and the ones meant to pass through enemies stopped at the first. The mod now writes rules
for the **OnHit** D2RLoader plugin (`<game>\mods\OnHit`, 0.2.0+; `d2rloader\onhit\hits.txt`):
8 missiles, 8 deal their damage again, 7 fly on through enemies: `ratcpbonespear` (damage + pass), `ratcpbigbloodb` (damage + pass), `ratctshockwave` (damage + pass), `ratsvspikec` (damage), `ratramonbonespirit` (damage + pass), `ratdfcatapultplaguecloud` (damage + pass), `ratswtigerfury` (damage + pass), `ratbrsentryspikeonground` (damage + pass).
The row's own hit function still runs first (marks, curses, sub-missiles as before). A rule is only
written where the row has hit 11/17/23 in that install and no other mod covers it. Without the plugin
nothing changes; option `onHit` (default on) leaves the rules out. Not seen in game.

## 0.2.1 (2026-11-16): converted total conversions

Reimagined fills Iron Golem's stat columns (4 free, the Book of the Dead needs 6). A summon with too
few free passivestat/aurastat columns now gets the rite stats that fit, in their listed order, and
the install log names the dropped ones; a missing summon skill is skipped. Stock tables: no change.
Harness 2026-11-16: no throw alone, below Reimagined and below Rebirth.

## Requirements

- D2RLoader plugin **SkillTab4 0.7.0+** (draws pages 4-126). Without it the skills exist but no page shows them.
- **PetAI 0.5.0+** for Command the Dead only (skill routine 179, `commandrules.txt`).
- **Rathma 0.1.0+** (`<game>\mods\Rathma`, this mod's own plugin) for Blood Orbs: a kill hook drops the orbs, a new missile movement routine (46) lets you pick them up. Option `bloodOrbs`; without the plugin turn it off.
- **AssetMerge** (plugin) for the own meshes: without it the meshed missiles and overlays show no model.
- **SkillLimits** (already installed) so item +skills can name class skills past row 511.
- **SkillModifiers 0.8.0+** (plugin) for the skill modifiers, with **SkillTab4 0.16.0+** (right-click
  a skill on the tree to pick its modifiers). Option `skillModifiers`; without the plugin the
  modifiers do nothing.
- Both rule sets are patched: `global\excel` (Reign of the Warlock) and `global\excel\base` (classic).
- Put it anywhere among the page mods; Skill Tab Layout stays last.

## Options

| Option | Default | What it does |
|---|---|---|
| `bloodOrbs` | on | Crimson Harvest makes slain enemies (yours or your minions') leave Blood Orbs: 10% + 2%/level, Bloodmarked enemies always. Walk over one: 6% life + 0.5%/level, 4% mana + 0.3%/level; they last 10 s. Needs the Rathma plugin. Off: life and mana after each kill instead. |
| `commands` | on | Command the Dead writes PetAI command rules. Off: the skill does nothing. |
| `boneSpearSplinters` | on | Bone Spear still pierces; where its flight ends it bursts into 5 splinters (own magic damage 4-7 + levels). |
| `boneSpiritBurst` | on | Bone Spirit's explosion hits everything near its victim (area hit, its full damage). |
| `skeletonBurst` | on | Raised skeleton warriors burst into 8 bone shards when they fall (monprop death-skill; damage +8% per skeleton level). |
| `essence` | on | Necromancer mana regenerates half again as fast (charstats ManaRegen 120 -> 80), after D4's Essence. |
| `skillModifiers` | on | Diablo IV skill modifiers on every active page skill (19, 18 with `commands` off): Enhanced at 5 points plus a free choice of two; right-click the skill on the tree to pick. Needs SkillModifiers 0.8.0+, SkillTab4 0.16.0+. Off: no modifier rows. |
| `plusSkillScaling` | on | Asks SkillTab4 0.9.0+ to scale +all/+class/+tree skill bonuses on trees bigger than 10 skills. |
| `testMode` | off | Every page skill at level 1 with no prerequisites. |

## Blood (page 40, Curses)

Physical damage, as in Diablo IV. Every Blood skill also gets **+1% damage per 10 maximum life**
(`stat('maxhp'.accr)/2560` in its DmgSymPerCalc) and Sanguine Rite's +8%/level. Unverified in game:
whether `maxhp.accr` is counted in 1/256 (as assumed) - if the bonus shows 0 or 256 times too much, fix `LIFE_SCALING`.

| Skill | Cell (stock) | What it is | Engine pieces |
|---|---|---|---|
| Open Vein | Amplify Damage | three short crescents that cut through enemies; damage returns as life | fan routine 8 + passing missile + hit 31 |
| Crimson Pike | Dim Vision | a fast piercing pike; where it strikes a shard stays in the ground and bleeds the spot | piercing missile + hit 11 -> standing missile (Collision, NextDelay) |
| Sanguine Rite | Weaken | passive: life %, blood skill damage | passive state |
| Bloodmark | Iron Maiden | curse: physical resistance down, bleeding, no healing | curse 30 + damageresist / hpregen / item_preventheal |
| Red Mist | Terror | become mist: speed and damage reduction; pulses near you drink life | timed area 124 + state drops + hit 31 pulse |
| Gore Geyser | Confuse | a well under the target that erupts three times | placed 28 + missile function 37 (staged sub-missiles) + area hit 1 |
| Sanguine Undertow | Life Tap | twelve fast veins from you that drink life | spent missile + hit 29 ring + hit 31 |
| Crimson Harvest | Attract | passive: slain enemies leave Blood Orbs you walk over for life and mana (Bloodmarked ones always) | Rathma plugin: KillUnit hook + missile movement routine 46; without it (option off): item_healafterkill, item_manaafterkill |
| Heartstopper | Decrepify | a heart over the target bursts after 1.4 s | placed 28 + delayed explosion with area hit 1 |
| Crimson Tide | Lower Resist | five broad waves that knock back and leave pools | fan 8 + KnockBack + missile function 26 trail |

## Macabre (page 41, Poison and Bone)

| Skill | Cell (stock) | What it is | Engine pieces |
|---|---|---|---|
| Splinter Volley | Teeth | a bone dart that shatters on the first enemy into a ring of splinters | hit 5 (radial sub-missiles at any hit) |
| Reaping Arc | Bone Armor | five short shadow blades in a wide arc | fan 8 + passing short missiles |
| Defile | Poison Dagger | a rot skull that leaves poisoned ground | hit 11 -> standing poison patch |
| Corpse Blight | Corpse Explosion | a corpse sends out eight crawling blight slicks that gnaw what they pass | corpse ring 63 + missile function 27 (area pulse) |
| Corpse Tendrils | Bone Wall | a knot of tendrils on a corpse keeps seizing enemies near it (slowed 40-80%) | corpse start 17 + placed 28 + missile function 14 running curse routine 30 every 12 frames |
| Pustule | Poison Explosion | a pustule that bursts when an enemy touches it | standing colliding missile + area hit 1 |
| Sever | Bone Spear | a shadow scythe through a line; reaps all around where it ends | passing missile + explosion with area hit 1 |
| Bone Ring | Bone Prison | a ring of 16 bone spikes bursts up around the target | placed spent missile + hit 29 + shard explosion -> standing spikes |
| Charnel Host | Poison Nova | the dead burst from the ground all around you for 6 s | timed area 124 + area hit 1 eruptions |
| Soul Maelstrom | Bone Spirit | a rift at your feet rends what is near; when it closes 12 souls bring life back | standing missile function 27 + hit 29 at expiry + hit 31 |

Risky in game (engine paths no stock skill uses this way): Corpse Tendrils (curse routine run from a
missile), Corpse Blight (63's Param1 as both speed and pulse rate).

## Book of the Dead (page 42, Summoning)

The rites do not add minions: they change the **stock** ones. Their stats are written into the
stock summon skills' free `passivestat` (then `aurastat`) columns, which the game puts on a minion
when it is raised (Skeleton Mastery works the same way), so a rite applies to minions raised
**after** it was learned. Per kind, only the rite with the most hard points counts (tie: higher on
the page). A Tithe sets that kind's `petmax` to 0 (you can no longer raise it) and gives you stats.

| Column | Skills (row) | Minion stats |
|---|---|---|
| Skeleton warriors (Raise Skeleton) | Skirmisher (1), Defender (2), Reaper (3), Tithe of Bone (4) | Skirmisher: damage +30+10/lvl %, attack speed, -30% life, deadly strike. Defender: life +30+10/lvl %, damage reduced, thorns, -25% damage. Reaper: damage +50+15/lvl %, -20% attack speed, crushing blow, open wounds. Tithe: magic and poison skill damage, cast rate |
| Golems (all four) | Command the Dead (1), Ossified (2), Sanguine (3), Iron-Bound (4), Tithe of Clay (5) | Ossified: damage reduced, thorns. Sanguine: life %, life steal. Iron-Bound: crushing blow, knockback. Tithe: life %, damage reduced |
| Skeletal mages (Raise Skeletal Mage) | Shadow (3), Frost (4), Marrow (5), Tithe of Ash (6) | Shadow: bolt level +lvl/2, bolts pierce. Frost: +lvl/4, bolts slow. Marrow: +lvl, the mage loses 2+lvl life a second. Tithe: mana regeneration, mana % |

Command the Dead (PetAI 179): skeletons and golems walk up and strike your target, mages fire
NecromageMissile at it. Revived monsters are not commanded.

The page's picture: `hd\global\ui\spells\skill_trees\ratbookskilltree*.sprite` from
`dev\book_skill_page.json` (preview `dev\ratbookskilltree.png`). After moving a cell, redraw:

```powershell
python SkillTreeArt.py draw --game $g --class ne --spec "$m\dev\book_skill_page.json" --out "$m\hd" --name ratbookskilltree --ref-page 1 --top 1,3 --bottom 6,3 --arrow 1,3
```

## Skill modifiers (option `skillModifiers`)

Diablo IV's skill upgrades, through the **SkillModifiers** plugin (0.8.0+). Each of the 19 active
skills on the three pages (passives, rites and tithes get none; Command the Dead only with
`commands` on) has:
- an automatic **Enhanced** modifier, on while the skill has **5 hard points** (no ultimates here,
  so no Prime ones);
- a **choice** between two modifiers (group 1, one at a time, from the first point).

Modifiers are free: no skill points, switch any time (right-click the skill on the tree to pick, or Alt+click it), and
they never count as skills for +skills or SkillTab4's +skill scaling. Each is a classless hidden
skill (`ratm <key> e/a/b`, maxlvl 1, no page cell): 57 rows (54 with `commands` off); the plugin's
picker beside the skill lists them (name and text from modifiers.txt). Rows are appended to
`global\excel[\base]\d2rloader\skillmodifiers\modifiers.txt` (read, add, write), with each folder's
own skills.txt row numbers.

How each modifier changes its skill (comment above `MOD_SETS` in mod.js):
- **calc**: the skill's own calcs read `skill('<modifier>'.blvl)` in the player's own routines:
  fan counts, radius and length of Bloodmark / Red Mist / Charnel Host, damage (`DmgSymPerCalc` for
  Blood, `EDmgSymPerCalc` for Macabre), poison length (`ELenSymPerCalc`), and stats added to
  Bloodmark's curse and the Red Mist / Charnel Host states (worth 0 while off).
- **missile calc**: the `Range` calc of the skill's own first missile copy (made by the player's
  routine; the stock Warlock missiles read `skill()` the same way): pike, dart, crescents, waves,
  slicks, the tendril knot, the rift.
- **petmax**: Enhanced Command the Dead adds 1 to Raise Skeleton's and Raise Skeletal Mage's petmax
  (inside the tithe's 0).
- **hex** (mode 3): where the skill's own missile copy strikes it runs the curse routine (hit 23 ->
  30). The game runs that routine with the *missile* as the unit, so calcs there cannot read a
  modifier: the skill's row gets a harmless 1-frame state (`ratmhexnone`, radius 1), and each hex is
  a row `ratm <key> <a|b> hit` (a copy of the skill with its own state, radius, length and plain
  stats) the plugin uses for the missiles' routines while it is on. Corpse Tendrils' knot runs the
  curse routine itself (missile function 14), so its two choices are mode 3 copies of the skill with
  the change on top (it keeps its own seize state and slow).
- **buff / curse / ring / fan** (mode 2): a hidden routine row `ratm <key> <a|b> do` runs after the
  skill's own routine with its level: a buff on you (18, Frozen Armor's), a curse around the target
  (30, Lower Resist's), a ring (22, Nova's) or a fan (8). Their missiles are copies with
  `ClientSend 1` that deal the skill's damage. The thrown skills (Crimson Pike, Sanguine Undertow,
  Splinter Volley, Defile, Sever, Soul Maelstrom: Bone Spear's casting) have no server routine, so
  their choices are calcs or hexes. Enhanced is always mode 0.

| Skill | Enhanced (5 points) | Choice A | Choice B |
|---|---|---|---|
| Open Vein | +2 blood crescents (calc) | **Arterial Ring** (ring 22): a ring of crescents around you that also drink life | **Bloodletting Edge** (missile calc + calc): crescents fly twice as far, +15% damage |
| Crimson Pike | +30% damage | **Clotting Shards** (hex on the shard): enemies on it slowed 25% (+1%/lvl, max 50%) | **Javelin of Gore** (missile calc + calc): flies twice as far, +20% damage |
| Bloodmark | radius +2 | **Anemic Mark** (curse stat): marked enemies deal 15% less damage (+1%/lvl, max 35%) | **Deepening Mark** (calc): the bleeding doubles |
| Red Mist | lasts 2 s longer | **Haze of Vigor** (state stats): +20% cast rate, 5 (+1/lvl) life/s while mist | **Widening Mist** (calc): radius 8 |
| Gore Geyser | +30% damage | **Clinging Gore** (curse 30): enemies near the target slowed 20% (+1%/lvl, max 50%) for 4 s | **Spattering Geyser** (fan 8): 3 life-drinking crescents toward the target |
| Sanguine Undertow | +30% damage | **Ebbing Lifeblood** (calc): +1% damage per 1% life missing (max 75%) | **Vital Surge** (calc): +1% damage per 4 Vitality (max 60%) |
| Heartstopper | +30% damage | **Arrested Pulse** (hex, radius 5): +10% damage taken (+1%/2 lvl, max 25%) for 3 s | **Pounding Heart** (buff 18): +15% run/walk, 5 (+1/lvl) life/s for 3 s |
| Crimson Tide | +2 waves | **Congealing Wave** (hex): slowed 30% (+1%/lvl, max 60%) for 2 s | **Spring Tide** (missile calc): waves roll 50% farther |
| Splinter Volley | +30% damage | **Brittle Splinters** (hex on the splinters): +10% damage taken (+1%/2 lvl, max 25%) for 3 s | **Marrow Darts** (missile calc + calc): dart flies twice as far, +15% damage |
| Reaping Arc | +2 blades | **Withering Arc** (hex): cut enemies deal 15% less damage (+1%/lvl, max 40%) for 3 s | **Encircling Scythe** (ring 22): a full circle of shadow blades |
| Defile | +30% damage | **Lingering Putrescence** (calc): poison lasts twice as long | **Desecrated Soil** (hex on the ground): -10% poison resistance (+1%/lvl, max 40%) |
| Corpse Blight | +30% damage | **Gorged on Carrion** (buff 18): 10 (+2/lvl) life/s for 4 s | **Slithering Blight** (missile calc): slicks crawl 50% farther |
| Corpse Tendrils | knot lasts 2 s longer (missile calc) | **Strangling Sinew** (mode 3): seized enemies take 10% more damage (+1%/2 lvl, max 25%) | **Grasping Reach** (mode 3): seize radius +2 |
| Pustule | +30% damage | **Spore Brood** (fan 8): 3 poisoning rot spores toward the target | **Seeping Pus** (calc): poison lasts twice as long |
| Sever | +30% damage | **Crippling Scythe** (hex): slowed 25%, attack 20% slower for 3 s | **Umbral Edge** (calc): +1% damage per 4 Energy (max 60%) |
| Bone Ring | +30% damage | **Impaling Marrow** (hex on the spikes): slowed 30% (+1%/lvl, max 60%) | **Ossuary Ward** (buff 18): 10% (+1%/lvl, max 30%) damage reduced for 3 s |
| Charnel Host | lasts 2 s longer | **Deathly Procession** (state stats): +20% run/walk, +20% cast rate | **Mass Grave** (calc): radius 12 |
| Soul Maelstrom | +30% damage | **Endless Maelstrom** (missile calc): rift open 3 s longer | **Soulfed Rift** (calc): +1% damage per 10 mana held (max 60%) |
| Command the Dead | +1 skeleton warrior and +1 skeletal mage (petmax) | **Mark for the Grave** (curse 30): enemies near the target take 10% more damage (+1%/2 lvl, max 25%) for 4 s | **Grave Chill** (curse 30): slowed 25% (+1%/lvl, max 50%), attack 15% slower for 4 s |

Totals: 57 modifiers, 37 mode 0, 10 mode 2, 10 mode 3. Harness 2026-11-16 (all clean, exit 0):
alone (311 warnings), every option flipped once (`skillModifiers=false`: 0 warnings;
`commands=false`: 299), and with Skill Modifiers + Skill Tab Layout last (323). The warnings are
the expected ones: nodes past 6 x 3 (the page scrolls), frameless cells, class rows past 511, the
mode 3 / variant rows' missiles taking the skill's damage. `--out` check: every `modifiers.txt` row
maps to the right skill, modifier and variant row in both folders.

### In-game checklist (skill modifiers)

1. D2RMM: enable the SkillModifiers plugin (0.8.0+) and SkillTab4 0.16.0+; tick this mod and the
   Skill Modifiers mod, keep Skill Tab Layout last, install. `d2rloader.log`: `skillmodifiers: N
   classic and M RotW modifier rows` with 57 from this mod (54 with `commands` off; +3 for the Frost
   Nova example), and SkillTab4 allowing columns/rows up to 127.
2. New Necromancer, page Blood: right-click each skill: the picker lists its three modifiers with
   their texts.
3. Open Vein to 5 points: Enhanced Open Vein turns on by itself, 5 crescents fly. Ctrl+click back to
   4: it goes out. Unspent points never change while modifiers switch.
4. Alt+click a skill: none / A / B / none; the right-click picker takes or drops one; the overlay box lists
   them.
5. Calc changes: Bloodmark radius in its tooltip, Red Mist / Charnel Host duration, damage lines of
   Crimson Pike, Undertow (Ebbing Lifeblood at low life), Sever (Energy), Soul Maelstrom (mana);
   farther pike / dart / waves / slicks, longer rift and tendril knot (the Range calcs: do they read
   the modifier at all?).
6. Hexes (mode 3): with Clotting Shards on, enemies on the pike's shards slow; with no choice taken,
   nothing. Same for Arrested Pulse, Congealing Wave, Brittle Splinters, Withering Arc, Desecrated
   Soil, Crippling Scythe, Impaling Marrow. Corpse Tendrils: Strangling Sinew / Grasping Reach change
   the seize (does missile function 14 go through the plugin's routine table wrapper?).
7. Variants (mode 2) seen on a second client too: Arterial Ring, Encircling Scythe (rings), Spattering
   Geyser, Spore Brood (fans), Clinging Gore, Mark for the Grave, Grave Chill (curse at the target),
   Pounding Heart, Gorged on Carrion (after a corpse), Ossuary Ward (buffs).
8. Enhanced Command the Dead: one more skeleton warrior and skeletal mage can be raised.
9. Save, exit, reload: points and modifiers stay. Akara respec: only real skill points come back,
   modifiers go.

## Effects

Every look is the mod's own: own meshes (`dev\build_meshes.py`, previews in
`dev\meshes\preview`), own drawn textures and colour ramps (`dev\build_effects.py`: blood, flesh,
bone, shadow, rot). A stock effect is kept only as a carrier for its motion. 25 looks, 26 particle
files (`AUTHORED` in mod.js), built through the toolkit's `EffectLooks.Builder`.

Shown straight from the missile definition (`MESH_LOOKS`, with the look's drawn effect beside it):

| Skill | Own mesh | Drawn effect beside it |
|---|---|---|
| Open Vein (+ its modifier crescents) | `rat_crescent` torn crescent of clotted blood, drops falling | blood crescent card |
| Sanguine Undertow | `rat_vein` twisting torn vessel, capillaries | clotted spray (teeth flight) |
| Heartstopper | `rat_heart` clotted heart, great vessels, veins | vein ring; lobes are own clots |
| Crimson Tide | `rat_tide` curling crest of blood, flung drops | blood crest |
| Splinter Volley, skeleton death burst | `rat_dart` split bone splinter | bone grain |
| Pustule | `rat_pustule` blistered sac | pustule card |
| Charnel Host, Sever's end, Bone Spirit burst | `rat_bonering` ribs out of vertebrae | bone burst ring |
| Blood Orb | `rat_orb` veined blood sphere, two drops | blood smoke |

In a carrier's mesh layer (`mesh` rules): Crimson Pike (`rat_pike` head, `rat_clot` shed bits,
`rat_ring` trail rings on Bone Spear's flight), Reaping Arc / Sever (`rat_scythe` on Bone Spirit's),
Defile (`rat_skull` on the poison skull's), Corpse Tendrils (`rat_tendrils`) and Bone Ring
(`rat_bonespikes`) on the fire spikes' burst, the splinters (`rat_splinter` on the quill's flight),
Soul Maelstrom (`rat_soul` rising spirits; `rat_rift` arms and `rat_riftcore` shell on the overseer
vortex's spin).

Overlays (`OVERLAYS`): the Assassin's Blade Shield overlay as carrier, its blades, orbit and trails
replaced by own pieces (`rat_ov_drop`, `rat_ov_clot`, `rat_ov_bone`, `rat_ov_skull`,
`rat_ov_sinew`), own orbit numbers and drawn trails: `ratovmark` (Bloodmark), `ratovmist` (Red
Mist), `ratovtendril` (Corpse Tendrils), `ratovhost` (Charnel Host), `ratovhexblood` /
`ratovhexbone` (modifier marks), `ratovbuffblood` / `ratovbuffbone` (modifier buffs). In legacy
graphics the Blade Shield sprite shows. Blood pools and gore bursts keep the game's blood decals.

Rebuild order: `python dev\build_meshes.py`, `python AssetMerge.py models --mod <this folder>`
(toolkit), `python dev\build_effects.py`.

Icons: Skill Page Icons paints and appends the 33 skills' own icons (briefs under `nec`, mod
`NecromancerRathma`); put Skill Page Icons below this mod.

## For developers

After changing mod.js slots or templates run, from the toolkit's `Tools\DiabloII`:
`TreePlacement.py --game <game> <mod>`, `StockRows.py --game <game> <mod>`, then
`Test-D2RMod.ps1 -GamePath <game> -Mod <mod> -MaxPage 126` (and with all page mods, Skill Tab Layout last).

## Open

- In game: everything. First checks: the three tabs, Blood damage with the max-life term, rites on
  newly raised minions (and that the long rite calcs compile), tithes blocking summons, Command the
  Dead, Corpse Tendrils, the drawn looks.
- Own meshes/overlays (0.3.0): nothing seen in game. Check that AssetMerge loads the 24 models, the
  meshes' size/facing in flight (built true size, +z forward), the carriers' mesh layers drawing the
  own albedo (pike, scythe, rift are uber layers through a gradient ramp), and the orbits' radii.
- Skill modifiers (0.2.2): nothing seen in game. Unknowns: missile `Range` calcs reading the
  modifier (evaluated with the owner?), mode 3 for Corpse Tendrils' knot (missile function 14),
  hexes on the standing shards / spikes / defiled ground (hit 23 each time they strike), the ring
  variants' missile count (Nova's routine makes many crescents/blades: damage and effects load),
  the curse variants on Corpse-targeted or minion-commanding casts, nodes keeping the parent cell's
  icon when Skill Page Icons gives the skill a new one.
