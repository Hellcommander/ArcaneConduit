# Assassin: Astral Magic

Mod **0.5.1** (2026-11-29): the 13 amplifiers are no longer node cells in columns 5-7: **right-click
Astral Frostline** on the tree to pick them (needs **SkillModifiers 0.8.0+** and **SkillTab4
0.16.0+**; Alt+click Astral Frostline still cycles a group). Their rows keep their names but are
classless hidden rows (no page cell, no node strings or icons); the page is 4 columns again and the
Assassin has 13 fewer class skills. Harness-clean, not seen in game.

Mod **0.5.0** (2026-11-29): **own assets** (DESIGN.md, "Assets (0.5.0)"). Every visible missile has
its own look in the Soulash mod's colours; eight coded crystal meshes (`dev\build_meshes.py`: the
Frostline lance, star shards, crystal chips, cage bars, the soul gem, Mantle's plates); six state
overlays (Frostburn, Fatigue, Overdrawn, Corruption, Mantle, Windstorm Barrier); 24 of the Soulash
mod's own sounds, sealed (`dev\sealed\sealedaudio-astralmagic.zip`, signer aamt, shared DLL
632719ca); and the three wisps' **own bodies** from the Soulash concept pictures (`dev\wisp_body.py`:
coded meshes, rig and clips; own definitions, state machines, legacy sprites X7-X9, monstats2 and
monsounds rows; no Gloam part left). Needs the **AssetMerge** plugin now (the bodies' models and
sprite timing). Options `ownMeshes`, `ownSounds`. Harness-clean, nothing seen in game.
Sound effects created with NOISE ALCHEMY – NOISEALCHEMY.COM (the Soulash sounds were made with
Stable Audio from Noise Alchemy and Dark Fantasy Studio references).

Mod 0.4.0 (2026-11-20): Astral Frost Charge is a chain of **real charges** (the game's Charge movement, faster with
level and with every enemy struck, enemies shoved aside, Frosty Trigger at each strike, frost wake) through the Astral plugin
**0.4.0** `charges.txt` and **RoutineSlots** (routine 193). Without them it is a single stock-style charge.

Mod 0.3.1 (2026-11-20): Astral Frost Charge reworked as Soulash has it and as asked: chained
piercing charges to targets (fresh first, revisits allowed), you charge behind them with a damaging
frost wake, a Frosty Trigger at each enemy reached, no cast without a wisp, own 3D shard look
(`dev\build_effects.py`). Needs the Astral plugin **0.3.0** (ride / arrive / revisit).

Mod 0.3.0 (2026-11-20): Soulash's 13 amplifiers as free Skill Modifiers nodes (columns 5-7, option
`amplifiers`), four more Soulash passives in column 4 (Astral Command, Astral Momentum, Astral
Resonance, Cold Reclamation), the wisps' kiting tactics; the page is now 33 cells, 7 columns wide
(scroll right). Needs the Astral plugin **0.2.0** for the amplifiers. Harness-clean, not seen in game.
`DESIGN.md` has the node and passive tables.

Mod 0.2.0 (2026-11-20): own icons from the Soulash mod's tiles (option `ownIcons`, IconSheets plugin).

Status on 2026-11-19: mod **0.1.0** and plugin **astral 0.1.0** are built. The mod passes the mod
harness alone and in one run with 24 other mods (the skill-page mods and Skill Tab Layout); the plugin builds /W4 clean, passes
its logic test (136 checks, fake game) and its addresses match the game image. The plugin zip is staged in D2RMM (2026-11-20); the mod is not enabled.
**Nothing has been seen in game.**

Arendeth's Soulash 2 skill Astral Magic (`<Steam>\Soulash 2\data\mods\arendeth_astral_magic`) as
page 34 of the Assassin, behind Shadow Disciplines. `DESIGN.md` has the skill-by-skill mapping,
what was left out and why, and the plugin's table contract.

## 0.2.1 (2026-11-20): OnHit rules

The game image shows that missile server hit functions 11 and 23 always answer "stop, no damage"
and 17 answers "no damage" for monsters, so this mod's missiles on them dealt no damage where they
struck, and the ones meant to pass through enemies stopped at the first. The mod now writes rules
for the **OnHit** D2RLoader plugin (`<game>\mods\OnHit`, 0.2.0+; `d2rloader\onhit\hits.txt`):
9 missiles, 9 deal their damage again, 6 fly on through enemies: `asmfrostline` (damage + pass), `asmriftchain` (damage + pass), `asmcollapsewave` (damage + pass), `asmfrostcharge` (damage), `asmspark` (damage), `asmwispdart` (damage), `asmomegalance` (damage + pass), `asmomegachain` (damage + pass), `asmomegawave` (damage + pass).
The row's own hit function still runs first (marks, curses, sub-missiles as before). A rule is only
written where the row has hit 11/17/23 in that install and no other mod covers it. Without the plugin
nothing changes; option `onHit` (default on) leaves the rules out. Not seen in game.

## What you need

| Piece | Where | State |
|---|---|---|
| This mod | `<D2RMM>\mods\AssassinAstralMagic` | not enabled |
| Astral plugin 0.4.0 | `<game>\mods\Astral\dist\astral.zip` | 0.4.0 zip dropped into D2RMM's `d2rloader\` 2026-11-20 beside the imported 0.1.0 package (replacing a never-imported 0.2.0 zip); D2RMM re-imports it on its next start (or Plugins > Refresh), then Install Mods |
| SkillModifiers | D2RLoader plugin + its D2RMM mod | 0.8.0+ (with SkillTab4 0.16.0+): the right-click picker for the amplifiers (option `amplifiers`) |
| OnKill | D2RLoader plugin | Cold Reclamation (without it that passive does nothing) |
| SkillTab4 0.7.0+ | D2RLoader plugin | draws page 34 |
| PetAI | D2RLoader plugin | the wisps' own casts and kiting (option `petTactics`; kiting needs 0.8.0+) |
| IconSheets 0.1.0 | `<game>\mods\IconSheets` | the skills' own icons (option `ownIcons`, on); without it stock Assassin icons |
| Skill Limits | D2RLoader plugin | +skill items for skills past row 511, with many page mods on |

Install order: drop the Astral DLL into D2RMM's `d2rloader\` folder with D2RMM and the game closed,
start D2RMM, enable the plugin and this mod, Install Mods. Use a **new Assassin**.

Without the Astral plugin the mod is safe to run: pulse rows are written as plain missiles and the
plugin re-points them itself, so lances and waves fly and hurt and nothing else happens.

## How the skills are put together

Every cast launches one missile row named in the plugin's `rules.txt` (a pulse). The plugin acts on
its first tick: stacks, strikes, marks, the wisp it consumes, the leap chain, the swap, and stock
skill routines run for you (18 self buff, 119 summon, 124 timed storm).

| Skill | Pieces |
|---|---|
| Astral Frostline | piercing lance that is its own pulse (Fatigue, Rupture roll); every strike makes a Frostburn pulse (hit function 11) |
| Summon Astral Wisp Swarm | pulse at the cursor: a seed missile (function 26) bursts (hit 13) and ends in the curse routine (hit 23 -> 30) for Burning Light; enemies thrown aside; summon routine 119 with a hidden skill |
| Astral Acuity | passive: cold on attacks (Energy in the calc), `passive_cold_mastery`, `passive_cold_pierce` |
| Astral Riftchain | piercing chain; each strike's pulse puts the Disarmed mark on and moves the enemy sideways |
| Wisp Powered Swap | pulse: nearest wisp killed, places traded (the game's teleport), a seed at the target: ring of 8 fragments (hit 29) and the game's own terror state |
| Astral Mantle | pulse: Fatigue, then routine 18 with the row's own state and stats |
| Astral Collapse | fan of five waves (skill function 8), each also a pulse; each strike: 2 Frostburn and one quarter-damage strike per 3 Fatigue stacks |
| Astral Recrystallization | pulse: spends Residue, summon routine 119 (Crystalized Astral Wisp, own pet type) |
| Astral Discharge | pulse: one strike on every enemy within 8, one more per 3 Fatigue stacks, all Fatigue spent, you are moved 4 subtiles |
| Astral Frost Charge | the Charge row's plumbing (31/67, 25/37, SQ seq 4); Astral 0.4.0 re-points it to its start 71 and do 193 (RoutineSlots); charges.txt: wisp eaten (Residue +1), at each strike `asmfrostytrigger` (pulse rule: Frostburn within 3 + burst), shove 12 aside (knockback mode), speed kind 5 (`ASM Charge Momentum`, +12% run per stack), next charge requested from the client (0x0D / 0x06 packet), wake = `ASM Charge Wake` run with routine 124 (state drops `asmchargewake` every 3 frames), 25 mana refunded per link, back 3 at the end |
| Astral Crystal Cage | pulse: spends Residue; seed: freezing burst (hit 13, `frze`), then 8 runners (hit 29) that plant standing bars |
| Astral Windstorm Barrier | pulse: Fatigue, then routine 124: the state's server event (146) drops the aura's pulse beside you every 2 s |
| Astral Rupture | passive holding the sparks' damage; the plugin rolls it on four casts and starts 2 + level / 3 spark chains of three flights |
| Omega Astral Wisp | pulse: spends Residue, summon routine 119; three own casts through PetAI |
| Astral Magic Mastery | passive: percent of base attributes, mana recovery, mana after kill |
| Astral Soul Rend | pulse: a chain of 5; each landing: 3 Frostburn, 3 Corruption, and a missile that runs the mind-control routine (51) with a hidden skill |

Stack marks: Frostburn and Corruption are missiles the plugin makes on the enemy with a hidden
skill at **level = stacks**; Fatigue, Overdrawn and Residue are hidden skills run with routine 18.

## Icons (option `ownIcons`, on by default; needs the IconSheets plugin)

The 16 skills show **the Soulash mod's own icons** (its `assets\abilities.png` and
`passive_skills.png` tiles, picked by each Soulash entry's `image` number), set into a skill icon
frame by `dev\build_icons.py`; `dev\icons_sheet.png` shows them. The script names each skill's
Soulash entry and reads its `image` from the Soulash mod's JSON. Astral Acuity, Astral Rupture and
Astral Magic Mastery use the Soulash passive tiles. Omega Astral Wisp is a crafted item in Soulash
with no tile of its own; it shows the wisp ability Astral Wisp Ambush.

They are drawn by the **IconSheets** D2RLoader plugin (`<game>\mods\IconSheets`): the mod copies
the Assassin's icon **sheet 34** (`hd\global\ui\spells\assassin\asskillicon_s34.sprite`, 32 frames,
two per skill) and writes a row per skill to `d2rloader\iconsheets\icons.txt` (skill, sheet 34,
frame 0-30). The Assassin's class icon atlas is **not touched**, so this works with the Custom Icon
Pack (any theme, DLC ones too) and Skill Page Icons (its sheets are numbered from 1). `IconCel`
keeps a stock Assassin frame: without the plugin the skills show that stand-in, nothing breaks.

The frame matches the Custom Icon Pack's settings, as Skill Page Icons picks it: the pack's
**Original** or **Dark Gothic** frame while its custom icons are on (a DLC theme gets Original), the
game's own frame otherwise. All three looks are prebuilt in `icons\<look>\`. Rebuild:
`python dev\build_icons.py` (CPU only).

## Not done yet

- Two of the 26 Soulash sounds have no place: Backlash Surge and Storm Cyclone Burst belong to
  server-only pulse missiles here, which the client never sees.
- The wisps glow only through their bright albedo and their monstats2 light; no particle glow is
  attached to their bodies yet.
- Frost Charge itself (you are the charge) has no look of its own beyond its wake and bursts.
- No state shows in the buff bar for Fatigue or Residue.

## Open (nothing seen in game), in the order a first test meets them

1. Page 34 shows behind Shadow Disciplines with its own picture, 16 icons in three columns.
2. Astral Frostline flies, pierces and deals cold + weapon damage; `astral.log` shows `armed` rows
   and the first Frostburn stack. Whether the Energy term in `EDmgSymPerCalc` shows in the tooltip.
3. Frostburn: the bite's damage grows per stack, the mark slows and tints, 20 is the cap.
4. Astral Fatigue slows your attacks; the 15th stack brings Astral Overdrawn.
5. Summon Astral Wisp Swarm: whether routine 119 run by the plugin one tick after the cast summons
   at all, where, and whether the pet limit (1 + level / 4) holds through a level-up.
6. The wisps' own bodies (HD and legacy X7-X9): they show, bob, turn, strike (A1/A2) and cast (SC)
   with their own clips; death leaves the small ember; AssetMerge lists their models
   (`assetmerge.log`). Whether the walk lean reads as moving, and their size next to the Assassin.
7. Swap: whether the game's teleport moves a player from inside a missile routine and shows it.
8. Frost Charge: `astral.log` shows the skill armed (71 / 193; RoutineSlots must be on); the first charge runs and strikes; the next one starts on its own at another enemy (how long after the strike; does it rubber-band?), faster each time; enemies shoved sideways (knockback mode: how far?); the frost wake while charging; the HD animation during the charge (the Assassin's generic sequence state); mana per link after the refund; the Residue it leaves.
9. Crystal Cage / Recrystallization / Omega do nothing without Residue and work with it.
10. Windstorm Barrier: whether routine 124 run by the plugin arms the state's drops.
11. Astral Soul Rend: whether the mind-control routine (51) run as a missile converts the struck
    enemy; Corruption reaching 5 and bursting.
12. Passive calcs: `stat('strength'.base)` in Astral Magic Mastery.
13. The amplifiers (right-click Astral Frostline): only one per group can be on; `astral.log`
    shows `amp:` first-use lines. Echo's held copy may fly off early on screen (the client does
    not know about the hold); whether the server copy then still strikes where it should.
14. Astral Charge / Sidestep / Backstep moves through the game's teleport after a cast.
15. Frostburn Nova at 10 stacks; Cold Reclamation's mana after a Frostburn kill (`onkill.log`).
16. The wisps kiting (PetAI `petai.log`) instead of standing in melee.
17. Looks: the crystal lance and shards fly point first (they are double-terminated, so either
    end reads); the chips in the bursts; the cage bars stand as crystal pillars with their glint;
    the overlays (Frostburn frost, Mantle's plates circling, Windstorm's wind streaks).
18. Sounds (after importing `sealedaudio-astralmagic.zip`): casts, the wisps' strikes and death,
    Frosty Trigger, Rupture's sparks, Corruption Burst, Collapse's force, the novas, Overdrawn.

## Rebuild

- Page picture: `python SkillTreeArt.py draw --game <game> --class as --ref-page 2 --spec dev\asm_skill_page.json --out hd --name asmskilltree`;
  scrolled-window grid: the same with `--spec dev\asm_grid.json --name asmgrid`.
- Stock rows after changing a template: `python StockRows.py --game <game> <this folder>`.
- Icons: `python dev\build_icons.py` (the Soulash tiles -> `icons\<look>\...\asskillicon_s34`).
- Meshes (CPU): `python dev\build_meshes.py`, then `python AssetMerge.py models --mod <this folder>`.
- Looks and overlays (CPU, after the meshes): `python dev\build_effects.py`.
- Sounds (CPU): `python dev\build_audio.py` (convert, copy check, seal); `--seal-only` after a
  SealedAudio rebuild.
- Wisp bodies (CPU): `python dev\wisp_body.py`, `python dev\make_body_preset.py`, then from the
  toolkit `python ScaledMonster.py --preset <this folder>\dev\bodies.json --game <game> --out <this folder>`,
  `python AssetMerge.py models --mod <this folder>`, `python dev\own_body_files.py`,
  `python dev\verify_body.py asm_wisp` (and asm_crystal, asm_omega).
- Check: `Test-D2RMod.ps1 -GamePath <game> -Mod <this folder>`.
- Plugin: `<game>\mods\Astral\plugin\build.bat`, `test\run_tests.bat`.
