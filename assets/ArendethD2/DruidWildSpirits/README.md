# Druid: Wild Spirits

Ideas from Diablo IV's Druid and its seasons, built from D2 engine pieces. Version 0.9.1: the
**Spirit Boons** page (SkillPage 28, behind **Summoning**), the **Bloodmoon** page (SkillPage 29,
behind **Shape Shifting**), the **Witchwood** page (SkillPage 30, behind **Elemental**) and two
options for the stock Druid, plus free Diablo IV skill modifiers for every active skill of the pages (option `skillModifiers`). `DESIGN.md` has the plan and what was left out.

## 0.9.1 (2026-11-29): modifiers by right-click

No branch nodes on the pages any more: right-click a skill on the tree and its picker opens beside it
(Minor I / Minor II / Major as columns, locked options say why, hover for the text, click to take or
drop). Needs SkillModifiers 0.8.0 and SkillTab4 0.16.0. Witchwood loses its node rows (the page is
the tree again); `branches.txt` names node 0. Alt+click / Alt+Shift / Alt+Ctrl+click still step
through a branch. Harness-clean alone (warnings 337 -> 94: the node cells are gone); **not seen in game**.

## 0.9.0 (2026-11-29): every effect its own

No stock look is left on a visible missile or a state: Seedburst, Leechroot and the Sapling fly and
stand as this mod's own meshes (seed, sprouts, root heart, thorn lash), Rot Burst has its own boil of
rot, and the 13 states that were a tint only (the four spirits' boons, the hexes, Barkskin, Earthen
Hide, Overgrowth, Blood Howl, Pack Hunt, Dire Moon, the rot marks) show their own overlays: the spirit
animal circling the Druid, a bark plate, a stone slab, rot, ash, blood and the blood moon (see **Looks
and icons**). 12 new meshes (18 in all, AssetMerge), 11 new overlays, 5 new drawn textures.
Harness-clean (alone with and without `skillModifiers`, and with Barbarian Spirits, Void Magic, Giant
Raven, SkillModifiers, SkillTabLayout and SkillPageIcons); **not seen in game**.

## 0.8.0 (2026-11-28): Witchwood on the Lord of Hatred path

Harness-clean (alone, with and without `skillModifiers`); **not run in game**.

Every active Witchwood skill now has the full path: **Minor I** (2 options, from 1 point), **Minor
II** (2, from 3 points, after a Minor I pick), **Major** (3, from 6 points, after a Minor II pick): 36
new options beside the 27 old ones (same row names, so picks are kept). The third Majors share one
thread, **rot marks**: Rot Hex, Grave Bloom, Withering Ring, Poppy Mire and Seedburst sow them, an
enemy with 6 bursts in a cloud of rot, and Blight Tide's Harvest of Rot cashes in every mark round
you. `DESIGN_LOH.md` section 7 lists each option and how it is built. Spirit Boons and Bloodmoon
keep their old modifiers for now; the amplifiers are not built.

New requirements for the `skillModifiers` option:
- **SkillModifiers 0.7.2** (branches, effects, the Cast routine, routines of plugins loaded after it).
- **RoutineSlots**: Blight Tide and Seedburst now run skill routine 194 (the plugin's Cast routine,
  the place their effects run). **Without RoutineSlots these two skills do not cast.**
- **Weather 0.3.0+**: the rot marks, the strike curses and the harvest are its Mark (172) and
  Harvest (186) routines; rules go to `global\excel[\base]\d2rloader\weather\rules.txt`. Without
  it those options do nothing.
- **OnHit 0.2.0**: as before, and it now also runs Mark where seeds, the ring, the tide and the
  root's lashes strike (one rule per missile; the rules apply only while the option is on).

Window pictures: `dev\build_branch_windows.py` now writes 6 frames per page (`ws<page>win`, frame 5
= node rows only); the shared `wsmnodes` is gone (in `dev\superseded-0.7`).

## Requirements

- D2RMM, Diablo II: Resurrected 3.x with D2RLoader.
- **SkillTab4** 0.7.0 or later (pages past 26). **SkillTabLayout** last in the list places the tab.
- **SkillLimits** (already installed): with all page mods the new skills' rows are past 511.
- **Bloodmoon** D2RLoader plugin 0.1.0 (`<game>\mods\Bloodmoon`, routines 180 Chain and 181
  Gather) for Blood Howl, Earthen Hide, Lacerate, Spirit Pack and Dire Moon. Without it those five
  do nothing; everything else works.
- For the `skillModifiers` option: the **SkillModifiers** plugin **0.2.0+** (`<game>\mods\SkillModifiers`,
  mode 3 for the on-hit modifiers) with its D2RMM mod 0.1.1, and SkillTab4 **0.11.0+** (page scrolling, keeps
  modifiers out of the +skill scaling; Skill Tab Layout 0.2.0+ draws the page arrows). Without the plugin
  the nodes are ordinary one-point skills that cost a skill point.

- **Sounds**: the SealedAudio package `dev\sealed\sealedaudio-wildspirits.zip` (the SealedAudio D2RLoader
  plugin and this mod's sealed archive). Import it in D2RMM's D2RLoader plugin manager (or drop it into
  D2RMM's `d2rloader` folder) with D2RMM closed. Without it the skills are silent where they have their
  own sound.

- **OnHit** D2RLoader plugin 0.2.0 (`<game>\mods\OnHit`). The hexing missiles use missile hit function 23,
  which the game answers with "stop, no damage": without OnHit, Grave Bloom's seeds, Withering Ring,
  Blight Tide and (with `skillModifiers`) Lacerate and Tectonic Slam deal no damage, and the rings and the
  tide stop at the first enemy. The mod writes one OnHit rule per such missile
  (`global\excel\d2rloader\onhit\hits.txt`, also `base\`): damage, and fly on where the missile should
  reach every enemy (Debilitating Roar's ring: fly on only). A rule is written only for a missile that has
  hit 23 in that install.
- **AssetMerge** D2RLoader plugin (the missile meshes' rows in the HD model index; without it the
  meshes are invisible, the trails still show).
- **Icons**: the Skill Page Icons mod 2.0.0 with the IconSheets plugin (the 30 skills' own icons on the
  Druid's icon sheets; without them the skills show the icons of the stock cells they sit in).

## Install

D2RMM with the game closed: enable **Druid: Wild Spirits** (anywhere before SkillTabLayout), install,
start through D2RLoader. For a first look turn on **Testing: all skills at level 1**. Use a new
Druid: a save holds as many class skills as the tables define.

## Spirit Boons

Four animal spirits give boons: long blessings on yourself (Frozen Armor's routine 18), castable in
town and in Werewolf/Werebear form. **One boon per spirit**: a spirit's boons share a states.txt
`group` (Stag 31, Hawk 32, Wolf 33, Adder 34), and routine 18 removes the group before it applies, so
casting the other Stag boon replaces the first. Boons of different spirits stack. Every value grows
4% per point of Spirit Bond.

| Skill | Spirit | Cell (stock skill) | Lvl | Boon |
|---|---|---|---|---|
| Scything Talons | Hawk | 1,2 (Raven) | 1 | Deadly Strike, Attack Rating |
| Fanged Coil | Adder | 1,3 (Plague Poppy) | 1 | your hits poison (3 s), Open Wounds |
| Gift of the Stag | Stag | 2,1 (Oak Sage) | 6 | max Mana, Mana regeneration |
| Packleader | Wolf | 2,2 (Spirit Wolf) | 6 | Life and Mana after each kill, run speed |
| Obsidian Coil | Adder | 3,3 (Cycle of Life) | 12 | Fire damage, enemy Fire resistance down |
| Bramble Antlers | Stag | 4,1 (Heart of Wolverine) | 18 | damage reduced; melee attackers are gored (magic damage; event attackedinmelee, Shiver Armor's function 3) |
| Bloodscent | Wolf | 4,2 (Fenris) | 18 | Mana steal, attack speed |
| Iron Plumage | Hawk | 5,3 (Vines) | 24 | max Life; each missile that hits you is answered by a feather (event hitbymissile, Chilling Armor's function 1, missile `wsfeather`) |
| Fleetfoot | Stag | 6,1 (Spirit of Barbs) | 30 | run speed, hit recovery, cannot be frozen |
| Spirit Bond | - | 6,2 (Grizzly) | 30 | passive: boons +4% stronger and +1 minute per point; all resistances |

Duration: 5 minutes + 15 s per level + 1 minute per Spirit Bond point. Mana 12-18.

## Bloodmoon

D4's Werewolf and Werebear skills (Blood Howl, Debilitating Roar, Earthen Bulwark, Lacerate, Grizzly
Rage, Pulverize's spikes) for the **stock** Werewolf and Werebear. Season of Blood's feeding is only a
theme: Pack Hunt and Spirit Pack feed the Druid's pack and grow with the Druid's wolf summons.
Wolf skills run down the left column, bear skills down the right, skills of either form in the
middle (Pack Hunt and Spirit Pack also in human form, for a summoner Druid). Form skills have `restrict` 2 and `State1`/`State2` wolf/bear, like Feral Rage and Maul.

The Bloodmoon plugin adds two routines; this mod writes its rules to
`global\excel\d2rloader\bloodmoon\rules.txt` (and `base\...`):
- **180 Chain**: a missile leaps from enemy to enemy (each leap from the enemy just struck).
- **181 Gather**: casts a hidden blessing (routine 18; rows `BM Blood Howl`, `BM Earthen Hide`,
  `BM Dire Moon`, no class) at the skill's level + N per enemy within reach: the more you are
  surrounded, the stronger it is (D4's Fortify / Cornered Beast, done per cast).

| Skill | Cell (stock skill) | Lvl | Form | What it does | Engine pieces |
|---|---|---|---|---|---|
| Blood Howl | 1,1 (Werewolf) | 1 | wolf | heal over 6 s + attack speed; +2 levels per enemy near (max 8); 4 s cooldown | 181 -> 18 |
| Moonblood | 1,2 (Lycanthropy) | 1 | - | passive: deadly strike, open wounds | passive state |
| Earthen Hide | 2,3 (Werebear) | 6 | bear | absorbs physical damage (12 per level) for 20 s; +1 level per enemy near (max 10); 5 s cooldown | 181 -> 18 with Bone Armor's absorb pool (event absorbdamage, function 22) |
| Lacerate | 3,1 (Feral Rage) | 12 | wolf | a slash leaps between 2 + lvl/4 enemies | 180 + missile `bmlacerate` |
| Debilitating Roar | 3,3 (Maul) | 12 | bear | a roar ring; each foe it reaches deals less damage and hits less often | Howl's routine 22 ring with hit 23 -> 30 (instead of terror) |
| Pack Hunt | 4,1 (Rabies) | 18 | any | mark prey for you and your pack: less physical resistance; every blow on it heals the striker, your wolves, bears and other pets too (Summon Spirit Wolf and Fenris raise the heal) | routine 30 + Life Tap's heal event (it heals any attacker) on a mark state |
| Spirit Pack | 4,2 (Fire Claws) | 18 | any | a ghostly wolf of your pack leaps between 3 + lvl/3 enemies; each bite heals you by its damage; +8% damage per level of Summon Spirit Wolf and of Summon Fenris | 180 + missile with hit 31 |
| Dire Moon | 5,2 (Hunger) | 24 | either | 12 s rage: damage, crushing blow, damage reduction; +2 levels per enemy near (max 8); 30 s cooldown | 181 -> 18 |
| Tectonic Slam | 5,3 (Shock Wave) | 24 | bear | a ring of stone spikes that knock back | nova routine 22 + Teeth-based spikes |
| Moonfury | 6,1 (Fury) | 30 | - | passive: attack speed; Lacerate, Spirit Pack and Tectonic Slam +6% damage per point | passive state + synergy |

## Witchwood

The Druid's own Growth & Decay. Season of Witchcraft is only the theme: every skill grows out of a
stock Druid skill (synergies named on its tooltip), can be cast in Werewolf/Werebear form like the
Druid's spirits and vines, and the Growth side blesses the Druid's pack as well as the Druid.

- **Decay** (left column, poison): the rot of Plague Poppy, Rabies and the carrion Vines, as hexes and
  ways to spread them.
- **Growth** (right column): the gifts of Oak Sage, Cycle of Life and Spirit of Barbs. Barkskin and
  Overgrowth use Battle Orders' routine (68): the blessing goes on you and on every party member and
  pet near you (Spirit Wolves, Dire Wolves, the Grizzly, vines, spirits).
- **Witchery** (passive) lengthens hexes and blessings and raises Witchwood damage by 8% per point.

**Hexes** are put on with the curse routine (30) but are copies of the stock Pierce state, not curse
states, so they stack with each other and with the Necromancer's curses. Grave Bloom, Withering Ring
and Blight Tide hex from their missiles: missile hit function 23 runs routine 30 as the missile,
around the enemy it struck. The calcs then run on the missile, which has no skills, so those hexes
take only the skill's own level; their synergies go into the missiles' damage instead.

| Skill | Cell (stock skill) | Lvl | Druid tie-in | What it does | Engine pieces |
|---|---|---|---|---|---|
| Rot Hex | 1,1 (Firestorm) | 1 | rot +8%/lvl of Plague Poppy and of Rabies | hex an area: life drains away, poison resistance down | routine 30, state `wwrot` |
| Grave Bloom | 2,1 (Molten Boulder) | 6 | Cycle of Life +10%/lvl | cast on a corpse: rot seeds burst out and hex what they strike with Rot | routine 63 (Poison Explosion's corpse burst) + seeds with hit 23 -> 30 |
| Barkskin | 2,3 (Arctic Blast) | 6 | Spirit of Barbs +15% thorns/lvl | you and your pets nearby: damage reduced, attackers take damage | routine 68 (Battle Orders'), state `wwbark` |
| Withering Ring | 3,1 (Eruption) | 12 | Rabies +10%/lvl | a ring of motes; each foe touched deals less damage and poisons last longer on it | nova routine 22 + hit 23 -> 30, state `wwwither` |
| Seedburst | 3,3 (Cyclone Armor) | 12 | Plague Poppy +10%/lvl | a poppy seed runs along the ground; thorny sprouts burst up behind it | Vines' movement 26 shedding standing patches (Tornado's movement 27) |
| Leechroot | 4,2 (Twister) | 18 | Cycle of Life +10%/lvl | a planted root turns and lashes on every side; each lash heals you by its damage | Frozen Orb's movement 15, standing, shedding lashes with hit 31 |
| Poppy Mire | 5,1 (Volcano) | 24 | Plague Poppy +10%/lvl | a bed of plague poppies rots the ground into a mire that poisons all in it | routine 28 + a standing movement-27 patch |
| Overgrowth | 5,2 (Tornado) | 24 | Oak Sage +10% healing/lvl, Heart of Wolverine +1% attack speed/lvl | you and your pets nearby regenerate life and attack faster; 2 s cooldown | routine 68, state `wwovergrowth` |
| Blight Tide | 6,1 (Armageddon) | 30 | Vines and Plague Poppy +6%/lvl each | a slow tide rolls out, leaves rotting pools and hexes what it rolls over with Rot | Molten Boulder's movement 6 (a pool on every tile) + hit 23 -> 30 |
| Witchery | 6,2 (Hurricane) | 30 | - | passive: hexes and blessings last longer, Witchwood damage +8%/lvl, enemy poison resistance down, life regeneration | passive state |

## Skill modifiers (option `skillModifiers`)

**0.7.0 (2026-11-28): Lord of Hatred branches.** The modifiers now come from the toolkit's shared
`ModifierSets.js` block (pasted by `ModifierSets.py`; plan in `<game>\mods\SkillModifiers\LOH_PLAN.md`)
and need the SkillModifiers plugin **0.7.0**. Per active skill a path of branches, as in Diablo IV's
tree: **Minor I** (from 1 point; today: the old Enhanced) -> **Minor II** (none yet) -> **Major** (from 6
points, after a Minor I pick; today: the old two choices). One pick from each; dropping an earlier pick
drops the later ones. Each branch is **one node** under the tree (one row per skill, all three pages
now scroll down); clicking it switches its option, Alt+click / Alt+Shift+click the skill do the same.
The options themselves are hidden classless rows (`wsm <key> e|a|b`, so characters keep their picks;
Enhanced is no longer automatic: pick it). Window pictures `ws28win` / `ws29win` / `ws30win` (scrolled
1-5 rows) and `wsmnodes` (node rows only) from `devuild_branch_windows.py` (draws each row's path);
`wsmgrid`, `wswwin` and `build_witch_windows.py` are in `dev\superseded-0.6\`. Harness-clean; not in game.

**0.6.1 (2026-11-27):** Witchwood's nodes moved **under the tree** (rows 7-15, one row per skill in tree
order: Rot Hex, Grave Bloom, Barkskin, Withering Ring, Seedburst, Leechroot, Poppy Mire, Overgrowth,
Blight Tide; Enhanced in column 1, the two choices in 2 and 3), so the page scrolls down like Diablo
IV's tree instead of sideways (TREES.witch `modLayout: 'rows'`). Windows scrolled 1-5 rows show
`wswwin` (frames only where skills are, the arrows in view; `devuild_witch_windows.py`), from 6
rows on the all-framed `wsmgrid`. Spirit Boons and Bloodmoon keep the nodes to the right.
Bloodmoon's Dire Moon now takes Hunger's stock cell (row 5, column 2) even when Reimagined moves
Hunger to row 6: the class picture the game ends up with frames the stock cells (shared
`placeOnTree` from the toolkit's TreePlacement.js).

Diablo IV's skill upgrades, through the **SkillModifiers** plugin (0.2.0+). Each of the 26 active
skills of the three pages (passives get none) has:
- an automatic **Enhanced** modifier, on while the skill has **5 hard points**;
- a **choice** between two modifiers (group 1, one at a time, from the first point).

Modifiers are free: they cost no skill points, you switch them any time (Alt+click the skill, or
click its node), and they never count as skills for +skills or SkillTab4's +skill scaling. Each one
is a hidden Druid skill (`wsm <key> e/a/b`, maxlvl 1) shown as a node with the skill's icon on the
skill's own page, **in the skill's row, to the right of the tree**: a skill in tree column 1 has its
nodes in columns 4-6, column 2 in 7-9, column 3 in 10-12 (Enhanced first). Scroll the page right to
see them (SkillTab4 0.11.0+, page arrows from Skill Tab Layout 0.2.0+); no extra pages are used.
The scrolled windows show `wsmgrid` (`modart\`, drawn with the toolkit's `SkillTreeArt.py` from
`dev\wsmgrid.json`): the Druid picture with all 18 cells framed and no arrows, as layout widgets
`PageArt_1_0` .. `PageArt_9_0` of each Tab28-30. Rows are appended to
`global\excel[\base]\d2rloader\skillmodifiers\modifiers.txt` (row numbers of that folder's
skills.txt), as other mods' rows are: 78 per folder (63 mode 0, 6 mode 2, 9 mode 3).

How a modifier changes its skill (comment above `MOD_SETS` in mod.js; M = `skill('<modifier>'.blvl)`):
- **calc**: the skill's own calcs read M: damage synergy, duration, radius, ring speed, the stats of
  a boon, blessing or hex cast from the Druid. Blood Howl, Earthen Hide and Dire Moon change the
  hidden blessings Gather casts (`BM Blood Howl` ...), which also run from the Druid.
- **stats**: stats added to the skill's boon, blessing or hex, worth 0 while the modifier is off.
- **hit (mode 3)**: what the skill's missiles do where they strike (hit 23 -> curse routine 30). That
  routine runs with the missile as the unit, so M is always 0 there; while the modifier is on the
  plugin runs it with the row `wsm <key> <a|b> hit` instead, a copy of the skill (its own hex kept)
  plus the modifier's plain change. Grave Bloom, Withering Ring, Blight Tide and Debilitating Roar
  already hex this way; Lacerate (`bmlacerate`) and Tectonic Slam (`bmspike`) get hit 23 -> 30 on
  their missiles, with a harmless 1-frame state `wsmhexnone` while no hit modifier is on.
- **buff / curse / ring (mode 2)**: the hidden row `wsm <key> <a|b> do` runs after the skill's own
  server routine, with the skill's level: a buff on you (18), a curse around the target (30) or a
  ring of missiles (22) that deal the skill's damage (`ClientSend` 1). Not on Blight Tide and
  Seedburst (missile-only skills, no server routine) nor on the Bloodmoon routines 180/181 (another
  plugin's: if Bloodmoon loads after SkillModifiers those entries stay unwrapped). Enhanced is
  never mode 2 or 3: the plugin runs the first active one per skill.

| Skill | Enhanced (5 points) | Choice A | Choice B |
|---|---|---|---|
| Scything Talons | **Enhanced Scything Talons**: +5% deadly strike. | **Stooping Strike** (stats): The boon also gives 5% crushing blow (+1% per 2 levels, at most 20%). | **Gapfinder Talons** (stats): While the boon lasts your attacks ignore the defense of the target. |
| Fanged Coil | **Enhanced Fanged Coil**: The poison of your hits deals 30% more damage. | **Paralytic Fangs** (stats): Your hits also slow the target by 10% (+1% per 2 levels, at most 25%). | **Viper Gland** (stats): Enemy poison resistance -5% (-1% per level, at most -25%) while the boon lasts. |
| Gift of the Stag | **Enhanced Gift of the Stag**: +5% maximum mana. | **Stillwater Gift** (stats): 10% of damage taken comes back as mana (+1% per 2 levels, at most 25%). | **Stagheart Focus** (stats): The boon also gives +10% faster cast rate (+1% per 2 levels, at most 25%). |
| Packleader | **Enhanced Packleader**: +3 life after each kill. | **Pack Stride** (stats): The boon also gives +15% run/walk speed and +15% faster hit recovery. | **Gorge on the Fallen** (calc): Twice the life and mana after each kill. |
| Obsidian Coil | **Enhanced Obsidian Coil**: +10% fire damage. | **Molten Scales** (stats): The boon also absorbs 5% of fire damage taken (+1% per 2 levels, at most 20%). | **Obsidian Fangs** (stats): Your hits add 4-8 fire damage (+3 per level) while the boon lasts. |
| Bramble Antlers | **Enhanced Bramble Antlers**: The antlers gore for 30% more damage. | **Thicket Crown** (stats): Physical damage taken is reduced by 3 (+1 per level) as well. | **Rampart of Antlers** (stats): The boon also gives +30% defense (+5% per level). |
| Bloodscent | **Enhanced Bloodscent**: +2% mana stolen per hit. | **Bloodtrail** (stats): The boon also steals 3% life per hit (+1% per 3 levels, at most 10%). | **Feral Scent** (stats): The boon also gives +10% damage (+2% per level, at most 50%). |
| Iron Plumage | **Enhanced Iron Plumage**: The feathers deal 30% more damage. | **Plumed Bulwark** (stats): The boon also gives +50 defense against missiles (+20 per level). | **Molting Burst** (ring (22)): Casting sheds a ring of iron feathers that strike all around you with the damage of the feathers. |
| Fleetfoot | **Enhanced Fleetfoot**: +10% run/walk speed. | **Cleansing Gallop** (stats): Poison on you lasts 25% shorter (+2% per level, at most 75%). | **Tireless Hart** (stats): Stamina drains 50% slower and refills 50% faster. |
| Rot Hex | **Enhanced Rot Hex**: Rot drains 30% more life. | **Creeping Rot** (calc): The hex lasts twice as long. | **Mirebound Hex** (calc): Hexed enemies are slowed by 15% (+1% per level, at most 40%). |
| Grave Bloom | **Enhanced Grave Bloom**: +30% damage. | **Rotting Harvest** (hit (mode 3)): The rot of the seeds drains twice as much life. | **Wilting Spores** (hit (mode 3)): Enemies the seeds hex also deal 15% less damage (+1% per level, at most 40%). |
| Withering Ring | **Enhanced Withering Ring**: +30% damage. | **Choking Ring** (hit (mode 3)): Withered enemies are also slowed by 20% (+1% per level, at most 50%). | **Spreading Blight** (calc): The ring races out 50% faster and reaches 50% farther. |
| Poppy Mire | **Enhanced Poppy Mire**: +30% damage. | **Poppy Stupor** (curse (30)): Enemies near the mire are slowed by 20% (+1% per level, at most 50%) and attack 20% slower for 4 s. | **Stagnant Mire** (calc): Its poison lasts twice as long. |
| Blight Tide | **Enhanced Blight Tide**: +30% damage. | **Black Tide** (hit (mode 3)): The rot of the tide drains twice as much life. | **Fetid Undertow** (hit (mode 3)): Enemies the tide hexes are also slowed by 25% (+1% per level, at most 50%). |
| Barkskin | **Enhanced Barkskin**: +5% damage reduced. | **Ironbark** (stats): The bark also reduces magic damage taken by 3 (+1 per level). | **Mossheart Bark** (stats): You and your pack also heal 3 life per second (+1 per level). |
| Seedburst | **Enhanced Seedburst**: +30% damage. | **Strength of the Grove** (calc): +1% damage per 2 Strength (at most 75%). | **Poppy Seedbed** (calc): Plague Poppy raises its damage by another 10% per level. |
| Leechroot | **Enhanced Leechroot**: +30% damage. | **Grasping Roots** (curse (30)): Enemies near the root are slowed by 25% (+1% per level, at most 50%) for 3 s. | **Heartwood Ward** (buff (18)): Planting the root reduces the damage you take by 10% (+1% per 2 levels, at most 25%) for 4 s. |
| Overgrowth | **Enhanced Overgrowth**: The blessing lasts 50% longer. | **Verdant Surge** (stats): You and your pack also deal 10% more damage (+2% per level, at most 40%). | **Rampant Growth** (stats): You and your pack also get +5% maximum life (+1% per level, at most 25%). |
| Blood Howl | **Enhanced Blood Howl**: The howl lasts 2 seconds longer. | **Howl of the Hunt** (stats): The howl also gives +10% damage (+2% per level, at most 50%). | **Bloodsoaked Howl** (stats): The howl also steals 3% life per hit (+1% per 3 levels, at most 12%). |
| Earthen Hide | **Enhanced Earthen Hide**: The hide absorbs 25% more damage. | **Mountain Hide** (calc): The hide lasts twice as long. | **Bristling Hide** (stats): Melee attackers take 5 damage (+3 per level) while the hide lasts. |
| Lacerate | **Enhanced Lacerate**: +30% damage. | **Hemorrhaging Slash** (hit (mode 3)): Slashed enemies bleed 4 life per second (+2 per level) for 3 s. | **Crippling Slash** (hit (mode 3)): Slashed enemies are slowed by 20% (+1% per level, at most 50%) for 3 s. |
| Debilitating Roar | **Enhanced Debilitating Roar**: The roar races out 50% faster and reaches 50% farther. | **Cowering Roar** (hit (mode 3)): Roared enemies are also slowed by 25% (+1% per level, at most 50%). | **Ursine Defiance** (buff (18)): After the roar you take 10% less damage (+1% per 2 levels, at most 25%) for 4 s. |
| Pack Hunt | **Enhanced Pack Hunt**: The mark lasts 4 seconds longer. | **Hamstrung Prey** (calc): Marked prey is slowed by 20% (+1% per level, at most 50%). | **Driven Herd** (calc): The mark falls on every enemy within 3 yards of the prey. |
| Spirit Pack | **Enhanced Spirit Pack**: +30% damage. | **Grizzly Kin** (calc): The great bear joins the pack: Summon Grizzly raises its damage by 8% per level. | **Starving Pack** (calc): +3% damage per 10% of life you are missing (at most 30%). |
| Dire Moon | **Enhanced Dire Moon**: The rage lasts 4 seconds longer. | **Moonbound Fury** (stats): The rage also gives +20% attack speed (+1% per level, at most 40%). | **Crimson Eclipse** (calc): Twice the crushing blow while the rage lasts. |
| Tectonic Slam | **Enhanced Tectonic Slam**: +30% damage. | **Shattered Ground** (hit (mode 3)): Enemies the spikes strike lose 10% physical resistance (+1% per 2 levels, at most 25%) for 3 s. | **Rolling Tremor** (ring (22)): A second, slower ring of stone spikes follows the first. |

### In-game checklist (skill modifiers)

1. D2RMM: enable the SkillModifiers plugin 0.2.0 and SkillTab4 0.11.0+, tick this mod and Skill
   Modifiers, keep Skill Tab Layout last, install. `d2rloader.log`: `skillmodifiers: N classic and
   M RotW modifier rows` with 78 rows from this mod in each (plus the other mods' rows).
2. New Druid, each new page: a right arrow shows; scrolling right brings each active skill's three
   nodes into its row, with its icon, on the framed grid picture; tooltips read "<skill>
   modifier, free". Clicking and the level numbers work on the scrolled nodes.
3. Put a skill at 5 hard points: its Enhanced node lights up by itself (e.g. Fleetfoot's run speed
   +10%); Ctrl+click it back to 4: the modifier goes out. Unspent points never change.
4. Choices: Alt+click a skill cycles none / A / B; clicking a node takes or drops it; the overlay box
   lists them.
5. Calcs: a boon cast with the modifier on has the new stats (character screen: Feral Scent's damage,
   Plumed Bulwark's defense); Creeping Rot lasts twice as long; Spreading Blight and Enhanced
   Debilitating Roar travel farther; Mountain Hide and the Blood Howl / Dire Moon modifiers through
   Gather.
6. Hits (mode 3): Hemorrhaging Slash / Crippling Slash on Lacerate's slashes, Shattered Ground on
   the spikes, Rotting Harvest / Black Tide drain twice, Wilting Spores / Choking Ring / Fetid
   Undertow / Cowering Roar add their slow or weakness; with the modifier off the plain hex only.
7. Variants (mode 2), seen on the client: Molting Burst's feather ring, Rolling Tremor's second
   ring, Poppy Stupor and Grasping Roots slowing around the target, Heartwood Ward and Ursine
   Defiance as a buff on you.
8. Save, exit, reload: points and modifiers stay. Akara respec: points back = hard points of the
   real skills only; the modifiers are gone.

## Looks and icons

**Missile meshes** (`dev\build_meshes.py`, 0.6.0): the six projectiles fly as this mod's own 3D models,
not as stock projectiles with new textures. Every shape is built in the script from numbers and every
texture is painted there (light baked in: the layer is unlit). Each model is written with the toolkit's
Granny writer on a stock one-mesh vfx model as the file-format template (no stock geometry kept) and read
back with both Granny readers; `dev\meshes\preview\` has stills of each, as a model and as the game draws
it in flight.

| Mesh | Missiles | Drawn size (game units; the stock arrow is 4.3 long) |
|---|---|---|
| `ws_feather` | Iron Plumage, its Molting Burst ring (modifier) | an iron hawk feather, 3.0 long |
| `ws_seedpod` | Grave Bloom's seeds | a thorny rot seed with a split husk, 2.8 long |
| `ws_claws` | Lacerate | three curved blood-red claw blades, 3.0 long, 1.7 across |
| `ws_spiritwolf` | Spirit Pack | a pale spirit wolf's head, ears back, jaw open, mane wisps, 2.9 long, 2.0 tall |
| `ws_spike` | Tectonic Slam, its Rolling Tremor ring (modifier) | a jagged cracked stone spike, 3.75 long |
| `ws_blightball` | Blight Tide | a lumpy blistered ball of rot, 2.7 across |
| `ws_seed` (0.9.0) | Seedburst's seed (`wwseed`) | an acorn bursting open, a shoot and two leaves out of its tip, 2.8 long |
| `ws_sprouts` (0.9.0) | Seedburst's sprouts (`wwsprout`, they stand) | five thorny leafed shoots out of a mound, 1.75 across, 1.7 tall |
| `ws_rootheart` (0.9.0) | Leechroot (`wwleechroot`, it stands) | a gnarled root knot, blood-red glowing heartwood, seven roots, 3.2 across |
| `ws_rootheart_s` (0.9.0) | Leechroot's Sapling (`wwsaproot`) | the same at 0.65 |
| `ws_thornlash` (0.9.0) | Leechroot's lashes (`wwleechlash`) | a writhing thorn tendril, a crimson barb at the tip, 3.0 long |
| `ws_thornlash_s` (0.9.0) | the Sapling's lashes (`wwsaplash`) | the same at 0.7 |

They fly on the guided arrow's mesh layer (`safe_arrow` #3, as Giant Raven's ravens and feathers and Knife
Arts' knives do): the arrow model and its picture are swapped for the mesh and its albedo, the arrow's
trail, light and glow take the look's colour, and (all but the feather) the arrow's glowing cone is
hidden. The models reach the game's HD model index through the **AssetMerge** D2RLoader plugin
(`model_index.json` -> `python AssetMerge.py models --mod <this folder>` -> the `<assetmerge:models>` block,
written at install by `assetMergeWrite`); without it the meshes are not drawn.

**Drawn effects** (`dev\build_effects.py`, on the toolkit's `EffectLooks` builder) for what is not a
projectile: every texture drawn in the script and put into a stock effect, which the install gives each
missile as its own HD definition (`ws_fx_<missile>.json`, from the `AUTHORED` manifest and `MISSILE_LOOKS`).

| Look | Missiles | Source effect | Drawn |
|---|---|---|---|
| withermote | Withering Ring (`wwwithermote`) | poison nova | ash and cracked flakes, ash ramp |
| mire | Poppy Mire (`wwmire`) | poison sparks | a bed of poppies, crimson tint |
| rotpool | Blight Tide's pools (`wwrotpool`) | poison sparks | rot bubbles, olive tint |
| roar | Debilitating Roar (`bmroar`) | the Barbarian yell's shockwave | a ring of flung earth and stones, earth ramp |
| rotburst (0.9.0) | Rot Burst at 6 rot marks (`wsrotburst`; showed Poppy Mire's poppies before) | poison sparks | a boil of rot bursting, rot tint |

**State overlays** (0.9.0; mod.js `OVERLAYS`): the boons, hexes and blessings were a tint only; each
now shows its own overlay. A new overlay is a renamed copy of a game overlay's row in `overlay.txt`
and an HD definition `hd\overlays\common\<name>.json` drawing the authored look (as Barbarian Spirits'
and Void Magic's); the legacy picture stays the template's. The spirit shapes and plates are meshes from
`dev\build_meshes.py` in the armour shrine overlay's shield layer (#5, drawn at model size, lit; both
its renderers, the lit mesh and the glow shell, draw the new mesh), its glows retinted.

| Overlay | States | Template | Look |
|---|---|---|---|
| `wsstagfx` | the Stag's boons (Gift of the Stag, Bramble Antlers, Fleetfoot) | shrine_armor | `ws_stagspirit`: a stag's head with spreading antlers, gold |
| `wshawkfx` | the Hawk's boons (Scything Talons, Iron Plumage) | shrine_armor | `ws_hawkspirit`: a hawk, wings spread, silver-blue |
| `wswolffx` | the Wolf's boons (Packleader, Bloodscent) | shrine_armor | `ws_wolfspirit`: a wolf's head, ears up, eyes alight, pale blue |
| `wsadderfx` | the Adder's boons (Fanged Coil, Obsidian Coil) | shrine_armor | `ws_adderspirit`: an adder coiled to strike, fangs bared, venom green |
| `wsbarkfx` | Barkskin (`wwbark`) | shrine_armor | `ws_barkplate`: a ridged bark plate with a knot and moss |
| `wshidefx` | Earthen Hide (`bmearthenhide`; Bone Armor's back bones are gone too) | shrine_armor | `ws_stoneplate`: a stone slab with glowing amber seams |
| `wsrotfx` | Rot Hex (`wwrot`), the rot marks (`wsrotmark`) | rabiesplague | Rabies' disc as bubbling rot, rot ramp |
| `wswitherfx` | Withering Ring (`wwwither`), Debilitating Roar (`bmroar`) | cursedecrepify | ash and withered flakes, ash ramp |
| `wsbloodfx` | Blood Howl (`bmbloodhowl`), Pack Hunt (`bmhunt`) | heart_of_wolverine | raked bands of blood, blood ramp |
| `wsmoonfx` | Dire Moon (`bmdiremoon`) | bloodlust_state | a blood-moon ring with three chasing crescents |
| `wsgrowthfx` | Overgrowth (`wwovergrowth`) | oak_sage | leaves bursting outward, growth ramp |

Where a rule folder has no `overlay.txt` beside its `states.txt`, those states show no overlay (never a
name the game lacks). The modifiers' own variant/mark states keep their tints.

Rerun `python dev\build_meshes.py`, then `python dev\build_effects.py` (it rewrites the `AUTHORED`
block) and `python AssetMerge.py models --mod <this folder>` after a change.

**Icons**: the Skill Page Icons mod 2.0.0 with the IconSheets plugin (the 30 skills' own icons on the
  Druid's icon sheets; without them the skills show the icons of the stock cells they sit in).

## Install

D2RMM with the game closed: enable **Druid: Wild Spirits** (anywhere before SkillTabLayout), install,
start through D2RLoader. For a first look turn on **Testing: all skills at level 1**. Use a new
Druid: a save holds as many class skills as the tables define.

## Spirit Boons

Four animal spirits give boons: long blessings on yourself (Frozen Armor's routine 18), castable in
town and in Werewolf/Werebear form. **One boon per spirit**: a spirit's boons share a states.txt
`group` (Stag 31, Hawk 32, Wolf 33, Adder 34), and routine 18 removes the group before it applies, so
casting the other Stag boon replaces the first. Boons of different spirits stack. Every value grows
4% per point of Spirit Bond.

| Skill | Spirit | Cell (stock skill) | Lvl | Boon |
|---|---|---|---|---|
| Scything Talons | Hawk | 1,2 (Raven) | 1 | Deadly Strike, Attack Rating |
| Fanged Coil | Adder | 1,3 (Plague Poppy) | 1 | your hits poison (3 s), Open Wounds |
| Gift of the Stag | Stag | 2,1 (Oak Sage) | 6 | max Mana, Mana regeneration |
| Packleader | Wolf | 2,2 (Spirit Wolf) | 6 | Life and Mana after each kill, run speed |
| Obsidian Coil | Adder | 3,3 (Cycle of Life) | 12 | Fire damage, enemy Fire resistance down |
| Bramble Antlers | Stag | 4,1 (Heart of Wolverine) | 18 | damage reduced; melee attackers are gored (magic damage; event attackedinmelee, Shiver Armor's function 3) |
| Bloodscent | Wolf | 4,2 (Fenris) | 18 | Mana steal, attack speed |
| Iron Plumage | Hawk | 5,3 (Vines) | 24 | max Life; each missile that hits you is answered by a feather (event hitbymissile, Chilling Armor's function 1, missile `wsfeather`) |
| Fleetfoot | Stag | 6,1 (Spirit of Barbs) | 30 | run speed, hit recovery, cannot be frozen |
| Spirit Bond | - | 6,2 (Grizzly) | 30 | passive: boons +4% stronger and +1 minute per point; all resistances |

Duration: 5 minutes + 15 s per level + 1 minute per Spirit Bond point. Mana 12-18.

## Bloodmoon

D4's Werewolf and Werebear skills (Blood Howl, Debilitating Roar, Earthen Bulwark, Lacerate, Grizzly
Rage, Pulverize's spikes) for the **stock** Werewolf and Werebear. Season of Blood's feeding is only a
theme: Pack Hunt and Spirit Pack feed the Druid's pack and grow with the Druid's wolf summons.
Wolf skills run down the left column, bear skills down the right, skills of either form in the
middle (Pack Hunt and Spirit Pack also in human form, for a summoner Druid). Form skills have `restrict` 2 and `State1`/`State2` wolf/bear, like Feral Rage and Maul.

The Bloodmoon plugin adds two routines; this mod writes its rules to
`global\excel\d2rloader\bloodmoon\rules.txt` (and `base\...`):
- **180 Chain**: a missile leaps from enemy to enemy (each leap from the enemy just struck).
- **181 Gather**: casts a hidden blessing (routine 18; rows `BM Blood Howl`, `BM Earthen Hide`,
  `BM Dire Moon`, no class) at the skill's level + N per enemy within reach: the more you are
  surrounded, the stronger it is (D4's Fortify / Cornered Beast, done per cast).

| Skill | Cell (stock skill) | Lvl | Form | What it does | Engine pieces |
|---|---|---|---|---|---|
| Blood Howl | 1,1 (Werewolf) | 1 | wolf | heal over 6 s + attack speed; +2 levels per enemy near (max 8); 4 s cooldown | 181 -> 18 |
| Moonblood | 1,2 (Lycanthropy) | 1 | - | passive: deadly strike, open wounds | passive state |
| Earthen Hide | 2,3 (Werebear) | 6 | bear | absorbs physical damage (12 per level) for 20 s; +1 level per enemy near (max 10); 5 s cooldown | 181 -> 18 with Bone Armor's absorb pool (event absorbdamage, function 22) |
| Lacerate | 3,1 (Feral Rage) | 12 | wolf | a slash leaps between 2 + lvl/4 enemies | 180 + missile `bmlacerate` |
| Debilitating Roar | 3,3 (Maul) | 12 | bear | a roar ring; each foe it reaches deals less damage and hits less often | Howl's routine 22 ring with hit 23 -> 30 (instead of terror) |
| Pack Hunt | 4,1 (Rabies) | 18 | any | mark prey for you and your pack: less physical resistance; every blow on it heals the striker, your wolves, bears and other pets too (Summon Spirit Wolf and Fenris raise the heal) | routine 30 + Life Tap's heal event (it heals any attacker) on a mark state |
| Spirit Pack | 4,2 (Fire Claws) | 18 | any | a ghostly wolf of your pack leaps between 3 + lvl/3 enemies; each bite heals you by its damage; +8% damage per level of Summon Spirit Wolf and of Summon Fenris | 180 + missile with hit 31 |
| Dire Moon | 5,2 (Hunger) | 24 | either | 12 s rage: damage, crushing blow, damage reduction; +2 levels per enemy near (max 8); 30 s cooldown | 181 -> 18 |
| Tectonic Slam | 5,3 (Shock Wave) | 24 | bear | a ring of stone spikes that knock back | nova routine 22 + Teeth-based spikes |
| Moonfury | 6,1 (Fury) | 30 | - | passive: attack speed; Lacerate, Spirit Pack and Tectonic Slam +6% damage per point | passive state + synergy |

## Witchwood

The Druid's own Growth & Decay. Season of Witchcraft is only the theme: every skill grows out of a
stock Druid skill (synergies named on its tooltip), can be cast in Werewolf/Werebear form like the
Druid's spirits and vines, and the Growth side blesses the Druid's pack as well as the Druid.

- **Decay** (left column, poison): the rot of Plague Poppy, Rabies and the carrion Vines, as hexes and
  ways to spread them.
- **Growth** (right column): the gifts of Oak Sage, Cycle of Life and Spirit of Barbs. Barkskin and
  Overgrowth use Battle Orders' routine (68): the blessing goes on you and on every party member and
  pet near you (Spirit Wolves, Dire Wolves, the Grizzly, vines, spirits).
- **Witchery** (passive) lengthens hexes and blessings and raises Witchwood damage by 8% per point.

**Hexes** are put on with the curse routine (30) but are copies of the stock Pierce state, not curse
states, so they stack with each other and with the Necromancer's curses. Grave Bloom, Withering Ring
and Blight Tide hex from their missiles: missile hit function 23 runs routine 30 as the missile,
around the enemy it struck. The calcs then run on the missile, which has no skills, so those hexes
take only the skill's own level; their synergies go into the missiles' damage instead.

| Skill | Cell (stock skill) | Lvl | Druid tie-in | What it does | Engine pieces |
|---|---|---|---|---|---|
| Rot Hex | 1,1 (Firestorm) | 1 | rot +8%/lvl of Plague Poppy and of Rabies | hex an area: life drains away, poison resistance down | routine 30, state `wwrot` |
| Grave Bloom | 2,1 (Molten Boulder) | 6 | Cycle of Life +10%/lvl | cast on a corpse: rot seeds burst out and hex what they strike with Rot | routine 63 (Poison Explosion's corpse burst) + seeds with hit 23 -> 30 |
| Barkskin | 2,3 (Arctic Blast) | 6 | Spirit of Barbs +15% thorns/lvl | you and your pets nearby: damage reduced, attackers take damage | routine 68 (Battle Orders'), state `wwbark` |
| Withering Ring | 3,1 (Eruption) | 12 | Rabies +10%/lvl | a ring of motes; each foe touched deals less damage and poisons last longer on it | nova routine 22 + hit 23 -> 30, state `wwwither` |
| Seedburst | 3,3 (Cyclone Armor) | 12 | Plague Poppy +10%/lvl | a poppy seed runs along the ground; thorny sprouts burst up behind it | Vines' movement 26 shedding standing patches (Tornado's movement 27) |
| Leechroot | 4,2 (Twister) | 18 | Cycle of Life +10%/lvl | a planted root turns and lashes on every side; each lash heals you by its damage | Frozen Orb's movement 15, standing, shedding lashes with hit 31 |
| Poppy Mire | 5,1 (Volcano) | 24 | Plague Poppy +10%/lvl | a bed of plague poppies rots the ground into a mire that poisons all in it | routine 28 + a standing movement-27 patch |
| Overgrowth | 5,2 (Tornado) | 24 | Oak Sage +10% healing/lvl, Heart of Wolverine +1% attack speed/lvl | you and your pets nearby regenerate life and attack faster; 2 s cooldown | routine 68, state `wwovergrowth` |
| Blight Tide | 6,1 (Armageddon) | 30 | Vines and Plague Poppy +6%/lvl each | a slow tide rolls out, leaves rotting pools and hexes what it rolls over with Rot | Molten Boulder's movement 6 (a pool on every tile) + hit 23 -> 30 |
| Witchery | 6,2 (Hurricane) | 30 | - | passive: hexes and blessings last longer, Witchwood damage +8%/lvl, enemy poison resistance down, life regeneration | passive state |

## Skill modifiers (option `skillModifiers`)

Diablo IV's skill upgrades, through the **SkillModifiers** plugin (0.2.0+). Each of the 26 active
skills of the three pages (passives get none) has:
- an automatic **Enhanced** modifier, on while the skill has **5 hard points**;
- a **choice** between two modifiers (group 1, one at a time, from the first point).

Modifiers are free: they cost no skill points, you switch them any time (Alt+click the skill, or
click its node), and they never count as skills for +skills or SkillTab4's +skill scaling. Each one
is a hidden Druid skill (`wsm <key> e/a/b`, maxlvl 1) shown as a node with the skill's icon on the
skill's own page, **in the skill's row, to the right of the tree**: a skill in tree column 1 has its
nodes in columns 4-6, column 2 in 7-9, column 3 in 10-12 (Enhanced first). Scroll the page right to
see them (SkillTab4 0.11.0+, page arrows from Skill Tab Layout 0.2.0+); no extra pages are used.
The scrolled windows show `wsmgrid` (`modart\`, drawn with the toolkit's `SkillTreeArt.py` from
`dev\wsmgrid.json`): the Druid picture with all 18 cells framed and no arrows, as layout widgets
`PageArt_1_0` .. `PageArt_9_0` of each Tab28-30. Rows are appended to
`global\excel[\base]\d2rloader\skillmodifiers\modifiers.txt` (row numbers of that folder's
skills.txt), as other mods' rows are: 78 per folder (63 mode 0, 6 mode 2, 9 mode 3).

How a modifier changes its skill (comment above `MOD_SETS` in mod.js; M = `skill('<modifier>'.blvl)`):
- **calc**: the skill's own calcs read M: damage synergy, duration, radius, ring speed, the stats of
  a boon, blessing or hex cast from the Druid. Blood Howl, Earthen Hide and Dire Moon change the
  hidden blessings Gather casts (`BM Blood Howl` ...), which also run from the Druid.
- **stats**: stats added to the skill's boon, blessing or hex, worth 0 while the modifier is off.
- **hit (mode 3)**: what the skill's missiles do where they strike (hit 23 -> curse routine 30). That
  routine runs with the missile as the unit, so M is always 0 there; while the modifier is on the
  plugin runs it with the row `wsm <key> <a|b> hit` instead, a copy of the skill (its own hex kept)
  plus the modifier's plain change. Grave Bloom, Withering Ring, Blight Tide and Debilitating Roar
  already hex this way; Lacerate (`bmlacerate`) and Tectonic Slam (`bmspike`) get hit 23 -> 30 on
  their missiles, with a harmless 1-frame state `wsmhexnone` while no hit modifier is on.
- **buff / curse / ring (mode 2)**: the hidden row `wsm <key> <a|b> do` runs after the skill's own
  server routine, with the skill's level: a buff on you (18), a curse around the target (30) or a
  ring of missiles (22) that deal the skill's damage (`ClientSend` 1). Not on Blight Tide and
  Seedburst (missile-only skills, no server routine) nor on the Bloodmoon routines 180/181 (another
  plugin's: if Bloodmoon loads after SkillModifiers those entries stay unwrapped). Enhanced is
  never mode 2 or 3: the plugin runs the first active one per skill.

| Skill | Enhanced (5 points) | Choice A | Choice B |
|---|---|---|---|
| Scything Talons | **Enhanced Scything Talons**: +5% deadly strike. | **Stooping Strike** (stats): The boon also gives 5% crushing blow (+1% per 2 levels, at most 20%). | **Gapfinder Talons** (stats): While the boon lasts your attacks ignore the defense of the target. |
| Fanged Coil | **Enhanced Fanged Coil**: The poison of your hits deals 30% more damage. | **Paralytic Fangs** (stats): Your hits also slow the target by 10% (+1% per 2 levels, at most 25%). | **Viper Gland** (stats): Enemy poison resistance -5% (-1% per level, at most -25%) while the boon lasts. |
| Gift of the Stag | **Enhanced Gift of the Stag**: +5% maximum mana. | **Stillwater Gift** (stats): 10% of damage taken comes back as mana (+1% per 2 levels, at most 25%). | **Stagheart Focus** (stats): The boon also gives +10% faster cast rate (+1% per 2 levels, at most 25%). |
| Packleader | **Enhanced Packleader**: +3 life after each kill. | **Pack Stride** (stats): The boon also gives +15% run/walk speed and +15% faster hit recovery. | **Gorge on the Fallen** (calc): Twice the life and mana after each kill. |
| Obsidian Coil | **Enhanced Obsidian Coil**: +10% fire damage. | **Molten Scales** (stats): The boon also absorbs 5% of fire damage taken (+1% per 2 levels, at most 20%). | **Obsidian Fangs** (stats): Your hits add 4-8 fire damage (+3 per level) while the boon lasts. |
| Bramble Antlers | **Enhanced Bramble Antlers**: The antlers gore for 30% more damage. | **Thicket Crown** (stats): Physical damage taken is reduced by 3 (+1 per level) as well. | **Rampart of Antlers** (stats): The boon also gives +30% defense (+5% per level). |
| Bloodscent | **Enhanced Bloodscent**: +2% mana stolen per hit. | **Bloodtrail** (stats): The boon also steals 3% life per hit (+1% per 3 levels, at most 10%). | **Feral Scent** (stats): The boon also gives +10% damage (+2% per level, at most 50%). |
| Iron Plumage | **Enhanced Iron Plumage**: The feathers deal 30% more damage. | **Plumed Bulwark** (stats): The boon also gives +50 defense against missiles (+20 per level). | **Molting Burst** (ring (22)): Casting sheds a ring of iron feathers that strike all around you with the damage of the feathers. |
| Fleetfoot | **Enhanced Fleetfoot**: +10% run/walk speed. | **Cleansing Gallop** (stats): Poison on you lasts 25% shorter (+2% per level, at most 75%). | **Tireless Hart** (stats): Stamina drains 50% slower and refills 50% faster. |
| Rot Hex | **Enhanced Rot Hex**: Rot drains 30% more life. | **Creeping Rot** (calc): The hex lasts twice as long. | **Mirebound Hex** (calc): Hexed enemies are slowed by 15% (+1% per level, at most 40%). |
| Grave Bloom | **Enhanced Grave Bloom**: +30% damage. | **Rotting Harvest** (hit (mode 3)): The rot of the seeds drains twice as much life. | **Wilting Spores** (hit (mode 3)): Enemies the seeds hex also deal 15% less damage (+1% per level, at most 40%). |
| Withering Ring | **Enhanced Withering Ring**: +30% damage. | **Choking Ring** (hit (mode 3)): Withered enemies are also slowed by 20% (+1% per level, at most 50%). | **Spreading Blight** (calc): The ring races out 50% faster and reaches 50% farther. |
| Poppy Mire | **Enhanced Poppy Mire**: +30% damage. | **Poppy Stupor** (curse (30)): Enemies near the mire are slowed by 20% (+1% per level, at most 50%) and attack 20% slower for 4 s. | **Stagnant Mire** (calc): Its poison lasts twice as long. |
| Blight Tide | **Enhanced Blight Tide**: +30% damage. | **Black Tide** (hit (mode 3)): The rot of the tide drains twice as much life. | **Fetid Undertow** (hit (mode 3)): Enemies the tide hexes are also slowed by 25% (+1% per level, at most 50%). |
| Barkskin | **Enhanced Barkskin**: +5% damage reduced. | **Ironbark** (stats): The bark also reduces magic damage taken by 3 (+1 per level). | **Mossheart Bark** (stats): You and your pack also heal 3 life per second (+1 per level). |
| Seedburst | **Enhanced Seedburst**: +30% damage. | **Strength of the Grove** (calc): +1% damage per 2 Strength (at most 75%). | **Poppy Seedbed** (calc): Plague Poppy raises its damage by another 10% per level. |
| Leechroot | **Enhanced Leechroot**: +30% damage. | **Grasping Roots** (curse (30)): Enemies near the root are slowed by 25% (+1% per level, at most 50%) for 3 s. | **Heartwood Ward** (buff (18)): Planting the root reduces the damage you take by 10% (+1% per 2 levels, at most 25%) for 4 s. |
| Overgrowth | **Enhanced Overgrowth**: The blessing lasts 50% longer. | **Verdant Surge** (stats): You and your pack also deal 10% more damage (+2% per level, at most 40%). | **Rampant Growth** (stats): You and your pack also get +5% maximum life (+1% per level, at most 25%). |
| Blood Howl | **Enhanced Blood Howl**: The howl lasts 2 seconds longer. | **Howl of the Hunt** (stats): The howl also gives +10% damage (+2% per level, at most 50%). | **Bloodsoaked Howl** (stats): The howl also steals 3% life per hit (+1% per 3 levels, at most 12%). |
| Earthen Hide | **Enhanced Earthen Hide**: The hide absorbs 25% more damage. | **Mountain Hide** (calc): The hide lasts twice as long. | **Bristling Hide** (stats): Melee attackers take 5 damage (+3 per level) while the hide lasts. |
| Lacerate | **Enhanced Lacerate**: +30% damage. | **Hemorrhaging Slash** (hit (mode 3)): Slashed enemies bleed 4 life per second (+2 per level) for 3 s. | **Crippling Slash** (hit (mode 3)): Slashed enemies are slowed by 20% (+1% per level, at most 50%) for 3 s. |
| Debilitating Roar | **Enhanced Debilitating Roar**: The roar races out 50% faster and reaches 50% farther. | **Cowering Roar** (hit (mode 3)): Roared enemies are also slowed by 25% (+1% per level, at most 50%). | **Ursine Defiance** (buff (18)): After the roar you take 10% less damage (+1% per 2 levels, at most 25%) for 4 s. |
| Pack Hunt | **Enhanced Pack Hunt**: The mark lasts 4 seconds longer. | **Hamstrung Prey** (calc): Marked prey is slowed by 20% (+1% per level, at most 50%). | **Driven Herd** (calc): The mark falls on every enemy within 3 yards of the prey. |
| Spirit Pack | **Enhanced Spirit Pack**: +30% damage. | **Grizzly Kin** (calc): The great bear joins the pack: Summon Grizzly raises its damage by 8% per level. | **Starving Pack** (calc): +3% damage per 10% of life you are missing (at most 30%). |
| Dire Moon | **Enhanced Dire Moon**: The rage lasts 4 seconds longer. | **Moonbound Fury** (stats): The rage also gives +20% attack speed (+1% per level, at most 40%). | **Crimson Eclipse** (calc): Twice the crushing blow while the rage lasts. |
| Tectonic Slam | **Enhanced Tectonic Slam**: +30% damage. | **Shattered Ground** (hit (mode 3)): Enemies the spikes strike lose 10% physical resistance (+1% per 2 levels, at most 25%) for 3 s. | **Rolling Tremor** (ring (22)): A second, slower ring of stone spikes follows the first. |

### In-game checklist (skill modifiers)

1. D2RMM: enable the SkillModifiers plugin 0.2.0 and SkillTab4 0.11.0+, tick this mod and Skill
   Modifiers, keep Skill Tab Layout last, install. `d2rloader.log`: `skillmodifiers: N classic and
   M RotW modifier rows` with 78 rows from this mod in each (plus the other mods' rows).
2. New Druid, each new page: a right arrow shows; scrolling right brings each active skill's three
   nodes into its row, with its icon, on the framed grid picture; tooltips read "<skill>
   modifier, free". Clicking and the level numbers work on the scrolled nodes.
3. Put a skill at 5 hard points: its Enhanced node lights up by itself (e.g. Fleetfoot's run speed
   +10%); Ctrl+click it back to 4: the modifier goes out. Unspent points never change.
4. Choices: Alt+click a skill cycles none / A / B; clicking a node takes or drops it; the overlay box
   lists them.
5. Calcs: a boon cast with the modifier on has the new stats (character screen: Feral Scent's damage,
   Plumed Bulwark's defense); Creeping Rot lasts twice as long; Spreading Blight and Enhanced
   Debilitating Roar travel farther; Mountain Hide and the Blood Howl / Dire Moon modifiers through
   Gather.
6. Hits (mode 3): Hemorrhaging Slash / Crippling Slash on Lacerate's slashes, Shattered Ground on
   the spikes, Rotting Harvest / Black Tide drain twice, Wilting Spores / Choking Ring / Fetid
   Undertow / Cowering Roar add their slow or weakness; with the modifier off the plain hex only.
7. Variants (mode 2), seen on the client: Molting Burst's feather ring, Rolling Tremor's second
   ring, Poppy Stupor and Grasping Roots slowing around the target, Heartwood Ward and Ursine
   Defiance as a buff on you.
8. Save, exit, reload: points and modifiers stay. Akara respec: points back = hard points of the
   real skills only; the modifiers are gone.

## Looks and icons

**Drawn effects** (`dev\build_effects.py`, on the toolkit's `EffectLooks` builder): every texture is
drawn in the script (white on nothing; colour from drawn gradient ramps and retinted constants) and
put into a stock effect, which the install gives each missile as its own HD definition
(`ws_fx_<missile>.json`, built from the `AUTHORED` manifest and `MISSILE_LOOKS` in mod.js).

| Look | Missiles | Source effect | Drawn |
|---|---|---|---|
| feather | Iron Plumage (`wsfeather`), its Molting Burst ring (modifier) | holy bolt | a hawk's flight feather, iron-grey ramp |
| graveseed | Grave Bloom (`wwgraveseed`) | Teeth's bolt | a thorny rot seed, sick green ramp |
| withermote | Withering Ring (`wwwithermote`) | poison nova | ash and cracked flakes, ash ramp |
| mire | Poppy Mire (`wwmire`) | poison sparks | a bed of poppies, crimson tint |
| rotpool | Blight Tide's pools (`wwrotpool`) | poison sparks | rot bubbles, olive tint |
| tide | Blight Tide (`wwblighttide`) | the catapult's plague bomb | curling blight, olive ramp |
| claw | Lacerate (`bmlacerate`) | Teeth's bolt | three claw slashes, blood ramp |
| spiritwolf | Spirit Pack (`bmbloodbolt`) | Baal's death ghost | a spectral wolf's head, pale spirit ramp |
| roar | Debilitating Roar (`bmroar`) | the Barbarian yell's shockwave | a ring of flung earth and stones, earth ramp |
| spike | Tectonic Slam (`bmspike`), its Rolling Tremor ring (modifier) | Teeth's bolt | a fractured stone spike, earth ramp |

Seedburst, Leechroot and their sprouts and lashes keep the stock Druid vine looks (they are the
Druid's vines). `dev\preview_textures.png` shows the drawings; `effect_art\` and
`effect_recipes\` hold the art and the editor recipes. Rerun `python dev\build_effects.py` after a
change; it rewrites the `AUTHORED` block.

**Icons**: the 30 skills have briefs in the Skill Page Icons mod (`dev\briefs.json`, class `dru`,
mod `DruidWildSpirits`), painted with the toolkit's local SD 3.5; Skill Page Icons 2.0.0 shows them through
the IconSheets plugin (Druid sheet 1). Without them the skills keep the icon of the stock cell they sit in.

**Sounds** (`dev\build_audio.py`, the toolkit's asset production tools, Knife Arts' pattern): 22 sounds,
each made from clips of the indexed library `D:\assets\audio` (index `_aamt_index`). The library index gives
every clip its rule: its licence tier (own / reference / direct / restricted) and whether its terms allow
AI tools. The audio agent only takes own, reference and direct clips (never the restricted Omni packs);
`audio_rebuild` remakes them by plain DSP on the Audio Bench (pitch, layers, all-pass scramble, EQ, the
lead clip's loudness shape) until the result is under 22% similarity to every clip it used; the listener
only scores the renders. Nothing is generated by a model. Then the toolkit's copy check runs over the
staged files against the whole library, and they are sealed: `dev\sealed\wildspirits.mtsa` (MTSA2,
AES-256-GCM, signed with the toolkit's `aamt` key) in the D2RMM package
`dev\sealed\sealedaudio-wildspirits.zip`. No sound file ships loose; the staged files live in
`%LOCALAPPDATA%\D2RModAssets\audio_stage\DruidWildSpirits`. `dev\audio\AUDIO_MANIFEST.json` records per
sound the clips used, their licence tier and AI rule, the similarity and the listener's score.

| Sound | Plays for |
|---|---|
| `ws_stag`, `ws_hawk`, `ws_wolf`, `ws_adder` | the spirit's call when you take one of its boons |
| `ws_feather` | Iron Plumage's feather in flight |
| `ws_bloodhowl`, `ws_earthenhide`, `ws_lacerate`, `ws_roar`, `ws_packhunt`, `ws_spiritpack`, `ws_diremoon`, `ws_slam` | the Bloodmoon skills, in that order |
| `ws_rothex`, `ws_gravebloom`, `ws_wither`, `ws_mire`, `ws_tide`, `ws_barkskin`, `ws_seed`, `ws_leechroot`, `ws_overgrowth` | the Witchwood skills, in that order |

Rows: `sounds.txt` pairs `ws_<name>` (legacy, mono, `global\sfx\ws\`) -> `ws_<name>_hd` (HD, stereo,
`hd\global\sfx\ws\`) with Shock Wave's channel and 3D settings; skills play theirs as `stsound`. Remake
one with `python dev\build_audio.py ws_roar` (it re-seals); `--seal-only` re-seals after a SealedAudio
plugin rebuild (every SealedAudio package must carry the same `sealedaudio.dll`).

The sounds were made from Noise Alchemy / Dark Fantasy Studio clips (reference tier):
**Sound effects created with NOISE ALCHEMY – NOISEALCHEMY.COM**

## Options for the stock Druid

- **Avatar of Nature** (on): Firestorm, Molten Boulder, Fissure (`Eruption`), Twister, Tornado and
  Volcano get `restrict` 1, so they can be cast in Werewolf/Werebear form, as Armageddon, Hurricane
  and Cyclone Armor already can. Arctic Blast is left out (a sequence skill: the forms have no
  sequence states for it).
- **Spirit Flow** (on): Werewolf (`Wearwolf`) and Werebear (`Wearbear`) get mana steal in a free
  aurastat column, `min(2+lvl/4,10)`%.
- **Skill Modifiers** (`skillModifiers`, on): the free Enhanced / choice modifiers of the 26 active
  skills of the three pages (section above). Off: no modifier rows, nodes, grid picture or
  modifiers.txt rows.

## Compatibility

- Adds rows to `skills`, `skilldesc`, `missiles`, `states` (both rule sets), skill strings,
  `hd\missiles\missiles.json` and `skillstreepanelhd.json` (Tab28-30 / TextTab28-30), and the Bloodmoon plugin's rules file.
  With `skillModifiers` on also 78 hidden Druid skill rows (+ 9 mode 3 and 6 mode 2 rows without class),
  their skilldesc nodes, two ring missiles, 8 states, `PageArt_1_0` .. `PageArt_9_0` per tab, `hd\global\ui\spells\skill_trees\wsmgrid*.sprite`
  and rows in `d2rloader\skillmodifiers\modifiers.txt`.
  Witchwood skills start from stock rows (Amplify Damage, Poison Explosion, Nova, Blizzard, Fire Bolt,
  Armageddon) without their damage, so they keep those skills' targeting and client side. The options change
  the eight stock rows named above in place.
- Tree placement via `placeOnTree` and template rows via `STOCK_ROWS` (toolkit `TreePlacement.py`,
  `StockRows.py`).
- Checked offline with `Test-D2RMod.ps1`: alone and with all skill-page mods + SkillTabLayout, no
  problems (only the known "row past 511" warnings). 0.4.1 (2026-11-16, ModHarness): clean alone, with
  each option flipped, and with Skill Modifiers + Skill Tab Layout; expected warnings only (node cells
  past 6 x 3 / without stock frame, class rows past 511, hit/variant rows' missiles taking the skill's damage).

## Open / not seen in game

Nothing has run in game. To check:
- Bloodmoon: `d2rloader\logs\bloodmoon.log` should say routines 180/181 installed and 5 rules per
  rule set. Then: whether a Chain leap made at the enemy just struck hits that enemy again at once
  (Lacerate's slash dies on contact); Gather's hidden blessings from a player; casting SC skills in
  wolf/bear form (animation); Earthen Hide's absorb pool; Pack Hunt healing pets that strike the mark; the roar's hex.
- Spirit Boons: the group swap (casting the second Stag boon removes the first), Bramble Antlers'
  magic gore through function 3, the feather flying back (it reuses Chilling Armor's bolt with an
  arrow's HD look), casting the six spells in form (animation), and the boon tints.
- Witchwood: hit 23 -> curse 30 from a missile (Grave Bloom, Withering Ring, Blight Tide) and its
  aurafilter (that it hexes enemies only); the standing movement-27 patches (that a missile with
  speed 0 still pulses, and that their radius and pulse rate come from the skill's aurarangecalc
  and calc4, as Tornado's do); Leechroot's lashes healing (hit 31); Barkskin and Overgrowth reaching
  your pets (Battle Orders' routine with other stats; how far it reaches comes from its Params); Blight Tide still passing through enemies with the
  boulder's CollideKill cleared; poison numbers (HitShift 4, Poison Nova's scale).
- Looks: the drawn effects (section "Looks and icons") have not been seen in game. In legacy
  graphics the copied missiles keep their templates' sprites (the mire and pools Tornado's,
  Leechroot Frozen Orb's).
- Fallback label place (only without SkillTabLayout): the harness warns it may touch the skill
  counter's text.
- Skill modifiers: the in-game checklist above. Most at risk: the mode 3 hit rows (Lacerate's and
  Tectonic Slam's missiles now run hit 23 -> 30, also with the option's modifiers off: a 1-frame
  `wsmhexnone`), the ring variants' missiles on the client (`ClientSend`), Spreading Blight /
  Enhanced Debilitating Roar's velocity adder on the ring missiles, Starving Pack's
  `stat('hitpoints'.accr)` calc, and the scrolled grid picture lining up with the node cells.

## For developers

After changing `slot:` names or templates rerun
`python "D:\games\Ai assisted toolkit\Tools\DiabloII\TreePlacement.py" --game <game> <this folder>` and
`python ...\StockRows.py --game <game> <this folder>`, then
`Test-D2RMod.ps1 -GamePath <game> -Mod <this folder>`.
