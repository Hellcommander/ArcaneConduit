# Warlock: Riftcaller

## 0.4.4: flat space-time spirals

Rift Pair's black and white holes and the moving Space-Time Vortex use a flat, turbulent
accretion spiral around a dark centre. The upright orb/ring-gate layer has been removed from those
effects; they should read as holes in space-time, not freestanding doorways. The white hole uses
the same spiral in a bright, pale-gold palette. The separate Gravitational Lens ring stays as an
outer lensing effect.

## 0.4.3 (2026-11-30): the black hole's lens

Gravitational lensing, two ways (the user's Qud mod gets it from a shader mod):

- **Drawn**: an Einstein ring well outside the black hole's horizon with arcs of background light
  smeared round it, brightest on two opposite sides (`lens` look, texture `rfc_lensring`). Always shows
  (once the rings draw: 0.4.2).
- **Real refraction, an experiment**: no shipping effect bends the picture behind it; the one material
  that does (`Distortion_Billboard`) is only in six test effects in a developer's folder
  (`hd/vfx/personal/rmagan`, Barbarian shout overlays), used by nothing. `rfc_lensripple` is a copy of
  one with its smoke and ribbons hidden (transparent texture), keeping its refraction billboards and
  the stock gaussian distortion map: one burst when the black hole opens and on every thrown enemy. If
  the game draws that material, the ground warps there; if not, nothing shows. If not, real lensing
  would need a D2RLoader render plugin (a post-process refraction pass at the black holes' screen
  spots), much bigger work.

Neither is seen in game yet.

## 0.4.2 (2026-11-30): the portals are drawn

In the first full game run (2026-11-30, mod 0.4.1 + plugin 0.6.0) every skill worked on the server
(`riftcaller.log`), but only the bursts showed: no rings, no vortex. Cause, read in the game image:
the Abyss's client function 9 (0x1B6480) removes a missile on the client at once when its
`CltSubMissile1` is empty, and every ring row had it emptied. Each ring (marker, holes, tear, mines,
hold, compression and fracture zones, Anchor, Afterimage) now spawns `rfcopen` (a short client-only
flash) there and lives on to draw its look; the vortex moved to function 9 too, with the horizon ring
under it. Harness-clean; not yet seen in game. Still open: whether missiles sent through the pair are
drawn (their copies belong to the Warlock on stock rows, which the game may not send to the Warlock's
own client, and the client's own copy of your spell flies on past the black hole).

## 0.4.1 (2026-11-29): modifiers by right-click

The 25 modifier nodes are gone from the page: right-click a skill on the tree to pick its modifiers
(needs SkillModifiers 0.8.0+ and SkillTab4 0.16.0+; Alt+click still switches). Every modifier and what
it does is unchanged (calcs and the Riftcaller plugin's nodes.txt read the same rows); the 25 rows
(same names, `RFC <name>`) are now classless hidden rows with no page cell, icon row or strings, and
the scrolled-window `rfcgrid` picture is no longer used (still copied with `hd`). Harness-clean, not
seen in game.

Version **0.4.1**, 2026-11-29: **all twelve skills and their 25 modifiers** (0.0.x was the spike, Rift Pair alone: 0.0.2
missiles through the pair; 0.0.3 own effects and meshes; 0.0.4 own icon and sounds; 0.0.5 the holes
run the Abyss's client function, after nothing was drawn in game; 0.1.0 Rift Bolt, Rift Mine, Fold
Space; 0.2.0 Space-Time Vortex, Gravitational Lens, Event Horizon; 0.3.0 Accretion, Spatial
Compression, Dimensional Collapse, Rift Mastery, Reality Fracture; 0.4.0 the nodes). Rift Pair works on the server
(the plugin's log, 2026-11-29); **nothing has been seen drawn in game yet**, and the eleven other
skills have not been in game at all. The harness passes.

The whole design is [DESIGN.md](DESIGN.md).

## What is in this version

On its own page behind the Warlock's Eldritch tab (page 31):

```
 level 1    Rift Bolt             Rift Pair
 level 6    Rift Mine                                   Fold Space
 level 12   Space-Time Vortex     Gravitational Lens    Event Horizon
 level 18                         Accretion             Spatial Compression
 level 24   Dimensional Collapse  Rift Mastery
 level 30                         Reality Fracture
```

**Rift Pair** (row 1, column 2):

1. Cast it: a dark seed flies to the cursor. Where it lands a ring marks the black hole. It does
   nothing yet.
2. Cast it again within 3 seconds: a light seed flies out. Where it lands the white hole opens and
   the pair links.
3. The black hole pulls enemies in. One that reaches the centre comes out of the white hole, is
   pushed outward and takes Magic damage. Enemies too big to move stay where they are and take the
   black hole's damage.
4. The pair lasts 4 seconds, about a quarter second more per level. A new cast closes it.
5. No second cast in time: the marker goes and nothing happened.
6. Missiles cross too. A spell of yours that flies into the black hole leaves the white hole at the
   nearest enemy. An enemy's arrow or bolt that flies into it comes out aimed back at the monster
   that fired it, and is yours.

Each cast costs 5 mana. Damage scales with Energy.

**Rift Bolt** (row 1, column 1, 2 mana): a tear opens just behind the target (or the cursor) and a
bolt comes out of it at you. It hits the enemy in the back and knocks it a step your way, or towards
your black hole while a pair is open. The tear stays 2 seconds and cuts what stands in it.

**Rift Mine** (row 2, column 1, needs Rift Bolt, 6 mana): throw a charge. It lies in wait for up to
20 seconds. An enemy within about 3 yards sets it off: it drags everything round it to its centre
three times in 1.5 seconds, then bursts. The survivors are thrown into your black hole while a pair
is open, else straight outward. A charge thrown into an open black hole goes off at the white hole.
Up to 3 mines; a fourth removes the oldest.

**Fold Space** (row 2, column 3, needs Rift Pair, 3 mana): only with a pair open. Cast at an enemy
within 12 yards of either hole: it is folded through and thrown out of the white hole. Cast on the
ground: you step through the pair and come out of the hole farther from you, with a shock that
knocks back enemies where you arrive. With no pair it does nothing.

**Space-Time Vortex** (row 3, column 1, needs Rift Mine, 8 mana): a small black hole rolls to the
target at walking pace (3 seconds, a little longer per level), dragging the enemies it catches
along, and where it stops it holds them a second. With a pair open it rolls into your black hole
instead (it turns if a pair opens while it rolls), and everything it carries comes out of the
white hole. Enemy missiles that pass close to it bend away. One at a time.

**Gravitational Lens** (row 3, column 2, passive, needs Rift Pair): your black hole takes missiles
within 3 yards (1 more per 10 levels) instead of only those that reach its centre, and a missile
that crosses comes out at 20% + 3% per level more skill level, so it hits harder.

**Event Horizon** (row 3, column 3, passive, needs Fold Space): enemies near your wells (the black
hole, a mine going off, a vortex and where it holds) are slowed (moving, attacking, acting) by up
to 15% + 2% per level, at most 60%, less towards the edge, even those too big to move. Standing at
your white hole you run 20% and cast 15% faster.

**Accretion** (row 4, column 2, passive, needs Gravitational Lens): your black hole gains mass from
what goes through it (an enemy 10, a missile 3) and loses 8% every 5 ticks. Mass widens its pull (1
subtile per 10 mass, at most 4 more) and keeps the pair open past its time (0.2 s per 10 mass).
Missiles that cross are held (up to 10) and the white hole spits them at the enemy nearest it (40%
a tick). A pair that runs its full time collapses in a burst, harder (and up to 2 yards wider) for
each enemy it threw.

**Spatial Compression** (row 4, column 3, needs Event Horizon, 12 mana): a zone of 4 yards shrinks to
half over 4 seconds, carrying enemies inward. Every 0.4 seconds it crushes what is inside, with one
more burst per 100% of: 10% per enemy inside, and how far it has shrunk. Enemies too big to move get
an extra burst on them. Needs no pair.

**Dimensional Collapse** (row 5, column 1, needs Space-Time Vortex, 10 mana): detonates everything you
have open at once: the pair (50% power just after it links, 100% at the end of its time; it ends),
every waiting mine (60%), the vortex, every tear. Nothing open: nothing happens.

**Rift Mastery** (row 5, column 2, passive, needs Accretion): +8% damage per level to every skill of
the page (their own and their missiles'). Enemies thrown by a pair, a mine, Fold Space, a vortex or
Reality Fracture are Rift-Touched for 6 seconds: -8% (1% more per level, at most 30%) Magic
resistance.

**Reality Fracture** (row 6, column 2, needs Rift Mastery and Dimensional Collapse, 30 mana, 30 s
cooldown): a warning ring for 1.5 seconds, then space breaks in 8 yards for 5 seconds. Every 0.4
seconds up to three enemies inside are thrown to random spots, hurt where they land and
Rift-Touched. Missiles flying inside come out somewhere else in it: an enemy's at its shooter, yours
at an enemy inside. At the end everyone inside is dropped at the centre for a blast that grows 5%
per throw (at most x3).

Where a number has to change during play (a blast's power, the crowd), the game gives a missile no
damage factor, so the plugin scales the blast's skill level, or makes more bursts.

## Modifiers

Right-click a skill on the tree to pick its modifiers (the Skill Modifiers plugin's picker; up to
0.4.0 they were nodes past column 3). The Enhanced one comes free at 5 points in the skill; of the
others you pick one at a time, free to change (the Skill Modifiers plugin). Every pick gives
something and takes something.

| Skill | Enhanced (5 points) | Picks |
|---|---|---|
| Rift Bolt | tear +1 s | **Backlash**: knock 3 yd instead of 1, -25% damage. **Scatter**: tears behind up to three enemies near the target, -50% damage, no knock. |
| Rift Pair | pair +1 s | **Singularity**: pull radius x1.75 and a second pull from further out; the pair lasts 10% less. **Fixed Point**: the pair lasts 75% longer; pull radius -15%. **Riftwalker**: the exit carries you to the white hole; +10% life; thrown enemies land beside you, unpushed; pull radius -20%. |
| Rift Mine | goes off from 1 yd further | **Hunting Mine**: creeps towards the nearest enemy; only one mine, waits half as long. **Cluster**: the burst leaves three small mines (40%); survivors are not thrown. |
| Fold Space | shock +2 yd | **Swap**: you and the enemy nearest the far hole trade places; no shock. **Afterimage**: a 2-second pull stays where you stood; Fold Space then waits 2 s. |
| Space-Time Vortex | travels +1 s | **Binary**: two vortexes side by side, each half the drag radius. **Anchor**: does not travel, holds at the target 50% wider, cannot feed the black hole. |
| Spatial Compression | +1 s | **Vise**: half the radius, damage grows twice as fast. **Slow Press**: twice as long, -40% damage per crush. |
| Dimensional Collapse | +20% damage | **Implosion**: survivors drawn to each blast; a fresh pair at 30% instead of 50%. **Twin Collapse**: the white hole bursts too; -30% damage. |
| Reality Fracture | warning 0.5 s shorter | **Roaming Fracture**: drifts towards you; radius -30%. **Slow Fracture**: twice as long, throws half as often. |

Changed from DESIGN.md, because the game cannot do it as written: **Afterimage** is a pull where you
stood, not a decoy (no monster to summon); **Fixed Point** has no free Fold Space (a skill's mana
cost cannot depend on a node) and no "no Exhaustion" (there is no Exhaustion); it trades pull radius
instead of pull speed (the pull period is a plain number); **Singularity** does not pull your own
minions; **Binary** vortexes roll side by side, not round each other. Option *Skill modifiers* (on)
turns them off.

## Needs

| Plugin | Version | Why |
|---|---|---|
| SkillTab4 | 0.16.0 or later | draws page 31; right-click a skill for its modifiers |
| Skill Modifiers | 0.8.0 | gives and takes the modifiers, the right-click picker (option Skill modifiers). Without it the modifiers do nothing. |
| IconSheets | 0.1.0 | shows the 12 own skill icons (sheet 31). Without it: Abyss's icon. |
| AssetMerge | any | shows the three own meshes. Without it the effects play without them. |
| Riftcaller | 0.6.0 (`<game>\mods\Riftcaller`) | runs every cast and missile of the page, the passives and the modifiers. **Without it the skills do nothing.** |

Enable them in D2RMM's Plugins tab, and import `dev\sealed\sealedaudio-riftcaller.zip` (drop it into D2RMM's `d2rloader` folder) for the sounds. Use a throwaway Warlock.

## Options

| Option | Default | |
|---|---|---|
| Own sounds | on | The four sealed sounds. Off: Abyss's sounds. |
| Own icons | on | The 12 own skill icons through IconSheets (the sheet's 25 modifier pictures are unused since 0.4.1); the frame follows the Custom Icon Pack's theme. |
| Own effect meshes | on | Writes the AssetMerge rows for the three meshes. |
| Missiles cross the pair | on | Off: only enemies cross (and a Rift Mine charge does not cross either). |
| Push thrown enemies outward | on | Off: they are only moved to the white hole. Turn off if thrown enemies behave oddly. |
| Mark the Warlock while a rift is open | on | A tint during the 3 seconds, a state while linked. Off: no states. |
| Skill modifiers | on | The 25 modifiers (right-click a skill). Off: none. |
| +Skill scaling for bigger trees | on | As in the other page mods. |
| Testing: all skills at level 1 | off | As in the other page mods. |

## Looks

All drawn for this mod (`dev\build_effects.py`: eleven textures, eleven effects) on two palettes:
lightless violet with a thin white rim for the black hole, white with pale gold and ice blue for
the white hole.

| Missile | Look |
|---|---|
| Seeds | The mod's own three-bladed splinter mesh, dark for the first cast, white for the second. |
| Marker | A broken ring with a cross at its centre on the ground: nothing is open yet. |
| Black hole | An event horizon ring with lensed arcs on the ground, and over it the own singularity mesh (a ball wound into spiral grooves) on a turning disc of drawn spiral arms. |
| White hole | The own ring-gate mesh on a bright disc. |
| Eject | A white burst. The same burst is Rift Mine's blast and Fold Space's arrival shock. |
| Rift Bolt | The splinter mesh in a pale lavender ramp; its tear is the event horizon ring in violet. |
| Rift Mine | The singularity mesh in the pale ramp: thrown, then on the marker ring while it waits, on the horizon ring while it goes off. |
| Space-Time Vortex | The black hole's own singularity look, rolling; where it holds, on the horizon ring. |
| Event Horizon | Slowed enemies carry the marker's violet tint. |
| Inward blasts | Accretion's collapse, Spatial Compression's crush, Dimensional Collapse, Reality Fracture's snap: the burst in the black hole's violet ramp. |
| Spatial Compression | The horizon ring in a pale ramp. |
| Reality Fracture | The marker ring as the warning, the violet tear ring as the broken space, the white burst where a thrown enemy lands. |

The three meshes are made from numbers in `dev\build_meshes.py` (no donor shape); stills are in
`dev\meshes\preview`.

**Icons** (`dev\build_icons.py`, drawn in code), in the game's frame or the Custom Icon Pack's two:
Rift Pair a black hole in a violet swirl joined to a white hole by a thread of bent light; Rift Bolt
a jagged tear with a bolt of light coming out of it at you; Rift Mine a spiral-wound charge in a
dashed ring with streaks drawn inward; Fold Space a dark ring and a white ring joined by a folded
ribbon; Space-Time Vortex a small black hole rolling with a spiral wake; Gravitational Lens three
light paths bending into a black hole; Event Horizon a clock-ticked ring whose bands crowd towards
the centre; Accretion a heavy black hole with an edge-on disc; Spatial Compression a grid bowed in
to a point inside a closing ring; Dimensional Collapse a blast with three smaller ones and flying
shards; Rift Mastery a sigil with the pair on a circle; Reality Fracture space cracked like glass with
small rifts in the pieces. Each node (unused since 0.4.1) showed its skill's picture dimmed under a glyph: a gold plus
for Enhanced, a pale sign for each pick (an arrow back, three rings, a spiral, a pin, a step, a swap,
a ghost, two rings, an anchor, a vise, an hourglass, inward arrows, a drift arrow). They sit on their own
Warlock icon sheet 31 (the IconSheets plugin), so the class atlas, which Void Magic ships, is not
touched.

**Sounds** (`dev\build_audio.py`, Stable Audio 3 through the toolkit, each checked against the
library and shipped only sealed):

| Sound | Plays |
|---|---|
| `rfc_seed` | each cast of Rift Pair, Rift Bolt and Rift Mine: a dark shard flung from the hand |
| `rfc_anchor` | the marker, a tear or a laid mine appears, and Fold Space's cast: a low thrum pinned in place |
| `rfc_link` | the pair opens, a mine goes off: an inward suction into a ringing hum |
| `rfc_eject` | an enemy is thrown out of the white hole, a mine bursts, Fold Space's arrival shock |

Sound effects created with NOISE ALCHEMY – NOISEALCHEMY.COM
## What to look for in game

`d2rloader\logs\riftcaller.log` writes one line per step, so it shows where a run stopped.

1. The page: a "Riftcaller" tab on the Warlock, Rift Pair in row 1, column 2, on its own picture.
2. First cast: a seed flies, a ring appears at the cursor, the Warlock is tinted. Log: `cast: dark
   seed`, `land: dark seed`.
3. Wait 3 seconds: the ring goes. Log: `fizzle`.
4. First cast, then a second: a second seed, then both holes. Log: `cast: light seed`, `link:`.
5. Enemies near the black hole are dragged in, again and again.
6. An enemy at the centre appears at the white hole and is pushed away from it. Log: `swallow:`.
7. It takes damage there.
8. A third cast while the pair is open does nothing (log `cast: ignored`); once the pair has
   ended (log `end:`), a cast starts a new one.
9. With a pair open, cast another spell (Miasma Bolt) into the black hole: it should vanish there
   and fly out of the white hole at an enemy. Log: `cross: own missile`.
10. Open a pair in front of archers or shamans: their shots that reach the black hole should come
    back at them. Log: `cross: enemy missile`.
11. Rift Bolt at an enemy: a tear opens behind it, a bolt flies from it at you and hits the enemy,
    which is knocked a step your way. Log: `bolt: tear`, `bolt: leaves the tear`, `bolt: knocks`.
12. Rift Mine on the ground ahead of enemies: the charge lands and waits; when they come it pulls
    them three times and bursts, and they are thrown outward (into the black hole with a pair open).
    Log: `mine: thrown`, `mine: lies`, `mine: goes off`, `mine: bursts`.
13. Open a pair, then Fold Space on the ground: you come out of the far hole. Log: `fold: the
    Warlock steps`. Fold Space at an enemy near a hole: it comes out of the white hole. Log: `fold:
    monster`.
14. Space-Time Vortex with no pair: it rolls, drags enemies, holds where it stops. Log: `vortex:
    rolls`, `vortex: stops`. With a pair: it rolls into the black hole and its riders come out of the
    white hole. Log: `vortex: swallowed`. Archers shooting past it: `bend:`.
15. Gravitational Lens (a point in it): enemy shots that pass near the black hole, not only through
    its centre, come back. The `cross:` lines show the copy's level.
16. Event Horizon (a point in it): enemies near a black hole move and attack slower, tinted violet.
    Log: `horizon: ... slowed`. Stand on the white hole: `horizon: the Warlock ... hastened`.
17. Accretion: a pair that throws enemies lives longer and ends in a burst. Log: `accretion:`,
    `end: ... past its Range ... collapse made`. Enemy shots that cross come out later, one by one.
18. Spatial Compression on a pack: they are drawn in, crushed. Log: `compress:`.
19. Dimensional Collapse with a pair, a mine and a vortex out: they all go off. Log: `collapse: N blasts`.
20. Rift Mastery (a point in it): thrown enemies show `touch:` in the log.
21. Reality Fracture on a pack: the warning, then enemies jump about, then all at the centre and a
    blast. Log: `fracture:`.
22. Modifiers: right-click each skill; Enhanced turns on at 5 points; pick one of each skill's others.
    Riftwalker: the exit carries you to the white hole (log `link: Riftwalker`). Every node the
    plugin acts on writes `node: effect N ... is on` the first times.

## Rebuild

```
$g = '<game>'; $m = '<this folder>'; $t = '<toolkit>\Tools\DiabloII'
python "$m\dev\build_meshes.py"      # from Bash, not PowerShell
python "$m\dev\build_effects.py"
python "$m\dev\build_icons.py"
python "$m\dev\build_audio.py"         # GPU: not while the game or another GPU job runs
python "$t\AssetMerge.py" models --mod $m --game $g
python "$t\StockRows.py" --game $g $m
python "$t\SkillTreeArt.py" draw --game $g --class wa --spec "$m\dev\rfc_skill_page.json" --out "$m\hd" --name rfcskilltree --ref-page 1 --top 1,3 --bottom 6,3 --arrow 1,3
python "$t\SkillTreeArt.py" draw --game $g --class wa --spec "$m\dev\rfc_grid.json" --out "$m\hd" --name rfcgrid --ref-page 1 --top 1,3 --bottom 6,3 --arrow 1,3
& "$t\Test-D2RMod.ps1" -GamePath $g -Mod $m
```

The page picture already has all twelve cells of the design and their arrows.
