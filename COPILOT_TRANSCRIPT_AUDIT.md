# Copilot transcript audit — missing / partial content

Source: `Magitech mod.txt` (Copilot chat export, 26,430 lines). Audited 2026-11-09 against
`SFCoreFixes/plugins/ArcaneConduit`, `ShipWeaponPowers`, `FluidProbe`, docs and canvases.
`Tx` = transcript line. Paths: `AC/` = `SFCoreFixes/plugins/ArcaneConduit/src/`,
`SWP/` = `SFCoreFixes/plugins/ShipWeaponPowers/src/`, `FP/` = `SFCoreFixes/plugins/FluidProbe/src/`.

Roughly 85% of the user's ideas are implemented. Everything below is what is not.

## MISSING — no code at all

### Spells / spell system (ArcaneConduit)
| Tx | Idea |
|---|---|
| 7357 | **Explode-on-death mod** — kill turns body into energy-filled corpse; blast scales with body size. (Only a stand-in note in `host-of-chains-design.canvas.tsx:152`.) |
| 8196 / 8418 | **Gun "firing-geometry hex"** — a separate hex linked one-way to the core base-spell slot (offset/spread/range bias/tint), not counted against the 5x5 mod/trigger grid. |
| 12074 | **Corrupted grid parts** — nodes with a CorruptionID (Fractured, Parasitic, Chaotic, Inverted, Overclocked, Void-Touched, Rift-Scarred, Metallic, Frostbite, Plasma-Warped) that mutate results. Only an audio flavour exists (`AC/Audio.cpp:1815`). |
| 21490 / 21609 | **Dual-cast priming residue** — secondary hex releases its priming behaviour weakly on projectile destroy/expire (~0.45 scale, x0.75 if destroyed, cap 3/caster). |
| 21182 | **Dark orb (Tree of Savior)** — drifts up while emitting a growing aura, auto-anchors after distance/time, shrinks as energy drains, final burst. `ShadowVortex` kOrb is only a straight-line growing anchor. |
| 21350 | **Spiralling vortex** — pierces while spin decays → seeks nearest surface → dark hazard pool; nebulous-field fallback if no ground. |
| 23052 | **SurfaceSpell delivery** — energy rides floors/walls (Skimming Wave, Climbing Ribbon, Bouncing Trace, Anchor Trail), energy budget, residue trail. |
| 23206 | **Ground spike wave** — ground-travelling wave that erupts spikes at detected enemies (8 m/s, 3.5 m detect, 35° cone, 0.6 s spike, 1.2 s per-target CD). |
| 23564 | **Chaotic Ember** — fireball splits on impact or below a speed threshold (6 m/s for 0.35 s) into 4 ground-moving targeting fire walls sharing a 160 energy pool; leaps (18 energy) to cross gaps; final burst scales with leftover. |
| 23759 | **Shadow Wave** — surface wave building darkness charge in low light, shadow spikes, Shadow Mark. |
| 23916 | **Ice Spike Wave** — cutting spikes, cold leech raising wave charge, freeze threshold, shatter. |
| 19215 | **Stellar Hermit set (12 spells)** — Stellar Shards → Iron Conflux meteor (lightning as % of remaining hull), Magnetic Ascension, Celestial Lattice, Auroral Mantle, Pulsar Snare, Comet's Maw, Gravity Bloom, Nebula Wisp, Starforge Pulse, Void Lantern, Celestial Communion. Only a catalog row `ArcaneConduit.ini:4466`. |

### Physics chain (19415–20917) — absent end to end
| Tx | Idea |
|---|---|
| 19415 / 19567 | **Friction heating + speed ignite stages** authored in mesh (cold → warm → incandescent → molten → overheat, optional fragmentation). |
| 20548 | **Wind from heat/cold vs a median** — hot = updraft, cold = downdraft; fragment = outward burst, coalesce = inward collapse. |

### Biometal ships (ShipWeaponPowers)
| Tx | Idea |
|---|---|
| 9082 | **Leviathan 97% collision-damage reduction + weapon-damage nerf.** Code has `ramMul=1.15` (`SWP/Transcendence.cpp:486`); `crashOutMult` parsed but unused. |
| 15558 / 16924 | **Feral state** when over mutation capacity (only adds instability now). |
| 18373 | **Essence Sap** — 1% of damage dealt stored (cap 5% max hull), heals 10% max hull/s, blocks other hull regen. |

## PARTIAL — module exists, specific behaviour missing

### Spells / spell system
| Tx | Module | Missing |
|---|---|---|
| ~~127~~ | DualCast | **FIXED 2026-11-09**: fused casts now burn `uAmmoCost` extra fuse cells (`Essence::SpendCells`); refused before essence if short. |
| 127 / 278 | DualCast keys | You wanted hold-Z = dual-cast, Z = swap. Code uses middle-mouse modifier + modifier+Z (Z is the hand scanner). Rebind `uModifierKey=44` if wanted. |
| ~~2191~~ | Triggers | **FIXED 2026-11-09**: when no potential is stored, a trigger takes P% of the root spell's summed magnitude (`[Construct] fSetDamageShare`, `Spells.cpp SetDamageEnergy`). |
| 1519 / 1681 | Schools | You said schools are categories only, but `AC/Amalgam.cpp:316` `ApplySchool` and `Liquid.cpp:428` change stats by school. |
| ~~10470~~ | MagneticTwister | **FIXED 2026-11-09**: pulls loose metal items (WEAP/AMMO, metal-EDID MISC/ARMO/MSTT with a Havok body) into the spin, flings them on collapse (`uMaxLooseMetal`). |
| 13168 / 13736 | ConductorStream (Tesla) | No N-emitter arc-producer fan (sweep/burst/sustain); no `Arc_Spell_ConductorStream` SPEL in catalog (CK record needed). |
| 12845 | ArcPath | Lightning uses overlay proxies, no real dynamic point lights. |
| 10679 | Host (Swarm Vessel) | No mind-transfer to leader, husk body, 0.22 s formation i-frames, teleport-back on cancel/death. |
| 17753 | Audio | Impact sound never samples the hit surface/terrain type; only Hydro and Mortar call `PlayImpact`. |
| ~~9686~~ | Anchorage (Chaos Star System) | **FIXED 2026-11-09**: inbound rift warp requires Starborn (`Anchorage::IsStarborn`, `bRequireStarborn`/`sStarbornKeyword`/`sStarbornPerkFilter`). Only the rift-warp path is gated. |
| 23377 | Vines (BurgeoningGrowth / VineOrb) | No per-tendril surface seeking, two-target tether pull, retract phase, soil/rock/water growth multipliers, fire/acid counters. |
| 24102 / 24289 | Spark volley | No multi-spark projectile; no nerve debuff for organics or "no nervous system" blacklist; no AoE sap into spark charge. `ArcingBolt::HarvestResidue` has no external callers. |
| 22113 / 22528 | Wetness / water mesh flags | No per-mesh/NIF/instance water-repellence or resistance flag; no slip, wet buoyancy, corrosion, wet morphs, collider swaps; one liquid per actor (no blends). |
| 19876 / 20789 | Per-instance mesh data | No hardness field; no per-mesh/instance density, mass, volume, stage-offset overrides. |
| 20114 | Volume on split/combine | Liquid merges conserve mass, but no volume → radius → cross-section recompute; no solid shard split/merge accounting. |
| 20917 | Mesh deformation | No heat/speed-driven deform, per-projectile deform, convex proxy recompute, runtime fracture. |
| 21970 | GPU offload | Only fluids (SPH) run on GPU; no heat/morph/fragment paths. |

### Biometal ships / Nova Drift
| Tx | Feature | Missing |
|---|---|---|
| 8719 | Space whale | Song Beacon, Echo Map, Tail Sweep, Scale Volley, Synaptic Override, Phase Flicker, Gravity Wake, Glide Drift, Aether Surge, Breath Storm (Copilot list). |
| 16999 | Ability cycling wheel | Can't pin/unpin favorites; no radial UI or cooldown display (log only). |
| 17170 / 18742 | Maelstrom | No enemy/projectile push. Deliberately deferred to the Transcendence crossmod (`docs/SPEC-BiometalMutationPool.md:63`). |
| 18078 | Warp Strike | No portal mode; no shields-then-hull `floor(cur*pct)+flat` drain; no targeting/ROF penalty while equipped. |

### Copilot extras (lower priority — not your explicit decisions)
- Portal: thrown-seed and orbiting delivery modes.
- ChaosBalls: orbital-swarm / ground-scatter / rainfall delivery; 0.75x robot tier.
- Shark jaw-corrosion strike, dorsal scale ring, barbed tether spines.
- Nova Drift "Bubble" shield.

## Other Copilot drafts (audited 2026-11-09)

### random dungeon content.txt
| Tx | Status | Gap |
|---|---|---|
| 253 | MISSING | **Hostile dragon boss ship**: lair patrol, phases (territorial → aggressive → enraged → death spiral), breath / roar / void-dive / drones. The Biometal Dragon exists only as a player hull. |
| 1 / 112 | PARTIAL | The Infinite Rift (`AC/RiftDungeon.cpp`) is one pocket cell with jittered refs. **FIXED 2026-11-09 (C++ built; scripts not yet compiled):** threat scaling of pad actor Health/damage by floor and corruption, depth-weighted encounter rolls, boss floor every `uBossEvery` (Riftling + Leviathan, cache opens on kill), seeded tiered loot with count scaling, `sSeedRotation=run/daily/weekly`, new natives `GetRiftDifficulty/IsRiftBossFloor/GetRiftRewardCount/GetRiftSeed`, and the 25 missing Rift declarations restored in `arc_conduitbridge.psc`. Still missing: modular room library and door graph, procedural clutter and lights, chaotic portals linking modules. |

### mesh collision implementation.txt
| Tx | Status | Gap |
|---|---|---|
| 1 | PARTIAL | Silhouette `collision_*` copies follow MorphDrive scale/hide/detach. Missing: skinned/per-vertex collision deformation, BVH refit, runtime convex recompute. Not verified in game that NiAVObject scale resizes the hknp shape. |
| 391 / 399 | PARTIAL | "Collision on all meshes": auto-bind runs only for prop/proj export and the retrofit command. Not covered: weapon, fx, `mag_export` and skinned creature exports; per-bone hitboxes; collision LODs; a "show colliders" debug draw. |
| 202 / 305 | IMPLEMENTED | Spells hit through real collision, not raycasts. Plugin-flown deliveries still use actor-radius tests. |

### dynamic meshes.txt
| Tx | Status | Gap |
|---|---|---|
| 1 | PARTIAL | Runtime creature from donor properties: Amalgam fuses donors' spells and identity. It is not an Actor, has no donor-property → mesh-part library, and there is **no runtime NiNode attach/clone anywhere**. |
| 385 | PARTIAL | Per-shot collision layer and scale exist. Missing: a separate projectile Havok radius, writes to body mass/friction/restitution/damping, and minting new collision primitives (`PlaceKinematicBox` is a stub). |
| 202 | IMPLEMENTED (overridden) | Starbound modifier backend is ported (`MagiTechRuntime`). Mesh swapping was dropped by design (`VisualFx.h:11`), but `spells/catalog.json:659` still mentions "optional NiNode modules" — stale text. |

### expanding starfield magic effects.txt
| Tx | Status | Gap |
|---|---|---|
| 1 | IMPLEMENTED | Effect archetypes expanded from the record dumps (`beyond-skyrim-magic.canvas.tsx`). |
| 166 | PARTIAL | "Beyond Skyrim" list. Missing, mostly marked "next" in the canvas: **tech magic** (door hack, weapon jam, turret hijack, HUD/holo illusion, sensor/lock jam); **ship magic** (orbital bombardment, teleport to ship, ship shield on player, reactor overload, grav-jump/land/dock events); **planet scaling** (magnetosphere EM, toxicity contagion, day-length rituals, trait-gated runes, scan-as-cast); Quantum Echo duplicates; true mind control (Sway only shifts aggression); planetary storms, atmospheric ignition, weather override; biome fauna spawns; temperature-driven fluid phase changes; Actor summons and deployable turrets. |

## Recovery damage found while fixing (not transcript items)
- **Papyrus compiler is zero-filled**: every binary in `Tools\Papyrus Compiler\` (PapyrusCompiler.exe, PCompiler.dll, Antlr3 DLLs, PapyrusAssembler.exe), dated 2026-09-18. Restore by verifying/reinstalling the Starfield Creation Kit in Steam, then run `ArcaneConduit\Papyrus\compile.bat`.
- **`arc_conduitbridge.psc` was missing 82 of the natives `VmBridge.cpp` binds.** All restored 2026-11-09 from the C++ signatures: 264 bound = 264 declared, argument counts match, no duplicates. The deployed `Data\Scripts\arc_conduitbridge.pex` (2026-09-09) still lacks them, so `arc_veildescent`, `arc_hydromeycel` and the Rift scripts fail in game until the bridge is recompiled.

## Notes
- The 7.2 "0.2 ms swap cooldown" is effectively met: swaps are cooldown-free, with a 0.25 s min cast interval.
- 5x5 max is a fixed canvas; rank opens a node budget (max 10–12 nodes), so the full 25 cells are never usable. Confirm that's intended.
- No TODO.md / TODO_MAGITECH.md / canvas mentions any MISSING item, so this transcript is their only record.
