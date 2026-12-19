# Assassin: Astral Magic — design

Arendeth's Soulash 2 skill **Astral Magic** (`<Steam>\Soulash 2\data\mods\arendeth_astral_magic`,
github Hellcommander/arendeth_astral_magic) as a Diablo II skill page for the **Assassin, behind
Shadow Disciplines**. Asked for on 2026-11-19: a whole tree, three skills per level tier, only
what the Soulash mod already has, damage from **weapon damage and Energy** together, and Frostburn
as a real stacking status.

Source of truth for every name, number and mechanic is the Soulash mod itself (`abilities\*.json`,
`ability_stackers.json`, `passives.json`, `ability_amplifiers.json`, `milestones\`, `entities\`).
Nothing here is invented: no Astral Bolt, no Astral Rift, no Void Prison.

## Pieces

| Piece | Where | What |
|---|---|---|
| D2RMM mod `AssassinAstralMagic` | `<D2RMM>\mods\AssassinAstralMagic` | SkillPage **34** "Astral Magic" behind Shadow Disciplines; prefix `asm`, strings `ASM*`; own picture `asmskilltree` |
| D2RLoader plugin `astral` | `<game>\mods\Astral` | missile movement routine **48** (no skill routine: 190 stays free); tables under `d2rloader\astral\` |
| PetAI plugin (existing) | | the wisps' own abilities |

## What Soulash has, and what it becomes

A Soulash turn is about a second. **Magic Power becomes Energy**, stamina becomes mana, frost
becomes cold damage, "burn stamina" becomes a short exhaustion (slower attacks) on monsters.

### Damage: weapon and Energy

Soulash abilities carry `damage_weapon` and `magic_power_damage` side by side (Frostline 0.75 /
0.75, Collapse and Frost Charge 0.9 / 0.9, sparks 0.4 / 0.4). Here every attack missile carries

- a **weapon share**: missiles.txt `SrcDamage` = `damage_weapon` x 128 (96, 115, 51), taken from
  the weapon in hand like a thrown or fired weapon's damage, and
- its own **cold damage**, raised by `EDmgSymPerCalc` = Energy x `magic_power_damage` percent
  (plus the synergies).

So claws and Energy both matter; neither alone carries the tree.

### The stackers

| Soulash | Here |
|---|---|
| **Frostburn** (on enemies, cap 20, 8 turns): each stack is frostbite, and frostbite 10% stronger. Fed by **Frosty Trigger**, a frost pulse per hit. | Kind 1. Every stack gained is a Frosty Trigger: a cold strike at **level = stacks** (grows with the stacks, your Energy and Astral Acuity), and the mark `asmfrostburn` at level = stacks for 8 s: movement and attack speed -2% per stack, cold resistance -3% per stack. Capped at 20, never burst. |
| **Astral Fatigue** (on you, cap 15, 10 turns): attacks 0.01 turn slower per stack; at 15 it erupts as **Astral Overdrawn** (12 turns: slower, stamina burnt, frost resistance and willpower down, vulnerable). Astral Collapse deals +3 damage per stack. | Kind 2, on the caster. State `asmfatigue` at level = stacks for 10 s: attack speed -2% per stack. At 15 the stacks are spent and `asmoverdrawn` lands for 12 s: movement and attack speed -15%, cold resistance -30, physical resistance -15, mana recovery down. Collapse gets one extra astral strike per 3 stacks. |
| **Corruption** (on enemies, cap 5, 10 turns): willpower -1 per stack; at 5 **Corruption Burst**; **Backlash Surge** spreads it to nearby foes. | Kind 3. Mark `asmcorruption` at level = stacks for 10 s: all resistances -4% per stack. At 5 the stacks are spent in a Corruption Burst (magic damage around it) whose shockwave gives every enemy near it 1 Corruption (Backlash Surge). |
| **Crystalized Astral Wisp** (item made from frost crystals and captured light; spent by Crystal Cage and Recrystallization, crafted into the Omega Astral Wisp) | Kind 4, on the caster: **Astral Residue**, cap 3, 60 s. A wisp consumed by Wisp Powered Swap or Astral Frost Charge leaves 1. Crystal Cage, Recrystallization and Omega Astral Wisp each spend 1 and do nothing without one. |

### The 16 skills (rows = required level 1 / 6 / 12 / 18 / 24 / 30)

| Cell | Skill | Soulash | Here |
|---|---|---|---|
| 1,1 | **Astral Frostline** | lvl 1. Narrow frost cone, 6 tiles, pierces, 4-9 frost, weapon 0.75 + MP 0.75, frostbite, +1 Fatigue | a lance of astral frost through every enemy in its line: cold + 75% weapon damage, 1 Frostburn each; 1 Fatigue per cast |
| 1,2 | **Summon Astral Wisp Swarm** | lvl 14. Burst of burning light (3-9, MP 1.0) in a circle; enemies sidestep; Burning Light Trigger on each (stamina burnt, burning light); summons Astral Wisps, up to 12 | a flash of burning light at the cursor: magic damage, enemies thrown aside, mark Burning Light (defense and attack speed down, 4 s); an Astral Wisp answers each cast (most: 1 + level / 4, cap 6) |
| 1,3 | **Astral Acuity** (passive) | lvl 15: 10% of damage becomes frostbite. With Astral Analysis (lvl 12: read weaknesses) | your weapon strikes carry cold damage that grows with Energy; cold skill damage up; enemy cold resistance pierced |
| 2,1 | **Astral Riftchain** | lvl 20. Spectral chain along a line, 7 tiles, 5-10 frost, pierces, disarms, forces a sidestep | a chain lashes out in a line: cold damage, every enemy it passes is Disarmed (damage and attack rating down, 3 s) and wrenched aside |
| 2,2 | **Wisp Powered Swap** | lvl 15. Costs a wisp: you and the target trade places; it is terrified; the wisp splits into fragments | consumes your nearest Astral Wisp: you and the target trade places, it flees in terror, and the wisp bursts into a ring of eight astral fragments (cold). Leaves 1 Astral Residue |
| 2,3 | **Astral Mantle** | lvl 13. 6 turns: attacks 0.15 and movement 0.25 quicker, parry +30, powered up, +1 MP per wisp near; +1 Fatigue | self, 12 s+: attack speed, run speed, defense, Energy up; 1 Fatigue per cast |
| 3,1 | **Astral Collapse** | lvl 30. Wide cone, 8 tiles, 10-20 frost, weapon 0.9 + MP 0.9, pierces, frostbite, stamina burn 35, knockback, immobilize, +3 damage per Fatigue stack, cannot be dodged; +1 Fatigue | a fan of five frost waves: cold + 90% weapon damage, a long chill, hurls back, 2 Frostburn each; one extra astral strike per 3 Fatigue stacks you carry; 1 Fatigue per cast; 2 s delay |
| 3,2 | **Astral Recrystallization** | lvl 33. Costs a Crystalized Astral Wisp and light: one wisp for 120 turns | spends 1 Astral Residue: a **Crystalized Astral Wisp** forms (one at a time): hard, cold-proof, never consumed, and it carries the Astral Frost Aura (enemies near it gain Frostburn) |
| 3,3 | **Astral Discharge** | lvl 13. Clears all Astral Fatigue in a controlled release (stronger per stack), chills you, shifts you 2 tiles aside | spends all your Fatigue: enemies near you take one astral strike per 3 stacks spent, and you slip aside; 10 s delay |
| 4,1 | **Astral Frost Charge** | lvl 40. Costs a wisp: projectile from the wisp's tile, chains to 6, propels you to each struck target, displaces each 4 tiles sideways, you roll back 1; 10-25 frost, weapon 0.9 + MP 0.9, Frosty Trigger on each | (0.4.0, user: "better to use a real charge with scaling speed", "roll means you jump back 1 tile", targets "displaced to the either side") consumes your Astral Wisp nearest the target (no wisp, no charge; no mana spent). Then **real charges**: the game's Charge movement (start 31 / strike 67, client 25 / 37, sequence 4) at the enemy, cold + 90% weapon damage on the strike; the Astral plugin 0.4.0 (charges.txt) makes the strike set off a **Frosty Trigger** (1 Frostburn on all within 3, half damage around), **shoves** the enemy 12 subtiles to either side (the game's knockback movement), and asks your game client to charge on at the next enemy (fresh first; revisits, at most twice) as your own click would: 6 charges, each 12% faster than the last (run speed bonus 100 + 8 per level), 25 mana back per further charge. A frost wake drops beside you every 3 frames while you charge (quarter damage, radius 2). At the end you hop back 3 subtiles (an instant move: a real backward jump cannot be started from the server). Astral Rupture: 17% per strike (about once a chain). Only the local player chains (single player or the host). Leaves 1 Astral Residue |
| 4,2 | **Astral Crystal Cage** | lvl 33. Costs a Crystalized Astral Wisp: 8 thorned crystal bars in a ring; inside: rooted, frightened, chilled; bars can be broken and fade | spends 1 Astral Residue: enemies at the spot are frozen in crystal (2 s+, lesser monsters), take cold damage and 2 Frostburn, and a ring of eight crystal bars stands around it for 8 s and cuts whatever touches it |
| 4,3 | **Astral Windstorm Barrier** | lvl 35. 6 turns: deflection, attacks 0.25 slower, the **Astral Frost Aura** (frostbite around you, sustains a wisp); +1 Fatigue | self, 10 s+: defense against missiles and physical resistance up, your attacks slower; every 2 s the Astral Frost Aura gives enemies near you 1 Frostburn; 1 Fatigue per cast |
| 5,1 | **Astral Rupture** (passive) | lvl 47. Casting Frost Charge, Frostline (50%), Riftchain or Collapse triggers a Rupture Spark Pulse: Shatterfrost Sparks tear out of the astral (more with Magic Power), each chaining through foes (Rupture Spark Chain, Shatterfrost Collapse) and feeding Frostburn. Empowered Shatterfrost (lvl 2): sparks add to your Magic Power | chance on those four casts (Frostline half) to release **Shatterfrost Sparks**: 2 + level / 3 sparks (cap 10) seek the nearest enemies, each leaping on twice: cold + 40% weapon damage and 1 Frostburn per strike. While they fly you are Empowered (+Energy, 4 s) |
| 5,2 | **Omega Astral Wisp** | lvl 45. Crafted from a Crystalized Astral Wisp. 400 health, casts Frostline, Collapse, Riftchain, Windstorm Barrier, Swap and the Swarm. Astral Insight (lvl 32): companions gain half your statistics | spends 1 Astral Residue: the Omega Astral Wisp (one at a time), a floating astral mind that casts its own Frostline, Riftchain and Collapse (PetAI). Its damage and life grow with your Energy |
| 5,3 | **Astral Magic Mastery** (passive) | lvl 30: +10% all attributes. With Astral Recovery (lvl 20: stamina regeneration) | +% of your base Strength, Dexterity, Vitality and Energy, mana recovery (0.3.0: Cold Reclamation is its own passive) |
| 6,2 | **Astral Soul Rend** | lvl 50. Chain of 5: each mind corrupted (your thrall, 5 turns), cooldowns wiped, frostbite, vulnerable, moves faster | a conduit lashes through up to 5 minds: each becomes your thrall (lesser monsters; 6 s+) and gains 3 Frostburn and 3 Corruption; 15 s delay |

Prerequisites (arrows): Frostline -> Riftchain -> Collapse -> Frost Charge -> Rupture -> Soul Rend;
Swarm -> Swap -> Recrystallization -> Crystal Cage -> Omega -> Soul Rend; Mantle -> Discharge ->
Windstorm Barrier -> Mastery. (Frost Charge wants a wisp but does not require the wisp skills.)

The wisps' own Soulash ability, **Astral Wisp Ambush** (a frost dart: frostbite, then the wisp
retreats), is the Astral Wisp's and the Crystalized wisp's attack through PetAI.

### Amplifiers (0.3.0): Skill Modifiers nodes, columns 5-7

> 2026-11-29 (0.5.1): the page nodes were replaced by the SkillModifiers right-click picker
> (right-click Astral Frostline); the amplifiers are classless hidden rows now. The design below is unchanged.

The 13 amplifiers Soulash's milestones unlock, each a free node (one point, switched on and off at
will, never a skill for +skills): one **offensive** (columns 5-6) and one **utility** (column 7) at
a time, two choice groups of Astral Frostline's. A node acts on every Astral cast through the
plugin's `amps.txt` (needs Astral 0.2.0). Node level = Soulash unlock level x 0.6.

| Node | Soulash | Here |
|---|---|---|
| Astral Burning Light (off) | lvl 2: light source + burning light on the ability | every Astral strike puts Burning Light on (defense and attack speed down, 4 s) |
| Astral Charge (off) | lvl 2: charge 1 tile toward the target | every cast (Frostline, Riftchain, Collapse, Swarm, Cage, Soul Rend, Mantle, Barrier) lunges you 4 subtiles toward your target |
| Astral Burn Stamina (off) | lvl 10: burns 5 stamina | every Astral strike exhausts (attack and movement speed down, 3 s) |
| Astral Echo (off) | lvl 16: 20% to repeat the ability with your second weapon | 20%: Frostline, Riftchain, Collapse, Swarm or Soul Rend sounds again 0.4 s later |
| Astral Challenger I (off) | lvl 23: challenge + frostbite | Frostburn strikes leave +1 Frostburn and Challenged (attack rating and defense down, 2 s) |
| Frostburn Nova (off) | lvl 33: damage turned into frostbite / Frostburn stacks, detonated for damage per stack, wider area | at 10 Frostburn an enemy's stacks detonate in a cold nova (radius 4) whose damage grows with the stacks spent |
| Astral Challenger II (off) | lvl 43: the same, 6 turns | +2 Frostburn and Challenged 6 s |
| Astral Sidestep (util) | lvl 3: move 1 tile aside | every cast slips you 3 subtiles aside |
| Astral Backstep (util) | lvl 11: each Fatigue stack pulls you backward | every cast that gives Fatigue steps you 3 subtiles away from your target |
| Astral AoE Expansion (util) | lvl 23: area +1, range -1 | areas +2 subtiles; chains and leaps reach 3 subtiles less |
| Astral Clarity Surge (util) | lvl 32: faster cast and cooldowns, a cooldown back, 40% of damage as life | Faster Cast Rate +20%; 0.3% of your life back per enemy an Astral cast strikes (at most 5) |
| Astral Overdrawn (util) | lvl 48: the next spell strikes twice, +10 Astral Fatigue, longer cooldown | Frostline, Riftchain, Collapse, Swarm and Soul Rend always echo; each of them gives 4 more Fatigue (Overdrawn every few casts) |
| Frostbite Convergence (util) | lvl 49: area +1, damage into Frostburn, frostbite +25% | Frostburn strikes +1 Frostburn; areas +1 subtile |

Soulash defines four more that no milestone unlocks (Charge 5, Sidestep 2-4, Tempo Break): left
out. Its `15_Astral_Charge_5` milestone hands out Burn Stamina instead of Charge 5, which looks like
a slip in the Soulash mod.

### More passives (0.3.0), column 4

| Cell | Passive | Soulash | Here |
|---|---|---|---|
| 3,4 | Astral Command | lvl 31: command one more companion, sight and range +2, 30% of the stamina cost back as health | +1 Astral Wisp (a second at level 11, a third at 21), wisps +4% damage and life per level, light radius +2 |
| 4,4 | Astral Momentum | lvl 39: move 0.1 turn quicker; with Astral Glide (lvl 36): moving costs less stamina | faster run/walk, slower stamina drain |
| 5,4 | Astral Resonance | lvl 41: +5% parry chance, +1 parry, +5% dodge, counter after a parry (party) | chance to block, faster block rate, faster hit recovery (no counterattack, no party share) |
| 6,4 | Cold Reclamation | lvl 44: you and your party regain 6 stamina when a frostbitten being dies | a Frostburn enemy's death (yours or a wisp's) gives you mana recovery for 3 s (OnKill plugin) |

Astral Magic Mastery no longer gives mana after every kill (that was Cold Reclamation folded in).

### The wisps' tactics (0.3.0, PetAI `tactics.txt`)

Soulash: wisps "avoid danger, take cover from ranged threats", the Omega one "maintains distance
when threatened". Astral and Crystalized wisps kite away from enemies that come within 4 / 3 (and
at 40% life), leashed to you; the Omega wisp kites at 4 and closes to 10 from enemies 13+ away.

### Left out, and why

- **Crafting personas** (elementals, animated armour, pixie, mannequin, the Astral Magic Hall,
  the Book of Astral Magic) and their Living Wind / Stone / Flame / Storm natures: settlement
  content with no Diablo II counterpart.
- Astral Perception (innate: senses magic): no counterpart.
- Soul Rend's "cooldowns wiped" (monsters have none) and the thrall's speed.

### Known departures (engine)

- Frostline and Collapse are a line and a five-wave fan, not true cones.
- Crystal Cage's bars are standing missiles, not monsters: they cut and mark the ring but do not
  block the way; the hold is the freeze. (The game's own prison routine always raises the
  Necromancer's bone pieces.)
- Summoned wisps do not time out (Soulash: 7 turns); their number is capped instead, and Swap and
  Frost Charge use them up.
- Astral Mantle's "+1 Magic Power per wisp near you" is a flat Energy bonus.
- Windstorm Barrier's "deflection" is defense against missiles plus physical resistance.
- Challenged: a missile cannot run the Taunt routine on what it strikes, so Challenged is a
  debuff (attack rating and defense down), not a forced target.
- Clarity Surge: cooldowns are fixed numbers in the table (localdelay), so only the cast speed and
  the life back are carried over.
- Echo: a copy of the cast's pulse at you, aimed at your target 10 frames later; for Collapse that
  is one more wave down the middle, not the whole fan.
- Thralls: the game's own mind-control (the routine behind Mind Blast) run on each struck enemy;
  bosses and champions are never taken.

## Assets (0.5.0): own looks, meshes, overlays, sounds and wisp bodies

Sources, all the user's own: the Soulash mod's effect files (`animations\*_fx.json`, their
colours below), its skill icons, its two wisp concept pictures (`assets\*wisp concept*.png`) and
its 26 combat sounds (`assets\sfx`, Stable Audio from Noise Alchemy / Dark Fantasy Studio
reference DNA; credit owed). No stock effect is left showing its own look, and no stock creature
part is in the wisps.

Palette (from the Soulash effect files): ice `#96e1ff`, pale frost `#b9e6ff`, star white
`#ebf2ff`, lavender `#af87ff`, crystal pink `#ff9bf0` (wisps, cage, residue), soul violet `#a050dc`
(corruption, soul rend), overdrawn rose `#e16496`, burning light `#ffeebe`, wind `#c3eef5`.
Shapes: crystals are double-terminated (point at both ends), so a mesh layer that flies either
end first still reads right; every star has the concept art's four-ray cross.

### Coded meshes (`dev\build_meshes.py`, `hd\vfx\meshes\asm`, through AssetMerge)

| Mesh | Shape | Where it is drawn |
|---|---|---|
| `asm_lance` | a long six-sided double-terminated crystal, three small crystals budding from its waist, a bright core streak | Frostline, Omega's lance: the ice bolt's mesh layer (#1, gradient-remapped: a grey value map coloured by the astral ramp) |
| `asm_shard` | a small four-sided star crystal (bipyramid) with four short spikes at its waist | Recrystallization's fragments, the wisp's dart, Collapse waves' shards (arctic blast #9) |
| `asm_shard_s` | the same at 0.22 | the frozen-orb burst's shard layer (Frosty Trigger, Cage burst) |
| `asm_chip` | three crystal chips (rough hexagonal pieces with one bright facet) | the ice-break, frozen-orb and frost-impact chunk layers (lit): Collapse force, Discharge strike, Frosty Trigger burst, the charge wake, frostbite |
| `asm_cagebar` | a tall pink-lavender crystal pillar, two lower crystals leaning on it | Crystal Cage bars: a model of its own standing where the bar is, with an own glint |
| `asm_soulgem` | a teardrop soul crystal with four thorns | Soul Rend: on the ice bolt's mesh layer, riding with the bone spirit's retextured trail |
| `asm_mantleplate` | a curved crystal plate with a star facet | Astral Mantle: in place of the armour shrine's shields, circling you |

### Looks (`dev\build_effects.py`)

Every visible missile: Frostline (lance, frost mist trail), Frostbite (chips + frost star),
Corruption Burst (violet tendril burst), Flash and its burst (four-ray star flare, pink-white),
Riftchain and Omega's chain (a chain of crystal links with star joints, lavender), Swap seed
(star glint, pink), fragments and darts (shard), aura vapour (frost mist with star motes),
Collapse and Omega waves (lavender mist, shards), Collapse force and Discharge strike (chips,
violet flash), Discharge nova (star-ring nova, white-ice), Frosty Trigger burst (chips, pale
frost), charge wake (frost-star ring, chips), Cage burst (pink crystal burst), Cage bars,
Rupture spark (white-ice spark chain), Soul Rend (soul gem, violet spirit trail), thrall seed
(violet rune ring), Frostburn Nova (frost star ring).

### State overlays

| State | Overlay graph (the look only) | Look |
|---|---|---|
| Frostburn (enemy) | shiver armour | creeping frost crystals and ice motes, ice-pale frost |
| Astral Fatigue (you) | Weaken's ribbon | a faint lavender drift |
| Astral Overdrawn (you) | Bane's overhead mark | rose-violet cracked star over the head |
| Corruption (enemy) | Decrepify's arcs | soul-violet tendrils |
| Astral Mantle (you) | the armour shrine shell | crystal plates (`asm_mantleplate`) circling, lavender-pink |
| Windstorm Barrier (you) | shiver armour (the cyclone armour's HD file is not named after its overlay row) | wind streaks and crystal motes swirling |

### Sounds (sealed, `-KeyName aamt`, option `ownSounds`)

24 of the 26 Soulash clips go to the skills and events they were made for (Backlash Surge and
Storm Cyclone Burst belong to server-only pulses here, which the client never sees, so they are
left out; Discharge is played at 0.82 speed: as it was, the copy check found it 0.299 close to a
Noise Alchemy clip) (Frostline cast, Riftchain,
Collapse, Discharge, Frost Charge, Cage, Windstorm Barrier, Mantle, Recrystallization, Soul Rend,
Summon Swarm, Swap, Wisp Ambush, Frost Aura, Overdrawn, Corruption Burst, Backlash, Frosty
Trigger, Rupture spark and trigger, Shatterfrost collapse / surge / trigger, Burning Light,
Storm burst / cyclone burst for the storm amplifiers). Copy check run before sealing.

### Wisp bodies (coded, CPU only, no stock creature part)

From the user's concept pictures: **Astral Wisp** = a star core with a four-ray cross, two
tilted orbit rings, a spiral filament streaming down; **Crystalized Astral Wisp** = the same core
held in a pink double-terminated crystal shell, bigger and slower; **Omega Astral Wisp** = a
translucent star-filled figure, a bright star at the chest, the filament running down its body,
its legs dissolving into streams (it floats: no walk cycle to fake). Each: own coded rig and
clips (idle bob and ring spin, attack flare, hit shudder, death collapse into the core), own
definition / variant / state machine, own legacy sprites from its own model, own monstats2 and
monsounds rows.

## Plugin contract (`<game>\mods\Astral`, id `astral`)

One empty entry of the **missile movement table** (RVA 0x2390E80; 46 Rathma, 47 Riftcaller):
**48 Pulse**. No skill routine is taken. A missile row named in `rules.txt` is a **pulse**: on its
first server tick the plugin looks its row up and acts for its owner (the caster) with the skill
and level the missile was made with. Then a `fly` 0 pulse is removed (the routine returns 2), a
`fly` 1 pulse goes on as a plain missile (stock movement 1 every tick: it flies, collides and
deals its own damage). On unload entry 48 is set to stock movement 1.

**The mod writes pulse rows with `pSrvDoFunc` 1, never 48.** The movement call site (0x466E46)
calls the table entry without a null check, so a row with an empty routine would crash the game
whenever the plugin is missing or refused to load. Instead the plugin **arms** its rows: after the
tables load it sets the movement index of every `rules.txt` pulse row (missile record +0x2C) from
1 to 48, and puts 1 back on unload.

Without the plugin pulses are therefore harmless plain missiles: lances and waves still fly and
deal their own damage, and nothing else happens (no stacks, wisps, buffs, chains or swaps).

Tables: tab-separated, a header line, unsigned numbers only, line feeds, ending in a line feed;
`data\global\excel\d2rloader\astral\` (Reign of the Warlock rules) and
`data\global\excel\base\d2rloader\astral\` (classic), row numbers as that folder's game counts
them (0-based, "Expansion" rows not counted). Every column below is written, in this order.

### `kinds.txt` (stack kinds, at most 16)

| Column | Meaning |
|---|---|
| `kind` | 1-16 |
| `self` | 0 = counted per enemy; 1 = counted per caster |
| `max` | cap |
| `life` | frames the stacks last after the last gain |
| `markskill` | enemy kind: skills.txt row the mark missile is made with, at **level = stacks**. Self kind: skills.txt row run with stock routine 18 from the caster at level = stacks, on every change |
| `markmissile` | enemy kind: missiles.txt row made standing on the enemy on every gain, owned by the caster (its own hit functions do the strike and the curse) |
| `breakmissile`, `breakskill` | enemy kind: at `max` the stacks are spent and this missile is made on the enemy with `breakskill` at the calling level (0 = no burst: the stacks stay at `max`). Self kind: at `max` the stacks are spent and routine 18 runs from the caster with `breakskill` at level 1 (`breakmissile` unused) |
| `clearstate` | self kind: states.txt row taken off the caster when the stacks reach 0 |

Stacks are kept by the plugin (per unit id and kind, checked against the unit's class so a reused
unit starts over), counted with the wall clock (frames x 40 ms). Nothing is saved.

### `rules.txt` (one row per pulse missile row)

A call runs in this order. "The cast part" (cost, eat, self stacks, drop, run, chain start, proc)
happens at most once per `gap` frames for one caster and pulse row, so a fan of pulses or a
piercing missile counts as one cast; the enemy part runs on every call.

| Column | Meaning |
|---|---|
| `pulse` | missiles.txt row of the pulse |
| `fly` | 0 = removed after acting; 1 = flies on as a plain missile |
| `centre` | 0 = where the pulse is; 1 = the caster's target (unit or point) |
| `radius` | enemies within this many subtiles of the centre are handled, nearest first; 0 = only the struck enemy (the live enemy nearest the centre within 4 subtiles) |
| `targets` | most enemies handled (0 = 24) |
| `kind`, `add` | stacks every handled enemy gains |
| `kind2`, `add2` | a second kind |
| `selfkind`, `selfadd` | stacks the caster gains (cast part) |
| `selfspend` | 1 = the caster's stacks of `selfkind` are all spent instead (after the strikes) |
| `costkind`, `cost` | the caster must carry `cost` stacks of `costkind`: they are spent, and without them the call does nothing at all |
| `gap` | frames (0 = 8) |
| `strike`, `strikeskill` | missiles.txt row made standing on a handled enemy once per `per` stacks, with `strikeskill` (0 = the calling skill) at the calling level |
| `per`, `most` | stacks per strike (0 = 3), most strikes per enemy (0 = 5) |
| `from` | whose stacks: 0 = the enemy's stacks of `kind` before this call; 1 = the caster's stacks of `selfkind` before this call |
| `spend` | 1 = the enemy's stacks of `kind` are spent after the strikes (and `add` then starts from 0) |
| `hit`, `hitskill` | missiles.txt row made standing on every handled enemy (skill 0 = the calling skill), calling level |
| `drop`, `dropskill` | one missile made standing at the centre (cast part) |
| `run`, `runskill` | stock skill routine `run` (1-171) called for the caster with `runskill` (0 = the calling skill) at the calling level (cast part): 18 a self buff, 119 a summon, 62 the prison ring, 124 a timed storm |
| `leaps` | chain: hops (cast part; 0 = none) |
| `leapsbare` | hops when `eat` found no pet (0 = the call ends there) |
| `fan`, `fanper` | chains started at once: `fan` (0 = 1) + 1 per `fanper` calling levels (0 = never), each at another enemy |
| `leapmissile` | missiles.txt row launched from the centre at the nearest enemy within `leapradius` that this chain has not struck (calling skill and level) |
| `leapradius` | subtiles (0 = 12) |
| `relay` | 1 = this pulse is a leap's landing: it records the struck enemy and launches the next leap while hops are left. Hops are a pool per caster and `leapmissile` row (chains x hops), kept 3 s |
| `haul` | 1 = the caster is moved next to the struck enemy |
| `swap` | 1 = the caster and the struck enemy trade places |
| `side` | every handled enemy is moved this many subtiles sideways (across the line from the caster) |
| `back` | the caster is moved this many subtiles: away from the centre; on a relay only when the chain ends there |
| `eat` | monstats row (`*hcIdx`): the caster's own pet of that class nearest the centre is consumed (killed) and the centre moves to where it was (cast part) |
| `eatradius` | subtiles (0 = 40) |
| `eatkind`, `eatgain` | self kind and stacks the caster gains for the pet |
| `procskill` | skills.txt row of a passive; at caster level L > 0 the proc may fire (cast part) |
| `procbase`, `procper` | chance in percent = `procbase` + `procper` x L (at most 100) |
| `procpulse` | missiles.txt row made at the caster with `procskill` at level L |

Only monsters the game can knock back are moved (never bosses, never players); a swap or haul
whose target cannot be moved is skipped. Missiles the plugin makes are owned by the caster.

Log: `d2rloader\logs\astral.log` (install, tables, first uses of each part).
