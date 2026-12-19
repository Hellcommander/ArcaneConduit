# Paladin: Oaths (D2RMM mod)

Diablo IV's Paladin (https://diablo4.wiki.fextralife.com/Paladin_Skills) as inspiration for the
Diablo II Paladin: one new skill page per Oath, two season pages, and five upgrades of stock skills.
Version 0.4.0, 2026-11-29 (0.2.0: drawn effects; 0.4.0: own meshes and orbit overlays; 0.2.1: works below Reimagined; 0.2.2: skill modifiers; 0.3.0: more drawn looks, own state overlays, own sealed sounds, own icons). **Checked without the game only (toolkit harness); nothing has been seen
in game.**

## 0.4.0 (2026-11-29): own meshes and effects

Every projectile, strike, ground mark and nova piece now shows one of the mod's own 3D meshes
(24 coded in `dev\build_meshes.py`: shape, painted albedo, normal and ORM maps; no stock geometry or
texture), and the four state overlays are the mod's own pieces circling the unit on their own
orbits. The recoloured stock effects (holy bolt, bone spear, lightning strike, nova, frost nova,
sanctuary, unholy bolt, plague cloud, the stock aura overlays) are gone. Needs the AssetMerge
plugin. Harness-clean alone, with both season pages off and with the modifiers; not seen in game.

## 0.3.3 (2026-11-29): modifiers by right-click

The modifier nodes are gone from the pages: right-click a skill on the tree to pick its modifiers
(needs SkillModifiers 0.8.0+ and SkillTab4 0.16.0+; Alt+click still switches). Every modifier and
what it does is unchanged; the 126 modifier rows (same names) are now classless hidden rows with no
page cell, and the scrolled-window `pdomgrid` picture is no longer used. Harness-clean, not seen in
game.

## 0.3.2 (2026-11-26): casts show again

Divine Lance, Purify and Gift of Valor (and their `pdom ... hit` modifier rows) were copied from Teeth and kept its client start routine (`cltstfunc 19`, the
Necromancer bone cast) while this mod clears `cltmissilec` (no stock bone flash). Routine 19
launches that missile, so the client asserts `nMissile >= 0` (`D2Client\src\Skills\SkillsNec.cpp:164`)
and skips the cast's client side: no visible missiles (seen in game on Void Magic's Corrosive
Pulse, 2026-11-26). mod.js now drops routine 19 from the rows it writes or changes that have no
`cltmissilec`, right before skills.txt is written; other mods' rows are left alone. Data only;
harness-clean, not seen in game.

## 0.3.1 (2026-11-20): OnHit rules

The game image shows that missile server hit functions 11 and 23 always answer "stop, no damage"
and 17 answers "no damage" for monsters, so this mod's missiles on them dealt no damage where they
struck, and the ones meant to pass through enemies stopped at the first. The mod now writes rules
for the **OnHit** D2RLoader plugin (`<game>\mods\OnHit`, 0.2.0+; `d2rloader\onhit\hits.txt`):
11 missiles, 11 deal their damage again, 9 fly on through enemies: `pdoadfrostnova` (damage + pass), `pdobdholybolt` (damage + pass), `pdodlfistoftheheavensbolt` (damage), `pdocsholybolt` (damage + pass), `pdopuholybolt` (damage), `pdoshhandofgod` (damage + pass), `pdohffistoftheheavensbolt` (damage + pass), `pdorlfistoftheheavensbolt` (damage + pass), `pdosfnova` (damage + pass), `pdogvjavelin` (damage + pass), `pdomtunholyboltb` (damage + pass).
The row's own hit function still runs first (marks, curses, sub-missiles as before). A rule is only
written where the row has hit 11/17/23 in that install and no other mod covers it. Without the plugin
nothing changes; option `onHit` (default on) leaves the rules out. Not seen in game.

## 0.2.1 (2026-11-16): converted total conversions

Reimagined already has a skill named Starfall. When skills.txt already holds a skill of one of
this mod's names, the mod's skill gets the key `<name> PDO` (synergy calcs follow); the name shown
in game is unchanged, and the install log says which skill was renamed. Stock tables: no change.
Harness 2026-11-16: no throw alone, below Reimagined and below Rebirth.

## Needs

- SkillTab4 0.7.0+ (pages 48-53; 0.8.0+ with Skill Tab Layout)
- PaladinOaths plugin 0.1.1 (`<game>\mods\PaladinOaths`, routines 182 Sequence and 183 Judge). 0.1.0 never loaded
  in game: Alchemy hooks CreateMissile and loads first, so its byte check failed; 0.1.1 calls through such hooks
- Bloodmoon plugin 0.1.0 (routine 180 Chain, for Blessed Shield)
- AssetMerge plugin (0.4.0: lists the mod's own meshes in the game's model index; without it the
  meshes are not drawn)
- SkillLimits (skill rows past 511 for +skills on items), as for the other page mods
- Option `skillModifiers` (on by default): the SkillModifiers plugin 0.8.0+ and SkillTab4 0.16.0+
  (right-click a skill on the tree to pick its modifiers); the SkillModifiers D2RMM mod (0.1.1) is not needed for this mod's rows
- A new Paladin (new skills on an old character are fine, but use a new one for a clean test)

## Pages

Holy damage is the engine's magic damage. **Judgement** (`pdojudged`): enemies lose magic
resistance; Purify, Holy Light Aura, Final Justice and Gift of Justice put it on, Condemn and Fury of
Heaven make every Judged enemy near you burst. **Arbiter form** (`pdoarbiter`, `pdoarbiterult`):
Falling Star and Starfall give it for 4 s (+ Oath of the Disciple), Arbiter of Justice for long;
Reach of the Law, Seraphic Flight, Seraphic Mercy and Wings of Judgement work only in it.

| Page | Behind | Skills (level) |
|---|---|---|
| 48 Zealot | Combat Skills | Clash (1), Zealous Heart (1, passive), Advance (6), Brandish (12), Divine Lance (12), Rite of Vengeance (18), Cull the Wicked (18, passive), Cross Strike (24), Oath of the Zealot (24, mastery), Zenith (30) |
| 49 Judicator | Offensive Auras | Purify (1), Holy Light Aura (6, aura), Righteousness (6, passive), Condemn (12), Spear of the Heavens (18), Consecration (18), Fury of Heaven (24), Oath of the Judicator (24, mastery), Rite of Submission (30, aura), Final Justice (30) |
| 50 Juggernaut | Defensive Auras | Shield Bash (1), Stay Resolute (1, passive), Blessed Shield (6), Aegis (6), Shield Charge (12), Bastion (12, passive), Rally (18), Oath of the Juggernaut (24, mastery), Rampart of Thorns (30, aura), Fortress (30) |
| 51 Disciple | Combat Skills | Seraphic Blade (1), Sacred Wings (1, passive), Falling Star (6), Reach of the Law (12), Seraphic Flight (12), Seraphic Mercy (18), Starfall (18), Oath of the Disciple (24, mastery), Wings of Judgement (24), Arbiter of Justice (30) |
| 52 Divine Gifts (season option) | Offensive Auras | Season of Divine Intervention: Gift of Valor (Imperius), Gift of Hope (Auriel), Gift of Fate (Itherael, passive), Sanctified Arms (passive), Gift of Justice (Tyrael), Corrupted Essence (passive), Gift of Wisdom (Malthael), Divine Favor (mastery), Wings of the Council, Divine Intervention |
| 53 Caged Hearts (season option) | Defensive Auras | Season of the Malignant: Malignant Strike, Brutal Heart, Cage of Malice, Devious Heart, Malignant Tendrils, Vicious Heart, Purge the Malignant (bursts Caged enemies), Heart of the Malignant (mastery), Wrathful Heart, Ensnaring Heart |

Each skill takes the cell, level, prerequisites and icon of the stock skill in the same place on the
parent tab. Each mastery passive adds 8% damage per level to its page's damaging skills (synergy).

Which engine pieces each skill uses is in the comment above it in `mod.js`. Pieces used: weapon
blow 32+2 (Faith steal on you with do 2's aurastate), Feral Rage's stacks 56/120 (Resolve), fan 8,
Bone Spear's casting, routine 28 at the target, nova 22, self buff 18, party blessing 68, auras 65
and 66 (66 with damage AND a mark, which no stock aura does), curse 30 without a curse state, timed
area 124, siege stomp 134, missile hits 1, 5, 23, 29, 31 and movement 6; plugin sequences of them
(182) and Judge (183).

## Options

`seasonDivine`, `seasonMalignant` (season pages), `faith` (Vengeance steals mana), `riteOfThorns`
(Defiance returns damage), `fervor` (Fanaticism grants deadly strike), `riteOfMercy` (Prayer reduces
damage), `ricochetingBolt` (Holy Bolt passes through), `skillModifiers` (Diablo IV skill modifiers, below), `plusSkillScaling`, `testMode` (all skills at
level 1, no prerequisites). The stock upgrades change the skill rows only; their tooltips do not
show the new line yet.

## Skill modifiers (0.2.2, option `skillModifiers`)

Diablo IV's skill upgrades, through the **SkillModifiers** plugin (0.8.0+). Each of the 42 active
skills on the pages (passives get none; 30 with both season pages off) has:
- an automatic **Enhanced** modifier (**Prime** on the four Oath capstones Zenith, Final Justice,
  Fortress and Arbiter of Justice), on while the skill has **5 hard points**;
- a **choice** between two modifiers (group 1, one at a time, from the first point).

Modifiers are free: they cost no skill points, you switch them any time (right-click the skill on
the tree to pick, or Alt+click it), and they never count as skills for +skills or SkillTab4's +skill scaling. Each one
is a classless hidden skill (`pdom <key> e/a/b`, maxlvl 1, no page cell); the plugin's picker
beside the skill lists them (name and text from modifiers.txt).
126 rows (90 with both season pages off) are appended to
`global\excel[\base]\d2rloader\skillmodifiers\modifiers.txt` with that folder's skills.txt row
numbers, as other mods' rows are.

**No node cells** (0.3.3): nothing of the modifiers is on the pages; the old `modart\` grid picture
is no longer copied.

How each modifier changes its skill (comment above `MOD_SETS` in mod.js; M =
`skill('pdom <key> <id>'.blvl)`, 1 while the modifier is on):
- **calc**: the skill's own calcs read M: damage (`EDmgSymPerCalc`, `DmgSymPerCalc`, melee
  `calc1`), counts, missile speed (`calc1`/`cltcalc1` velocity adder of the nova routine),
  radius, duration, and the stats of its buff, blessing, aura or curse. Some scale with an
  attribute (`stat('strength'.accr)` etc.).
- **stats**: stats added to the skill's buff, blessing (68), aura (65/66, also `passivestats`),
  curse or struck-enemy state, worth 0 while M is 0.
- **mark** (Blade of Reckoning): Seraphic Blade's blow gets a target state (`pdomswreckon`) that
  lasts 1 frame and is worth 0 while M is 0.
- **hex, mode 3**: the skill's own missile copy runs the curse routine where it strikes (hit 23 ->
  30). That routine runs with the missile as the unit, so M is always 0 in it: the base row gets a
  harmless 1-frame state (`pdomhexnone`), and each hex modifier is a mode 3 row
  (`pdom <key> <id> hit`, a copy of the base row with its own state and plain stats) that the
  plugin uses instead of the skill for the missile's routines while the modifier is on. Spears of
  Judgement and Fury of Judgement put the page's own Judgement (`pdojudged`) on.
- **on-hit, mode 3**: Purify and Malignant Tendrils already debuff through hit 23; their on-hit
  choices are mode 3 rows (copies of the base row, so Judgement / the Cage stay) with the change.
- **variant, mode 2**: a hidden routine row (`pdom <key> <id> do`) runs after the skill's own: a buff
  on you (18), a curse at the target (30) or a fan (8) / ring (22) of missiles that deal the skill's
  damage (`ClientSend` set so clients see them). Only skills with a stock server routine get one;
  the thrown skills (Divine Lance, Purify, Gift of Valor), melee blows and the plugin routines (182
  Sequence, 183 Judge, 180 Chain: whether the SkillModifiers stub wraps them depends on the load
  order) do not. Enhanced is never mode 2/3: the plugin runs one variant and the first mode 3 row
  per skill.

| Skill | Enhanced (5 points) | Choice A | Choice B |
|---|---|---|---|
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
| Seraphic Flight | **Enhanced Seraphic Flight**: +30% damage. | **Stormbound Plumes** (hex, mode 3): Enemies the storm strikes move and attack 25% slower for 2 s. | **Gale of Feathers** (calc): The storm of feathers spreads 50% farther. |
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

### In-game checklist (skill modifiers, nothing seen yet)

1. D2RMM: enable the SkillModifiers plugin (0.8.0+) and SkillTab4 0.16.0+; tick this mod, keep Skill
   Tab Layout last, install. `d2rloader.log`: `skillmodifiers: N classic and M RotW modifier rows`
   with 126 rows from this mod (90 with both season pages off).
2. New Paladin: right-click every active skill on the Oath pages: the picker lists its three
   modifiers with their texts.
3. Put Clash at 5 points: Enhanced Clash turns on by itself. Ctrl+click it to 4: it goes out.
   Unspent points never change while modifiers switch.
4. Alt+click a skill to cycle none / A / B; the right-click picker takes or drops one; the overlay box lists
   them.
5. Calc changes: Shackling Clash holds 4 s, Enhanced Holy Light Aura +2 radius, Unbreakable Resolve
   6+ stacks, Sweeping Advance / Gale of Feathers reach farther, Steadfast Rally doubles its damage
   reduction; damage tooltips rise 30% with Enhanced.
6. Hexes read the modifier through mode 3: Spears of Judgement on, enemies the spears pierce show
   the Judgement look and Condemn bursts them; off, nothing visible happens (1-frame
   `pdomhexnone`). Searing Verdict: Judged enemies lose life. Grasping Tendrils: the Cage lasts 9 s.
7. Variants seen on the client: Volley of the Heavens (3 spears), Halo of Feathers (ring of
   feathers), Zealous Flourish (attack speed buff), Penitent Cross, Aegis of Dread, Dread of the
   Arbiter (curses), Wings of Verdict (Judgement), Ensnaring Grasp (Cage). In a TCP/IP game too.
8. Save, exit, reload: points and modifiers stay. Akara respec: points back = hard points of real
   skills only; modifiers are dropped with their skills.
## Files written

`global\excel` and `global\excel\base`: skills, skilldesc, missiles, states (new rows, own names
`pdo...`), the plugins' `d2rloader\paladinoaths\rules.txt` and `d2rloader\bloodmoon\rules.txt`
(appended), `d2rloader\skilltab4\plusskills.txt` (option), `d2rloader\skillmodifiers\modifiers.txt`
(appended, option `skillModifiers`). `hd\missiles\missiles.json` (each copied
missile shows the stock look it was copied from), `local\lng\strings\skills.json`,
`global\ui\layouts\skillstreepanelhd.json` (Tab48-Tab53).

## Rebuild after changes

```
python "D:\games\Ai assisted toolkit\Tools\DiabloII\TreePlacement.py" --game "<game>" "<this folder>"
python "D:\games\Ai assisted toolkit\Tools\DiabloII\StockRows.py" --game "<game>" "<this folder>"
"D:\games\Ai assisted toolkit\Tools\DiabloII\Test-D2RMod.ps1" -GamePath "<game>" -Mod "<this folder>" -KeepGoing
```

Skill modifiers (0.2.2), harness 2026-11-16: no problems alone (773 warnings: node cells past 6 x 3,
frameless cells, rows past 511, missiles of the mode 3 hit copies), with every option flipped once,
and followed by the SkillModifiers mod and SkillTabLayout; modifiers.txt rows checked against the
written skills.txt in both folders. StockRows.py: up to date (no new templates).

Earlier harness on 2026-11-16: no problems alone (also with the seasons off, test mode on and every upgrade
off) and with all 17 skill-page mods + SkillTabLayout. Known warnings: the Judicator/Juggernaut
labels sit on the skill counter's line in the Large Font layout (as Barbarian: Berserker's), and
skill rows past 511 need SkillLimits.

## In-game checklist (nothing seen yet)

1. `d2rloader\logs\paladinoaths.log` says routines 182/183 installed and lists the rules.
2. The six tabs show for a Paladin only; tooltips read right.
3. Falling Star: you teleport, starlight bursts, Arbiter form shows (fanaticism look); Reach of the
   Law becomes castable. Advance and Shield Charge teleport too.
4. Purify / Holy Light Aura put Judgement on (conviction look); Condemn bursts them (log line
   `judge: ... N of M marked enemies`).
5. Blessed Shield needs a shield and leaps (bloodmoon.log `chain:`).
6. Shield Bash stacks Resolve; Consecration heals you from the ground's damage.
7. Season pages appear only with their options on.

## Own meshes and effects (0.4.0)

`python dev\build_meshes.py [name ...]` builds the meshes (helpers after BarbarianBerserker's):
`hd\vfx\meshes\pdo\<name>_lod0.model` with albedo / normal / ORM textures, each read back with both
Granny readers; stills in `dev\meshes\preview\`, `dev\meshes\built.json`, and the rows in
`model_index.json`. Then `python AssetMerge.py models --mod <this folder>` (toolkit) rewrites the
`<assetmerge:models>` block in mod.js. `MESH_LOOKS` in mod.js shows each mesh straight from its
missile's definition (a model on the javelin's root, true size, +z along the flight, lit; the
missile row gets a light of its colour):

| Mesh | What it is | Used by |
|---|---|---|
| pdo_crescent | a crescent of holy steel, white-gold edge, gold spine | Brandish; Advance (small, the sweep's pieces) |
| pdo_crossarc | two crescents crossed in an X, a gold boss | Cross Strike |
| pdo_lance | a lance of light: leaf blade, crossguard, banded shaft | Divine Lance |
| pdo_starshard | a four-pointed star with short rays between | Divine Lance's stars, Falling Star, Starfall, Final Justice |
| pdo_sigil | a sun sigil: ring, cross, twelve rays | Purify, Fury of Heaven's bolts |
| pdo_sword | a great sword driven point-down into the ground | Condemn, Fury of Heaven, Gift of Justice, Divine Intervention |
| pdo_spear | a 9-tall spear point-down, blade wings at the socket | Spear of the Heavens, Wings of Judgement |
| pdo_hallow | a ring of flagstones round an inlaid gold cross | Consecration |
| pdo_shield | a heater shield with a raised gold cross, tipped back | Blessed Shield |
| pdo_tower | a tower shield of coursed stone with a gold cross | Fortress' rampart pieces |
| pdo_greatblade | a broadsword flying point-first | Zenith |
| pdo_feather | a gilded feather blade | Reach of the Law, Seraphic Flight |
| pdo_valor | a golden spear with a flame-shaped blade, short wings | Gift of Valor |
| pdo_spearrow | three spear points breaking out of the ground | Gift of Valor's trail (over the gold fire) |
| pdo_tendril | a thorned violet tendril with a barbed head | Malignant Tendrils |
| pdo_cagedheart | a malignant heart in a cage of gold bars | Ensnaring Heart |
| pdo_brokencage | the cage burst open round a pale core | Purge the Malignant |
| pdo_ritering | eight stelae with glowing crosses in a ring | Rite of Vengeance, Rally, Gift of Hope, Seraphic Mercy |
| pdo_stompring | flagstones flipped up round a dent | Shield Charge's stomp |
| pdo_thornring | thorned bramble arcs heaved out of the ground | Wrathful Heart's stomp |

`python dev\build_effects.py` builds what is left as effects (`effect_art\`, `effect_recipes\`,
`hd\vfx\textures\pdo\`, `hd\vfx\particles\pdo\`, the AUTHORED block in mod.js; stale files removed):

| Look | Built on | Used for |
|---|---|---|
| smite / purgeburst | Bone Spirit's burst, the drawn hallowed ring / purifying light | under the swords and spears / under the burst cage |
| rite / mercy / holystomp / wrathstomp | the shout shock wave with drawn runes, shields, thorns | under the stelae and the stomp rings |
| valorfire | ground fire, gold flame ramp | under Gift of Valor's spear points |
| arbiter / judged / caged / resolve | the Assassin's Blade Shield overlay as the orbit carrier only (ORBIT) | state overlays `pdoarbiterfx` (Arbiter form), `pdojudgedfx` (Judged), `pdocagedfx` (Caged), `pdoresolvefx` (Stay Resolute) |

ORBIT puts the mod's own pieces (`pdo_ov_feather`, `pdo_ov_sigil`, `pdo_ov_bar`, `pdo_ov_shield`)
on Blade Shield's two mesh layers, sets each overlay's own radius, height, tilt, turn and spin
numbers, and gives the two trails the mod's drawn art and colour; nothing of the blades is left.
The overlay rows are copies of `bladeshield` (Character assassin, so the HD files are
`hd\overlays\assassin\<name>.json`); in legacy graphics the Blade Shield sprite still shows. A state
shows the old stock overlay (Fanaticism, Conviction, Iron Maiden, Defiance) where its own could not
be added.

Earlier (0.2.0-0.3.3) these skills showed recoloured stock effects with drawn textures; the drawing
functions are still in `build_effects.py` (only the art the looks above use is written).

## Own sounds (0.3.0, option `ownSounds`)

19 sounds made for this mod by `dev\build_audio.py`, the toolkit's asset production pattern for
sealed mod audio (AssassinKnifeArts' script is the template):
1. The audio agent finds library clips for each sound in the indexed library `D:\assets\audio`.
   The index gives each clip its rule (licence tier, AI allowed or not); only the own, reference
   and direct tiers are used, never the restricted Ovani tier. Every clip used, with its tier and
   AI rule, is listed per sound in `dev\audio\AUDIO_MANIFEST.json`.
2. `audio_rebuild` remakes each sound by plain DSP (pitch, layers, all-pass scramble, EQ, loudness
   shape) until it is under 22% similarity to every clip it used; the listener scores only the
   renders. Nothing is generated by a model.
3. The game files are staged outside the mod (`%LOCALAPPDATA%\D2RModAssets\audio_stage\PaladinOaths`)
   and the toolkit's copy check runs over all of them against the whole library (it caught three,
   which were remade from other clips).
4. `Seal-LocalAudio.ps1` seals the 38 files (legacy mono + HD stereo) into
   `dev\sealed\paladinoaths.mtsa` (MTSA2, encrypted, signed with the shared `aamt` key, verified)
   and packs `dev\sealed\sealedaudio-paladinoaths.zip`: the SealedAudio plugin and the archive. Its
   `sealedaudio.dll` is byte-identical to the other sealed mods' packages (sha256 632719ca...), as
   D2RMM requires. No loose audio and no key is in the mod.

Install: with D2RMM closed, drop `dev\sealed\sealedaudio-paladinoaths.zip` into D2RMM's
`d2rloader\` folder and let D2RMM import it. The rows (`sounds.txt`, a copy of
`paladin_holybolt_cast` / `_hd` each) name `pdo\<name>.flac` and `pdo\<name>_hd.flac` as if loose;
the plugin serves them. Without the package turn `ownSounds` off, or the skills that use them are
silent. Rebuild: `python dev\build_audio.py [names] [--all] [--seal-only]`.

**Credit:** Sound effects created with NOISE ALCHEMY – NOISEALCHEMY.COM (all 19 sounds use
reference-tier clips from Noise Alchemy / Dark Fantasy Studio packs).

| Sound | Skills |
|---|---|
| pdo_holy_slash | Clash, Brandish, Cross Strike, Seraphic Blade |
| pdo_dash | Advance, Seraphic Flight |
| pdo_lance | Divine Lance, Gift of Valor |
| pdo_zenith | Zenith |
| pdo_rite | Rite of Vengeance, Rally, Gift of Hope, Seraphic Mercy, Gift of Wisdom |
| pdo_purify | Purify, Reach of the Law |
| pdo_condemn | Condemn, Fury of Heaven, Purge the Malignant |
| pdo_heaven_spears | Spear of the Heavens, Wings of Judgement |
| pdo_consecrate | Consecration |
| pdo_final_justice | Final Justice, Gift of Justice |
| pdo_shield_bash / _throw / _charge | Shield Bash / Blessed Shield / Shield Charge |
| pdo_aegis | Aegis, Fortress |
| pdo_falling_star | Falling Star, Starfall |
| pdo_arbiter | Arbiter of Justice, Wings of the Council |
| pdo_divine | Divine Intervention |
| pdo_malignant | Malignant Strike, Malignant Tendrils, Cage of Malice |
| pdo_heart_wrath | Wrathful Heart, Ensnaring Heart |

## Icons (0.3.0)

The 60 skills have their own icons through the SkillPageIcons mod (briefs in its
`dev\briefs.json`, class `pal`; painted with the toolkit's local SD 3.5, built into its three atlas
themes; built 2026-11-19, 60 of 60 skills get their icon in the harness). Stay Resolute's emblem was
repainted at seed offset 1000 (the first came out on white and vanished in the cut-out). Install
SkillPageIcons below this mod.

## Not done yet

- Skill modifiers: the in-game checklist above (mode 3 hexes, variants on 182/183/180 skills left
  out, attribute-scaled calcs such as `stat('armorclass'.accr)`, the scrolled grid picture).
  Nodes use the skill's icon, not their own.
