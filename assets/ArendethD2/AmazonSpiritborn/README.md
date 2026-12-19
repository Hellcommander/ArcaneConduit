# Amazon: Spiritborn

Diablo IV's Spiritborn as inspiration for the Diablo II Amazon, the closest class to it (source:
https://diablo4.wiki.fextralife.com/Spiritborn_Skills): four Spirit Guardian pages, two Spiritborn
class pages and optional upgrades of stock Amazon skills. Version 0.2.1 (2026-11-29: modifiers by right-click; 0.2.0: own meshes and buff overlays; 0.1.1: works below Reimagined; 0.1.2: Diablo IV skill modifiers, option `skillModifiers`; 0.1.3: own icons, vortex look, modifier grid art, sealed sounds - option `spiritSounds`). **Not yet
run in game**; checked with the toolkit's `Test-D2RMod.ps1` alone, with every option changed, and
with all skill-page mods together (Skill Tab Layout last). Not enabled in D2RMM.

| Page | Behind | SkillPage | Skills | Option |
|---|---|---|---|---|
| Jaguar | Javelin and Spear | 59 | 10 | always |
| Eagle | Bow and Crossbow | 60 | 10 | always |
| Gorilla | Passive and Magic (Blood Magic is 13) | 61 | 10 | always |
| Centipede | Javelin and Spear | 62 | 10 | always |
| Spirit Hall | Passive and Magic | 63 | 10 | `spiritHall` |
| Lord of Hatred | Bow and Crossbow | 64 | 10 | `lordOfHatred` |

The two option pages are Spiritborn content only, not Diablo IV's generic season powers: the
Spirit Hall is the Spiritborn's own class mechanic, and Lord of Hatred holds the Spiritborn's
two-guardian upgrades from that update. Use a new Amazon after installing.

## 0.2.1 (2026-11-29): modifiers by right-click, no page nodes

Skill modifiers are now picked by **right-clicking the skill on the tree** (SkillModifiers 0.8.0+
with SkillTab4 0.16.0+ open a picker beside the skill with its modifiers). The modifier nodes in
columns 4-12 are gone: no node skilldesc rows, node strings or scrolled `spbmgrid` page pictures
(`modart\` stays on disk, unused). The 132 modifier rows keep their names and rows but are now
classless with no skilldesc (the Amazon has 132 fewer class skills); modifiers.txt is unchanged.
Alt+click on the skill still cycles the choice. With `skillModifiers` off the output is
byte-identical to 0.2.0. Harness-clean, **not seen in game**.

## 0.2.0 (2026-11-29): own meshes and buff overlays

Ten own meshes for the guardians' creatures and objects, five orbiting pieces for seven own buff
overlays, own bursts in place of stock ones (section Effects). Needs the AssetMerge plugin for the
meshes. Harness-clean alone, with each option off and with all page mods; **not seen in game**.

## 0.1.5 (2026-11-26): casts show again

Razor Wings, Concussive Stomp, Force of Nature, Stinger, The Devourer and Nimbostratal Strike (and their `spbm ... hit` modifier rows) were copied from Teeth and kept its client start routine (`cltstfunc 19`, the
Necromancer bone cast) while this mod clears `cltmissilec` (no stock bone flash). Routine 19
launches that missile, so the client asserts `nMissile >= 0` (`D2Client\src\Skills\SkillsNec.cpp:164`)
and skips the cast's client side: no visible missiles (seen in game on Void Magic's Corrosive
Pulse, 2026-11-26). mod.js now drops routine 19 from the rows it writes or changes that have no
`cltmissilec`, right before skills.txt is written; other mods' rows are left alone. Data only;
harness-clean, not seen in game.

## 0.1.4 (2026-11-20): OnHit rules

The game image shows that missile server hit functions 11 and 23 always answer "stop, no damage"
and 17 answers "no damage" for monsters, so this mod's missiles on them dealt no damage where they
struck, and the ones meant to pass through enemies stopped at the first. The mod now writes rules
for the **OnHit** D2RLoader plugin (`<game>\mods\OnHit`, 0.2.0+; `d2rloader\onhit\hits.txt`):
11 missiles, 11 deal their damage again, 8 fly on through enemies: `spbcvfirehead` (damage + pass), `spbsfchargedbolt` (damage + pass), `spbfvchargedbolt` (damage), `spbrwteeth` (damage + pass), `spbsechargedbolt` (damage), `spbcsshockwave` (damage + pass), `spbscteeth` (damage + pass), `spbigprimepoisoncloud` (damage + pass), `spbsqmonbonespirit` (damage), `spbhhmonblizb` (damage + pass), `spbnsteeth` (damage + pass).
The row's own hit function still runs first (marks, curses, sub-missiles as before). A rule is only
written where the row has hit 11/17/23 in that install and no other mod covers it. Without the plugin
nothing changes; option `onHit` (default on) leaves the rules out. Not seen in game.

## 0.1.1 (2026-11-16): converted total conversions

Reimagined puts two slot skills of the Eagle page in one tree cell. Tree placement step 1 now only
takes a slot skill's cell while it is free; the second skill goes on to steps 2-4 (another free
cell of the tab). `dev/assemble.py` applies the same change to the engine it copies from
BarbarianBerserker. Stock tables: no change. Harness 2026-11-16: no throw alone, below Reimagined
and below Rebirth.

## Requirements

- D2RLoader plugin **SkillTab4 0.7.0+** (draws pages 4-126). Without it the skills exist but no page shows them.
- **SkillLimits** (installed) so item +skills can name class skills past row 511; **StateLimits**
  when many page mods are installed together (states.txt passes 511).
- Both rule sets are patched: `global\excel` (Reign of the Warlock) and `global\excel\base` (classic).
  The classic tables keep Fire Twisters / `firetwister` as stub rows; templates that are stubs there
  are taken from the main table.
- For the `skillModifiers` option: the **SkillModifiers** plugin **0.8.0+** (`<game>\mods\SkillModifiers`;
  mode 3 rows for the hexes) and SkillTab4 **0.16.0+** (right-click a skill on the tree to pick its
  modifiers; keeps modifiers out of the +skill scaling).
- For the `spiritSounds` option: import `dev\sealed\sealedaudio-amazonspiritborn.zip` (a copy is
  dropped into D2RMM's `d2rloader` folder) in D2RMM's D2RLoader plugin manager: the SealedAudio
  plugin plays the sealed sounds. Without it those skills are silent; turn the option off to keep
  stock sounds.
- The **AssetMerge** D2RLoader plugin (`<game>\mods\AssetMerge`) for the own meshes: mod.js
  appends their 15 rows to `global\excel\d2rloader\assetmerge\models.txt` and the plugin adds
  them to the HD model index. Without it the meshes are not drawn (the skills still work).
- Put it anywhere among the page mods; Skill Tab Layout stays last.

## Options

| Option | Default | What it does |
|---|---|---|
| `spiritHall` | on | Spirit Hall page. |
| `lordOfHatred` | on | Lord of Hatred page. |
| `ferocity` | on | Jaguar: Power Strike gives +10-40% attack speed for 3 s (its aurastate on you). |
| `stormFeathers` | on | Eagle: Critical Strike also adds 1-(5+5/lvl) lightning damage. |
| `resolve` | on | Gorilla: Dodge, Avoid and Evade each reduce damage taken by up to 8%. |
| `venom` | on | Centipede: Inner Sight also lowers enemy poison resistance (up to 40%). |
| `skillModifiers` | on | Diablo IV skill modifiers for every active skill of the pages (section below). Right-click the skill on the tree to pick its modifiers; needs SkillModifiers 0.8.0+ and SkillTab4 0.16.0+. |
| `spiritSounds` | on | The pages' own sealed sounds (section Sounds). Needs the sound package imported. |
| `plusSkillScaling` | on | SkillTab4 0.9.0 +skill scaling row. |
| `testMode` | off | Every page skill at level 1 with no prerequisites. |

## How the skills work

- **Melee skills** strike with your weapon: Bash's start routine (32) + do routine 2, enhanced
  damage in calc1, element damage from the skill row. Do 2 puts `auratargetstate` on the target
  and `aurastate` on you with the same aurastats; calcs `(stat('energy'.accr)>0)?a:b` give the
  player `a` and the monster `b` (monsters have no Energy, zero values are skipped).
- **Basic skills** (Thrash, Thunderspike, Rock Splitter, Withering Fist, Storm Conjure, Fist of the
  Forest) cost no mana and steal mana with each hit: Diablo IV's Vigor.
- **Missile skills** carry a share of your weapon's damage through the skill's `SrcDam` plus their
  own element. Each page has a guardian passive that adds +8%/level to the page's damaging skills
  (Jaguar Spirit, Eagle Spirit, Gorilla Spirit, Centipede Spirit, Balanced Exertion).

## Jaguar (page 59, Javelin and Spear) - fire, ferocity

| Skill | Cell | What it is | Engine pieces |
|---|---|---|---|
| Thrash | Jab | flurry; each hit adds a Ferocity stack (attack speed + fire) | Feral Rage stacking 56 + 120, aurastats with lvl = stacks |
| Rake | Power Strike | claw blow bursts round the target, leaves burning ground | 28 at melee reach + spent missile, hit 11 -> area burst + ground fire |
| Inner Ferocity | Poison Javelin | passive: attack speed, fire damage | |
| Rushing Claw | Impale | rush and claw, target burns | SerpentCharge 31 + 67, target life drain |
| Claw Volley | Lightning Bolt | fan of passing claws dropping embers | fan 8 + missile function 26 |
| Ravager | Charged Strike | Jaguar incarnate buff | self buff 18 |
| Fiery Soul | Plague Javelin | passive: fire res, max fire res, fire absorb | |
| Push and Pounce | Fend | warp to the enemy and maul it (weapon, not kick) | Dragon Flight 12 + 52 |
| The Hunter | Lightning Strike | claw rings burst round you while it lasts | timed area 124 + spent missile, hit 29 ring |
| Jaguar Spirit | Lightning Fury | guardian passive | |

## Eagle (page 60, Bow and Crossbow) - lightning, feathers, flight

| Skill | Cell | What it is | Engine pieces |
|---|---|---|---|
| Thunderspike | Magic Arrow | lightning blow, target Sparking (-light res) | 32 + 2, split aurastats |
| Storm Feathers | Fire Arrow | slow drifting ring of charged feathers | nova 22 of slow passing missiles |
| Feather Volley | Cold Arrow | fan of feathers that burst into sparks at the end | fan 8 + pass + hit 29 |
| Eye of the Storm | Multiple Shot | passive: lightning pierce, attack rating | |
| Razor Wings | Exploding Arrow | gliding wing leaves hanging razor feathers | launch + function 26 + standing sub-missiles |
| Soar | Ice Arrow | leap, land in a thunderclap | MonLeap 40 + 77, landing missile hit 1 |
| Vortex | Guided Arrow | standing storm pulses around the target | 28 + standing missile function 27 |
| The Seeker | Strafe | seeking spirit eagles, each strike a ring of sparks | fan 8 of seekers + hit 5 |
| Lightning Dancer | Immolation Arrow | Eagle incarnate buff | self buff 18 |
| Eagle Spirit | Freezing Arrow | guardian passive | |

## Gorilla (page 61, Passive and Magic) - physical, resolve, thorns

| Skill | Cell | What it is | Engine pieces |
|---|---|---|---|
| Rock Splitter | Inner Sight | blow cracks defence, gives you Resolve | 32 + 2, split aurastats |
| Crushing Hand | Critical Strike | lobbed spirit fist lands as a stunning blow | Catapult Spike Ball 28, hit 1 |
| Armored Hide | Dodge | passive: block, defence, thorns | |
| Concussive Stomp | Slow Missiles | eight sliding concussion waves | spent missile + hit 2 |
| Resolve | Avoid | passive: damage and magic damage reduced, faster recovery | |
| Payback | Penetrate | curse: enemies hit weakly, take more damage | curse 30 |
| Canopy Shelter | Dopplezon | party shield | shout 68 |
| Gorilla Spirit | Evade | guardian passive | |
| The Protector | Valkyrie | big defensive buff, thorns | self buff 18 |
| Force of Nature | Pierce | a line of stone bursts along the ground | launch + function 6 maker, sub-missile hit 1 |

## Centipede (page 62, Javelin and Spear) - poison, drain

| Skill | Cell | What it is | Engine pieces |
|---|---|---|---|
| Withering Fist | Jab | poison blow, target withers, you drain life | 32 + 2, split aurastats |
| Stinger | Power Strike | short piercing sting that heals you | launch + pass + hit 31 |
| Toxic Skin | Poison Javelin | aura: nearby enemies poisoned, -poison res | Conviction's hostile aura |
| Scourge | Impale | ring of tails, poisoned enemies vulnerable | nova 22 + pass + hit 23 |
| Infected Ground | Lightning Bolt | lingering patch that poisons and weakens | 28 + standing missile + hit 23 |
| Touch of Death | Charged Strike | crawling centipede bursts into venom | FingerMageSpider 101 + hit 11 |
| Hive Mind | Plague Javelin | passive: poison pierce, poison damage | |
| Insect Swarm | Fend | stinging clouds settle round you | timed area 124 + area hit 1 |
| The Devourer | Lightning Strike | great seeking centipede, drains, leaves venom | seeker + pass + hit 31 + function 26 |
| Centipede Spirit | Lightning Fury | guardian passive | |

## Spirit Hall (page 63, Passive and Magic, option `spiritHall`)

The Spiritborn's class mechanic: each guardian's level 15 hall power, its level 30 power, the
Sacred Hunt (the quest that opens the hall) and Balanced Exertion.

| Skill | Cell | What it is | Engine pieces |
|---|---|---|---|
| Beat Strike | Inner Sight | blows in a row add damage, up to five; lost when you stop | 56 + 120 with a 1 s state |
| Storm Quills | Critical Strike | four seeking feathers, Vulnerable | fan 8 of seekers + hit 23 |
| Gorilla Barrier | Dodge | short barrier: thorns, damage reduced, regeneration | self buff 18 |
| Hall of the Centipede | Slow Missiles | passive: hits poison and slow | |
| Jaguar / Eagle / Gorilla / Centipede Ascendant | Avoid, Penetrate, Dopplezon, Evade | passives after each guardian's level 30 power | |
| Sacred Hunt | Valkyrie | all four guardians: fire, lightning, poison, thorns, speed | self buff 18 |
| Balanced Exertion | Pierce | passive: all resistances, +8%/lvl to the page | |

## Lord of Hatred (page 64, Bow and Crossbow, option `lordOfHatred`)

The Spiritborn's upgrades that join two guardians.

| Skill | Cell | Guardians | What it is | Engine pieces |
|---|---|---|---|---|
| Storm Conjure | Magic Arrow | Jaguar + Eagle | basic lightning blow, -fire/-light res | 32 + 2 |
| Fist of the Forest | Fire Arrow | Centipede + Gorilla | basic poison blow, Resolve, target weakened | 32 + 2 |
| Hundred Crushing Hands | Cold Arrow | Gorilla | spirit fists rain round the target | MonBlizzard centre 28 |
| Simian Swipe | Multiple Shot | Jaguar + Gorilla | great swipe, area knockback | 28 at melee reach + hit 1 |
| Nimbostratal Strike | Exploding Arrow | Centipede + Eagle | piercing storm sting raining sparks | launch + function 26 |
| Jaguar Execution | Ice Arrow | Jaguar | heavy fire blow with deadly strike, cooldown | 32 + 2, aurastate |
| Strength of the Forest | Guided Arrow | Jaguar + Gorilla | damage, reduction, thorns | self buff 18 |
| Counterattack of the Swarm | Strafe | Centipede + Gorilla | attackers take damage and thorns | self buff 18 |
| Tag Team | Immolation Arrow | Eagle + Jaguar | seeking eagles, each strike a claw burst and fire | fan 8 seekers + hit 11 |
| Sky and Soil | Freezing Arrow | Eagle + Centipede | lightning falls round you and leaves venom | timed area 124 + hit 11 |

## Skill modifiers (option `skillModifiers`)

Diablo IV's skill upgrades, through the **SkillModifiers** plugin (0.2.0+). Each of the 44 active
skills on the six pages (passives get none; the Spirit Hall's 4 and Lord of Hatred's 10 only while
their option is on) has:
- an automatic **Enhanced** modifier (**Prime** on the guardian ultimates The Hunter, The Seeker,
  The Protector, The Devourer and on Sky and Soil), on while the skill has **5 hard points**;
- a **choice** between two modifiers (group 1, one at a time, from the first point).

Modifiers are free: they cost no skill points, you switch them any time (right-click the skill on
the tree to pick, or Alt+click the skill), and they never count as skills for +skills or
SkillTab4's +skill scaling. Each one is a hidden classless skill (`spbm <key> e/a/b`, maxlvl 1, no
skilldesc, no page cell); the picker shows its modifiers.txt name and desc. Rows are
appended to `global\excel[\base]\d2rloader\skillmodifiers\modifiers.txt` (132 rows with every
page on), as other mods' rows are; row numbers are those of that folder's skills.txt.

How each modifier changes its skill (comment above `MOD_SETS` in `dev\top.js`;
M = `skill('spbm <key> <id>'.blvl)`, 1 while the modifier is on):
- **calc**: the skill's own calcs read M: counts (claws, feathers, eagles, quills, centipedes),
  Ferocity / beat stacks (`calc2` of routine 120), radius, duration, enhanced damage (`calc1` of
  the blows) and the skill's own damage (`EDmgSymPerCalc` / `DmgSymPerCalc`). "+30% skill damage"
  raises the skill's own elemental or physical damage, not the share of your weapon it carries.
- **stats**: stats added to the skill's buff, curse, aura or self state, worth 0 while M is 0.
  Weapon blows (Thunderspike, Rock Splitter, Withering Fist, Storm Conjure, Fist of the Forest)
  never get target stats this way: their aurastats are split between you and the enemy by Energy,
  so they change through `calc1`, a variant or their own self state instead.
- **passive**: the modifier row is a passive (`passivestate` + `passivestats`) the plugin puts on you
  while it is on.
- **hex, mode 3**: the skill's own missile copy runs the curse routine where it strikes (hit 23 ->
  30). That routine runs with the missile as the unit, so it cannot read M: the base row carries a
  harmless 1-frame state without stats (`spbmhexnone`), and each hex modifier is a mode 3 row
  (`spbm <key> <id> hit`, a copy of the skill row with its own state and plain stats) the plugin
  swaps in for the missiles' routines while it is on.
- **on-hit, mode 3**: the same for a change to an on-hit state the skill already has (Scourge,
  Infected Ground, Storm Quills): the mode 3 row is a copy of the skill row, so it keeps the
  skill's own state and stats, plus the change in plain numbers.
- **buff / curse / spray / ring / fan, mode 2**: a hidden routine row (`spbm <key> <id> do`) runs
  after the skill's own server routine, at the skill's level: a buff on you (18), a curse around
  the target (30), or a spray (17), ring (22) or fan (8) of missiles that deal the skill's damage
  (missiles.txt `Skill`) and have `ClientSend` 1. Thrown skills (the Bone Spear launches: Razor
  Wings, Concussive Stomp, Force of Nature, Stinger, The Devourer, Nimbostratal Strike) have no
  server routine and get none; neither do the charge, pounce, leap and crawler routines (Rushing
  Claw, Push and Pounce, Soar, Touch of Death) or Toxic Skin's aura.
Enhanced is always mode 0: the plugin runs only the first active mode 1/2 and the first active
mode 3 row per skill, and Enhanced, always on at 5 points, would shadow a choice.

| Skill (page) | Enhanced (5 points) | Choice A | Choice B |
|---|---|---|---|
| Thrash (Jaguar) | **Enhanced Thrash** (calc): +1 Ferocity stack (at most 6). | **Rending Flurry** (stats): Each Ferocity stack also gives 3% deadly strike. | **Feral Hide** (stats): Each Ferocity stack also reduces the damage you take by 2%. |
| Rake (Jaguar) | **Enhanced Rake** (calc): +30% skill damage. | **Scorching Rake** (curse (30), mode 2): Enemies near the target lose 10% fire resistance (+1% per level, at most 40%) for 4 s. | **Blooded Claws** (buff (18), mode 2): Each rake gives you 4% life steal (+1% per 4 levels, at most 10%) for 3 s. |
| Rushing Claw (Jaguar) | **Enhanced Rushing Claw** (calc): +30% enhanced damage. | **Inferno Rush** (calc): The wound burns twice as hard. | **Hamstring Rush** (stats): The burning enemy is also slowed by 25% (+1% per level, at most 50%). |
| Claw Volley (Jaguar) | **Enhanced Claw Volley** (calc): +2 claws (at most 9). | **Kindled Claws** (hex, mode 3): Enemies the claws tear burn for 4 (+2 per level) life per second for 3 s. | **Rending Volley** (hex, mode 3): Enemies the claws tear take 10% more damage (+1% per 2 levels, at most 25%) for 3 s. |
| Ravager (Jaguar) | **Enhanced Ravager** (calc): The incarnation lasts 3 seconds longer. | **Bonecrusher Fangs** (stats): While incarnate: 10% crushing blow (+1% per level, at most 25%). | **Feral Feast** (stats): While incarnate: +5 life (+1 per level) after each kill. |
| Push and Pounce (Jaguar) | **Enhanced Push and Pounce** (calc): +30% enhanced damage. | **Predator Instinct** (calc): +1% enhanced damage per 2 Dexterity (at most 100%). | **Stalking Ambush** (passive): While chosen: 5% deadly strike (+1% per Push and Pounce level, at most 20%). |
| The Hunter (Jaguar) | **Prime The Hunter** (calc): The hunt lasts 3 seconds longer. | **Pack Leader** (stats): While it hunts: +20% run/walk speed and 3% life steal (+1% per 4 levels, at most 8%). | **Hunting Grounds** (calc): The claws slash over a wider area (radius 8). |
| Thunderspike (Eagle) | **Enhanced Thunderspike** (calc): +30% enhanced damage. | **Downdraft Spike** (curse (30), mode 2): Enemies near the target are slowed by 20% (+1% per level, at most 50%) for 3 s. | **Charged Plumage** (buff (18), mode 2): Each strike gives you +20% run/walk speed and +20% faster hit recovery for 2 s. |
| Storm Feathers (Eagle) | **Enhanced Storm Feathers** (calc): +30% skill damage. | **Static Down** (hex, mode 3): Enemies the feathers touch lose 10% lightning resistance (+1% per level, at most 35%) for 3 s. | **Tempest Molt** (ring (22), mode 2): Casting also sheds a second, faster ring of charged feathers. |
| Feather Volley (Eagle) | **Enhanced Feather Volley** (calc): +2 feathers (at most 9). | **Shrike Sparks** (hex, mode 3): Enemies the sparks strike take 10% more damage (+1% per 2 levels, at most 25%) for 3 s. | **Molting Gale** (ring (22), mode 2): Casting also sends a ring of razor feathers out around you. |
| Razor Wings (Eagle) | **Enhanced Razor Wings** (calc): +30% skill damage. | **Bleeding Edges** (hex, mode 3): Enemies the razor feathers cut bleed for 4 (+2 per level) life per second for 3 s. | **Shearing Wind** (hex, mode 3): Enemies the razor feathers cut are slowed by 20% (+1% per level, at most 50%) and attack 15% slower for 3 s. |
| Soar (Eagle) | **Enhanced Soar** (calc): +30% skill damage. | **Skybreaker** (calc): The thunderclap deals +1% damage per 2 Dexterity (at most 75%). | **Eagle Updraft** (passive): While chosen: +15% run/walk speed and +20% faster hit recovery. |
| Vortex (Eagle) | **Enhanced Vortex** (calc): +30% skill damage. | **Battering Winds** (curse (30), mode 2): Enemies near the target attack 20% slower and deal 10% less damage (+1% per level, at most 30%) for 4 s. | **Scattering Gale** (spray (17), mode 2): Casting also sprays 3 sparks (+1 per 6 levels, at most 6) from you toward the target. |
| The Seeker (Eagle) | **Prime The Seeker** (calc): +2 eagles (at most 8). | **Pinned Prey** (hex, mode 3): Enemies the sparks strike are slowed by 25% (+1% per level, at most 50%) for 3 s. | **Raptor Cry** (curse (30), mode 2): Enemies near the target lose 15% lightning resistance (+1% per level, at most 40%) for 4 s. |
| Lightning Dancer (Eagle) | **Enhanced Lightning Dancer** (calc): The dance lasts 3 seconds longer. | **Arc Step** (stats): While dancing: absorb 5% of lightning damage (+1% per 2 levels, at most 20%). | **Quickened Talons** (stats): While dancing: +10% attack speed (+1% per level, at most 30%). |
| Rock Splitter (Gorilla) | **Enhanced Rock Splitter** (calc): +30% enhanced damage. | **Fault Line** (curse (30), mode 2): Enemies near the target take 10% more damage (+1% per 2 levels, at most 25%) for 4 s. | **Stonebristle** (buff (18), mode 2): Each strike: attackers take 50% (+10% per level) of the damage back for 3 s. |
| Crushing Hand (Gorilla) | **Enhanced Crushing Hand** (calc): +30% skill damage. | **Humbling Palm** (curse (30), mode 2): Enemies near the target deal 15% less damage (+1% per level, at most 40%) for 4 s. | **Knuckle Quake** (fan (8), mode 2): Casting also sends 3 concussion waves from you toward the target. |
| Concussive Stomp (Gorilla) | **Enhanced Concussive Stomp** (calc): +30% skill damage. | **Rattling Stomp** (hex, mode 3): Enemies the waves strike attack 25% slower and deal 10% less damage for 3 s. | **Tectonic Stomp** (hex, mode 3): Enemies the waves strike are slowed by 25% (+1% per level, at most 50%) for 3 s. |
| Payback (Gorilla) | **Enhanced Payback** (calc): Radius +2 yards. | **Cowering Challenge** (stats): Cursed enemies attack 20% slower (+1% per level, at most 40%). | **Blood Debt** (stats): Cursed enemies bleed 3 (+2 per level) life per second. |
| Canopy Shelter (Gorilla) | **Enhanced Canopy Shelter** (calc): The canopy lasts 10 seconds longer. | **Ironwood Canopy** (stats): Under the canopy: +25% defense (+5% per level). | **Verdant Canopy** (calc): Twice the life regeneration under the canopy. |
| The Protector (Gorilla) | **Prime The Protector** (calc): The protection lasts 2 seconds longer. | **Primal Bulwark** (stats): While protected: +20% chance to block. | **Stone Patience** (stats): While protected: magic damage reduced by 5 (+2 per level). |
| Force of Nature (Gorilla) | **Enhanced Force of Nature** (calc): +30% skill damage. | **Deep Roots** (calc): The stone bursts deal +1% damage per 2 Strength (at most 75%). | **Earthbound** (passive): While chosen: 8% damage reduced and +30% defense. |
| Withering Fist (Centipede) | **Enhanced Withering Fist** (calc): +30% enhanced damage. | **Crawling Rot** (curse (30), mode 2): Enemies near the target lose 4 (+2 per level) life per second for 4 s. | **Hungering Grip** (buff (18), mode 2): Each strike: you regenerate 5 (+2 per level) life per second for 3 s. |
| Stinger (Centipede) | **Enhanced Stinger** (calc): +30% skill damage. | **Venom Sacs** (passive): While chosen: your poison pierces 5% (+1% per Stinger level, at most 20%) poison resistance. | **Desperate Sting** (calc): +1% damage per 1% of your life missing (at most 50%). |
| Toxic Skin (Centipede) | **Enhanced Toxic Skin** (calc): Radius +2 yards. | **Paralytic Ichor** (stats): Enemies in the aura are slowed by 15% (+1% per level, at most 40%) and attack 15% slower. | **Virulent Skin** (calc): The aura poisons twice as hard. |
| Scourge (Centipede) | **Enhanced Scourge** (calc): +30% skill damage. | **Festering Lash** (on-hit, mode 3): The vulnerability lasts twice as long (8 s). | **Necrotic Tails** (on-hit, mode 3): Scourged enemies also lose 5 (+3 per level) life per second. |
| Infected Ground (Centipede) | **Enhanced Infected Ground** (calc): +30% skill damage. | **Mire Rot** (on-hit, mode 3): Enemies on the infected ground are also slowed by 30% (+1% per level, at most 60%). | **Contagion** (curse (30), mode 2): Enemies near the target lose 15% poison resistance (+1% per level, at most 40%) for 4 s. |
| Touch of Death (Centipede) | **Enhanced Touch of Death** (calc): +1 centipede. | **Venomous Brood** (calc): The centipedes bite 40% harder. | **Teeming Brood** (calc): +2 more centipedes, each 20% weaker. |
| Insect Swarm (Centipede) | **Enhanced Insect Swarm** (calc): The swarm lasts 3 seconds longer. | **Locust Cloud** (calc): The swarm settles over a wider area (radius 8). | **Chitin Veil** (stats): While it swarms: 10% damage reduced (+1% per 2 levels, at most 25%). |
| The Devourer (Centipede) | **Prime The Devourer** (calc): +30% skill damage. | **Endless Hunger** (passive): While chosen: 3% life steal (+1% per 4 Devourer levels, at most 8%). | **Gorging Maw** (calc): +1% damage per 2 Vitality (at most 75%). |
| Beat Strike (Spirit Hall) | **Enhanced Beat Strike** (calc): +1 beat (up to 6 in a row). | **Steady Rhythm** (calc): The beat holds 1 second longer when you stop. | **War Drum** (stats): Each beat also gives +4% attack speed. |
| Storm Quills (Spirit Hall) | **Enhanced Storm Quills** (calc): +2 quills. | **Ionized Quills** (on-hit, mode 3): Struck enemies also lose 10% lightning resistance (+1% per level, at most 30%). | **Barbed Quills** (on-hit, mode 3): The vulnerability lasts twice as long (10 s). |
| Gorilla Barrier (Spirit Hall) | **Enhanced Gorilla Barrier** (calc): The barrier lasts 5 seconds longer. | **Silverback Barrier** (calc): Twice the life regeneration behind the barrier. | **Ancestral Hide** (stats): While shielded: magic damage reduced by 3 (+2 per level) and you cannot be frozen. |
| Sacred Hunt (Spirit Hall) | **Enhanced Sacred Hunt** (calc): The hunt lasts 3 seconds longer. | **Hunt of the Four** (calc): Twice the fire, lightning and poison damage on your blows. | **Hallowed Pursuit** (calc): +25% more run/walk speed and 10% more damage reduced during the hunt. |
| Storm Conjure (Lord of Hatred) | **Enhanced Storm Conjure** (calc): +30% enhanced damage. | **Brewing Tempest** (curse (30), mode 2): The storm spreads: enemies near the target lose 8% fire and lightning resistance (+1% per level, at most 25%) for 3 s. | **Quickening Storm** (buff (18), mode 2): Each strike gives you +10% attack speed (+1% per level, at most 30%) for 2 s. |
| Fist of the Forest (Lord of Hatred) | **Enhanced Fist of the Forest** (calc): +30% enhanced damage. | **Rootbind** (curse (30), mode 2): Enemies near the target are rooted: slowed by 40% (+1% per level, at most 70%) for 2 s. | **Heartwood Guard** (buff (18), mode 2): Each strike: +30% defense (+5% per level) for 3 s. |
| Hundred Crushing Hands (Lord of Hatred) | **Enhanced Hundred Crushing Hands** (calc): +30% skill damage. | **Battering Fists** (hex, mode 3): Enemies the fists strike deal 15% less damage (+1% per level, at most 40%) for 3 s. | **Simian Wrath** (buff (18), mode 2): Casting gives you +15% attack speed and 10% damage reduced for 4 s. |
| Simian Swipe (Lord of Hatred) | **Enhanced Simian Swipe** (calc): +30% skill damage. | **Knuckle Guard** (buff (18), mode 2): Each swipe: 10% damage reduced (+1% per 2 levels, at most 25%) for 3 s. | **Beat Down** (curse (30), mode 2): Enemies near the target attack 25% slower for 3 s. |
| Nimbostratal Strike (Lord of Hatred) | **Enhanced Nimbostratal Strike** (calc): +30% skill damage. | **Stormcloud Venom** (hex, mode 3): Enemies the sting pierces lose 4 (+3 per level) life per second for 3 s. | **Ionized Sting** (hex, mode 3): Enemies the sting pierces lose 10% lightning resistance (+1% per level, at most 35%) for 3 s. |
| Jaguar Execution (Lord of Hatred) | **Enhanced Jaguar Execution** (calc): +30% enhanced damage. | **Throat Ripper** (stats): The blow also has 10% crushing blow (+1% per level, at most 30%). | **Predator Trance** (buff (18), mode 2): After the blow: +25% run/walk speed and +15% attack speed for 3 s. |
| Strength of the Forest (Lord of Hatred) | **Enhanced Strength of the Forest** (calc): The strength lasts 3 seconds longer. | **Old Growth** (stats): While it lasts: +10% maximum life (+1% per level, at most 30%). | **Thornwood Pact** (calc): Twice the thorns while it lasts. |
| Counterattack of the Swarm (Lord of Hatred) | **Enhanced Counterattack of the Swarm** (calc): The swarm stays 3 seconds longer. | **Retaliating Brood** (calc): Attackers take twice the damage. | **Hive Carapace** (stats): While it lasts: 10% damage reduced (+1% per 2 levels, at most 20%). |
| Tag Team (Lord of Hatred) | **Enhanced Tag Team** (calc): +1 eagle (at most 6). | **Marked Prey** (curse (30), mode 2): Enemies near the target lose 10% fire resistance (+1% per level, at most 35%) for 4 s. | **Twin Fangs** (calc): +1% damage per 2 Dexterity (at most 60%). |
| Sky and Soil (Lord of Hatred) | **Prime Sky and Soil** (calc): The storm lasts 3 seconds longer. | **Open Heavens** (calc): Lightning falls over a wider area (radius 8). | **Rooted Spirit** (stats): While it lasts: +25% lightning and poison resistance. |

Harness 2026-11-16 (`ModHarness.js`): no problems alone, with `skillModifiers=false` (tables
identical to 0.1.1's), with each other option flipped, and with Skill Modifiers + Skill Tab Layout
after it. Expected warnings (0.2.1: the node-cell and modifier-row-past-511 warnings are gone, the rows are classless): the
variant / mode 3 rows' missiles taking the skill's damage. `modifiers.txt` checked against each
folder's skills.txt: 132 rows each (90 mode 0, 25 mode 2, 17 mode 3), all pointing at the right
skill, modifier and variant rows.

### In-game checklist (skill modifiers)

1. `d2rloader.log`: `skillmodifiers: N classic and M RotW modifier rows` counts this mod's 132 rows
   (plus other mods' rows, e.g. 3 of the Skill Modifiers example).
2. A new Amazon, a few levels: right-click a skill on a page; the picker beside it lists its three
   modifiers with their names and texts.
3. Put 5 points in a skill: its Enhanced modifier turns on by itself (the box at the left lists it as
   on); below 5 (Ctrl+click a point back) it goes off.
4. Alt+click a skill: none -> A -> B -> none; picking one in the right-click picker takes or drops it. Unspent points
   never change.
5. Calc modifiers: tooltips change (Claw Volley's claws, Thrash's stacks in play, Ravager's
   duration, the blows' enhanced damage); Inferno Rush doubles the burn.
6. Hexes and on-hit rows (mode 3): Kindled Claws makes Claw Volley's targets burn, Static Down
   lowers lightning resistance on what Storm Feathers touch; with the modifier off the same hits
   leave nothing. Festering Lash doubles Scourge's vulnerability time.
7. Variants (mode 2): Scorching Rake curses round Rake's target, Tempest Molt's second ring and
   Scattering Gale's sparks are seen on a second client (ClientSend), Knuckle Quake's waves deal
   Crushing Hand's damage; buffs (Blooded Claws, Stonebristle, Predator Trance) show on you.
8. Passive modifiers (Stalking Ambush, Eagle Updraft, Earthbound, Venom Sacs, Endless Hunger) put
   their stats on the character sheet only while chosen.
9. Save, exit, reload: chosen modifiers and points stay. Akara's respec gives back only real
   skill points and clears the modifiers.

## Effects

**Own meshes** (`dev\build_meshes.py`, `hd\vfx\meshes\spb`): every shape is built from numbers
and every albedo painted there (normal and ORM maps beside it, read back with both Granny
readers; previews in `dev\meshes\preview`). The guardians' creatures and objects are shown
straight from their missile definitions (`MESH_LOOKS` in `dev	op.js`, as the stock javelin
shows its javelin; lit, and each missile row carries a light in its guardian's colour):

| Mesh | What | Skills |
|---|---|---|
| `spb_claw` | a spirit paw raking with four hooked talons, ember-hot at the tips | Claw Volley, The Hunter |
| `spb_feather` | a razor flight feather, serrated storm-blue vanes | Storm Feathers, Feather Volley, Razor Wings' hanging feathers, Storm Quills, Tempest Molt, Molting Gale |
| `spb_wings` | a pair of spread razor wings at a storm core | Razor Wings |
| `spb_eagle` | a gliding spirit eagle, hooked beak, fanned tail | The Seeker, Tag Team |
| `spb_fist` | a clenched stone fist, moss and jade veins | Crushing Hand; Hundred Crushing Hands (falling, below) |
| `spb_sting` | a segmented tail curling into a venom-lit sting | Stinger, Scourge, Nimbostratal Strike |
| `spb_centipede` | a spirit centipede: 13 segments, legs, fangs, feelers | Touch of Death, The Devourer (1.3x) |
| `spb_spires` | stone spires bursting from rubble | Force of Nature (with the stone-burst ground look) |
| `spb_quake` | a crescent ridge of upthrust slabs | Concussive Stomp, Knuckle Quake (with the concussion wave) |
| `spb_vortex` | a funnel of three storm ribbons with feathers caught in it | Vortex (in the Frozen Orb's spinning mesh layer) |

Force of Nature's line now has the clients spawn a harmless 30-frame copy of the bone spirit's
explosion (`CltSubMissile1`) to carry the spires: the server's bursts strike for one frame only.
Hundred Crushing Hands drops small stone fists through the falling-debris effect's mesh layer with
an own fall script (0.36 s from high and to one side; spawn size 0.45-0.6), as Cosmic Magic's meteors.

**Own buff overlays:** the guardians' own pieces circle the Amazon on two crossed rings, each with
its own orbit (radius, height, tilt, speed, spin) and trails in its own art and colour. The
Assassin's Blade Shield overlay is only the carrier: its blades, orbit numbers and trails are all
replaced (`ORBIT` in `dev\build_effects.py`; pieces `spb_ov_*` in `build_meshes.py`):
Ravager ember claws, Ferocity and Beat Strike small fast claws, Lightning Dancer storm feathers,
The Protector and Gorilla Barrier slow stone kite shields with a jade rune, Canopy Shelter and
Strength of the Forest leaves circling overhead, Toxic Skin and Counterattack of the Swarm stings
low round the legs, Sacred Hunt claws and feathers in gold. In legacy graphics the Blade Shield
sprite shows.

**Bursts** that showed stock effects now have own looks: ember (The Hunter, Tag Team), storm
(Razor Wings, The Seeker, Storm Quills), venom (The Devourer) and stone rings (Crushing Hand's
landing, Hundred Crushing Hands' impacts) instead of the Necromancer's green bone burst, ice
impacts and a fire burst. Kept from before: claw-torn ground, thunderclap, stone burst, concussion
wave. `dev\build_effects.py` builds all 16 looks (18 particle files) through the toolkit's
`EffectLooks.py`; preview `dev\preview_textures.png`. Still stock and on theme: the Jaguar's
burning ground and fire bursts, the Eagle's lightning sparks, the Centipede's poison clouds,
Payback's curse.

**Icons:** the 60 skills have their own icons in the **Skill Page Icons** mod (briefs in its
`dev\briefs.json`, mod `AmazonSpiritborn`; painted on the toolkit's local SD 3.5, emblem and Dark
Gothic scene per skill, framed in all three themes). Without that mod they borrow the parent
cells' icons.

**Modifier grid:** unused since 0.2.1 (no page nodes); `modart\...spbmgrid.sprite` stays on disk.

## Sounds (option `spiritSounds`)

Thirteen sounds of the pages' own, one per guardian action: claws, jaguar roar, feathers, eagle cry,
thunderspike, vortex, gorilla slam, gorilla roar, stomp, sting, venom, swarm, spirit call
(`SKILL_SOUNDS` in `dev\top.js` says which skill uses which). `dev\build_audio.py` makes them with
the AAMT toolkit's audio stage from the indexed library `D:\assets\audio`, following each reference
clip's licence tier from the index: only AI-allowed tiers (Noise Alchemy / Dark Fantasy Studio,
own) condition Stable Audio 3 in unique mode; licensed "direct" and "restricted" packs never reach
it. A take ships only if its metadata says shippable and its game files pass the toolkit's copy
check; the CLAP listener picks among three seeds. The metadata (references and their tiers) is in
`dev\audio\`.

No audio ships loose: the game files are staged outside the mod
(`%LOCALAPPDATA%\D2RModAssets\audio_stage\AmazonSpiritborn`) and sealed with
`Seal-LocalAudio.ps1 -Map` (signed MTSA2, signer `aamt`, the key the shared plugin is pinned to)
into `dev\sealed\amazonspiritborn.mtsa`, packed with the toolkit's `sealedaudio.dll` (identical in
every mod's package, or D2RMM refuses the install) as `dev\sealed\sealedaudio-amazonspiritborn.zip`.
`sounds.txt` gets a legacy row (`global\sfx\spb\<name>.flac`) redirecting to an HD row
(`hd\global\sfx\spb\<name>_hd.flac`) per sound; `OWN_SOUNDS` lists the sounds that exist, and a
skill whose sound has no usable take keeps its stock sound.

**Credit:** Sound effects created with NOISE ALCHEMY – NOISEALCHEMY.COM (all 13 sounds use
reference-tier clips from Noise Alchemy / Dark Fantasy Studio packs; Spirit Call also an own clip).

## For developers

`mod.js` is built: edit `dev\top.js` (skills, states, strings, looks), `dev\upgrades.js`,
`dev\modifiers.js` or the engine copy `dev\engine.js`, then run `python dev\assemble.py`, which
joins them and keeps this mod's generated blocks. After changing slots or templates, from the
toolkit's `Tools\DiabloII`: `TreePlacement.py --game <game> <mod>`, `StockRows.py --game <game>
<mod>`, then `Test-D2RMod.ps1 -GamePath <game> -Mod <mod>` (and with all page mods, Skill Tab
Layout last). `build_effects.py` writes the AUTHORED block into both `dev\top.js` and `mod.js`.

## Open

- In game: everything. First checks: the six tabs; the energy split of blow aurastats (Vigor mana
  steal on you, debuff on the enemy); Feral Rage stacking outside werewolf form (Thrash, Beat
  Strike); SerpentCharge, MonLeap and Dragon Flight routines on an Amazon (sequence animations
  4, 13, 21); Conviction's aura routine for Toxic Skin; FingerMageSpider's routine 101 from a
  player; catapult lobs and the blizzard centre from a player.
- Effects (0.2.0): the meshes' sizes, heights and facing in flight (built true size, +z forward;
  javelin-style roots); whether the catapult lob carries the fist up its arc; the client-side
  spires along Force of Nature's line; the fist fall timing; the buff orbits (Blade Shield's mesh
  layers drawing models at their own size; which way the pieces face); the missile lights.
- Skill modifiers (0.1.2): the in-game checklist above; above all whether the mode 3 rows reach
  the missiles' hit routines (hexes), the mode 2 routines after the blows (2), Feral Rage stacking
  (120) and the at-target routine (28), `stat('dexterity'/'strength'/'vitality'/'maxhp'/'hitpoints'
  .accr)` in damage calcs, and the right-click picker.
