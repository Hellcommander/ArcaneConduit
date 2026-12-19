# Druid: Wild Spirits — design

Ideas taken from Diablo IV's Druid (https://diablo4.wiki.fextralife.com/Druid, read 2026-11-15)
and its seasons. Inspiration, not a copy: D4's mechanics are taken where D2's Druid has nothing like
them, renamed, and built from D2 engine pieces. Every page is a second page of a stock tab
(SkillTab4), drawn on the parent tab's picture.

What the Druid's other page mods already cover, so this mod does not repeat it:
- Earth (D4 Landslide, Earth Spike, Boulder): Natural Disasters (page 10: Landslide, Tremor,
  Rockfall, Earthquake) and Wild Boar (17: mud, Earthen Tusks, Sinkhole).
- Storm (D4 Lightning Storm, Cataclysm, Wind Shear): Weather Magic (18), Natural Disasters
  (Thunderhead, Hailstorm).
- Season of the Construct (a stone companion with tuning stones): Runecasting (27).
- New forms: Quill Rat (4), Giant Raven (16), Wild Boar (17).

What D4 has that the D2 Druid lacks: **Spirit Boons** (the class mechanic), deeper **Werewolf /
Werebear** play (Fortify, Berserking, Rabies, Lacerate, Trample, Debilitating Roar, Grizzly Rage),
**shape-shifting spellcasting** (Avatar of Nature) and **Spirit generation** from basic attacks, and
the seasonal powers (Season of Blood's vampiric powers, Season of Witchcraft's Growth & Decay).

## Page 28 — Spirit Boons (behind Summoning) — BUILT in 0.1.0

D4: four animal spirits (Deer, Eagle, Wolf, Snake) each offer boons; one boon per spirit is active,
Spirit Bonding adds a fifth. Here: four spirits (Stag, Hawk, Wolf, Adder), each boon a long self
blessing (Frozen Armor's routine 18). Each spirit's boons share a states.txt `group`, and routine 18
clears the group before it applies, so **one boon per spirit** is the engine's own rule, not a trick.
Boons can be cast in form and in town and last minutes, so they are set up once per fight area like
Battle Orders. Spirit Bond (capstone) makes every boon stronger and longer.

| Spirit | Boon | Cell (stock) | What it does | Engine pieces |
|---|---|---|---|---|
| Hawk | Scything Talons | 1,2 Raven | deadly strike, attack rating | 18 + aurastats |
| Adder | Fanged Coil | 1,3 Plague Poppy | your hits poison, open wounds | 18 + poison stats 57-59 |
| Stag | Gift of the Stag | 2,1 Oak Sage | max mana, mana regeneration | 18 + aurastats |
| Wolf | Packleader | 2,2 Spirit Wolf | life and mana after each kill, run speed | 18 + aurastats |
| Adder | Obsidian Coil | 3,3 Cycle of Life | fire mastery and fire pierce (Armageddon, Volcano, Fissure...) | 18 + passive_fire stats |
| Stag | Bramble Antlers | 4,1 Heart of Wolverine | melee attackers are gored by spectral antlers (magic), damage reduced | 18 + event attackedinmelee / func 3 (Shiver Armor's) |
| Wolf | Bloodscent | 4,2 Fenris | mana steal, attack speed | 18 + aurastats |
| Hawk | Iron Plumage | 5,3 Vines | max life; a hawk feather flies back at every missile that hits you | 18 + event hitbymissile / func 1 (Chilling Armor's) + own missile |
| Stag | Fleetfoot | 6,1 Spirit of Barbs | run speed, hit recovery, cannot be frozen | 18 + aurastats |
| — | Spirit Bond | 6,2 Grizzly | passive: every boon +4% stronger and +1 min per level; all resistances | passive state; synergy in every boon calc |

## Stock Druid improvements — BUILT in 0.1.0 (D2RMM options)

- **Avatar of Nature** (D4 Grizzly Rage upgrade, default on): Firestorm, Molten Boulder, Fissure,
  Twister, Tornado and Volcano can be cast as a Werewolf or Werebear (`restrict` 1, as Armageddon,
  Hurricane and Cyclone Armor already have). Arctic Blast stays human-only: it is a sequence skill
  and the forms have no sequence states for it.
- **Spirit Flow** (D4 Spirit generators, default on): Werewolf and Werebear form steal mana
  (2% + 1% per 4 levels of the form skill, max 10%), so form attacks pay for spells cast in form.

## Page 29 — Bloodmoon (behind Shape Shifting) — BUILT in 0.3.0

README.md has the table. Built: Blood Howl, Moonblood, Earthen Hide, Lacerate, Debilitating Roar,
Pack Hunt, Spirit Pack, Dire Moon, Tectonic Slam, Moonfury, with the Bloodmoon plugin (180 Chain,
181 Gather). Changes from the proposal:
- Lacerate: a slash missile leaps between enemies (Chain) instead of the Druid dashing: moving the
  player would need a game routine nobody has found yet.
- Earthen Hide (Fortify) and Dire Moon (Cornered Beast) grow with the enemies around you when cast
  (Gather), not with every hit: a per-hit hook would need the damage routine hooked.
- Dropped: Moonsick Bite (the stock Rabies already spreads), Trample (needs HD sequence states for the
  stock forms), Feed / Moonrise (stats only, or a copy of Feral Rage's stacking). Season of Blood's
  feeding lives on only as a theme, through the Druid's pack (0.4.0, see below).

## Page 30 — Witchwood (behind Elemental) — BUILT in 0.2.0, reworked in 0.4.0

The Druid's own Growth & Decay (README.md has the table, the tie-ins and the engine pieces). Decay
column (poison): Rot Hex, Grave Bloom, Withering Ring, Poppy Mire, Blight Tide. Growth column: Barkskin,
Seedburst, Leechroot, Overgrowth, Witchery (passive).

## 0.4.0 — season themes made Druid (user's rule, 2026-11-16)

"Season related skill trees need to be related to the class, not generic season content." 0.2.0's
Witchwood was Season of Witchcraft's Growth & Decay witch powers, and Bloodmoon's Crimson Feast and
Blood Hunt were Season of Blood's vampiric feeding: powers every class gets. Reworked:
- Every Witchwood skill now grows out of a stock Druid skill (Plague Poppy, Rabies, Vines, Cycle of
  Life, Oak Sage, Spirit of Barbs, Heart of Wolverine; synergies on the tooltips) and can be cast in
  Werewolf/Werebear form. Eldritch Mire became Poppy Mire.
- The Growth side blesses the Druid's pack: Barkskin (was Barkskin Hex, an enemy hex) and Overgrowth
  (was a root field around you) use Battle Orders' routine, so your summons get them too.
- Blood Hunt became Pack Hunt (the mark feeds your wolves and bears too; heal grows with the wolf
  summons; any form). Crimson Feast became Spirit Pack (a ghostly wolf of your pack leaps between
  enemies; damage grows with Summon Spirit Wolf and Summon Fenris).
- Spirit Boons (D4's Druid class mechanic) and Bloodmoon's D4 Druid skills were already Druid.

## Open

- ~~Drawn effects for the boons (stock overlays stand in) and icons (SkillPageIcons).~~ Done: icons
  in SkillPageIcons 2.0.0; 0.9.0 gives the boons (a spirit animal circling the Druid), hexes and
  blessings their own overlays and Seedburst / Leechroot their own meshes (README, Looks and icons).
