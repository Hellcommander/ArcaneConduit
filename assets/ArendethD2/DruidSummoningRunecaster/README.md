# Druid: Runecasting

Version 0.4.2 (2026-11-29): the Rune Wolf and Rune Spirit play differently (own skills, stats, behaviour
and voices, see "The creatures"). 0.4.1: they have bodies of their own. 0.4.0 (same day): own meshes, bodies, item pictures and effect looks for everything, and
the pieces 0.3.0 left out (Gateway Rune, the World Rune's pull and random waves, the timer trigger,
Empower at the cursor, item descriptions). 0.3.0 (2026-11-19) was the rebuild from the user's design,
after the Runecaster of Dungeons of Dredmor. The earlier standing-stones page (0.1-0.2) did not follow it and is shelved in
`dev\v0.2-standing-stones`.

## How it plays

1. **Skills make runes.** The five Draw skills (Apprentice, Utility, Natural, Geometric, Master
   Runes) each put random rune items of their tier in your inventory. They are not spells.
2. **Runes are thrown weapons.** A rune stone stacks (50) and is thrown like a throwing potion.
   Where it lands it sticks in the ground, **dormant**.
3. **Only a skill arms it.** Empower Rune pours mana into the dormant rune at your cursor and wakes
   it at the skill's level. Cast it at an armed rune to feed it: +15% power per cast.
4. **An armed rune goes off** on the design's three triggers: a monster steps into it, its timer runs
   out (30 seconds after arming), or another rune sets it off (Catalyst, Chain, Cataclysm). Modifier
   runes and Gateways have no timer. A dormant rune nobody arms crumbles after 2 minutes.
5. **Runes work together.** What a rune does depends on the runes within about 9 yards of it.

Page 27, behind the Druid's Summoning tab ("+X to Summoning Skills" raises it).

## Skills

| Skill | Cell | Lvl | What it does |
|---|---|---|---|
| Apprentice Runes | 1,2 | 1 | Draws 1 tier-1 rune (+1 per 5 levels). |
| Empower Rune | 1,3 | 1 | Arms the dormant rune nearest your cursor (within 8 yards of it) at this skill's level; feeds an armed one. |
| Runic Knowledge | 2,1 | 6 | Passive: runes in the ground at once 4 + level/2 (up to 14); mana regeneration. |
| Utility Runes | 2,2 | 6 | Draws tier-2 runes. |
| Natural Runes | 3,3 | 12 | Draws tier-3 runes. |
| Runic Precision | 4,1 | 18 | Passive: attack (throw) speed and attack rating. |
| Geometric Runes | 4,2 | 18 | Draws tier-4 runes. |
| Mana Infusion | 5,3 | 24 | Passive: rune power +1% per 5 maximum mana (full at level 20); +2% maximum mana per level. |
| Runic Resonance | 6,1 | 30 | Passive: +0.7% power per level for each rune in reach of the one going off; mana after kills. |
| Master Runes | 6,2 | 30 | Draws tier-5 runes. |

## Runes

| Tier | Rune | Tags | When it goes off |
|---|---|---|---|
| 1 | Rune of Embers | Fire | A ring of fire bolts |
| 1 | Rune of Frost | Cold | A chilling burst |
| 1 | Rune of Sparks | Lightning | A lightning nova |
| 1 | Rune of Venom | Poison | A ring of poison |
| 1 | Rune of Stone | Earth | Stone shards that knock back |
| 2 | Rune of Warding | Control | Wards you: attackers take damage, more defense |
| 2 | Rune of Binding | Control | Roots enemies |
| 2 | Rune of Silence | Control | Blinds enemies (no shots, no spells) |
| 2 | Rune of Fear | Control | Enemies flee |
| 2 | Rune of Weakness | Control | Enemies deal less damage, lose defense |
| 2 | Amplify Rune | modifier | Runes near it go off 50% stronger |
| 3 | Thorn Rune | Nature, Earth | Thorn spikes |
| 3 | Vine Rune | Nature, Control | Entangles and poisons |
| 3 | Storm Rune | Lightning | Lightning at up to 3 enemies |
| 3 | Wolf Rune | Spirit, Nature | 2 spirit wolves |
| 3 | Oak Rune | Nature | Life, regeneration and defense for you |
| 3 | Spirit Rune | Spirit | A rune spirit |
| 3 | Echo Rune | modifier | Runes near it go off twice |
| 3 | Reach Rune | modifier | Runes near it reach twice as far |
| 4 | Chain Rune | Arcane | Arcs to every rune near it and sets them off |
| 4 | Pulse Rune | Arcane | 6 waves |
| 4 | Mirror Rune | modifier | Copies what runes near it do, at half power |
| 4 | Resonance Rune | modifier | +10% power per rune near |
| 4 | Warp Rune | Arcane | A burst of force that throws enemies back |
| 4 | Catalyst Rune | modifier | Sets off every armed rune near it |
| 5 | Rune of Cataclysm | Fire | A great ring of fire; every armed rune near it goes off |
| 5 | Rune of Awakening | Spirit | The runes near it rise as rune spirits |
| 4 | Gateway Rune | Arcane | Two armed Gateways link: step on one to come out of the other. Set off, it sends the enemies around it through |
| 5 | World Rune | Nature, Arcane | Ritual circle of 5 waves: each pulls enemies in, strikes, and calls a random effect of a rune in reach (else of a random tier 1-3 rune); runes near it reach and hit twice as hard |
| Cube | Rune Word: World Tree | | Life for you, roots for them, 2 wolves |
| Cube | Rune Word: Volcanic Fury | | A storm of fire |
| Cube | Rune Word: Fae Gateway | | 3 rune spirits and a burst of force |

A modifier rune must be armed to count.

## Combinations

| Kind | Needs | Result |
|---|---|---|
| Tags | Fire + Lightning | Firestorm: a slow ring of fire |
| Tags | Cold + Lightning | Blizzard: ice bolts at 6 enemies |
| Tags | Poison + Fire | Corrosive Explosion |
| Tags | Earth + Lightning | Magnetized Earth: lightning at 5 enemies, and they are pulled in |
| Tags | Spirit + Nature | Greater Spirit: 2 rune spirits |
| Count | 3 different elements in reach | Elemental Nexus: beams to every rune, +20% |
| Order | Fire, then Cold, then Lightning placed | Elemental Cascade, +50% |
| Order | Lightning, then Fire, then Cold placed | Thermal Shock, +75% |
| Shape | 3 runes in an even triangle | Beams between them, +25% |
| Shape | 4 runes in a line | Runic Beam, +40% |
| Shape | 5 runes in a circle | Runic Ritual, +100% |
| Word | Oak, Spirit, Storm placed in that order | World Tree |
| Word | Embers, Embers, Storm | Volcanic Fury |
| Word | Warp, Spirit, Oak | Fae Gateway |

The three rune words can also be **made in the Cube** from those runes, as a single stronger rune stone.

## The creatures

| | Rune Wolf (Wolf Rune, World Tree) | Rune Spirit (Spirit Rune, Awakening, Fae Gateway, Greater Spirit) |
|---|---|---|
| Role | The herder: marks prey for the runes and drives it back toward you | The glyph caster: keeps its distance and shoots |
| Skills | **Runebrand** (its bite): -10% -1%/level to fire, cold, lightning and poison resistance, -5% -0.5%/level to magic resistance, about 6 s: the runes' elements bite deeper. **Rune Howl**: enemies within 7 flee for 2 s, away from the wolf. Its blink back to you (stock Teleport routine). | **Glyph Bolt**: a piercing magic rune lance. **Spirit Nova**: a burst when two enemies come within 5. **Silence Glyph**: now and then blinds its target (no shots, no spells) for 3 s. |
| Behaviour (PetAI) | Tactics, first that fits: back to you beyond 18; brand an unbranded enemy within 4; howl when 3 are within 6; run on to the next unbranded enemy within 14 (the pack spreads the brand); take your target in a pincer (it stands on the far side, so the howl sends them your way); otherwise the wolf AI fights. | PetAI's own caster AI: stays within 16 of you, shoots from 10, bursts (12 s cooldown), Silence Glyph one turn in four (8 s cooldown). |
| Stats | Life 130 + 12%/level; walk 8, run 14 (the Spirit Wolf: 5 / 10); resists fire 20, cold 35, lightning 0, poison 75, magic 30, physical 10 | Life 150 + 8%/level; resists fire, cold, lightning 30, poison 100, magic 50 |
| Voice | attack snarl, yelp, dying howl, low growl, the howl | hiss, shriek, wail, breathing murmur; the nova's rune boom |

The skills level with the effect that called the creature (summon rows' `sumskill` columns), so a
creature called by a stronger rune is stronger. Needs **PetAI 0.12.0+** (tactics with picks, own AIs);
without it they fall back to the Druid wolf AI with their new skills unused.

Voices: `dev\build_audio.py` makes them with the toolkit's audio stage from your creature recordings:
the references are drawn only from Dark Fantasy Studio Beast and Monster roar (wolf) and Creature,
Noise Alchemy Unseen Creatures and Breathing Darkness (spirit), all reference tier (AI DNA only,
credited), turned toward a wolf of stone and spirit light by the prompts; unique mode, copy check,
sealed with the shared `aamt` key.
Made 2026-11-29: all nine passed (the wolf's growl on the second seed; the first was too close to a
library clip). The package `dev\sealed\sealedaudio-runecasting.zip` (all 18 sounds) is staged in
D2RMM's `d2rloader` folder and imports at D2RMM's next start; not heard in game.

## Requirements and install

- D2RMM, Diablo II: Resurrected 3.x with D2RLoader.
- **Runecaster** plugin 0.3.0 (`<game>\mods\Runecaster`; the DLL is dropped loose in D2RMM's
  `d2rloader\` folder and imports at D2RMM's next start). Without it a thrown rune vanishes where it
  lands and the skills do nothing.
- **AssetMerge** plugin: the mod's 132 own models (stones, bodies, dropped stones, shards) and the
  legacy sprites' timing reach the game through it.
- **SkillTab4** 0.7.0+ (the page), **SkillTabLayout** last, **SkillLimits** (rows past 511).
- **SealedAudio** package `dev\sealed\sealedaudio-runecasting.zip` for the sounds.
- Install with the game closed; for a first look turn on **Testing: all skills at level 1**.
- Test: draw runes, equip a stack, throw one at the ground, put the cursor on it and cast Empower
  Rune, lure a monster in. `d2rloader\logs\runecaster.log` writes a line for each step.

## Assets (all the mod's own; nothing made by AI, no stock model, rig or clip in them)

| What | Made by | Where it shows |
|---|---|---|
| 32 rune glyphs, glow colours, stones | `dev\rune_art.py` (invented stave glyphs, unique per rune; colour by element, stone by tier: granite, slate, mossy fieldstone, basalt, marble, obsidian for rune words) | everything below |
| Item pictures | `dev\build_items.py`: HD 98x98 + low end, legacy 28x28 DC6 in the act 1 palette (`invrc<x>.dc6`) | inventory, stash, Cube |
| Dropped stone | `dev\build_meshes.py` (`hd\items\weapon\rc\<code>`), the socket rune's file layout | on the ground after a drop |
| Flying stone | `dev\build_meshes.py` `rc_stone_<code>` in the thrown potion's spinning mesh layer (`thrown_<code>` looks) | while a rune flies |
| Rune bodies | `dev\rune_body.py` (coded mesh, 4-5 bones, idle / attack / hit / death / dead clips) -> `dev\make_body_preset.py` -> toolkit ScaledMonster -> `dev\own_body_files.py` (definitions, variant, state machine from scratch; template strings renamed; legacy sprites R6 / R8; a copy of the models per rune wearing its own face) | dormant: the stone sunk in the earth; armed: the stone risen and tilted to the viewer over a turning glow ring, three motes circling |
| Effect looks | `dev\build_effects.py` (EffectLooks): 14 looks, every texture drawn; `rc_shard_ember` model in every fire bolt, `rc_shard_ice` in the Blizzard bolt | every effect missile (none shows a stock look) |
| Sounds | `dev\build_audio.py`, 18 clips (9 of them the creatures' voices) sealed with the shared `aamt` key. **Sound effects created with NOISE ALCHEMY - NOISEALCHEMY.COM** (reference only) | casts, lines, novas, the Rune Wolf's and Rune Spirit's voices |
| Rune Wolf, Rune Spirit | `dev\creature_bodies.py` (coded mesh, paint, 13 / 8 bones, idle / walk / run / attack / special / hit / death / dead) -> `dev\make_creature_preset.py` -> ScaledMonster -> `dev\own_body_files.py` (own state machine, 8-direction legacy sprites R9 / RX, monstats2 rows from empty columns, no stock voice) | the wolf: carved stones on a spine of spirit light, light in every joint, a hinged stone jaw; its blink scatters the stones and closes them again. The spirit: a burning rune heart in a turning mantle of six shards, a crown, two stone-chain arms, a tail of light |
| Icons | 10 briefs in SkillPageIcons (`dev\briefs.json`) | the page |

Rebuild order: `python dev\rune_art.py` (previews), `dev\build_meshes.py`, `dev\build_items.py`,
`dev\rune_body.py`, `dev\make_body_preset.py`, toolkit `ScaledMonster.py --preset dev\bodies.json
--out <mod>`, `dev\creature_bodies.py`, `dev\make_creature_preset.py`, `ScaledMonster.py --preset
dev\creatures.json --out <mod>`, `dev\own_body_files.py`, `dev\build_effects.py`, toolkit `AssetMerge.py models --mod
<mod>`.

## Not built, or not the mod's own yet

- The Rune Wolf and Rune Spirit still take the Spirit Wolf's / Dire Wolf's rows as the base for what
  the game needs beyond the above (the wolf AI under PetAI, the blink to the owner).
- Legacy graphics: the rune bodies share one sprite set per body (no glyph per rune); a dropped rune
  flips as the throwing potion's legacy picture.
- Rune descriptions live in the item name (D2R items have no description column), so the lines
  also show on a dropped rune's ground label.
- Nothing has run in the game. The plugin README lists what is most likely to need work.

## For developers

`python TreePlacement.py --game <game> <this folder>`, `python StockRows.py --game <game> <this
folder>`, the asset scripts above, `python dev\build_audio.py [--seal-only]`, then
`node ModHarness.js --game <game> <this folder> <SkillTabLayout>` (clean on 2026-11-29: no problems,
no warnings; 46 own missile definitions, 406 AssetMerge model rows, 24 animdata rows).