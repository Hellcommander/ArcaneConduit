# Arcane Conduit — Skyrim SE/AE and Cyberpunk 2077 port toolchain

**Development milestone 0.2 — generated source projects, not installable mods.**
Author: Arendeth. This lives alongside Starfield's implementation, not in its
build/install path. Never translate engine offsets, record layouts or raw
FormIDs between games.

## Build from the existing sources

Run in the ArcaneConduit checkout on the Starfield development PC (Python 3.11+):

```powershell
python ports/port.py build --target both --out D:/ArcanePorts/build-001
```

This invokes the existing `tools/spell_db.py build` into a temporary directory
using the checked-in INI for legacy ordering. That upstream generator expects
the normal Starfield sibling checkout layout, including `sfpaths.py`. If a
validated SpellDB has already been generated, pass it explicitly:

```powershell
python ports/port.py build --db D:/Starfield/Build/Data/SFSE/Plugins/ArcaneConduit/SpellDB --target both --out D:/ArcanePorts/build-002
```

A new output directory is required (no overwrites). Run again after updating
the source to regenerate both ports. The Starfield data directory and build
outputs are not changed. `--strict` returns 2 when unresolved binding
requirements remain, while retaining the source projects for inspection.

### Generated files per target

- `data/{spells.db.json,spell_parts.json,components.json,Templates/}` — original
  portable data copied byte-for-byte. The first two share the original pack
  digest, verified before generating. All rune IDs, costs, effects, pattern
  keys, material, school, legacy order, triggers, shot patches, modifiers,
  source recipe banks and D2R dynamic presets remain intact. Templates are
  copied by schema; no inferred schema for unknown files.
- `records.plan.json` — unique deterministic symbolic EditorIDs (Skyrim) or
  TweakDB-style symbolic names (Cyberpunk); each form and imported recipe lists
  the required target bindings. These names are requirements, NOT authored
  engine records. Arcane Conduit effects and projectiles must get independent
  native engine bindings, not fall back to vanilla or silently become damage.
- `migration.json` — source Papyrus bridge signatures and unported declarations;
  controller event and call inventory; C++ files that reference engine
  namespaces/headers and files needing dependency review. This is a
  conservative inventory, not a proof of C++ portability.
- `native/` — generated SDK-facing C++ adapters, CMake project, shared Essence
  service and the unmodified original `EssencePool.h`. Additional reusable
  spell headers are staged for the next runtime conversion, not compiled yet.
- Skyrim: `scripts/Source/ArcaneConduitPort.psc` (new SKSE-native declarations).
- Cyberpunk: `r6/scripts/ArcaneConduit/ArcaneConduitPort.reds` (native RTTI class).

The top-level `port-manifest.json` gives data digests and conversion counts.
Only source outputs are marked produced. SDK compilation, script compilation,
record creation, runtime bindings and in-game tests are outstanding.

## Native/script conversion design

The converter reads the actual `arc_conduitbridge.psc` declarations, matches
supported ABI signatures, and generates both the script declarations and
corresponding C++ registration/forwarders. An incompatible source signature
fails the build. It does not invent implementations for unknown functions.

The first reusable implementation is the **character-owned Essence pool**,
using the original Starfield `EssencePool.h` arithmetic and current `[Essence]`
mana-model defaults. Gear capacity/cost/regen/delay are character attributes.
Both hands draw from a single pool. BeginCharge reserves a discounted cost,
CommitCharge spends it, and CancelCharge refunds the held amount, capped at
the current capacity. This is a deliberately smaller initial runtime: no
oxygen overcast, reactors, consumable or environmental recharge, grid-trait
siphons, persistence, equipment hooks or actual spellcasting yet.

The generated ABI adds an explicit nonzero signed Int32 character key
(converted losslessly to uint32 in the native pool). This is a **save-scoped
registry key** allocated by the eventual engine adapter, not a weapon ID, an
arbitrary TweakDBID, or the low bits of a Cyberpunk 64-bit entity ID. Call
ConfigureCharacter once per character and again on rank/gear/combat changes.
TickEssence is a single clock per character (not per weapon), with a maximum
60-second elapsed step. ResetSession must be called on session changes;
ForgetCharacter on removal. Generated Skyrim source attempts to register a
load/new-game reset listener; Cyberpunk still needs actual save lifecycle
hooks. No source code automatically installs or attaches these bindings.

Existing controller code is not passed through a regex translator. It uses
Starfield timer, remote-event, ActorValue and OSFUI APIs. We need real Skyrim
quest/alias, SKSE serialization and input/event adapters, and a Cyberpunk
ScriptableSystem/RED4ext save/input/event adapter. An unsupported call must stay
unbound until a tested replacement exists.

### Local SDK build

First run the platform-independent native test using a compatible C++20
compiler (`cmake -S <target>/native -B <target>/native-build`,
`cmake --build ...`, `ctest --test-dir ...`). This does not load either game.

- **Skyrim:** use a Windows x64 developer environment with CommonLibSSE-NG
  discoverable by CMake, SKSE, and a version-matched Address Library. Configure
  with `-DAC_BUILD_PLUGIN=ON` and the appropriate CMake dependency toolchain.
  Compile the generated PSC with **Skyrim's** Papyrus compiler and base flags
  and scripts, never Starfield's compiler or PEX. The DLL will eventually go in
  `Data/SKSE/Plugins`; do not install this milestone into a real save.
- **Cyberpunk:** use a local compatible RED4ext.SDK checkout with its
  dependencies initialized, MSVC x64, RED4ext and redscript. Configure with
  `-DAC_BUILD_PLUGIN=ON -DRED4EXT_SDK_DIR=<sdk path>`. The DLL will eventually go
  in `red4ext/plugins/ArcaneConduitPort/`; validate generated redscript against
  the installed game and SDK, then test type registration and lifecycle calls.

No SDK headers/binaries were available for the initial validation environment,
so the target C++ wrappers remain uncompiled. Treat them as source to build
and verify, not certified runtime compatibility.

## Raw model, material and animation pipeline

Do not take the Starfield NIF/hashed mesh pair, .mat or BA2 and change its
extension. Preserve raw `.blend`, `.glb`, `.gltf`, `.fbx`, `.obj` and source PBR
maps. The original project ignores much of this binary art in Git; the
converter expects the user's local raw resources directory.

```powershell
python ports/port.py scan-assets --raw "D:/ArcaneConduitRaw"
# Copy/edit ports/assets/manifest.example.json with real paths/provenance.
python ports/port.py assets --raw "D:/ArcaneConduitRaw" --manifest my-assets.json --target both --out D:/ArcanePorts/assets-001
# Review the command plan, then run it with --execute and tool paths if needed.
python ports/port.py assets --raw "D:/ArcaneConduitRaw" --manifest my-assets.json --target both --out D:/ArcanePorts/assets-001 --execute --blender "C:/Program Files/Blender Foundation/Blender 4.4/blender.exe" --wolvenkit WolvenKit.CLI --texconv texconv
```

- Inventory does not approve redistribution automatically. Each manifest asset
  must be explicitly owned/original or permitted. Do not use Starfield
  vanilla models, textures, sounds, effects, or binary donor records in either
  release. No private sound archive keys or audio are scanned or copied.
- Blender loads raw model geometry, retains named nodes, mesh, armature,
  hierarchy and animations, and exports GLB or Skyrim NIF using local
  PyNifly. No guessed scale, topology simplification, bone renaming or pose
  baking. Check target axis/scale, skinning, collisions, material slots,
  bone names, first-person sight line, and node transforms after export.
- Skyrim NIF export requires the locally installed Windows PyNifly addon;
  supply exporter-specific `nifOptions` in the asset manifest. Skyrim
  shader channel packing and texture path rewiring require explicit authoring.
- Cyberpunk exports GLB to the WolvenKit-style `source/raw` tree. An original
  target `.mesh` seed with matching submeshes/materials and rig (or a
  permission-cleared seed) can be specified by relative `seed`. WolvenKit CLI
  imports to `source/archive` using `--keep`. Without a seed it **only**
  exports GLB, marking the mesh as needing a REDengine resource. The same
  applies for `.xbm` textures. The script never silently creates an empty
  binary or copies a game asset. A successful tool invocation must produce
  the expected signature and change the seed; it is still not in-game proof.
- Texture role (albedo, normal, mask, emissive) must be explicit. texconv
  uses BC7 sRGB for color/emissive, BC5 linear for normal and BC7 linear for
  masks. This encodes the provided channels, not an automatic conversion
  of Starfield PBR to either engine's proprietary material graph.
- Animation-only, material and VFX entries produce explicit target authoring
  tasks. No HKX/animset conversion or behavior graph is generated until rig
  mapping and exporter support are implemented. See TODO.md.

References used for the adapter implementation:
[CommonLibSSE-NG CMake integration](https://github.com/CharmedBaryon/CommonLibSSE-NG/wiki/CMake-Integration),
[RED4ext native classes](https://docs.red4ext.com/mod-developers/creating-a-custom-native-class),
[native functions](https://docs.red4ext.com/mod-developers/adding-a-native-function),
[RED4ext SDK examples](https://github.com/WopsS/RED4ext.SDK/tree/master/examples),
[PyNifly](https://github.com/BadDogSkyrim/PyNifly),
[WolvenKit CLI](https://wiki.redmodding.org/wolvenkit/wolvenkit-cli/usage/command-list).

## Validation

```powershell
python -m unittest discover -s ports/tests -p "test_*.py" -v
python ports/tests/verify_real_db.py <upstream DB directory> <generated output>
```

Initial isolated source snapshot based on 4f8906542f002746435b3f167aa3b3cb9a7dd5f1:
upstream SpellDB build/parity passed (936 forms, 540 payloads, 246 patterns;
228 dynamic imported recipes); both target data sets matched the source
byte-for-byte and all planned IDs/references validated. The native Essence
unit test compiled and executed in Linux. Blender 4.3.2 exported an authored
test ring from .blend to GLB; no actual Conduit raw model or proprietary SDK
was accessible. Only two real template files were fetched for the test,
so a full checkout must rerun the generator against all templates.

## Licensing and distribution

Keep the original credits, MadScience GPL-3.0-or-later license and associated
notices; provide matching Corresponding Source if distributing derived
binaries. The existing Modding Exception names Starfield and SFSE; ask the
author to explicitly review its scope for the Skyrim and Cyberpunk ports
before a public binary release. Review each raw asset's rights for
cross-game redistribution separately. This is a source-development branch,
not a release package.

## Milestone 0.2: portable runtime and incremental assets

The generated `BuiltinCatalog.hpp` includes the complete validated catalog
(forms, elements, modifiers, triggers, imported recipes and their raw source
metadata). `SpellRuntime.hpp` compiles a cardinal rune grid into branches
and retains costs, effect components, patterns, extra projectiles and
trigger relations. It rejects invalid topology and reports unresolved effect
handlers. It does **not** execute effects or implement every Starfield grid
feature. Imported recipes without explicit prices are unpriced; automatic
casting must not spend an invented cost. Relay semantics, shot patch merging,
progression and full recipe-specific execution remain adapter work.

`CatalogRuntime.hpp` stores layouts per character and weapon. Identical
layouts share virtual records managed by `VirtualRecords.hpp`; tokens are
session-local and never passed as engine record IDs. The registry can snapshot
persistent definitions and restore them under fresh handles, but no engine
save integration is implemented. `Summons.hpp` provides a growable
owner-scoped registry of named slots and associated actor keys, with duplicate
actor prevention; spawning, mounting, AI and save integration are pending.
Essence remains character-owned and shared by both hands.

The generated script APIs PortCatalogCount, PortSetRune, PortCompileWeapon,
PortCompiledCost, PortCompiledBranches, PortUnresolved and
PortVirtualRecordCount expose this portable layer. Kind values 1–5 are
form, element, modifier, trigger and imported recipe; 0 clears a cell.
Indices are transient catalog indices, not stable save IDs. The compiler
accepts a 5x5 grid in this ABI. A successful compile does not imply a
castable spell; unresolved handlers must be implemented first.

`allocation.plan.json` classifies all requirements as runtime handler or
shared resource authoring, with no numeric allocations. `plan-plugin`
accepts a normalized, game-aware Starfield record export
`{"version":1,"game":"starfield","records":[{"plugin":"Arcane.esm","formKey":"123:Arcane.esm","type":"SPEL","editorId":"Arc_Test"}]}`.
It retains each original record and fields, proposes virtual/shared/persistent
policies, accepts a supplied binding map keyed by the stable source hash and
checks a proposed persistent/shared budget. No game plugin writer, ESL
flagging, or FormID conversion is implied. Use a Starfield-aware exporter,
such as Mutagen, rather than decoding master IDs by Skyrim's rules.

Run `build --previous <old-output>` to reuse an exact matching verified build.
The fingerprint covers data, source-tree inventory, targets and toolkit files.
Every output hash must match, otherwise regenerate. This is whole-build
reuse, not a fine-grained incremental C++ compiler.

For assets, `assets --previous <old-output> --execute` reuses unchanged
jobs by source bytes, declared dependency and seed hashes, command options,
converter code, executable bytes and output hashes. Explicitly list external
geometry, textures, animation and other inputs in `dependencies`. Changes
to separately installed plugins/addons are not tracked automatically; do not
supply --previous after changing them. Source files remain unchanged.

Raw Blender/FBX/glTF models, armatures and clips can be exported through
Blender to GLB. The inspection report retains node names, hierarchy, joints,
bind matrix counts and animation channels. No automatic retargeting,
HKX packing, REDengine rig compilation, animation behavior graphs, or collision
cooking is claimed. A custom owned-source decoder executable can be passed
with `--starfield-decoder` (e.g. NIF + external geometry/HKX to GLB).
Explicit `--skyrim-encoder` and `--cyberpunk-encoder` hooks accept rig,
animation, material and physics conversion jobs. An adapter must accept
`--kind KIND --source PATH --raw-root PATH --output PATH`, fail on bad input,
and write the requested output. These are contracts for local tools, not
bundled encoders. Binary header tests alone are not engine validation.
Material and physics accept version-1 JSON descriptions (see examples);
portable intermediate data is never mislabeled as an engine resource.
