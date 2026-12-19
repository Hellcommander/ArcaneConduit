# Necromancer: Sanguimancy — design

Arendeth's Soulash 2 skill **Sanguimancy** (`<Steam>\Soulash 2\data\mods\arendeth_sanguimancy`, 2.9.3)
as a Diablo II skill page. Host chosen by the user on 2026-11-19: **Necromancer, behind Curses**;
the 20 amplifiers become **Skill Modifiers nodes**.

Source of truth for every name, number and mechanic is the Soulash mod itself (`abilities\*.json`,
`passives.json`, `ability_amplifiers.json`, `ability_stackers.json`, `milestones\`,
`entities\Blood_Slime.json`). Nothing here is a generic blood mage: the page is about **internal
pressure** — build Hypertension on enemies with spikes, ruptures, locks and fields, then release it.

## Pieces

| Piece | Where | What |
|---|---|---|
| D2RMM mod `NecromancerSanguimancy` | `<D2RMM>\mods\NecromancerSanguimancy` | SkillPage **36** "Sanguimancy" behind Curses (32 was planned; other mods claimed 32-35 the same day); prefix `sgm`, strings `SGM*` |
| D2RLoader plugin `sanguimancy` | `<game>\mods\Sanguimancy` | skill routines **187** Pressure and **188** Shed; tables under `d2rloader\sanguimancy\` |
| Skill Modifiers (existing plugin + its table) | | the 20 amplifiers as free nodes in three exclusive groups |

## What Soulash has, and what it becomes

Soulash numbers are per turn and per skill level 1-50; here a "turn" is about a second, damage is
rescaled to Diablo II levels, **Magic Power becomes Energy** (damage and bleed grow with Energy),
"true" damage becomes magic damage or (for bursts) life taken directly, "physical" stays physical,
stamina becomes mana, and the three token health costs go through the BloodCost plugin (option).

### The two stackers

| Soulash | Here |
|---|---|
| **Hypertension**: stacks on the target, 8 turns, cap 15; at 15 it bursts (Internal Pressure Buildup Explosion: area, stun, fear, immobilize, true damage equal to what the target suffered in its last 5 hits). Skills deal +N damage per stack. | The plugin counts stacks per enemy (state `sgmhypertension` shows it; 200 frames since the last stack; cap 15). The plugin records the last 5 hits a unit suffered (a hook in the game's damage code); at 15 the stacks are spent, the sum of the last 5 hits the bursting enemy suffered is taken again as true damage from it and the enemies near it (never below 1 life), and a burst missile lands on it (area damage, stun, terror, held in place). Fallback without the hook: the life it lost over its last 5 stack gains. "+N per stack" = one small **strain** strike per so many stacks. |
| **Laceration Bleed**: damage turned into magic-scaled bleed stacks | A bleed mark (state `sgmlaceration`, negative life regeneration) put on by the plugin at a level = skill level + the Hemorrhagic passives + Energy / 20. Re-applying refreshes it. |

### Abilities (12) — window 1 of the page, columns 1-3, own tree picture

| Row (level) | Skill | Soulash | Here |
|---|---|---|---|
| 1 (1) | **Pressure Spike** | line to a target, true 4-8, +1 Hypertension, bleed, +2 damage per stack | a fast piercing spike of pressure: magic damage, every enemy it passes gains 1 stack, a strain strike per 3 stacks it already had, Laceration |
| 2 (6) | **Capillary Rupture** | target twitches aside, rupturing strike, Laceration, 5% life steal | bursts at the target: magic damage, knocks it aside, Laceration, a little life back per enemy |
| 2 (6) | **Hypertensive Field** | area, physical 8-14, +2 stacks, +1 per stack, bleed, armour break, stamina burn, disadvantage | area at the cursor: physical damage, 2 stacks each, strain per 5 stacks, mark Hypertensive (defence and attack rating down), Laceration; 2 s delay |
| 3 (12) | **Circulatory Lock** | single target, true 8-12, immobilize 8 turns, +1 stack | one enemy: magic damage, held in place (cannot move, can still strike), 1 stack; 3 s delay |
| 3 (12) | **Blood Puppetry** | target strikes itself for 4 turns, the self-damage becomes Laceration | one enemy for 4 s: its own blows land on itself (damage returned) and it lashes out at whatever is nearest, Laceration; 3 s delay |
| 4 (18) | **Sanguine Channel** | physical 6-10, 40% stolen as life | a stream to the target: physical damage, 40% of it carried back as life |
| 4 (18) | **Pressure Dump** | small area, true 8-14 +2 per stack; enemies +0.8 move and attack speed, longer cooldowns 4 turns; +1 stack | area at the cursor: magic damage, **spends** Hypertension for one strain strike per 2 stacks, then leaves 1 stack; survivors move and attack faster for 4 s (the price); 2 s delay |
| 5 (24) | **Contagious Rupture** | area, physical 10-16, bleed 14, chains to 2 nearby bodies | bursts at the target (physical, heavy Laceration) and leaps to 2 more enemies nearby; 3 s delay |
| 5 (24) | **Bloodshed Spawn** | 10 turns: every move condenses a Blood Slime (5), you move 10% slower; 2 health | for 10 s you shed blood as you walk; each drop may rise as a Blood Slime that fights for you (at most 5); you move 10% slower; costs life (BloodCost) |
| 6 (30) | **Bloodward** | 10 turns: damage reduce 3 + 5%, regeneration, death resistance, 10% of damage dealt as life; 1 health | self buff 10 s: physical and magic resistance, flat damage reduction, life regeneration; while it lasts every Sanguimancy strike gives life back; costs life |
| 6 (30) | **Sanguine Corruption** | 2.2 turn ritual, 60 turn cooldown: enemy fights for you 8 turns, vulnerable, powered up | one enemy (no bosses) becomes your blood puppet for 8 s: it fights for you; 15 s delay |
| 6 (30) | **Sanguine Rupture** | area true damage = twice your last 5 hits taken + Magic Power; the puppet's finisher | area at the cursor: magic damage plus true damage equal to **twice the damage of the last 5 hits you have taken** (hits older than 30 seconds are forgotten; fallback without the hook: twice the life you are missing); a blood puppet in the area is burst (it dies in a larger blast); 1.5 s delay |

Prerequisites (arrows on the picture): Pressure Spike -> Capillary Rupture, Hypertensive Field;
Capillary Rupture -> Blood Puppetry; Hypertensive Field -> Circulatory Lock; Circulatory Lock ->
Pressure Dump; Blood Puppetry -> Sanguine Channel; Pressure Dump -> Contagious Rupture; Sanguine
Channel -> Bloodshed Spawn; Bloodshed Spawn -> Bloodward; Blood Puppetry -> Sanguine Corruption;
Contagious Rupture -> Sanguine Rupture, Sanguine Corruption -> Sanguine Rupture.

Known departures (engine): Pressure Dump's "longer cooldowns" has no monster equivalent and is left
out. The "last 5 hits" of the burst and of Sanguine Rupture are no longer a departure: the plugin
records real hit history through a hook in the game's damage code (`memory` 100: the last 5 hits
the bursting enemy suffered; `revenge` 200: twice the last 5 hits the caster suffered). Note: only
when the plugin cannot install that hook does it fall back to what was planned first (the burst
remembers life lost between stack gains, the Rupture reads the caster's missing life).

### Blood Slime

Soulash's `entities\Blood_Slime.json` with its whole kit (`abilities\Slime_*.json`,
`Toxic_Slime_Blood_Volley.json`), each rebuilt as a new ability from engine pieces (none a copy of a
stock skill), plus one new one that ties the slimes into the pressure mechanic. An own monster
(`sgmslime`, `NecroPet` AI; since 0.2.0 its own coded body: a glossy dome of blood with violet veins of the corrupting magic and a pseudopod for its bite (A1) and lash (A2), `dev\slime_body.py`, README 0.2.0), summoned by Bloodshed
Spawn's hidden summon row (5 at most). Its abilities sit in its monstats skill slots and grow with
the level of Bloodshed Spawn. Which is used when comes from PetAI `tactics.txt` / `rules.txt` rows
(option `slimeTactics`); without PetAI the slime follows and bites. Every slime rule is `noproc`.

| Ability | Soulash | Here |
|---|---|---|
| Poisonous Bite | its basic attack (ability 98) | its melee attack carries poison (stats from the summon skill, as the Spirit Wolf carries cold) |
| Toxic Blood Volley | ranged poison, turned into stacks | a fan of 3 lobbed globs of blood; each leaves a poison pool for 3 seconds where it lands |
| Slime Charge | charges, poison damage, applies Ice Age, rolls back | a blow that chills for 2 seconds on top of the bite's poison; PetAI rolls the slime back from the chilled enemy and rushes it in again |
| Slime Bloodrage | 6 turns: crit, bloodlust, power up; 1 health | self buff for 6 s when hurt or surrounded: faster and harder attacks, its own life burning |
| Challenging Taunt | swaps places with the target, enrages it | rushes an enemy that is attacking its master and taunts it: it turns on the slime, hits 15% harder and guards 30% worse (no swap: no table piece moves two units) |
| Slime Revenge Counter | braces 1 turn, returns the damage it suffers | braces 1.5 s (resistances +50%), then a timed missile at its feet runs 187 with a `revenge` 100 rule: the slime's own last 5 hits, to the enemies around it |
| Tendril Disarm | bleed, disarm 2 turns | a lash at one enemy: Laceration, and Disarmed for 2 s (its damage -75%), through a mark |
| **Pressure Vent** (new) | - | a slain slime bursts: 2 Hypertension stacks on every enemy near (a death missile that runs 187) |

### Passives (8) — window 2, columns 4-5

| Level | Passive | Soulash | Here |
|---|---|---|---|
| 12 | Pulse Pact | 50% on attack: cast Pressure Spike | chance (20% + 2%/level, cap 50%) that a Sanguimancy strike drives a free Pressure Spike into the enemy struck |
| 18 | Hemorrhagic Intensification | bleeds 15% stronger | +1 Laceration level per level |
| 18 | Pulse Rebound | 2 / 4 stamina when Laceration / Hypertension stacks are consumed | mana back per Hypertension stack spent (burst or dump) |
| 24 | Sanguimancy Mastery | +10% all attributes | +% of your base Strength, Dexterity, Vitality and Energy |
| 24 | Vascular Overpressure | 40% on attack: a Laceration pulse | chance that a Sanguimancy strike sends an extra, stronger Laceration pulse into the enemy |
| 24 | Rupture Feedback | bleeding targets 1% to strike themselves | small chance per strike that a bleeding enemy ruptures (a self-strike of magic damage) |
| 30 | Hemorrhagic Cascade | bleeds 25% stronger; 5 stamina when a bleeding target dies | +1 Laceration level per level, mana after each kill |
| 30 | Internal Fortitude | 25% bleed resist, +10% health, regeneration at low health | +% maximum life, life regeneration, physical resistance |

### Amplifiers (20) — Skill Modifiers nodes, windows 2 and 3

> 0.2.1 (2026-11-29): no page nodes any more; the same options are picked by right-clicking
> Pressure Spike on the tree (SkillModifiers 0.8.0+, SkillTab4 0.16.0+). Their rows are classless.

Free nodes, owner skill Pressure Spike. One of each group at a time; each affects **every**
Sanguimancy strike through the plugin's `amps.txt` (the plugin looks at whether the caster has the
node skill). Node level requirement = Soulash unlock level x 0.6.

| Group | Amplifier (Soulash) | Here (`amps.txt`) |
|---|---|---|
| Offensive I | Hairline Cut (+6 bleed) | Laceration level +2 |
| | Leech Thread (2% as life) | +0.2% of maximum life per enemy struck |
| | Shallow Execute (+4% vs wounded) | 1 extra strain strike on an enemy under half life |
| | Vein Tap (+4 bleed, +0.3 bleed/damage) | Laceration level +4 |
| | Crimson Jump (+1 chain, bleed, -1 damage) | +1 leap, Laceration level +1 |
| | Organ Weakening (vulnerable) | extra mark Vulnerable (physical resistance down) |
| Offensive II | Arterial Siphon (4% as life) | +0.4% of maximum life per enemy struck |
| | Cascade Hemorrhage (+2 chain, bleed) | +2 leaps, Laceration level +1 |
| | Hypertensive Burst (+3 damage per stack) | +2 strain strikes per call (and strain on skills that have none) |
| | Execute Focus (crit, +10% vs wounded) | 2 extra strain strikes on an enemy under half life |
| | Rupture Mastery (+0.5 bleed/damage, pierce) | Laceration level +3, area +1 |
| Utility | Pulse Tick (+1 stacker count) | +1 Hypertension stack per strike |
| | Blood Reach (+1 range) | bursts and leaps reach further |
| | Linger Pulse (+1 area, +1 duration) | area +1, stacks last 1 s longer |
| | Systolic Trickle (cost partly returned as health) | 1 mana and a little life back per cast |
| | Blood Lock (stun) | extra mark Blood Lock (stunned briefly) |
| | Systolic Reservoir (-2 stamina) | 2 mana back per cast |
| | Thrombus (immobilize, silence) | extra mark Thrombus (held in place 2 s) |
| | Cardiovascular Ascension (stacking self buff on skill use) | each cast gives you a stack of Ascension (10, 6 s): faster casting, faster mana |
| Defensive | Fortitude Weave (+6 damage reduction) | Bloodward reduces damage further (a calc on Bloodward; no plugin) |

## Plugin contract (`<game>\mods\Sanguimancy`, id `sanguimancy`)

Skill "do" routines (table RVA 0x238EA00; 172-186 are taken by other plugins):

- **187 Pressure** — run by a Sanguimancy missile where it strikes (missile hit function 23,
  `sHitPar1` 187) or by a skill directly (`srvdofunc` 187). Looks up the calling skill in
  `rules.txt` and does everything below for the enemies around the centre.
- **188 Shed** — run by Bloodshed Spawn's blood drop (missile hit function 23, `sHitPar1` 188):
  summons the caster's Blood Slime where the drop lies (`sheds.txt`).

Tables: tab-separated, a header line, numbers only, line feeds, ending in a line feed; one copy
under `data\global\excel\d2rloader\sanguimancy\` (Reign of the Warlock rules) and one under
`data\global\excel\base\d2rloader\sanguimancy\` (classic), row numbers as that folder counts them.
Unused columns are 0. Every column below is written, in this order.

### `rules.txt` (one row per calling skill)

| Column | Meaning |
|---|---|
| `skill` | skills.txt row of the calling skill (the skill the missile was made with) |
| `centre` | 0 = where the calling unit is (a missile at its impact); 1 = the calling unit's target (unit or cursor point) |
| `radius` | subtiles around the centre (0 = 2) |
| `targets` | most enemies handled, nearest first (0 = 24) |
| `state` | states.txt row = the stack kind (0 = this rule has no stacks) |
| `add` | stacks each enemy gains |
| `maxstacks` | stacks at which the enemy bursts (0 = 15) |
| `life` | frames a stack lasts since the last one (0 = 200) |
| `mark`, `mark2` | skills.txt rows run through the stock curse routine (30) from the calling unit, at the mark level (0 = none) |
| `levelskill` | skills.txt row: the caster's level in it is added to the mark level |
| `levelskill2` | a second one |
| `levelstat`, `levelper` | ItemStatCost row and divisor: caster's stat / `levelper` is added to the mark level (0 = none) |
| `hit`, `hitskill` | missiles.txt row made on every enemy handled, with skill `hitskill` (0 = the calling skill) at the calling level |
| `strain`, `strainskill` | missile made on an enemy once per `per` stacks it carried before this call |
| `per`, `most` | stacks per strain strike (0 = 3); most strain strikes per enemy (0 = 5) |
| `spend` | 1 = the enemy's stacks are spent after the strain strikes, before `add` |
| `breakmissile`, `breakskill` | made on an enemy that reaches `maxstacks` (its stacks are spent first) |
| `memory` | percent of the life the enemy lost over its last 5 stack gains, taken as true damage at the burst from it and every enemy within `breakradius` (never below 1 life) |
| `breakradius` | subtiles (0 = 4) |
| `chain`, `chainmissile`, `chainskill`, `chainradius` | launch `chainmissile` (skill `chainskill`, calling level) from the centre at the `chain` nearest enemies within `chainradius` (0 = 10) that were not handled |
| `heal` | tenths of a percent of the caster's maximum life healed per enemy handled (at most 5 counted) |
| `mana` | quarter points of mana returned to the caster per call |
| `revenge` | percent of the caster's missing life taken as true damage from every enemy handled (never below 1 life) |
| `puppetstate` | states.txt row: a monster within `radius` of the centre carrying it, whatever its alignment, is killed with the caster as killer (at most 3) and `puppetmissile` is made where it stood |
| `puppetmissile`, `puppetskill` | see above (skill 0 = the calling skill) |
| `noproc` | 1 = `procs.txt` rows do not fire from this rule (rules of proc missiles, strain and bursts) |

Missiles the plugin makes are placed standing on the enemy (or launched, for leaps), owned by the
caster. A rule's own strike, strain and burst missiles must never lead back to a rule that makes
them (give them a hidden skill with a `noproc` rule, or no rule).

### `amps.txt` (amplifiers and other "while the caster has skill X" changes)

`skill` (rule's skill row; 0 = every rule without `noproc`), `needs` (skills.txt row the caster must
have at level 1+), then values **added** to the rule: `radius`, `add`, `life`, `most`, `chain`,
`chainradius`, `breakradius`, `heal`, `mana`, `memory`, `revenge`, `level` (mark level),
`execute` (extra strain strikes on an enemy under half life); `mark` (one more mark skill run);
`strain`, `strainskill`, `per`, `chainmissile`, `chainskill` (used only where the rule has none);
`selfskill`, `selfroutine`, `selfmax`, `selflife` (each call the caster gains one stack of a self
kind keyed by `selfskill`, at most `selfmax`, lasting `selflife` frames, and do routine
`selfroutine` (0 = 18) runs from the caster with skill `selfskill` at level = the stacks).

### `procs.txt`

`event`, `skill` (0 = every rule without `noproc`), `needs` (passive's skills.txt row), `chance`,
`chanceper` (percent, and tenths of a percent per level above 1), `cap` (percent, 0 = 100),
`state` (0 = any), `missile`, `procskill` (0 = `needs`), `mode`, `amount`, `amountper`.

- event 1, on strike: per enemy handled, if the caster has `needs`, the enemy carries `state` and
  the roll succeeds, `missile` is placed on it (`mode` 0) or launched at it from the caster
  (`mode` 1) with `procskill` at the caster's level of `needs`. At most 2 procs per call.
- event 2, on stacks spent (`state` = the stack kind): the caster gains
  (`amount` + `amountper` x (level - 1)) / 4 mana per stack spent.
- event 3, while the caster carries `state`: the caster is healed
  (`amount` + `amountper` x (level of `needs` - 1)) tenths of a percent of maximum life per enemy
  handled (at most 5 counted).

### `sheds.txt` (routine 188)

`skill` (calling skill row), `summon` (hidden summon skill row), `routine` (the summon do routine
to run for the owner at the drop's place), `chance` (percent per drop), `cooldown` (frames between
two slimes of one caster).
