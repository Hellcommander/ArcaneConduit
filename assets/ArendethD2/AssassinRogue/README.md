# Assassin: Rogue

Diablo IV's Rogue (https://diablo4.wiki.fextralife.com/Rogue_Skills) and Diablo II's Rogues of the
Sightless Eye (archers) as inspiration for the Diablo II Assassin: three new skill pages, two
season pages (options) and two optional upgrades of stock skills. Version 0.5.1 (2026-11-29: modifiers by right-click; 0.5.0: own meshes; 0.2.0 rebuilt the season pages from the Rogue's kit, 0.3.0 the assets: model effects and a kitbashed Seneschal, 0.3.1: Diablo IV skill modifiers, 0.3.2: own trap sources and arrow heads after an effect audit, 0.4.0: own sealed sounds, 0.5.0: own meshes for everything the skills throw and a Seneschal body of its own).
**Not yet run in game**: checked with the toolkit's `Test-D2RMod.ps1` alone, with every option
changed, and with all skill-page mods together (Skill Tab Layout last).

| Page | Behind | SkillPage | Skills |
|---|---|---|---|
| Marksman | Shadow Disciplines | 54 | 10 (bow and crossbow) |
| Subterfuge | Traps (Alchemy Tools is 11) | 55 | 10 |
| Cutthroat | Martial Arts (Knife Arts is 12) | 56 | 10 |
| Seneschal (season option) | Traps | 57 | 10 |
| Infernal Hordes (season option) | Shadow Disciplines | 58 | 10 |

With every page on, the Assassin has 80 class skills (100 with Alchemy Tools and Knife Arts), plus 117 hidden
classless modifier skills with `skillModifiers` on (not class skills since 0.5.1). Use a new Assassin.

## 0.5.1 (2026-11-29): modifiers by right-click, no page nodes

Skill modifiers are now picked by **right-clicking the skill on the tree** (SkillModifiers 0.8.0+
with SkillTab4 0.16.0+ open a picker beside the skill with its modifiers). The modifier nodes in
columns 4-12 are gone: no node skilldesc rows, node strings or scrolled `rogmgrid` page pictures
(`modart\` stays on disk, unused). The 117 modifier rows keep their names and rows but are now
classless with no skilldesc (the Assassin has 117 fewer class skills); modifiers.txt is unchanged.
Alt+click on the skill still cycles the choice. With `skillModifiers` off the output is
byte-identical to 0.5.0. Harness-clean, **not seen in game**.

## 0.5.0 (2026-11-29): own meshes and the Seneschal's own body

Nothing a Rogue skill throws, sets or summons shows a game model any more:

- **20 own meshes** (`dev\build_meshes.py`: every shape built from numbers, every albedo painted
  in code; files in `hd\vfx\meshes\rog\`): steel, shadow (obsidian head, raven fletching),
  aether (crystal head, rune rings) and heart (crimson heart broadhead) arrows; falling steel and
  hellfire arrows for the rains; the Seneschal's clockwork bolt; a leaf-bladed throwing knife;
  a single caltrop and a scatter of six; four iron jaw traps (venom bladder, ice crystals, the
  Sightless Eye on a black pan, red-hot jaws round an ember core) with chain and stake; a clay
  smoke pot with a lit fuse; the shade grenade (violet glass in an iron cage); the spiked shadow
  bomblet; obsidian splinters; broken arrows (steel and hellfire).
- **New looks** for what still showed stock effects: Forceful Arrow's strike (the ice burst in
  shadow with obsidian splinters, it was blue ice), Aether Arrow's burst, the rains' impacts (dust
  or embers, broken arrows where rocks flew; they were ice), Smoke Grenade's cloud (grey, it was
  poison green), Poison Trap's emerald venom cloud, Shade Grenade's burst (shadow, it was a fire
  blast), the thrown grenades and the flying caltrops (tumbling own meshes), the blade fragments.
  The Rain of Arrows' fourth falling missile (`monbliz4`) showed ice shards: it now rains arrows.
- The arrows fly as their own model on the arrow's definition (the stock arrow model is gone);
  ground caltrops and the traps stand as their own models; the rain layer colours its mesh
  through a gradient map, so the falling arrows carry a brightness-coded copy of their albedo and
  a gradient that gives back wood, feather, iron and head colours.
- **The Seneschal's own body** (`dev\seneschal_body.py`): a hooded clockwork sentinel, built,
  rigged (17 bones, rigid parts) and animated (idle, walk, run, attack, hit, death) in code: an
  iron cowl with one violet eye slit, the Inner Sight Lens in its barrel chest, a repeating
  crossbow on the left forearm, a spinning three-blade hub on the right wrist, a caltrop hopper
  and two smoke stacks on its back, a turning gear and the Sisterhood's red tabard at the waist,
  digitigrade legs on three-toed feet. No stock creature is in it: own definition, variant, state
  machine (`dev\own_seneschal_files.py`), own legacy sprites (token `RQ`, 8 directions), own
  monstats2 row and voice (monsounds `rogseneschal` from the mod's sealed sounds; silent without
  `ownSounds`). Only its behaviour row (AI NecroPet, life, resistances) is still the Iron Golem's.
- Needs the **AssetMerge** plugin now (the new models are listed in the game's model index through
  it): 25 model rows and 7 animdata rows.

Harness-clean with every option; **nothing of it seen in game**.

## 0.4.2 (2026-11-26): casts show again

Smoke Grenade and Shade Grenade (and their `rogm sg ... hit` modifier rows) were copied from Teeth and kept its client start routine (`cltstfunc 19`, the
Necromancer bone cast) while this mod clears `cltmissilec` (no stock bone flash). Routine 19
launches that missile, so the client asserts `nMissile >= 0` (`D2Client\src\Skills\SkillsNec.cpp:164`)
and skips the cast's client side: no visible missiles (seen in game on Void Magic's Corrosive
Pulse, 2026-11-26). mod.js now drops routine 19 from the rows it writes or changes that have no
`cltmissilec`, right before skills.txt is written; other mods' rows are left alone. Data only;
harness-clean, not seen in game.

## 0.4.1 (2026-11-20): OnHit rules

The game image shows that missile server hit functions 11 and 23 always answer "stop, no damage"
and 17 answers "no damage" for monsters, so this mod's missiles on them dealt no damage where they
struck, and the ones meant to pass through enemies stopped at the first. The mod now writes rules
for the **OnHit** D2RLoader plugin (`<game>\mods\OnHit`, 0.2.0+; `d2rloader\onhit\hits.txt`):
11 missiles, 11 deal their damage again, 8 fly on through enemies: `rogfacoldarrow` (damage), `rogpsarrow` (damage + pass), `rogrfarrow` (damage), `rogbrarrow` (damage), `rogramonblizb` (damage + pass), `rogclcatapultspikeonground` (damage + pass), `rogptprimepoisoncloud` (damage + pass), `rogfbfrostnova` (damage + pass), `rogtbbladefuryb` (damage + pass), `rogdkbladefuryb` (damage + pass), `rogxccatapultspikeonground` (damage + pass).
The row's own hit function still runs first (marks, curses, sub-missiles as before). A rule is only
written where the row has hit 11/17/23 in that install and no other mod covers it. Without the plugin
nothing changes; option `onHit` (default on) leaves the rules out. Not seen in game.

## Requirements

- D2RLoader plugin **SkillTab4 0.7.0+** (draws pages 4-126). Without it the skills exist but no page shows them.
- **PetAI 0.5.0+** for the Seneschal's Governing Stones (skill routine 179, `commandrules.txt`). Without it they do nothing.
- **SkillLimits** (already installed) so item +skills can name class skills past row 511.
- **AssetMerge** (0.5.0+ of this mod): the own meshes and the Seneschal's body and sprite timings
  reach the game's model index and animdata through it. Without it the meshes are not drawn.
- For the `skillModifiers` option: the **SkillModifiers** plugin **0.8.0+** (`<game>\mods\SkillModifiers`)
  and **SkillTab4 0.16.0+** (right-click a skill on the tree to pick its modifiers).
- Both rule sets are patched: `global\excel` (Reign of the Warlock) and `global\excel\base` (classic).
- Put it anywhere among the page mods; Skill Tab Layout stays last.

## Options

| Option | Default | What it does |
|---|---|---|
| `seasonConstruct` | on | The Seneschal page (Diablo IV's Season of the Construct). |
| `seasonHordes` | on | The Infernal Hordes page (Diablo IV's Infernal Hordes season). |
| `momentum` | on | Burst of Speed also reduces damage taken (5% + 1%/level, max 25%), after D4's Momentum. |
| `cripplingVenom` | on | While Venom lasts your strikes also slow (10% + 1%/level, max 35%). |
| `skillModifiers` | on | Diablo IV skill modifiers for every active skill of the pages (section "Skill modifiers"). Right-click the skill on the tree to pick its modifiers; needs SkillModifiers 0.8.0+ and SkillTab4 0.16.0+. |
| `plusSkillScaling` | on | Same switch as the other page mods (SkillTab4 0.9.0 +skill scaling). |
| `ownSounds` | on | The mod's 13 own sealed sounds (needs the SealedAudio package, see "Sounds"). Off: stock sounds. |
| `testMode` | off | Every page skill at level 1 with no prerequisites. |

## Marksman (page 54, Shadow Disciplines)

Bow and crossbow only (`itypea1 = miss`); the arrow skills use up arrows or bolts (`decquant`).
Page synergy: Precision (+8%/level to every Marksman skill).

| Skill | Cell (stock) | What it is | Engine pieces |
|---|---|---|---|
| Forceful Arrow | Claw Mastery | heavy shot: knockback, target Vulnerable | arrow start 4 + KnockBack + hit 23 -> curse 30 |
| Heartseeker | Psychic Hammer | two arrows that seek the nearest enemy and retarget | Multiple Shot's 8 + seeking movement 7 |
| Precision | Burst of Speed | passive (bow): deadly strike, attack rating, page damage | passiveitype miss |
| Penetrating Shot | Weapon Block | passes through a line, pins (slow) each enemy | passing arrow + hit 23 -> curse 30 |
| Rapid Fire | Cloak of Shadows | one arrow used, five loosed in a stream | still launcher, missile function 15 with no turning |
| Barrage | Fade | five arrows that each ricochet into two | Multiple Shot's 8 + hit 5 (64/32 = 2) |
| Sightless Eye | Shadow Warrior | curse: physical resistance and defense down | curse 30 |
| Trick Shot | Mind Blast | passive (bow): pierce, attack speed | passiveitype miss |
| Steady Aim | Venom | self buff: damage and accuracy up, slower | do 18 |
| Rain of Arrows | Shadow Master | arrows rain over the target spot for 2 s | placed 28 + storm centre (missile function 8) |

## Subterfuge (page 55, Traps)

Page synergy: Exploit.

| Skill | Cell (stock) | What it is | Engine pieces |
|---|---|---|---|
| Caltrops | Fire Trauma | six lobbed spikes land as caltrops that cut and hobble | fan 8 + lobbed missile + standing spikes with hit 23 -> curse 30 |
| Poison Trap | Shock Field | hidden trap, first touch leaves a poison cloud | placed 28 + one-touch trap + hit 11 |
| Smoke Grenade | Blade Sentinel | flask: enemies in the smoke lose attack rating and speed | thrown flask + hit 23 -> curse 30 |
| Concealment | Charged Bolt Sentry | self buff: speed, deadly strike, damage reduction (8 s cooldown) | do 18 |
| Exploit | Wake of Fire Sentry | passive: crushing blow, open wounds, page damage | |
| Dark Shroud | Blade Fury | self buff: damage and magic resistance, attackers cut | do 18 |
| Frostbite Trap | Lightning Sentry | hidden trap, first touch bursts into 12 frost shards | one-touch trap + hit 5 ring |
| Shade Grenade | Inferno Sentry | flask splits into 3 shadow bomblets that burst | thrown flask + hit 5 ring + area hit 1 |
| Death Trap | Death Sentry | hidden trap, first touch: huge shadow blast (10 s cooldown) | one-touch trap + area hit 1, radius 5 |
| Trap Mastery | Blade Shield | passive: cast rate, mana regeneration | |

## Cutthroat (page 56, Martial Arts)

Page synergy: Close Quarters Combat. The imbuements share a state group: casting one ends the others.

| Skill | Cell (stock) | What it is | Engine pieces |
|---|---|---|---|
| Puncture | Tiger Strike | blow: bleeding, defense down | melee 32 + 2, target state |
| Blade Shift | Dragon Talon | blow that adds combo points (up to 4): damage, speed, attack speed per point | Feral Rage's stacking 56 + 120 |
| Shadow Imbuement | Fists of Fire | magic damage + life steal on your attacks | do 18, state group 61 |
| Twisting Blades | Dragon Claw | blades stay in the wound and spin out in a spiral | placed 28 at melee reach + still spinner (function 15) |
| Dance of Knives | Cobra Strike | blades fly from you in every direction | nova 22 with short passing blades |
| Poison Imbuement | Claws of Thunder | poison on your attacks, enemy poison resistance down | do 18, group 61 |
| Close Quarters Combat | Dragon Tail | passive: damage, attack rating, page damage | |
| Cold Imbuement | Blades of Ice | cold on your attacks, enemy cold resistance down | do 18, group 61 |
| Invigorating Strike | Dragon Flight | blow that makes you regenerate life and mana | melee 2 with `aurastate` on you |
| Coup de Grace | Royal Strike | heavy finisher: releases your charge-ups (D4 combo points spent) | melee 32 + 2 with `finishing` |

## Season pages: the season's mechanic, the Rogue's way

Diablo IV's season systems are shared by every class, so these pages keep each season's
mechanic but build it from the Rogue's own kit (bows, traps, blades, imbuements, the
Combo Points and Inner Sight specializations); nothing on them is generic season content.

### Seneschal (page 57, Traps, season option)

Season of the Construct, built by a trap-maker. **Seneschal** (Valkyrie's summon routine 16) builds
one clockwork construct: monstats row `rogseneschal` (the Iron Golem's behaviour), a body of its
own (0.5.0: mesh, rig, clips, HD files, legacy sprites `RQ`, monstats2 and voice; see "Effects and
models"), pet type `rogseneschal`. It carries four Rogue techniques (classless rows) in Skill1-4, at
the levels of the Governing Stones (`sumskill1-4`).

- **Governing Stones** (active, PetAI routine 179, one `commandrules.txt` row each): Bolt Volley
  (a fan of five crossbow bolts at your target), Caltrop Spray (lobbed caltrops that cut and
  hobble), Whirling Edge (blades thrown all around it), Smoke Vent (blinds and slows the enemies
  around it).
- **Tuning Stones** (passives): the Rogue's imbuements and specializations fitted to the construct.
  Their 13 stats replace the Valkyrie template's passivestats on the Seneschal skill, so they go on
  the construct when it is built (build it again after learning one): Shadow-Infused Core (magic
  damage, life steal), Poison-Tipped Bolts (poison), Cold-Forged Edges (cold, chill), Combo
  Mechanism (attack speed, deadly strike), Inner Sight Lens (attack rating, crushing blow).

### Infernal Hordes (page 58, Shadow Disciplines, season option)

The Rogue against the endless waves. Page synergy: Aether Mastery. The four **Bargains** share a
state group (62): each strengthens one Rogue style at the cost of another, one at a time.

| Skill | Cell (stock) | What it is | Engine pieces |
|---|---|---|---|
| Aether Arrow | Claw Mastery | an aether-tipped arrow that bursts at the first enemy (bow) | arrow start 4 + area hit 1 |
| Bargain of the Marksman | Psychic Hammer | pierce and deadly strike up, defense -40% | do 18, group 62 |
| Bargain of the Cutthroat | Burst of Speed | attack speed and life steal up, take 15% more damage | do 18, group 62 |
| Hellfire Imbuement | Weapon Block | a fourth imbuement: fire on your attacks, enemy fire resistance down | do 18, the Cutthroat's group 61 |
| Bargain of the Trapper | Cloak of Shadows | cast rate and fire mastery up, life -20% | do 18, group 62 |
| Infernal Trap | Fade | hidden trap: the first touch opens a rift that burns all around it | one-touch trap + hit 11 -> Tornado's movement 27 at speed 0 |
| Bargain of Shadows | Shadow Warrior | speed and damage reduction up, damage -25% | do 18, group 62 |
| Horde Mark | Mind Blast | curse: fire and physical resistance down, slowed | curse 30 |
| Aether Mastery | Venom | passive: fire mastery, page damage | |
| Infernal Volley | Shadow Master | burning arrows rain around you (bow) | timed area 124 + falling-arrow missile |

## Skill modifiers (option `skillModifiers`)

Diablo IV's skill upgrades, through the **SkillModifiers** plugin (0.2.0+). Each of the 39 active
skills on the pages (passives and Tuning Stones get none; 34 with the Seneschal page off, 30 with
Infernal Hordes off) has:
- an automatic **Enhanced** modifier (**Prime** on Rain of Arrows and Death Trap, Diablo IV's Rogue
  ultimates), on while the skill has **5 hard points**;
- a **choice** between two modifiers (group 1, one at a time, from the first point).

Modifiers are free: they cost no skill points, you can switch them any time (right-click the skill
on the tree to pick, or Alt+click the skill), and they never count as skills for +skills or
SkillTab4's +skill scaling. Each one is a hidden classless skill (`rogm <key> e/a/b`, maxlvl 1, no
skilldesc, no page cell); the picker shows its modifiers.txt name and desc. Rows are appended to
`global\excel[\base]\d2rloader\skillmodifiers\modifiers.txt` (read, add, write), as other mods'
rows are, with the row numbers of that folder's skills.txt.

**Where they are picked**: no new pages and, since 0.5.1, no page nodes: right-click the skill on
its tree. (`modart\` with the old `rogmgrid` picture stays on disk, unused.)

How each modifier changes its skill (see the comment above `MOD_SETS` in mod.js; M is
`skill('<modifier>'.blvl)`, 1 while the modifier is on):
- **calc**: the skill's own calcs read M: arrow and caltrop counts, radius, duration, combo points,
  damage (`DmgSymPerCalc` / `EDmgSymPerCalc`, enhanced damage `calc1` of the blows), and the stats
  of its buff or curse. The Governing Stones' Enhanced raises the technique's level in the
  Seneschal's `sumsk1-4calc`, and the Seneschal's own modifiers its life/resistance/damage calcs:
  both take effect when the Seneschal is built.
- **stats**: stats added to the skill's buff, curse, the blow's target state or self state, worth 0
  while M is 0. Coup de Grace has no state of its own: it gets one (`rogmcgfinish`) that lasts 1
  frame unless one of its modifiers is on (routine 2 runs on you, so the length calc reads M).
- **passive**: Enhanced Smoke Grenade is a passive modifier row (`passivestate` + `passivestats`):
  +20% faster cast rate while it is on. The flask has no server routine and its smoke is an
  on-hit debuff, so nothing else of it can read M.
- **on-hit** (mode 3): Forceful Arrow, Penetrating Shot, Caltrops and Smoke Grenade put their
  debuff on through missile hit 23 -> curse routine 30, which runs with the missile as the unit
  (M is always 0 there). Each modifier of that debuff is a mode 3 row `rogm <key> <a|b> hit`: a
  copy of the skill row (its own on-hit state and stats kept) with the change in plain numbers;
  the plugin uses it in the missiles' routines while the modifier is on.
- **hex** (mode 3): the skill's own missile copy (Rapid Fire's and Barrage's ricochet arrows, Rain
  of Arrows' falling arrows, Poison Trap's cloud, Frostbite Trap's shards, the Twisting Blades and
  Dance of Knives blades) gets hit 23 -> 30; the skill row gets a harmless 1-frame state
  (`rogmhexnone`, a copy of Pierce) and each hex modifier is a mode 3 row with its own state
  (`rogm<key>hex`) and plain stats.
- **buff / curse / ring** (mode 2): a hidden routine row (`rogm <key> <a|b> do`, no class) runs
  after the skill: a buff on you (18), a curse around the target (30), or a ring of blades (22,
  copies of Blade Fury's blade that deal Dance of Knives' damage, `ClientSend` 1). The arrow
  skills started by routine 4 alone (Forceful Arrow, Penetrating Shot, Rapid Fire, Aether Arrow)
  and the flasks have no server routine of their own, so they get no variants. The Governing
  Stones' variants run after PetAI's routine 179.

| Skill | Enhanced (5 points) | Choice A | Choice B |
|---|---|---|---|
| Forceful Arrow | **Enhanced Forceful Arrow**: +30% skill damage. | **Shattered Guard** (on-hit): Vulnerable lasts twice as long (6 s). | **Staggering Impact** (on-hit): Vulnerable enemies are also slowed by 20% (+1% per level, at most 50%). |
| Heartseeker | **Enhanced Heartseeker**: +1 arrow. | **Bared Hearts** (curse (30)): Enemies near the target lose 20% defense (+2% per level, at most 60%) for 4 s. | **Patient Hunter** (calc): +1% damage per 3 Dexterity (at most 60%). |
| Penetrating Shot | **Enhanced Penetrating Shot**: +30% skill damage. | **Deep Impalement** (on-hit): The pin holds 2 seconds longer. | **Bleeding Line** (on-hit): Pinned enemies also bleed 3 (+2 per level) life per second. |
| Rapid Fire | **Enhanced Rapid Fire**: +30% skill damage. | **Shredding Stream** (hex): Enemies the arrows strike take 8% more damage (+1% per 2 levels, at most 20%) for 2 s. | **Hobbling Stream** (hex): Enemies the arrows strike are slowed by 15% (+1% per level, at most 40%) and attack 20% slower for 2 s. |
| Barrage | **Enhanced Barrage**: +2 arrows. | **Splintering Ricochets** (hex): Enemies the ricochets strike bleed 3 (+2 per level) life per second for 3 s. | **Rattling Ricochets** (hex): Enemies the ricochets strike attack 15% slower (+1% per level, at most 40%) for 3 s. |
| Sightless Eye | **Enhanced Sightless Eye**: Radius +2 yards. | **Clouded Gaze** (stats): The marked also lose 20% attack rating (+2% per level, at most 50%). | **Unblinking Eye** (calc): The mark lasts twice as long. |
| Steady Aim | **Enhanced Steady Aim**: The aim holds 10 seconds longer. | **Light Footing** (calc): You are no longer slowed while aiming. | **Held Breath** (stats): While aiming: +10% deadly strike (+1% per level, at most 35%). |
| Rain of Arrows | **Prime Rain of Arrows**: +30% skill damage. | **Nailing Rain** (hex): Enemies the arrows strike are slowed by 20% (+1% per level, at most 50%) for 2 s. | **Killing Ground** (curse (30)): Enemies near the target take 10% more damage (+1% per 2 levels, at most 25%) for 4 s. |
| Caltrops | **Enhanced Caltrops**: +2 caltrops. | **Barbed Caltrops** (on-hit): Hobbled enemies also bleed 3 (+2 per level) life per second. | **Numbing Spikes** (on-hit): Hobbled enemies also attack 15% slower (+1% per level, at most 40%). |
| Poison Trap | **Enhanced Poison Trap**: +30% skill damage. | **Corrosive Cloud** (hex): Enemies in the cloud lose 15% poison resistance (+1% per level, at most 40%) for 2 s. | **Weakening Fumes** (hex): Enemies in the cloud deal 15% less damage (+1% per level, at most 35%) for 2 s. |
| Smoke Grenade | **Enhanced Smoke Grenade** (passive): You throw flasks faster: +20% faster cast rate. | **Choking Smoke** (on-hit): Enemies in the smoke also lose 3 (+2 per level) life per second. | **Lingering Haze** (on-hit): The smoke blinds twice as long. |
| Concealment | **Enhanced Concealment**: Concealment lasts 2 seconds longer. | **Ambush From Shadow** (stats): While concealed: +30% damage (+3% per level). | **Quiet Mending** (stats): While concealed: 5 (+2 per level) life per second. |
| Dark Shroud | **Enhanced Dark Shroud**: +5% damage reduced. | **Unbroken Shroud** (stats): While shrouded: +30% faster hit recovery. | **Cutting Darkness** (calc): Attackers are cut twice as hard. |
| Frostbite Trap | **Enhanced Frostbite Trap**: +30% skill damage. | **Brittle Frost** (hex): Enemies the shards cut lose 10% cold resistance (+1% per level, at most 35%) for 3 s. | **Frozen Ground** (curse (30)): Setting the trap chills the ground: enemies near it are slowed by 25% (+1% per level, at most 50%) for 4 s. |
| Shade Grenade | **Enhanced Shade Grenade**: +30% skill damage. | **Steady Hand Powder** (calc): +1% damage per 3 Dexterity (at most 60%). | **Trapwright Fuse** (calc): +5% damage per point in Trap Mastery. |
| Death Trap | **Prime Death Trap**: +30% skill damage. | **Hollowed Souls** (curse (30)): Setting the trap marks the enemies near it: -10% magic resistance (+1% per level, at most 35%) for 4 s. | **Lurking Killer** (buff (18)): Setting the trap gives you +10% deadly strike (+1% per level, at most 30%) for 4 s. |
| Puncture | **Enhanced Puncture**: +30% enhanced damage. | **Gaping Wound** (calc): The enemy bleeds twice as fast. | **Severed Tendon** (stats): The punctured enemy is slowed by 20% (+1% per level, at most 40%). |
| Blade Shift | **Enhanced Blade Shift**: +1 combo point (up to 5). | **Slipstream Footwork** (stats): Each combo point: 4% less damage taken. | **Bladesong Rhythm** (stats): Each combo point: +4% deadly strike. |
| Shadow Imbuement | **Enhanced Shadow Imbuement**: +30% magic damage. | **Umbral Feast** (calc): Your imbued attacks steal twice as much life. | **Black Infusion** (stats): Your imbued attacks also steal 2% mana (+1% per 3 levels, at most 10%). |
| Twisting Blades | **Enhanced Twisting Blades**: +30% skill damage. | **Serrated Spiral** (hex): Enemies the blades cut bleed 3 (+2 per level) life per second for 3 s. | **Disarming Twist** (hex): Enemies the blades cut deal 15% less damage (+1% per level, at most 35%) for 3 s. |
| Dance of Knives | **Enhanced Dance of Knives**: +30% skill damage. | **Tangling Steel** (hex): Enemies the blades cut are slowed by 20% (+1% per level, at most 50%) for 3 s. | **Encore of Knives** (ring (22)): A second, wider ring of slower blades follows the first. |
| Poison Imbuement | **Enhanced Poison Imbuement**: +30% poison damage. | **Virulent Coating** (calc): The poison lasts twice as long (6 s), doubling its damage. | **Festering Edge** (stats): Your imbued attacks also cause open wounds: 10% chance (+1% per level, at most 30%). |
| Cold Imbuement | **Enhanced Cold Imbuement**: +30% cold damage. | **Hoarfrost Edge** (calc): Your imbued attacks chill twice as long. | **Rimecut Edge** (stats): Your imbued attacks also freeze the enemy (freezes target +2). |
| Invigorating Strike | **Enhanced Invigorating Strike**: +30% enhanced damage. | **Second Wind** (calc): While invigorated your life comes back twice as fast. | **Racing Pulse** (stats): While invigorated: +10% attack speed (+1% per level, at most 30%). |
| Coup de Grace | **Enhanced Coup de Grace**: +50% enhanced damage. | **Crippling Finale** (target state): The enemy struck is slowed by 50% and attacks 30% slower for 3 s. | **Exposed Throat** (target state): The enemy struck takes 10% more damage (+1% per 2 levels, at most 25%) for 3 s. |
| Seneschal | **Enhanced Seneschal**: +40% Seneschal life (build it again after the change). | **Reinforced Plating** (calc): +20% Seneschal resistances (build it again after the change). | **Overwound Mainspring** (calc): +40% Seneschal damage (build it again after the change). |
| Bolt Volley | **Enhanced Bolt Volley** (Seneschal calc): The Seneschal volleys at +2 levels (build it again after the change). | **Painted Target** (curse (30)): Commanding the volley marks the enemies near the target: they take 10% more damage (+1% per 2 levels, at most 25%) for 4 s. | **Covering Bolts** (buff (18)): Commanding the volley reduces the damage you take by 10% (+1% per level, at most 25%) for 4 s. |
| Caltrop Spray | **Enhanced Caltrop Spray** (Seneschal calc): The Seneschal sprays at +2 levels (build it again after the change). | **Spiked Perimeter** (curse (30)): Commanding the spray slows the enemies near the target by 20% (+1% per level, at most 50%) for 4 s. | **Jammed Joints** (curse (30)): Commanding the spray makes the enemies near the target attack 15% slower (+1% per level, at most 40%) for 4 s. |
| Whirling Edge | **Enhanced Whirling Edge** (Seneschal calc): The Seneschal whirls at +2 levels (build it again after the change). | **Edge Ward** (buff (18)): Commanding the whirl makes your attackers take 10 (+6 per level) damage for 4 s. | **Synchronized Strikes** (buff (18)): Commanding the whirl gives you +15% attack speed (+1% per level, at most 35%) for 4 s. |
| Smoke Vent | **Enhanced Smoke Vent** (Seneschal calc): The Seneschal vents at +2 levels (build it again after the change). | **Smoke Cover** (buff (18)): Commanding the vent gives you +20% run/walk speed (+1% per level, at most 40%) for 3 s. | **Choking Vapors** (curse (30)): Commanding the vent poisons the enemies near the target: 3 (+2 per level) life per second for 4 s. |
| Aether Arrow | **Enhanced Aether Arrow**: +30% skill damage. | **Hordebane Fletching** (calc): +5% damage per point in Bargain of the Marksman. | **Desperate Aether** (calc): +1% damage per 2% of your life missing (at most 50%). |
| Bargain of the Marksman | **Enhanced Bargain of the Marksman**: The bane is halved (defense -20%). | **Sighting Tithe** (stats): While it holds: +25% attack rating (+5% per level). | **Hunting Debt** (stats): While it holds: +10% damage (+2% per level, at most 40%). |
| Bargain of the Cutthroat | **Enhanced Bargain of the Cutthroat**: The bane is halved (7% more damage taken). | **Throatcutter Tithe** (stats): While it holds: +10% deadly strike (+1% per level, at most 30%). | **Red Ledger** (stats): While it holds: 15% chance of open wounds (+1% per level, at most 40%). |
| Hellfire Imbuement | **Enhanced Hellfire Imbuement**: +30% fire damage. | **Brimstone Edge** (calc): Your imbued attacks wear away twice as much fire resistance. | **Infernal Tempo** (stats): While imbued: +10% attack speed (+1% per level, at most 25%). |
| Bargain of the Trapper | **Enhanced Bargain of the Trapper**: The bane is halved (life -10%). | **Powder Tithe** (stats): While it holds: mana regeneration +50% (+5% per level). | **Brimstone Covenant** (stats): While it holds: enemy fire resistance -10% (-1% per level, at most 30%). |
| Infernal Trap | **Enhanced Infernal Trap**: +30% skill damage. | **Scorched Threshold** (curse (30)): Setting the trap scorches the enemies near it: 4 (+2 per level) life per second for 4 s. | **Ember Ward** (buff (18)): Setting the trap gives you +30% fire resistance and +5% maximum fire resistance for 4 s. |
| Bargain of Shadows | **Enhanced Bargain of Shadows**: The bane is halved (damage -13%). | **Veil Tithe** (stats): While it holds: +10% magic resistance (+1% per level, at most 30%). | **Shadow Ledger** (stats): While it holds: 10% of damage taken comes back as mana (+1% per level, at most 30%). |
| Horde Mark | **Enhanced Horde Mark**: Radius +2 yards. | **Doomed Horde** (stats): The marked burn for 4 (+2 per level) life per second. | **Broken Horde** (stats): The marked deal 10% less damage (+1% per level, at most 30%). |
| Infernal Volley | **Enhanced Infernal Volley**: The volley lasts 2 seconds longer. | **Widening Hellstorm** (calc): Arrows fall over a wider area (radius 9). | **Hellstorm Cover** (stats): While it lasts: 10% less damage taken (+1% per level, at most 25%). |

### In-game checklist (skill modifiers)

1. `d2rloader.log`: `skillmodifiers: N classic and M RotW modifier rows` with 117 rows from this
   mod (both rule sets; fewer with season pages off), and no "left out" lines for `rogm` rows.
2. Right-click a skill on a page: the picker beside it lists its three modifiers with their names
   and texts.
3. Put 5 points into a skill: its Enhanced modifier turns on by itself (overlay box `[on]`); below 5 it
   goes off again.
4. Alt+click a skill: none -> A -> B -> none; picking one in the right-click picker takes/drops it; unspent points
   never change.
5. Calc changes show in the tooltips or play: Heartseeker/Barrage/Caltrops counts, Blade Shift's 5th
   combo point, buff durations, imbuement damage, Sightless Eye/Horde Mark radius.
6. On-hit and hex rows read the modifier: Forceful Arrow's Vulnerable lasts 6 s with Shattered
   Guard, Rapid Fire's arrows put the hex state on with Shredding Stream, and nothing changes with
   neither choice on.
7. Variants seen on the client: Encore of Knives' second ring of blades, the curse looks of Bared
   Hearts / Killing Ground / Hollowed Souls, the buffs of Lurking Killer and Ember Ward; the
   Governing Stones' variants after a PetAI command.
8. Seneschal modifiers: rebuild the Seneschal, check its life, resistances, damage and technique
   levels.
9. Save, exit, reload: modifiers stay. Akara respec / Token: modifier points are not paid back,
   modifiers go with their skill.

## Effects and models

Everything a Rogue skill throws, sets or summons is the mod's own: no game model is drawn.

**Meshes** (`dev\build_meshes.py`, 20 models in `hd\vfx\meshes\rog\`, written with the toolkit's
GrannyPart onto a one-mesh vfx file as format template, read back and cross-checked; stills in
`dev\meshes\preview\`). Shown straight from the missile's definition (lit): the steel, shadow and
aether arrows, the Seneschal's bolt, the ground caltrops and the four traps. In an effect's mesh
layer (the effect gives the motion): Heartseeker's heart arrow (guided arrow), the falling arrows
(ice storm fall, brightness-coded), the throwing knife, flying caltrop and bomblet (spinning
throwing star), the smoke pot and shade grenade (tumbling potion), obsidian splinters and broken
arrows (impact debris).

**Looks** (`dev\build_effects.py` on the toolkit's `EffectLooks.Builder`: 23 drawn textures and
colour ramps, 31 edited particle files; `AUTHORED` / `LOOKS` in mod.js, preview
`dev\preview_textures.png`): soft-bodied arrow heads per kind and Heartseeker's beating trail;
the strikes (shadow burst, aether burst, dust and ember impacts); the traps on their own sources
(plague bulb in venom, the Lethargy / Death / Rancor ground seals with the Rogue's own marks and
decals); grey smoke, emerald venom, the shadow burst of Shade Grenade, the Sightless Eye sigil
burst, Infernal Trap's ridged-aether rift. Each look also drops the stock files its edits no
longer use from the definition's preloads (`drop` in the manifest). Stock still on screen: the
effect shapes the looks retexture (smoke cylinder, cone, tornado body, fire-wall cylinder), the
curse looks (Sightless Eye, Horde Mark, Smoke Vent) and Frostbite Trap's frost nova.

**The Seneschal's body**: `dev\seneschal_body.py` builds the construct (mesh, 17-bone rig, rigid
skin, seven clips; stills `dev\meshes\preview\rog_seneschal.png`) as a `.glb`; the toolkit's
`ScaledMonster.py` imports it with `dev\seneschal_body.json` (template sandleaper1 lends only the
file layout); `dev\own_seneschal_files.py` writes the definition, variant and state machine from
scratch, renames the template's strings in the Granny files and draws the legacy sprites
(`global\monsters\rq`, token checked free with `dev\free_tokens.py`) with their AssetMerge
animdata rows.

Icons are borrowed from the parent cells; Skill Page Icons does not cover these pages yet (briefs for
all 50 skills are written in `SkillPageIcons\dev\briefs.pending-rogue-spw.json`, not painted yet).

## Sounds (sealed)

13 sounds of the mod's own (0.4.0), made by `dev\build_audio.py` with the AAMT toolkit's asset production
tooling: Stable Audio 3 generates each clip from reference "DNA" retrieved from the indexed library
`D:\assets\audio`, in unique mode. A take ships only when its metadata says it is shippable, every reference it
used is allowed as AI input by the index's per-clip licence rules (tier own or reference; direct and restricted
clips are never AI input; re-checked against the catalog for each reference), and the toolkit's copy check
passes on both game files. Provenance per sound: `dev\audio\<name>.meta.json`; credits owed: `dev\audio\credits.json`.

| Sound | Used by |
|---|---|
| `rog_bow_shot` | Marksman shots, Aether Arrow |
| `rog_arrow_rain` | Rain of Arrows, Infernal Volley |
| `rog_trap_set` / `rog_trap_snap` | setting the traps and grenades / a trap going off (Poison, Frostbite, Infernal Trap) |
| `rog_smoke` | Smoke Grenade's burst, the Seneschal's Smoke Vent |
| `rog_shadow_blast` | Death Trap, Shade Grenade's bomblets |
| `rog_imbue` | the four imbuements |
| `rog_blades` | Twisting Blades, Dance of Knives, the Seneschal's Whirling Edge |
| `rog_bargain` | the four Bargains |
| `rog_mark` | Sightless Eye, Horde Mark |
| `rog_construct` / `rog_command` | Seneschal / the Governing Stones |
| `rog_vanish` | Concealment, Dark Shroud, Steady Aim |

**No loose audio ships.** The game files (`global\sfx\rog\<name>.flac`, `hd\global\sfx\rog\<name>_hd.flac`) are
sealed into `d2rloader\SealedAudio\assassinrogue.mtsa` (MTSA2, signed with the author key `aamt`, which never
ships; the shared SealedAudio build is pinned to it and every sealed mod's package carries that identical
DLL) and served to the game by the **SealedAudio** D2RLoader plugin. Install:
import `dev\sealedaudio-assassinrogue.zip` (sealedaudio.dll + the archive) in D2RMM's D2RLoader plugin manager, or
drop it into D2RMM's `d2rloader\` folder with D2RMM closed. Without the plugin the new sounds stay silent: turn `ownSounds` off then. The Marksman skills' stock
fallback is `weapon_bow_1` (0.4.0 fixed a cast sound that does not exist, `amazon_bow_1`). Takes and staging live outside the mod in `%LOCALAPPDATA%\D2RModAssets\audio\AssassinRogue`.
Remake / reseal: `python dev\build_audio.py [names]` (GPU shared with the game: not while D2R runs).

## Credits and sources

Inspiration (no text, art or data copied from these):

- **Diablo IV** and **Diablo II: Resurrected** are by Blizzard Entertainment. The Rogue's skills,
  specializations and season mechanics are Diablo IV's; the Rogues of the Sightless Eye are Diablo II's.
  The mod builds on the stock tables, models and particle effects of your installed game.
- Diablo IV Rogue skill list: Fextralife Diablo 4 Wiki, "Rogue Skills" -
  https://diablo4.wiki.fextralife.com/Rogue_Skills
- Season mechanics (which seasons exist and what they were):
  - Season of the Construct (Seneschal, Governing and Tuning Stones) and Infernal Hordes (Season 5).
  - maxroll.gg, "Master the Occult in Season of Witchcraft" - https://maxroll.gg/d4/news/master-the-occult-in-season-of-witchcraft
  - Blizzard Watch, "Chaos Perks, Diablo 4 Season 10" - https://blizzardwatch.com/2025/08/15/chaos-perks-diablo-4-season-10
  - Dexerto, "Diablo 4 Season 5 patch notes" - https://www.dexerto.com/diablo/diablo-4-season-5-patch-notes-2825968/
  - Sportskeeda, "Diablo 4 Season 8 patch notes" - https://sportskeeda.com/mmo/diablo-4-season-8-patch-notes-update-220-d4s8

- Sounds: made with Stable Audio 3 from reference clips of the toolkit's library (reference tier: DNA only,
  nothing shipped from them, each take checked unlike them). **Sound effects created with NOISE ALCHEMY –
  NOISEALCHEMY.COM.** Reference sounds by Dark Fantasy Studio. Packs used: `dev\audio\credits.json`.

Tools and code:

- D2RMM (mod manager) and D2RLoader (plugin loader) and their authors.
- SkillTab4 and PetAI D2RLoader plugins (Arendeth) draw the pages and carry out the Governing Stones.
- Ai assisted toolkit (Arendeth), `Tools\DiabloII`: TreePlacement, StockRows, ModHarness / Test-D2RMod,
  EffectEdit (the drawn effects; every texture in `effect_art\` is drawn by `dev\build_effects.py`).
- Code layout shared with the Arendeth page mods Barbarian: Berserker and Necromancer: Priest of Rathma.

## For developers

After changing mod.js slots or templates run, from the toolkit's `Tools\DiabloII`:
`TreePlacement.py --game <game> <mod>`, `StockRows.py --game <game> <mod>`, then
`Test-D2RMod.ps1 -GamePath <game> -Mod <mod> -MaxPage 126` (and with all page mods, Skill Tab Layout last).
After changing a look: `python dev\build_effects.py`. After changing a mesh: `python dev\build_meshes.py`
(then `build_effects.py`, which reads the rain arrows' coded textures, and
`python AssetMerge.py models --mod <mod>`). The Seneschal: `python dev\seneschal_body.py`, then
`python ScaledMonster.py --preset <mod>\dev\seneschal_body.json --game <game> --out <mod>`,
`python AssetMerge.py models --mod <mod>`, `python dev\own_seneschal_files.py`.

## Open (in game)

Everything. First checks: the five tabs; bow skills with a bow and with a crossbow (ammunition
used, Heartseeker's seeking, Rapid Fire's stream direction with function 15 at Param2 0);
hit 23 curses from arrows and caltrops (`aurafilter` 3, Lower Resist's); the one-touch traps;
imbuement and bargain exclusivity (state groups 61/62 through do 18, incl. Hellfire Imbuement from page 58); Invigorating Strike's
`aurastate` on you from do routine 2; Coup de Grace releasing charge-ups; the skill modifiers (checklist in "Skill modifiers": the 117
rows, mode 3 on-hit and hex rows used in the missiles' routines, mode 2 variants after PetAI's
routine 179, the right-click picker); the Seneschal (summon,
techniques at the Governing Stones' levels, PetAI commands, Smoke Vent's curse run by a monster, Tuning Stone damage on a pet); the drawn looks.
0.5.0: the own meshes (sizes and facing in game; the arrows on the arrow definitions, the rain
arrows pointing down and their decoded colours, the knife and caltrop spinning flat, the grenades
tumbling, the traps and caltrops standing on the ground); the Seneschal's body in HD (walk, attack
at A1 frame 9, death; it faces where it walks) and in legacy graphics (token `RQ`).
