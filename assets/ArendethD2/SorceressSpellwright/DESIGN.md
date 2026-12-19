# Spellwright: design

The user's design (2026-11-17 to 2026-11-21). What the user said is marked **user**; my readings and
choices are marked **mine** until the user confirms them.

## The core (built: plugin 0.3.0, mod 0.2.0)

- **user** Spells put keyed effects on the caster; a Formula skill consumes a fixed number of them at
  random; the unordered set of keys picks a hand-authored result spell that exists only as that
  formula's outcome. A wild surge is only the fallback when no result is set.
- **user** A spell crafter and modifier like the Spellsmith (StarCrawlers), not a wild mage.
- **user** Keys are a whitelist by name (`keys.txt`): vanilla and other mods' effects can be keys.
  Auras, passives, item states and shrine effects are never consumed.
- **user** Sorceress page behind Fire; keys Power, Focus, Burn, Frost, Shock; too few keys = consume
  what is there and surge; "you can add more results" (Transmutation, Resonant Formula).

## Additions asked for on 2026-11-21

**user, the goal (2026-11-21): "goal is to be fun, interesting, and chaotic".** This is newer than the 2026-11-17 "not a wild mage, no chaos on top": chaos is welcome now, built on the crafting core.

**user**, in their words: "spellwright spell buffs (that get consumed per cast of the stacks) that let
you alter resulting skills", "a buff/debuff based spell that gives you random buffs or debuffs with
chance of triggering wild surges that can be beneficial, neutral or harmful", "a high level spell
maybe last tier that casts wild surges and uses the buffs and debuffs on targets based on a random
selection of them on the target(s) to trigger spellwright spells with mod support".
Answers to my questions: riders = "stuff like making spells chain etc like my spellsmith ... basically
reshape how the skill behaves"; the chaos spell = "based on stuff on the enemy you can also use a
different recipe list and ... triggering monster spells on monsters to make it more unique"; the last
tier works on every enemy in an area; surge odds are set by the table rows. To the list of extra
ideas I offered: "all maybe" (all of them go in for now; any can still be cut).

### 1. Riders: stacking buffs that reshape the result spell

Page skills put a rider on the caster with stacks. **mine:** every Formula cast spends one stack of
each rider the caster has; riders combine (as a Spellsmith stance and load do).

| Rider | The result spell ... | From |
|---|---|---|
| Chain | goes off on the target, then jumps to up to N more enemies | Masterwork |
| Nova | goes off all around the caster, wider and weaker | Nova Form |
| Lob | is thrown in an arc and goes off where it lands | Lobbing Arm |
| Buried | is planted as a trap that goes off when an enemy comes near | Buried Charge |
| Shell | rides a carrier that walks to the nearest enemy | Kindled Shell |
| Loosed | wanders, goes off on whatever it meets (the caster too); a small chance of a monster echo | Loosed Spell |
| Hammer | goes off where the weapon strikes, with its reach and knockback | Hammer Form |
| Stoked / White Heat | is cast stronger / cuts through resistance | Stoked, White Heat |
| Echo | goes off again a moment later at the same spot | Elin Echo |
| Split | splits into 2-3 weaker copies that fan out | Elin Splitter |
| Delay / Rune | waits a few seconds, bigger when it goes | Elin Delayed Rune |
| Ricochet | bounces, changing direction each time | Chaos Weaving |
| Orbit | circles the caster, goes off on what it touches | Chaos Weaving |
| Siphon | gives mana back per enemy hit | Chaos Weaving Lifeleak |
| Inverted | heals the caster instead of harming | Elin Invert |
| Quench / Kindle | swaps its element | Quench |
| Overcharge | far stronger, the caster takes a share | Chaos Weaving |
| Brittle | leaves a keyed debuff on what it hits (fuel for the enemy-side spells) | Chaos Weaving seeding |

### 2. The chaos spell (cast at an enemy)

- **user** Reads what is on the enemy, has its own recipe list, can trigger monster spells on
  monsters; random buffs or debuffs with a chance of wild surges (beneficial, neutral or harmful,
  odds per table row).
- **mine** Outcomes: a random buff or debuff on the caster; Turncoat (the enemy fights for you
  briefly); Monster echo (it casts one of its own monster skills at its allies); Borrowed spell (you
  cast one of its monster skills at it); Swap (trade places, it is rooted); Steal (one of its buffs
  moves to you); Mirror hex (its attacks hit itself).

#### 2a. Bedlam (2026-11-29: approved by the user, "Yes, build it"; built as mod 0.5.0 + plugin 0.6.0, offline only)

As built, where it differs from the proposal below (mine, while building):
- It runs on routine 184 like every Formula skill (a casts.txt row plus chaos.txt rows), not a new
  routine slot.
- Turncoat is the game's confuse (routine 61, stock `confuse` state: it attacks whatever is near,
  its kin included), not Conversion: Conversion's routine 79 is a melee attack that converts on hit,
  which a carrier missile cannot swing. Mirror Hex is the stock `ironmaiden` state with its own
  reflect share (calc1). Both keep the stock curse overlays on the enemy.
- Steal gives the matching page glyph (Rime, Kindle, Galvanize, Glyph of Focus, Glyph of Power) at
  Bedlam's level: its key, its boon and its price.
- Spread is a contagion burst (frost / flame / plague) at the enemy and every enemy near it.
- Tables: raw, frost, fire, venom, daze, mind, rupture (Chill+Burn), shatter (Chill+Daze), fester
  (Venom+Hex), madness (Daze+Hex); other pairs use one of their keys' tables. mod.js CHAOS_TABLES.
- Cell 2,4 (a fourth column; the page scrolls), level 6, after Galvanize: low levels are the wildest.
- Hex on enemies now also counts Transmutation's banes and the confuse / iron maiden curses.

#### Proposal as approved

**The idea in one line:** a single-target spell that reads the enemy and rolls a chaos table, where
what you put on the enemy first decides which table rolls. So the chaos is steered by the crafting
core: setting up the enemy is the skill, the roll is the fun.

**How a cast goes** (plugin, one new routine from the RoutineSlots range 191-446):
1. Cast at an enemy. The plugin reads its enemy keys (`targetkeys.txt`: Chill, Burn, Venom, Daze, Hex,
   plus Weather's marks) and draws up to 2 of them. Those are consumed (your ailments are the fuel).
2. The drawn keys look up a row in `chaosrecipes.txt` (its own recipe list, as the user asked). A row
   names a **chaos table**. No keys on the enemy = the `raw` table: the wildest, most bad rows.
3. That table rolls one outcome by weight. Each row is marked good / neutral / bad and has its own
   weight, so the odds sit in the table rows. Spellcraft moves weight from bad to good rows.
4. A surge roll on top (the cast's `chaos` %), from the existing wild rows.

**The outcomes** (actions the plugin carries out; each row picks one, with values):

| Outcome | What happens | Engine route | Kind |
|---|---|---|---|
| Monster echo | The enemy uses one of its OWN monster skills (random filled Skill1-8 slot) at its nearest ally | `UseSkill` 0x4A7BC0 as PetAI does + `FindNearestUnit` 0x3B28D0 | good |
| Turncoat | It fights for you for a few seconds | stock Conversion routine run at it (carrier, as Convergence does) | good |
| Mirror hex | Its attacks hurt itself | curse state like Iron Maiden, data only | good |
| Steal | One key on it is torn off and becomes YOUR Formula key (Chill -> Frost, Burn -> Burn, Daze -> Focus, Hex -> Power, Venom -> Shock) | `RemoveState` (have it) + the glyph key state on you | good |
| Swap | You and it trade places; it is rooted briefly | `TeleportUnit` 0x491CA0 (WarlockPact) | neutral (can put you in the pack) |
| Fickle boon | A random buff on you from a list (speed, mana, cast rate, a key) | states from a list | good / neutral |
| Backfire | A random debuff on you (slow, lower resists, mana burn) | states from a list | bad |
| Spread | The keys it had jump to every enemy near it | state copy | good |
| Feed it | It gets a buff (might, speed, heal some life) | states | bad |
| Borrowed spell | You cast one of its monster skills back at it | needs a check that a monster skill row runs from a player carrier; **dropped if it doesn't** | good |

**Example recipes** (keys on the enemy -> table, so the player learns to steer):
- Hex -> `mind` (Turncoat, Mirror hex, Monster echo heavy)
- Daze -> `swap` (Swap, Steal heavy)
- Chill + Burn -> `rupture` (Spread, Steal, a big burst)
- Venom + Hex -> `fester` (Monster echo, Spread)
- nothing -> `raw` (every row, bad ones weighted up)

**Trade-offs:** it eats the ailments you laid (lost damage over time); `raw` casts are a gamble; uniques and
bosses are immune to Turncoat and Swap (the plugin rerolls those rows on them); one target per cast.

**Combos:** Inscribe (page spell, section 4) and the Brittle rider put keys on enemies, so they steer Bedlam;
Steal feeds Formula; Spread feeds Convergence; Monster echo on a Fallen Shaman or a summoner is pure chaos.

**Safety:** never on players, town NPCs or own pets; a monster skill whose mode is 0x10 or higher is skipped
(UseSkill refuses it, as PetAI found); summon skills allowed (chaos), capped by the game's own limits.

**Looks:** own effect per outcome (the decoded asset set and the toolkit mesh/particle tools), never a
stock projectile; GPU work only on the user's go, one job at a time.

**Unknowns to check before building:** Monster echo aimed at an ALLY (UseSkill with an ally target; the AI may
re-target), Conversion run from a carrier, Borrowed spell at all.

#### 2b. Inscribe and the Branding Clause (2026-11-29: approved by the user, "Yes, build it"; built as mod 0.6.0 + plugin 0.7.0, offline only)

As built, where it differs from the proposal below (mine, while building):
- Cinder Brand: -10% damage instead of "no life regeneration" (a monster's regeneration is not a stat
  the curse can switch off for sure).
- Looks: each brand tints the enemy in its key's colour; a brand cast from the carrier (a clause
  copy's target) shows Bedlam's hex mark. No particle look of each brand's own yet.
- Convergence gets Venom Rupture (Venom + Venom; named Blightburst until 2026-11-29, a name Reimagined already uses): the Galvanic Brand gives Venom a second state, so a
  double Venom can be drawn and needs a recipe.

#### Proposal as approved


**The idea in one line:** your own keys can be written onto enemies, so you choose what Bedlam and
Convergence find there instead of hoping an ailment landed. Today enemy keys only come from chill,
burn, poison, stun and curses.

**Brands.** One mark per enemy key, each its own state (never a stock curse), and each a key in
`targetkeys.txt` like the ailments. A caster key turns into the enemy key that Steal turns back
(Bedlam's STEAL table, read in reverse), so the two stay one rule:

| Your key | Brand on the enemy | Enemy key | What the brand also does (grows a little per level) |
|---|---|---|---|
| Frost (Rime) | Rime Brand | Chill | -15% cold resistance, 10% slower |
| Burn (Kindle) | Cinder Brand | Burn | -15% fire resistance, -10% damage |
| Shock (Galvanize) | Galvanic Brand | Venom | -15% lightning and poison resistance |
| Focus (Glyph of Focus) | Daze Brand | Daze | -25% attack rating |
| Power (Glyph of Power) | Hex Brand | Hex | takes 10% more damage |

A brand lasts (4 + level/4) seconds and only goes on enemies. Each brand gets its own look, made the
way Bedlam's were: a ramp recoloured burst per key (`dev/build_effects.py`, EffectLooks, CPU only).

**Inscribe** (page spell, cell 1,4, level 1, no prerequisite; cast at an enemy):
- It is a Formula that consumes **one** of your keys at random (routine 184, `casts.txt` keys 1). The
  key's brand goes on the target and every enemy within (1 + level/5) yards. The cast spends the
  key: you trade a boon now for steering later.
- No key on you: the core rule holds, so it surges (a short wild table of its own, mostly mild).
- **Data only**: Formula already does "draw N keys, look up the result, cast it". The results are
  five hidden curse skills (routine 30) at the target point. No plugin change.

**Branding Clause** (the Brittle rider; cell 3,4, level 12, requires Bedlam; 3 stacks):
- While it is on, a Formula result leaves the brand of **one of the keys that cast consumed** on what
  it struck: the target point, and every enemy a chain, split or nova copy went to. A cast whose keys
  have no brand, or a boon on you, spends no stack (the existing rule).
- **Plugin 0.7.0:** rider mode 7 `brand`, plus a small `brands.txt` (`key skill`: caster key name ->
  brand skill). Other mods can add brands for their own keys. Formula hands the drawn keys to the
  rider code, which runs the brand skill (routine 30) at the point, and from the plain hex carrier at
  each copy's target.

**Combos:** Inscribe Power, then Bedlam = the `mind` table (turncoat, mirror hex). Two Inscribes (Frost +
Burn) = `rupture`. Branding Clause + Chaining Clause brands a whole pack for Convergence. Bedlam's
Steal on a brand gives you back the key you wrote, so you can loop a key through an enemy.

**Trade-offs:** Inscribe eats a key that would have made a Formula result. Brands are weak on their
own. Branding needs a key-consuming cast, so it does nothing to Bedlam or to a surge.

**Unknowns:** a keys-1 Formula cast at a point needs no new engine call. The brand from a carrier uses
the same route as Bedlam's hexes, which is also not seen in game yet.

#### 2c. Transposing, Overcharging and Steadying Clauses (2026-11-29: approved by the user, "Yes, build it"; built as mod 0.7.0 + plugin 0.8.0, offline only)

As built, different from the proposal below:
- Overcharged drains life at a flat rate (hpregen -(6+lvl)*10, twice Catalyst's), not a percentage: no stat
  drains a share of life.
- The riders.txt `backlash` column is not optional: the loader wants every registered column in the
  header. Only this mod writes riders.txt.
- Steadying spends a stack only when it stopped something (a chaos roll that hit, a fizzle, an area
  or Bedlam surge), once per cast.

#### Proposal as approved

The page has three free cells left: [4,4], [5,4] and [6,4]. These three riders take them, because they
need no new engine call. Each changes **what** a Formula cast becomes, not where it goes, so they
combine with every shape rider already built. After this the page is full. The 10 riders still open
(Lob, Shell, Loosed, Hammer, Delay, Ricochet, Orbit, Siphon, Inverted, White Heat), Glyph Shifter,
Wild Brimming, Cascade, Pull and Imprint need a second page, or would have to be cut. **That is the
user's call.**

**Transposing Clause** (Quench / Kindle; cell 4,4, level 18, requires Branding Clause; 3 stacks):
- Before the recipe is looked up, **one** drawn element key turns into the next element: Burn ->
  Frost -> Shock -> Burn. The cast then becomes a different spell. Power + Burn (Searing Truth)
  turns into Power + Frost (Shatterpoint).
- If the turned keys have no recipe, the cast surges. That is the chaos the user wants; Steadying
  is the cure.
- Only element keys turn; Power and Focus never do. A draw with no element key spends no stack.
- The **consumed** key is still the one you had, and Branding brands with the turned key. So
  Transposing + Branding writes Frost on enemies from a Burn key.
- **Plugin 0.8.0:** rider mode 8 `transpose`, and a new table `swaps.txt` (`from to`: key names).
  Other mods add swaps for their own keys; a chain of swaps can loop. The swap runs between the
  draw and Resolve, then the keys are re-sorted.

**Overcharging Clause** (cell 5,4, level 24, requires Transposing Clause; 2 stacks):
- The result is cast **+8 levels** higher (Amplifying gives +3), with self boons included.
- Each cast it shapes puts **Overcharged** on you for 4 seconds:
  - -25 all resistances;
  - you lose (2 + level/2)% of your life per second;
  - the colour of the Power key.
  Overcharged does not stack, but a second cast resets the timer.
- **Plugin 0.8.0:** rider mode 9 `overcharge`. A new riders.txt column, `backlash` (a skills.txt
  row), names the skill cast on you through the self routine. The column is optional, so old rows
  still load. Stoked's level bonus is added up the same way, so Amplifying + Overcharging = +11.

**Steadying Clause** (Stabilise; cell 6,4, level 30, requires Overcharging Clause; 3 stacks):
- A Formula cast whose recipe matched **cannot surge**. The `chaos` roll is skipped, and so is the
  wild surge Bedlam rolls on top.
- A draw that would surge for any other reason (too few keys, no recipe, no buff key) **fizzles**:
  nothing is cast, the keys stay on you, and it costs one stack. So you can fix the draw and try
  again.
- A cast that would not have surged spends no stack.
- **Plugin 0.8.0:** rider mode 10 `steady`. For this Resolve moves **before** the keys are
  consumed. When the keys are kept, the states are left on, and the log says "steadied: fizzled,
  keys kept". It works for Convergence and Bedlam too: per enemy it stops that enemy's surge roll.
  This spends one stack per cast, not one per enemy.

**Combos:**
- Transposing makes a known draw into a surprise. Steadying turns that surprise into "it works or
  nothing happens".
- Overcharging + Radiant/Splitting puts +8 levels on every copy, but you pay the life cost once.
- Transposing + Inscribe: the turn also applies to Inscribe's single key. Inscribe Burn writes
  Rime, so you can brand an element you do not hold.

**Trade-offs:**
- Transposing can make your best draw fail.
- Overcharging costs life and resistances while you are in the fight.
- Steadying spends a stack to give you nothing on a bad draw. It is a slot taken from a damage
  rider.

**Mod support:** `swaps.txt` is new; riders.txt gains the `backlash` column; mode numbers 8-10.

**Unknowns:**
- Self-routine backlash on the caster is the same route as rider buffs (known to work).
- Moving Resolve before consumption needs a check: a result that adds a key must still keep it.

#### 2d. The wide page: everything still open (2026-11-29: approved by the user, "Yes, build batch A"; batch A built as mod 0.8.0 + plugin 0.9.0, batch B as mod 0.9.0 + plugin 0.10.0, batch C as mod 0.10.0 + plugin 0.11.0, offline only)

Batch C (2026-11-29, user: "Build batch C first"; mod 0.10.0 + plugin 0.11.0, offline only), as built:
- Hammer: the clause's stack is spent when the result is loaded; Loaded Hammer (10 s) is the listener,
  so the release does not depend on the clause still being on. No knockback on the blow (not built).
- Cascading works on Convergence only; Bedlam's outcomes are not results a corpse can repeat.
- A cascade carrier finds its mark by the corpse's spot (within 3 yards).

Batch B (2026-11-29, user: "Build batch B first"; mod 0.9.0 + plugin 0.10.0, offline only), as built:
- One MoveSlots routine (55) for all four, on stock travel: straight (1) for Lobbing, the homing of
  Guided Arrow (7) for the others, steered through the missile's target unit. Touching is a distance
  check (2 yards), so the carriers pass through walls and bodies.
- Lobbing had no drawn arc in 0.9.0. Since mod 0.11.0 + plugin 0.12.0 (the user: "implement true
  lobbing arcs") it arcs: the client draws it with the game's own lob, and the server copy (unseen)
  lands on the point at the same frame. Only the caster's own client draws it.
- Orbiting is steered back at you every 8 frames; the circle is whatever the homing turn makes.
- Loosed "hitting you": your own spell cannot strike you, so it goes off at your feet and Loosed
  Recoil goes on you.
- Ricocheting follows Lobbing now; White Heat needs Lobbing.

Batch A as built, different from the proposal below:
- Ricocheting needs Bedlam (2,4) for now: Lobbing, the top of column 5, is batch B.
- A ricochet jumps to an enemy near the last one (the first the game's search returns), not strictly
  the nearest.
- Siphon's mana grows with the Formula's level, not the clause's.
- The sears are tinted states; at copy targets they show Bedlam's hex mark (the curse carrier).
- Imprinting on an enemy with a single drawn key leaves that key on it.
- Rider modes are 11-18; delay carriers are carriers.txt kind 4.

#### Proposal as approved

**user (2026-11-29):** "you can add a second page as needed or rather you can have it to the side and
expand the page with scrollpages diablo 4 like skill pages". So the page grows to the right: columns
5, 6 and 7, scrolled by drag, arrow keys or wheel (SkillTab4 0.13.0+, already used for column 4). Each
window position gets its own picture (`PageArt_1_0` exists; `PageArt_2_0`..`PageArt_3_0` new, drawn
with SkillTreeArt like `spwgrid`). 18 new cells hold the 15 open items; 3 stay free.

| Column | Theme | Rows 1-6 (levels 1, 6, 12, 18, 24, 30) |
|---|---|---|
| 5 | **Delivery**: how the result travels | Lobbing, Ricocheting, Shelled, Orbiting, Loosed, Hammer Clause |
| 6 | **Alteration**: what the result does on top | White Heat, Siphoning, Delayed, Inverted Clause, Glyph Shifter, Wild Brimming |
| 7 | **Convergence clauses** (area casts) | free, free, free, Gathering, Imprinting, Cascading Clause |

Each column is one chain from top to bottom, with arrows. Lobbing needs Inscribe (1,4) next to it;
White Heat needs Lobbing; Gathering needs Inverted (4,6), its neighbour. Mana and stacks follow the row,
as the other clauses do.

**Column 5: Delivery.** Each one replaces the cast (like Buried/Splitting: only one replacing clause per
cast; the others wait and keep their stacks).
- **Lobbing Clause** (3 casts): the result is thrown in a high arc and goes off where it lands. It goes
  over walls and enemies in the way, and lands half a second later.
- **Ricocheting Clause** (2 casts): the result goes off at the target. Then it jumps to the enemy
  nearest *that* enemy, and on from there, up to 3 times (Chaining jumps from the point instead). Each
  jump is 15% weaker.
- **Shelled Clause** (3 casts): the result rides a slow, glowing shell that walks along the ground to
  the nearest enemy and goes off on it. If no enemy comes within 4 seconds, it goes off where it is.
- **Orbiting Clause** (2 casts): the result circles you for 6 seconds and goes off on each of the first
  3 enemies it touches, weaker each time.
- **Loosed Clause** (3 casts, chaos): the result wanders off and goes off on the first thing it meets,
  **you included**. When it meets an enemy, 1 time in 5 the enemy also uses one of its own monster
  skills at its allies (Bedlam's echo).
- **Hammer Clause** (2 casts): the cast does not go off. It is **loaded** into your weapon (one at a
  time; a new one replaces it). Your next weapon strike sets it off on the enemy you hit, with that
  enemy knocked back. Ten seconds unused, and it is lost.

**Column 6: Alteration.** These go on top of any shape.
- **White Heat Clause** (3 casts): just before the result, a one-second sear goes on the point and on
  every copy target: -(20 + level/2)% to the resistance of the result's own element (fire, cold,
  lightning, magic or poison). Not on a boon on you.
- **Siphoning Clause** (3 casts): you get (2 + level/4) mana back for every enemy the cast went to:
  the point, plus every chain, split, nova or ricochet target.
- **Delayed Clause** (2 casts): the result is written at the point as a glowing rune and goes off 2.5
  seconds later at **+4 levels**. It replaces the cast.
- **Inverted Clause** (2 casts): a harmful result heals you instead. You regenerate life for 3 seconds
  at a rate that grows with the result's level, and nothing hits the enemies. A boon on you is left as
  it is and spends no cast.
- **Glyph Shifter** (a page spell, Formula with 1 key): consumes one of your keys at random and gives
  you the next one: Power <-> Focus, Burn -> Frost -> Shock -> Burn. A key you already hold is
  refreshed. No key: a mild surge. It lets you fix a draw before a big Formula.
- **Wild Brimming** (a page spell, a 20-second buff): every Formula cast adds a charge. At the 4th
  charge a **Brimming Surge** goes off on top, rolled from its own table (mostly good, at +3 levels),
  and the count starts again. Steadying holds the burst back: charges stay full until Steadying is gone.

**Column 7: Convergence clauses.** They shape area casts (Convergence and Bedlam), which no clause
did before.
- **Gathering Clause** (2 casts): before the keys are read, enemies within the radius are pulled to
  the target, one to two yards from it. Bosses and enemies that cannot be knocked back stay where they
  are.
- **Imprinting Clause** (3 casts): every enemy keeps one of the keys drawn from it (at random), so the
  next area cast can read it again.
- **Cascading Clause** (2 casts): an enemy that dies within 2 seconds of its result sets the same
  result off again where it fell. That is at most 3 times per cast, and a cascade can cascade.

**Plugin 0.9.0 (Spellwright) and the routes:**
- Ricocheting, Siphoning, Delayed, Inverted, White Heat, Imprinting, Gathering and Wild Brimming use
  engine calls the plugin already makes or that are known:
  - the search around a unit (chaos echo);
  - Teleport (swap);
  - AddStat 0x2F34F0, for mana;
  - the echo carrier with a longer timer.
  Rider modes 11-21, and a new table `pierces.txt` (`element skill`). No columns are added to
  existing tables: the loader refuses a header without them.
- Lobbing, Shelled, Orbiting and Loosed each need a moving carrier. These are four movement routines
  through **MoveSlots** (55-58; check its README for the taken list first). The missile rows keep
  `pSrvDoFunc` 1, so without the plugins nothing crashes. A carrier runs the stored result at its spot,
  the way the echo carrier does.
- Hammer uses **StrikeEvents** (event function 41): the Hammer Clause buff listens to `domeleedamage`
  and makes the Hammer carrier on the struck enemy. Cascading uses **OnKill** (`victimstate`
  spwcascade -> a carrier at the victim's spot). The plugin keeps the loaded or cascading result per
  caster and per enemy.
- Glyph Shifter is data only (Formula keys 1, five results that give a key state). Wild Brimming adds
  a brim mode and its own wild rows.

**Build in three batches**, each one checked offline before the next:
- (A) column 6, Ricocheting, Gathering and Imprinting (existing engine calls);
- (B) Lobbing, Shelled, Orbiting and Loosed (MoveSlots);
- (C) Hammer and Cascading (StrikeEvents, OnKill).
All of them need their own look, not stock projectiles: shells, runes, orbs and the sear are drawn
with `dev\build_effects.py` (CPU). Icons stay stand-ins until the GPU is free.

**Combos:**
- Delayed + Gathering: pull the pack, then the rune goes off at +4.
- Loosed + Inverted: a stray result that finds you heals you.
- Ricocheting + Siphoning: mana for every jump.
- Hammer + Overcharging: one big loaded blow, paid once.
- Imprinting keeps Convergence fed, and Cascading makes a killing blow spread.

**Trade-offs:**
- Loosed can hit you.
- Hammer needs you in melee.
- Delayed and Lobbing are late and can miss moving enemies.
- Inverted gives up damage.
- Gathering moves enemies onto you as well.

**Unknowns:**
- Whether a carrier on a MoveSlots movement can run a skill routine at its spot; the echo carrier
  does this on stock movement 14.
- Whether StrikeEvents' event fires for a Sorceress's melee strike (not seen in game).
- Whether OnKill sees the victim's state when it dies (its README lists this as not checked).
- Whether a pulled enemy lands on open ground: Teleport may refuse a blocked spot.

#### 2e. Server-backed lobs: throwing over cover (2026-11-29: approved by the user, "Yes, build it"; built as mod 0.12.0 + plugin 0.13.0, offline only)

As built: as below. The mask is bit 0x4, the bit the game's own missile collide types test (read from
the image: players 0x84, monsters 0x104, both 0x184, potions 0x4); closed doors are whatever sets that bit.
An enemy can catch a lob on its very first frame (it starts low at your feet), so one in melee range takes it.

**user (2026-11-29):** "implement true server backed lobbing that allows projectiles to skip over
targets", then, asked what that means: "as in to throw over cover sort of thing so it could move in
a different pathing".

**The problem.** A normal spell missile travels along the ground: a wall that blocks missiles
stops it, so an enemy behind cover is safe. Today's lob (plugin 0.12.0) is drawn on an arc, but the
server copy is a flat line that ignores walls completely, even when it is only a step off the
ground. So nothing on the server matches the picture.

**The height, on the server.** The plugin works out the lob's height every frame with the game's own
arc math: the formula its client lob uses (0x193970). It starts at height 30, gravity is -2 per frame
squared, and it is back on the ground exactly when its frames end. So the server height and the
drawn arc are the same curve. A lob of N frames peaks at about 30 + (N - 30/N)^2 / 4: about 240
for 30 frames, 42 for 10 frames. A far throw goes high; a short one stays low.

**Throwing over cover: a different path from ground missiles.**
- **High (above cover height, 60, the first value to tune in game):** the lob flies over everything
  on its line: walls that block missiles, closed doors, objects and bodies. You can lob into a room
  or behind a pillar that a bolt could not reach. Its path is the straight line in the air from you
  to the point, not the ground path a bolt or a walker needs.
- **Low (just after the throw, and in the last frames before it lands):**
  - it is stopped by what stops a normal missile there: a missile-blocking wall or a closed door
    (the game's collision mask, as Baromancy checks it) and goes off against it;
  - the first enemy under it catches it.
  So a lob thrown with your back to a wall, or one that comes down too early into a wall, goes off
  short.
- **Low cover:** fences, rocks and rubble that only block walking never stop it (they do not stop
  missiles either).
- **A far point behind a wall** is reached as long as the lob is high when it crosses the wall: lob
  from further back to get over a tall obstacle close to the target.

**Plugin 0.13.0:**
- **Lob flights:** they get the height curve and the low-height checks, in place of "goes off within 2
  of the point".
- **New game calls:** CheckMask 0x364D50 and RoomAt 0x38DFB0, with the expected bytes Baromancy
  checks. The mask is missile-blocking walls and closed doors (the masks are checked against the image
  when built).
- **Mod support:** a new table, `lobs.txt` (`missile height cover`), sets the start height and cover
  height per lob carrier row, so another mod's lob carriers can use it.

**Mod 0.12.0:** Lobbing's tooltip says it flies over cover. Nothing else changes; the clause, cell and
looks stay.

**Not in this design:** curved or steered paths in the air, such as a lob that bends round a corner.
That would be a separate idea.

**Unknowns:**
- The scale of the height units against walls and bodies: cover height 60 is a guess to tune in game.
- Which collision bits D2R uses for "blocks missiles" in each act's walls (checked in the image when
  built, seen only in game).
- None of the lob work has been seen in game yet (0.12.0 is staged, not installed).

**Trade-offs:**
- A lob is slower than a bolt.
- A lob can be caught or blocked when it is low, so you aim past the cover, not at it.

#### 2f. Grand Ward and Living Formula (2026-11-29: the user's designs, pasted; engine plan proposed, not approved)

**user (2026-11-29, pasted design):** two new Formula skills.
- **Grand Ward** gives four-key draws their own skill: the key you leave out decides the ward.
- **Living Formula** consumes all five keys, and the glyph inscribed **last** decides a short-lived
  familiar.

Greater Formula keeps Grand Theorem.

The user's rules:
- **Grand Ward:** lasts 6 s; one per caster; recasting replaces it without setting it off. With five
  keys on, it draws four and leaves one; with fewer than four, the existing surge and Steadying rules
  apply.
- **Living Formula:** lasts 8 s; one per caster; recasting replaces it. A glyph refresh counts as the
  newest inscription.
- **The user's first tests:** Kiln of Mercy, then Storm Needle.

**Where they go (mine):** the page grows to an eighth column.
- Grand Ward: cell 5,8, level 24, after Imprinting.
- Living Formula: cell 6,8, level 30, after Grand Ward.
- One more window picture is drawn (`PageArt_5_0`).

**Grand Ward, the engine plan (mine).** casts.txt `keys 4`; five formulas (each four-key set is one
recipe). Every ward is a still **ward carrier** at the point: a new carrier kind 11 on MoveSlots
routine 55. It keeps the caster, its five outcomes and a 6 s life, and checks who comes near it each
frame. One ward per caster: a new one removes the old one quietly.

| Left out | Ward | How it is built |
|---|---|---|
| Power | Threefold Seal | First enemy within 3: a fire burst at it; a cold ring (chill) at the enemies within 5 of it; a lightning bolt at the chilled enemy farthest from it. Alone, only the fire. Three hidden results, from the plain carrier. |
| Focus | Fault Line | The line from your feet to the point is stored (its ends). The first enemy within 1 of the line sets off three eruptions along it, from your end to the far end, 5 frames apart (delay carriers). |
| Burn | Winter Latch | Two posts, 2 yards either side of the point, across your line of aim. The first enemy to cross between them takes cold and a short chill; the next one takes a lightning strike that also hits the first if it is within 8. |
| Frost | Cinder Tithe | The first enemy within 3 gets the Tithe curse (8 s). Its attacks run StrikeEvents (domeleeattack / domissileattack, event function 41, `self` 1), which makes a burning cinder at its feet, 3 times at most: the plugin counts them per enemy. |
| Shock | Kiln of Mercy | A ring of radius 3. You entering it first: a short heal (a self result), and the ward goes. An enemy entering first: the ring shatters outward (a cold nova from the ward). |

**Living Formula, the engine plan (mine).**
- **The last glyph:** the five glyph skills become Formula-routine **key skills**. They still put
  their state on you (routine 18, as clauses do), and the plugin also remembers, per caster, which key
  was inscribed last. Rider mode 26 `glyph`; the cast is otherwise as now.
- **Choosing by the last key:** casts.txt `keys 5`. A new table, `lastkey.txt` (`skill key result
  routine`), chooses the result by the newest of the consumed keys. The plain five-key formula stays a
  fallback.
- **The tooltip preview** of the result when all five keys are on: not possible from tables (skill
  tooltips are fixed text). Planned instead: a small state on you named after the coming familiar,
  shown while all five are on.

| Last glyph | Familiar | How it is built |
|---|---|---|
| Power | Siegebell | A still carrier over the point (an own bell look). Every Formula result you land within 3 of it winds it (the plugin sees its own results); the third drops it: heavy magic damage in radius 3. Only Spellwright results count, because the game's other spells report no hits to a plugin. |
| Focus | Margin Scribe | A still carrier where cast. Your next Lesser Formula also goes off from the scribe toward the same point, at 2/3 the level, then the scribe is gone (the plugin runs the result from the scribe's carrier aimed at your point). |
| Burn | Ash Hound | **A summoned creature needs its own body** (the rule: no stock mesh, rig or clips for a new creature). That is the asset pipeline's boar-sized job. **Proposed instead:** a homing ember carrier in the hound's role (the shell movement, faster), leaving a fire trail (sub-missiles), retargeting once when its quarry dies. Or build the creature later. |
| Frost | Rime Double | Also a creature (monsters must attack it). **Proposed instead:** an ice carrier at your feet that the plugin treats as a lure. The first enemy within 1 in melee chills, the second blow shatters it; but monsters will not attack a missile, so it would only be touched. The true version needs a body (a decoy monster with its own ice look). |
| Shock | Storm Needle | A still needle carrier at the point. Each frame the plugin takes the line from you to the needle. If a missile-blocking wall (bit 0x4) lies on it, the thread is broken; otherwise every enemy within 1 of the line takes a lightning hit, once per enemy per summon. The visible thread: small spark carriers along the line every 4 frames (there is no line effect in the HD tables). |

**Plugin 0.14.0:**
- carrier kinds 11 ward and 12 familiar;
- rider mode 26 glyph;
- the tables `wards.txt` (per Grand Ward outcome: shape, radius, the hidden result skills) and
  `lastkey.txt`;
- a line check (sampled CheckMask along a line).

All on MoveSlots routine 55 and the existing engine calls.

**Build order (proposed):**
1. Grand Ward with all five wards (Kiln of Mercy is the user's first test).
2. Living Formula with Storm Needle, Siegebell and Margin Scribe.
3. Ash Hound and Rime Double: only after the user picks the carrier stand-ins or creatures with own
   bodies.

Each batch gets its own looks (CPU), and icons stay stand-ins.

**Unknowns:**
- Whether a monster crossing a line between two frames is always caught (fast monsters move up to
  ~1 yard per frame; checked with a margin).
- Whether StrikeEvents' domissileattack fires for monster ranged attacks.
- Nothing of 2c-2e is seen in game yet.

### 3. The last-tier spell (every enemy in an area)

- **user** Every enemy in the area: wild surges, and a random selection of the keyed effects on each
  enemy becomes a Spellwright result on it; with mod support.
- **mine** Enemies have their own key list (`targetkeys.txt`), separate from the caster's, so an
  ailment on the caster never becomes a Formula key; vanilla ailments and curses and other mods'
  marks (Weather's Soaked, Parched, Rimed) can be keys there, by name. The spell has its own recipe
  list (formulas of its own skill). Per enemy: draw, consume, cast the result at it from a carrier
  missile (as the game's hit function 23 runs a routine from a missile at what it struck), and roll
  its own surge chance on top.
- **mine** Extras offered and accepted "maybe": Convergence (every drawn key pooled into one big result
  on the centre enemy), Cascade (a kill sets the result off again from that enemy, a few times at
  most), Pull (enemies drawn together first), Imprint (each enemy keeps one random keyed effect).

### 4. More page spells (accepted "maybe")

Glyph Shifter (turns one keyed effect into another key), Inscribe (puts one of your keys on an enemy,
fuel for 2 and 3), Stabilise (the next few Formula casts cannot surge), Wild Brimming (Formula casts
build stacks; at full stacks a surge bursts).

## Build order (mine)

1. Engine: cast a result at a chosen enemy (carrier missile, target set, routine run from it); the
   enemy key list; the last-tier spell. **Built 2026-11-21: plugin 0.4.0 + mod 0.3.0 (Convergence), offline-checked, not in game.**
2. Riders: Chain, Nova, Lob, Buried first; then the rest. **Built 2026-11-21: plugin 0.5.0 (riders.txt,
   carriers.txt) + mod 0.4.0, six clauses: Stoked (Amplifying), Chain, Echo, Buried, Split, Nova (Radiant);
   offline-checked, not in game.** Lob, Shell, Loosed, Hammer, Delay, Ricochet, Orbit, Siphon, Inverted,
   Quench/Kindle, Overcharge, Brittle, White Heat not yet. **mine, changed while building:** a rider only
   spends a stack on a cast it can shape (a boon on you only takes Stoked; one replacing rider per cast,
   the others wait), so a stack is never lost on a cast it did nothing to.
3. The chaos spell with the monster spells (to be confirmed with the user before building).
4. The other page spells.
