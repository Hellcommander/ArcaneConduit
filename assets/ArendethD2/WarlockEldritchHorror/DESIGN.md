# Warlock: Eldritch Horror: the five open cells (design, not built)

Status 2026-11-29: **approved ("Build as designed") and built in 0.5.0**, with OnHit 0.3.0. The last
section lists where the build differs. Harness-clean; nothing seen in game. Their places follow the Eldritch tab's stock arrows, so the page's own
picture frames them.

| Cell | Level | Skill | Needs | Leads to |
|---|---|---|---|---|
| Flesh r3 c1 | 12 | **Vein Covenant** | Forbidden Knowledge | Ritual of Pain |
| Flesh r3 c3 | 12 | **Skinwalker Form** | Tentacles of the Deep | The Crawling King |
| Flesh r4 c1 | 18 | **Ritual of Pain** | Vein Covenant | Become the Nameless |
| Mind r5 c2 | 24 | **Harvest Soul** | Black Tongue | Call the Void |
| Mind r6 c2 | 30 | **Call the Void** | Madness, Harvest Soul | none (the Mind capstone) |

The concept list's line for each skill is quoted first. Each skill then gets its nearest stock
skill, what only it does, how it is built, and what still has to be checked in game.

## The thread through all five: Knowledge and Souls

The tree already has one resource: **Knowledge** (OnHit stacks from Eldritch strikes, +2% magic
damage each, with a rising price past 9 and 14). These five skills add a second resource and
give both something to do:

- **Knowledge** builds fast and hurts you. Vein Covenant buys it with life. Skinwalker Form turns
  its price into healing while the form lasts.
- **Souls** (new, from Harvest Soul) build slowly, only from kills of cursed enemies, and do no
  harm. Call the Void spends them all at once.

So the Flesh block is "pay life to go faster", and the Mind block is "curse, kill, harvest,
release".

## Plugin work this needs (OnHit 0.3.0)

Everything that tables cannot do goes into the existing OnHit plugin, not into table tricks:

1. **Skill routine 195 "Soul"** (RoutineSlots; 193 and 194 are taken by Astral and Skill
   Modifiers since 0.3.0 was written). One routine, one table `gains.txt`, one row per calling
   skill. It runs as a skill's `srvdofunc` or from a missile (movement 14, `Param2` 195; the
   effects go to the missile's owner).

   | Column | |
   |---|---|
   | `skill` | calling skill row |
   | `paylife` | % of current life taken (never the last point; 0 = none) |
   | `manafrompaid` | % of the life paid given back as mana |
   | `life`, `mana` | % of maximum life / mana restored |
   | `kind`, `add`, `addper` | stacks of a stacks.txt kind added (base + per level) |
   | `spend` | a stacks.txt kind whose stacks are all taken |
   | `missile`, `levelper` | missile made after (cursor or unit), at level + spent stacks x `levelper` |
   | `buff` | skill row run with routine 18 on the owner afterwards (0 = none) |

2. **stacks.txt: `safestate`, `safelife`.** While the owner is in `safestate`, a price roll that
   would cost `risklife` % of life heals `safelife` % instead (the whisper still plays).

3. **stacks.txt: a kind may have no `gate` hit source.** Souls come only from routine 195, not
   from hits.txt rows. This already works (a kind needs no hits row), only to be confirmed.

Tested in OnHit's `test_logic.cpp` like the other routines: clamps, never the last life point,
spend of an empty kind, level cap.

## Vein Covenant (Flesh r3 c1, level 12)

> Sacrifice a percentage of life. Converts life into mana. Temporary spell power bonus.
> Risk-reward playstyle.

- **Nearest stock:** none for the Warlock. The game's only life-for-mana trade is the Succubi's
  Blood Mana curse (state 114: all costs from life). Among the page mods, Amazon Blood Magic and
  Sanguimancy pay *skill costs* in life (BloodCost plugin).
- **Only it does:** pays a **share of current life** (not a flat cost), gives part of it back as
  mana, and **jumps the Knowledge stacks** at once. One cast puts you near Knowledge's price
  zone, so it is a deliberate step into danger, not a free refill.
- **Values:** pays 20% of current life; 60% (+3% per level, at most 120%) of that comes back as
  mana; +4 Knowledge (+1 per 5 levels); then a 10 s buff, +15% (+3% per level) magic skill
  damage. No mana cost, 1 s delay so it cannot be spammed into a full Knowledge bar.
- **Built from:** `srvdofunc` 195 (pay, mana, Knowledge, buff); hidden buff skill with routine 18
  and its own state for the damage. Look: the Blood Boil cast overlay on the Warlock (stand-in).
- **Without OnHit:** a BloodCost life cost (flat, 15% of a level-12 Warlock's life) and only the
  buff; no mana, no Knowledge.
- **Trade-off:** low life plus high Knowledge is exactly when Knowledge's life price rolls. Pairs
  with Skinwalker Form (price heals) and Ritual of Pain (kills heal).

## Skinwalker Form (Flesh r3 c3, level 12)

> Transform into an eldritch abomination. Increased movement speed, life regeneration, melee
> magic damage. Visual: twisted flesh-covered demon form.

- **Nearest stock:** Werewolf / Werebear (Druid shapeshifts), Quill Rat form (Form Casting
  mod). Those change the body and the skill list.
- **Only it does:** a **caster's** form. It keeps every Warlock skill and it **inverts the price
  of Knowledge**: while it lasts, a price roll heals 5% of life instead of costing 5%. It is the
  skill that makes high Knowledge safe, for a while, and it pushes the Warlock into melee range
  (the magic melee damage and the life regeneration reward standing in the crowd).
- **Values:** 30 s (+2 s per level). +25% (+2%) movement speed, +1% of life per second
  regeneration (+0.1% per level), 5-12 magic damage on melee (+3-6 per level), and **-30%
  Defense** (twisted flesh, no armour). Recast refreshes.
- **Built from:** self buff (routine 18) with its own state (`ehskinwalker`) and aurastats;
  OnHit stacks `safestate` = that state. **No body change:** a real form needs its own player
  body (model, rig, all animation modes), which by the "no stock creature in new ones" rule is
  own asset work. Until then the look is a flesh-red overlay and tint on the Warlock (stand-in),
  said so in the skill text.
- **Check in game:** that the Knowledge price uses the plugin's heal path (log `risk: ... safe`).

## Ritual of Pain (Flesh r4 c1, level 18)

> Creates a cursed circle. Enemies inside take increasing damage. Allies gain life steal while
> standing within. Dark-red occult visual effects.

- **Nearest stock:** Sigil of Rancor (the Warlock's own placed sigil: a flat damage and attack
  rate change in an area) and Amplify Damage (flat resistance loss). Both are flat.
- **Only it does:** the curse **grows the longer an enemy stays in the circle**, and at full
  strength it **breaks**: a burst of magic damage and the stacks start over. Allies inside get
  life steal. Kills of marked enemies heal the Warlock.
- **Values:** a circle 4 yards across for 8 s (+0.5 s per level). Every second each enemy
  inside gains one Pain (lasts 3 s since the last): -4% physical and magic resistance per Pain.
  At 8 Pain it breaks: 40-60 magic damage (+12-16 per level) on that enemy, Pain back to 0.
  Allies (you, party, pets) inside: 6% (+1% per 2 levels, at most 20%) life steal, 1 s long,
  renewed every second. A marked enemy that dies heals you 3% of life (and 2% of mana).
- **Built from:** placed (28) still circle missile, movement 14 with `Param2` 172 every 25
  frames: Weather's **graded mark** (0.3.0+: carrier at level = Pain, `maxstacks` 8,
  `breakmissile` the burst). A second mark rule of the same skill with an **ally aura filter**
  puts the life steal state on friends in range. OnKill rule (victimstate = Pain state) makes a
  one-frame missile that runs routine 195 (life 3, mana 2).
- **Check in game:** whether the curse routine (30) run by Weather's rule really puts a state on
  allies when the skill's `aurafilter` says allies. If it does not, the life steal falls back to
  the Warlock only (a self state renewed by the circle while the Warlock stands in it, via a
  third rule with `bonus` = being inside). The Pain state is not a curse-flagged state, so it does
  not knock Dread Mark or Unmake Flesh off.

## Harvest Soul (Mind r5 c2, level 24)

> Steal fragments of enemy souls. Restores mana and life on kill. Grants temporary damage
> bonuses. Stacks multiple times.

- **Nearest stock:** Hex Siphon (the Warlock's: life after each kill). Life and mana per kill on
  its own would be a copy of it.
- **Only it does:** only **kills of cursed enemies** count (Dread Mark, Many-Mouthed Curse,
  Unmake Flesh, Madness's confusion, Ritual's Pain), and each one leaves a **Soul**: a stack that
  lasts, gives damage, and is spent by Call the Void. So the Mind curses become the way to
  harvest, and the passive asks you to curse first and kill second.
- **Values:** passive. A kill of a cursed enemy: 1 Soul (lasts 12 s since the last one, at most
  5 + 1 per 4 levels, 15 at most), +2% of life and +3% of mana. Each Soul: +3% magic skill damage
  and +2% cast rate. Souls never cost life (unlike Knowledge).
- **Built from:** OnKill rules, one per curse state (`victimstate`), each making a small soul
  wisp at the corpse (still, one frame, movement 14 with `Param2` 195: Soul +1, life 2, mana 3).
  The Souls kind is a stacks.txt kind with no hits row; its buff is a hidden skill (routine 18,
  level = Souls) like `EH Knowledge`. Look: a pale wisp rising from the corpse (stand-in).
- **Without OnHit:** nothing (the passive then only shows its text). Said in the option text.

## Call the Void (Mind r6 c2, level 30)

> Creates fractures in reality that damage anything crossing them.

- **Nearest stock:** Fire Wall (Sorceress), Ring of Fire (Warlock): a line or ring of standing
  fire that burns what crosses it.
- **Only it does:** the fracture **holds what crosses it** (each strike drags the victim back to
  the crack, as Cosmic Hunger's maw does), so a crowd that walks into it piles up on the line;
  and casting it **releases every Soul**: each Soul adds a level to that cast (at most +15), so
  a full harvest makes one great fracture instead of many small ones.
- **Values:** a line 6 yards long across the cast direction, 4 s (+0.2 s per level). Each
  segment strikes every 0.4 s for 30-45 magic damage (+9-13 per level) and drags to its centre.
  25 mana, 1.5 s delay. With 0 Souls it is a plain, weak fracture.
- **Built from:** `srvdofunc` 195 (`spend` Souls, then make the wall `missile` at level + Souls);
  the wall maker uses the stock Fire Wall maker's movement (read from the stock row at install,
  not a guessed number); its segments are still missiles with the periodic area strike (39) and
  the drag result flags Cosmic Hunger's bite already uses. Look: a black-violet crack with the
  Abyss orb's colours (stand-in).
- **Check in game:** that a segment made by a maker keeps its own level (the bonus levels) and
  that the drag pulls to the segment, not to the wall's start.

## What changes in the tree

- Become the Nameless then needs Ritual of Pain (and Casket of Flesh), The Crawling King needs
  Skinwalker Form: the prerequisites already in mod.js, dropped today because those skills do not
  exist yet.
- 20 skills in all; save size and +skill scaling as for the other page mods.
- New strings, two states for Souls and Pain, one for Skinwalker and one for the ally life steal,
  four hidden skills (Vein Covenant buff, Souls buff, two Ritual marks), five missiles (pact look,
  ritual circle, Pain carrier and burst, soul wisp, fracture maker and segment).

## Not in this design

- A real Skinwalker body (own asset work, after the skills work).
- "Allies gain life steal" for allies outside the circle (the concept says within).

## As built (0.5.0), where it differs from the above

- **Plugin tables.** The `safestate` / `safelife` stacks.txt columns became their own table,
  `safes.txt` (`kind`, `state`, `life`): the loader refuses a file that lacks a registered column, so
  new stacks.txt columns would have broken every file written for 0.2.0. `gains.txt` got three more
  columns than planned: `once` (a movement-14 missile calls the routine every frame; the wisps and the
  feeding missile must count once), `addevery` (stacks per level step) and `clearbuff` (a skill with
  the same state and a 1-frame length, run after a spend, so the spent Souls' buff ends at once,
  the trick Weather's marks use). `routine` runs from the casting unit with the calling skill, so Call
  the Void goes through the stock Fire Wall routine with its own missiles.
- **Vein Covenant:** 75% of the life paid comes back as mana at every level (a gain row has one number,
  not a per-level formula). Without OnHit: 20 (+2 per level) life through BloodCost.
- **Skinwalker Form:** regeneration is flat (20 + 4 per level, in 1/256 life per frame: about 2.3 to
  10 life per second), not a percent of life (the game has no percent regeneration stat on a buff).
  Magic on melee: 5-12 +3-6 per level.
- **Ritual of Pain:** the circle's radius is 5 subtiles (a bit over 3 yards), not 2. The burst's
  damage is Ritual of Pain's own row (40-60 magic, +12 to +20 per level by bracket), so the tooltip
  shows it. Cast delay 2 s, 22 mana.
- **Harvest Soul:** cap 5 + 1 per level (15 at most), not + 1 per 4 levels (a stack kind's cap grows
  by whole stacks per gate level). Pain also counts as a curse, and kills by your pets count. A death
  in two of the curses leaves two Souls (one OnKill rule per curse state).
- **Call the Void:** the crack is 6 + half a level long (the maker's range; more levels from Souls
  make it longer too), segments strike for 30-45 magic (+9 to +17 per level by bracket). 25 mana
  (+1 per level), 1.5 s delay.
- **Icons:** stand-ins from the stock Warlock sheet (20, 34, 38, 40, 42). Own icons and looks are
  queued for the next art round (`dev\ART_QUEUE.md`).
