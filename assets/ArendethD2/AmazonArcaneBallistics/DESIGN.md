# Amazon: Arcane Ballistics — design

Arendeth's Soulash 2 discipline **Arcane Ballistics** (`<Steam>\Soulash 2\data\mods\arendeth_arcane_ballistics`,
1.4.2, github Hellcommander/arendeth_arcane_ballistics), the bow-caster, as a Diablo II skill page for
the Amazon. Source of truth for every name and mechanic is the Soulash mod itself (`abilities\*.json`,
`passives.json`, `ability_stackers.json`, `ability_amplifiers.json`, `milestones\`), plus what the
user said about it on 2026-11-19:

- it is the bow-caster **as designed**, reused, not a new Amazon archetype;
- it uses **all three**: super-charged bow attacks, coil turrets, conductive traps. None of them
  supports the others; they are used together;
- **all three scale with bow damage + spell damage** (Diablo II's equal), through the hybrid damage
  plugin;
- generic is boring.

## Pieces

| Piece | Where | What |
|---|---|---|
| D2RMM mod `AmazonArcaneBallistics` | `<D2RMM>\mods\AmazonArcaneBallistics` | SkillPage **33** "Arcane Ballistics" behind Bow and Crossbow; prefix `ab`, strings `AB*`; 42 skills |
| Weather plugin 0.2.0 (existing) | `<game>\mods\Weather` | routine 172 Mark (stacks that break); the mod writes 105 rules (115 with the Ballistics option off: 173 Arc and 185 Scatter then drive the devices) |
| **Ballistics plugin 0.1.0** (new, 0.2.0 of the mod) | `<game>\mods\Ballistics` | missile movement routine **50 Device**: turrets and traps that fire, pulse or scatter, one-shot traps; the mod writes 12 device rules. Its README has the table contract |
| HybridScale plugin 0.2.0 (existing) | `<game>\mods\HybridScale` | Energy raises the bow-damage share of every skill of the page (23 rules) |
| SkillTab4 (existing) | | page 33, sideways scrolling to columns 4-9 |

0.1.0 ran on the existing plugins only. 0.2.0 adds the Ballistics plugin (option `ballisticsPlugin`, on); with the option off the page is 0.1.0's.

## The scaling model (bow + spell, everywhere)

Soulash: `damage + damage_weapon x weapon + magic_power_damage x Magic Power` on the bow abilities;
turret and trap abilities have Magic Power only, fed by Turret Power (a workaround, see "Stackers"). The user's rule for Diablo II:
all three pillars scale with both.

| Soulash | Here |
|---|---|
| weapon damage share (0.45-0.8) | missiles.txt `SrcDamage`: a share of the **bow's** damage, 45-100% on shots, 10-60% on turret and trap hits |
| Magic Power | **Energy**: the lightning share is +1% per 2 Energy (`EDmgSymPerCalc`), and HybridScale raises the bow share by the same +1% per 2 Energy |
| turrets / traps are summoned entities (with health and armour, attacked by enemies) | **a missile that belongs to the Amazon** (a still missile that fires), **standing in a body** (0.8.0, option `bodies`): a pet enemies see, attack and destroy. The shots stay the missile's: a missile's weapon share is read from its owner, so a coil bolt or a mine blast carries the Amazon's bow damage exactly like her arrows, and HybridScale's rule applies (it does not for a summon's own missiles). See "Bodies" |
| stamina | mana |
| needs a bow (`one_of` 11, 12) on every ability | `itypea1 = miss` on every active skill, deployments included |

So a better bow raises shots, turrets and traps; more Energy raises shots, turrets and traps.

The three-legged rule: every damaging skill gets +5% per level of the **other two pillars'** first
skills (shots: Coil Turret and Electric Mine; coils: Arc Arrow and Electric Mine; traps: Arc Arrow and
Coil Turret), and the top row needs two pillars (Electric Rail Shot needs Rail Ballista, Storm Cannon
needs the Battery, the snare needs a coil).

## Stackers

| Soulash | Here |
|---|---|
| **Shock**: on the target, 5 turns, cap 10, slower and weaker per stack; at 10 casts Overload (electric damage + stun, small area) | every hit of the page runs Weather's Mark where it lands: hidden mark skill `abshockmark` (state `abshocked`: 15% slower, lightning resist down) and one stack (two or three for the "heavy Shock" skills). 10 stacks (125 frames since the last) -> **Overload**: missile `aboverload`, lightning + stun in 4 subtiles, damage of the hidden skill `aboverloadskill` at the level of the hit |
| **Arcane / Frost / Astral / Void Charge**: 3 stacks, 2 turns -> Arc Spark / Shatterfrost Needle / Astral Wisp / Void Pulse | stack kinds `ab<element>charge`, 3 stacks, 50 frames. Release missiles `abarcspark` (lightning, stun), `abfrostneedle` (cold, freeze), `abastralwisp` (fire, exposes), `abvoidpulse` (magic, wide, terror) |
| **Ballistic Infusion** (30 turns) + its Charge passive: your hits of that type build the Charge | Infusion = self buff adding that element to the bow; while its state is on (Weather's `unlock`), every charged shot counts that Charge. All four can run at once: a fully infused bow releases four bursts every third hit ("the engine might allow more than one cast on stack"). The Charge passives are folded into the Infusions (same milestone in Soulash) |
| **Turret Power** (+1 Magic Power per turret deployed, cap 8, 30 turns) | **Not carried over** (0.2.1). The user, 2026-11-19: it was a workaround, "only meant to provide spell power to make up for using a 2 handed bow" (a Soulash bow gives no Magic Power). Here the spell share grows with Energy whatever the weapon, and the level-1 passive Arcane Battery gives +5 Energy per level outright. 0.2.0 had it as stacks; the Ballistics plugin can still do that (`power` columns), the mod writes 0 |
| **Overclock** (2 stacks per cast: faster attacks, more damage) | Turret Overclock: a timed buff, attack speed and +% weapon damage (which every turret and trap hit also reads) |

Elements: Arcane = electricity -> lightning; Frost -> cold; Astral (holy; Soulash's amplifier adds
burn, the trap's internal name is astral_flame) -> fire; Void (death) -> magic.

## The page (rows = levels 1 / 6 / 12 / 18 / 24 / 30; order within a pillar is Soulash's)

### Columns 1-3: the three pillars (own picture)

| Row | Charged shots | Coil turrets | Conductive traps |
|---|---|---|---|
| 1 | **Arc Arrow** (1) 75% bow | **Coil Turret** (1) bolts at the nearest enemy, 25% bow | |
| 2 | **Arc Bolt Volley** (3) fan of piercing bolts, 60% | **Turret Overclock** (5) | **Electric Snare Trap** (6) holds in place |
| 3 | **Static Shot** (12) exposes, 80% | **Pulse Coil** (14) pulses with knockback | **Electric Mine** (10) blast, 2 Shock |
| 4 | **Storm Burst Arrow** (15) leaves a 3 s field | **Tesla Mortar** (18) lobbed bursting shells | **Arc Flare Trap** (16) weak flare, 3 Shock |
| 5 | **Mag-Charged Shot** (28) wide blast, stun | **Rail Ballista** (24) piercing bolts | **Electric Battery Turret** (22) magnetises |
| 6 | **Electric Rail Shot** (32) pierce, knockback, 100% | **Storm Cannon** (45) wide blasts, exposes | **Electric Singularity Trap** (38) 4 s storm |

(Soulash unlock level in brackets.) Exposed = Soulash's "vulnerable": resistances down, and turrets
fire twice at an Exposed target (the Arc rules' bonus state), so the bow sets up the coils.

### Columns 4-6: Infusions, channelled bow spells, deployments

| Row | Infusions | Channelled through the bow | |
|---|---|---|---|
| 1 | **Ballistic Infusion: Arcane** (3) | | |
| 2 | | **Arc Beam** (5) pierce, 1 Arcane Charge | **Twin Coil Deployment** (8) |
| 3 | **Ballistic Infusion: Frost** (13) | **Shatterfrost Lance** (15) pierce, chill, 2 Frost Charges | |
| 4 | **Ballistic Infusion: Astral** (21) | **Astral Volley** (23) three bolts, 1 Astral Charge each | **Magnetic Snare Arrow** (20) |
| 5 | **Ballistic Infusion: Void** (29) | | **Tri-Node Deployment** (26) |
| 6 | | **Void Piercer** (31) pierce, exposes, 2 Void Charges | |

Twin Coil / Tri-Node fire coil canisters from the bow in a fan; each unfolds into a coil where it lands.

### Columns 7-9: passives (three to a row, Soulash order)

| Passive | Soulash | Here |
|---|---|---|
| Arcane Battery (4) | +ability damage, +max stamina | +3% damage per level to every skill of the page, +mana |
| Ballistic Focus (13) | crit chance, crit damage, hit | critical strike, attack rating |
| Hardened Chassis (13) | +10% health, +10% armor, 25% electricity resistance | life %, defence %, lightning resist |
| Rapid Deployment (17) | turrets and traps last 50% longer | +5% lifetime per level (the deployed missiles' Range calc) |
| Corrosive Rounds (21) | enemy physical and electricity resistance down | physical and lightning pierce |
| Conductive Specialization (25) | +electricity damage, enemy electricity resistance down | lightning mastery and pierce |
| Fire Support (27) | Arc Arrow 25% to trigger Arc Bolt Volley | every 4th Arc Arrow on a target: a ring of 8 arc bolts out of it |
| Arcane Ballistics Mastery (30) | +10% all attributes | +% of your own Strength, Dexterity, Vitality, Energy |
| Turret Field Amplifier (32) | +ability damage, +10% intelligence | +4% turret and trap damage per level, Energy % |
| Turret Network (34) | +ability damage, holy resistance, +10% health | +4% turret and trap damage per level, life %, magic resist |
| Static Discharge (36) | 15% to cast Overload on hit | every 7th hit on a target: Overload |
| Convergent Arrows (38) | channelled spells 25% to loose the next element's shot | every 4th channelled hit on a target: the next element's burst |
| Overwatch Relay (40) | 25% to fire a Coil Bolt when you attack | every 4th charged shot on a target: a relay bolt |
| Grounded Rig (42) | heal 10% of electricity taken, stamina when Shock is consumed | lightning absorb %, mana after each kill |

The "chance to trigger" passives use the plugin's stack counters (a counter that only breaks while the
passive's state is on the Amazon): every Nth hit **on one target**, not a roll.

## How it is built

- **A hit that marks**: missile hit function 23 runs skill routine 172 from the missile on the unit
  struck (once per unit). Blasts are still missiles (they never collide), so a one-frame `abspark`
  beside them runs it when it ends, or the blast itself runs it on movement function 14.
- **A turret / trap**: skill routine 28 puts a still missile at the click; movement function 14 runs
  Weather's Arc (173) every N frames: the rule's bolt flies from it at the nearest enemy in reach.
  Pulse Coil, the Battery and the Storm Burst field shed a marking blast instead (function 26, no
  plugin). The Singularity scatters strikes (185).
- **Traps re-arm** (snare 1 s, mine 2.5 s, flare 1.5 s) for as long as they last (20 s+); Soulash
  traps fire once. A one-shot trap would need the plugin to end the missile.
- The Weather plugin reads **at most 8 mark rules per skill**: a charged shot uses all eight (Shock,
  four Infusion Charges, the passive counter, Static Discharge, one extra mark). That is why Static
  Shot leaves one Shock, not two.
- Cooldowns: Diablo II has one casting delay shared by every skill that has one, which would lock
  the three pillars against each other. Only Storm Cannon, the Singularity (10 s) and Tri-Node (5 s)
  have one; the rest is limited by mana and by how long things last.

## What the Ballistics plugin changed (0.2.0)

| Soulash | 0.1.0 | 0.2.0 |
|---|---|---|
| Turret Power | missing | 0.2.0: stacks on the Amazon. 0.2.1: dropped again, see "Stackers" |
| traps fire once | re-armed every 1-2.5 s for their whole life | the snare, the mine and the flare are fire devices with `charges` 1: they check every 0.5 s, discharge once and are removed |
| Battery Turret pulls; Singularity drags inward | magnetise only | a short stock movement-39 missile (the engine's own pull, result flag 0x40; no plugin code): the Battery's pulse is a pull that ends in the marking blast, the Singularity makes one with every scatter (every 0.4 s) |
| turret fire | Weather's Arc from a movement-14 missile | the plugin's fire mode (same targeting: nearest in sight, twice at an Exposed target); a device is a plain still missile the plugin arms |

Before 0.8.0 a turret was only a missile, which cannot be attacked, and the Battery's **taunt** was
left out. That was the easy way out, not a limit: 0.8.0 gives every device a body ("Bodies").

## Bodies (0.8.0, option `bodies`; Ballistics 0.4.0)

In Soulash every turret and trap is an entity with health and armour that enemies attack
(`entities\turret_*.json`, `trap_*.json`: turrets 60-200 health, traps 20-40, electricity armour
30-50, some holy and physical). Here each device **stands in a body**: when it is put down the
Ballistics plugin summons a pet for the Amazon where it stands, at the skill's level (the Druid
summon routine replayed at that spot). The body is what enemies see, select and strike; the device
inside keeps shooting as the Amazon. Destroyed, the device stops; when the device runs out (or a
trap spends its charge) the body is ended.

| | here |
|---|---|
| health | Soulash health x 4 at the pet's level, +15% per skill level (summon row calc1) |
| armour | electricity -> lightning resistance (+1 per level, at most 75), holy -> fire (astral fire here), physical -> damage reduction % |
| who enemies attack | monstats `threat`: turrets 11 (as golems and the Valkyrie), traps 3, **the Battery 16**: above the Decoy's 14, so enemies near it leave the Amazon for it. That is Soulash's taunt ("battery turrets taunt and pull enemies into your traps"), with the Battery's own pull still dragging them in |
| how many | pet types: coils 3 (Coil Turret, Twin and Tri Node share them), Pulse Coil 2, Tesla Mortar 2, Rail Ballista 1, Storm Cannon 1, Battery 1, snares 4, mines 4, flares 3, Singularity 1; one more replaces the oldest (my numbers: Soulash limits them by cooldown only, which D2 casting speed would make endless) |
| looks | own bodies, no stock creature: the traps' coded meshes (`dev\build_meshes.py`) rigged in `dev\trap_body.py`; the turrets' AI-made (SD 3.5 picture -> TRELLIS.2 mesh, `dev\make_bodies_ai.py`, rigged in `dev\turret_body.py`); `dev\own_body_files.py` writes their definitions, state machines and legacy sprites (tokens J1-J0). The device itself shows nothing while it has a body |
| sounds | none of their own yet (the cast and shot sounds are the device's) |

The behaviour row is the charged bolt sentry's (a construct, killable, never counted) with AI Idle:
the body only stands. Pet types are copies of the assassin's traps (not in the party bar; the game
removes them when the Amazon leaves the area, as it does traps: to be seen in game).

All ten are built (`BODY_BUILT` in mod.js lists them). The turrets: SD 3.5 pictures (CLIP prompts
in `dev\make_bodies_ai.py`; chosen seeds coil 4733, pulse coil 1407, mortar 7013 after a second
prompt, ballista 2519, cannon 3623, battery 3623; sheets in `%LOCALAPPDATA%\D2RModAssets\bodies\AmazonArcaneBallistics\refs_*.png`) -> TRELLIS.2 1024 -> `dev\turret_body.py`: cut by height into a
fixed base, a head that swivels (coil, mortar, ballista, cannon) and a top that hums or kicks
back; cannon and ballista are one piece above the base and slump sideways in death. Heights in
`dev\make_body_preset.py` (coil 5, pulse coil 4.6, mortar 4.2, ballista 3.2, cannon 4.4, battery
5.2 units). Posed offline (`deverify_body.py`), every Granny file passes the cross-check; not
seen in game.

## Amplifiers (0.3.0, option `amplifiers`)

> 2026-11-29 (0.8.1): the page nodes were replaced by the SkillModifiers right-click picker
> (right-click Arc Arrow); the amplifiers are classless hidden rows now. The design below is unchanged.

Soulash's 34 amplifiers are sockets on one ability each. Here they are **Skill Modifiers nodes**
(as Sanguimancy, Acid Magic, Void Magic): free one-point skills on columns 10-15 of the page, in three
choice groups of Arc Arrow's, one node of a group on at a time. A node acts on the whole page:

| Group | Nodes | How they act |
|---|---|---|
| **rounds** (what your hits do, 12) | Piercing Rounds, Arc Relay, Overload Charge, Conductive Rounds, Target Painter, Stagger Shot, Overcharged Coils, Arcane Conversion, Grounding Brand, Charge Conversion, Shock Exposure, Arc Discharge | passive stats (pierce, -enemy resist, attack rating, blind, knockback, added magic damage), a damage % in every page skill's synergy calc, Overload's damage, Arc Relay = one more volley bolt |
| **core** (what the bow is loaded with, 11) | Conductive Core, Pyro Capacitor, Cryo Inductor, Void Resonator, Astral Lens, Toxic Injector, Kinetic Amplifier, Arcane Draw, Frost Draw, Astral Draw, Void Draw | Soulash's cores **convert** the damage type; here they **add** that element to attacks (growing with Energy), since a conversion would break the Shock / Charge rules that key on lightning hits. The Draws raise their Charge's release |
| **rig** (how you deploy, 11) | Long Barrel, Twin Emplacement, Wide Footing, Cheap Battery, Turret Feedback, Reinforced Mounts, Battery Network, Quick Draw, Trap Matrix, Insulated Casing, Scatter Mines | arrow range, one more coil per multi deployment, pillar damage %, mana, lifetimes in the deployed missiles' `Range`, attack speed, lightning resist |

Turret Feedback / Trap Matrix / Battery Network read Turret Power in Soulash; with Turret Power not
ported they are plain damage nodes for shots / traps / turrets. Scatter Mines leaves real mines since 0.4.0 (Impact); with `impactRoutine` off it is trap damage and lifetime.

## The bows (0.6.0, option `bows`)

Soulash's ten bows are items the discipline crafts at milestones 43-50 (two plain Arcane Engineer's
Bows, eight bows each carrying one ability). Here they are **unique Amazon bows**, each on a base of
its own (a copy of the Reflex Bow that never drops, so the cube makes exactly that unique), using
stock bow art as D2's own uniques do. An **Amazon only** (cubemain `class`) makes them in the
Horadric Cube; their level requirement stands in for the milestone.

| Bow (req) | Recipe | Gives (besides damage %, its element's damage, deadly strike, attack rating) |
|---|---|---|
| Arcane Engineer's Bow (24) | any bow + Flawless Topaz + Ort | lightning, 3 sockets, +1 to Bow and Crossbow skills |
| Advanced Arcane Engineer's Bow (36) | Arcane Engineer's Bow + Perfect Topaz + Amn | more of it, 4 sockets, +2 |
| Stormcoil Bow (60) | Advanced + Perfect Topaz + Fal | lightning; **Coil Barrage** 10 |
| Magnetic Draw Bow (50) | Advanced + Perfect Topaz + Ko | lightning; **Magnetic Draw** 8 |
| Pyro Capacitor Bow (50) | Advanced + Perfect Ruby + Ko | fire; **Capacitor Burst** 8 |
| Rime Inductor Bow (60) | Advanced + Perfect Sapphire + Fal | cold; **Glacial Lance** 10 |
| Astral Lens Bow (60) | Advanced + Perfect Diamond + Fal | fire (astral); **Lensed Volley** 10 |
| Void Resonator Bow (60) | Advanced + Perfect Amethyst + Fal | magic (void), deadly 12; **Resonant Rend** 10 |
| Toxic Injector Bow (50) | Advanced + Perfect Emerald + Ko | poison; **Venom Bolt** 8 |
| Corrosive Rounds Bow (50) | Advanced + Perfect Skull + Ko | poison (acid), ignores target defence; **Corrosive Slug** 8 |

Soulash's 3-5 magic slots became 3-4 sockets (5 sockets on a unique bow outclasses everything).

The eight abilities are **classless skills the bow gives as an oskill** (not on the page). They use
the page's machinery: bow + Energy scaling, Impact chances (Static Discharge, Overwatch Relay on the
electric ones, Convergent Arrows), their own looks and Soulash sounds where Soulash has one
(Coil Barrage, Glacial Lance, Resonant Rend), and own icons from the Soulash tiles:

| Ability | Soulash | Here |
|---|---|---|
| Capacitor Burst | arrow, fire burst r2, burning 3 | arrow, fire blast (5 subtiles) that burns |
| Coil Barrage | arrow, lightning coil r2, stun, 5 Shock | arrow, lightning blast with stun, 3 Shock |
| Corrosive Slug | acid slug, armour break 3, vulnerable | poison slug: Exposed + Corroded (physical resist down) |
| Glacial Lance | lance, pierce 3, frostbite, 2 Frost Charges | piercing cold lance, 2 Frost Charges |
| Lensed Volley | holy burst r2, vulnerable, 2 Astral Charges | astral fire blast, Exposed, 2 Astral Charges |
| Magnetic Draw | drags 3 tiles toward you, pins 1 turn, 3 Shock | **pulls the struck enemy 4 subtiles from you** (Ballistics 0.3.0 Impact `pull`, the game's teleport routine; never bosses), Snared, 3 Shock |
| Resonant Rend | pierce 2, fear, 3 Void Charges (instant Void Pulse) | the same: piercing, terror, 3 Void Charges |
| Venom Bolt | poison 5 | a heavy poison bolt |

## Still open

| Soulash | Why not yet | Plan |
|---|---|---|
| ~~a true 25% roll~~ | **done in 0.4.0**: every hit runs Impact (routine 191 of the Ballistics plugin 0.2.0 on RoutineSlots), which runs Weather's Mark and rolls: Static Discharge 15% Overload on every hit of the page; Fire Support 25% ring of arc bolts on Arc Arrow; Overwatch Relay 25% relay bolt on charged shots; Convergent Arrows 25% next element's burst on the channelled spells; Scatter Mines node 20% of charged shots leave 2 Electric Mines. 42 impact rules; the Weather rules file drops from 243 to 209 of 256 with every page mod |
| ~~the bows and their abilities~~ | **done in 0.6.0**, see "The bows" | |

## Assets

- **Icons** (0.5.0): the Soulash tiles on IconSheets sheets 33 (50: skills, passives, the bows' abilities) and 133 (34 nodes).
- **Sounds** (0.7.0, option `ownSounds`): the Soulash mod's 42 clips (`dev\build_audio.py`, CPU only), trimmed,
  peak-normalised, copy-checked against the audio library and **sealed** (signer aamt, the shared
  SealedAudio DLL 632719ca) into `dev\sealed\sealedaudio-arcaneballistics.zip`. Three originals were
  too close to a library clip (mine blast 0.239, battery deploy 0.264, twin coil deploy 0.262, bar
  0.22) and were rebuilt from other clips of the set (all now 0.00-0.15). Cast sounds for 28 skills,
  flight / burst sounds for 16 missiles (turret shots, trap discharges, releases).
- **Looks** (0.7.0, option `ownLooks`): `dev\build_meshes.py` builds 12 meshes from primitives (CPU, no AI):
  coil turret, pulse coil, tesla mortar, rail ballista, storm cannon, battery, mine, snare, flare
  trap, singularity, the charged arrow (6 element albedos) and the shell. The turrets and traps turn
  slowly on the throwing star's lit mesh layer (Soulash: "turrets and traps pulse or spin"), sized so
  they stand on the ground; the arrows and shells fly on the guided arrow's mesh layer with drawn arc
  streaks and sparks; the releases are the electric nova with each element's drawn colour ramp.
  `dev\build_effects.py` writes the looks; the meshes reach the model index through the
  **AssetMerge** plugin (rows in mod.js). The turret bolts, rail shot and arc beam stay lightning
  arcs (the client draws them as lightning). Previews: `dev\meshes\preview\*.png`. Not seen in game.
