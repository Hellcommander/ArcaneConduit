# Amazon: Arcane Ballistics (0.8.1)

## 0.8.1 (2026-11-29): amplifiers picked by right-click, no page nodes

- The 34 amplifiers are no longer node cells on columns 10-15: **right-click Arc Arrow** on the tree
  to pick them (needs **SkillModifiers 0.8.0+** and **SkillTab4 0.16.0+**). Alt+click Arc Arrow
  still cycles a group. The page is back to 9 columns.
- Their skills.txt rows (same names, so picks stay) are classless hidden rows: no skilldesc cell, no
  node strings, no node icons (sheet 133 unused). The Amazon has 34 fewer class skills.
- Harness-clean (ModHarness), not seen in game.

Arendeth's Soulash 2 bow-caster discipline as an extra page of the Amazon's Bow and Crossbow tab
(SkillPage 33). Design and the Soulash -> Diablo II table: [DESIGN.md](DESIGN.md).

**State (2026-11-20): 0.5.0 (own icons from the Soulash mod's tiles through the IconSheets plugin); 0.4.0 (true on-hit chances through the Impact routine 191 on RoutineSlots; 0.3.0: the 34 Soulash amplifiers as Skill Modifiers nodes on columns 10-15; Turret Power dropped in 0.2.1: it was Soulash's workaround for a bow without Magic Power) passes
with the 35 other skill-page mods. The Ballistics plugin is built and passes its logic test (83
checks) and the address check. Neither is installed or enabled, and nothing has been seen in game.**

## 0.8.0 (2026-11-29): turrets and traps can be attacked

- **Bodies** (option `bodies`, needs **Ballistics 0.4.0** and AssetMerge): each turret and trap
  stands in a unit of its own that enemies see, attack and destroy, with Soulash's health and
  armour growing with the skill's level; the Electric Battery Turret draws enemies away from the
  Amazon (Soulash's taunt). Its shots stay hers. DESIGN.md, "Bodies".
- All ten bodies are built: the four traps coded, the six turrets AI-made (SD 3.5 -> TRELLIS.2),
  each with its own rig, clips and legacy sprites; no stock creature in them.

## 0.6.0 / 0.7.0 (2026-11-29): the bows, own sounds, own looks

- **The bows** (option `bows`): the ten Soulash bows as unique Amazon bows made in the Horadric Cube
  by an Amazon, the eight ability bows granting their Soulash ability as a skill (DESIGN.md, "The
  bows"; recipes in mod.json's option text). Magnetic Draw's pull needs **Ballistics 0.3.0**.
- **Own sounds** (option `ownSounds`): the Soulash mod's 42 clips, sealed:
  `dev\sealed\sealedaudio-arcaneballistics.zip` must be imported in D2RMM's D2RLoader plugin manager.
- **Own looks** (option `ownLooks`): own 3D turrets, traps, charged arrows and shells (needs the
  **AssetMerge** plugin, or they are invisible).
- Ballistics 0.2.1 / 0.3.0: the "LoD device row ... already has movement routine 50" log errors were
  a false alarm (classic and LoD share their missile records) and are gone; 0.3.0 adds the pull.

Sound effects created with NOISE ALCHEMY - NOISEALCHEMY.COM.

## 0.5.1 (2026-11-20): OnHit rules

The game image shows that missile server hit functions 11 and 23 always answer "stop, no damage"
and 17 answers "no damage" for monsters, so this mod's missiles on them dealt no damage where they
struck, and the ones meant to pass through enemies stopped at the first. The mod now writes rules
for the **OnHit** D2RLoader plugin (`<game>\mods\OnHit`, 0.2.0+; `d2rloader\onhit\hits.txt`):
15 missiles, 15 deal their damage again, 6 fly on through enemies: `abarcarrow` (damage), `abvolleybolt` (damage + pass), `abstaticshot` (damage), `abstormburst` (damage), `abrailshot` (damage + pass), `absnarearrow` (damage), `abarcbeam` (damage + pass), `abfrostlance` (damage + pass), `abastralbolt` (damage), `abvoidpiercer` (damage + pass), `abcoilbolt` (damage), `abballistabolt` (damage + pass), `abtwinbolt` (damage), `abtribolt` (damage), `absnarejolt` (damage).
The row's own hit function still runs first (marks, curses, sub-missiles as before). A rule is only
written where the row has hit 11/17/23 in that install and no other mod covers it. Without the plugin
nothing changes; option `onHit` (default on) leaves the rules out. Not seen in game.

## Needs

| Plugin | For |
|---|---|
| SkillTab4 (page 33, sideways scrolling; the harness asks for 0.13.0+ for drag / wheel scrolling) | the page, columns 4-9 |
| Weather 0.2.0 | Shock and Charge stacks, Overload and the releases. Without it nothing marks. With every page mod installed its rules file is at 209 of 256 rows (243 with `impactRoutine` off) |
| Ballistics 0.4.0 (`<game>\mods\Ballistics`, option, on; 0.3.0 for Magnetic Draw's pull, 0.4.0 for the bodies) | turret and trap fire, one-shot traps. Drop `dist\ballistics.zip` into D2RMM's `d2rloader\` folder with D2RMM and the game closed, then enable it. Without the plugin turn the option off, or the devices stand there and do nothing |
| RoutineSlots 0.1.0 (`<game>\mods\RoutineSlots`, option `impactRoutine`, on) | skill routine 191 for the Ballistics plugin's Impact. Drop `dist\routineslots.zip` like the others |
| IconSheets 0.1.0 (`<game>\mods\IconSheets`, option `ownIcons`, on) | the skills' own icons; without it they show stock Amazon icons |
| AssetMerge (options `ownLooks` and `bodies`, on) | puts the mod's meshes and bodies in the game's model index (and the bodies' sprite timing in animdata); without it they are invisible (turn the options off) |
| SealedAudio (option `ownSounds`, on) | plays the sealed sounds: import `dev\sealed\sealedaudio-arcaneballistics.zip` |
| HybridScale 0.2.0 (option, on) | Energy raises the bow-damage share |
| SkillLimits 0.2.0+ | with every page mod installed the Amazon has 308 class skills (a plain save counts 255; since 0.8.1 the amplifiers are classless and not among them). Keep SkillLimits on |

Put it before SkillPageIcons and SkillTabLayout (which must stay last). Use a new Amazon.

## Options

- `ballisticsPlugin` (on): devices run on the Ballistics plugin. Off: 0.1.0's devices on Weather (re-arming traps).
- `impactRoutine` (on): hits run routine 191 (Ballistics 0.2.0 + RoutineSlots 0.1.0) for the true Soulash chances. **Without RoutineSlots turn it off**, or hits leave no marks at all. Off: every-4th / 7th-hit counters.
- `bows` (on): the ten Soulash bows (cube recipes) and their eight abilities.
- `ownSounds` (on): the Soulash sounds, sealed.
- `ownLooks` (on): own meshes and looks (needs AssetMerge).
- `bodies` (on): turrets and traps stand in bodies enemies attack (needs Ballistics 0.4.0 and AssetMerge).
- `amplifiers` (on): the 34 amplifiers as modifiers of Arc Arrow; right-click Arc Arrow to pick (SkillModifiers 0.8.0+, SkillTab4 0.16.0+).
- `ownIcons` (on): the Soulash icons on the Amazon's icon sheet 33 (needs the IconSheets plugin).
- `hybridScale` (on): writes the HybridScale rules.
- `plusSkillScaling` (on): the usual SkillTab4 +skill scaling row.
- `testMode` (off): every skill at level 1 without prerequisites.

## Icons (option `ownIcons`, on by default; needs the IconSheets plugin)

The 76 skills, passives and amplifier nodes show **the Soulash mod's own icons** (its `assets\abilities.png`,
`passive_skills.png` and `amplifiers.png` tiles, picked by each Soulash entry's `image` number),
set into a skill icon frame by `dev\build_icons.py`; `dev\icons_sheet.png` shows them. The script
names each skill's Soulash entry and reads its `image` from the Soulash mod's JSON.

Every skill, passive and node has its Soulash namesake's tile (the turrets their "Summon ..."
ability's, the infusions "Ballistic Infusion: ..."). Some newer Soulash tiles are in a flatter style
(Mag-Charged Shot, Electric Rail Shot - a small orb on black -, Magnetic Snare Arrow, Static
Discharge, Convergent Arrows); they are the tiles the Soulash mod uses.

They are drawn by the **IconSheets** D2RLoader plugin (`<game>\mods\IconSheets`): the mod copies
two Amazon icon sheets, because 76 icons do not fit one (a sheet holds 62): **sheet 33**
(`hd\global\ui\spells\amazon\amskillicon_s33.sprite`, the 28 skills and 14 passives, 84 frames) and
**sheet 133** (`amskillicon_s133.sprite`, page + 100, as pages stop at 126: the 34 amplifier nodes,
68 frames), and writes a row per skill to `d2rloader\iconsheets\icons.txt` (skill, sheet, frame; 42 rows with `amplifiers` off).
The Amazon's class icon atlas is **not touched**, so this works with the Custom Icon Pack (any
theme, DLC ones too) and Skill Page Icons (its sheets are numbered from 1). `IconCel` keeps a stock
Amazon frame: without the plugin the skills show that stand-in, nothing breaks.

The frame matches the Custom Icon Pack's settings, as Skill Page Icons picks it: the pack's
**Original** or **Dark Gothic** frame while its custom icons are on (a DLC theme gets Original), the
game's own frame otherwise. All three looks are prebuilt in `icons\<look>\`. Rebuild:
`python dev\build_icons.py` (CPU only).

## What to check in game first

Logs: `ballistics.log` prints "N device row(s) armed" at load, then the first `deploy:`, `power:`,
`fire:`, `pulse:`, `scatter:` and `spent:` lines; `weather.log` the first `mark:` and `break:` lines; `d2rloader.log` prints `hybridscale: skill N ... physical max A -> B`.

1. The page opens from its label, scrolls right to column 9, and every skill refuses to work without a bow.
2. Arc Arrow: flies, deals bow + lightning damage, the target turns Shocked (tint); the 10th hit Overloads it (`break:` in the log).
3. Coil Turret: a still effect at the click for 10 s; `deploy:` and `fire:` lines; its bolts hurt more with a better bow (the point of the page) and with more Energy.
4. Electric Snare Trap: nothing until an enemy is within 5 subtiles, then it jolts and holds it and is gone (`spent:`).
4b. Electric Battery Turret: every 2 s enemies within 7 subtiles are dragged toward it.
5. Ballistic Infusion: Arcane + three Arc Arrows on one target: Arc Spark.
6. Twin Coil Deployment: two canisters fly out and two coils appear.
6b. Amplifiers: right-click Arc Arrow and pick one in the picker (one per group: rounds, core, rig). Twin Emplacement makes Twin Coil Deployment fire 3 canisters; Long Barrel and Reinforced Mounts read the amplifier inside a missile's `Range` calc (unverified that the game evaluates `skill()` there on the owner).
7. Unknowns worth a look: whether `skill('Rapid Deployment'.blvl)` works in a missile's Range (if the coils vanish at once, it does not); whether a blast's weapon share shows in its damage; whether `stat('strength'.base)` works in a passive calc (Mastery).

## Files

- `mod.js`: the page (`SKILLS`), hidden mark / release skills (`MARKS`, `BREAKS`), `MISSILES`, the Weather and HybridScale rules.
- `dev\ab_skill_page.json`, `dev\ab_grid.json`: the page pictures. Redraw:
  `python SkillTreeArt.py draw --game <game> --class am --spec dev\ab_skill_page.json --out hd --name abskilltree --ref-page 1 --top 2,3 --bottom 6,2 --arrow 1,1` (and `ab_grid.json` -> `abgrid`).
- `dev\build_icons.py`: the icon sheets from the Soulash tiles (`icons\<look>\...\amskillicon_s33` / `_s133`). Rebuild: `python dev\build_icons.py`.
- After changing which stock rows the mod copies: `python StockRows.py --game <game> <this folder>`.
- Test: `Test-D2RMod.ps1 -Mod <this folder>`.
