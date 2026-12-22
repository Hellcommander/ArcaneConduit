# Arcane Conduit field repair, 2026-12-20

The starting CK master contained 3,093 records. The repair changed 281 records and added two transformation keywords (FE000FDD and FE000FDE). Existing IDs and master flags were retained. The repair uses installed vanilla models for records lacking models, native equipment layouts with bone names checked against the custom skeletons, and terrain presets from the landing tools. These choices still need a visual pass.

Run `python tools/repair_arc_fields.py` from ArcaneConduit to stage from the installed master. This is a targeted migration for the current eight 3x3 landing worlds. Review the grid layout before reusing it on expanded worlds. It writes to Build/HailPass/FieldsInstall under the game root. Keep the ESM and MadScience DLL together for install and rollback.

## Audit accounting

The original presence heuristic reported 609 missing fields and five version findings. The ESM supplies 597 fields and corrects four IRES headers to 581 and one ZOOM header to 582. The 12 remaining raw differences are MODL, XMPM and PCCC on Tooth Belt, Choir, Leviathan Wake and Midwife. All 73 sampled base orbital bodies omit those surface fields. The local PluginForge audit recognizes fully absent surface components on orbital bodies, asteroid belts and stations. Its raw schema comparison remains unchanged. Run `python tests/orbital_audit_test.py` from PluginForge for controls.

## DynamicAV

| Value | Default | Range | Effect |
| --- | --- | --- | --- |
| ArcThornQuills | 24 on transformation | 0–24 | Transient reserve |
| ArcThornRegrowth | 9 | 0–120 | Quills per second before the Ambush boost |
| ArcDrivingSpineStrength | 1 | 0.1–20 | Divides enemy pressure damage. Direct fire uses native destruction data |
| ArcSpikecoatPower | 1 | 0.1–10 | Scales pack projectile power |
| ArcXenoAttackRate | 1 | 0.25–4 | Divides firing cooldowns |
| ArcXenoResolve | 1 | 0.25–4 | Scales the health fraction used for retreat decisions |

Each reserved native FLST carries its species keyword on disk. During registration MadScience consumes that marker and preserves equipment supplied by other mods. DynamicAV tracks empty slots in ArcXMReserved and each species list's .Reserved list. Declared seeds allow restoration across saves. Hydromeycel uses HydroReserved independently of Myconidra.

## In-game checks still needed

Check End for templates and F7 for the grid. Test transformation, quill expenditure and regrowth, wall pressure and gunfire, Spikecoat attacks, capture and release after switching saves, creature attack timing and retreat. Inspect item models, landing cells, planetary scans and orbital navigation in game.
