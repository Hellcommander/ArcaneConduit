# Warlock: Eldritch Horror

Version **0.5.0**, 2026-11-29. Twenty horror skills patched into the Warlock's Eldritch tree,
**to the right of** everything already on that page. The harness passes (alone, with `onHit` off,
and together with Warlock Archetypes, Riftcaller, Void Magic, Necromancer: Acid Magic, Druid: Earth
Magic, Skill Modifiers and Skill Tab Layout). **Nothing has been seen in game.**

Source of the design: the horror-magic concept list (dread, fleshcraft, forbidden rituals, cosmic
terror) and the decision to put it into the Eldritch tree now that pages scroll. The body-horror
names from the second half of that list were preferred over the ghost and skeleton ones, so the
tree does not read as a Necromancer clone.

## 0.5.0 (2026-11-29): the five open cells

The five skills [DESIGN.md](DESIGN.md) designed (approved by the user: "Build as designed"):
**Vein Covenant**, **Skinwalker Form**, **Ritual of Pain**, **Harvest Soul** and **Call the Void**.
They add a second resource, **Souls**, next to Knowledge. Built on:

- **OnHit 0.3.0** (`<game>\mods\OnHit`): new skill routine **195** "Soul" (table `gains.txt`: pay
  life, give mana, restore, add or spend stacks, then a routine at a raised level and/or a buff)
  and table `safes.txt` (a stack kind's price heals while the player is in a state). New tables, not
  new columns, because the loader refuses a file that lacks a registered column. 82 logic checks.
- **Weather** (0.3.0+): Ritual of Pain's circle runs its Mark routine (172): a graded Pain mark that
  breaks at 8, and a plain mark with the Paladin auras' ally filter for the life steal.
- **OnKill**: a Soul wisp from every death in a Mind curse (one rule per curse state), and a feeding
  missile from every death in Pain.
- **BloodCost**: Vein Covenant's flat life cost when `onHit` is off.

Where the build differs from DESIGN.md's numbers, DESIGN.md's last section says so.

## 0.4.0 (2026-11-29): beside the tree, nothing replaced

0.2.0-0.3.1 put the skills in rows 7-12 under the stock skills and shipped six own pictures for
the scrolled page; those pictures hid whatever picture the page had (an icon theme's, another
mod's). Now:

- The skills sit in **rows 1-6, in two blocks of three columns right of the page's last used
  column**, found when the mod installs (alone: columns 4-9; with Skill Modifiers installed first:
  16-21). Mods installed later that look for free cells (Skill Modifiers does) go past them.
- Each block repeats the **Eldritch tab's own ten cells**, levels and arrows, so the page's own
  picture (stock or any theme's) frames them when the page is scrolled there.
- **No pictures, no own page, no tab changes.** The options "Own page behind Eldritch" and
  "Pictures for the scrolled Eldritch page" are gone; page 35 is free again. The retired pictures
  and their script are in `dev\retired`.
- Moving onto the stock cells changed four levels: Black Tongue 24 -> 18, Eyes in the Dark
  18 -> 12, Tentacles of the Deep 12 -> 1, The Crawling King 30 -> 24.
- Five cells are left for skills designed in [DESIGN.md](DESIGN.md) (Vein Covenant, Skinwalker
  Form, Ritual of Pain, Harvest Soul, Call the Void), **not built yet**. Their cells stay empty and
  the prerequisites that name them are left out until they are.

Points spent in 0.3.1 do not move with the skills' cells: use a new Warlock.

## 0.3.1 (2026-11-26): casts show again

Black Tongue were copied from Teeth and kept its client start routine (`cltstfunc 19`, the
Necromancer bone cast) while this mod clears `cltmissilec` (no stock bone flash). Routine 19
launches that missile, so the client asserts `nMissile >= 0` (`D2Client\src\Skills\SkillsNec.cpp:164`)
and skips the cast's client side: no visible missiles (seen in game on Void Magic's Corrosive
Pulse, 2026-11-26). mod.js now drops routine 19 from the rows it writes or changes that have no
`cltmissilec`, right before skills.txt is written; other mods' rows are left alone. Data only;
harness-clean, not seen in game.

0.3.0 added the **OnHit** plugin (`<game>\mods\OnHit`) with OnKill and RoutineSlots (see "OnHit"
below). 0.2.0 had the scrolled-page pictures that 0.4.0 removed.

## Where the skills are

On the **stock Eldritch page**, rows 1-6, right of the stock tree (and of other mods' cells).
Scroll the page right (drag, arrow keys or wheel; SkillTab4 0.13.0 or later). The install log
says which columns: `Eldritch Horror: Eldritch page, columns A-B`.

| Row | Level | Mind block | | | Flesh block | | |
|---|---|---|---|---|---|---|---|
| 1 | 1 | Whispering Shadows | | Eyes Beyond | Forbidden Knowledge | | Tentacles of the Deep |
| 2 | 6 | | Dread Mark | | | Creeping Rot | |
| 3 | 12 | Many-Mouthed Curse | | Eyes in the Dark | Vein Covenant | | Skinwalker Form |
| 4 | 18 | Madness | Black Tongue | | Ritual of Pain | Unmake Flesh | |
| 5 | 24 | | Harvest Soul | Cosmic Hunger | | Casket of Flesh | The Crawling King |
| 6 | 30 | | Call the Void | | | Become the Nameless | |

Each skill needs the one the stock arrow into its cell comes from (in the same block). None of
them needs a stock Eldritch skill. They count as Eldritch skills for "+X to Eldritch Skills".

**Known limits of the placement:** while the page is scrolled to a position between two blocks
the picture's frames do not line up with the cells; a mod installed later that places skills on
fixed cells of the Eldritch page right of column 3 can collide (the harness reports it).

## Needs

| Plugin | Version | Why |
|---|---|---|
| SkillTab4 | 0.13.0 or later | scrolls the Eldritch page sideways to the blocks. |
| OnHit | **0.3.0** (`<game>\mods\OnHit`) | with the `onHit` option: Knowledge stacks, the bolts' damage, the rot's mark, Cosmic Hunger's execute; Vein Covenant, Skinwalker Form's healing price, Souls, the ritual's healing and Call the Void's spending (routine 195, tables `gains` and `safes`). 0.2.0 loads the rest but not those. **Built 2026-11-29 (`dist\onhit.zip`), not staged.** |
| RoutineSlots | 0.1.0 | OnHit's routines 192 (Cosmic Hunger's maw) and 195 (Vein Covenant, the wisps, Call the Void). **With `onHit` on and RoutineSlots missing, Cosmic Hunger, Vein Covenant and Call the Void do nothing.** |
| OnKill | 0.1.0 | Creeping Rot's spores, Harvest Soul's wisps, the ritual's healing. |
| Weather | 0.3.0 or later | Ritual of Pain's circle (Mark routine 172): Pain, the break, the allies' life steal. Without it the circle does nothing. |
| BloodCost | 0.1.0, only with `onHit` off | Vein Covenant's flat life cost. |
| PetAI | 0.6.0 or later, optional | the Crawling King's dread. Without it the King is a plain tank. |

Use a new Warlock.

## Options

| Option | Default | |
|---|---|---|
| Use the OnHit plugin | on | Writes OnHit's `hits.txt` (7 rows), `stacks.txt` (1 kind, the next free number), `executes.txt` (1 row) and one OnKill rule. Off: no plugin rows; Forbidden Knowledge costs flat resistances as in 0.2.0 and Cosmic Hunger sheds its bites itself. |
| The Crawling King frightens crowds | on | Writes the PetAI rule. |
| +Skill scaling for bigger trees | on | As in the other page mods. |
| Testing: all skills at level 1 | off | As in the other page mods. |

## The skills and what they are built from

Fear is the stock `terror` state, the only state the curse routine turns into fleeing. It is a
curse, so it replaces another curse on the monster. The mod's own marks (Dread Mark, Unmake
Flesh) are not curses and stay on under one.

| Skill | What it does | Pieces |
|---|---|---|
| Whispering Shadows | A cloud at the cursor: Magic damage every 0.4 s for 3 s. When it ends, lesser monsters around it flee. | placed (28); standing missile with the periodic area strike (movement 39); its end runs the curse routine from the missile (hit 23 -> 30) |
| Dread Mark | A bolt that brands its victim and those touching it: less Magic and Physical resistance. | bolt; its strike runs the curse routine at the victim (hit 23 -> 30) with an own state |
| Many-Mouthed Curse | A seed plants a knot of mouths where it lands. Every second the knot screams: fear and a Defense loss around it, for 5 s and more. | bolt that plants a sub-missile (hit 11); standing missile that runs the curse routine from itself every 25 frames (movement 14) |
| Madness | A slow bolt through a line of enemies. Each one it touches, and those beside it, are confused. | passing bolt; every strike runs the confusion routine at the victim (hit 23 -> 61) |
| Black Tongue | A short fan of wide word-missiles (3 to 9) that pass through enemies, for Magic damage, and frighten monsters weaker than you. | fan (8); passing missiles with the fear hit (17) |
| Forbidden Knowledge | Passive: more Magic skill damage, less enemy Magic resistance. With OnHit: Knowledge stacks with a price (see "OnHit"); without: your own Fire, Lightning, Cold and Poison resistances go down as it grows. | passive stats with its own state; OnHit stack kind with the hidden buff `EH Knowledge` (18) |
| Creeping Rot | A slow spore through enemies. Every strike, and its landing, leaves a pool that poisons what stands near it. | passing bolt that plants a sub-missile per strike (hit 11); standing missile with the periodic area strike (39) and its own poison |
| Unmake Flesh | At the cursor: enemies lose Defense, attack speed and damage. No damage of its own. | placed (28) seed that ends at once and runs the curse routine (hit 23 -> 30) with an own state |
| Casket of Flesh | A bolt that closes a casket over what it strikes: Physical damage every 0.4 s with a stun longer than that, so what is inside cannot act. Bosses shrug stuns off. | bolt that plants a sub-missile (hit 11); standing missile with the periodic area strike (39) in a small radius |
| Become the Nameless | 20 s and more: large Magic damage bonus, movement and cast speed, and a life drain for as long as it lasts. | self buff (18) with a negative life regeneration stat |
| Eyes Beyond | Long self buff: faster cast rate, Magic resistance, light radius. | self buff (18) |
| Tentacles of the Deep | At the cursor: six limbs come up in a ring, rear for half a second, then slam: Physical damage and a stun. | placed (28) launcher; ring of unseen runners (hit 29); each plants a tentacle (hit 11) that ends in one area strike (39) |
| Eyes in the Dark | An eye at the cursor for 6 s and more. It fires a Magic bolt every quarter second, each turned on from the last, so its fire sweeps round. It does not aim. | placed (28); standing missile that sheds turning sub-missiles (movement 15) |
| Cosmic Hunger | A mouth that drifts away from you for 4 s and drags what is near its path along with it, for Magic damage. With OnHit it devours weakened ordinary monsters. | slow carrier that sheds a sub-missile every 6 frames (movement 26), or with OnHit runs routine 192 every 6 frames (movement 14), which makes the same sub-missile; each is one area strike that drags to its centre (39, result flags 69) |
| The Crawling King | A slow, sturdy pet (one). With PetAI it frightens the crowd around it. | summon routine (119), own monster row (clay golem's pet AI), own pet type, hidden dread skill (30) |
| Vein Covenant | Pays 20% of current life; 75% of it comes back as mana; +4 Knowledge (+1 per 5 levels) at once; 10 s of +15% (+3% per level) magic skill damage. 1 s delay. | OnHit routine 195 (`gains` row), which then runs this row as a self buff (18). Without OnHit: self buff + BloodCost 20 (+2 per level) life |
| Skinwalker Form | 30 s (+2 s per level): movement speed, life regeneration, magic damage on melee, -30% Defense. With OnHit Knowledge's price heals 5% of life instead of costing it. | self buff (18) with its own state; OnHit `safes` row for that state. A tint, no body yet |
| Ritual of Pain | A circle at the cursor for 8 s (+0.5 s per level). Every second each enemy inside gains Pain (-4% magic and physical resistance each); 8 Pain break into a burst of magic damage. Allies inside steal life. With OnHit a death in Pain restores 3% life and 2% mana. | placed (28) still circle, movement 14 -> Weather Mark (172) every 25 frames: a graded mark (carrier hit 23 -> 30 with `EH Pain` at level = Pain, `maxstacks` 8 -> `ehpainburst`) and a plain mark `EH Ritual Feast` (ally filter 73731, life steal); OnKill -> `ehritualfeed` -> 195 |
| Harvest Soul | Passive. A death in Dread Mark, fear, Unmake Flesh, confusion or Pain leaves a Soul (12 s after the last, up to 5 + level, 15 at most): +3% magic skill damage and +2% cast rate each, and 2% life and 3% mana. | OnKill rules (one per state, minions count) -> `ehsoulwisp` (movement 14 -> 195, once) -> OnHit kind 2, hidden buff `EH Souls` at level = Souls |
| Call the Void | A crack along the cast line (6 + half a level long); each segment strikes every 0.4 s and drags what it strikes to itself for 4 s (+0.2 s per level). Spends every Soul: +1 level each, at most +15. | OnHit 195 (`spend` Souls, `EH Souls Spent` ends the buff) -> the stock Fire Wall routine (24) at the raised level; maker on Fire Wall's movement (6); segments are periodic area strikes (39) with the drag flags (69) |

## OnHit (0.3.0)

**Damage that was missing.** Reading the game image for the plugin showed that the stock hit
functions 11 (make sub-missiles) and 23 (run a skill routine) answer "stop, no damage", and 17
(fear) answers "no damage" for a monster. So in 0.1.0/0.2.0 Dread Mark, Madness, Black Tongue,
Creeping Rot's spore and the mouth and casket seeds dealt **no damage** of their own when they
struck, and Madness and the spore stopped at the first enemy although they were meant to fly on.
With OnHit (hit function 61, which runs the row's own one first) they deal their damage and the two
fly on. Without the plugin they behave as before.

| Missile | Own hit | OnHit adds |
|---|---|---|
| Dread Mark's sigil | 23 (curse) | damage, Knowledge |
| Creeping Rot's spore | 11 (pool) | damage, flies on, routine 30 with `EH Rotting` at the struck enemy, Knowledge |
| Many-Mouthed Curse's seed | 11 (mouths) | damage, Knowledge |
| Madness bolt | 23 (confusion) | damage, flies on, Knowledge |
| Black Tongue's words | 17 (fear) | damage, Knowledge |
| Casket of Flesh's seed | 11 (casket) | damage, Knowledge |
| Eyes in the Dark's bolts | none | (damage and stop as before), Knowledge |

**Forbidden Knowledge stacks.** Each strike above gives the Warlock one Knowledge (at most one per
4 frames), shown as the hidden buff `EH Knowledge` at level = Knowledge, for 5 s after the last.
Cap 10 + 1 per Forbidden Knowledge level (30 at most); without the passive there is no Knowledge.
Each Knowledge: +2% magic skill damage. Past 9: Fire, Lightning, Cold and Poison resistance -2% per
Knowledge above 9. Past 14: every new Knowledge has 3% per Knowledge above 14 to cost 5% of current
life (never the last point), with a whisper (`ehwhisper`: the Terror look and a whisper sound). The
passive itself no longer costs resistances (the price came with the stacks).

**Creeping Rot spreads.** Every spore strike marks the enemy as rotting (`ehrotting`, the poison
green, 6 s and more). A rotting enemy that dies has 25% (+2% per level) to burst into four spores
(`ehrotburst`, OnKill rule), which rot what they pass through in turn.

**Cosmic Hunger devours.** The maw runs OnHit's execute every 6 frames: it makes its bite as before
and kills ordinary monsters within 4 yards below 10% (+1% per level, at most 30%) of their life.
Never bosses, super uniques, champions, uniques or minions. The kill is the game's own: experience,
drops, OnKill rules (rot) all happen.

## Left out of the concept list, and why

- **Forbidden Knowledge's** screen effects (whispers are in; portrait distortion and darkened
  screen edges are not: the game has no hook for them) and **curse effectiveness** per stack (no
  such stat).
- **Harvest Soul**: its life and mana per kill is what the stock Hex Siphon already gives; its
  damage stacks would be one more OnHit kind. Not built.
- **Grasping Dead, Living Nightmare**: skeleton arms and a spectre; replaced by Tentacles of the
  Deep and Eyes in the Dark.
- **Vein Covenant, Ritual of Pain, Skinwalker Form, Apocalypse of Madness, Call the Void**: not
  built. Three cells are free (rows 8 and 12 of the outer columns, row 9 of the middle).
- **Silence** (Black Tongue), **revealing hidden enemies** and **spell critical chance** (Eyes
  Beyond): the game has no such things.
- "Flesh Rot" is called **Creeping Rot** here: Darkness Magic already has a Flesh Rot, and skill
  names have to be unique across the page mods.

## Stand-ins

Every look is a stock missile's (Miasma cloud, Unholy Bolt, Andariel's poison bolt, rancid gas,
Bone Spirit, the curse ring, teeth, vine attack, the Abyss orb, the Rancor sigil...). The King
wears the Flesh Spawner's body. The two buffs on the Warlock only tint. Icons are stock Warlock
icons. Sounds are stock. Own effects, icons and sounds come after the skills work.

## Known gaps

- Routines 39 (periodic area strike, Abyss's) and the curse, confusion and fear routines run
  from missiles are taken from the stock rows and from reading the reference source; how they
  behave in these combinations is only known once tried.
- Fear lengths are divided on Nightmare and Hell (the game's own rule for fear).

## What to look for in game

1. Skill tree, Eldritch tab: scroll right past the stock tree (and Skill Modifiers' nodes, if
   installed). Two blocks of icons that sit in the page picture's own frames and arrows when a
   block fills the view; five frames stay empty (DESIGN.md). Nothing else on the page moved.
2. Whispering Shadows: a cloud for 3 s, damage ticks, then monsters run.
3. Dread Mark on one monster in a pack: it and its neighbours get the mark; they die faster.
4. Many-Mouthed Curse: mouths where the seed lands; monsters near it run off about once a second.
5. Madness through a line: monsters fight each other.
6. Black Tongue: a fan in front of you; lesser monsters run.
7. Creeping Rot: pools where the spore passed through monsters; poison on what stands there.
8. Unmake Flesh: the mark on a pack; they hit slower and softer.
9. Casket of Flesh: the victim stands still and takes damage until it ends.
10. Become the Nameless: the life globe drains while it lasts.
11. Tentacles: six strikes in a ring about half a second after the cast, stunning.
12. Eyes in the Dark: bolts sweeping round the spot.
13. Cosmic Hunger: monsters dragged along behind the drifting mouth.
14. The Crawling King: one pet; with PetAI, monsters around it flee now and then.

With OnHit, OnKill and RoutineSlots enabled (`d2rloader\logs\onhit.log` shows the rules loaded,
7 records armed, and the first strikes, stacks, prices and executes):

15. Dread Mark, Madness and Black Tongue now take life off what they strike; Madness and the rot
    spore fly through a line of enemies.
16. Knowledge: with Forbidden Knowledge learned, the Warlock takes on a tint while casting into a
    pack; magic damage climbs; the character sheet's resistances drop past 9 stacks; past 14 a
    whisper sometimes costs life. Stop casting 5 s: it all goes.
17. Creeping Rot: enemies the spore passed through turn green; when one dies, spores sometimes
    burst out of it.
18. Cosmic Hunger: wounded ordinary monsters near the maw drop dead; champions, uniques and bosses
    do not.

0.5.0 (OnHit 0.3.0, RoutineSlots, OnKill; Weather for the ritual; `onhit.log` shows `soul: ...`
lines, `weather.log` the `mark:` / `grade:` lines):

19. Vein Covenant: the life globe drops a fifth, the mana globe fills, the Knowledge tint shows at once.
20. Skinwalker Form with high Knowledge: the price lines in `onhit.log` say `safe` and the life
    globe rises instead of falling.
21. Ritual of Pain: enemies left in the circle turn the curse colour and burst after 8 seconds;
    party members inside heal when they hit (if not, the ally filter does not reach friends: see
    DESIGN.md's checks).
22. Harvest Soul: kill a Dread-Marked or frightened monster: a pale wisp, the Souls tint, faster
    casting.
23. Call the Void with Souls: a longer crack than without; monsters walking into it stick to it.

## Rebuild

```
$g = '<game>'; $m = '<this folder>'; $t = '<toolkit>\Tools\DiabloII'
python "$t\StockRows.py" --game $g $m
& "$t\Test-D2RMod.ps1" -GamePath $g -Mod $m
& "$t\Test-D2RMod.ps1" -GamePath $g -Mod $m -Config 'onHit=false'
```

The mod has no pictures to rebuild. A combined run with Skill Modifiers (before and after this
mod) shows that the blocks go past its nodes: the install log names the columns.
