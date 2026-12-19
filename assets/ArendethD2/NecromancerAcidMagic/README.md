# Necromancer: Acid Magic 0.4.1

0.4.1 (2026-11-29): the 14 amplifiers are no page nodes any more: right-click Acid Dart on the
tree to pick them (needs SkillModifiers 0.8.0+ and SkillTab4 0.16.0+). Their rows are classless
hidden skills (names unchanged), so the Necromancer has 14 class skills fewer; the page ends at
column 6. Harness-clean, not seen in game.

Arendeth's Soulash 2 school Acid Magic as SkillPage 74, another extra page of the Necromancer's
Poison and Bone tab: 14 spells on the page's own picture, 11 passives in columns 4-6 (scroll right)
and 14 amplifiers picked by right-clicking Acid Dart. `DESIGN.md` has the Soulash -> Diablo II table and what is left out.

0.3.0 (2026-11-20): own icons from the Soulash mod's tiles (option `ownIcons`, IconSheets plugin).

Status 2026-11-19: harness-clean (alone, in test mode, with amplifiers off, and with all 32
skill-page mods plus Skill Modifiers together).
**Not enabled in D2RMM, not seen in game.**

## 0.4.0 (2026-11-29): own meshes and effects

Every visible missile and five states have their own look; the design is in `DESIGN.md`,
"Looks" (glass and what eats through it). Before this, Etch and Hemolysis drew nothing at all in
HD (their stand-ins `acidspray` and `chillblood` have no HD particles), and five missiles shared the
same `poison_sparks` flicker.

- **16 own meshes** built from numbers in `dev\build_meshes.py`, each with painted albedo, normal and
  ORM maps in `hd\vfx\meshes\acd\` and read back with both Granny readers (stills:
  `dev\meshes\preview\`):
  - Shown straight from the missile's definition, as the stock javelin shows its model:
    - Acid Dart and Catalytic Burst: `acd_dart`, a glass needle with a bulb of acid.
    - Etch: `acd_etch`, a three-bladed corkscrew.
    - Thermotoxic Spray: `acd_spraydrop`, hot drops.
    - Acid Gag: `acd_gob`, a tarry gob with bubbles.
    - Armor Melt: `acd_meltglob`, slag with flakes of armour.
    - Hemolysis: `acd_hemoglob`, a dark globule with green veins.
    - Puddles and residues: `acd_bubbles` and `acd_sludge`.
    - Volatile Reaction's fuse: `acd_flask`, a flask of reagent.
    - Total Dissolution: `acd_crown`, a crown splash.
  - Flung by the ice break's chunk layers:
    - Acid Pool's pour and Volatile Reaction's blast: `acd_glass_a/b/c`, flask shards.
    - Neutralize: `acd_salt_a/b/c`, salt crystals.
- **21 authored effects** from `dev\build_effects.py` (EffectLooks), on stock effects:
  - Drawn textures: fumes, bubbling and sludge pools, corrosion pits, glass caustics.
  - Seven gradient ramps: acid, lime, thermo, hemo, salt, cryo, runaway.
  - The flying meshes trail the Poison Nova bolt's ribbon and gas in their ramp.
- **State overlays** (new rows in `overlay.txt`, each with an HD definition):
  - Corrosion: an eaten, pitted dome (from the rabies plague overlay).
  - Melted: an orange pulse (from Lower Resist).
  - Bleeding: blood spores (from the poison hit overlay).
  - Fuming Aura: acid fumes (from the poison hit overlay).
  - Alembic Ward: a glass shell (from the armour shrine overlay).

**Uses the AssetMerge plugin**: the meshes are drawn only when its
model rows put them in the game's model index (16 rows, `assetMergeWrite(assetMergeModels())`).
Without it the meshes are invisible, and the effects, trails and overlays still show.
Harness-clean; **not seen in game**.

## 0.3.2 (2026-11-26): casts show again

Acid Dart, Etch, Thermotoxic Spray, Acid Gag, Armor Melt and Hemolysis were copied from Teeth and kept its client start routine (`cltstfunc 19`, the
Necromancer bone cast) while this mod clears `cltmissilec` (no stock bone flash). Routine 19
launches that missile, so the client asserts `nMissile >= 0` (`D2Client\src\Skills\SkillsNec.cpp:164`)
and skips the cast's client side: no visible missiles (seen in game on Void Magic's Corrosive
Pulse, 2026-11-26). mod.js now drops routine 19 from the rows it writes or changes that have no
`cltmissilec`, right before skills.txt is written; other mods' rows are left alone. Data only;
harness-clean, not seen in game.

## 0.3.1 (2026-11-20): OnHit rules

The game image shows that missile server hit functions 11 and 23 always answer "stop, no damage"
and 17 answers "no damage" for monsters, so this mod's missiles on them dealt no damage where they
struck, and the ones meant to pass through enemies stopped at the first. The mod now writes rules
for the **OnHit** D2RLoader plugin (`<game>\mods\OnHit`, 0.2.0+; `d2rloader\onhit\hits.txt`):
5 missiles, 5 deal their damage again, 2 fly on through enemies: `acddart` (damage), `acdetch` (damage + pass), `acdspray` (damage + pass), `acdmelt` (damage), `acdburstdart` (damage).
The row's own hit function still runs first (marks, curses, sub-missiles as before). A rule is only
written where the row has hit 11/17/23 in that install and no other mod covers it. Without the plugin
nothing changes; option `onHit` (default on) leaves the rules out. Not seen in game.

## Needs

- **SkillTab4** 0.11.0 or later (page 74, scrolling).
- **Weather 0.3.0** (`<game>\mods\Weather\dist\weather.zip`; dropped into D2RMM's `d2rloader\`
  on 2026-11-20, import pending: until then D2RMM has 0.2.0). With 0.2.0
  Corrosion would be cast at the spell's level instead of the stack count (far too strong from
  level 10 on) and would vanish at 10 stacks. Drop the zip into D2RMM's `d2rloader\` folder and
  let D2RMM import it.
- **OnKill 0.1.0** (`<game>\mods\OnKill\dist\onkill.zip`, new; dropped into D2RMM's `d2rloader\`
  on 2026-11-20, import + enable pending): Cascade Reaction. Without it the
  passive does nothing; everything else works.
- **IconSheets 0.1.0** (`<game>\mods\IconSheets`, option "Own skill icons", on): the skills' own
  icons. Without it they show stock Necromancer icons.
- **AssetMerge** for the 16 own meshes (0.4.0); without it they are invisible.
- **SkillModifiers 0.8.0+ and SkillTab4 0.16.0+** for the amplifiers (option "Amplifiers", on by
  default): right-click Acid Dart on the tree to pick them. Without the plugin they do nothing.
- With every page mod on, the rules file holds 219 of the Weather plugin's 256 rules, and the
  Necromancer reaches the 255 class skills a save holds (Skill Modifiers then leaves some of its
  own out; the Skill Limits plugin lifts the limit).

## How it plays

- Acid is poison that burns out in half a second.
- Every acid hit leaves **Corrosion**: up to 10 stacks, 8 s since the last; each stack lowers
  physical and poison resistance by 2% and cold and magic resistance by 1%.
- Column 1 throws vitriol (Acid Dart, Etch, Thermotoxic Spray, Acid Gag, Total Dissolution),
  column 2 pours and mixes reagents (Acid Pool, Armor Melt, Volatile Reaction, Fuming Aura,
  Runaway Reaction), column 3 is the alchemist's own kit (Vitriol Step, Alembic Ward, Neutralize,
  Hemolysis).
- **Runaway Reaction** detonates the Corrosion round you: one fire blast per 2 stacks, the stacks
  are spent, the enemy is left Exposed. With Chemical Recycling every stack spent returns 2 mana.
- **Cascade Reaction** (Soulash's Chain Reaction; that name is a Chain Magic skill): a poisoned
  enemy that dies bursts, poisoning and corroding what stands round it.
- **Amplifiers**: three free choices of one, picked by right-clicking Acid Dart on the tree
  (Alt+click Acid Dart cycles them). Reagent: Fuming Mixture, Corrosive Coating, Lung Burn, Acidara's Brand.
  Catalyst: Residual Pool, Unleash Catalysis, Catalyst Amp, Volatile Catalyst, Aqua Regia.
  Glassware: Etch Reach, Quick Pour, Dilute, Neutralizing Salts, Oleum.

## Engine pieces

| What | How |
|---|---|
| Hits that mark | Missile hit function 23 runs Weather's Mark (172) on the unit struck; blasts run it through movement function 14. |
| Corrosion | A graded mark rule (`per` 1, carrier `acdcarrier`, `count` stacks). The carrier's hit 23 runs the curse routine 30 with `acdcorrosionmark` at level = stacks. |
| Ending a mark | `acdspentmark` / `acdbleedspent`: another skill with the same state, no stats, 1 frame. |
| Every hit | A stack rule with `maxstacks` 1 puts one relay (`acdrelay`, hidden skill `acdampskill`) on each enemy struck; that skill's rules hold the counters and the amplifier rules. |
| Counters | Stack rules on the do-nothing mark `acdtally` that break every Nth hit, gated (`bonus`) and unlocked by the passive's or amplifier's state. |
| Amplifiers | Classless hidden skills of one level in a Skill Modifiers choice group of Acid Dart's; the plugin switches their `passivestate`, which gates Weather rules or carries passivestats; Oleum and Etch Reach are calc terms. |
| Cascade Reaction | An OnKill rule: victim in the stock `poison` state, missile `acdchainburst` with the hidden `acdchainskill` at the passive's level. |
| Chemical Recycling | The Runaway Reaction harvest rule's `bonus` (mana per stack) and `unlock` (the passive's state). |
| Finishers | Weather's Harvest (186) as the skill's own routine. Hemolysis has 186 and a `srvmissile`: the dispatcher launches the row's missile after the routine. |
| Fuming Aura | Skill routine 124 with a copy of the `armageddon` state (active function 146 drops `srvmissilea` within `aurarangecalc` 1 of the caster every `Param4` frames). |
| Acid Pool | A 7-frame seed on function 14 runs Weather's Scatter (185) for the puddles; each puddle sheds a blast every 12 frames (function 26). |

## Icons (option `ownIcons`, on by default; needs the IconSheets plugin)

The 25 skills and passives show **the Soulash mod's own icons** (its `assets\abilities.png`,
`passive_skills.png` and `amplifiers.png` tiles, picked by each Soulash entry's `image` number),
set into a skill icon frame by `dev\build_icons.py`; `dev\icons_sheet.png` shows them. The script
names each skill's Soulash entry and reads its `image` from the Soulash mod's JSON.

Every spell and passive has its Soulash namesake's tile (the sheet still holds the 14 amplifier tiles, unused since 0.4.1). Runaway Reaction was a Soulash
amplifier and keeps its amplifier tile; Cascade Reaction has Chain Reaction's, Acidaras Brand
Acidara's Brand's.

They are drawn by the **IconSheets** D2RLoader plugin (`<game>\mods\IconSheets`): the mod copies
the Necromancer's icon **sheet 74** (`hd\global\ui\spells\necromancer\neskillicon_s74.sprite`, 78 frames,
two per skill) and writes a row per skill to `d2rloader\iconsheets\icons.txt` (skill, sheet 74, frame 0-48; 25 rows).
The Necromancer's class icon atlas is **not touched**, so this works with the Custom Icon Pack (any
theme, DLC ones too) and Skill Page Icons (its sheets are numbered from 1). `IconCel` keeps a stock
Necromancer frame: without the plugin the skills show that stand-in, nothing breaks.

The frame matches the Custom Icon Pack's settings, as Skill Page Icons picks it: the pack's
**Original** or **Dark Gothic** frame while its custom icons are on (a DLC theme gets Original), the
game's own frame otherwise. All three looks are prebuilt in `icons\<look>\`. Rebuild:
`python dev\build_icons.py` (CPU only).

## Least certain (check these first in game)

1. The carrier: hit function 23 with `sHitPar1` 30 on a missile that struck nothing. If Corrosion
   never shows (green tint, `weather.log` has `grade:` lines but resistances stay), this is it.
2. Poison damage through missile hit 13 (area blasts) and through a 12-frame length.
3. Whether Corrosion's -20% breaks a poison or physical immunity (it is not a curse).
4. `hpregen` drain as Bleeding on monsters; missile hit 31 healing on Hemolysis.
5. The Acid Pool seed running Scatter once or twice (5 or 10 puddles).
6. Fuming Aura: the pulse dropped at your feet every second, and the stock Armageddon client
   visuals being absent.
7. `skill('Lingering Corrosion'.blvl)` (and Oleum, Etch Reach) inside missile `Range` (as Arcane
   Ballistics does).
8. The every-hit relay: one more one-frame missile per enemy struck. If hits lag in big packs,
   this is the first thing to thin out.
9. OnKill: that a dying monster still carries the `poison` state when the hook looks, and that
   poison deaths name the poisoner as killer.
10. Looks (0.4.0), in this order:
    - The flying meshes' heading: they are built +z forward, as Cosmic Magic's, under the stock
      45-degree root turn.
    - Whether a model shown from the definition vanishes with its missile: the Total Dissolution
      crown lives 6 frames, the flask 10.
    - How long the spider-goo decal under the puddles lasts.
    - Whether the ice break's chunk layers draw the glass and salt meshes with their own maps.

## In-game checklist

1. Skill tree: an "Acid Magic" tab for the Necromancer; 14 skills on the picture, 10 after
   scrolling right.
2. Acid Dart on one monster: green tint, `d2rloader\logs\weather.log` shows `mark:` and `grade:`
   lines with the level counting up to 10.
3. Ten darts, then a physical hit: more damage than before.
4. Runaway Reaction beside it: five blasts, the tint changes, the next dart starts at 1 again.
5. Thermotoxic Spray then Hemolysis: life returns, bleeding enemies are struck.
6. Acid Pool: puddles on the ground that burn; Fuming Aura: a pulse every second for its length.
7. Cascade Reaction: kill a poisoned monster in a pack; `d2rloader\logs\onkill.log` shows `kill:`
   lines and the neighbours turn green.
8. Amplifiers: right-click Acid Dart, pick Corrosive Coating, hit once: `grade:` shows level 2.
   Pick Fuming Mixture: Coating goes off.
9. Looks:
   - Acid Dart flies as a glass needle with a green trail.
   - Etch flies as a corkscrew (it drew nothing before).
   - Acid Pool bursts into glass shards and leaves bubbling puddles.
   - Volatile Reaction shows the flask before the blast.
   - Neutralize throws white salt.
   - A corroded enemy wears a pitted green dome.

## Rebuilding

- Page pictures: `python SkillTreeArt.py draw --game <game> --class ne --spec dev\acd_skill_page.json --out hd --name acdskilltree --ref-page 1 --top 1,3 --bottom 6,3 --arrow 1,3` (and `dev\acd_grid.json` -> `acdgrid`).
- Stock rows after changing a template: `python StockRows.py --game <game> <this folder>`.
- Icons: `python dev\build_icons.py` (the Soulash tiles -> `icons\<look>\...\neskillicon_s74`).
- Meshes: `python dev\build_meshes.py`, then the toolkit's `python AssetMerge.py models --mod <this folder>`.
- Effects: `python dev\build_effects.py` (writes the AUTHORED block in mod.js).
- Check: `Test-D2RMod.ps1 -GamePath <game> -Mod <this folder>`.
