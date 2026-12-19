# Arcane Conduit — things without unique assets

Audit 2026-12-15 (claude-spell-dynforms). "Unique asset" = its own mesh, hazard (HAZD), sound clip or material, as opposed to a shared generic one or none.

Rule (user): spell **mods** (payload tags) use the base spell's assets; their audio is a filter on the base clip. So the payload tags at the end are *by design*, not gaps.

## 1. Sound: 207 sound keys play nothing (biggest gap)

The code calls `Audio::Play("<key>")` for 207 keys across 48 modules. `Audio.cpp` decodes loose files from `Data/Sound/ArcaneConduit/<key>.<wav|flac|mp3|ogg…>` (no archive support). For **every** one of these keys that folder holds only the generation record (`<key>.meta.json`, Stable Audio prompts; 343 records in all), not the audio. The 68 `.wav` files there are other sounds (the `nd_lw*Chamber` sets). If the audio exists in your encrypted store, it was never installed; otherwise it was never rendered.

| Module | Missing clips |
|---|---|
| angel | beam, break, chain, dive, loop, sanctify, summon |
| biometal | pulse |
| breachmark | break, hit, loop, spawn |
| burgeoning | bloom, burst, loop, open |
| chaos | break, hit, spawn |
| cograil | break, hit, loop, spawn |
| cryocrust | break, hit, loop, spawn |
| dragonbreath | charge, collapse, stream |
| drone | launch, loop |
| electricorb | arc, loop, rupture, spawn |
| field | burst, loop, open |
| flamelance | charge, collapse, stream, throw |
| furnacebreath | break, hit, loop, spawn |
| glyph | break, hit, loop, spawn |
| gravtether | break, hit, loop, spawn |
| horology | break, hit, loop, spawn |
| horror | bite, collapse, loop, open, snap |
| hostofchains | loop, open, pulse, snap |
| hydro | loop |
| hydromeycel | death, enzyme, loop, mist, settle |
| impact | soft |
| lane | break, hit, loop, spawn |
| lattice | break, hit, loop, spawn |
| lightning | arc, collapse, hit, loop, spawn |
| magmaorb | crack, lava, loop, rupture, spawn |
| meteor | break, crater, hit, shatter, spawn |
| mine | arm, blast, loop |
| myconidra | bite, drain, egg, escape, feed, hatch, latch, maw, spore |
| orbit | burst, charge, loop, release |
| pilotseal | break, hit, loop, spawn |
| portal | collapse, echo, eject, flux, loop, nanite, open, plasma, rift, scream, snap, surge, temporal, void |
| prism | break, hit, loop, spawn |
| ratchet | break, hit, loop, spawn |
| ratswarm | bite, death, scuttle, spawn |
| repair | corrupt, dump, loop, overflow, pulse |
| rift | collapse, loop, open, shard, transfer, warn |
| robokitten | laser |
| saw | break, echo, hit, loop, overspin, spawn |
| shardball | bounce, react, shard, shatter, spawn |
| spiral | break, crack, hit, icicle, loop, overload, spawn, vortex |
| stake | break, hit, loop, spawn |
| starspike | break, hit, loop, spawn |
| tacticsdash | break, hit, loop, spawn |
| tracernet | break, hit, loop, spawn |
| turret | arm, loop, tick |
| umbra | break, hit, loop, spawn |
| vineorb | charge, hiss, latch, pop, throw |
| watchrune | break, hit, loop, spawn |

Bot runs also log `[Audio] CreateMasteringVoice failed … custom sounds off`, so custom sound is untested even where files exist.

## 2. Base spells with no mesh of their own (meshless: OverlayBurst / debris / VFX clips)

Arcane Anchor Swing (new 12-15: no anchor or chain mesh), Arcing Bolt, Electric Charge, Groundburst, Magnetic Twister, Mini Twister, Spectral Needle Shower, Reflect Energy, Shadow Vortex, Shrinkwarp, Storm, Catch Projectile. Flail's graviton core is not drawn either (debris only).

**Drawn chains:** Anchorchain / Tether, Host of Chains' tethers and the Flail chain show no links between caster and targets (only shaders on hooked bodies).

## 3. No unique hazard (HAZD)

Modules: Catch Projectile, Devouring Chaos, Electric Charge, Energy Leach, Gravity Matrix, Groundburst, Hollow Burst, Magnetic Twister, Needle Shower, Reflect Energy, Shadow Vortex, Shrinkwarp, Storm, Vortex.

Catalog: **326 of 936 spells** have no hazard of their own (core 118, Magitech 109, Humble 96, Opt 3). **153** have no material and fall back to the school default (gel).

## 4. Staged models without parts

Of the segment sidecars in `MadScience/Segments`, only a handful (≈17 proj_/fx_) have real parts; ≈841 are a single `"*"` row that registers nothing, so those spells never break apart in stages (see the stage-wiring memory/audit).

## 5. Added 12-15 and reusing generic assets

- Volatile Corpse: detonation uses `Arc_Expl_Fireburst` (generic); no swelling-corpse effect.
- FusionLook: reuses the `[ConduitVisuals] mat.*` shaders; no `[FusionLook] expl.<material>` rows.
- TriggerPower has 20 school defaults in both INIs. Runtime lookup and visual checks remain open in TODO.md.
- Repair corruption stages: reuse `Arc_Hazd_RepairCorrupt` and the repair_* sounds (which are also in the missing list).
- Creature flight: FogWisp skeleton patched; every other flyer needs a FlyOffset node.
- Elin caster kits reuse the creatures' own Elin spells (fine).
- `ConduitVisuals` (weapon tint) is switched off; GPU particles simulate but are not drawn.
- Priming residue: a scaled runtime copy of the secondary form's own HAZD (fine), no residue-specific look.
- Surface Ride: no rider mesh or ground-scorch decal; the path shows as a trail of the base spell's own hazard scaled to 0.3 (forms without a hazard, about a third, show only the material Trail/OverlayBurst particles (and those are not drawn while ConduitVisuals is off). No travel/climb/leap sounds.

## 6. By design: payload tags (base spell's assets + audio filter)

Seeking, Shadowphase, Twining, Splitter, Forking, Piercing, Lobbing Grenade, Spirally, Hollow Burst, Wildmagic, Cluster Bomb (children keep the parent look), Hydra (has its own turret shell `Arc_Hazd_Hydra`).

## Not gaps (checked)

All 934 per-spell bolt meshes (`ArcaneConduit\Runes\s<hash>.nif`, BoltLooks) are distinct and packed in `ArcaneConduit_SpellVisuals - Main.ba2`.
