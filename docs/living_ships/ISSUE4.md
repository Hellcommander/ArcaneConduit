# Living Ships issue 4 · 12 December 2026

## Crew layout

Design occupancy is one pilot plus three workers. This is a physical layout. It does not add three assignable crew slots to the ship UI. Existing actor sockets for the bunk, crew seat and workbench are from the earlier survey. Do not spawn extra furniture at those sockets on this deck.

The Shark retains its 24 m body, skeleton scale and kitten scale. Seven panels form 22.205 m² of level deck at actor Z 4.65 m. Mesh sampling at 10 cm gives at least 2.48 m overhead. Collision reserves 2.22 m over the panels. check_cabin.py checks a winding 0.8 m walking route against occupied station footprints and 23,816 points against the convex inputs. These checks do not prove NPC navigation, access from the low hatch, exit from workbenches or physics while flying.

| Local ID | Landed furniture | Actor centre in metres | Heading |
| --- | --- | --- | --- |
| 806 | Research | 0.10, −1.95 | 90° |
| 807 | Industrial | −2.69, 1.18 | −90° |
| 808 | Pharma | 0.48, 0.00 | 90° |

Uses the project's own meshes with Starfield workbench behaviour. Each SNAM stands 0.38 m in front of its bench. No test cell player teleport script. arc_livingshell creates the furniture while stationary on the ground, removes it on flight or teardown. Test activation and takeoff with a station in use before distribution. The static cabin has no crew navigation mesh or AI packages yet. The old hatch is lower than the new floor and needs a boarding transition.

## Rebuild and proof order

1. Start from the existing actor build. Run shark_film.py, Blender on creature/LivingShark.blend with shark_skin.py, then shark_body_collision.py and check_cabin.py. Run build_livingships_plugin.py --stage. Form IDs 800–805 are preserved. Stage the matching scripts and MadScience together. The main controller compile used a temporary OSFUI declaration stub. Recompile against the actual dependency before shipping.
2. For the editable review package, run crew_layout.py in Python then in Blender. Run shark_test.py on the resulting file and package with shark_package.py. The station layout is separate from animation GLBs. dragon_layout.py assembles the linked Dragon preview and a 30 fps swim, with six crew seat and four bunk sockets. No Dragon game records yet.
3. Only the earlier shell scripts and outer collision revision went through install_build. Backup install-20261212-132820. Everything after that, including the cabin, is staged. The shared DLL includes concurrent changes. Coordinate before installation. No game launched. ModBot could not write its gpu_lease.log under Documents. Use the game claim and MO2 for the shell guard scenario and living_hull_rides in an empty loaded test hall. No player position commands.
4. Check disabled and re-enabled references, occupied bench teardown and orphan cleanup after reload. Check real ship origin alignment before flight. SpawnLivingShark creates a hunter and requests home ownership, so use a disposable test save. BindShark is for a known landed hunter only. Tracking by timer and MoveTo is experimental, with no proof of cross-cell handoff or continuous moving-platform physics.
5. Confirm real node names, jaw event, banking and front transparency from inside. KittenMode accepts 2 for forward launch, 3 recall, 4 pod, 5 cockpit, 6 and 7 interior perches. The prototype requires an already mounted kitten on the bound actor. It is not connected to the wheel, an independent AI endpoint, target tracking, snag detection, boost or grav jump. Inspect geometry and line endpoints before exposing it to players.
