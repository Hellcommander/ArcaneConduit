# Druid: Earth Magic: design for 0.4.0 (draft for the user's approval)

Written 2026-11-26 after the first game test of 0.3.0: most spells did not do what their text
said (five could not strike at all), and the tree was "too simple": every spell was one flat
effect and nothing interacted. The user asked for all four kinds of depth: a resource of the
tree's own, secondary effects, spells that react to each other, and trade-off nodes.

This keeps the user's original design (11 skills, five tiers of two plus an ultimate; physical
damage, stun, knockback, terrain, summons; spikes / quakes / stone) and gives it a spine.

Every mechanic below names the engine piece it runs on and how sure that piece is:
**seen** (worked in a game), **read** (read from the game image or the reference source, not
yet watched), **new** (needs plugin work). Nothing here is "seen" yet for this tree.

---

## 1. The idea: pressure in the ground

Earth magic does not burn or freeze. It **cracks**. Every earth spell drives cracks into what it
hits; cracked stone is weaker, and a body cracked through **shatters**. The Druid plays in a
rhythm: lay pressure down (spikes, tremors, falling stone), then release it (a quake or a
cataclysm), with walls and the Living Stone holding the enemy in place while it builds.

Three schools, one per column, each with its own job in that rhythm:

| Column | School | Job | Its own status |
|---|---|---|---|
| Left | **Spikes** | single targets and lines: build Fracture fast, pin and bleed | Impaled |
| Middle | **Quakes** | areas: spread Fracture, then cash it in | Shaken, Fault Collapse |
| Right | **Stone** | defence and terrain: hold enemies where the cracks grow | Rubble, Bedrock |

## 2. The core mechanic: Fracture

- **Fracture** is a stack count on each enemy, 0-10, shared by every earth spell (one stack kind
  in the Weather plugin, so a spike, a boulder and a quake all add to the same count).
- Each stack: **-3% physical resistance and -4% defence** on that enemy (a graded mark: the
  mark skill runs at level = stacks; Weather 0.3.0, read). Fracture is shown as a grey-brown
  tint that deepens with the stacks (state tint; stacks 1-4 / 5-9 / 10 could get three looks
  later).
- Stacks last **6 seconds** after the last one is added (Weather `life` 150).
- At **10 stacks** the enemy **Shatters** (Weather break, read):
  - it is **Petrified** for 1 second (stun + stone overlay; bosses ignore the stun but take the
    rest),
  - a burst of stone shards strikes everything within 2 yards for the Shatter damage (scales
    with the Druid's earth skills, see synergies),
  - the shards add **2 Fracture** to everything they hit, so a packed group can shatter in a
    chain,
  - its stacks are spent.
- How fast each spell builds Fracture is part of its identity (section 4).

Why stacks and not a flat debuff: they make the order of spells matter, reward focusing a pack,
and give the quakes something to pay out.

## 3. Statuses

| Status | From | Effect | Engine |
|---|---|---|---|
| Fractured (1-10) | every earth spell | -3% phys res, -4% defence per stack; Shatter at 10 | Weather graded mark + break (read) |
| Petrified | Shatter; Petrify | stunned, stone overlay; a Petrified enemy that dies bursts (Stone Burst) | stun via the break / wave missile's `stun` element; OnKill `victimstate` (read) |
| Impaled | Stone Spike, Jagged Earth | rooted 0.5 s (-100% walk speed) and bleeds (life drain) for 3 s | curse mark through Weather (read; the bleed is the Acid Magic way: negative `hpregen`) |
| Shaken | Earth Tremor | -17% walk / attack speed (+2%/lvl, max 50%) for 5 s | curse mark (read) |
| Rubble | Boulder Storm, Great Earthquake's boulders | ground patches: enemies in them -30% walk speed while inside | still missile that marks around itself every 0.5 s (Weather Mark from movement 14; read) |
| Bedrock (on you) | Earthen Armor | your spells add +1 Fracture per hit while it lasts | Weather rules gated by the armor's state (`bonus` gate; read) |
| Rumbling (on you) | Earth Tremor | 4 s after a Tremor: boulders and quakes add +1 Fracture, Stone Wall wardens slam | Tremor's self buff + gated rules + PetAI tactic on the owner's state (read) |

## 4. The skills

Levels and prerequisites as in 0.3.0 (the page picture stays). Damage numbers are 0.3.0's
until balanced in game; Fracture numbers are per enemy struck.

### Stone Spike (lvl 1, left) - the builder
- A spike erupts under the cursor: physical damage in a small area, **stun 0.4 s**,
  **+2 Fracture**, **Impaled** (rooted, bleeds).
- Cheap and quick: the main way to push a single target toward Shatter.
- Engine: placed still missile; Weather Mark while it rises (Fracture + Impale rules), an area
  strike when it peaks (hit 13). Fixed in 0.3.1: the 0.3.0 spike could not strike (read).
- Nodes (choose one):
  - **Spike Row**: three spikes in a line toward the cursor, each 60% damage and +1 Fracture
    (a variant routine after the cast places two more; Skill Modifiers mode 2).
  - **Monolith**: one great spike, +80% damage, stun 1 s, +4 Fracture, but +0.6 s cast delay
    (mode 3 variant row with the bigger strike; delay through a node calc).

### Earthen Armor (lvl 1, right) - the anchor
- Stone over your skin: +defence% and physical resistance (fixed in 0.3.1), melee attackers
  are staggered.
- **Bedrock**: while it lasts, every earth spell adds **+1 Fracture** per hit.
- **Stone Skin Retort**: a melee attacker gets **+1 Fracture** with the stagger.
- Engine: self buff (seen working on stock skills); Bedrock = Weather rules gated by its state;
  the Retort's Fracture needs the stagger to run the Mark routine on the attacker: **new** (an
  OnHit-style rule for the armor's event, or drop the Retort if that is not possible without a
  hook; see open questions).
- Nodes:
  - **Granite Hide**: +50% more defence and resistance, no Bedrock.
  - **Crystal Mantle**: half the defence, but melee attackers are struck by crystal shards
    (magic damage, +1 Fracture).

### Earth Tremor (lvl 6, middle) - the setup
- You stamp: enemies around you are **Shaken** (slowed) and gain **+2 Fracture**.
- You are **Rumbling** for 4 s: boulders and quakes add +1 Fracture, and your Stone Wall
  wardens slam the ground (see Stone Wall).
- Not a curse: stacks with real curses.
- Engine: the slow moves from the curse routine into a Weather mark skill so the Tremor row's
  own aura columns can carry the Rumbling buff (read: the dispatcher runs the skill's routine
  and then launches its missile).
- Nodes:
  - **Wide Tremor**: double radius, half the Fracture.
  - **Fault Line**: a straight crack toward the cursor instead of a circle; +4 Fracture along it.

### Stone Wall (lvl 6, right) - the hold
- A wall of Stone Wardens across the enemies' path: they block, reflect blows (thorns) and,
  **while you are Rumbling**, slam the ground every 1.5 s (a short ring of spikes, +1
  Fracture to enemies beside them).
- When a warden's time ends it collapses into **Rubble**.
- Engine: wall routine 60 + own monster (crash fixed 0.3.1, read); the slam is a monster skill
  used by a PetAI tactic with "owner in state" (`stateon` 5) (read, PetAI 0.10.0 features);
  collapse into rubble on expiry: **open** (a timed pet's end makes no corpse missile today:
  needs the PetAI lifetime feature the Void Magic caps use, PetAI 0.11.0, or leave it out).
- Nodes:
  - **Bulwark**: fewer, bigger wardens with double life.
  - **Spiked Wall**: wardens are shorter-lived but their thorns add +1 Fracture to attackers.

### Great Earthquake (lvl 12, middle) - the spreader
- An epicentre at the cursor batters everything near it every 0.8 s for 4 s (knockback),
  **+1 Fracture per pulse** (+1 more while Rumbling), then throws 8 boulders outward that
  leave **Rubble**.
- A full quake takes a group from 0 to 5-6 Fracture on its own: the setup for Shatters and
  for the Cataclysm.
- Engine: pulsing still missile (movement 27, read) for the damage; the Fracture pulse needs the
  same missile to also run Mark, which one movement function cannot do: a second, unseen
  pulse missile made beside it (the core's sub-missile at start) runs the Mark (read).
- Nodes:
  - **Echoing Quake**: when the quake ends a smaller one follows at the same spot for 2 s (mode 2
    variant places a second, shorter core; read).
  - **Epicentre**: half the radius, double damage and +2 Fracture per pulse.

### Crystal Shards (lvl 12, left) - the pierce
- Eight crystals fly out around you through enemies (physical + magic), each hit **+1
  Fracture** and **Crystal Cut** (-15% defence for 4 s); a crystal sprouts where a shard
  strikes and cuts what stays beside it.
- Crystals that sprout on a **Shattered** enemy grow twice as large (bigger area): see combos.
- Engine: shards pass through (hit 11 for the sprouts + OnHit row for the damage, read); the
  sprouts strike on a timer (0.3.1 fix).
- Nodes:
  - **Shard Storm**: 16 shards at 60% damage.
  - **Prism Lance**: 3 shards in a narrow fan toward the cursor, double range and damage.

### Petrify (lvl 18, right) - the lock
- A ring of dust waves: everything it touches is **Petrified** (stun 1.7 s, growing; bosses
  ignore the stun) and gains **+3 Fracture**; enemies near you are slowed 27% for 6 s.
- A Petrified enemy that **dies** bursts into stone (**Stone Burst**: damage around it, +2
  Fracture): Petrify turns kills into chains.
- Engine: the waves carry the `stun` element (read); Stone Burst = OnKill rule with
  `victimstate` = Petrified (read; OnKill loaded in game, no kill seen).
- Nodes:
  - **Medusa Gaze**: a cone in front of you instead of a ring; +2 s stun.
  - **Brittle Stone**: half the stun, but Petrified enemies take +25% physical damage.

### Boulder Storm (lvl 18, middle) - the zone
- About 40 boulders fall in rings spreading from the cursor over 1.2 s; each crushes and
  hurls back what it lands on, **+1 Fracture** (+1 while Rumbling), and leaves a patch of
  **Rubble** for 3 s.
- Engine: falling still missiles with an area strike on landing (hit 13, 0.3.1 fix) and a
  Mark while they fall; the Rubble patches are their sub-missiles (read).
- Nodes:
  - **Meteor Shower**: half the boulders, each twice the size and damage.
  - **Rockslide**: the boulders roll on after landing (moving missiles: they strike every enemy
    on their path once).

### Jagged Earth (lvl 24, left) - the field
- An eight-armed star of spikes at the cursor that stays 4.2 s (+0.2/level) and cuts what
  stands in it every 0.6 s: each cut **+1 Fracture** and **Impaled** (bleed, brief root).
- The tree's best way to hold a group in place while Fracture builds.
- Engine: runner missiles leave spikes (movement 6, read); the spikes pulse damage (0.3.1 fix);
  the Impale/Fracture mark needs the same pulse trick as the quake (unseen pulse marker; read).
- Nodes:
  - **Bramble of Stone**: twice as long, half the damage.
  - **Fang Ring**: a circle around you instead of a star at the cursor; it moves with nothing
    (stays where cast) but covers your feet.

### Living Stone (lvl 24, right) - the guardian
- An earth elemental (own body, crash fixed 0.3.1): 400 life +12%/level, 50% physical
  resistance, provokes a nearby enemy every 3 s (PetAI).
- Its blows add **+2 Fracture**; when it is near you, your Shatters are **twice as large**
  (Skill Modifiers level effect by pets near; read).
- Engine: Druid summon 119 (read), its attack missiles / melee with Weather rules for the
  pet's skill (read), the Shatter size through a level effect (read).
- Nodes:
  - **Colossus**: double life and damage, half as fast.
  - **Shard Golem**: weaker, but each blow throws shards (+1 Fracture to enemies behind the
    target).

### Earthen Cataclysm (lvl 30, middle) - the release
- For 5 s fissures sweep around the cursor like clock hands, raising spikes (**+1 Fracture**
  per spike struck); then **Fault Collapse**: every Fractured enemy in the area is struck
  once per 2 stacks it carries (up to 5 strikes) and its stacks are spent; then 16 boulders
  are thrown outward.
- The payoff spell: the more you built, the harder it lands.
- Engine: turning shedder + runners + spikes (read); Fault Collapse = Weather Harvest (read) run
  from the core's end; **to check**: Harvest is written for a skill's own routine, here a
  missile would run it (Weather's other routines are run from missiles; this one is not yet).
- Nodes:
  - **Tectonic Rift**: no boulders; Fault Collapse strikes once per stack (up to 10).
  - **World Breaker**: the fissures sweep twice as fast for half as long.

## 4b. Why not just use what the game has

The user's test (2026-11-26): "simple stuff would make it pointless over just using weapons or
skills the game already has". Each spell next to its nearest stock relative, and what only it does:

| Earth spell | Nearest stock thing | What the earth spell does that it cannot |
|---|---|---|
| Stone Spike | Bone Spear, a weapon hit | pins (root) and bleeds, builds the shared Fracture count; Spike Row / Monolith change its shape |
| Earthen Armor | Cyclone Armor, Bone Armor | not a damage sponge: Bedrock turns every spell into a faster crack-builder while it lasts |
| Earth Tremor | Howl, a slowing curse | slows without taking the curse slot, cracks a whole ring, and sets up your next spells and your wall (Rumbling) |
| Stone Wall | Bone Wall | the wall fights back (Rumbling slams, thorns that crack), and becomes Rubble terrain when it falls |
| Great Earthquake | Fissure, Volcano | knocks back on a rhythm and spreads Fracture over an area; with Echoing Quake / Epicentre it is a different tool |
| Crystal Shards | Charged Bolt, Fan of Knives | shards plant cutting crystals where they hit, shred defence, and grow on Shattered enemies |
| Petrify | Terror, Bone Prison | a stun that turns the deaths it causes into chain bursts (Stone Burst) |
| Boulder Storm | Armageddon, Meteor | the impacts leave Rubble that holds enemies for the next spell; Rockslide boulders roll on |
| Jagged Earth | Fire Wall, Blade Fury | a field that roots and bleeds while it cracks: the place where Shatters happen |
| Living Stone | Grizzly, Clay Golem | provokes, cracks what it hits, and doubles your Shatters while it stands beside you |
| Earthen Cataclysm | Armageddon, Hurricane | its damage is what you built: Fault Collapse strikes once per 2 Fracture stacks |

The tree as a whole: no stock tree has a resource on the enemy that every spell adds to and a
release that spends it, so the order you cast in matters. That is the reason to play it.

## 5. Combos at a glance

| Do this | then this | and you get |
|---|---|---|
| Earth Tremor (Rumbling) | Great Earthquake / Boulder Storm | +1 Fracture per hit for 4 s |
| Earth Tremor (Rumbling) | Stone Wall standing | wardens slam the ground every 1.5 s |
| Earthen Armor (Bedrock) | any spell | +1 Fracture per hit while it lasts |
| Stone Spike / Jagged Earth (Impaled, rooted) | Boulder Storm / Earthquake | rooted enemies stay in the area for every pulse |
| any spells to 10 Fracture | Shatter | Petrify 1 s + shard burst that Fractures neighbours (chains) |
| Petrify | kills | Stone Burst on death (+2 Fracture around): chain clears |
| Shatter on an enemy | Crystal Shards' sprouts there | crystals grow twice as large |
| Living Stone near you | Shatters | twice as large |
| build Fracture on a pack | Earthen Cataclysm | Fault Collapse strikes per 2 stacks |

## 6. Synergies (points in other skills)

Kept from 0.3.0 and extended toward the rhythm: builders feed the payoffs.

- Shatter damage: +8% per point in Stone Spike, Crystal Shards, Jagged Earth.
- Great Earthquake damage: +10% Stone Spike, +8% Earth Tremor (0.3.0); radius +5% Living Stone.
- Fault Collapse strike damage: +6% per point in Great Earthquake, Boulder Storm, Petrify.
- Stone Wall life: +10% per Earthen Armor point (0.3.0). Living Stone life: +8% per Stone Wall
  point (0.3.0).
- The user's "Tremor -> +5% Petrify duration" stays impossible in tables (Petrify's stun is set
  where a missile strikes, where skill levels cannot be read); a Skill Modifiers mode 3 row could
  carry it later.

## 7. What it needs

| Piece | State | Change |
|---|---|---|
| Weather plugin | 0.3.0 loaded in game; 206 of 256 rules used | **raise the cap** (this tree adds ~40 rules); new version |
| OnHit 0.2.0 | loaded in game | rows for the moving missiles (damage + Mark on strike) |
| OnKill 0.1.0 | loaded in game | 1-2 rows (Stone Burst) |
| Skill Modifiers | loaded (works in game since 2026-11-20) | 22 nodes on the page's columns 4-5 (modifiers.txt + effects.txt) |
| PetAI | 0.11.0 installed, 0.12.0 waiting | a tactic for the wardens (owner Rumbling) |
| Earthen Armor Retort | **new** | a way to run Mark on a melee attacker (event function), or leave the Retort out |
| Class skill slots | Druid is already past 255 class skills with all page mods | 22 node skills more: SkillLimits handles it (in game unverified) |

## 8. Open questions for the user

1. Is **Fracture** (name, 10 stacks, -3% phys res / -4% defence per stack, Shatter at 10) the
   right core? Other names: Cracks, Stress, Fault.
2. Two nodes per spell (one choice) as above, or three options per spell?
3. Earthen Armor's **Retort** needs new plugin work for one small effect: build it, or keep the
   armor to Bedrock + stagger?
4. Stone Wall wardens collapsing into Rubble needs PetAI's lifetime feature: build it now or
   later?
5. Any spell above that misses what you had in mind for it?

## 9. Testing before calling it done

- Harness (tables) for every option; then **one short game run** per school with the plugin logs
  (weather.log, onhit.log, onkill.log, petai.log) showing stacks, breaks and harvests; the user
  is asked before the run.
- "Harness-clean" will not be reported as "works".

---

## 10. As built (0.4.0, 2026-11-26): where the build differs from the text above

> 2026-11-29 (0.4.1): the 22 page nodes were replaced by the SkillModifiers right-click picker
> (right-click the spell); the option rows are classless hidden rows now. The design is unchanged.

Built offline and harness-clean; **nothing of it seen in game yet**. These changes were forced by
the engine or by other mods; each was found while building, not chosen for convenience.

**Nodes that changed** (the design's version needs a missile shape a node cannot change: a node
can swap a routine, swap the row its missiles run, add a routine after the cast, gate rules or
change a calc, but not change how many missiles a stock routine throws or where):

| Spell | Designed | Built | Why |
|---|---|---|---|
| Stone Spike | Spike Row (three in a line) | **Shrapnel Spike**: the spike bursts into 6 stone shards that crack (+1 each); spike damage -30% | a line needs a routine that places along a path |
| Stone Spike | Monolith (+80%, stun 1 s, +4, +0.6 s delay) | **Monolith**: +80% damage, +4 Fracture, no Impale | stun length and cast delay are not calcs |
| Earth Tremor | Fault Line (a crack toward the cursor) | **Deep Tremor**: +4 Fracture, Rumbling only 1.6 s | same as Spike Row |
| Great Earthquake | Aftershock (half damage? no: a smaller quake after) | **Echoing Quake** (renamed: another mod has "Aftershock"): a 2 s quake at the same spot after the first; quake damage -25% | name taken |
| Great Earthquake | Epicentre (half radius, double damage, +2) | **Epicentre**: +100% damage, +2 Fracture per pulse, but Rumbling and Bedrock add nothing | the pulse radius is read from the cast's own row |
| Crystal Shards | Shard Storm (16 shards) | **Splintering Shards**: every shard that strikes splinters into three (+1 each); damage -40% | the ring's count is fixed in its missile |
| Crystal Shards | Prism Lance (3-shard fan) | **Geode**: every shard that strikes grows a large geode that cuts around it; damage -40% | same |
| Petrify | Medusa Gaze (cone, +2 s stun) | **Lasting Stone**: petrified 2.5 s, but nothing near you is slowed | shape again; stun length is not a calc |
| Petrify | Brittle Stone (half stun, +25% phys taken) | **Brittle Stone**: +25% physical damage taken while petrified, but the waves add +1 Fracture instead of +3 | the stun is the wave's own |
| Boulder Storm | Meteor Shower (half the boulders, twice the size) | **Avalanche**: rubble slows 50% over a wider patch; damage -30% | the drop rate is fixed in its missile |
| Boulder Storm | Landslide (boulders roll on) | **Rockslide** (renamed: another mod has "Landslide"): as designed, a boulder that crushes an enemy rolls on; damage -20% | name taken |
| Jagged Earth | Bramble of Stone (twice as long, half damage) | **Bramble of Stone**: root 1.2 s, bleed twice as hard; damage -40% | the field's length is fixed in its missile |
| Jagged Earth | Fang Ring (a circle round you) | **Razor Field**: +2 Fracture per cut, no Impale | shape again |
| Living Stone | Colossus / Shard Golem | as designed (Shard Golem: slams twice as often, 30% less life) | - |
| Earthen Cataclysm | Tectonic Rift | as designed (no boulders could not be removed: damage -30% instead) | the ring at the end is the core's own |
| Earthen Cataclysm | World Breaker (sweeps twice as fast) | **Fault Lines**: fissure spikes +2 Fracture, Fault Collapse once per 3 stacks | the sweep rate is fixed in its missile |
| Earthen Armor, Stone Wall | Granite Hide, Crystal Mantle, Bulwark, Spiked Wall | as designed (Spiked Wall: half the life instead of shorter-lived) | wall duration is fixed in its routine |

**Other changes:**
- Earthen Armor's **Retort** needed no new plugin work: event function 1 (Chilling Armor's) fires
  a stone shard at the melee attacker, whose strike staggers and cracks (OnHit).
- The **Living Stone** cracks with a **slam** (a ring of spikes, PetAI tactic) instead of with
  its blows: a melee blow runs no rules.
- "Crystals that sprout on a Shattered enemy grow twice as large" became: **for 8 s after you
  cast Crystal Shards (Resonance), every Shatter grows a large geode**. The game cannot tell where
  a crystal sprouted relative to a Shatter.
- **Stone Wall wardens collapse into rubble** through a monprop `death-skill` (no PetAI lifetime
  needed: the Bone Wall's own timer kills them).
- Great Earthquake's Living Stone radius synergy is read where the missile pulses, where skill
  levels read 0: it most likely does nothing (it did nothing in 0.3.x either).
- Weather 0.4.0 holds 2048 rules (was 256); the four other mods that checked for 256 now check for
  2048 (Arcane Ballistics, Baromancy, Hydromancy, Acid Magic).
