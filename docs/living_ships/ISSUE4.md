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

## Occupied cabin recovery, 2026-12-18

Papyrus/Source/arc_livingshell.psc and arc_shellguard.psc compiled in release mode and staged as loose scripts in Build/Data/Scripts. No live install. The geometry check passed 336 aisle samples and 23,816 collision samples. This does not test actor behavior.

The proxy pauses movement and deck teardown while a station is occupied or reserved. It retries after 0.5 seconds. Native ship travel remains independent. The guard checks reciprocal ownership of tagged benches 806-808. Unlinked furniture is left alone.

Runtime checks still needed in a disposable world with matching plugin and scripts

- Use each station during a ship departure. Verify the floor stays until exit, new activation is blocked during closure, and the proxy catches up after exit. Check that a reservation can clear.
- Interrupt departure and land again. Check that all three stations reopen and each exists once.
- Reload with a station in use, then disable or kill the shark. Check floor retention during use, eventual cleanup after exit, and no removal of another shark's cabin.
- Check a tagged, unowned bench is reclaimed on sweep while an unlinked bench is untouched.

## Landed hatch prototype, 2026-12-18

arc_livingshell.psc now bridges the low port ramp to the rear aisle. The release PEX is staged only. Stand just outboard of Mount_LandingRamp (actor X -3.49 to -5.99 m, Y -1.27 +/- 1.4 m). Enter sneak, stand and enter sneak again within three seconds. Repeat inside to leave. A single crouch prompts for confirmation. The return point is where the player stood on entry, relative to the stationary shell. A nearby actor blocks transfer and allows retry. This check cannot detect newly placed static obstacles.

This is a player-only cabin visit. The shell waits for exit before moving or teardown. Native travel is independent. No follower transfer, flight controls or new plugin records. In-game QA pending for the gesture, blocked destinations, exit after save/load, interruptions, shell death and departure. Test without another shark overlapping the ramp.

check_cabin.py matched the staged ramp socket within 1 cm, checked rotation math at 360 headings, and passed 384 route samples and 25,598 volume samples across 218 collision pieces. The arrival point is 5 cm above the floor. These checks do not simulate engine movement.

## Forward helm and one landed companion, 2026-12-18

The staged arc_livingshell.pex supersedes the player-only prototype. At the front of a bound cabin (local -1.45, 3.55), enter sneak twice within three seconds to request the native pilot seat. The confirmation resets when changing actions. Move aft to exit. The pilot path checks for a landed home ship, an accessible first exterior door, and an available SQ_PlayerShipScript.PlayerShipPilotSeat belonging to that vessel. It does not request takeoff or change ownership. The native ship interior takes over. A failed seat activation after arrival leaves the player aboard for manual seating.

On entry, the first eligible active teammate of the player's race near the port ramp can accompany the player. Keep at least 1.2 m between the two at entry. Waiting followers are excluded. The script moves the same actor, without editing inventory or AI packages. It returns that actor to their starting spot before pilot transfer and leaves subsequent travel to Starfield. Normal player exit proceeds independently if that spot is blocked. The timer retries while the passenger remains on deck. The checks detect nearby actors, not newly placed static objects.

Release compile and staged PEX hash comparison passed. check_cabin.py passed 360 headings, 480 route samples and 29,162 volume samples across 218 pieces with a passenger and three workers. Runtime tests pending for follower AI on the deck without a navmesh, waiting and dismissal, blocked returns, save restoration, native boarding and follower travel, locked doors, occupied seats and stale home ship aliases. No live installation or flight test.
