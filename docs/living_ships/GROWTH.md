# Living ship growth

## Using the staged build

Use the normal ship builder to install, rotate, replace or remove compatible modules. Enter the ship after the edit. The default style adds veins. The native hab still owns its workstations, inventory, doors, ladders, scripts and gameplay stats.

Inside the native ship interior, look at least 55 degrees down and enter sneak twice within three seconds to open the room menu. Stand between the two crouches. Select original fittings, veins, ribs, a heart, a lung or a nest. Use ship default releases just this room's override.

Look up and repeat the gesture to open ship defaults. The first three styles affect unassigned rooms and preserve custom rooms. Only Reset all removes every override and organ. Cancel leaves the ship unchanged. These gestures are independent of the landed Shark's cabin and helm. The menus require the matching plugin and script.

A room override belongs to its trigger reference. Rebuilding the room can replace that reference and reset its style. If the native ship has no recognised trigger, the room gesture reports that condition. Veins, ribs and exterior pads have no Havok bodies. The interactive organs retain collision for targeting. Original fittings removes the added layer.

## Organ chambers

Activate the organ suspended from the port ceiling vein in the first bay of the chosen room. Only the player can use it, outside combat and within three metres. Each type shares a recovery clock across the vessel. Changing rooms or rebuilding the art preserves that clock. Health and oxygen recovery only start a cooldown if the value increases.

| Room | Organ | Effect | Game time between uses |
| --- | --- | --- | --- |
| Recovery | Regenerative Heart, 80E | Restore up to 25% of base health | 6 hours |
| Respiration | Flux Lung, 80F | Restore up to 50% of base oxygen | 15 minutes |
| Brood | Membrane Nest, 810 | Harvest one membrane | 24 hours |

The models come from the Space Shark, Space Manta and Biometal Dragon. The offline geometry check measures about 2.07 m of headroom using the standard floor and the scaled render and proxy bounds. Test activation, collision scaling, furniture clearance, recovery at full and depleted values, duplicate use, save restoration and room removal in game. Custom layouts can overlap the fittings.

## Signature chambers

Look down and double-crouch in a recognised room. The final button selects the ship's signature chamber. Activate the organ on the ceiling vein. The ship keeps one recovery clock for this ability across all rooms, separate from the standard heart, lung and nest clocks. All intervals use game time.

| Preset | Chamber | Effect | Interval |
| --- | --- | --- | --- |
| Biometal Dragon | Scale Foundry | 1 polymer | 24 hours |
| Space Whale | Chorus Chamber | Restore up to 20% of base health for the player and followers aboard | 6 hours |
| Leviathan | Purification Basin | 1 antimicrobial | 12 hours |
| Ceratotitan | Resin Cradle | 1 adhesive | 18 hours |
| Horn Ram, Scythe | Hive Forge | 2 sealant | 12 hours |
| Space Manta, Scout, Guardian, Rift | Tidal Resonator | Restore up to base oxygen for the player and followers aboard | 30 minutes |
| Fauna Viper, Stealth, Courser, Firefly, Spectre | Veil Gland | 1 biosuppressant | 24 hours |
| Fauna Assault, Hullbreaker, Sentinel, Battery | Carapace Kiln | 2 membranes | 24 hours |
| Fauna Architect, Engineer, Research, Standard, Carrier | Culture Spire | 3 nutrients | 12 hours |

The Whale and Manta skip combatants and count each active teammate once. Their clocks start only when someone recovers. Ordinary crew outside the follower list are unaffected. The Fauna variants borrow the Manta aether heart, Ceratotitan mandible brace and Horn nexus spire respectively.

The first positive match against the ship base or leveled base (146 through 15D in MadScience_Biometal.esm) stays on the vessel manager. A custom ship with no known base keeps the common menu. The signature activators use 813 through 81B and matching menus use 81C through 824. Test detection before and after shipyard changes, targeting of the suspended organs, multiple followers and shared cooldowns in game.

## Integration

- arc_shellguard.Sweep checks the home ship through the existing Conduit load and location events. arc_livingshell.BindShip also enrols the explicitly bound creature. Detection checks the two hull nodes or the 30 preset forms 140 through 15D in MadScience_Biometal.esm.
- Each ship links one persistent, initially disabled manager through Arc_GrowthOwner (80C). The manager (80D) listens for entering, leaving, rebuilding, loading, sale and destruction. It replaces only the references it created. A bound Shark uses its animated sockets first. Other vessels need their hull nodes exposed by the vessel or a loaded module.
- Standard rooms use Starfield.esm ShipModuleTrigger (2C2A47). Exterior placement weights use SpaceshipFromShipModule (1BB401). No manufacturer filter. One optional Form or FormList of equivalent centred trigger bases can be supplied to the manager through SetRoomMarker. The triggers need native occupancy and ship cell ownership.
- Size estimates assume an 8 m module pitch and a standard floor at -1.25 m. A zero-size trigger falls back to one section. Positive dimensions below 4 m are skipped. Maximum six sections per axis and 120 interior art references per ship. The three meshes at 809 through 80B are render-only derivatives of the existing Shark art.
- Exterior pads respond to the active section count and part positions. The surface nodes are scripted attachment points. They do not create native ship-builder snap templates, cut openings, add navigable floor, or unlock otherwise incompatible modules. Expansion and passable connections come from the installed native habs. Exterior modules without rooms affect pad distribution when the game exposes them through the module keyword. No donor plugin is rewritten.

## Connected ceiling veins

The controller maps enabled room triggers onto an 8 m grid in the first bay's frame. Overlapping markers share a bay. Each bay has two veins 1.5 m from the centreline. Parallel neighbours share a pair of cross branches. At a right angle, the cross branches stop at the next room's longitudinal veins. Rooms set to original fittings are excluded.

The layout recognises physical adjacency within 12 cm per axis. It cannot tell whether the wall between two adjacent habs contains a door. A branch can pass through a bulkhead without opening it. The controller maps up to 60 bays. Within the 120-piece limit, selected organs take priority, followed by main veins, horizontal joins, ladder branches and ribs. A large layout may exhaust the budget before the ribs appear.

## Deck connections

Two vertical veins flank a recognised ladder shaft, running from the lower ceiling to the upper ceiling at diagonally opposite corners. The script checks the six stock ladder bases and requires loaded references in this ship. It checks each adjacent pair of bays along a shaft independently. Disabling a middle room breaks the chain on both sides of that room. Duplicate markers share one pair of veins per deck boundary.

The layout assumes a 3.5 m deck pitch and a ladder origin 1.25 m below the first bay centre, within 20 cm per axis. An integration can call SetLadderMarker on the growth manager with an equivalent base or FormList. Custom markers use their height to estimate the number of levels, up to six. A marker must reach at least the next floor. The visual branches add no collision, ladder interactions or floor openings.

Check a loaded two-deck ladder, a rotated upper hab, a long shaft with the middle room excluded and a ship with no ladder. Re-enter after removing the ladder in the builder. The offline model checks mesh clearance against record bounds. Runtime placement, animations and actual trigger origins still need an in-game check.

## Rebuild and verify

From ArcaneConduit/tools/living_ships after exporting the original hulls and actor, run python -B growth.py --stage. It fits six surface points on each hull and reparents the Shark points to the nearest core bones. Run build_livingships_plugin.py --stage with the matching donor. Compile arc_shipgrowth, arc_livingshell and arc_shellguard in release mode and stage their PEX files. Run python -B check_growth.py and python -B check_cabin.py. Restage after a mesh re-export. Loose staged assets require their existing ArcaneConduit geometry and material dependencies.

The offline checks cover link identities, rotation and position agreement, repeat builds, source art, plugin integrity and cabin clearances. In a disposable runtime test, compare stock and modded 1x1, 2x1 and wide habs, edit and rotate the layout, try a per-room exception, reload, sell a ship and check for duplicate controllers or stranded art. Verify the ship exposes nodes, trigger dimensions and player pitch as expected. No in-game result has been recorded for this revision.
