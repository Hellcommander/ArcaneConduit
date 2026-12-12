# Credits

The Arcane Conduit is built on other people's work, and its central design idea
is borrowed outright. This file records who deserves the thanks.

## Design inspiration

**Mages of Mystralia** — Borealys Games.
The spell grid is a direct homage. Mystralia's rune editor is where the core
idea comes from: place runes on a grid, let the spell *flow* through adjacent
cells, and use trigger runes to branch a whole second spell off the first. The
insight that a handful of orthogonal components beats a long list of hand-authored
spells is theirs, not ours. If you like the spellcrafting here, play their game.

Departures from the source, all deliberate:

| | Mystralia | Arcane Conduit |
|---|---|---|
| Elements | one per spell | stack freely |
| Grid | grows with progression | fixed 5×5 |
| Tuning goal | balance | fun |

**The Elder Scrolls V: Skyrim** — Bethesda Game Studios.
The school framing (Destruction / Alteration / Restoration / Illusion /
Conjuration) and the feel this mod chases. Starfield's Starborn powers are
built around a Starborn resource and are a deliberately quieter fantasy; the
Conduit runs on its own Arcane Essence reservoir instead precisely so it can
aim at Skyrim's register rather than inherit that pacing.

**Spell lists (inspiration only, not copies).** Names, descriptions and
mechanics in this mod are original. The following were used as *idea* sources
when filling the catalog — what a school of magic *does*, not what to paste:

| Source | Why it was useful |
|---|---|
| [D&D 5e spell list](https://dnd5e.wikidot.com/spells) | Breadth of roles: control, heal, yank, blast |
| [216 Fantastic Magic Spells](https://eily-awen.itch.io/fgew) (Eily Awen, CC BY-SA 4.0; Knave/Cairn-style) | Compact, punchy spell concepts |
| [Final Fantasy d20 magic](https://finalfantasyd20.com/magic/spells/) | School colour and named-spell density |
| [Warframe](https://www.warframe.com) — Digital Extremes | Ability *shape* only. Host of Chains is inspired by Khora's Ensnare (bind a host, living chains lash nearby targets). Names, VFX, and Starfield mechanics are original. |

Nothing from those lists is reproduced here. `inspired_by` notes in
`spells/catalog.json` are design breadcrumbs, not attributions of text.

### Biometal hulls (MadScience)

**Nova Drift** — Chute Games / GHT Entertainment.
Some families use *silhouette / role* cues from Nova Drift; others are original
prompt experiments. Nothing here is a ripped asset.

| Family | Source | Notes |
|--------|--------|--------|
| Horn | Nova Drift — Ceratotitan | Playable ND hull |
| Leviathan | Nova Drift — serpent / spike aesthetic | Boss/enemy tone |
| Space Whale | Nova Drift — Space Whale | **Rare encounter only** (not a normal playable hull) |
| Space Manta | Mixed | Loosely ND support tone; mostly original layout |
| Space Shark | **Prompt draft** | Original “space shark” concept |
| Void Shark | **Prompt draft** | Void variant of the Space Shark prompt |
| Dragon, Void Squid | **Prompt draft** | Original sketches |

Family **combat habits** (cloak-strike, ram/venom, sentinel shields, brood-heal)
are Nova Drift *roles* as used in the Transcendence CrossMod evolved-ship pack,
reimplemented in SFSE — see `SFCoreFixes/docs/SPEC-BiometalDrift.md`.

Full table: [docs/DESIGN-INSPIRATION.md](docs/DESIGN-INSPIRATION.md).

**Transcendence** — Kronosaur Productions.
**Armor segment mechanics only** (plate absorb, hull spill, veil pre-absorb) in
Ship Weapon Powers — see `SFCoreFixes/docs/SPEC-BiometalArmor.md`. We do **not**
name plugins or ships after that game.

## Tools and libraries

| Project | Used for |
|---|---|
| [SFSE](https://github.com/ianpatt/sfse) — ianpatt, behippo | Script extender the DLL loads under |
| [CommonLibSF](https://github.com/libxse/commonlibsf) — libxse maintainers | C++ bindings to the engine (`RE::`, `REX::`, `SFSE::`) |
| Address Library for SFSE Plugins | Version-independent engine addresses (offsets v22, 1.16.244.0) |
| [xEdit / SF1Edit / BSArch](https://github.com/TES5Edit/TES5Edit) — ElminsterAU and the xEdit team | Record format, plugin validation, BA2 archives |
| [Starfield Geometry Bridge](https://starfieldgeometrybridge.github.io/) | GLB → NIF + hashed `.mesh` export |
| [TRELLIS](https://github.com/microsoft/TRELLIS) — Microsoft (MIT) | Image → 3D mesh for Void Shark / predator hull batch |
| [Blender](https://www.blender.org) | Headless prep / material bake before export |
| Stable Diffusion 3.5 (community license) | PBR texture passes where noted in `SFMAG/tools/` |
| [xmake](https://xmake.io) | MadScience DLL build (SFCoreFixes) |
| Creation Kit + Papyrus compiler — Bethesda | Script compilation and record authoring |

The record-authoring tools in `tools/` were written for this project, but the
binary layouts they emit were derived by probing `Starfield.esm`. That the ESM
format is understood well enough to do this at all is thanks to the xEdit
project's long-running reverse-engineering work.

## Assets

**Vurt's Complex Textures** — Vurt.
[Nexus Mods 4398](https://www.nexusmods.com/starfield/mods/4398). Referenced as
a texture source for Conduit and effect art.

**Biometal hull pack** (internal folder `Assets/Transcendence/` — legacy
codename; **not** the Kronosaur game):

| Line | Meshes | Pipeline |
|---|---|---|
| Void Shark (6 hull + brood) | `hull_scVoidShark*` | TRELLIS 1024 → Geometry Bridge → BC7 DDS |
| Space Shark (6 hull + brood) | `hull_scSpaceShark*` | GLB pack → Geometry Bridge |
| Void Squid (body + tentacle FX) | `npc_void_squid`, `fx_void_squid_tentacle` | TRELLIS batch |

Concept stills under `Assets/Transcendence/References/` and `Concepts/` are
project-authored moodboards (Nova Drift wiki / encounter references cited in
`ship_registry.json`). Runtime `.dds` / `.nif` / `.mat` are original exports.

Shipped loose and/or in `ArcaneConduitBiometal - {Main,Textures}.ba2`.
CK: `MadScience_Biometal.esm` (Small master; Starfield.esm only).

Spell and projectile art outside this table still uses vanilla Starfield records
as binary templates only (`Arc_MGEF_*` / `Arc_Spell_*` clones).

### AI-generated art across the mod

Most of the mod's art is AI-generated. The only human part was directing the work: writing the
prompts, picking the images and building the pipelines.

| Piece | Generator |
|---|---|
| Spell concept art (most spell / effect concepts) | Cursor's built-in image tool (AI image generation in the Cursor editor). Used as concept and reference images; meshes, textures and effects made from them are what ships. |
| Other concept / reference images | Microsoft Copilot (some concepts); Stable Diffusion 3.5 run locally (Stability AI Community License); Microsoft Designer (Robo-Kitten concept) |
| Most meshes (creatures, hulls, props, projectiles, weapon parts) and their colour/roughness textures | TRELLIS image-to-3D (Microsoft; code MIT), in several versions over the project: TRELLIS 1, TRELLIS.2-4B, and IgorAherne's StableProjectorz Windows builds, run locally |
| Sounds | Stable Audio 3 run locally (Stability AI; MIT code, Community License weights), conditioned on purchased packs as DNA only (see Audio) |
| Asset edits, rigging, animation clips, collision and the tools and code behind them | Done largely with AI assistants: **Cursor** (its agent), **Claude** (Anthropic, via Claude Code) and **ChatGPT** (OpenAI; asset and image improvements, e.g. the Conduit Energy-Focus patch), directed and reviewed by the mod author |

**Not for sale:** the TRELLIS builds used include NVIDIA code licensed for non-commercial use, so assets
made with them must not be sold. This mod is free; do not sell or paywall it or its meshes.
Where files can carry it, the AI marking is in their metadata (PNG iTXt / GLB `asset.extras`: IPTC
DigitalSourceType `trainedAlgorithmicMedia`); DDS, `.mesh`, NIF and WAV files are covered by this note.
Please do not use these files to train or fine-tune AI models.

### AI-generated art: spell projectiles (2026-12-06)

The projectile models for **Neutrino Burst** (`proj_neutrino`), **Exotic Matter
Capsule** (`proj_exotic_capsule`) and **Temporal Echo Shot**
(`proj_temporal_echo`) are AI-generated. The only human part was directing the
work: writing the prompts, picking the stills and setting up the pipeline.

| Piece | Generator |
|---|---|
| Reference stills (`SFMAG/dist/jobs/<model>/input/reference.png`) | Stable Diffusion 3.5, run locally (Stability AI Community License). Used as a reference still for TRELLIS; the meshes made from it are what ships. |
| Meshes (Core) and their colour/roughness textures | TRELLIS.2 image-to-3D, run locally (Microsoft, MIT; non-commercial NVIDIA code, see above) |
| Driven parts (Internal_*, Shell_*, Swell_*, Hatch_*, Collar_*, Echo_*) | Blender primitives / Core copies added by `SFMAG/tools/blender/_spellparts_seg.py` |

The stills and GLBs are labelled in their metadata (PNG iTXt and GLB
`asset.extras`: IPTC DigitalSourceType `trainedAlgorithmicMedia`); DDS,
`.mesh` and NIF files have no metadata slot and are covered by this note.
Please do not use these files to train or fine-tune AI models.

## Robo-Kitten companion

| Part | Made with / thanks to |
|---|---|
| Concept | Concept image by the mod author, generated with [Microsoft Designer](https://designer.microsoft.com) (AI image, Microsoft), `art/creature_refs/robo_kitten/a.webp`. Used only as the reference for the meshes; the image itself is not shipped. |
| Mesh and its colour/roughness textures | [TRELLIS.2](https://github.com/microsoft/TRELLIS) image-to-3D (Microsoft; code MIT), run locally through IgorAherne's [StableProjectorz](https://github.com/IgorAherne) Windows build, from that reference image (job `SFMAG/dist/jobs/robo_kitten`, v2b take, seed 77). **That build includes NVIDIA code licensed for non-commercial use: these assets must not be sold.** |
| Dock gear (claw sheaths, toe plates, leg cuffs, collars, scarf, jacket, armour shells, packs, pods, visor, ear guards, tail tools; 2026-12-12) | Concept images generated with Stable Diffusion 3.5, run locally (Stability AI Community License), one per gear family, prompts and seeds recorded next to each image in `art/kitten_gear_concepts/`; meshes and their colour/roughness textures from those concepts with TRELLIS.2 image-to-3D (Microsoft; code MIT; non-commercial NVIDIA code, see above), run locally; fitted, re-baked and skinned in Blender by `SFMAG/tools/blender/_robo_kitten_gear_trellis.py`. The concept images are references only and are not shipped. AI-generated media (IPTC DigitalSourceType `trainedAlgorithmicMedia`). |
| Mesh clean-up, decimation, rig fitting, weight painting, clip authoring | [Blender](https://www.blender.org) (GPL), driven by `SFMAG/tools/blender/_robo_kitten.py` and `_robo_kitten_anim.py` (procedural; no motion capture or third-party clips) |
| Skin NIF and `.mesh` export | [Void SFG Bridge](https://www.nexusmods.com/starfield/mods/17968) 1.8.10 by VoidLightCreations / Void SFG Bridge contributors (MIT), a fork of SesamePaste233's [Starfield Geometry Bridge / StarfieldMeshConverter](https://starfieldgeometrybridge.github.io/) (MIT) |
| Skeleton `.rig` and `.af` clip export | `sf_animation_io` by Deveris, Calaverah & Jojo (MIT) |
| Bone tree, procedural clip framework | The mod's own Rat Swarm rig (`_ratswarm_rig.py`, `_ratswarm_anim.py`) |
| Animation event timing | Re-timed from the base game's SwimmerA clip bank (`Starfield - Animations.ba2`, Bethesda Game Studios); only frame numbers are derived, the files are the mod's own |
| Behaviour graph | The base game's Creature_Root / SwimmerA graphs (Bethesda Game Studios), copied with the animation folder renamed |
| Havok bodies in `skeleton.nif` (hit sphere, controller capsule) | Physics records taken from the base game's Critter skeleton (Bethesda Game Studios) and resized by `tools/creature_collision.py`; Havok tagfile reading after the MIT-licensed [fo4sf / fo4-to-starfield](https://github.com/fo4sf/fo4-to-starfield) layout (via `nif_collision.py`). Requires Starfield. |
| Sounds (`Data/Sound/ArcaneConduit/robokitten_*.wav`, 20 takes) | Original generations with [Stable Audio 3](https://stability.ai) (Stability AI; code MIT, model weights under the Stability AI Community License), run locally (`tools/gen_robokitten_audio.py`), conditioned on Noise Alchemy / Dark Fantasy Studio packs as DNA only (see Audio) |
| Seat points on creatures for climbing / riding | The mod's own CreatureMount module (seat pick by mesh tag, sidecar, keyword, fallback bone) |
| Surface map (navmesh-less tops), climbing links | The mod's own MadScience `SurfaceMesh` module; raycasts through the `WorldRay` port of the Climb plugin's Havok cast |
| Rig fitting, weights, clips, collision, sound set and the tools for them | Written and run with Claude (Anthropic, via Claude Code), directed by the mod author |

The mesh, textures and sounds are AI-generated assets (IPTC DigitalSourceType `trainedAlgorithmicMedia`).
Please do not use them to train or fine-tune AI models.

## Audio

Shipped `Data/Sound/ArcaneConduit/*.wav` masters are **original Stable Audio
generations**. Purchased packs under `D:\assets\audio` (including Noise Alchemy
/ Dark Fantasy Studio) are used only as retrieval DNA to condition the
generator. Pack files are never copied, trimmed, or lightly edited into the
mod.

Sound effects created with NOISE ALCHEMY – NOISEALCHEMY.COM (archive DNA only).

Regenerate unique banks with `python ArcaneConduit/tools/gen_unique_banks.py`.
`curate_assets.py --sounds` will not extract zip members into `Data/Sound`.

## A note on scope

This mod reuses vanilla `MGEF` records as *binary templates* only. Every
playable effect is an `Arc_MGEF_*` clone and every spell is an `Arc_Spell_*`
whose `EFID` points at our effect, not Bethesda's. Starborn `ArtifactPower*`
records are never used as Conduit spells.
