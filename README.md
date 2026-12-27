# Arcane Conduit

The [MadScience native source](MadScience/README.md) lives in this repository.

A craftable magic-casting device for Starfield, powered by a refillable
**Arcane Essence** resource, with spells composed on a rune grid.

Spellcrafting is a homage to **Mages of Mystralia** (Borealys Games) — see
[CREDITS.md](CREDITS.md). Runes are placed on a grid and the spell flows outward
from a root form rune; trigger runes branch a whole second spell off the first.

Built headlessly: `ArcaneConduit.esm` is generated from `Starfield.esm`
templates by Python, so there is no Creation Kit round trip and the whole
plugin is reproducible from source.

---

## Design decisions

These were chosen deliberately; the rest of the implementation follows from
them.

| Decision | Choice | Why |
| --- | --- | --- |
| Casting mechanism | `WEAP` (weapon record) | Inherits Starfield's real weapon-mod attach points, so physical mods are a native engine feature. |
| Essence resource | Custom `AVIF` + `AMMO` | Independent of the Starborn meter, so it works for any character at any point in the game. |
| Casting cost | Engine ammo gating | The engine already refuses to fire at zero ammo, so "out of essence" needs no native hook. |
| Spell composition | SFSE plugin, not `OMOD` | Weapon-mod property edits cannot express it: no vanilla `OMOD` references a `PROJ` record, and none can express healing or utility at all. |
| Form × Element | Separate axes, composed at runtime | `F` forms and `E` elements need `F+E` records but yield `F×E` spells. Pre-authoring combinations would need `F×E`. |
| Schools | Open catalog tag | Physics domains, not Skyrim class schools. Started at 11, currently 15; the plugin has no school enum. A new domain is a catalog string plus compile unless it also needs a new `Arc_Behavior_*`. |
| Spell source | Not Starborn powers | Starborn powers are built around the Starborn resource and a quieter power fantasy. Custom records keep the Conduit on Arcane Essence. |
| Tuning | Fun over balance | Nothing caps spell strength. The only limits (branch depth 8, 32 branches) exist to stop a pathological grid hanging the game. |

## How it plays

1. Craft an **Arcane Conduit** at a **weapon workbench**.
2. Craft **Arcane Essence** charges (x10 per batch) at an **industrial workbench**.
3. Equip the Conduit and cast. Each cast consumes one Essence charge and
   launches a *Fireburst* bolt that detonates on impact.
4. Essence also regenerates on its own: a reservoir refills over time and
   condenses back into charges while you carry the Conduit, so you are never
   permanently stranded, but sustained casting still outruns regeneration.
5. Modify the Conduit at a weapon workbench. It inherits the Va'ruun Inflictor
   Pistol's full set of mod slots (barrel / magazine / muzzle / receiver /
   grip / battery), which is where future spell variants socket in.

F8 opens the template board. Optional v1 JSON field `autoload` tags an existing
file for a zone or suit change (school-on-draw is off by default so a restored
layout is not overwritten). That is distinct from F8 suggestions, which
*generate* a layout from the live banks. The first sample after a load is a
baseline and does not apply.

## Records

See [CK-RECORDS.md](CK-RECORDS.md) for the full reference. Summary:

| FormID | Type | EditorID | Role |
| --- | --- | --- | --- |
| `01000800` | AVIF | `Arc_AV_Essence` | Essence reservoir actor value |
| `01000801` | AVIF | `Arc_AV_ConduitRank` | Hardware rank / capacity ladder |
| `01000802` | KYWD | `ma_Arc_Conduit` | Conduit-only mod namespace |
| `01000806`–``01000839` | KYWD | `Arc_Behavior_*` | 51 delivery verbs (saw, pull, pierce, cluster, …) |
| `0100083A`–``01000843` | MGEF | `Arc_MGEF_*` | 9 effects (vanilla templates are DNA only) |
| `01000844`–``010008CF` | SPEL | `Arc_Spell_*` | Catalog roster (136 spells, 15 schools; open set, started at 11) |
| `010008D2`–``010008F1` | HAZD | `Arc_Hazd_*` | 32 hazards (wells, horrors, angels, portals, …) |
| `010008FA` | EXPL | `Arc_Expl_Fireburst` | Fireburst detonation |
| `010008FB` | PROJ | `Arc_Proj_Fireburst` | Fireburst bolt |
| `010008FC` | WEAP | `Arc_Weap_Conduit` | The Arcane Conduit |
| `010008FD` | QUST | `Arc_Quest_Controller` | Hosts the reservoir script |
| `010008FE` | COBJ | `co_Arc_Weap_Conduit` | Conduit recipe (weapon bench) |
| `010008FF` | ACTI | `Arc_ACTI_Construct` | DEST body when no world prop is claimed |

FormIDs shift when the catalog is compacted; `help Arc_Weap_Conduit 0` in console is the
reliable lookup. The leading `FE` is the small-master prefix (load-order `01`
after CK until TES4 Small is restored). Engine ammo
is vanilla Particle Fuse Light (`AmmoParticleFuseLight`); there is no
`Arc_Ammo_Essence` record.

## MadScience.dll

The native runtime lives in `MadScience/plugins/ArcaneConduit/src`.
The shared plugin entry point lives in `MadScience/src/main.cpp`.
Run `./MadScience/build.ps1` from the ArcaneConduit checkout in PowerShell.

The build stages the DLL under `Build/Data/SFSE/Plugins`. Leave
`XSE_SF_GAME_PATH` and `XSE_SF_MODS_PATH` unset. To install just the DLL
from the Starfield folder, use
`python tools/install_build.py --only SFSE/Plugins/MadScience.dll --apply`.

Tuning lives in `Data\SFSE\Plugins\ArcaneConduit.ini`. It references the actor
value by **Editor ID**, not FormID, so load order does not matter.

## Release packages

From the Starfield folder, package a prepared release payload with:

```powershell
python SFCoreFixes/tools/package_release.py ArcaneConduit <payload-dir> <manifest.txt> <release.zip>
```

List one payload-relative file per line, using forward slashes. The
packager adds the MadScience `LICENSE` and `EXCEPTIONS` at the ZIP root.
Keep sound archive keys outside the payload. Include a sealed sound
archive only if it was prepared for distribution, and supply the matching
Corresponding Source alongside the binary package.

### Anchorchain — a two-stage physics weapon

Anchorchain (any SPEL tagged `Arc_Behavior_Chain`) is the one spell whose damage
is not authored at all. It is whatever the physics works out to.

**Stage one — fire.** The chain hooks the nearest hostile, jumps to more, and
wrenches each link toward the one before it. The hooks then *stay attached*.

**Stage two — aim.** Zooming in winches every hooked body toward you. Each one
ragdolls, accelerates, and does its damage by hitting things: walls, the floor,
and above all other enemies. Reeling burns essence continuously, and running the
reservoir dry snaps the chain.

The model is one elastic tether, applied in both stages:

```
per chain   v1 = min(fStiffness * stretch, fMaxSpeed)
stack       n  = 1 + (chains - 1) * fStackEfficiency
speed       v  = n * v1
impulse     J  = m * v            <- what Havok is actually handed
energy      E  = 1/2 * m * v^2
damage         = E * fEnergyToDamage
```

Behaviours that fall out of the equations rather than being designed:

- **Heavy targets hurt more, light targets fly further.** Same speed, more mass,
  more absorbed energy.
- **A long tether stops scaling.** `v` is capped, so extra stretch buys distance,
  not unbounded damage.
- **Extra projectiles are worth their cost.** Tether impulses superpose, so N
  chains on one body pull N times as hard and land **N² the energy** — two
  chains do four times the work of one, three do nine. A modifier's
  `extraProjectiles` field is therefore the strongest thing it can do to a
  physical spell, and it widens the hook budget as well.

Impact damage is measured, not assumed. There is no collision callback to
subscribe to and no readable actor velocity, so `Kinetics` samples each thrown
body's own change in position per frame and infers a collision from a
deceleration too sharp to be anything else — a ballistic arc loses speed
gradually, a wall takes most of it inside one frame. The energy lost is the
damage, and whatever was struck takes a share scaled by the mass ratio. Two
guards keep it honest: a purely downward impact is scaled by `fFallShare` so the
engine's own fall damage is not double-billed, and position jumps beyond
`fTeleportDistance` are read as a cell change rather than a 5000 u/s impact.

Aiming is detected from the player camera rather than an input hook. The engine
does publish `PlayerIronSightsStartEvent`, but its address is an unmapped
placeholder in CommonLibSF for this build, so subscribing would mean calling
through a null offset; the camera state is a plain member read that needs no hook
at all. The state it reads is the first-person aim, so if you play in third
person and find zoom does not trigger it, bind a key to `SetReelHeld()` — the two
conditions are ORed, so there is no need to turn `bReelOnIronSights` off.

The physics run on an SFSE permanent task, because both reeling and catching the
frame a body lands need far finer resolution than the reservoir's script timer.
If SFSE hands the plugin no task interface, the controller quest falls back to a
`0.2 s` timer and the plugin ignores double ticks.

### Emberbloom — a fireball that spends itself getting there

Emberbloom (any SPEL tagged `Arc_Behavior_Bloom`) is the second spell whose
damage is not authored. It throws a ball of burning fuel that radiates heat the
whole way out while swelling into the air it entrains, and detonates as wide as
it has grown and as hard as it has left:

```
energy   E(t) = fEnergy * exp(-t / fDecayTime)
radius   R(t) = fRadius + fExpandRate * t          (capped)
damage(d)     = E(t) * fEnergyToDamage * (1 - d / R(t))
```

Two curves pulling opposite ways, and that is the whole spell. Up close the
blast is tight and murderous; at distance it is broad and hollow, spreading a
much smaller budget over a much bigger volume. There is no range cliff — it
just gets worse the longer the bolt is in the air, until below
`fFizzleFraction` of its starting energy it goes out entirely. No blast, no
damage, no sound. At the defaults that happens around 3400 units out, so the
burnout is what ends most shots rather than `fMaxRange`.

The bolt does not home. It launches toward your combat target if you have one
and along your facing if you do not, so it can miss, and anything that wanders
into the way eats it instead. Contact is a swept test against the whole step
rather than a check at the endpoint, because at 1900 u/s a single frame moves
the bolt further than its own diameter and a point test would let it pass
straight through someone. When it does connect, the bolt is wound forward to
the moment of contact before detonating, so the blast is sized and placed where
it actually happened rather than wherever the step ended.

Bodies caught in the blast are thrown and handed to `Kinetics`, so what they hit
on the way down is priced exactly like the chain's victims. Extra projectiles
mean more fuel in one bolt rather than more bolts: energy is linear in the
count, so damage is too, but volume follows energy and radius therefore grows
as its **cube root** — three projectiles hit three times as hard across a blast
only about 44% wider. That is a different answer from the chain's, where
stacking is quadratic, and both fall out of what the modifier physically means
for that behaviour rather than being balance decisions.

The detonation picks one of three vanilla fire explosions by radius:

| Record | Cloned from | Used when |
| --- | --- | --- |
| `Arc_Expl_Bloom_Sm` | `TRP_Fire_Sm_Explosion` | Below `fMediumRadius` |
| `Arc_Expl_Bloom_Md` | `TRP_Fire_Md_Explosion` | Below `fLargeRadius` |
| `Arc_Expl_Bloom_Lg` | `TRP_Fire_Lg_Explosion_Horizontal` | Above it |

Three separate templates rather than one record resized, because an explosion's
apparent size is its model and particles — retuning `ENAM` radii on a single
template would change the numbers and leave the visual identical. All three have
their damage and force zeroed at build time, since the plugin applies both
itself and anything left on the record would be applied by the engine on top,
silently. `verify.py` asserts they stay at zero.

That zeroing also sidesteps a question I could not answer: vanilla `EXPL` radius
fields cluster at two scales roughly 30–60x apart — `fragGrenadeExplosion` has
an outer radius of `8` where `ExplosionGrenadeShell` has `256`, and both are
grenades. Whatever distinguishes them, authoring a radius without knowing would
be guesswork, so the records only have to look right and every distance the
plugin works in is a plain engine unit.

### Fields and wells — spells that occupy ground

A bloom is an event: it happens once and is over. A **field** is a *place*. It
stands somewhere, ticks its payload onto whoever is inside, and expires — so the
interesting decision is where you put it rather than what you hit. That is a
different enough verb to be worth its own behaviour, and it is the missing
primitive behind most "field", "storm", "zone" and "aura" spell ideas.

Two keywords share one module:

| Keyword | What it is |
| --- | --- |
| `Arc_Behavior_Field` | A static hazard — cryo storm, nanite cloud, fence line |
| `Arc_Behavior_Well` | The same, plus a pull that drags bodies to its core |

**No records are involved.** A zone is a position, a radius and a clock held in
the plugin, so a new field spell is one catalog entry rather than a hazard
record plus an activator plus a placed reference. `Cryostorm`, `Nanite Cloud`,
`Gravity Well` and `Vacuum Collapse` cost nothing but their catalog lines.

Two spells already in the catalog — `Burnfence` and `Drainfield` — were fields in
name only, behaving as plain contact bolts. They carry the keyword now, so they
do what they always sounded like.

**A well applies no damage at all**, and that is the point. It drags bodies
together and hands every resulting collision to `Kinetics`, which already prices
impacts from mass and closing speed. So a well hurts *because it makes bodies hit
each other*, and how much depends on how heavy they are and how hard they were
pulled. Same principle as the chain: the physics is the damage, not a number
attached to it.

The pull goes toward the body nearest the core rather than the exact centre,
because the engine gives us an impulse toward a *reference* and not toward a
point. That turns out to be the better model rather than merely the available
one — converging on an invisible point is silent, converging on each other is
not.

Scaling splits the two axes deliberately. Radius grows as the **square root** of
the emitter count, since area goes as the square: three emitters cover three
times the ground across a zone only ~73% wider. The pull is **linear** in the
count. So stacking projectiles deepens a well much faster than it widens one,
which is what makes stacking worth doing rather than just making a bigger
puddle.

Fields also happen to be where the mutation system pays off most. Fusing a cryo
loadout into a well gives you a sink that freezes what it gathers, and fusing a
decay loadout into one gives you something considerably nastier — neither needing
a record.

#### What a field looks like — Starfield does have particles

**Starfield has a real GPU particle system, and it is reachable from a mod.**
`HAZD` records carry a `PTCL` subrecord: a serialised `ParticleFormComponent`,
around 1300 bytes. Twelve of the seventy-five hazards in the master have one.

It is not *authorable* — the block is opaque BETH-serialised binary with no
documented layout and no exporter — but it does not need to be. **It clones
intact**, which is the same technique the rest of this mod uses for shaders and
explosions: vanilla records as binary DNA.

The proof is in the model paths. The hazards chosen here are built on
`Effects\fxemptynode.nif` — an *empty node*, no mesh at all. There is nothing to
render but the particle system, so cloning one costs no art, no NIF and no
Blender step:

| Record | Template | `PTCL` | Used by |
| --- | --- | --- | --- |
| `Arc_Hazd_Well` | `GravWellHazard` | 1300 B | Gravity Well, Quakefield |
| `Arc_Hazd_Sink` | `PointGravHazard_LG` | 1286 B | Vacuum Collapse, Abysswell |
| `Arc_Hazd_Swirl` | `AntiGravFieldHazard` | 1271 B | Cryostorm, Shearwell |
| `Arc_Hazd_Motes` | `ModWeapon_Annihilator_Hazard` | 1270 B | Nanite Cloud, Thunderfield |
| `Arc_Hazd_Flame` | `IncendiaryGrenade_Hazard` | 1290 B | Burnfence, Cinderwell |
| `Arc_Hazd_Warp` | `PrecogHazard` | 1293 B | Drainfield, Nullfield, Chronofield |
| `Arc_Hazd_Flail` | `PointGravHazard_SM` | 1286 B | Ball and Chain |

This matters because the usual advice for "particles in Starfield" is to fake
them — spawn clouds of tiny emissive meshes, drive them with Havok, animate
materials, author morph targets. That is a real technique, but it needs a mesh
pipeline this project does not have, it costs a draw call per mote, and it would
look worse than the particle systems already shipping in the game.

The visual is chosen **per spell**, not per behaviour, as a fourth field on the
`[Spells]` line. A cryo storm and a nanite cloud are the same behaviour and must
not look the same.

Hazards whose model is a `hazardmarkers\*_icon01.nif` were deliberately *not*
used. Those are editor markers on gameplay-only hazards whose art lives on
separately placed references, so cloning one gives a zone that is still
invisible. `ENV_GenericHazard_Cold_CryoLeak` is the trap here: the obvious pick
for a cryo field by name, and it has no particles at all.

**Two open questions**, both honest:

- A vanilla hazard carries its own damage in `DNAM`, 92 undecoded bytes. The
  bloom explosions had their damage zeroed because `ENAM` offsets are known;
  these could not be, so any residual vanilla effect is an overlap on top of the
  plugin's payload. Decoding `DNAM` is the fix.
- The zone's lifetime is the plugin's, the record's is whatever vanilla gave it.
  They are not guaranteed to match, so the visual may outlast or underrun the
  gameplay slightly.

### Ball and chain — a graviton core on a taut string

This is the one classic magic archetype that already *is* physics: mass, inertia,
momentum, centripetal force, and a tether. `Arc_Behavior_Flail` is that, not a
melee animation wearing a spell's clothes.

The ball is a point mass the plugin integrates. The chain is an **inelastic
string** of length `L` whose other end is the caster:

- Slack (`|ball − caster| < L`) does nothing.
- Taut projects the ball back onto the sphere and kills the outward radial
  speed.

That second line is the swing. Moving the anchor while the string is tight is
how a flail works in a gymnasium; iron sights add a tangential acceleration so
you can wind it without sprinting in circles. Fire launches it, hold aim to spin
it up, release to let centripetal force throw it. There is no dedicated swing
key, and there does not need to be — the existing reel binding already means
"pull on the tether".

Damage is kinetic energy, using the same conversion the chain does so a thrown
body and a swung core are on one scale:

```
E      = 1/2 * m * v^2
damage = E * [Chain] fEnergyToDamage     (capped at [Flail] fMaxDamage)
```

Extra projectiles raise the **mass** linearly and the radius as the cube root:
one denser graviton, not a handful of balls. Wrapped bodies are dragged with it
and handed to `Kinetics`, which prices whatever they slam into.

**Mutation is payload, not eight hybrid records.** Fire live + flail stored is a
burning flail; the payload rides the core on impact *and* along the tether, which
is how a thermal conduit actually behaves. Extra emitters jump that payload to
nearby hostiles (a conductive chain). A well fused into it multiplies the
graviton pull — the core becomes a moving singularity — rather than placing a
second static well. Cryo, shock, void, slow, dazzle are whichever payload the
other loadout already is.

The form itself occupies no capacity. Capacity is what a trigger charges to
turn one throw into several; the graviton core occupies the **essence
reservoir** instead, at 28 a shot -- enough that a Mk I will fire it three
times and then sit empty. Socketing Echoing onto it is when the array budget
shows up, and that is also when overheat starts to matter.

The visual is `Arc_Hazd_Flail`, cloned from `PointGravHazard_SM` (empty node,
particle component intact). Impacts place `Arc_Expl_Bloom_Sm`. Wrapped bodies
reuse the tether hooked shader. There is still no rendered chain — Starfield has
no `RFCT` records — so the graviton core and the bodies it has wrapped are what
you see.

### What the chain looks like

There is no chain. That is a limitation of the engine rather than an omission:
**Starfield ships no `RFCT` records at all**, so there is no `VisualEffect` form
to play between two points the way a beam or a rope would be built in an older
Bethesda engine. `VisualEffect.Play()` exists in the Papyrus API and takes an
`akFacingObject` argument that would be exactly right for a tether, but nothing
in the game files can be passed to it. Drawing an actual chain would mean
authoring and shipping a mesh.

What is available is an effect shader on the hooked body, and that is what the
tether uses:

| Shader | Cloned from | When |
| --- | --- | --- |
| `Arc_EFSH_Hooked` | `ReconTargetingFXS` | The whole time a body is on the chain |
| `Arc_EFSH_Reel` | `ArtifactPower_EarthboundFXS` | Layered on top while the winch is pulling |

So you can see which targets are hooked, and see the moment the chain takes
hold of them. Both are clones authored into `ArcaneConduit.esm` rather than
references to the vanilla records, so their `DNAM` parameters can be retuned
without touching the master — `DNAM` is 97 undecoded bytes, but bytes 4–7 differ
between these two exactly as an RGBA fill colour would (`ff8040` versus
`ffffff`), which is the obvious place to start. Point `sHookedShader` and
`sReelShader` at any `EFSH` EditorID, or blank them to disable.

Shaders play until something stops them, so every one is tracked per link and
stopped when the link leaves the chain for any reason — expiry, death, walking
out of `fBreakRange`, or a re-cast. They are also played with a finite duration
equal to the tether's remaining life, so a body that somehow escapes the
bookkeeping stops glowing on its own rather than for the rest of the save.

Beyond the tether, the mod ships **no custom art of its own** — no meshes,
textures or sounds. Everything is a clone of a vanilla record, and a clone
carries the original's art: the Conduit is an `InflictorPistol`, the bolt is a
`ParticleProjectilePistol` with a `ParticleFuseLightExplosion`, and each spell
inherits the hit art and shaders baked into its archetype's MagicEffect `DATA`
block. One consequence worth knowing: nine archetype templates cover all 51
spells, so two spells sharing an archetype are visually identical. Emberlance
and Rimeshard read as fire and frost only in their names.

### Papyrus natives — `arc_conduitbridge`

| Native | Returns | Purpose |
| --- | --- | --- |
| `IsPluginActive()` | Bool | DLL loaded, enabled, and AVIF resolved |
| `GetEssence()` | Float | Current reservoir level |
| `GetMaxEssence()` | Float | Configured ceiling |
| `GetEssencePercent()` | Float | `0.0`–`1.0`, for a meter widget |
| `TickEssence(seconds)` | Float | Regenerate by elapsed time, clamped |
| `SpendEssence(amount)` | Bool | Gated spend — refuses if too low |
| `DrainEssence(amount)` | — | Flooring drain — always succeeds |
| `ApplyCastStrain()` | — | Applies the configured per-cast cost |
| `RefillEssence()` | — | Refill to ceiling (debug / new game) |
| `GetTetherCount()` | Int | Bodies currently hooked by the chain |
| `GetTetherChains()` | Int | Tethers per body (the cast's projectile count) |
| `IsReeling()` | Bool | Chain is winching right now |
| `SetReelHeld(held)` | — | Reel from a hotkey instead of the sights |
| `ReleaseTether()` | — | Let go of every hooked body |
| `UpdateTether(seconds)` | — | Fallback tick; ignored when the plugin self-ticks |
| `GetFlyingBodyCount()` | Int | Bodies being watched for an impact |
| `GetBloomCount()` | Int | Emberbloom bolts currently in the air |
| `GetFieldCount()` | Int | Fields and wells currently standing |
| `GetFlailCount()` | Int | Graviton cores currently out on a tether |
| `GetConduitRank()` | Int | Installed mark number; `1` when unset |
| `GetCapacity()` | Float | Capacity a single loadout may occupy |
| `GetFusionCapacity()` | Float | Capacity a fused pair may occupy |
| `GetCapacityUsed()` | Float | What the live loadout occupies now |
| `IsFusionUnlocked()` | Bool | Whether this rank can fuse at all |
| `GetActiveLoadout()` | Int | Which loadout is live |
| `SetActiveLoadout(bank)` | — | Make a loadout live from script |
| `CycleLoadout()` | Int | Switch, returning the new live loadout |
| `GetLoadoutCount()` | Int | How many loadouts exist |
| `DescribeLoadout(bank)` | String | One-line summary of a loadout |
| `DescribeFusion()` | String | The mutation the pair would make, or why not |
| `DescribeBindings()` | String | Current keys, in words |
| `IsFusionHeld()` | Bool | Modifier held long enough to fuse |
| `IsInputLive()` | Bool | Whether the input hook is receiving keys |
| `GetHeat()` | Float | Current heat |
| `GetHeatPercent()` | Float | `0.0`–`1.0`, for a HUD bar |
| `IsOverheated()` | Bool | Tripped and refusing to cast |
| `IsSearing()` | Bool | Hot enough to be burning the player |
| `VentHeat()` | — | Dump all heat (bench, coolant, console) |
| `GetMagitechSocketCount()` | Int | Filled alchemical launcher sockets (0–3) |
| `GetMagitechSocketReagent(slot)` | String | Reagent in socket 0–2, or empty |
| `DescribeMagitechSockets()` | String | `Sockets: fire / frost / —` |
| `DescribeMagitechMix()` | String | `Grenade [impact]:` / `Sphere [timer]:` mix plus predicted products |
| `MagitechLoadNextSocket()` | Bool | Load the next unused inventory reagent |
| `MagitechCycleSocket(slot)` | Bool | Cycle that socket through inventory reagents |
| `MagitechClearSocket(slot)` | — | Empty one socket |
| `MagitechClearSockets()` | — | Empty all three |
| `MagitechSetSocketReagent(slot, id)` | Bool | Load a named reagent from inventory |
| `GetMagitechCandidateCount()` | Int | Unique inventory reagents the mixer will accept |
| `GetMagitechCandidateReagent(i)` | String | Candidate reagent id |
| `GetMagitechCandidateName(i)` | String | Candidate item editor id |
| `MagitechHoldsLauncher()` | Bool | `Arc_Weap_MagitechLauncher` is equipped |
| `MagitechSphereMode()` | Bool | Bouncing sphere vs grenade |
| `MagitechToggleSphere()` | Bool | Flip sphere mode, returning the new value |
| `MagitechSetSphere(on)` | — | Force sphere / grenade |
| `MagitechFuseMode()` | String | `impact` / `timer` / `proximity` |
| `MagitechCycleFuse()` | String | Next fuse mode, returning the new value |
| `MagitechSetFuse(mode)` | — | Force impact / timer / proximity |
| `MagitechHoldsCaster()` | Bool | `Arc_Weap_Conduit` equipped (not the launcher) |
| `GetMagitechStoneCount()` | Int | Filled spellstone sockets |
| `GetMagitechStone(slot)` | String | Magi-Tech SPEL editor id in that socket |
| `DescribeMagitechStones()` | String | `Stones: ChaosBolt / —` |
| `MagitechLoadNextStone()` | Bool | Load the next unused Magi-Tech SPEL |
| `MagitechCycleStone(slot)` | Bool | Cycle that socket through Magi-Tech SPELs |
| `MagitechClearStone(slot)` | — | Empty one stone socket |
| `MagitechClearStones()` | — | Empty all stone sockets |
| `MagitechSetStone(slot, edid)` | Bool | Socket a named Magi-Tech SPEL |
| `GetMagitechStoneCandidateCount()` | Int | Magi-Tech SPELs that can fill a stone |
| `GetMagitechStoneCandidate(i)` | String | Candidate editor id |

The bridge script **must** carry the `Native` flag
(`Scriptname arc_conduitbridge Native Hidden`) or the Papyrus compiler rejects
the declarations. `verify.py` parses both the `.psc` and `VmBridge.cpp` and
diffs the two lists, because a native declared on one side but not the other
fails silently at runtime rather than erroring.

### Capacity and rank

Capacity is how much spell the emitter array can physically hold at once. It is
not the same thing as essence: essence is what a cast *spends*, capacity is what
the hardware can *contain*. A spell you cannot afford to cast is still a legal
loadout; one that overruns capacity is not a loadout at all.

It scales with the device, not the player. Denser emitter lattice, better
stabiliser, wider essence channel — a wizard having read more books does not make
a capacitor bigger, and gating a machine behind a skill would contradict the
premise. Rank lives on `Arc_AV_ConduitRank` so it can come from a research
project, a bench, a quest reward or `player.setav` with no plugin change.

| Rank | Capacity | Fused (×1.5) |
| --- | --- | --- |
| Mk I | 250 | — (fusion unlocks at Mk III) |
| Mk II | 420 | — |
| Mk III | 750 | 1125 |
| Mk IV | 1250 | 1875 |
| Mk V | 2100 | 3150 |

Echoes-style tiny tables (1–5 or 24–96) collapse every mod into the same few
breakpoints. This ladder is a **budget system** with granular resolution for
combinatorial grids. Live values live in `sRankCapacities`. Ranks past the end
clamp to the last entry. Unset reads as rank 1.

Capacity lives on **elements, modifiers, and triggers**, not on the base spell.
A form rune sockets for free; what it occupies is the essence reservoir, which
is why Ball and Chain costs 28 essence and 0 capacity. The moment you hang
`Echoing` on it the array has to hold four copies of that pattern, and that is
when the large trigger bill lands (bands: Basic 80–200, Advanced 200–450,
Chaos 450–900, Cataclysmic 900–1500). Modifiers use Minor 10–40 / Medium 40–120 /
Major 120–300 / Exotic 300–600. Drawbacks hand capacity back so an expensive
trigger still fits.

**Negative capacity is the balancing mechanism.** Drawback runes hand budget
back, which is how a loadout too big for the array gets fitted. You pay for the
emitter you cannot afford by accepting that it will cook you, waste essence, or
occasionally misfire:

| Rune | Capacity | Cost |
| --- | --- | --- |
| `Lossy` | −40 | 1.35× essence |
| `HeatLeak` | −85 | 1.6× heat |
| `Unstable` | −140 | +12% misfire |
| `Backlash` | −220 | 1.5× heat, 1.15× essence, +8% misfire |

There are limiting *triggers* too — `Sluggish` returns 140 capacity for a branch
that only lands after four and a half seconds.

One subtlety in the loader: a pure drawback rune changes no cost, adds no spell
and grants no projectile, so the "this modifier does nothing" guard had to be
taught that a capacity trade counts as an effect. Otherwise exactly the runes
this system is built around would be discarded as typos.

### Dual casting is a mutation, not two casts

Holding the modifier and firing does not cast both loadouts. **The live loadout
supplies the element and the stored one supplies the delivery**, so fusing a fire
loadout into a chain one gives you chains that burn — not a chain and a separate
fireball next to it. Two casts together is just a louder trigger pull; a mutation
is a spell neither loadout could produce alone.

This needs no hybrid records whatsoever, because the grid already keeps those two
things apart. A *delivery* is a spell carrying a behaviour keyword that a module
in this plugin flies or hooks (`Arc_Behavior_Chain`, `Arc_Behavior_Bloom`); an
*element* is a payload spell applied to whatever that delivery touches. Fusing
re-points the second at the first. The alternative — authoring a record per pair
— would need over a thousand for fifty spells, each needing retuning whenever a
spell changed.

Making that work required one change to ordinary casting too. Previously every
spell in a branch was dispatched independently, so a fire payload on a chain
branch picked its *own* target and burned somebody the chain never touched. Now,
when a branch's primary is a delivery, the rest of the branch is handed to it as
payload — so the element lands on the bodies the chain actually hooked. Elements
mean something on chain and bloom branches now whether you fuse or not.

The mutation is **directional**, which is worth knowing while playing: tap the
switch key and fusing the same two loadouts the other way round is a genuinely
different spell. Chain-live fused with fire-stored is a fireball mutated by the
chain's payloads; fire-live fused with chain-stored is burning chains.

Triggers match Echoes of Mystralia Memories by *condition*, not by extra
records. `OnSpawn` is Rolling Stone / Spiraling Rage (the branch fires the
moment the parent exists). `OnImpact` is Cruel Thorns (the branch is whatever
you hang on it — ice fragments if that branch is a cryo bolt). `AfterRange` is
the tutorial boomerang: the farther the parent actually flies, the more times
it procs, up to three. `Orbiting` is Self-centered — extra projectiles on
whatever delivery sits above it, billed as capacity.

### Motion and contact rules — `Flight` and `Wave`

Some archetypes cannot be a catalog entry, because what makes them interesting
is *how they move* or *what contact does*. A ricochet is not a payload. Those
are the two modules below, and they add ten behaviour verbs.

**`Flight` — point-mass rounds.** Three motion rules and three contact rules
share one integrator, because that is all they differ by. Every round prices
its hit the same way the chain and the flail do:

```
E      = 1/2 * m * v^2
damage = E * fEnergyToDamage
```

That single line is the answer to "fast things should hit harder": energy goes
as the **square** of velocity, so a round arriving twice as fast lands four
times as hard with no damage table involved, and drag bleeding `v` over a long
flight is a real cost rather than a balance fudge.

| Keyword | Rule | What it costs |
| --- | --- | --- |
| `Arc_Behavior_Spiral` | Corkscrews around its heading | Time to target, for a much wider swept column |
| `Arc_Behavior_Homing` | Steers at a capped turn rate | Can be out-turned, so it is guidance not a hit |
| `Arc_Behavior_Orbit` | Circles the caster, grinding | No reach at all; per-body hit cooldown |
| `Arc_Behavior_Pierce` | Crosses bodies and continues | 22% of speed per body, so a deep line ends soft |
| `Arc_Behavior_Bounce` | Ricochets: simulated hops to the next hostile; gun PMIS uses grenade `kBounce` | Keeps 82% of speed → 67% of energy per bounce |
| `Arc_Behavior_Cluster` | Fractures into fragments | Fragments **divide** the parent's energy |

**Nothing in this family can create energy**, and that is the rule that keeps
it honest. A bounce keeps a fraction of its speed, a pierce loses a fraction,
and a cluster divides what it had — `N` fragments each leave at `v/√N`, so the
total is unchanged. No chain of splits and rebounds delivers more than the cast
paid for. Raising `uClusterCount` makes a cluster wider and *softer*, never
stronger.

**`Wave` — geometry with a clock.** A beam is a held line; a pulse is an
expanding shell. Pull and push are force along that same line. The pulse is
the more interesting one physically:

```
damage(r) = E * fEnergyToDamage * (r0 / r)^2
```

Its energy spreads over the shell's surface, and a sphere's area goes as the
square of its radius, so the falloff is an **inverse-square law** rather than an
authored curve. That gives it a character nothing else here has: devastating in
a doorway, nearly nothing by the far wall, no cliff in between.

A beam delivers *power* — energy per second — so its damage integrates over the
tick interval and the total over a second is identical at 30fps and 144. On the
player it is a **held current**: the line lives while the trigger is down and
dies when you let go (a tap still cooks for `fBeamMinDuration`). Essence per
second is the running cost; `fBeamDuration` is a maximum, not a fire-and-forget
clock. Auto-fire coalesces into one line. NPCs keep the old duration timer. It
ticks on an interval rather than per frame, and that is a constraint, not an
optimisation: its damage is a rate and integrates over any step, but its
*payload* is a SPEL, and casting one sixty times a second would flood the VM.
So the interval is the cadence at which the mutation element lands.

**Cloak — an aura that rides you.** TES `CloakEffect` still exists in the exe,
but it applies *spell* magnitude to whoever enters an aura. Combat here is guns,
so wrapping that pipeline would cook nobody. `Arc_Behavior_Cloak` is the rewrite
Ward already did for TES wards: a shroud that follows the caster, ticks hostiles
in a radius, and pays kinetic DPS plus dual-cast payloads on `fTickInterval`.
One shroud; recast replaces. Extra emitters widen as √N and thicken power
linearly. Distinct from Field (a place you throw) and Ward (a parry plate).
Iron sights hold it open by paying essence — leftover TES concentration, not a
second module. An empty reservoir snaps it. `Stormshroud` and `Cindershroud`
are the catalog runes.

**Slow time — a dilation bubble that rides you.** TES `SlowTimeEffect` still
exists in the exe, but it writes the calendar clock and an ImageSpace modifier.
Havok, ships, and the camera drink from that clock, so wrapping it would desync
the sim. `Arc_Behavior_SlowTime` is the rewrite: a bubble that follows the
caster and multiplies *plugin* dt — Flight rounds and Motion carries crawl;
hostiles in the radius walk slow. You keep your own proper time. One bubble;
recast replaces. Extra emitters widen as √N and deepen the dilation as
scale^√N, floored at `fMinScale`. Distinct from Chronofield (a thrown Field)
and DimRift (a warp mouth). Vanilla gun PMIS are Havok-owned and are not
scaled. Iron sights hold it open by paying essence. `Clockveil` is the catalog
rune.

**Pull / push** are the same muzzle line with a force field. `Arc_Behavior_Pull`
reels bodies toward the caster; `Arc_Behavior_Push` shoves them along the aim.
Impulse is per second (the same units as a well), applied every frame through
`Motion`, and extra emitters stack the force on one ray. Damage is the
collisions `Kinetics` prices — tag `Beam` as well if you also want the kinetic
DPS. This is the cutter / beam-gun analogue: force along a sampled ray, not a
wrapped `BeamProjectile` and not a per-shot write of `BGSProjectileData::force`.
`Gravlance` and `Pressurejet` are the catalog runes.

**Two bounce paths.** Simulated Flight hops still come off *bodies*, not walls
— that integrator has no world raycast. The **gun PMIS** is different: a Bounce
loadout (or a ShotPatch ricochet flag) sends the live missile through the same
`ProcessImpacts` path grenades already use (`IsGrenadeProjectile` +
`ImpactResult::kBounce`), so it reflects off the Havok contact normal the
engine filled. Beams and pulses still are not stopped by geometry, which is why
both are given short ranges by default.

### Physics-grounded deliveries

Fantasy names, real verbs. Dual-cast only mutates when one loadout is a
*delivery* (bloom, chain, field, well, flail, flight, wave, ward, cloak, slowtime) and the
other is an *element* (a payload with no behaviour of its own). These base runes
exist so each school has a shape that can carry someone else's payload:

| Family | Delivery | Physics | Fuse an element to get |
| --- | --- | --- | --- |
| Pyrolysis | Emberbloom, Cinderwell, Burnfence, Cindershroud | confined plasma, residual heat | fire chains, plasma spiral, burning sink, a burning aura |
| Cryonics | Cryobloom, Cryostorm | endothermic extraction | frost links, cryo shock, freeze bloom |
| Voltaics | Stormweb, Thunderfield, Stormshroud | dielectric breakdown | arc web, thunderclap, lightning on a well, a charged aura |
| Atmospherics | Gustbloom, Shearwell | pressure gradients, vorticity | sonic bloom, tornado core, air cutter |
| Phasics | Voidbloom, Abysswell, Chronofield, Clockveil | dark-sector coupling, vacuum, frame dragging | dark ray, void spiral, chrono bubble, a dilation that rides you |
| Kinetics | Massbloom, Quakefield | inertial dump, seismic coupling | mass driver, quake zone |
| Gravitics | Gravity Well, Nullfield, Vacuum Collapse | gravity gradients, inertia stripping | force lance, anti-mass bubble |
| Bindings | Anchorchain, Ball and Chain | tethers and centripetal force | fire chains, frost links, void links |

The `Flight` and `Wave` runes fuse the same way, and they are where a mutation
reads most clearly, because the shape survives the fusion intact:

| Rune | Verb | Fuse an element to get |
| --- | --- | --- |
| Quantum Spindle, Razor Disk | spiral | a burning corkscrew, a frost saw |
| Dark Matter Ribbon | homing | a seeking arc, a time-lag ribbon |
| Sentinel Motes | orbit | a burning ring, a chilling one |
| Void Needle, Mass Driver Pellet | pierce | a line that burns everyone it crosses |
| Ricochet Arc | bounce | fire, frost or void that rebounds |
| Cryo Shard Cluster, Exotic Burst Pod | cluster | fragments carrying anyone's element |
| Solar Lance | beam | a held line of whatever you stored |
| Sustained Arc | beam | a voltaic current you have to keep holding |
| Stormshroud, Cindershroud | cloak | a burning or charged aura that rides you |
| Clockveil | slowtime | a dilation bubble that rides you |
| Gravlance | pull | a tractor along your aim |
| Pressurejet | push | a firehose along your aim |
| Thunderclap, Inertial Shock | pulse | a cryo shock, an abyssal front |

No hybrid records. Emberlance stored as the element into Stormweb is fire
chains; Stormweb stored into Emberlance is a plasma bolt that also arcs.
Same two runes, opposite mutation.

Projectile counts superpose across the fusion, and both behaviours already read
that count as a physical quantity — parallel tethers for the chain, packed fuel
for the bloom — so a fused cast is measurably harder rather than nominally
stronger.

**One honest limit.** "Chains inherit fire damage" is delivered by casting the
fire payload on every hooked body, not by editing the chain's own damage type. A
`SPEL`'s magnitude lives in its `MagicEffect`s and has no supported runtime edit
— the same constraint modifiers already work around. The victims burn, and they
burn because a burn spell was applied to them.

### The keys, and why they are hooked

Starfield hands mods no key state at all. Papyrus has no `RegisterForKey`, no
`OnKeyDown`, no `IsKeyPressed`; Bethesda's own `ScanTempleScript` carries the
comment *"we'll need a way to check if you have the scanner up or not"*. On the
C++ side the input singletons have no class headers and the `PlayerControls`
event sources are unmapped placeholders in this build.

So the plugin reads input itself, by hooking one virtual —
`BSInputEventReceiver::PerformInputProcessing` — on two singletons whose
addresses *are* mapped, and watching the event queue go past. `IsInputLive()`
reports whether that worked, because a dead binding and a key nobody pressed are
otherwise indistinguishable from script.

Default bindings, both rebindable in `[DualCast]`:

- **Hold middle mouse, then fire** — fuse. Middle mouse because it is reachable
  without letting go of movement or aim, which a hold-while-firing binding has
  to be. A deliberate hold of 0.35s is required so brushing the button does
  nothing.
- **Hold middle mouse, tap Z** — switch loadout.

Z is deliberately *chorded* rather than taken outright. Z is the hand scanner,
and a mod that quietly stole it would be trading one feature for another. With
the modifier down it is ours and the scanner is suppressed via the engine's own
disabled-event flag; without it, the scanner works exactly as the game intends.

Fusion is gated at rank 3 by default, so dual casting is a progression unlock —
a rank 1 Conduit casts normally but cannot mutate. A fused trigger pull below
that rank, or with an empty second loadout, falls back to a plain cast rather
than failing, so the weapon never simply stops working.

### Overheat

What makes fusion a decision rather than a free upgrade. Heat is charged against
**capacity used**, not per cast, so the punishment tracks how much spell was
forced through the array — a fused pair of heavy loadouts cooks the weapon while
two light ones barely warm it. A flat per-cast tax would stop mattering the
moment you could afford it.

```
heat   += capacityUsed * fHeatPerCapacity * drawbackMultiplier
decay   = fDecayPerSecond, but only after fDecayDelay of not casting
trip    at fMaxHeat -> locked out, one-off damage
restart when cooled to fRestartFraction * fMaxHeat
sear    above fSearFraction * fMaxHeat, damage per second while held
```

Ordinary casts generate no heat by default (`fNormalHeatFraction=0.0`): the
weapon is meant to be usable indefinitely in its normal mode, and heat is the
price of overclocking it rather than of firing it.

The decay *delay* is load-bearing. Without it a player firing at any realistic
rate bleeds heat off between shots and never reaches the ceiling at all.

Two places where the obvious formula was wrong and is deliberately not used:

- **Instability** is documented as `capacityUsed / rankCapacity` as a
  percentage. Read literally that makes a legal, fully-packed loadout misfire
  *every single time*, which would put the top of the budget out of reach rather
  than making it risky. Instead nothing happens below `fInstabilityThreshold`
  and the chance ramps from there to `fInstabilityAtCapacity` at full load.
- **The restart line** is capped below 1.0. At 1.0 the Conduit would have to
  cool to the very line that tripped it, and would never come back.

A misfire spends the essence *and* the heat and delivers nothing — arguably worse
than a clean cast, since the energy went nowhere useful. Nothing is refunded,
because that is the risk the drawback runes were paying for.

## Install

The build writes straight into the live game folders, so a normal build is
already "installed". What remains is enabling the plugin.

1. **Enable the plugin.** In `%LOCALAPPDATA%\Starfield\Plugins.txt`, the entry
   must be prefixed with `*`:

   ```
   *ArcaneConduit.esm
   ```

   Without the `*` Starfield lists the plugin but does not load it. If you use
   a mod manager, enable it there instead so the manager does not overwrite
   the file.

2. **Loose file loading.** Required for `Data\Scripts\arc_conduitcontroller.pex`.
   Already present in `Documents\My Games\Starfield\StarfieldCustom.ini`:

   ```ini
   [Archive]
   bInvalidateOlderFiles=1
   sResourceDataDirsFinal=
   ```

Files this mod owns:

```
Data\ArcaneConduit.esm
Data\Scripts\arc_conduitcontroller.pex
Data\Scripts\arc_conduitcast.pex
Data\Scripts\arc_conduitbridge.pex
Data\SFSE\Plugins\MadScience.dll
Data\SFSE\Plugins\ArcaneConduit.ini
```

## Testing

Because the Conduit is a real weapon, the console is enough to test the whole
loop without crafting:

```
help Arc_Weap_Conduit 0
help AmmoParticleFuseLight 0
player.additem <conduit FormID> 1
player.additem <fuse cell FormID> 20
player.getav  <Arc_AV_Essence>
```

The leading `FE` on disk is the small-master prefix; in-game it remaps to the
plugin's load-order index (`01` when ArcaneConduit is first after Starfield).
`help Arc_Weap_Conduit` in console shows the resolved FormID.

Expected behaviour:

- Firing decrements the Essence charge count.
- At zero charges the Conduit refuses to fire (engine ammo gating).
- Waiting restores charges up to one magazine while the Conduit is carried.
- The Conduit appears at a weapon workbench with mod slots available.
- With `VerboseLogging` on, `[ArcConduit]` lines appear in the Papyrus log.

To test Anchorchain specifically, put the rune on the grid and fire at a group,
then hold zoom. With `bVerbose=1` the SFSE log narrates the whole chain — the
solved impulse per link, how many chains pulled, and every impact it prices:

```
[Chain] link 2: stretch 500u, mass 80.0, x2.0 chains, v 900.0, J 72000, E 32400000 -> 20.3 launch damage.
[Tether] 3 link(s) on 2 chain(s), attached for 10.0s. Aim to reel.
[Impact] 'Spacer' slammed at 810u/s (peak 900), mass 80, E 26244000 -> 65.6 damage.
[Impact] 'Spacer' struck 'Ecliptic Mercenary': mass 80 vs 84, share 0.49 -> 20.8 damage.
```

Note the `x2.0 chains` and the `v 900.0` it produces: two tethers at a 500-unit
stretch each solve to 450 u/s, and superposing them gives 900 — which is four
times the energy one chain would have delivered.

## Spell designer

The catalog `ArcaneConduit/spells/catalog.json` is the source of truth for every
base rune. The designer compiles it into `Arc_MGEF_*` effects, `Arc_Spell_*`
records, behavior keywords, and the `[Spells]` block in `ArcaneConduit.ini`.

```powershell
python ArcaneConduit\tools\spell_design.py list
python ArcaneConduit\tools\spell_design.py show Anchorchain
python ArcaneConduit\tools\spell_design.py validate
python ArcaneConduit\tools\spell_design.py add --id Foo --name Foo --school Voltaics --archetype arc --cost 12 --desc "..."
python ArcaneConduit\tools\spell_design.py compile          # catalog -> ESM + INI
```

A new hostile bolt is a catalog entry plus `compile`. New *behaviors* (chain,
self) still need a plugin keyword handler.

## Building from source

```powershell
# 1. Catalog -> records -> Data\ArcaneConduit.esm  (also patches [Spells] INI)
python ArcaneConduit\tools\spell_design.py compile

# 2. Semantic verification
python ArcaneConduit\tools\verify.py

# 3. Papyrus -> .pex, deployed to Data\Scripts
ArcaneConduit\Papyrus\compile.bat
```

`build.py` is safe to re-run; it regenerates the plugin from scratch each time.

> If `build.py` fails with `PermissionError` on the `.esm`, an xEdit host is
> holding the file open. Kill any `SF1Script64.exe` / `xSFEdit64.exe` process
> and retry.

## Toolchain

| Tool | Purpose |
| --- | --- |
| `tools/sfplugin.py` | Plugin reader/writer. Round-trip verified byte-identical on 1973/1973 real records. |
| `tools/index.py` | Cached record index over `Starfield.esm` (3.83M records, ~34 s cold, instant warm). |
| `tools/spell_design.py` | Spell catalog CLI: list / show / add / validate / compile. |
| `tools/build.py` | Generates `ArcaneConduit.esm` from master templates + the catalog. |
| `tools/verify.py` | Semantic checks — proves the records say what was intended. |
| `tools/validate.py` | Structural validation of any plugin. |
| `tools/probe_vmad.py` | Decodes real `VMAD` script attachments. |
| `tools/probe_qust.py` | Finds minimal script-host quests. |

### Verification status

- Structural validation: **passing** (12 groups, 133 records, 54837 bytes).
- Semantic verification: **1339/1339 checks passing** (includes Papyrus/C++ native
  parity).
- SFSE plugin: builds clean with `set_warnings("allextra")`; both
  `SFSEPlugin_Load` and `SFSEPlugin_Version` confirmed exported via `dumpbin`.
- Independent xEdit check: header, groups and records parse correctly through
  xEdit's own SF1 definitions (`xedit-assist header` / `records`).

## Notes on the binary format

Facts established empirically against `Starfield.esm` rather than assumed —
each one had a plausible-but-wrong alternative:

- Record **and** group headers are both 24 bytes.
- A record's `dataSize` field **excludes** its own header. (An existing script
  in this repo added 16 to it, producing plugins that claim the wrong length.)
- Subrecords use a `uint16` length, with `XXXX` carrying a `uint32` override
  for payloads above 64 KB.
- `Starfield.esm` is localized, so cloned `FULL`/`DESC` subrecords hold a
  4-byte string-table ID. This plugin is **not** localized, so every such
  field is rewritten as inline UTF-8 or the game would render 4 bytes of
  garbage as the item name.
- `VMAD` object properties in `objectFormat 2` are ordered
  `(uint16 unused, int16 alias, uint32 formID)` — the FormID comes **last**,
  not first.

---

## Repository notes

Not in git (see `.gitignore`): built plugins and archives (`.esm`, `.ba2`,
`.pex`), all generated or binary art (images, meshes, textures, audio),
`audio/extracted/` (game audio), third-party exports (`assets/ImportedSpellSources`,
`assets/MagiTechExport`), reference images, tool caches, logs and scratch files.
Rebuild outputs with the scripts in `tools/`; they stage into `../Build`.
