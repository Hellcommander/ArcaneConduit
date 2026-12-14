# Arcane Conduit and Starborn powers

The biggest visual difference is how each effect changes during a cast. The installed Starfield assets often pair a simple model or attachment node with different particle files for individual phases. Arcane Conduit has extensive individual geometry but reuses a small number of particle files across its world effects.

## What the local records show

| Power | Starfield records and assets | Implication for Arcane Conduit |
| --- | --- | --- |
| Gravity Well | The deploy effect links projectile 2BACB8 and explosion 2BACB9. They each have a model and particle file. The explosion links an image modifier and hazard 29576E, whose empty node carries gravitywellhazard.psfx. | The mod's Gravity Well already uses that hazard particle. The visible field mesh adds a silhouette. Check the transition from incoming round to implosion to sustained field. |
| Solar Flare | The effect 2C5A81 references casting art, projectile, impact, impact set and burning shader. Casting, flight and impact use three separate particle files. The projectile uses FXAttachNode.nif. | A solid round alone does not provide a charge, bright burst and lingering embers. |
| Phased Time | Casting art 2A0241 uses an attachment node with a casting effect. Active art 2A0242 pairs a distortion mesh with phasedtimeenergy.psfx. | Use a brief start cue and a subtle sustained effect for time manipulation. |
| Reactive Shield | Art object 1BBB0F pairs a dome with casting particles. A separate effect shader is also present. | Check surface coverage and sight lines during shield use. The bolt table alone cannot establish what a self-cast displays. |
| Grav Dash | The animation archive contains 42 matching AF paths with short, medium and long versions. Thirty are first-person and twelve are other human animation paths. A graph table and sparks are separate. | Character movement, projectile appearance and transient particles need separate checks. |

The scan found 23 NIFs under meshes/effects/powers and 74 PSFX files under particles/powers. These directory counts include variants and do not measure active effects. All eight projectile records with the ArtifactPower prefix have particle components. Five use FXAttachNode.nif. An empty or generic node can be intentional.

## Baseline before the particle update

The staged configuration maps 934 round models and 608 world effects. The 608 have distinct position data, material paths and texture path sets. The original hazard components pointed to six particle files.

| Particle | Spell rows | Examples |
| --- | ---: | --- |
| annihilatorround_hazard.psfx | 323 | Water Jet, Tripcharge |
| precognitionground.psfx | 141 | Mini Twister, Watcher's Eye, Seraphim |
| gravitywell.psfx | 59 | Hardpoint |
| hazard_inferno.psfx | 38 | Fire hazard family |
| gravitywellhazard.psfx | 32 | Gravity Well, Tidal Wave |
| antigravitywell.psfx | 15 | Anti-gravity field family |

Prioritize water spray, foam, mist and short-lived surface ripples. Then check whether the visible geometry and the native particles overlap or obscure the player during sustained effects. The updated package replaces these six assignments with 608 pairs of opening and sustained particle systems. They share a sprite material and use distinct timing, velocity, size and color parameters. The hazard layers begin at placement. The runtime also requests a one-shot shader on successful root casts, including spells without a hazard.

## Scope and reproduction

This is a file and record comparison. It excludes native liquid simulation and runtime overlays from the particle counts. No gameplay footage or frame timings were measured. The source package includes reference.py for the installed Starfield.esm and archives, plus audit_world.py for the staged and installed mod archives. The reference scan filters editor IDs and reports potential aligned FormID matches. It is not a complete dependency graph. The package contains no extracted Starborn art.

