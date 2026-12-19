# Amazon: Blood Magic

Gives the Amazon's Passive and Magic tab a second page of 10 new skills, **Blood Magic**: spells paid in
life AND mana that grow with Energy. The stock 30 Amazon skills are untouched; the Amazon then has 40
class skills. Version 0.3.0.

Every blood spell costs mana as usual plus life, deals magic damage and gains +1% damage per point of
Energy (the character's total, items included). The thrall's damage and life and the passives count
Energy too, so the page is for an Amazon who puts points into Energy. A blood spell is refused when she
has no more life than its life cost, so it never kills her; her stock skills cost only mana. Each skill
starts from what a monster does and changes how it is delivered and its numbers; none is a copy of a
player skill or of a monster skill as the monster uses it.

## Requirements

- D2RMM with D2RLoader plugin support (written for the D2RMM Custom 2.0.2 install).
- Diablo II: Resurrected 3.x. Reign of the Warlock compatible; the expansion is not needed (mod.json).
  Both the Reign of the Warlock tables (`global\excel`) and the classic-rules tables
  (`global\excel\base`) are patched.
- D2RLoader plugin **SkillTab4 0.4.0 or later** (page 13 needs the 4-15 range). The SkillTab4 README notes
  that on the Steam copy of the game, builds that insisted on build name 95032 refused to load, and that
  since 0.4.1 the build name is only logged. Docs:
  `D:\games\Steam\steamapps\common\Diablo II Resurrected\mods\SkillTab4\README.md`.
  Without it the skills exist but nothing shows them.
- D2RLoader plugin **BloodCost** (0.1.0 is the only build) for the life costs. Without it the blood
  spells cost only mana. Docs: `D:\games\Steam\steamapps\common\Diablo II Resurrected\mods\BloodCost\README.md`.

## Install

1. Put the `AmazonBloodMagic` folder in D2RMM's `mods` folder and enable **Amazon: Blood Magic**.
2. In D2RMM: Plugins > Refresh, enable **SkillTab4** and **BloodCost**.
3. Install mods with the game closed, then launch.
4. Check the logs in `d2rloader\logs\`: `skilltab4.log` must say the skill tree was patched;
   `bloodcost.log` must say the skill cost routine was wrapped and how many life costs were loaded
   (7 per table set from this mod).

Load order: install after any mod that replaces `skills.txt`, `skilldesc.txt`, `missiles.txt`,
`monstats.txt`, `pettype.txt`, `states.txt` or `skillstreepanelhd.json` whole; this mod appends rows to
whatever tables it finds. The BloodCost table it writes
(`global\excel\d2rloader\bloodcost\costs.txt`, and the same under `global\excel\base\`) stores skill row
numbers, so mods that insert or remove `skills.txt` rows must run before it. Other mods may add rows to
the same table. Running the mod twice is harmless (it skips tables that already have its skills).

## Options

| Option | Default | What it does |
|---|---|---|
| Testing: all skills at level 1 (`testMode`) | off | Every skill of the new page needs only character level 1 and no prerequisite skills, so the tree can be tried on a new character. Turn it off for normal play. |

## Skills

### Blood Magic (page 13, behind Passive and Magic)

Each skill sits in the tree cell of a stock Passive and Magic skill and takes that skill's level
requirement, prerequisites (mapped to the new skills) and icon. Blood Star and Leech Bolt also need Blood
Pact. Durations are in frames in the code; 25 frames = 1 second. Every spell's synergies also include
+1% damage per point of Energy; "SM" = Sanguine Mastery.

| Skill | Tree cell | Req. level | Needs | Cost (mana + life) | What it does | Synergies |
|---|---|---|---|---|---|---|
| Blood Star | Inner Sight | 1 | Blood Pact | 2 + 3 | A spread of 2 to 5 stars of blood that pass through enemies. | Leech Bolt 10%, SM 8% |
| Blood Pact | Critical Strike | 1 | - | passive | +Life %: 3 per level plus 1 per 4 Energy, at most 150. Its tooltip also says blood spells cost life as well as mana. | - |
| Leech Bolt | Dodge | 6 | Blood Pact | 4 + 4 | A clot of blood that bites the first enemy it meets and brings the life it takes back to you. | Blood Star 10%, SM 8% |
| Blood Rain | Slow Missiles | 12 | Blood Star | 8 + 10 (+1/level) | Blood falls on the chosen spot and stays as a pool that hurts whatever stands in it (3 s + 0.12 s/level). 1 s casting delay. Right only. | Blood Star 8%, SM 8% |
| Bloodthirst | Avoid | 12 | Leech Bolt | passive | Life after each kill: 3 per level plus 1 per 10 Energy. Replenish Life +2 per level. | - |
| Exsanguinate | Penetrate | 18 | Blood Pact | 8 + 12 (+1/level) | A ring of blood bolts bursts from you and passes through the enemies close by. | Blood Star 6%, Leech Bolt 6%, SM 8% |
| Sanguine Orb | Dopplezon | 24 | Blood Rain | 10 + 14 (+1/level) | A slow, heavy orb of blood that rolls through enemies and hits each one again and again while it touches them (lives 60 + 1/level frames). | Blood Rain 6%, Blood Star 6%, SM 8% |
| Vein Lash | Evade | 24 | Bloodthirst | 10 + 12 (+1/level) | A lash of blood that leaves a line of barbs behind it which cut whoever crosses. | Exsanguinate 6%, Leech Bolt 6%, SM 8% |
| Blood Thrall | Valkyrie | 30 | Sanguine Orb, Vein Lash | 25 + 40 | Summons one vampire that follows you, stands off and throws bolts of blood. Its damage +10%/level and life +15%/level, each plus 1% per 2 Energy. Casting delay 15 frames. Right only. | Leech Bolt 8%, Sanguine Orb 8%, SM 8% |
| Sanguine Mastery | Pierce | 30 | Exsanguinate | passive | +8% damage per level to every blood spell (as a synergy) and +5 Energy per level. | - |

Mana costs do not grow with level. Life cost at level n = base + (n - 1) x the per-level amount.
"+X to Passive and Magic Skills" items also raise the Blood Magic skills.

### Notes per skill

- **Blood Star**: the Succubus' Blood Star, thrown as a fan (PrimePoisonball's fan) instead of one,
  piercing, carrying the skill's damage instead of her attack's.
- **Leech Bolt**: the Ghoul Lords' fire skull (the vampires' missile, hit function 31), as magic; the
  life it steals comes to you.
- **Blood Rain**: the Ghoul Lords' meteor (VampireMeteor), falling more than twice as soon and leaving a
  pool of blood instead of fire.
- **Exsanguinate**: the Greater Mummies' Unholy Bolt, thrown as a full ring (Baal Nova's ring), slower
  and piercing.
- **Sanguine Orb**: Mephisto's orb at a third of the speed, living much longer, not bursting.
- **Vein Lash**: the lightning bats' bolt and its trail of sparks, as blood and magic, the trail lasting
  three times as long.
- **Blood Thrall**: a Ghoul Lord bound as a pet on the GenericPet AI (tuned as the Druid mod's Serpent
  Guard), summoned through the Druid wolves' summon function. Its only attack is its own skill,
  `BLD Thrall Bolt` (the vampire fireball made magic), which it gets at the summoning skill's level and
  which shares Blood Thrall's synergies and the Energy bonus. Own pet type copied from the Valkyrie's.
- **Passives**: each has a passive state of its own (a copy of the Amazon's Pierce state, which shows
  nothing); without one the game applies no passive stats.

## Compatibility

- Uses SkillTab4 page **13** (widget `Tab13`). Page numbers are shared by all mods; see the table in the
  SkillTab4 README.
- No game file is replaced whole. Tables, `hd\missiles\missiles.json`, `hd\character\monsters.json`, the
  string files and `global\ui\layouts\skillstreepanelhd.json` are read and extended. The files in this
  folder's `hd\` are new files under `hd\vfx\particles\bld\` and `hd\vfx\textures\bld\`.
- Adds 10 class skills, one classless monster skill, one monster (`bldthrall`), one pet type, three
  passive states, and rows in the BloodCost table.
- Stops with an error if a skill, missile or state with one of its names already exists.
- Mods that rework the class trees (total conversions such as Reimagined, VanillaDeluxe or
  Frankenstein, converted with the toolkit's `Convert-D2RDataMod.ps1`) work since 0.3.1: each new
  skill takes its slot skill's tree cell, level, prerequisites and icon; if another mod moved or
  removed that skill, it takes the skill now in the stock cell, else another skill of the parent
  tab, else an empty cell (`placeOnTree`, written into `mod.js` by the toolkit's `TreePlacement.py`;
  the D2RMM log names each such case). Prerequisites that no longer lead to a skill of the page are
  left out. Install the conversion above this mod. On the plain game nothing changes.
- Since 0.3.2 the rows the new skills, descriptions, missiles, states, monsters and pet types are
  copied from are the plain game's (`STOCK_ROWS` in `mod.js`, written by the toolkit's
  `StockRows.py`), so a conversion's edits to those stock rows no longer leak into them. With
  Frankenstein, the Blood Thrall used to get its bigger groups and lower experience. The tree
  placement above still follows the conversion.
- Graphics: every missile has an HD effect of its own (`hd\missiles\bld_fx_*.json`), built from the
  game's particle files with pictures drawn by `dev\build_effects.py`; how the particles move is still
  the source effect's. With classic graphics the missiles show the classic sprites of the monster
  missiles they come from. Only the HD skill tree layout (`skillstreepanelhd.json`) gets the new tab.
- Keyboard and mouse layout only: the controller layout does not get the tab.
- Icons are the stock icons of the parent cells.

## Saves and removal

An Amazon saved with this mod loses her points in the new skills if she is loaded without it.

## Status

- 0.3.2 (2026-11-14): template rows from the plain game (see Compatibility). Checked offline: on the plain game the output is byte for byte 0.3.1's (test mode on and off); with Frankenstein above it the new rows equal the plain game's apart from tree placement, max level and InTown. Not seen in game.

Seen in game 2026-11-14 (from `mod.js`):

- Energy in a skill calc works: tooltips count the character's Energy.
- BloodCost: Blood Star took 3 life and its mana per cast (life orb 157 -> 154).
- Passives need a passive state; with one, Blood Pact raised life.

Not seen yet:

- The refusal at low life, and the life costs of the other six spells.
- Monster missiles fired by a player, above all Leech Bolt's hit function 31 (the Ghoul Lords' life
  steal), which has only healed a monster.
- Blood Rain's shorter fall, Vein Lash's bolt launched by a player, Exsanguinate's ring of Unholy Bolts,
  Sanguine Orb as a slow piercing orb.
- Blood Thrall: a Ghoul Lord on the GenericPet AI, summoned by a non-Druid through the wolves' summon
  function.
- The authored looks, and the position of the page label (the `rect` near the end of `mod.js`).

## For developers

- The `<stock-rows-code>` and `<stock-rows>` blocks of `mod.js` are written by the toolkit's
  `StockRows.py` (`python "D:\games\Ai assisted toolkit\Tools\DiabloII\StockRows.py" --game <game>
  <this folder>`). It runs the mod on the plain game with every option value to find the rows it
  copies; rerun it after a game patch or when a skill starts from another monster skill or missile (`--check` only reports).
- `dev\build_effects.py` draws the textures (shapes and colour ramps) with numpy and Pillow, decodes the
  game's particle files with the toolkit's `PopcornBaked.py`, points their renderers at the new pictures
  and writes them under new names. Run it from the mod folder: `python dev\build_effects.py`. Needs
  numpy, Pillow, the toolkit (`D:\games\Ai assisted toolkit\Tools\DiabloII`) and the game folder
  (`D2R_PATH`, default the Steam install). It writes:
  - `hd\vfx\textures\bld\*.texture` and `hd\vfx\particles\bld\*.particles`,
  - `dev\preview_textures.png`: a preview sheet of the drawn textures,
  - `dev\authored_effects.report.json`: what was changed in each particle file,
  - the `AUTHORED` block in `mod.js` (do not edit it by hand).
- Offline check with the toolkit harness (runs `mod.js` against the game's tables with a mock D2RMM and
  checks every reference):

  ```powershell
  & 'D:\games\Ai assisted toolkit\Tools\DiabloII\Test-D2RMod.ps1' -GamePath 'D:\games\Steam\steamapps\common\Diablo II Resurrected' -Mod '<D2RMM>\mods\AmazonBloodMagic'
  ```
