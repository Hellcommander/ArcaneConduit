# Acid Magic: Soulash 2 -> Diablo II

Source: `D:\games\Steam\steamapps\common\Soulash 2\data\mods\arendeth_acid_magic` 1.6.1
("Acid Magic uses magic created acid to weaken, dissolve, and detonate ... methodical buildup and
armor shredding"): 14 abilities, the Corrosion stacker, 11 passives, 22 amplifiers.

Host: Necromancer, page 74 behind **Poison and Bone**. My choice, not asked: acid is poison damage
in Diablo II, the tab's bonuses and poison gear then apply, and the Soulash school's own cross
links (Hemolysis and Flesh Solvent eat Bleed, Neutralize and Alkali Crash eat Poison) land beside
the Necromancer's poison spells and the Sanguimancy page.

## Rules of the conversion

| Soulash | Diablo II |
|---|---|
| Acid damage | Poison damage that burns out in 12 frames (half a second). A real lingering poison would not add up when cast again; this behaves like a hit and still uses poison resistance, poison mastery and -enemy poison resistance. |
| Magic Power scaling | Skill levels and synergies (two or three per spell). |
| Stamina cost, cooldowns | Mana. Cooldowns only where the Soulash one was long and the effect is big: Vitriol Step 4 s, Total Dissolution 5 s, Fuming Aura 10 s. |
| Corrosion: 10 stacks, 8 turns, per stack physical -2, acid -1, frost -1, nature -1, untyped -2 | The same numbers: 10 stacks, 8 seconds since the last, per stack physical -2%, poison -2%, cold -1%, magic -1%. Counted per enemy by the Weather plugin; the hidden skill `acdcorrosionmark` runs on the enemy at level = its stacks (Weather 0.3.0 graded mark). |
| Vulnerable | `acdvulnmark`: physical and poison resistance down for 3 s, by the level of the skill that hit. |
| "Chance to" passives | Every Nth acid hit on an enemy (a counter per enemy that only fires while the passive is learnt). |
| Consume stacks (amplifiers) | Weather's Harvest (routine 186): Runaway Reaction. |

## Abilities

| Soulash (level) | Page cell | Diablo II |
|---|---|---|
| Acid Dart (1): dart, 1 Corrosion | 1,1 | A bolt, 1 Corrosion. |
| Acid Pool (11): area, 6 puddles, Corrosion | 2,2 | The pour corrodes what the splash catches and scatters 5 puddles (+1 per 10 levels) that burn twice a second. |
| Vitriol Step (13): dash, brief acid resistance | 2,3 | A step to the clicked point (the teleport routine) arriving in a burst of fumes that burns and corrodes. The resistance moved to Alembic Ward and Lab Safety (one routine per skill). |
| Etch (15): line, pierces, Corrosion, vulnerable | 3,1 | A jet through the whole line: 1 Corrosion and Vulnerable on each. |
| Armor Melt (17): vulnerable, corrodes armour | 3,2 | A bolt: Melted (defence and physical resistance down, 6 s) and 2 Corrosion. |
| Alembic Ward (18): acid resistance, cleanse | 3,3 | Self buff: poison resistance, maximum poison resistance, shorter poison. |
| Thermotoxic Spray (21): cone, burn, bleed, frostbite, poison, 3 stacks | 4,1 | A fan of 4-8 piercing jets; each leaves 1 Corrosion, Thermotoxic (slowed, fire and cold resistance down) and Bleeding (life drain). |
| Neutralize (23): removes poison, true damage | 4,3 | "Acid plus base", with the Alkali Crash amplifier folded in: every poisoned enemy near you takes a burst of magic damage. The poison itself is not removed. |
| Volatile Reaction (27): area detonation, Corrosion, vulnerable | 4,2 | A short fuse at the clicked point, then a wide blast: 2 Corrosion (Aqua Regia), Vulnerable, and a burning residue (Residual Pool). |
| Acid Gag (28): silence, Corrosion | 5,1 | The gob bursts into a choking cloud that stuns the target and what presses against it (monsters cannot be silenced otherwise). "+1 damage per stack" is not carried over. |
| Fuming Aura (35): pulses each turn, thorns | 5,2 | A state on you that drops a pulse at your feet every second (Armageddon's mechanism): acid, 1 Corrosion, Melted; plus attacker-takes-damage. |
| Hemolysis (39): consumes Bleed, life back | 5,3 | A bolt that heals you by its damage (missile hit 31), and every Bleeding enemy near you is struck and stops bleeding (Harvest). Magic damage. |
| Total Dissolution (50): heavy hit, 3 Corrosion, vulnerable | 6,1 | A column of vitriol at the clicked point: heavy acid, 3 Corrosion, Vulnerable. |
| Runaway Reaction (amplifier, 47), Volatile Catalyst (30) | 6,2 | The school's "detonate" as a skill: every corroded enemy near you erupts once per 2 stacks (up to 5, fire damage), its Corrosion ends and it is Exposed by 4% per stack lost for 5 s. |
| Fuming Aura Trigger, Cryothermic Catalyst | hidden | The aura's pulse; Catalytic Wake's burst (cold, freezes). |

## Passives (columns 4-6)

| Soulash | Diablo II |
|---|---|
| Chain Reaction: poison spreads on kill | **Cascade Reaction** (the name Chain Reaction is a Chain Magic skill): the OnKill plugin makes a burst on a poisoned enemy that dies: 3 s of poison and 1 Corrosion round it; what dies of that bursts too. |
| Corrosive Primer: 25% chance to apply Corrosion | Every 3rd acid hit on an enemy: 2 more stacks. |
| Lab Safety: heal 10% of acid damage taken, 20% acid resistance | Poison resistance, shorter poison (no heal-by-damage-type in the engine). |
| Catalytic Burst: 30% chance on attack to cast Acid Dart | Every 5th acid hit on an enemy: a ring of 6 darts out of it (they corrode, but do not count towards another ring). |
| Chemical Recycling: 6 stamina per consumed stack | Runaway Reaction returns 2 mana per stack it spends (Weather 0.3.0); also mana after each kill and faster recovery. |
| Corrosive Exposure: enemies resist acid 10% less | -enemy poison resistance. |
| Lingering Corrosion: abilities last 100% longer | Pools, residues, Alembic Ward and Fuming Aura last 8% longer per level. Marks left by missiles cannot read your skills, so Corrosion itself stays at 8 s. |
| Tissue Degradation: damage per Bleed stack | Every 4th acid hit on an enemy: it bleeds (so Hemolysis works without the Spray). |
| Catalytic Wake: 15% chance on hit to cast Catalysis | Every 6th acid hit on an enemy: Cryothermic Catalyst. |
| Acidara Reagent: +12% acid damage, -15% acid resistance | Poison skill damage, -enemy poison resistance. |
| Acid Magic Mastery: +9 all attributes | All attributes +% of your own. |

## Amplifiers (columns 7-9, version 0.2.0)

> 0.4.1 (2026-11-29): the nodes below are no longer on the page; the same options are picked by
> right-clicking Acid Dart on the tree (SkillModifiers 0.8.0+, SkillTab4 0.16.0+).

Soulash sockets amplifiers into single abilities (a few offensive and utility slots each). Here
they are Skill Modifiers nodes: free, three choice groups of Acid Dart's (one node of a group at a
time), and a node works on every acid spell.

| Group | Node (Soulash) | Diablo II |
|---|---|---|
| Reagent | Fuming Mixture (+ Fume Kiss) | Acid hits: poison resistance -15% for 4 s. |
| Reagent | Corrosive Coating | Acid hits leave 1 more Corrosion. |
| Reagent | Lung Burn (+ Sting): burns stamina | Acid hits: attack 20% and move 15% slower for 4 s. |
| Reagent | Acidara's Brand | Acid hits: poison resistance -25% for 10 s; every 3rd hit a Cryothermic Catalyst. |
| Catalyst | Residual Pool | Every 3rd acid hit leaves a burning residue. |
| Catalyst | Unleash Catalysis (+ Weak Unleash): damage per stack | Every 5th acid hit: a burst of magic damage. |
| Catalyst | Catalyst Amp: half the hit into stacks | Every 2nd acid hit leaves 2 more Corrosion. |
| Catalyst | Volatile Catalyst: knockback per stack | Every 10th acid hit: a fire eruption that hurls enemies back. |
| Catalyst | Aqua Regia: +area, +2 Corrosion | The area spells leave 2 more Corrosion. |
| Glassware | Etch Reach: +1 range | Darts, jets and sprays fly further. |
| Glassware | Quick Pour: cast time | Faster cast rate +15%. |
| Glassware | Dilute: -1 stamina | Mana +10%, mana recovery +30% (no cost-reduction stat). |
| Glassware | Neutralizing Salts | Poison resistance +25%, magic resistance +10%. |
| Glassware | Oleum (+ Drip): duration | Pools, residues, ward and aura last 25% longer. |

As skills instead: Runaway Reaction, Alkali Crash (Neutralize), Flesh Solvent (Hemolysis). Not
carried over: Splashback (a mark cannot knock back).

## Still open

- Acid Gag stuns instead of silencing; Neutralize does not remove the poison; Lab Safety has no
  heal from acid damage taken. Each needs its own engine routine (ToggleState 0x3354C0 would do
  for the poison).
- **Own sounds**: still stock. The Soulash mod has 13 sounds (`assets\sfx\*.ogg`) for that pass.
  Icons (0.3.0) and looks (0.4.0, below) are done.
- The Vitriol Laboratory, the Erosion Magus, the Book of Acid Magic (Soulash world content).

## Looks (0.4.0)

One visual language for the school: **glass and what eats through it**. Acid is a glowing
yellow-green liquid, never a gas-cloud flicker; the alchemist's glassware (darts, flasks, jets)
are own coded meshes; reactions burst into glass shards and salt crystals; the ground keeps
bubbling puddles. Fire only where the Soulash school has it (Runaway Reaction, Volatile Catalyst),
blood red only on Hemolysis, white salt only on Neutralize.

Why: the stand-ins of 0.1-0.3 were wrong in HD. `acidspray` (Etch) and `chillblood` (Hemolysis)
have no HD particles at all (nothing drawn), five missiles shared the same `poison_sparks`
flicker, and Acid Dart flew as the Poison Nova's ribbon.

Drawn ramps: **acid** (black-green, green, yellow-green, pale lime), **thermo** (green into
orange: Thermotoxic Spray), **hemo** (black-red, red, acid green at the hot end), **salt** (blue
grey to white), **cryo** (teal to ice white: Cryothermic Catalyst), **runaway** (green core into
orange fire).

| Missile | Skill | Look |
|---|---|---|
| `acddart`, `acdburstdart` | Acid Dart, Catalytic Burst | own mesh **acd_dart**: a glass needle with a bulb of glowing acid, shown straight from the definition (as the javelin); the Poison Nova bolt's trail in the acid ramp behind it |
| `acdetch` | Etch | own mesh **acd_etch**: a twisted three-bladed corkscrew of acid; the same trail, yellower |
| `acdspray` | Thermotoxic Spray | own mesh **acd_spraydrop**: a cluster of hot droplets; Andariel's spray in the thermo ramp |
| `acdgag` | Acid Gag | own mesh **acd_gob**: a lumpy tar-green gob with bubbles; the sand maggot spit's slime trail (its own goo meshes hidden) |
| `acdgagburst` | Acid Gag | the poison smoke puff, doubled, in own drawn fumes (choking cloud) |
| `acdmelt` | Armor Melt | own mesh **acd_meltglob**: a slag glob with metal flakes and an orange-hot rim; the spit trail in the thermo ramp |
| `acdhemobolt` | Hemolysis | own mesh **acd_hemoglob**: a dark red globule with acid-green veins; the spit trail in the hemo ramp |
| `acdpoolseed` | Acid Pool | the flask bursting: the ice break's flung chunks become own **acd_glass_a/b/c** (glass shards), its glows in the acid ramp; the goo splash in acid |
| `acdpuddle` | Acid Pool | own drawn bubbling-acid decal (spider goo decal) and own mesh **acd_bubbles** (domes of acid standing on the puddle) |
| `acdresidue` | Volatile Reaction, Residual Pool | own drawn dark sludge decal, smaller bubbles |
| `acdpuddletick` | puddle / residue burn | a small fume puff in the acid ramp |
| `acdreactioncore` | Volatile Reaction fuse | own mesh **acd_flask**: a round-bottom flask of bubbling reagent standing on the spot; a fizz above it |
| `acdreactionblast` | Volatile Reaction | the potion explosion in the acid ramp and the flask's glass shards |
| `acddissolution` | Total Dissolution | own mesh **acd_crown**: a crown splash of vitriol at the spot (as a drop into milk), and the potion explosion's plume and ground mesh in the acid ramp |
| `acdstepfume` | Vitriol Step | the crown, smaller, and the Poison Nova burst in the acid ramp |
| `acdfumepulse` | Fuming Aura | the Poison Nova burst in own drawn fumes, flat and wide |
| `acdrunawayblast`, `acdvolatileblast` | Runaway Reaction, Volatile Catalyst | the potion explosion in the runaway ramp (green core, orange fire) |
| `acdsaltburst` | Neutralize | the ice break's chunks become own **acd_salt_a/b/c** (white cubic salt crystals: acid plus base), its glows in the salt ramp |
| `acdhemoburst` | Hemolysis | Blood Boil with its flames in the hemo ramp |
| `acdcatalyst` | Cryothermic Catalyst | Frost Nova in the cryo ramp with own drawn frost-etch art |
| `acdchainburst` | Cascade Reaction | the goo splash, large, and a fume puff, in the acid ramp |
| `acdunleashblast` | Unleash Catalysis | Teeth's burst in the acid ramp (a catalytic flash) |

States (new overlays, a copy of a stock overlay's row with an HD definition that draws the own look):

| State | Overlay | Look |
|---|---|---|
| Corrosion (`acdcorroded`) | `acdcorrosion` (from `rabiesplague`) | the plague dome in own drawn corrosion pits, acid ramp: the enemy's surface eaten through |
| Melted (`acdmelted`) | `acdmelting` (from `curselowerresist`) | the lower-resist pulse in the thermo ramp |
| Bleeding (`acdbleeding`) | `acdhemorrhage` (from `poisonhit`) | the poison hit's spores and smoke in the hemo ramp |
| Alembic Ward (`acdward`) | `acdalembic` (from `shrine_armor`) | the armour shrine's shell in pale glass green with own drawn glass caustics |
| Fuming Aura (`acdfuming`) | `acdfumes` (from `cloaked`) | the cloak's smoke in own drawn fumes, acid green |

Engine notes: the meshes reach the game only through the AssetMerge plugin's model rows (as Cosmic
Magic's); a model shown from the definition needs no particle file. Nothing here is seen in game yet.
