# Dual Throw

Lets the Assassin hold two thrown weapons at once, one in each hand: for example throwing knives
in the main hand and Alchemical Bombs (from Assassin: Alchemy Tools) in the off-hand. Skills that
need the off-hand's item type take it from the off-hand and throw it with the left arm, using the
stock one-hand throw mirrored to the other side of the body. Version 0.1.0.

## Requirements

- D2RMM, Diablo II: Resurrected 3.x with D2RLoader.
- The **DualThrow** D2RLoader plugin 0.2.0 or later (`<game>\mods\DualThrow`, imported in D2RMM's
  `d2rloader\dualthrow`). Without it the game refuses a second thrown weapon in the other hand.
  0.1.0 is not enough: the loader's D2RCore.dll has its own copy of the two-weapon rule, which only
  0.2.0 wraps.
- For the default setup: Assassin: Alchemy Tools (bombs) and, optionally, Assassin: Knife Arts.

## Install

1. D2RMM, Plugins tab: Refresh, enable **DualThrow**.
2. Mods tab: enable **Dual Throw** and keep it below Assassin: Alchemy Tools, Assassin: Knife Arts
   and Quill Rat Druid (it changes their skills and merges Quill Rat Druid's animdata entries).
3. Install mods with the game closed.

## Options

| Option | Default | What it does |
|---|---|---|
| Classes | `ass` | charstats codes of the classes that may hold two thrown weapons. Only the Assassin and the Barbarian can use an off-hand weapon for skills; other classes would only hold it. |
| Item types allowed in both hands | `thro` | itemtypes.txt codes. A weapon of one of these types may go next to another one. `thro` = every thrown weapon. |
| Off-hand item types | `abom` | itemtypes.txt codes. Skills of a listed class that need one of these types take it from the off-hand and throw with the left arm. `abom` = Alchemical Bombs. |

## How to use it

Knives (or any main-hand thrown weapon) in the main-hand slot, bombs in the off-hand slot. Knife
skills throw with the right arm and use up knives; bomb skills throw with the left arm and use up
bombs. A plain Throw uses the main hand.

Swapping the hands breaks the pairing: each skill takes its item from the hand it is set to, so with
bombs in the main hand the bomb skills would look for bombs in the off-hand.

## What it changes

- Writes the plugin's table `global\excel\d2rloader\dualthrow\rules.txt` (class, item type row).
- skills.txt: skills of a listed class that need an off-hand type get `weapsel` 1 (off-hand) and the
  animation mode S4 (the Assassin's skills do not use S4). With the default options these are the nine
  active Alchemy Tools skills. The game's own Left Hand Throw uses the same setting.
- HD: adds `1ht_throw_left` and `1hs_throw_left` (the one-hand throws mirrored) to the Assassin's
  `combined.animations` and binds them to her Skill4 state for one-hand weapons.
- Server timing for the off-hand throw (`AIS41HT`, `AIS41HS`, copies of the normal throw's: same
  length, same release frame), added to the game's `global\animdata.d2` by the **AssetMerge** D2RLoader plugin (`<game>\mods\AssetMerge`):
  mod.js appends two rows to `global\excel\d2rloader\assetmerge\animdata.txt`, and the plugin copies
  the entries from the game's own table when it loads. Enable **Asset Merge** in D2RMM's Plugins
  tab, or the off-hand throw has no timing.

## Compatibility

- The Assassin's `combined.animations` is replaced whole; another mod that replaces it clashes.
  `animdata.d2` is no longer shipped (AssetMerge rows instead), so the install order against Quill
  Rat Druid no longer matters.
- Bomb skills always throw with the left arm, also when the bombs are held alone in the main hand.
- Classic (legacy) graphics have no S4 sprites for one-hand weapons: HD only.

## Saves and removal

Nothing is stored in characters. Without the plugin, a character saved holding two thrown weapons
keeps them, but the game will not let a second one be equipped again.

## Status

Built 2026-11-14. The mirrored clips were checked numerically and the mod passes the offline check.
In game, the same day, plugin 0.1.0 did not make the pair equippable (the rule lives in D2RCore.dll);
0.2.0 wraps that rule and is being tested. The mirrored off-hand throw has not been seen in game yet.

## For developers

- `dev\build_dualthrow.py` (run from this folder; needs numpy and the game folder) mirrors the clips
  with the toolkit's `GrannyAnim.Keys.mirrored` and writes `hd\character\player\assassin\animation\
  combined.animations` and the AssetMerge timing rows (mod.js block `<assetmerge:animdata>`);
  `CLASSES` lists class folders, tokens and weapon classes.
- Plugin source, build script and the routines it hooks: `<game>\mods\DualThrow\README.md`.
- Offline check: `D:\games\Ai assisted toolkit\Tools\DiabloII\Test-D2RMod.ps1 -GamePath
  '<game folder>' -Mod <this folder>` (with Alchemy Tools first, so there are bomb skills to change).
