# Cross-game port work queue

## Implemented / offline-tested
- [x] Generate source projects using upstream SpellDB and authored parts.
- [x] Stable IDs, cost/legacy index and component/preset parity.
- [x] Generate migration audit and actual selected native ABI forwarding code.
- [x] Reuse EssencePool, per-character gear and dual-hand reservation/refund.
- [x] Raw asset scan, verified-path conversion job plans, Blender GLB export.
- [x] Non-destructive output and explicit unbound report.

## Shared content and planned ports

- [x] Regenerate the full Starfield spell catalog, supporting databases, and templates for both engines. Emit per-target mapping coverage and compare catalog changes between builds.
- [x] Build seeded dungeon floor plans and a shared authored content format for reusable rooms, encounters, dialogue, and scripted sequences. Verify the sample sequence offline.
- [ ] Map the remaining spell behaviors, recipes, and progression to target runtime handlers as the Starfield source changes.
- [ ] Bind the shared dungeon content to local interiors, room transitions, actors, doors, rewards, and save/reset logic in each game.
- [ ] Give every original creature and item a stable source ID and track its target records, assets, behavior bindings, and portability in the conversion manifest as Starfield changes.
- [ ] Port original creature species, including summons, companions, encounters, and mounts where applicable. Reuse authored models, materials, rigs, animations, and portable behavior. Bind local spawning, AI, animation, and persistence in Skyrim SE/VR and Cyberpunk.
- [ ] Port original items, including equipment, crafting materials, and consumables where applicable. Reuse authored assets and item behavior. Bind target inventory records, equip/use effects, and local crafting, loot, vendor, or quest sources. Verify acquisition and save/load.
- [ ] Inventory the Biometal creature mount species, authored meshes and materials, rigs, segmented movement, animations, collision, and boarding/control nodes. Identify portable creature logic in CreatureMount and extract the parts that can be reused across ports.
- [ ] Port creature mounts independently of living ships. Preserve species behavior, movement, boarding, dismount, and recovery. Where the creature supports them, preserve interior controls, companions, inventory, and biological state through save/load.
- [ ] Skyrim SE/VR mount adapter: wire local-world movement, input/camera, collision, and animation. Verify first-person and VR rider alignment, blocked dismounts, cell changes, and restore.
- [ ] Cyberpunk mount adapter: wire creature entities, movement and collision, ownership, input/camera, and safe boarding/dismount. Verify navigation through supported local areas, interrupted rides, and restore.
- [ ] Audit creatures, items, dungeons, quests, and progression for planet-travel dependencies. Adapt locations and triggers to a local route where the gameplay carries over. Leave interplanetary routes, orbit transitions, and other planet-travel-dependent content Starfield-only.

## Next shared runtime work
- [ ] Build full portable C++ spell component registry + grid compiler using
  original SpellComponents/SpellLimits, Arcane Grid banks, recipes, relay and
  trigger queues. Keep stable source rune IDs and existing progression/costs.
- [ ] Port DynamicAV and dynamic record lifecycle using stable save identities;
  register actors via engine handles, persistent per-actor resources, per-
  weapon grid banks, active/registered summon slots (no fixed cap).
- [ ] Move engine-independent simulation primitives for projectiles, impulses,
  collision, ticked fields, damage, materials and fluids into reusable core.
- [ ] Define engine-independent loading, rollback, effect scheduling and cast
  transactions. Game adapters own main-thread engine calls; never copy SFSE
  offsets or hook signatures.
- [ ] Port arbitrary component crafting, D2R knife/bomb-stack carriers, brewing,
  device/turret and summon control, progression, gear and armor enchantments.
- [ ] Replace original OSFUI binding/quest APIs with target controllers.
- [ ] Add target adapters and tests for every binding, then enable strict
  packaging. Visual-only records must not duplicate native damage/force.

## Skyrim
- [ ] Compile SDK bridge + PSC; validate load/reset and add SKSE co-save.
- [ ] Implement headless Creation Engine record emitter via a Skyrim-specific
  xEdit/Mutagen or other verified writer (not Starfield's ESM builder).
- [ ] Conduit staff / magitech casting focus with actual equip, aim, dual
  wield, charge/cancel, input, projectile and impact event path.
- [ ] MagicEffect/SPEL/PROJ/EXPL/HAZD bindings, caster ownership and AI,
  perk/crafting integration, MCM/SkyUI and rune editor.
- [ ] NIF shader/texture binding, skinned summon meshes, original skeletons,
  HKX clips and behavior graphs, first-person and third-person animations.
- [ ] Install test: simple cast, area tick, self/ward, projectile triggers,
  charge refund, composite, dynamic summons, save/reload.

## Cyberpunk 2077
- [ ] Compile RED4ext/Rtti bridge + redscript; add save lifecycle/persistence.
- [ ] Native ent/components and TweakXL record/resource writer for custom
  magitech weapon; weapon input/charge/aim, item mods, cyberware/gear bonuses.
- [ ] Projectile/effect/damage/status system, world queries, devices, AI and
  summoned entity lifecycle. Do not convert by making every spell a quickhack.
- [ ] Ink HUD and rune editor, per-character Essence resource (not RAM unless
  explicitly designed), per-weapon banks.
- [ ] WolvenKit original .mesh/.xbm seeds, .mi/.ent/.app binding, skeleton/rig,
  animsets and animgraphs, impacts/effect resources, ArchiveXL/TweakXL
  project packing; audit first-person arm and weapon animation.
- [ ] Same contract tests as Skyrim; Cyberpunk game script and engine QA.

## Release gates
- [ ] Real raw resources available and rights cleared.
- [ ] All supported SDK versions pinned; build/compile reproducible on Windows.
- [ ] No unresolved requirements for advertised features; all source data
  preserved; native and engine tests passed.
- [ ] Verify credits and license/exception scope for both ports. Supply
  Corresponding Source with release; no protected game assets or sound keys.

## v0.2 local continuation
- Integrate canonical catalog runtime into actual game spell effect execution; implement and test every missing handler and progression/pricing rule.
- Build version-matched SKSE/RED4ext plugins and compile scripts, implement save lifecycle and persistence for stable character/weapon keys, Essence, layouts and summons.
- Convert local raw mesh, skeleton and animation assets; implement native format decoders/encoders, target-specific bone maps, behavior graphs, material shaders, physics cooking and visual validation. Do not substitute game donor assets without approval.
- Export records from actual Starfield plugins with a game-aware reader, validate references and author minimum static records; test ESL eligibility against target version, not the proposed budget alone.
- Repeat with full local source checkout (templates and native extension sources) and installed game SDKs. No GitHub publishing.
