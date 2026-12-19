# Warlock: Riftcaller (design; all twelve skills and the 25 nodes built)

**Built so far:** mod 0.0.1-0.0.5 and plugin Riftcaller 0.1.0-0.2.1 = Rift Pair; mod 0.1.0 / plugin
0.3.0 Rift Bolt, Rift Mine, Fold Space; mod 0.2.0 / plugin 0.4.0 Space-Time Vortex, Gravitational
Lens, Event Horizon; mod 0.3.0 / plugin 0.5.0 (2026-11-29) Accretion, Spatial Compression,
Dimensional Collapse, Rift Mastery, Reality Fracture, at the numbers below; mod 0.4.0 / plugin
0.6.0 the 25 modifier nodes.

Made differently or left out (2026-11-29):
- Nodes: Afterimage is a 2-second pull where you stood, not a decoy; Fixed Point trades pull
  radius (not speed) and has no free Fold Space; Singularity does not pull your minions; Binary
  vortexes roll side by side, not round each other.
- No Exhaustion (so Accretion's "0.5 s off Exhaustion" is not there either).
- The pull is not weaker on Champions and Uniques; Fold Space drags them all the way.
- Fold Space costs 3 mana on an enemy too.
- The vortex does not wander.
- Event Horizon hastens only the Warlock, not allies.
- Rift Mastery: no extra pull strength; Rift-Touched gives no kill credit or mana (a kill hook).
- Dimensional Collapse: no half damage for a second blast; the blast radius does not grow with mass.
- Where power must vary in play (Gravitational Lens's bonus, Collapse's 50-100%, Compression's
  crowd, Fracture's snap), the game has no per-missile damage factor: the plugin raises the
  missile's skill level or makes more bursts.

Rift Pair runs on the server in game (log); nothing has been seen drawn yet, and the other eleven
skills have not been in game. See [README.md](README.md).

An extra page of the Warlock's **Eldritch** tab, SkillPage **31** (`Tab31`; SkillTab4's README
lists 31-39 as free), next to Vanguard (24) and Mastermind (25). 12 skills on its own picture,
modifier nodes to the right of them (the page scrolls). Magic damage, scaled by Energy.

- D2RMM mod: `mods\WarlockRiftcaller`. Plugin: `Riftcaller` (D2RLoader). Tab label: "Riftcaller".
- Draft of 2026-11-19. It merges three things:
  1. the Cortex IDE draft "Rift magic" (built on your Qud mod *Improved and Rebalanced Space Time
     Vortex* 2.6.0) and the decisions you made there,
  2. your Copilot draft (weaponised portals, moving vortexes, Rift Mine, the 12-skill lineup),
  3. the name: **Riftcaller**.
- Every number is a starting value to tune.

## Decided by you

| | |
|---|---|
| Form | A skill page mod like the other class pages, an Eldritch sub-tree. |
| Name | Riftcaller. |
| Casting the pair | Two stages. A fast projectile places the black hole, the skill then shifts to a second spell, and a second fast projectile places the white hole. Plugin work as needed. |
| Exit not placed | After 3 s the black hole fizzles with no effect. |
| Riftwalker | Rift Exit carries the Warlock to the white hole. The white hole stays where it opened. |
| Town | No town link anywhere. Rifts are for combat. |
| Purpose | Weaponised portals, as in the Portal games: teleporting, and sending projectiles back at their targets. |
| Rift Mine | Pulls targets to its centre and explodes at its end. The blast throws the survivors into your black hole (decided 2026-11-19). |
| Size | 12 skills (decided 2026-11-19). The Cortex draft's 11 and the Copilot draft's 12 were merged, not added. |
| Also wanted | Moving space-time vortexes. |

## The idea

A Riftcaller does not throw damage at enemies. They change where things are: enemies, their own
spells, the enemy's arrows. Four rules carry the whole page.

**1. The pair.** Rift Pair opens a black hole and a white hole and links them. The black hole pulls.
One pair at a time.

**2. What goes in comes out.** Anything that reaches the centre of the black hole leaves through the
white hole:

| What crosses | How it comes out |
|---|---|
| An enemy | Thrown out, takes Magic damage, knocked away from the white hole. If it lands on another enemy both are hurt (in Qud, expelled objects hit what is near the white hole). |
| Your missile (any Warlock spell, not only this page's) | Aimed at the enemy nearest the white hole. |
| An enemy missile | Aimed back at whoever fired it, and it now counts as yours. |
| The Warlock | Steps out at the other hole (Fold Space). |
| A Rift Mine, a Space-Time Vortex | The mine comes out armed. The vortex is swallowed and its load is thrown out. |

**3. Too big to move is crushed.** Act bosses and other monsters that cannot be moved are never
swallowed or dragged. Wherever a skill would move them, they take that pull as tidal damage instead.
So the page still works on bosses, and Spatial Compression is built for them.

**4. Let it run, or collapse it.** A pair that lives its full time ends in a burst that grows with
what it swallowed. Dimensional Collapse ends everything now, for less. That is the Collapse
Singularity / Hawking evaporation choice from the Qud mod.

Three things pull, and they share one gravity routine: the **black hole**, a **Rift Mine** going
off, and the moving **Space-Time Vortex**. Pull is weaker on bigger monsters, as in the Qud size
table: normal monsters x1, Champions x0.6, Uniques x0.3, immovable ones not at all (rule 3).

## Tree

Cell = level row, column. Levels 1, 6, 12, 18, 24, 30.

```
            column 1                column 2                column 3
 lvl 1      Rift Bolt               Rift Pair
              |                     /   |    \
 lvl 6      Rift Mine              /    |     Fold Space
              |                         |        |
 lvl 12     Space-Time Vortex       Gravitational Lens      Event Horizon
              |                         |                    |
 lvl 18       |                     Accretion               Spatial Compression
              |                         |
 lvl 24     Dimensional Collapse    Rift Mastery
                      \                 |
 lvl 30                             Reality Fracture
```

Column 1 is what you throw. Column 2 is the pair. Column 3 is space and time themselves.

## Skills

Build: **Data** = text files only. **Plugin** = needs the Riftcaller plugin. Both where marked.

### Rift Bolt (1,1) active, the filler
A tear opens behind the target and a bolt comes out of it *towards you*. It hits the enemy in the
back and knocks it a step your way, or towards your black hole when a pair is open. The tear stays
for 2 s and cuts enemies that cross it.
- Numbers: 2 mana. Knock 1 yd. Tear 2 s.
- Not a copy: the stock bolts (Miasma Bolt, Eldritch Blast) leave the hand and push away. This one
  arrives from behind and pulls.
- Build: Data + plugin (a missile made behind the target; which way a missile knocks back is not
  checked).

### Rift Pair (1,2) active, the core, two-stage cast
Stage 1 fires a fast dark seed. Where it lands a dormant black hole appears: a marker, no pull yet.
The skill shifts to **Rift Exit**. Stage 2 fires a fast light seed. Where it lands the white hole
opens, the pair links, and the pull and rule 2 start.
- Numbers: seeds very fast, 0.1 s cast. Exit window 3 s, then the black hole fizzles. Lifetime
  4 s + 0.25 s/level from the link. Pull radius 4 yd + 1 per 20 Energy (max +3).
- Without Gravitational Lens only missiles that hit the hole itself (1 yd) cross.
- Exhaustion instead of a cooldown: a cast within 10 s of the last one adds a stack, -15% pull and
  lifetime per stack, 3 stacks at most.
- A new pair closes the old one quietly (no burst).
- Build: Data + plugin. See "How Rift Pair is cast".

### Rift Mine (2,1) active, needs Rift Bolt
Throw a charge of rift energy. It lies dormant until an enemy comes near, then goes off: three
pulses drag everything around it to its centre, then it bursts. Whatever survives the burst is
thrown: into your black hole when a pair is open, straight outward when not.
- Numbers: dormant up to 20 s, trigger radius 3 yd, pull radius 5 yd, 1.5 s from trigger to burst.
  Up to 3 mines.
- With the pair: throw a mine into the black hole and it comes out of the white hole already going
  off. Or lay it at the white hole and let the pair deliver enemies onto it.
- Not a copy of Abyss (pull, then collapse): the mine is laid ahead and waits, it is small and you
  have several, and its blast sends the survivors somewhere.
- Build: Data (a waiting missile that enemies walk into, then a copy of the Abyss pull piece) +
  plugin (the throw at the end, crossing the pair).

### Fold Space (2,3) active, needs Rift Pair
Only works while a pair is open.
- Cast on the ground: you step through the pair and come out of the other hole. A small shockwave
  knocks enemies back where you arrive.
- Cast on an enemy within 12 yd of either hole: the space between it and the black hole folds. It
  is dragged in and thrown out of the white hole. Champions and Uniques are dragged half-way.
- Numbers: 3 mana on yourself, 8 on an enemy. No cooldown.
- It does not overlap Mastermind's Shadow Step: with no pair it does nothing.
- Replaces Rift Step and Tidal Grasp from the Cortex draft, and the Copilot draft's Fold Space.
- Build: Plugin.

### Space-Time Vortex (3,1) active, needs Rift Mine
A small black hole that travels. It rolls from you to the target spot at walking pace, wandering a
little, and drags along the enemies it catches. Where it stops it holds them for a second, then
evaporates. Enemy missiles that pass close bend away around it.
- With the pair: it steers into your black hole. Everything it carried is swallowed and thrown out
  of the white hole, and the black hole gains its mass (Accretion).
- Numbers: travels 3 s + 0.1 s/level, drag radius 3 yd. One at a time.
- From the Qud mod: there the black hole itself moves towards its target and wanders (15% a turn,
  at most 5 tiles off course), and its gravity deflects projectiles passing nearby.
- Build: Data + plugin. The Abyss movement function ends in the plain movement, so a copy with a
  speed moves and still ticks; with the plugin's flag reset it pulls as it goes (read in the game
  code, not seen in game). Steering and carrying are plugin work.

### Gravitational Lens (3,2) passive, needs Rift Pair
The black hole bends missiles into itself from further away, and what leaves the white hole hits
harder. This is the "send it back" skill.
- Numbers: enemy missiles within 3 yd + 1 per 10 levels curve into the black hole. Returned enemy
  missiles +20% + 3%/level damage. Your own missiles through the pair get the same bonus.
- A missile crosses once. No endless loops.
- Build: Plugin.

### Event Horizon (3,3) passive, needs Fold Space
Time thickens around every well you make (black hole, a mine going off, the vortex): enemies are
slowed, more the closer they are. You and allies near your white hole act faster.
- Numbers: slow up to 15% + 2%/level, max 60%. Near the white hole (3 yd): +20% run, +15% cast rate.
- From the Qud mod's time dilation (2.6.0).
- Build: Data.

### Accretion (4,2) passive, needs Gravitational Lens
The black hole gains mass from all it swallows: enemies, corpses, missiles, a mine, a vortex.
- Mass adds pull radius and lifetime. It decays 8% per tick, as in Qud.
- Swallowed elemental missiles are stored (up to 10) and the white hole spits them at enemies
  (40% chance per tick).
- A pair that lives its full time bursts as it closes: radius 1 yd + 1 per 2 swallowed (max +2),
  damage per swallowed enemy.
- Each swallowed enemy takes 0.5 s off your Exhaustion.
- Holds Hawking Radiation from the Cortex draft, to keep the tree at 12.
- Build: Plugin.

### Spatial Compression (4,3) active, needs Event Horizon
Squeeze the space in an area. The zone shrinks to half its size and carries enemies inward with it.
Everything inside takes Magic damage every 0.4 s, more the smaller and more crowded the zone is.
What cannot be moved takes double. Needs no pair.
- Numbers: radius 4 yd, 4 s, +10% damage per enemy inside.
- This is the page's boss skill and its damage when no pair is open.
- Build: Data + plugin (shrinking, counting).

### Dimensional Collapse (5,1) active, needs Space-Time Vortex
Detonate everything you have open, at once.
- The pair: power 50% just after the link, rising to 100% at the end of its lifetime. Radius grows
  with mass.
- Every mine: one that is still dormant bursts at 60% without its pull.
- The vortex: drops and blasts what it carries.
- Every tear left by Rift Bolt.
- An enemy caught by two blasts takes the second at half. Nothing open: nothing happens.
- Replaces Collapse Singularity from the Cortex draft and now covers the whole page.
- Build: Plugin.

### Rift Mastery (5,2) passive, needs Accretion
- +8%/level damage to every Riftcaller skill, +3%/level pull strength.
- **Rift-Touched**: an enemy that crossed a pair or was thrown by a mine is marked for 6 s. It takes
  +8% + 1%/level Magic damage (max 30%), and if it dies to anything the kill is yours and gives mana.
  From the Qud mod's passed-through effect.
- Build: Data + plugin (the mark needs the crossing event).

### Reality Fracture (6,2) active, the ultimate, needs Rift Mastery and Dimensional Collapse
A windup marker appears at the cursor, as in Qud, so enemies are warned. Then space breaks in a wide
area for a few seconds.
- Small rift pairs open and close at random inside it and throw enemies from spot to spot. Each
  throw deals Magic damage and marks them Rift-Touched.
- Enemy missiles that enter come out aimed at their shooters. Your missiles that enter come out at
  an enemy inside.
- At the end reality snaps back: every enemy inside is dropped at the centre and takes a blast that
  grows with the number of throws.
- Numbers: windup 1.5 s, radius 8 yd, 5 s, cooldown 30 s.
- Build: Plugin.

### Rift Exit (no cell) hidden
Stage 2 of Rift Pair. No points; its level copies Rift Pair.

## How Rift Pair is cast

| Step | What you see | How it is built |
|---|---|---|
| 1. Cast Rift Pair | A fast dark seed flies to the cursor. Where it hits, a dormant black hole marker appears. | Data: seed missile with the black hole as its hit sub-missile. Blade Warp's missile is the model for a fast seed (speed 36). |
| 2. The skill shifts | The same button now casts Rift Exit, for 3 s. | Plugin: a state on the Warlock. While it is on, the plugin runs Rift Exit when Rift Pair is cast, so one button and one hotkey do both steps. Your WarlockPact plugin already runs another skill row while a state is on (routine 174). |
| 3. Cast Rift Exit | A fast light seed flies out. Where it lands the white hole opens and the pair links. | Data for the seed. Plugin links the holes and applies rule 2. |
| 4. Back to Rift Pair | The state ends when the exit lands, the 3 s run out, the Warlock dies or leaves the area. | Plugin. |

Showing Rift Exit's own icon on the button is a second, separate job. Swap Cast (wild-healer) has
the functions that set a player's selected skill, but its addresses are for game builds 3.3 and
have to be found again on 3.4.95041. The state version above works without them.

## Modifier nodes

Same rule as SorceressElementalist and PaladinOaths: nodes sit in the skill's own row, columns 4-6
for tree column 1, 7-9 for column 2, 10-12 for column 3. The first is the Enhanced node (automatic
at 5 points), then one pick. Every pick gives something and takes something.

| Skill | Columns | Node | What it does |
|---|---|---|---|
| Rift Bolt | 4-6 | Enhanced Rift Bolt | Tear lasts 1 s longer. |
| | | Backlash | Knocks the target 3 yd instead of 1. Damage -25%. |
| | | Scatter | Three tears on three targets. Each bolt at 50%, no knock. |
| Rift Pair | 7-10 | Enhanced Rift Pair | Lifetime +1 s. |
| | | Singularity | Pull radius x1.75, pull speed x1.6. Lifetime x0.9, and your minions are pulled too. |
| | | Fixed Point | Lifetime x1.75, no Exhaustion, Fold Space on yourself is free. Pull speed x0.85. |
| | | Riftwalker | Rift Exit carries you to the white hole, which stays put. Lifetime x1.1. Enemies come out with no push, so they land beside you, and pull x0.8. |
| Rift Mine | 4-6 | Enhanced Rift Mine | Trigger radius +1 yd. |
| | | Hunting Mine | Drifts slowly towards the nearest enemy. Only one mine, dormant half as long. |
| | | Cluster | Bursts into three small mines at 40% each. Survivors are not thrown. |
| Fold Space | 10-12 | Enhanced Fold Space | Arrival shockwave +2 yd. |
| | | Swap | You and the enemy nearest the far hole trade places. No shockwave. |
| | | Afterimage | A decoy stays where you stood for 2 s. Fold Space gets a 2 s cooldown. |
| Space-Time Vortex | 4-6 | Enhanced Vortex | Travels 1 s longer. |
| | | Binary | Two half-size vortexes that orbit each other. Each drags half as hard. |
| | | Anchor | Does not travel: sits at the target and pulls 50% wider. Cannot feed the black hole. |
| Spatial Compression | 10-12 | Enhanced Compression | Lasts 1 s longer. |
| | | Vise | Half the radius, damage grows twice as fast. |
| | | Slow Press | Lasts twice as long. Each tick -40%. |
| Dimensional Collapse | 4-6 | Enhanced Collapse | +20% blast damage. |
| | | Implosion | Survivors are pulled to each centre. Lowest power 30% instead of 50%. |
| | | Twin Collapse | The white hole bursts too. Each blast at 70%. |
| Reality Fracture | 7-9 | Enhanced Fracture | Windup 0.5 s shorter. |
| | | Roaming Fracture | The zone drifts towards you. Radius -30%. |
| | | Slow Fracture | Lasts twice as long, throws half as often. |

Rift Pair has four cells (Enhanced and the three exclusive Qud paths). Row 1 has no skill in tree
column 3, so column 10 is free there.

## Where each idea went

| From | Idea | In this draft |
|---|---|---|
| Copilot lineup | Rift Bolt | Kept, as the bolt that arrives from behind. |
| | Rift Mine | Kept, level 6. Hunting Mine is its node. |
| | Snap Portal | Rift Pair, with your two-stage cast. |
| | Event Horizon (standing vortex) | The passive Event Horizon. The standing vortex is the Anchor node. |
| | Rolling Rift, Micro Vortex | Space-Time Vortex. |
| | Spatial Compression | Kept, as the boss skill. |
| | Fold Space | Kept, merged with Rift Step and Tidal Grasp. |
| | Rift Reflection | Rule 2 plus Gravitational Lens. |
| | Singularity | The Singularity path and Accretion's mass. |
| | Dimensional Collapse | Kept. |
| | Reality Fracture | Kept as the ultimate, with the Qud windup marker. Roaming is its node. |
| | Rift Mastery | Kept. |
| Cortex draft | Rift Step, Tidal Grasp | Fold Space. |
| | Rift-Touched | Inside Rift Mastery. |
| | Collapse Singularity | Dimensional Collapse. |
| | Hawking Radiation | Inside Accretion. |
| | Space-Time Rupture | Reality Fracture. |
| Left out | Rift Energy as a second resource | The game has mana. Swallowed things feed mass instead. |
| | Ceiling and floor portals, endless falls | The game has no height. |
| | Void Horror summons | That is Demonology's job. |
| | Spells that loop and grow each pass | A missile crosses once, or it never ends. |

## Engine notes (game files 3.4.95041)

- **Abyss**: the pull is in its missile `abysscenter` (movement function 39: every `Param1` frames,
  area damage in the row's `Radius`; result flag 0x40 is the pull). So the black hole, a mine going
  off and the vortex can each be an own copy of that piece with own numbers. **Stock pulls only on
  the first tick**; the plugin resets that flag so a hole pulls on every tick. A monster without a
  knockback mode is never pulled: that is rule 3, and the game already works that way.
- **Blade Warp**: missile `bladewarp` (speed 36, hit function 42) takes the caster to where it
  lands. Model for the seeds and for Riftwalker. Its teleport routine moves monsters too (the
  monster AI uses it): that is how a swallowed enemy gets to the white hole.
- **Skill routines**: the Riftcaller plugin has skill routine 189 and missile movement routine 47
  (187 and 188 went to the Sanguimancy plugin the same day; 190 is the last free skill routine,
  48-53 are free movement routines). One routine with the missile's row telling its role was
  enough for Rift Pair.
- The addresses and what was read are in `<game>\mods\Riftcaller\README.md`.
- **Save**: the Warlock has 146 class skills in the table D2RMM last installed. This page adds 38
  (12 skills, Rift Exit, 25 nodes) = 184, under the 255 a save can count. So Skill Limits is not
  needed for this page, unlike the Cortex draft said.
- **Needs**: SkillTab4 0.11.0+ and Skill Tab Layout 0.2.0+ (columns past 3, page arrows),
  SkillModifiers for the nodes.
- **Plugin work, hardest first**: (1) redirect a missile in flight and make it count as the
  Warlock's, (2) move a monster to a point, (3) detonate live missiles on command, (4) the button
  icon swap. None of these is checked against the game yet.
- Own picture (`SkillTreeArt.py`), drawn effects, own icons and sealed sounds come after the skills
  work, as with the other page mods.

## Calls I made (change any)

1. **No pull before the link.** The first hole is a dormant marker. A single portal does nothing,
   it keeps Rift Pair from being a second Abyss, and it makes the 3 s fizzle matter.
2. **Exhaustion, no cooldown** on Rift Pair. It is your Qud mechanic, Fixed Point removes it and
   Accretion works it off.
3. **Rift Pair gets four node cells**: Enhanced and the three paths.
4. **Tab label "Riftcaller"** instead of "Rift".
5. **Redirect covers every Warlock missile**, not only this page's.
6. **Rift Mine with no pair open** throws its survivors straight outward. With a pair open they go
   into the black hole, which you decided.

## Open

No design question. The spike has to be seen in game first: README.md lists what to look for, and
the plugin's README the eight things nobody has seen work yet.

Left out of the spike on purpose: the button showing a Rift Exit icon (the same skill casts both
stages), the pull radius growing with Energy (it grows with level), Exhaustion, the pull being
weaker on Champions and Uniques.
