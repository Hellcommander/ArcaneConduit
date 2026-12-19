# Fast Leveling

A testing helper. Divides the experience needed for every character level and can give more skill
and stat points per level, for every class (Quill Rat Druid and the other skill mods included).
It is meant for trying out skill trees quickly, not for normal play. Version 1.0.1.

## Requirements

- D2RMM.
- Diablo II: Resurrected 3.x. Both rule sets are patched: `global\excel` (Reign of the Warlock
  rules) and `global\excel\base` (classic rules).
- No D2RLoader plugins and no other mods.

## Install

1. D2RMM, Mods tab: enable **Fast Leveling** and set the options.
2. Keep it below any other mod that changes `experience.txt` or the `SkillsPerLevel` /
   `StatPerLevel` columns of `charstats.txt`, so its values are the ones applied last.
3. Install mods with the game closed.

## Options

| Option | Default | What it does |
|---|---|---|
| Leveling speed (`divisor`) | 20 | Experience needed per level is divided by this. 20 means 20 times faster. 1 to 1000. |
| Skill points per level (`skillsPerLevel`) | 1 | Skill points gained per level, for every class. Vanilla is 1. 1 to 20. |
| Stat points per level (`statsPerLevel`) | 5 | Stat points gained per level, for every class. Vanilla is 5. 1 to 50. |

## What it changes

- `experience.txt`: every class column is divided by the leveling speed and rounded. Level 0 stays
  at 0, and each level is kept at least 1 above the one before it, so the table stays strictly
  increasing even with a large divisor. The `MaxLvl` row and the `ExpRatio` column (which scales
  the experience of every kill) are left alone.
- `charstats.txt`: `SkillsPerLevel` and `StatPerLevel` are set for every class row that has a
  value there.

Quest rewards and other sources of skill or stat points are not changed.

## Compatibility

- Works with any class, including classes and skills added by other mods.
- A mod placed below it that also writes these columns wins.

## Saves and removal

Nothing is added to characters. Levels, experience and points already gained are stored in the
character and stay. The code does not say how the game treats a character whose experience is
below the stock amount for its level after the mod is removed; that has not been checked.

## Status

Not recorded as tested in game.

## For developers

- No dev scripts or assets: everything is in `mod.js`.
- Offline check: `D:\games\Ai assisted toolkit\Tools\DiabloII\Test-D2RMod.ps1 -GamePath
  'D:\games\Steam\steamapps\common\Diablo II Resurrected' -Mod <this folder>`.
