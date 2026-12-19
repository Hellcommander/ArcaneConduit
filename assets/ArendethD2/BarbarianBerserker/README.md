# Barbarian: Berserker

## 0.4.2 (2026-11-29): own sounds made

The 17 sounds of the `ownSounds` option now exist: made with the toolkit's Stable Audio 3 stage
(three seeds each, the best shippable take kept), all passed the library-wide copy check, sealed
into `sealedaudio-barbarianberserker.zip` (copied into D2RMM's `d2rloader` folder: import it in
D2RMM). 59 skill rows (with the modifier rows) play them. Sound effects created with NOISE
ALCHEMY – NOISEALCHEMY.COM. Harness-clean; not heard in game.

## 0.4.1 (2026-11-29): modifiers by right-click

The modifier nodes are gone from the pages: right-click a skill on the tree to pick its modifiers
(needs SkillModifiers 0.8.0+ and SkillTab4 0.16.0+; Alt+click still switches). Every modifier and
what it does is unchanged; the 99 modifier rows (same names) are now classless hidden rows with no
page cell, and the scrolled-window grid picture is no longer used. Harness-clean, not seen in game.

Diablo IV's Barbarian as inspiration for the Diablo II Barbarian (source:
https://diablo4.wiki.fextralife.com/Barbarian_Skills): three new skill pages, two optional pages of
the Barbarian's own later content and optional upgrades of stock skills, plus Diablo IV style skill modifiers. Version 0.4.2 (2026-11-29).
**Not yet run in game**; checked with the toolkit's `Test-D2RMod.ps1` alone, with every option
changed, and with all skill-page mods together (Skill Tab Layout last).

Both optional pages are Barbarian content, not the generic season powers every class gets: page 46
takes Season of Blood only as a theme and builds it from the Barbarian's own blood and Fury upgrades;
page 47 is the Lord of Hatred expansion's Barbarian-only upgrades.

| Page | Behind | SkillPage | Skills | Option |
|---|---|---|---|---|
| Bloodshed | Combat Skills | 43 | 10 | always |
| Arsenal | Combat Masteries (Shamanism is 15) | 44 | 10 | always |
| Brawling | Warcries (Ancestral Spirits is 14) | 45 | 10 | always |
| Hemorrhage | Combat Skills | 46 | 10 | `hemorrhage` (the Barbarian's blood and Fury upgrades) |
| Lord of Hatred | Warcries | 47 | 10 | `lordOfHatred` (the expansion's Barbarian upgrades) |

The Barbarian then has 80 class skills (100 with Ancestral Spirits and Shamanism). Use a new
Barbarian.

## 0.4.0 (2026-11-29): own meshes, overlays and sounds

Every missile of the pages shows a mesh made for this mod (23 coded meshes, `dev\build_meshes.py`),
the buffs and marks have 11 own orbiting overlays instead of stock ones (`bloodlust_state`,
`blood_mana`, `curseamplifydamage`, `curseweaken`, `shout`, Berserk's and Feral Rage's), and the
option `ownSounds` is ready for 17 own sounds (not generated yet: the GPU was held by other
sessions' jobs; see Sounds). No stock model is left: the throwing axe, great axe
and flail items and the clay golem's rock were replaced by own meshes, and the drawn-card looks
(steel arc, blood shard, chain, blood glob) and the stock looks Upheaval and the puddles still
showed (Duriel's debris, the game's blood splats) became meshes. See Effects and Sounds below.
Harness-clean; nothing seen in game.

## 0.3.4 (2026-11-26): casts show again

Mighty Throw, Iron Maelstrom, Crimson, Violent Swings, Battering Ram, Whirling, Breach and Atomic Blast (and their `bzkm ... hit` modifier rows) were copied from Teeth and kept its client start routine (`cltstfunc 19`, the
Necromancer bone cast) while this mod clears `cltmissilec` (no stock bone flash). Routine 19
launches that missile, so the client asserts `nMissile >= 0` (`D2Client\src\Skills\SkillsNec.cpp:164`)
and skips the cast's client side: no visible missiles (seen in game on Void Magic's Corrosive
Pulse, 2026-11-26). mod.js now drops routine 19 from the rows it writes or changes that have no
`cltmissilec`, right before skills.txt is written; other mods' rows are left alone. Data only;
harness-clean, not seen in game.

## 0.3.3 (2026-11-20): OnHit rules

The game image shows that missile server hit functions 11 and 23 always answer "stop, no damage"
and 17 answers "no damage" for monsters, so this mod's missiles on them dealt no damage where they
struck, and the ones meant to pass through enemies stopped at the first. The mod now writes rules
for the **OnHit** D2RLoader plugin (`<game>\mods\OnHit`, 0.2.0+; `d2rloader\onhit\hits.txt`):
13 missiles, 12 deal their damage again, 12 fly on through enemies: `bzkrdtigerfury` (damage + pass), `bzkrpteeth` (damage + pass), `bzkmtshockwave` (damage + pass), `bzksgteeth` (damage + pass), `bzkuhdurieldeathdebris` (damage + pass), `bzkimteeth` (damage + pass), `bzktrshockwave` (damage + pass), `bzkcrbloodc` (damage + pass), `bzkbpbigbloodb` (damage + pass), `bzkgomonbonespirit` (damage), `bzkvstigerfury` (pass), `bzkbtshockwave` (damage + pass), `bzkwhwhilrwind` (damage + pass).
The row's own hit function still runs first (marks, curses, sub-missiles as before). A rule is only
written where the row has hit 11/17/23 in that install and no other mod covers it. Without the plugin
nothing changes; option `onHit` (default on) leaves the rules out. Not seen in game.

## Requirements

- D2RLoader plugin **SkillTab4 0.7.0+** (draws pages 4-126). Without it the skills exist but no page shows them.
  The modifier picker (right-click a skill) needs **SkillTab4 0.16.0+**.
- For the `skillModifiers` option: the **SkillModifiers** plugin **0.8.0+** (`<game>\mods\SkillModifiers`; 0.2.0 for the
  mode 3 on-hit rows) and its D2RMM mod 0.1.1. Without the plugin the modifiers do nothing.
- **AssetMerge** D2RLoader plugin: draws the mod's own meshes (without it they are missing). **SealedAudio**
  plus the package `sealedaudio-barbarianberserker.zip` for the `ownSounds` option.
- **SkillLimits** (already installed) so item +skills can name class skills past row 511.
- Both rule sets are patched: `global\excel` (Reign of the Warlock) and `global\excel\base` (classic).
- Put it anywhere among the page mods; Skill Tab Layout stays last.

## Options

| Option | Default | What it does |
|---|---|---|
| `hemorrhage` | on | Hemorrhage page: D4's Barbarian-only blood and Fury skill upgrades as new skills (was `seasonBlood`, the generic Vampiric Powers, up to 0.2.0; D2RMM shows the new checkbox at its default). |
| `lordOfHatred` | on | Lord of Hatred page: the Lord of Hatred expansion's Barbarian-only skill upgrades as new skills. |
| `fury` | on | Bash and Stun steal 5-15% mana per blow (D4's Fury, built by basic attacks). |
| `berserking` | on | Berserk's state also gives +20-40% movement and +10-30% attack speed (D4's Berserking). |
| `fortify` | on | Iron Skin also reduces physical damage by 1%/level, at most 20% (D4's Fortify). |
| `skillModifiers` | on | Free Diablo IV style modifiers for every active page skill (see Skill modifiers); needs the SkillModifiers plugin 0.8.0+. Off: no modifier rows or table rows. |
| `ownSounds` | on | The skills play the mod's own sealed sounds (see Sounds); off, or without the SealedAudio package: the stock cast sounds. |
| `testMode` | off | Every page skill at level 1 with no prerequisites. |

## How the skills work

- **Melee skills** attack with your weapon: Bash's start routine (32) + do routine 2. Their
  enhanced damage is calc1 (synergies add to it); the struck enemy gets a timed state with the
  skill's aurastats (bleeding = negative life regeneration, sundered = negative damage resist).
- **Missile skills** carry a share of your weapon's damage: the missiles point at the new skill
  (missiles.txt `Skill`), and the engine then reads the skill's `SrcDam` (128 = all of it), plus
  the skill's own physical or elemental damage. The tooltip shows "Adds N% of your weapon damage".
- Each page has a passive that adds +8%/level to every damaging skill of the page: Blood Rage,
  Walking Arsenal, Hemorrhaging, All For One. Hemorrhage's skills also take synergies from the
  stock Combat Skills they grew out of (Bash, Stun, Double Swing, Frenzy, Berserk); a synergy from
  a stock skill another mod removed is dropped with a warning. Brawling's shouts grow with Booming
  Voice (+10%/level duration) and heal with Raid Leader (3 life/second per level).

## Bloodshed (page 43, Combat Skills)

| Skill | Cell (stock) | What it is | Engine pieces |
|---|---|---|---|
| Flay | Bash | quick slash, target bleeds 3 s | 32 + 2, target state with hpregen drain |
| Hamstring | Leap | passive: hits slow, attack rating | item_slow, item_tohit_percent |
| Rend | Double Swing | five short steel arcs in a fan; everything cut bleeds | fan 8 + passing missiles (80% weapon) + hit 23 -> curse 30 (not a curse state) |
| Rupture | Stun | the struck spot bursts into a ring of 8 blood shards | 28 at melee reach + spent missile + hit 29 ring (50% weapon) |
| Gushing Wounds | Double Throw | passive: open wounds chance | item_openwounds, item_openwounds_perlevel |
| Death Blow | Leap Attack | heavy blow on a 3 s cooldown; survivors are sundered | 32 + 2, target damageresist -10..-30% |
| Blood Rage | Concentrate | passive: damage %, +8%/lvl to the page | damagepercent |
| Berserking | Frenzy | each hit adds a Berserking stack (up to 1 + lvl/4): damage, speed, attack speed per stack | Feral Rage's stacking routine (56 + 120) on a weapon blow, aurastats with lvl = stacks |
| Carnage | Whirlwind | blades burst around you for 6+ s | timed area 124, state drops an area-hit missile (37% weapon) |
| Wrath of the Berserker | Berserk | ultimate: damage, speed, damage reduction, cannot be frozen; 20 s cooldown | self buff 18 |

## Arsenal (page 44, Combat Masteries)

| Skill | Cell (stock) | What it is | Engine pieces |
|---|---|---|---|
| Sword / Axe / Bludgeon / Polearm Expertise | the four masteries' cells | passives that only work with that weapon kind: open wounds + attack speed / deadly strike + AR / crushing blow + knockback / life and mana after kill | passiveitype `swor` / `axe` / `blun` / `pole` |
| Mighty Throw | Throwing Mastery | a spectral copy of your weapon; at the first enemy the impact rolls out as 8 shockwaves | thrown missile (75% weapon) + hit 5 ring at any hit + knockback waves |
| Steel Grasp | Spear Mastery | three iron chains; caught enemies are bound (slowed, slower attacks) | fan 8 + passing chains + hit 23 -> curse 30 |
| Upheaval | Increased Stamina | a cone of 7 rocks that batter enemies back | fan 8 of debris (75% weapon), knockback |
| Hammer of the Ancients | Iron Skin | mace/hammer only: the impact is an area hit that stuns | 28 at melee reach, itypea1 `blun`, area hit 1 (100% weapon) + stun |
| Walking Arsenal | Increased Speed | passive: damage, attack speed, +8%/lvl to the page | damagepercent, item_fasterattackrate |
| Iron Maelstrom | Natural Resistance | a spinner at your feet whips chains out in a spiral for 3 s; 6 s cooldown | standing missile function 15 + passing chains (31% weapon) |

## Brawling (page 45, Warcries)

| Skill | Cell (stock) | What it is | Engine pieces |
|---|---|---|---|
| Challenging Shout | Howl | you and allies: damage reduced, thorns | shout 68, aurastate + auratargetstate |
| Thick Skin | Find Potion | passive: life %, damage reduced | item_maxhp_percent, damageresist |
| Brutal Kick | Taunt | kick: stun, knockback, target vulnerable | Kick start 2 + do 2, KK animation, target state |
| Rallying Cry | Shout | you and allies: speed, mana regeneration | shout 68 |
| Ground Stomp | Find Item | stun everything around you | Siege Beast stomp routine 134 (37% weapon), radius 3-8 |
| Booming Voice | Battle Cry | passive: Brawling shouts +10%/lvl duration | calcs in the shouts' auralencalc |
| Raid Leader | Battle Orders | passive: Brawling shouts heal 3 life/s per level | hpregen aurastat in each shout |
| Aftershock | Grim Ward | ring of earth waves from you, stun | nova 22 of shockwaves (31% weapon) |
| Unyielding | War Cry | stance: 20-50% damage reduction, no freezing, regeneration; 12 s cooldown | self buff 18 |
| Battle Fervor | Battle Command | you and allies: damage %, deadly strike | shout 68 |

## Hemorrhage (page 46, Combat Skills, option `hemorrhage`)

Diablo IV gives the Barbarian blood and Fury upgrades of its own skills: Flay's Anemia, Kick's
Crimson, Rupture's Blood Pool and Gore (here Gore Shards: "Gore" is DruidWildBoar's), Rend's Blood Sworn, Bash's Violent Swings, Wrath of the
Berserker's Maximum Carnage, plus the passives Cut to the Bone and Invigorating Fury. The page is
named after the D4 Barbarian's Hemorrhage paragon board. Season of Blood is only the theme here:
each skill works through the Barbarian's own kit (the "Class hook" column). (This page replaced
0.2.0's Vampiric Powers, built from the generic season powers: fangs, bats, Metamorphosis.)

| Skill | Cell (stock) | What it is | Class hook | Engine pieces |
|---|---|---|---|---|
| Anemia | Bash | blow that thins the target's blood: it moves and attacks slower and hits weaker | Bash and Flay synergies | 32 + 2, target state with negative velocity, attack rate, damage |
| Cut to the Bone | Leap | passive: crushing blow, maximum damage | | item_crushingblow, item_maxdamage_percent |
| Crimson | Double Swing | a kick sends a glob of blood skidding along the ground; it leaves a trail of puddles (2 s) that cut and bleed | Kick animation, Brutal Kick synergy | Bone Spear's casting with anim KK + missile function 6 (a puddle on every tile crossed) + standing puddles, NextHit + hit 23 -> 30 bleed (19% weapon) |
| Blood Pool | Stun | the struck wound gushes into 8 pools that slide out around the victim and stay 3 s; foes in them are cut, sundered and slowed | Stun synergy | 28 at melee reach + spent missile with hit 2 (the gas potions' sliding clouds) + standing pools, NextHit + hit 23 -> 30 (25% weapon) |
| Invigorating Fury | Double Throw | passive: part of the damage taken returns as mana (Fury), life after each kill | Fury | item_damagetomana, item_healafterkill |
| Gore Shards | Leap Attack | a corpse bursts into 8 gore shards that each hunt down a foe and make it bleed | uses corpses like Find Potion / Grim Ward | Poison Explosion's corpse routine (17 + 63) firing the seeking bone spirit's missile (movement 7) + hit 23 -> 30 (31% weapon) |
| Hemorrhaging | Concentrate | passive: mana stolen per hit (Fury), +8%/lvl to the page | Fury (Bash/Stun upgrade) | manadrainmindam |
| Blood Sworn | Frenzy | a blow into a corpse swears you to its blood: damage, attack speed, life steal | corpses | Fenris's corpse rage (do 137, a monster routine) with the Barbarian's own state; client routines cleared |
| Violent Swings | Whirlwind | a crescent of blood flies out and bursts three times along its way, each burst wider (radius 2, 3, 4) | Double Swing and Frenzy synergies | Bone Spear's casting of a passing missile with function 37 (sub-missiles at set remaining frames: 18, 10, 2) + three area hits 1 (44% weapon) |
| Maximum Carnage | Berserk | you bleed (stops at 1 life) but steal life, hit far harder, and gore erupts near you every 10 frames; 15 s cooldown | Berserk and Carnage synergies | timed area 124 with Hurricane's state function (145: area damage at a random spot within 4 yards), self hpregen drain |

## Lord of Hatred (page 47, Warcries, option `lordOfHatred`)

Diablo IV's Lord of Hatred expansion gives the Barbarian skill upgrades no other class gets (the
wiki's "Lord of Hatred Exclusive Upgrades": Battering Ram, Mosh, The Scream, Slice and Dice,
Whirling, Highlander, Mastered Weapon, Breach, Atomic Blast, All For One...). Their names become ten
new skills here. (This page replaced 0.1.0's "Lords of Hell" boss powers, which were not
Barbarian-specific.)

| Skill | Cell (stock) | What it is | Engine pieces |
|---|---|---|---|
| Battering Ram | Howl | one broad wave of force from your shoulder rolls through a line and throws enemies aside | thrown shockwave, size 3, passing, knockback (50% weapon) |
| Highlander | Find Potion | passive: life %, life regeneration | item_maxhp_percent, hpregen |
| Mosh | Taunt | a full blow to every enemy within 2-5 yards at once, each knocked back | area combat routine 142 (Blade Shield's), aurafilter 33667 (75% weapon) |
| The Scream | Shout | War Cry's damaging ring without its stun; the scream fuels you: attack speed, crushing blow | shout 68 + aurastate on you only (25% weapon) |
| Slice and Dice | Find Item | light, much faster blows (+30-70% attack speed for the skill), each one bleeds | 32 + 2 with calc3 attack-rate modifier, target state |
| Whirling | Battle Cry | a slow whirling blade grinds forward, re-cutting everything it passes every 8 frames | passing missile, NextHit/NextDelay (37% weapon) |
| Mastered Weapon | Battle Orders | passive: the masteries' own bonuses (attack rating, damage, critical strike) with any weapon | passive_mastery_melee_th/dmg/crit, no passiveitype |
| Breach | Grim Ward | a breach runs through the ground to the target and erupts under everything on its path | carrier with missile function 26 (sub-missile every 4 frames) + area hit 1 eruptions (37% weapon) |
| Atomic Blast | War Cry | a charge at your feet bursts 0.8 s later, 6 yards across; 3 s cooldown | delayed spent missile + explosion with area hit 1 (100% weapon) |
| All For One | Battle Command | passive: damage %, +8%/lvl to the page | damagepercent |

## Skill modifiers (option `skillModifiers`)

Diablo IV's skill upgrades, through the **SkillModifiers** plugin. Each of the 33 active skills on
the five pages (19 with both option pages off; passives get none) has:
- an automatic **Enhanced** modifier (**Prime** on the D4 ultimates Wrath of the Berserker and Iron
  Maelstrom), on while the skill has **5 hard points**;
- a **choice** between two modifiers (group 1, one at a time, from the first point).

Modifiers are free: they cost no skill points, you can switch them any time (right-click the skill
on the tree to pick, or Alt+click it), and they never count as skills for +skills or SkillTab4's +skill scaling.
Each one is a classless hidden skill (`bzkm <key> e/a/b`, maxlvl 1, no page cell); the plugin's
picker beside the skill lists them (name and text from modifiers.txt). Rows are appended to
`global\excel[\base]\d2rloader\skillmodifiers\modifiers.txt` (99 rows, row numbers of that
folder's skills.txt), as other mods' rows are.

How each modifier changes its skill (see the comment above `MOD_SETS` in mod.js; M =
`skill('<modifier>'.blvl)`, 1 while it is on):
- **calc**: the skill's own calcs read M: enhanced damage (calc1) of the blows, arc/chain/rock
  counts (the fan's calc1), radius, duration, stun length (`ELenSymPerCalc`), the stats of its buff,
  shout or of the state its blow leaves on the target, and stats added to them (0 while off).
  "+50% damage of its own" on the missile skills raises the skill's own physical damage the way its
  synergies do (`DmgSymPerCalc`), not the weapon share (`SrcDam` is a fixed column).
- **hex** (mode 3): the skill's own missile copy runs the curse routine where it strikes (hit 23 ->
  30). That routine runs with the missile as the unit, where M is always 0, so the base row only has
  a harmless 1-frame state (`bzkmhexnone`); while the modifier is on, the plugin swaps in its mode 3
  row (`bzkm <key> <a|b> hit`, a copy of the skill row with the state `bzkm<key>hex` and plain
  stats). Atomic Blast's charge (it never collides) gets the skill in its missiles.txt `Skill` for this.
- **on hit** (mode 3): Rend, Steel Grasp, Crimson, Blood Pool and Gore Shards already bleed or bind
  through hit 23 -> 30; their on-hit choices are mode 3 rows too: a copy of the skill row (its own
  state and stats kept) with the change on top, in plain values.
- **buff / curse / ring / fan** (mode 2): a hidden routine row (`bzkm <key> <a|b> do`) runs after
  the skill's own server routine, with the skill's level: a buff on you (18), a curse around the
  target (30), a ring (22) or fan (8) of shockwaves. The shockwaves are copies whose `Skill` is the
  base skill (they carry its damage: the full weapon share for Death Blow and Brutal Kick) and have
  `ClientSend` 1. Bone Spear's casting (Mighty Throw, Iron Maelstrom, Crimson, Violent Swings and the
  Lord of Hatred throws) has no server routine, so those skills get calcs and hexes.
- **passive**: Breach's boulder never strikes and Breach has no server routine: its choices are
  passive modifier rows (passivestate + passivestats while chosen).
- Enhanced is always a plain calc (mode 0): the plugin runs only the first active mode 2 and the
  first active mode 3 row of a skill, and Enhanced is on from 5 points.

| Clash | **Enhanced Clash**: +30% enhanced damage. | **Shackling Clash** (calc): The seized enemy is held twice as long (4 s). | **Faithful Clash** (calc): Faith steals 5% more mana per hit (up to 20%). |
| Advance | **Enhanced Advance**: +30% damage. | **Sundering Advance** (hex, mode 3): Enemies the crescents cut take 10% more damage (+1% per 2 levels, at most 25%) for 3 s. | **Sweeping Advance** (calc): The crescents fly 50% faster and sweep 50% farther. |
| Brandish | **Enhanced Brandish**: +2 crescents. | **Blinding Brandish** (hex, mode 3): Enemies the crescents cut deal 15% less damage (+1% per level, at most 40%) for 3 s. | **Zealous Flourish** (mode 2, buff (18)): Each flourish gives you +20% attack speed (+1% per level, at most 40%) for 4 s. |
| Divine Lance | **Enhanced Divine Lance**: +30% damage. | **Searing Lance** (hex, mode 3): Enemies the cross of bolts strikes burn for 4 (+2 per level) life per second for 3 s. | **Hallowed Lance** (calc): +1% damage per 4 Strength (at most 60%). |
| Rite of Vengeance | **Enhanced Rite of Vengeance**: The rite lasts 5 seconds longer. | **Vengeful Rite** (stats): The rite also gives +15% attack speed (+1% per level, at most 35%). | **Rite of Retribution** (stats): The rite also returns 50% (+10% per level) of melee damage to attackers. |
| Cross Strike | **Enhanced Cross Strike**: +30% damage. | **Crippling Cross** (hex, mode 3): Enemies the blades cut are slowed by 20% (+1% per level, at most 50%) and attack 20% slower for 3 s. | **Penitent Cross** (mode 2, curse (30)): Enemies within 4 yards of the one you strike deal 15% less damage (+1% per level, at most 40%) for 4 s. |
| Zenith | **Prime Zenith**: +30% damage. | **Zenith Ascendant** (calc): The frenzy lasts 4 seconds longer. | **Zenith of Faith** (stats): While in the frenzy: 8% mana stolen per hit and 15% less damage taken. |
| Purify | **Enhanced Purify**: +30% damage. | **Widening Verdict** (on-hit, mode 3): Judgement falls on every enemy within 5 yards of the hit (instead of 2). | **Searing Verdict** (on-hit, mode 3): Enemies it Judges also burn for 4 (+2 per level) life per second. |
| Holy Light Aura | **Enhanced Holy Light Aura**: Radius +2 yards. | **Blinding Radiance** (stats): Enemies the aura Judges also deal 10% less damage (+1% per level, at most 30%). | **Mending Light** (stats): Twice the life regeneration, and +25% mana regeneration (+3% per level). |
| Condemn | **Enhanced Condemn**: +30% damage. | **Iron Sentence** (calc): +1% damage per 5 Strength (at most 60%). | **Pious Sentence** (calc): +1% damage per 5 Energy (at most 60%). |
| Spear of the Heavens | **Enhanced Spear of the Heavens**: +30% damage. | **Spears of Judgement** (hex, mode 3): Enemies the spears pierce are Judged (magic resistance -10%, +1% per level, at most 35%) for 4 s. | **Volley of the Heavens** (mode 2, fan (8)): Casting also drives 3 spears of light from you toward the target. |
| Consecration | **Enhanced Consecration**: +30% damage. | **Lingering Consecration** (calc): You stay Consecrated 3 seconds longer. | **Hallowed Vigor** (stats): While Consecrated: +20% faster cast rate and +20% attack speed. |
| Fury of Heaven | **Enhanced Fury of Heaven**: +30% damage. | **Far-Reaching Fury** (calc): The ring of bolts flies 50% faster and farther. | **Fury of Judgement** (hex, mode 3): Enemies the bolts strike are Judged for 4 s, ready for the next Fury to burst them. |
| Rite of Submission | **Enhanced Rite of Submission**: Radius +2 yards. | **Humbling Rite** (stats): Enemies that submit also take 10% more damage (+1% per 2 levels, at most 25%). | **Rite of Penance** (stats): Enemies that submit also lose 5 (+2 per level) life per second. |
| Final Justice | **Prime Final Justice**: +30% damage. | **Unyielding Justice** (calc): Its Judgement lasts twice as long. | **Justice Absolute** (stats): Enemies it Judges also deal 10% less damage (+1% per level, at most 30%) and are slowed by 20%. |
| Shield Bash | **Enhanced Shield Bash**: +30% enhanced damage. | **Unbreakable Resolve** (calc): +2 Resolve stacks at most. | **Lasting Resolve** (calc): Resolve fades 10 s after the last bash instead of 5 s. |
| Blessed Shield | **Enhanced Blessed Shield**: +30% damage. | **Bulwark Shield** (calc): +1% damage per 1% chance to block from items and skills (at most 75%). | **Stalwart Shield** (calc): +1% damage per 4 Vitality (at most 60%). |
| Aegis | **Enhanced Aegis**: The Aegis holds 2 seconds longer. | **Retaliating Aegis** (stats): While raised, attackers take 100% (+20% per level) of their melee damage back. | **Aegis of Dread** (mode 2, curse (30)): Raising it makes enemies within 5 yards of the target deal 20% less damage (+1% per level, at most 45%) for 4 s. |
| Shield Charge | **Enhanced Shield Charge**: +30% damage. | **Crashing Charge** (calc): The crash batters everything within 2 more yards. | **Momentum Charge** (calc): +1% damage per 50 defence from items (at most 80%). |
| Rally | **Enhanced Rally**: The rally lasts 5 seconds longer. | **Steadfast Rally** (calc): The rally reduces damage taken twice as much. | **Rally of the Faithful** (stats): The rally also gives +25% run/walk speed and +20% faster hit recovery. |
| Rampart of Thorns | **Enhanced Rampart of Thorns**: +50% of the damage returned. | **Barbed Rampart** (stats): The aura also gives +10% chance to block. | **Living Rampart** (stats): The aura also heals 5 (+1 per level) life per second. |
| Fortress | **Prime Fortress**: The fortress stands 3 seconds longer. | **Unassailable Fortress** (calc): +10% damage reduced while a fortress. | **Sallying Fortress** (stats): While a fortress: +25% attack speed and 4% life stolen per hit. |
| Seraphic Blade | **Enhanced Seraphic Blade**: +30% enhanced damage. | **Radiant Blade** (calc): The blade adds 50% more holy damage. | **Blade of Reckoning** (mark): The enemy struck loses 15% magic resistance (+1% per level, at most 40%) for 2 s. |
| Falling Star | **Enhanced Falling Star**: +30% damage. | **Ascendant Star** (calc): The Arbiter form it grants lasts 2 seconds longer. | **Starborn Fury** (stats): The Arbiter form it grants also gives +20% attack speed and 5% mana stolen per hit. |
| Reach of the Law | **Enhanced Reach of the Law**: +2 feathers. | **Pinioning Feathers** (hex, mode 3): Enemies the feathers cut are slowed by 25% (+1% per level, at most 50%) for 2 s. | **Halo of Feathers** (mode 2, ring (22)): Casting also sends a ring of blazing feathers out from you. |
| Seraphic Flight | **Enhanced Seraphic Flight**: +30% damage. | **Downdraft** (hex, mode 3): Enemies the storm strikes move and attack 25% slower for 2 s. | **Gale of Feathers** (calc): The storm of feathers spreads 50% farther. |
| Seraphic Mercy | **Enhanced Seraphic Mercy**: The mercy lasts 2 seconds longer. | **Mercy Unbound** (stats): The mercy also gives +50% mana regeneration (+5% per level). | **Merciful Wrath** (stats): The mercy also gives +25% damage (+3% per level). |
| Starfall | **Enhanced Starfall**: +30% damage. | **Renewing Star** (calc): The Arbiter form it grants lasts 2 seconds longer. | **Starlit Ward** (stats): The Arbiter form it grants also reduces damage taken by 15% (+1% per level, at most 35%). |
| Wings of Judgement | **Enhanced Wings of Judgement**: The wings blaze 2 seconds longer. | **Gilded Wings** (stats): While the wings blaze: 15% less damage taken and +20% run/walk speed. | **Wings of Verdict** (mode 2, curse (30)): Casting Judges every enemy within 6 yards of the target for 5 s. |
| Arbiter of Justice | **Prime Arbiter of Justice**: The form lasts 4 seconds longer. | **Swift Arbiter** (stats): The form also gives +25% attack speed. | **Dread of the Arbiter** (mode 2, curse (30)): Taking the form makes enemies within 6 yards of the target deal 25% less damage and move 25% slower for 5 s. |
| Gift of Valor | **Enhanced Gift of Valor**: +30% damage. | **Brand of Imperius** (hex, mode 3): Enemies the spear passes through lose 10% fire resistance (+1% per level, at most 40%) for 3 s. | **Valor of the Host** (calc): +1% damage per 5 Dexterity (at most 60%). |
| Gift of Hope | **Enhanced Gift of Hope**: The gift lasts 6 seconds longer. | **Embrace of Hope** (calc): Twice the healing. | **Unwavering Hope** (calc): +15% to each of its resistances. |
| Gift of Justice | **Enhanced Gift of Justice**: +30% damage. | **Reaching Justice** (calc): It Judges every enemy within 3 more yards. | **Archangel Verdict** (stats): Enemies it Judges also lose 5 (+2 per level) life per second. |
| Gift of Wisdom | **Enhanced Gift of Wisdom**: +10% faster cast rate. | **Lucid Wisdom** (stats): While it lasts, 15% of the damage you take comes back as mana. | **Serene Wisdom** (stats): While it lasts: 5 (+1 per level) life per second. |
| Wings of the Council | **Enhanced Wings of the Council**: The blessing lasts 5 seconds longer. | **Swift Council** (stats): The blessing also gives +20% faster cast rate. | **Council Ward** (calc): +15% to each of its resistances. |
| Divine Intervention | **Enhanced Divine Intervention**: +30% damage. | **Lasting Intervention** (calc): Heaven intervenes 3 seconds longer. | **Angelic Host** (calc): The pillars fall over a wider area (radius 9 instead of 6). |
| Malignant Strike | **Enhanced Malignant Strike**: +30% enhanced damage. | **Festering Strike** (calc): The Caged enemy rots twice as fast. | **Binding Strike** (stats): The Caged enemy also deals 15% less damage (+1% per level, at most 40%). |
| Cage of Malice | **Enhanced Cage of Malice**: Radius +2 yards. | **Suffocating Cage** (stats): Caged enemies also take 10% more damage (+1% per 2 levels, at most 25%). | **Cage of Despair** (stats): Caged enemies also deal 15% less damage (+1% per level, at most 40%). |
| Malignant Tendrils | **Enhanced Malignant Tendrils**: +2 tendrils. | **Grasping Tendrils** (on-hit, mode 3): The Cage the tendrils leave holds three times as long (9 s). | **Rotting Tendrils** (on-hit, mode 3): Enemies the tendrils Cage also rot for 5 (+3 per level) life per second. |
| Purge the Malignant | **Enhanced Purge the Malignant**: +30% damage. | **Inverted Malice** (calc): +1% damage per 2% poison resistance you have (at most 50%). | **Heartfelt Purge** (calc): +1% damage per 4 Vitality (at most 60%). |
| Wrathful Heart | **Enhanced Wrathful Heart**: +30% damage. | **Unchained Wrath** (calc): The wrath lasts 4 seconds longer. | **Spreading Wrath** (calc): The poison burst reaches 3 yards farther. |
| Ensnaring Heart | **Enhanced Ensnaring Heart**: +30% damage. | **Malice Overflowing** (calc): The hearts pour out 3 seconds longer. | **Ensnaring Grasp** (mode 2, curse (30)): Casting Cages every enemy within 5 yards of the target for 4 s: slowed by 25%, rotting 5 (+3 per level) life per second. |

### In-game checklist

1. `d2rloader.log`: `skillmodifiers: N classic and M RotW modifier rows` includes this mod's 99 rows
   (57 with both option pages off).
2. Right-click each active skill on pages 43-47: the picker lists its three modifiers with their
   texts.
3. A skill at 5 hard points turns its Enhanced/Prime modifier on by itself (overlay box `[on]`); below 5
   it goes off again.
4. Alt+click a skill: none -> A -> B -> none; the right-click picker takes or drops one. Unspent points never
   change.
5. Calcs: Flay's/Death Blow's enhanced damage in the tooltip, Rend's/Steel Grasp's/Upheaval's
   counts, shout and buff durations and stats while a modifier is on.
6. Hexes and on-hit rows read the modifier: Rupture's shards bleed (Bloodletting Shards) only while
   it is on; Festering Rend's 8 s bleed and Iron Shackles' longer binding; Fallout around Atomic Blast.
7. Variants seen on the client: Death Knell's and Echoing Tremor's rings, Thunder Heel's three
   shockwaves (ClientSend); Combat Flay, Bedrock Stance, Corpse Gorge and Mosh Pit states on you;
   Ancients Tremor, Spreading Anemia and Crowd Crush around the target.
8. Breach's passives: crushing blow / run speed only while chosen.
9. Save, exit, reload: points and chosen modifiers stay. Respec (Akara): points back = hard points
   of real skills only; modifiers gone.

## Effects

Since 0.4.0 the effects are the mod's own: no stock model, no recoloured stock missile and no
stock overlay is left on the page skills. A stock effect is at most the **carrier** of a motion
(a spin, a roll, an orbit) and is named as such below.

**Own meshes** (`dev\build_meshes.py`, 23 models in `hd\vfx\meshes\bzk`): every shape is built from
numbers and every albedo painted in the script (normal and ORM maps from the albedo); a stock
one-mesh vfx model is only the file-format template. They reach the game through the **AssetMerge**
D2RLoader plugin (the `<assetmerge:models>` block in mod.js, rebuilt with the toolkit's
`AssetMerge.py models --mod <this folder>`); without AssetMerge they are not drawn. Previews:
`dev\meshes\preview\`.

| Mesh | Missiles | What it is |
|---|---|---|
| crescent | Rend's arcs | a broad steel crescent with a raised spine, its outer edge honed bright |
| blood crescent | Violent Swings' crescent | the crescent torn ragged, of clotted blood, its edge glowing |
| blood shard | Rupture, Gore Shards (1.3x) | a splinter of clotted blood breaking into smaller splinters |
| chain | Steel Grasp, Iron Maelstrom's lashes (0.7x) | five forged links ending in a barbed hook |
| debris | Upheaval | a clump of torn rock with a cake of earth (was Duriel's debris) |
| glob | Crimson's carrier | a glob of boiling blood trailing droplets |
| pool | Blood Pool, Crimson's puddles, Rend's trail (0.45x) | a puddle of blood with splashes round it (were the game's blood splats) |
| quake | Mighty Throw's, Aftershock's and the modifiers' shockwaves | slabs of ground heaved up along a bow, clods flung over them |
| ram | Battering Ram | a ram's skull of ancestral force, curled horns, burning eyes |
| crater | Hammer of the Ancients | flagstones flipped up round a cracked dent, gold light in the cracks |
| breach | Breach's eruptions | a mound split in two over a glowing chasm, rock splinters flung up |
| blade ring | Carnage, Violent Swings' three bursts (0.8x / 1x / 1.25x), the end of Rend's arcs | eight blades bursting out |
| core | Atomic Blast | a white-hot core of hatred bursting into sixteen shards |
| throwing axe | Mighty Throw | a bearded throwing axe, spun by the throwing star's mesh layer (carrier) |
| great axe | Whirling | a double-bitted great axe, spun the same way |
| flail | Iron Maelstrom's spinner | a spiked flail head on two links, in the frozen orb's mesh layer (carrier; drawn through the steel ramp) |
| boulder | Breach's carrier | a split, strata-banded boulder in the molten boulder's mesh layer (carrier) |
| `ov_*` | the overlays below | hand axe, blood shard, iron buckler, rune stone, blood drop, torn plate |

The missile meshes are shown straight from the missile definition (`MESH_LOOKS` in mod.js), as the
stock javelin shows its javelin, with a light of the skill's colour on the missile row; under the
crater, breach, blade ring, core and quake slabs one of the mod's drawn bursts plays beside the mesh.

**Drawn looks** (`dev\build_effects.py`, toolkit `EffectLooks`, 9 drawn textures and 7 colour
ramps, `LOOKS` / `AUTHORED` in mod.js): the bursts (cracked-earth wave, ground cracks, blade
burst, force ring), the four shout rings (iron, gold, crimson, earth) and The Scream's black-red
ring, and the spun / rolled carriers above with their own trails (ancestral runes, steel streaks,
hot-iron swirl, dust).

**Own overlays** (`OVERLAYS` in mod.js, 11 rows in overlay.txt): the buffs and marks show the mod's
own pieces circling the unit. The carrier is the Assassin's Blade Shield overlay, used only for its
orbit: both mesh layers draw the mod's pieces with their own albedo / normal / ORM maps (not
metal), each overlay sets its own radius, height, tilt, orbit and spin speed, and the two ribbons
trail the mod's drawn art in its own colour. In legacy graphics the Blade Shield sprite shows.

| Overlay | States | Pieces |
|---|---|---|
| `bzkovaxes` | Carnage | hand axes, wide and steady |
| `bzkovfury` | Berserking | axes and blood shards, tight and fast |
| `bzkovwrath` | Wrath of the Berserker, Blood Sworn | blood shards, spinning |
| `bzkovcarnage` | Maximum Carnage | blood shards and drops, wide and low |
| `bzkoviron` | Challenging Shout | iron bucklers, slow |
| `bzkovbulwark` | Unyielding | bucklers and torn plate |
| `bzkovrunes` | Rallying Cry | ancestral rune stones, high and slow |
| `bzkovfervor` | Battle Fervor | rune stones and blood shards |
| `bzkovbleed` | every bleed (Flay, Rend, Crimson, Gore Shards, Slice and Dice, the modifiers' hexes) | drops of blood, close and low |
| `bzkovsunder` | Death Blow, Brutal Kick, Blood Pool | torn plate |
| `bzkovanemia` | Anemia, Spreading Anemia | drops and plate, pale trail |

## Sounds (option `ownSounds`)

17 own sounds (made 2026-11-29 by `python dev\build_audio.py`; `OWN_SOUNDS` in mod.js lists
them), made with the toolkit's Stable Audio 3 stage from the indexed
library `D:\assets\audio` (each reference clip used by its licence tier; only shippable takes, all
passed `audio_pipeline.py check`), then sealed (`-KeyName aamt`) into
`dev\sealed\sealedaudio-barbarianberserker.zip`, a package for the **SealedAudio** D2RLoader plugin
(a copy is in D2RMM's `d2rloader` folder for import; it carries the same sealedaudio.dll as every
other sealed mod). No sound file ships loose. Off, or without the package: the stock cast sounds.

| Sound | Skills |
|---|---|
| `bzk_flay` | Flay, Slice and Dice |
| `bzk_crescent` | Rend, Violent Swings |
| `bzk_gore` | Rupture, Anemia, Gore Shards |
| `bzk_hammer` | Death Blow, Hammer of the Ancients |
| `bzk_breach` | Breach |
| `bzk_rage` | Berserking, Wrath of the Berserker, Blood Sworn, Maximum Carnage |
| `bzk_carnage` | Carnage, Iron Maelstrom |
| `bzk_whirl` | Whirling |
| `bzk_throw` | Mighty Throw |
| `bzk_chain` | Steel Grasp |
| `bzk_upheaval` | Upheaval, Ground Stomp, Aftershock |
| `bzk_warcry` | Challenging Shout, Rallying Cry, Battle Fervor, Unyielding |
| `bzk_scream` | The Scream |
| `bzk_kick` | Brutal Kick, Mosh |
| `bzk_ram` | Battering Ram |
| `bzk_blood_pool` | Blood Pool, Crimson |
| `bzk_atomic` | Atomic Blast |

Every take used Noise Alchemy clips as reference DNA only (each take's references and their tiers
are in `dev\audio\`, `credits.json` lists the credit): Sound effects created with NOISE ALCHEMY –
NOISEALCHEMY.COM.

## Icons

The 50 page skills have their own icons in the **Skill Page Icons** mod (put it below this mod and
the Custom Icon Pack): briefs in its `dev\briefs.json` (mod `BarbarianBerserker`), art painted
with the local SD 3.5 (emblem for the stock and Original themes, a scene for Dark Gothic), appended
to the Barbarian icon atlas after Ancestral Spirits and Shamanism's. Without Skill Page Icons the
skills borrow the icon of the stock skill in the same cell.

## For developers

After changing mod.js slots or templates run, from the toolkit's `Tools\DiabloII`:
`TreePlacement.py --game <game> <mod>`, `StockRows.py --game <game> <mod>`, then
`Test-D2RMod.ps1 -GamePath <game> -Mod <mod>` (and with all page mods, Skill Tab Layout last).
Options for `ModHarness.js` go one per `--config key=value`. Skill names must not contain
apostrophes: they end up in `skill('<name>'.blvl)` calcs.

## Open

- Sounds: import `sealedaudio-barbarianberserker.zip` in D2RMM; in game, check each skill plays its
  sound and its volume beside the stock skills (the rows take Shock Wave's settings).
- 0.4.0 first checks in game: the meshes' size and height (javelin scale; the crescents 4.2
  wide at y 3.5, the pools flat on the ground), whether the throwing star's spin plane suits the
  axes, the flail through the orb's steel ramp, the overlays' orbits on the Barbarian and on small
  and large monsters (the marks use radius 1.5-1.7), and that AssetMerge lists all 23 models.
- Skill modifiers (0.3.1): the in-game checklist above. Most doubtful: the mode 3 hex on Atomic
  Blast's never-colliding charge (does its expiry run hit 23?); whether shout modifiers reach
  allies (the party gets the state from missile hit 18, which may evaluate the calcs on the
  missile: M = 0, so allies may get only the base shout); `ELenSymPerCalc` lengthening stuns
  (Thunderous Hammer, Skullrattle Stomp); the curse variants (30) finding the struck enemy after
  routines 2 and 142; Death Knell and Thunder Heel carrying the full weapon share.
- In game: everything. First checks: the five tabs; melee bleeding (Flay) ticking on monsters;
  Rend/Steel Grasp applying their state from the missile (hit 23); Berserking stacks (Feral Rage's
  routine outside werewolf form); the Kick start routine on a Barbarian; the Siege Beast stomp
  (134) and the area combat routine (142, Mosh) cast by a player; Breach's boulder not colliding; Fury: whether Bash's aurastate ends after the blow (as
  Concentrate's does) or lingers; the drawn looks.
- Hemorrhage first checks: Crimson's Kick animation with a missile cast; whether hit 2 really
  slides Blood Pool's pools (velocity = the pool missile's Param1 = 3) and they stay put after;
  Gore Shards from Poison Explosion's routine (Param1 8 = launch speed and retarget delay);
  Fenris's corpse routine 137 (Blood Sworn) cast by a player, and whether it uses up the corpse;
  function 37's three bursts (Violent Swings); Hurricane's state function 145 dealing physical
  damage for Maximum Carnage, and the self-bleed stopping at 1 life.

## Changes

- 0.4.2: the 17 own sounds made and sealed (SealedAudio package), Noise Alchemy credit.
- 0.4.0: own assets: 23 coded meshes (missiles straight from their definitions; the spun axes,
  flail and boulder in their carriers' mesh layers), 11 own orbiting overlays for the buffs and
  marks (Blade Shield as the orbit carrier only), option `ownSounds` with 17 planned sounds (not
  generated yet). No stock model, recoloured stock missile or stock overlay left on the page
  skills. Needs AssetMerge for the meshes.
- 0.3.2: asset pass with the improved toolkit: effects built through `EffectLooks`; real weapon
  models in Mighty Throw (throwing axe), Whirling (great axe) and Iron Maelstrom (flail, no more
  ice ball); a stone boulder for Breach; own rings for the five shouts; the modifiers' shockwaves
  and the end of Rend's arcs get the mod's looks; Rend's trail shows blood, not fire; own icons
  for all 50 page skills in Skill Page Icons.
- 0.3.1: skill modifiers (option `skillModifiers`, SkillModifiers plugin 0.2.0+): 33 active
  skills x 3 modifiers, nodes in the skill's row past the tree, framed grid picture for scrolled
  windows; new stock template rows (Lower Resist, frozenarmor) via StockRows.py.
- 0.3.0: page 46 Vampiric Powers (generic Season of Blood powers) replaced by Hemorrhage, the
  Barbarian's own blood and Fury upgrades; option `seasonBlood` renamed `hemorrhage`; synergies
  from stock Combat Skills; cast overlays fixed (Wrath of the Berserker `bloodlust` ->
  `bloodlust_state`, Unyielding `ironskin` -> `shoutstart`: the old names are not in overlay.txt);
  the unused bat look removed.
- 0.2.0: page 47 Lords of Hell (generic boss powers) replaced by Lord of Hatred.
