# Living ship designer

## Living Ship Egg

1. Land a player-owned Biometal home ship outside combat. Look up at least 65 degrees and cast **Living Ship Bond**. Choose **Seal a Unity egg**. If the egg already holds a ship, choose **Seal current ship** first. The existing ship stays in your fleet.
2. Seal each ship once. One egg stores up to 30 identities. Growth, XP and mutations refresh automatically every 12 seconds of active simulation and before a game save. The designer updates the egg when you apply changes, including the call sign, module bindings, cabin growth and gravity. A missing part keeps the previous complete layout until the links can be resolved.
3. Use the same gesture to select **Next living ship** or **Follow or rest**. Switching away from a sealed home ship selects its companion form automatically. The selected form stays hidden while its own ship is home. The companion is a ghost with AI and activation disabled. It travels at reduced size outdoors, follows the piloted ship at full size in space, and avoids approaching projectiles by changing sides and climbing. Interiors hide it.
4. After entering another universe, allow time for the player to load and for the periodic delivery check. Equip **Living Ship Bond** if necessary. Check the name and level before hatching. Stand outdoors, on foot, out of combat with at least 100 metres clear ahead and a fleet slot available. Choose **Hatch as home ship** and allow the hull to finish loading. Save after hatching. The egg automatically tracks the new hull and becomes eligible to hatch again after the next Unity crossing.

Previously sealed ships reconnect through the saved bond when loading a game. Older designs refresh when that ship is home and its links are available. Selling the ship or losing it in combat stops updates and leaves its last snapshot intact. Automatic updates require a matching character, Unity count and ship identity. They skip a hull with a lower level or lower lifetime XP than the archived ship. This check cannot distinguish divergent saves with equal progression.

Each snapshot includes the Biometal preset, growth and lifetime XP, bond trust, call sign, Unity hatch count, mutation pool, abilities, organ and armor state, research, designer plan, cabin gravity, growth styles and organ recovery times. Hatching rebuilds the preset and restores the living layout. Exterior bindings match by base EditorID and position relative to the ship. Room styles match by cabin coordinates. Missing linked modules can pause the plan until repaired in the designer. Crew and loose objects left on floors or shelves stay behind. Eleven body models are available. Other Biometal presets use a shark companion silhouette and retain their own hull preset for hatching.

The character-specific archive lives in `%LOCALAPPDATA%\ArcaneConduit\Saves\<character ID>\living_eggs.json`. Back it up along with game saves. It is shared by saves of that character, so loading an older save does not roll back a seal or hatch. A valid character ID and Unity counter are required. The Unity check uses the actual counter even beyond the NG+10 XP scaling limit.

### Fleet and shipyard refits

The living body is a creature. Its linked vessel supplies the owned fleet entry, home ship reference, installed equipment and interiors. Select it at a ship technician like any owned ship. **Next living ship** previews a travelling form. **Hatch as home ship** requests a home switch when that identity already has a fleet entry. Only a new hatch needs an empty slot. If the game refuses the switch, visit a technician.

Sealing captures the vessel blueprint. A shipyard edit triggers another capture even while growth links are reconnecting. Each part keeps its plugin and local ID, placement, orientation, instance data and paint. The blueprint also stores weapon groups. This requires Starfield 1.16.244.0 and DynamicForms for custom hulls. Keep the original part plugins installed. The hatch checks a separate copy before spawning a customized vessel. Missing parts or a failed comparison leave the egg available. Eggs from earlier versions can acquire a blueprint when the bonded vessel reconnects in its original universe. Without that snapshot they hatch from the saved preset.

### Cargo and cabin storage

Board a bonded living ship once before crossing the Unity so the controller can discover its storage containers. For an older egg, visit the original ship in the original universe after installing the update. No new seal is required. The vessel owns the cargo hold, including salvage from feeding. Each enabled cabin container is matched separately by plugin, base form and interior coordinates. Inventory changes trigger a refresh after a short delay. Periodic and pre-save checks also refresh readable inventories. An unavailable inventory keeps its previous snapshot.

After a successful hatch the egg fills missing quantities in the hold. Board the ship and stay inside while the cabin loads. Matching lockers receive their items on boarding. A second scan about ten seconds later redirects missing lockers to the cargo hold. Redirected stacks add to existing cargo of that type. The egg tracks progress per compartment and avoids replacing pending contents with an empty new inventory. Changing home ship alone does not hatch another copy.

The archive stores stable plugin IDs, quantities and readable object mods. Keep the original item and attachment plugins installed. If a transfer is pending, restore missing plugins and board again. Items generated only at runtime, temporary stacks and alias-bound quest items are excluded. Custom names, ownership, stolen status, condition and other instance data beyond attached mods are not archived. The egg does not rebuild furniture. Keep a pre-Unity save and a copy of the egg file together until restoration has been checked.

### In-game verification

Store identical ammo in the hold and two matching lockers at different locations. Add a modified weapon, empty one locker, save and reload. Cross Unity and hatch. Check quantities, attachments and the empty locker. Reboard, switch ships and reload to check for duplicates. Test a missing locker with the same ammo already in the hold. Repeat with the second ship and another Unity crossing.

Refit a sealed living ship with duplicate guns, a relocated hab and different paint. Check the egg archive after closing the builder. Switch between two living ships at a technician, then switch to a normal ship. Verify the game home reference and one follower at most. Use the egg to switch back and check fleet size. After Unity compare the parts, paint, firing groups, body, growth links and walkable interiors. Save, quit, reload, refit again and cross Unity a second time.

Seal two different ships and switch between them and an ordinary home ship. Verify a single companion, no enemy targeting, projectile avoidance, docking cleanup, save/load and rest. Cross Unity, confirm the correct roster and try an invalid indoor hatch before a valid outdoor hatch. Compare the restored name, level, mutations, module links, cabin and bond with the original. Repeat after saving and reloading.

## Ship levels

Each vessel keeps its own Biometal level, XP and lifetime XP. The cockpit and surface helm HUD shows the current level, cap and progress to the next level. A notification announces each level gain. Defaults in `ShipWeaponPowers.ini` start at 120 XP, add 18% of that base per level and cap at level 20 before Unity. Rank milestones at 5, 10, 15 and 20 unlock multi-mod, rift weapons, chaos weave and ship scaling respectively.

The current save's PlayerUnityTimesEntered raises the cap by 2 and adds 10% to new XP per completed Unity passage up to NG+10 (level 40, double XP). The multiplier stacks multiplicatively with the ship's growth modifier. Existing XP is never multiplied on load. Newly available levels continue the organ growth curve without adding another rank or expanding physical rig limits.

Optional overrides under `[Biometal]` in `ShipWeaponPowers.ini` are `uLevelsPerUnity=2` (0–10) and `fXpBonusPerUnity=0.10` (0–1). Set both to zero for the original progression. `uMaxLevel` controls the base cap.

With `bGrowFromCombat` enabled, these activities add base XP before the ship's growth multiplier, alongside existing combat and feeding rewards.

- Piloted surface flight and driving earn 1 XP per 25 horizontal metres. Hovering, vertical movement and large position jumps earn nothing. Partial distance resets when control ends or the save reloads.
- A successful mouth cast earns 4 XP once, including channel start or confirmed charge or placement. Cancelled casts and sustain ticks earn nothing.
- Surface battery bolts, plasma, venom and bone spike hits on hostiles earn 2 XP per projectile in space or on the surface. Later poison ticks earn nothing.

See the [remaining work and in-game verification checklist](TODO.md) for development priorities and acceptance checks.

Land and park the bonded creature. Leave combat, then board the linked vessel or stand within 60 m of the creature. Cast Living Ship Bond while looking straight down (75–90 degrees). The designer is also available from Care and the cabin menu. Cabin growth remains under Care.

The interactive editor uses the Arcane Conduit UI view and OSF UI. If the script cannot open that view, a message offers Explorer, Guardian and natural growth. Apply design saves to the current bond. Cancel discards the draft. Reset to natural growth followed by Apply clears custom grafts and restores automatic exterior growth. Save the game to keep changes between sessions.

## Build a layout

1. Browse all modules or filter by category and origin. Add a module and choose Port, Starboard, Dorsal, Ventral, Aft or Fore, or the outlet of an earlier module. The editor allows 64 grafts per creature. A child follows its parent's outlet. Try a fin on Port with a lens attached to its outlet.
2. Drag to orbit, Shift-drag or middle-drag to pan, and scroll to zoom. Right-click to choose from nearby pieces. Shift-click to select several. Use Fit, Top, Side and Focus to inspect placement. R lowers the deck and F raises it. Slice helps with overlapping layers.
3. Choose the centre, inlet or outlet as the pivot. Drag a handle to move or Alt-drag to rotate. Use the inspector for precise XYZ values and axis locks. Each offset is limited to ±5 m. Scale ranges from 5% to 400%. Cabin ribs stay at 100% and turn in 90° steps.
4. Use Ctrl+C and Ctrl+V for offsets, angles and pivot. Ctrl+Z and Ctrl+Y undo and redo. Delete removes a selection. H toggles controls. Options changes the toggle key, handle colors, increments and limits.
5. Choose Natural, Cryonics, Pyrolysis or Vitalics per graft. The preview uses a simplified creature mesh, schematic pieces and approximate colors. The game uses the vein, rib and gill pad meshes with Conduit materials.

Fins normally use Port, Starboard or Aft. Lenses exclude Ventral and Aft. Allow any socket relaxes these restrictions and permits sharing an outlet. Experimental outlet rotation changes the attachment frame for children. Both options default off. Invalid layouts cannot be applied. Overlap and clipping still need visual inspection.

### Biological check

Open **Biological check** in the header to review the current design. Select a numbered finding to focus its graft. Errors prevent applying the layout. Warnings open a review before applying. **Refresh readings** requests current ship data while keeping unsaved changes. The ship must still be parked, nearby and out of combat. No resources are spent by checking.

* The ship's own gravity provides flight, hover and cabin gravity. The creature already has neural control and a heart. No additional cockpit, wings, legs or gravity organ are required. The linked vessel still supplies Starfield's physical hardware.
* Each species uses its preview hull, the loaded body's six root sockets and the cabin script's actual ramp coordinates. Missing required roots on a partially available rig block applying even with unrestricted sockets. If the rig is unavailable, refresh after loading the body. The preview estimates boarding clearance and ground contact. Horn Ram and Horn Scythe use stride clearance. Space Manta, Manta Scout and Horn Scythe have single-pilot creature cabins even when the linked vessel gains passenger slots.
* Attachment errors, missing equipment, invalid firing groups, unavailable required resources, installation deficits and storage reductions below the current cargo load block applying. Recharging reserves, uneven propulsion, overridden sockets, workstations exceeding mapped bays and suspected muzzle obstructions are advisory. The preview checks four metres forward against other graft boxes. Motion and docking checks provide additional warnings. Crew routes estimate interior clearance. Live NPC traversal still requires verification.
* DynamicAV estimates subtract installation costs and combine vessel costs, individual bindings and ammunition. The default shot costs 8 power in space and 2 on a planet before relay discounts. Planetary additional shot costs are quartered and ammunition remains at full cost. Boost uses its own reserve. Sustained-fire estimates use projectile cooldown and nominal 16 power/s plus organ recovery. Custom weapon costs, simultaneous drains and regeneration delays can change actual endurance.

#### Extended diagnostics

* Refresh reads the bonded creature's seven core organs, growth rank and next configured threshold. Damaged organs show estimated recovery pulses at current gland efficiency. Low aether can stop regeneration. Core organ health has a runtime floor of 5%. Designer grafts have separate health and can reach zero.
* Thrust heat is the current instability contribution per second before cooling. The warning levels use the configured mutation threshold and growth-adjusted catastrophe threshold. Emitter endurance assumes simultaneous continuous firing at catalogue cooldowns, averaged five-second pulses and no external refills. Less than five seconds of a supplied resource triggers a burst-fire advisory.
* [Skeletal load](#skeletal-load) follows the selected branch through the actual growth socket and core or spine parent chain.
### Physical docking approach

Open **Biological check** and select a reference docker, roll angle and lateral offset. **Inspect Species port** opens the authored Mount_DockingPort. Each active docking tendril has a separate inspection button. Use **Run approach** to replay from 32 m and stop at the earliest predicted obstruction, or drag the distance slider to inspect any point. Orbit and zoom work during inspection. Red marks indicate conflicts, gold marks the collar and approach line, blue the docker and purple the adjacent hull. **End approach** returns to the editor. The settings are temporary and do not change saved designs.

The moving reference assembly aligns from 0 or ±4 m sideways over the first 26 m, then advances straight for 6 m. Roll is fixed in 90 degree increments. The exporter reads the local Deimos 110DP top, Stroud Connect-Pro top and HopeTech Hope-11 fore meshes from Starfield archives. Six depth slices enclose each model. The simulation assumes a 1.8 m collar with 0.94 m half-width, 20 cm seating tolerance against the resting skin and a 24 × 24 × 3.5 m backing hull. These are reference dimensions. It does not scan the targeted station or reproduce the game's autopilot.

Continuous translation tests compare both legs against the resting hull triangles, rotated grafts with skeletal flex margins, and animated limb and wing envelopes. Flight checks use folded legs, wing strokes, banked poses and moving descendants. The test includes the space between adjacent stroke samples and considers all phases independently of approach time. It conservatively flags possible contacts, even when a particular approach might miss them. Each warning gives the remaining travel and the first affected target section. A moving tendril also warns above 10 cm displacement or 3 degrees of tilt. Offline tendrils are skipped and reported. The port itself is excluded from its own graft test.

The stock Horn Scythe's raised shell overlaps the default Deimos reference about 0.95 m before seating. This is a design warning, not a lock on vanilla docking. The linked vessel still performs actual docking. A tendril preview tests a proposed connection and does not relocate that vessel's hardware.

Regenerate the preview with python -B tools/living_ships/designer_hulls.py from ArcaneConduit with the staged actor meshes and local Starfield Meshes01, Meshes02 and MeshesPatch archives available.

### Motion clearance

Select **Motion** beside **Focus** to play the 96-pose skeleton overlay. Red segments enter an active graft's clearance zone. Select a numbered warning in Biological Check to focus the affected graft. Move, rotate or shorten it, or redistribute weight and repair its support. Warnings allow saving.

The exporter reads joint pivots, parent chains and axes from all 11 staged actor rigs. The preview uses the procedural joint angles in LivingHull.cpp. Both Horn species alternate tripods, then fold and unfold. Ceratotitan braces and folds its six legs. Other species show level strokes and both banks. Transverse strips sampled from the hull preview show the twisting membranes of Mantas and the Dragon. The overlay moves on top of the resting mesh. Between poses the check traces points along native legs, feet, fins and wing membranes. Strides and bank cycles wrap independently. Folding and unfolding never jump from the last pose back to the first. Whale flukes pitch and bank together. Atmospheric wing grafts use a separate estimated 30 degree flap in each direction, reduced by effective output. The preview rotates the graft around its inboard edge and recomputes child outlets before checking each pose. Two wings can therefore interfere only partway through a stroke. These preview transforms leave the saved layout unchanged.

Each oriented graft box gains 4 cm plus 20 cm per unit of peak load ratio along its support path, up to 44 cm total. This models clearance reserved for flex. It includes the effects of scale, mass, damage, gravity and attached descendants. Offline grafts are omitted. Contact is sampled at 32 phases per sequence. Limb thickness, terminal reach and membrane edges are approximate. The warning names the first detected contact per graft for body and added wings separately. Terrain, full skin deformation, dynamic force feedback and exact continuous collisions between moving grafts are outside this check.
### Crew routes

Open **Biological check**, expand **Crew routes**, and choose a destination. For a bonded ship, board it, allow growth to complete and refresh. The origin menu includes the player and assigned crew present in the same interior, by one-based roster position. White marks the start, teal traces the route, gold marks a reachable destination and red marks disconnected floor. Each deck has its own panel. A destination without usable floor is listed as unreachable.

The creature map uses the authored floor panels, hatch and helm for each of the eleven species. It checks companion space and the working sides of the three benches where present, the Dragon's berths and washroom, and the Leviathan's two transfer points. The three single-seat species only need a route to the helm. A 20 cm grid checks standing clearance 1.9 m high with a 32 cm horizontal allowance against active rotated graft boxes, including biological, hybrid and linked conventional grafts. Intrusions are selectable warnings.

The separate bonded interior uses a 50 cm grid and the growth survey of up to 60 bays. Ordinary rooms without growth are included after service allocation and never gain station slots. Within a room, aligned edges can connect. Crossing into a different room requires a nearby accessible door reference. Only detected aligned ladders connect decks. Loaded furniture and storage footprints, growth organs and projected workstations reserve floor space. The route finder searches four directions and explicit passage links, rebuilding paths when the origin changes. Growth station order follows the sorted service keys used by RenderLayout. Crew and door changes require refreshing the survey.

The model estimates clearances from reference origins and bounds. Static walls within a single hab, unmarked openings, unusual furniture pivots, animation interaction markers and collision meshes can change actual access. A missing door can mean an unrecognized open passage. A route does not prove engine navmesh connectivity. Opening the report itself issues no movement orders. Older two-field surveys retain adjacency diagnostics until interior growth rebuilds the map. To verify in game, compare a locked and unlocked passage, an obstructed station, an assigned crew member on another deck and a refit after reboarding.

* Existing designs and older reports remain usable. No new installation costs, progression gates or save format changes. Timed assimilation and species-specific evolution paths remain future systems.

### Creatures aboard

Refresh the designer to survey living actors alongside the crew roster. The bonded vessel uses its interior cell. The landed creature uses nearby actors in its cell filtered to occupied floor panels and deck elevations. The player and living ship itself are excluded. Survey IDs are temporary. A crew assignment does not duplicate a summon. Xeno Master is optional. Its modded-species keyword identifies species, not ownership. Active Flux bodies use the summon registry. Other animals, robots and unrecognized modded bodies can appear as Creature. Labels use hexadecimal reference IDs.

Open the individual Crew routes entry to inspect an occupant's path to the player in the bonded vessel or the boarding hatch on the biological deck. The larger of width and length estimates turning diameter. Height affects headroom. Unavailable dimensions use an estimated 1 m diameter or 1.9 m height. The preview assumes 2.1 m clearance in the creature cabin and at hab doors, and 2.5 m inside habs. Ground creatures cannot use human ladders. Currently flying bodies up to 90 cm wide and 1.8 m high can use a matched open shaft in the model. The Leviathan's scripted player transfer is excluded for animals. Flight is a snapshot projected onto decks, not a three-dimensional flight planner.

Refresh after summoning, capturing, dismissing or moving an occupant. The check never assigns crew, commands a summon or moves a pet. Other mobile occupants are not permanent obstacles.

### Live passenger movement

On the landed shell, board normally with active player teammates near the outside of the ramp. Keep the hatch and the party's return positions clear. The eight passenger species admit one ally per traffic update when a free landing fits. Horn Scythe, Space Manta and Manta Scout remain solo. Waiting followers, hostiles, busy actors and stationary Flux probes are excluded. A species keyword alone grants no boarding permission. Flying actors must land first.

Crossing the shell hatch uses the same scripted transfer as the pilot. The native planner samples the lower deck on a 20 cm grid and avoids furnishings, the player hatch, other bodies and current graft hitboxes. It steers groups of up to six riders using short TranslateTo segments toward a point behind the pilot in deck coordinates. This does not author a navigation mesh or walking animations. Only the pilot uses the Leviathan upper transfer. On leaving or starting flight, passengers return to their recorded outside positions. The shell holds while a return is obstructed. Clear the ramp and retry piloting if needed. Removed summons and passengers already moved to another cell drop out of the list.

Arcane Conduit summon creation and removal, follower warps and boarded companion dismissals publish `LivingShip.Passenger.Changed`. The bounded arrival list is a discovery hint. Ownership, cell, wait orders and boarding clearance still apply. The shell also checks for unannounced arrivals every five regular traffic pulses, including third-party xenos. A dismissed actor already aboard keeps its return record until safely off the deck.

Rider following uses SFCoreFixes Jobs. A group shares one snapshot of passenger shapes, current grafts, hatch and target. Each worker caches a lazy walkability mask for its last deck, body dimensions and graft geometry. Changed transforms or bounds replace the mask. Moving bodies are checked separately on every search. Each rider gets an independent search. Rotating priority and conservative swept reservations keep conflicting translations out of the same batch. The result pump publishes `LivingShip.Route.Result` with the ship body ID and rider ID. Load and place events clear the pending route. The shell checks again after 90 ms of timer time, with at most two more polls. It samples fresh obstacles along the proposed segment and discards results over one second old, rider drift over 10 cm, or target drift over 60 cm. Movement remains in Papyrus. If Jobs is disabled, unhealthy or refuses submission, the search runs inline. Boarding, blocked exits and the bonded ship's native PathToReference still run synchronously.

The native log summarizes search and wait times, inline searches, rejected steps and expired groups every 256 searches. Wait time includes snapshot preparation.

The Designer starts a dedicated JavaScript worker for Biological Check. It evaluates the skeleton, metabolism and resources, crew maps, animated clearance and docking on a copy of the design. Only the latest revision can enable Apply. While busy it keeps at most one running check and coalesces edits. If the UI host disallows workers, a worker fails, or the check exceeds 15 seconds, the view resumes synchronous validation. The worker shares the main script and uses no additional assets.

Aboard the bonded ship, the manager requests engine PathToReference movement through accessible landed load doors and within the interior. It scans loaded teammates near the gangway and in the cabin and retries after exit. Assigned non-teammate crew can approach available grown stations on entry. This does not change station ownership or activate furniture. Standard navmesh, door access and AI avoidance still apply. Engine path failures do not trigger a cross-cell teleport. Check the Papyrus trace for Living ship escort path and Living ship station path results. Zero means success.

Live verification should include a waiting companion, a summoned creature expiring during transfer, a deployed Xeno Master teammate, two allies meeting in a narrow aisle, a blocked return point, docking, fast travel and save/reload. Confirm normal following resumes after departure. Verify that no wild xeno boards and that a blocked exit prevents shell removal.

### Skeletal load

Select a graft to trace its path to the spine in the full 3D view. Green indicates reserve strength, amber marks at least 85% of rating and orange marks overload. The inspector lists each joint on the route. Search installed parts for **overload** to find affected descendants. Biological check shows the loaded sockets and bones with mass, force, bending moment and percent of rating. The total counts each graft once. Successive parent rows include their children, so do not add them together.

The [catalogue](../../MadScience/LivingModules.json) defines massKg and ratingKN for each graft. They are balance values for added graft tissue and hardware, including the linked-part interface. They exclude the underlying vessel, stored cargo, furnishings and the original ship part. Old definitions default to 200 kg and 14 kN for biological parts or 450 kg and 24 kN for linked parts. The 11 profiles are exported from the actor NIFs. Rerun python -B tools/living_ships/skeleton_loads.py from ArcaneConduit after regenerating the growth sockets and preview hulls. The exporter preserves module settings and refreshes the bind frames, parent indices and species ratings.

* Mass scales with the cube of size. Joint capacity scales with cross-sectional area and remaining HP. A damaged graft retains its weight. Destroyed or disconnected branches stop contributing until regrown. Each live graft contributes at its transformed center, including rotation, pivot, branch and offset.
* Accumulate kilograms and signed first moments up the graft tree, the six sockets and the actual core or spine chain. Opposite loads can balance bending while still increasing shear. Each joint is evaluated about its own anchor. Innate gravity control cancels 80% of ambient gravity. A 0.25 g forward or reverse manoeuvre allowance still loads the skeleton in space. The cabin gravity setting has no effect. Unavailable landed gravity defaults to 1 g.
* Demand is force plus the larger forward or reverse bending moment divided by the effective span. Spans are 2 m times graft scale, 4 m per socket and 8 m per bone. Sockets have 40% of species bone capacity. Ratings are tunable gameplay values. The calculation uses the rig bind pose and steady loads, excluding animated impact, fatigue and wing simulation.
* At over 100% demand, the stressed branch is capped at rating divided by demand, rounded to a whole percent with a 1% floor for surviving parts. The lowest limit on the path wins. Overload itself does not subtract HP, spend resources, destroy inventory or disable innate flight. Repair damage, reduce size, move a heavy child closer to its anchor or move the branch to a different bone. The editor recalculates on edit and the runtime samples the environment on the five-second care pulse and on refit or reload.

### Graft health and regrowth

Each installed biological, mechanical or hybrid graft has 100 HP. Existing designs start healthy. The preview highlights damaged grafts in amber, destroyed grafts in red and unsupported children in violet. Search the installed list for **destroyed** or **offline**, or select the numbered finding in Biological check. Refresh readings updates the snapshot without paying for repairs.

Each rendered graft has a rotated box matching the designer preview. The box follows its animated growth node, edited pose and scale, including the rib artwork offset. The first box along a missile segment takes the hit. Direct hits on a graft reference identify the exact piece. Hits on the creature or ship can also use the incoming direction and impact position. The missile observer shares the existing EchoIntercept update hook. It leaves vanilla projectile movement, penetration and collision intact. These are software hitboxes, so hitscan shots into empty sky that produce no hit event or observed projectile cannot be localized.

In space, each percentage point of hull loss after armor penetration deals four graft HP, rounded up per sample. On the ground the controller samples the loaded creature's health every five seconds. Located contacts share that budget by reported damage, with no overkill spilling onto a neighboring graft. Direct crossings of protruding pieces without a corresponding health sample use the observed projectile damage rounded up to whole HP on the care pulse. If no location is available the old rotating damage rule prioritizes the struck armor root. Contacts are transient, and tracking resets on load. Simultaneous shots and damage fully healed between samples can limit attribution.

Efficiency follows remaining HP linearly. A 40 HP organ supplies 40% of its normal numerical benefits, subject to the design caps. Passive cabin ribs and hull brackets limit their branches to the weakest structural support. This changes output without reducing child HP. Powered organs retain their own efficiency until their parent goes offline or a structural support limits them. Relay discounts, movement, boost, heart, damage bonuses, ship stats and recovery pulses all use scaled values. Workstations stay usable until disconnected or destroyed. Physical inventory and innate gravity remain intact.

Natural and hybrid projectiles lose damage after the planetary damage cap, with normal firing costs and ammunition. In space, conventional bindings without a custom projectile pay more base power per shot, capped at ten times the original base cost. Biological check shows effective output, projected cargo, damage and resource use. Output updates on the five-second care pulse. Repairs restore efficiency in the same increments as HP.

At zero HP the graft stays in the design. Its growth art and contributions go offline along with those of any unsupported descendants. Children retain their own health and can be reattached in the designer. Weapon bindings stay reserved to prevent a fallback shot. The physical linked ship part and its inventory are never scrapped by this system. Loss of a storage bonus can leave the ship over capacity. The system does not eject items. Functional changes synchronize on the growth controller's five-second pulse. A busy workstation can delay the visual rebuild.

The bonded home ship attempts one repair per five seconds outside combat, skipping the pulse that observes fresh damage. Destroyed grafts take priority and need a functioning parent. An affordable repair can proceed even if another graft lacks supplies. A restored graft returns to service on its first successful repair. At full health there is no upkeep.

| Repair | Biomass | BioEnergy | ShipPower |
| --- | ---: | ---: | ---: |
| 10 HP biological | 1 | 2 | 2 |
| 10 HP mechanical or hybrid | 1 | 2 | 4 |
| Additional cost to restart from zero | 3 | 0 | 0 |

The final partial pulse is prorated. The ship's Dynamic AV transaction checks all resources and rolls back a failed payment. No player inventory items are consumed. Biological check shows the next payment, shortages after proposed installation and total repair cost. Recovery time assumes uninterrupted supply.

The living ship sidecar and Unity egg traits carry graft health. Refit matching reserves identical placements first, then matches remaining copies by catalogue ID and equipment slot. Repainting, regrouping or moving a graft keeps its damage. Identical overlapping duplicates resolve in saved order. Removing a module and applying the design discards that graft. A later new installation uses ordinary installation costs.

### Module browser

Use the arrows or category list to browse 17 categories including Habs, Cargo, Weapons and Grav Drives. Filter by Biological, Mechanical or Hybrid origin. Search matches all entered words across names, categories, traits, resource names, projectile types and connections. Sort by catalogue order, name or outlet count. Clear resets catalogue filters without changing the design.

Select an installed graft and choose one of its outlets in the browser instead of **Attach to hull**. Select a compatible result to add it there directly. **Sources ready** hides entries with missing or occupied equipment, duplicate natural weapons or no free emitter group. It does not test affordability. Check the installation totals before applying. Find installed grafts separately by name, socket or exact graft number such as #42.

### Branching growth

Select a child, then use **Attach to** or right-click a growth point on an earlier graft. For example, place a Relay on Port, attach a Lens to its Neural outlet (1), a Power tap to Electrical (2) and a Heart to Universal (0). The Power tap needs an installed part. Each child can support more branches within the 64-graft limit.

Select the parent to see outlet numbers and types. White marks the active connection, green an available point, amber an occupied point and red a blocked choice for the selected child. The menu lists conflicts. Allow any socket relaxes type, occupancy and hull-side rules. Missing outlets and cycles always block saving. Deleting a parent reconnects children to its incoming socket. Resolve any resulting conflicts before applying. Undo restores the prior tree.

Living ships control gravity around their bodies to fly and inside their cabins to keep crew grounded. This is innate to the creature. Gravity sockets on the Pulse organ, Thruster coupling and Vector symbiote let a designer connect compatible grafts. They describe attachment compatibility only. Flight and cabin gravity do not require a particular graft.

## Catalogue and payment

The 57 biological modules include the original six grafts, Synaptic gland, Vector tendon and Pulse organ. They use biomass. The new Arc_DAV_Biomass reserve starts at 200 and regenerates one unit per second after a ten-second delay, unless an existing declaration supplies different settings.

Power tap, Thruster coupling, Weapon mount and Hull bracket use ship power and link to an installed exterior part. Living radiator, Neural sight, Regen cradle and Vector symbiote use both ship power and biomass. Weapon mount and Neural sight require a weapon. Other links accept any exterior module exposed by the vessel, including equipment from mods that exposes the same categories. A source can only be linked once. The part selector shows the installed reference slot, name when available and base FormID.

For example, select Hybrid, then Neural sight. Choose a weapon and attach the sight to Fore. This spends 22 biomass and 12 ship power and adds one relay and one lens trait. Attach a child to the sight's outlet to extend the chain. The underlying gun stays installed on the linked ship. The living designer places a growth proxy on the creature and, when exterior growth is enabled, a matching sleeve on the physical gun. It does not purchase, duplicate or move vanilla ship parts. Bonuses affect the bonded vessel as a whole.

The editor shows the installation cost beside the available reserves at opening. Reopen after regeneration to refresh the estimate. Apply checks current balances. New modules and changed sources cost resources. Repositioning, recoloring, reloading and reordering do not. Removing a module gives no refund. Cancel discards changes. If a refit removes a linked reference, the custom layout and bonuses pause until you replace or remove the missing link and apply. The editor retains the saved plan and does not assign another part to the missing slot.

## Biological ship systems

The first 23 entries retain their IDs and prices. IDs 24–68 each have a universal tip and three typed outlets. These grafts cost 20–36 biomass and 6–12 bioenergy each. The installation check uses Arc_DAV_Biomass and Arc_DAV_BioEnergy. Add any other declared stored resource through install or use. Repositioning an existing organ is free.

The bonded vessel supplies the actual cockpit, entry doors, docking hardware, reactor class and walkable shell. The organs modify stats or provide services on this vessel. The docking tendril restores ship power while docked. The ingress chamber provides a passenger slot and oxygen recovery. The connecting passage supports oxygen recovery. These attachments do not create new doors or navigable rooms. The weapon organs added here enhance the indicated weapon family. The three existing natural emitters remain independently fired weapons.

Each ship manager remembers its own applied modifiers. Updates apply only the difference, including on removal. A proposed storage reduction is rejected when the current hold exceeds projected capacity. Removing shielded capacity may still reduce scan protection. Missing external links suspend the plan. Shipyard changes, effect persistence after reload and the game's calculation of derived stats need playtesting.

Recovery runs every five seconds on the active home ship. Cabin recovery affects the player aboard outside combat. Landing and docking bonuses require the corresponding ship state. Workshop organs place one vanilla workstation of each installed type, up to two per mapped bay with cabin growth enabled. Provide enough bays for all selected stations. Layout is automatic and can intersect furnishings. Busy stations delay a growth refresh.

The optional effects object maps names below to positive amounts. Values are combined and capped per ship by LivingCatalogue.h. Bench and galley values must equal 1. The inspector reports each design total and cap. Multipliers represent additive changes to engine values. The following table shows each organ's individual contribution before caps.

| ID | Category | Organ | Effect |
|---|---|---|---|
| 24 | Cockpits | Neural cortex | CrewSlots +1, CriticalChance +0.02 |
| 25 | Reactors | Fusion heart | ReactorPower +2, PowerRecovery +4 |
| 26 | Grav Drives | Gravitic organ | JumpRange +2, GravThrust +5 |
| 27 | Fuel Tanks | Metabolic reservoir | JumpFuel +100, BioEnergyRecovery +2 |
| 28 | Engines | Propulsion gland | ForwardSpeedMult +0.08, BoostFuel +1 |
| 29 | Engines | Vectoring fin | StrafeSpeedMult +0.08, BoostRecharge +0.25 |
| 30 | Shields | Bioelectric membrane | ShieldCapacity +150, ShieldRegen +0.25 |
| 31 | Cargo | Storage sac | Cargo +250 |
| 32 | Cargo | Concealment organ | ShieldedCargo +100 |
| 33 | Landing Gear | Landing limbs | LanderRating +2, LandedBoostRecovery +3 |
| 34 | Landing Bays | Ingress chamber | Passengers +1, CabinOxygen +4 |
| 35 | Dockers | Docking tendril | DockedPowerRecovery +10, PickupDistance +50 |
| 36 | Habs | Living chamber | Passengers +2, CabinOxygen +5 |
| 37 | Habs | Crew nest | CrewSlots +1, CrewStations +1 |
| 38 | Structure | Ossified keel | HullHealth +100 |
| 39 | Structure | Carapace plate | HullHealth +75, RepairRate +0.1 |
| 40 | Equipment | Growth socket | PickupDistance +25 |
| 41 | Weapons | Weapon symbiote | TurretDamageMult +0.05 |
| 42 | Equipment | Sensory cluster | PickupDistance +100, CriticalChance +0.02 |
| 43 | Equipment | Resonance organ | CrewStations +1, BioEnergyRecovery +2 |
| 44 | Equipment | Interference gland | ScanJammer +0.1 |
| 45 | Habs | Regeneration chamber | CabinHealing +3, RepairRate +0.2 |
| 46 | Habs | Fabrication organ | IndustrialBench +1 |
| 47 | Habs | Synthesis bladder | PharmaBench +1 |
| 48 | Habs | Armour loom | SuitBench +1 |
| 49 | Habs | Weapon loom | WeaponBench +1 |
| 50 | Habs | Digestive galley | Galley +1 |
| 51 | Habs | Research ganglion | ResearchStation +1 |
| 52 | Habs | Connecting passage | CabinOxygen +3 |
| 53 | Habs | Command ganglion | CrewStations +2, CriticalChance +0.01 |
| 54 | Habs | Armoury sac | Cargo +125, KineticDamageMult +0.03 |
| 55 | Habs | Brig chamber | Passengers +1, HullHealth +50 |
| 56 | Habs | Hydroponic stomach | BiomassRecovery +2 |
| 57 | Structure | Spinal reinforcement | HullHealth +125 |
| 58 | Equipment | Ablative blister | ShieldRegen +0.4, RepairRate +0.2 |
| 59 | Engines | Atmospheric wing | BoostFuel +1, LandedBoostRecovery +2 |
| 60 | Weapons | Photonic lens | EnergyDamageMult +0.08 |
| 61 | Weapons | Kinetic tendon | KineticDamageMult +0.08 |
| 62 | Weapons | Disruption lobe | EMDamageMult +0.08 |
| 63 | Weapons | Particle accelerator gland | ParticleDamageMult +0.08 |
| 64 | Weapons | Missile brood chamber | MissileDamageMult +0.08 |
| 65 | Equipment | Salvage tendril | PickupDistance +150, Cargo +50 |
| 66 | Habs | Gravity vestibule | CabinOxygen +5, CrewSlots +1 |
| 67 | Landing Gear | Gravity stabilizer | LanderRating +2, BoostRecharge +0.2 |
| 68 | Equipment | Metabolic recycler | BiomassRecovery +1, BioEnergyRecovery +2 |

## Editing LivingModules.json

The source is MadScience/LivingModules.json. MadScience/build.ps1 stages it under Build/Data/SFSE/Plugins/MadScience. The DLL reads Data/SFSE/Plugins/MadScience/LivingModules.json once at startup and sends the catalogue to the UI. Restart the game after a change. Existing trait combinations, costs and nodes can change without a DLL rebuild. Keep a backup before changing IDs.

* Use a permanent unique integer id from 7 to 999 for additions. Keep 1–6 for the original saved grafts. The catalogue allows 256 entries. A missing ID requires restoring its definition or explicitly resetting the design.
* Set category to the desired browser group. Missing categories appear under Other.
* Set origin to Biological with source none, or Mechanical or Hybrid with source part or weapon. Use skin pad, rib or vein. Set rigid to true for fixed scale and 90-degree increments.
* Every entry must define growthNodes with inlet 0 and outlet from 0.01 to 20 metres. The outlet value is the distance from the centre along local Y. The inlet is the attachment origin. These are logical attachment frames on the placed graft. Root indices 0–5 correspond to Port, Starboard, Dorsal, Ventral, Aft and Fore. Include the default root in roots.
  * Outlet 0 remains Universal. Optional growthNodes.branches entries use permanent IDs 1–15, a type, local XYZ position in metres (±20 per axis) and XYZ rotation in integer degrees (±360). A child's forward direction starts along local +Y. Scale and rotate the parent to transform every branch. Experimental outlet angles adjust the outgoing orientations together. The outlet pivot and projectile muzzle stay at the original tip.
  * growthNodes.accepts lists compatible incoming types. Omitting it allows all types. Supported names are Structural, Vascular, Neural, Electrical, Weapon, Interior, Propulsion, Defensive, Arcane, Gravity and Universal. Keep branch IDs stable across edits. A missing ID requires reattachment or restoring the catalogue.
  * Saved socket numbers use 6 + zero-based parent index + stride × branch ID. Designs with up to 12 grafts use version 1 and stride 12. Larger designs use version 2 and stride 64. The editor converts references when crossing that threshold in either direction. Older DLLs cannot open version 2. All original version 1 rows and Unity egg layout strings retain their meaning. Third-party definitions without branches retain their single outlet.
  * traits is a list of unique numbers. 1 is relay, 2 fin, 3 lens, 4 boost vein and 5 heart. An empty list contributes no legacy trait. Organ effects are independent. New effect types and new mesh families require runtime support.
* install maps up to eight stored Arc_DAV_ names to positive amounts. Declare additional reserves in MadScience/ActorValues and make them applicable to the ship. Unknown or unavailable reserves block installation. Keep Arc_DAV_LivingDesign reserved for computed bonuses.

## Operating costs

An optional use object adds resource costs per registered weapon shot, hunting or patrol bite, or two-second surface boost. Each action accepts up to eight stored reserves. For example, a module can add the following field.

```json
"use": {
  "shot": {"Arc_DAV_BioEnergy": 2},
  "bite": {"Arc_DAV_BioEnergy": 2},
  "boost": {"Arc_DAV_ShipPower": 1, "Arc_DAV_BioEnergy": 3}
}
```

The designer distinguishes vessel-wide costs from individual weapon costs. Every installed copy of a vessel-wide module contributes, even after the two-trait bonus cap. A Neural sight affects all registered guns. Shots use full extra costs in space. Planet shots and bites use 25% of extra costs. A relay also discounts the combined ship power cost of attacks. Boost uses its own full extra costs. Ordinary movement and idle time do not drain these reserves.

BioEnergy starts at 100 and recovers 5 per second after one second without spending unless an existing declaration overrides it. The Synaptic gland adds 2 BioEnergy per space shot and 0.5 per planetary shot or bite. Neural sight adds 3 per space shot and 0.75 per planetary shot. Vector tendon adds 3 BioEnergy per boost, Thruster coupling adds 2 ship power and Vector symbiote adds 3 BioEnergy plus 1 ship power.

The action checks combined balances before spending. A failed resource payment blocks the action. Existing traits and operating costs are restored from the saved plan on load and refit without an installation charge. Removing the module removes its extra cost. Designs made before this feature inherit the current costs of their installed modules.

## Individual weapon bindings

In Hybrid choose Plasma chamber, Spine magazine or Venom sac. Select an installed weapon. Each binding uses one of the 64 layout positions and requires a distinct source. The same weapon model can be used on multiple mounts. Installation consumes 16 biomass and 8 ship power. The three options add a lens trait to the vessel and use different per-mount magazines. The linked trigger fires the biological projectile in place of the original shot. A blocked emitter also suppresses the original shot.

| Binding | Ammo on the individual mount | Extra ship BioEnergy in space | Extra ship BioEnergy on planets |
|---|---|---:|---:|
| Plasma chamber | Arc_DAV_Plasma | 4 | 1 |
| Spine magazine | Arc_DAV_Spines | 1 | 0.25 |
| Venom sac | Arc_DAV_Venom | 2 | 0.5 |

Each magazine starts at 12, spends one round per accepted shot and recovers one round per second after three seconds without use. The inspector shows a snapshot when opened. Ammo is stored on the exterior part. Ship power, vessel-wide costs and the firing mount's extra resource costs are billed together. If payment fails, the shot is blocked. Surface shots rotate through matching installed mounts. Select group 1–3 for equipment without a discoverable linked weapon. This setting routes surface billing and does not edit vanilla weapon groups. Space uses the actual registered part or barrel reference.

For a new catalogue entry set source to weapon and scope to weapon. Put additional ship reserves in use.shot and mount-local ammunition in ammo. For example, use `"use":{"shot":{"Arc_DAV_BioEnergy":4}},"ammo":{"Arc_DAV_Plasma":1}`. A weapon-scoped module cannot charge bites or boosts. Planetary scaling applies to energy, while ammunition stays in whole rounds for the supplied entries. Entries without scope retain vessel-wide billing.

### Bonded space batteries

When the firing WEAP or registered barrel resolves to ammunition flagged for hitscan, the living vessel launches a native missile at 900 m/s using the battery trigger cadence and base damage. The maximum range comes from the ammunition projectile, capped at 10 km with a 3 km fallback. A designed outlet takes priority over the mounted barrel. Stock mounts estimate the muzzle one metre forward along local Y. This requires a loaded mount and an eligible hostile in front. A rejected launch spends nothing and suppresses the instant shot.

A configured biological projectile keeps its own settings. Conventional rounds without a resolved hitscan flag retain engine delivery. Converted shots use the same missile collision and shield rules as bone spikes. They bypass the original weapon fire and its secondary effects. Verify the barrel axis, firing cadence, resource use and shield balance in space.

## Biological emitters

For an independent weapon, grow a Plasma gland, Bone launcher or Venom spitter for 28 biomass each. Fit one of each per vessel and assign different groups. Aim the outlet arrow toward the expected target. Rotation, offset, scale, parent grafts and the animated hull socket determine the muzzle at launch. Hold Numpad 1, 2 or 3 while piloting in space to engage the hostile most closely aligned with that outlet. Hybrids use the linked gun trigger in space. On planets use the surface weapon controls. An independent emitter takes priority over a gun in the same surface group.

| Organ | Hybrid | Space damage | Speed (m/s) | Range (m) | Cooldown (s) | Effect |
|---|---|---:|---:|---:|---:|---|
| Plasma gland | Plasma chamber | 90 | 620 | 1600 | 0.65 | 1.5× against shields |
| Bone launcher | Spine magazine | 80 | 950 | 2050 | 0.5 | Fast direct hit, 0.75× against shields |
| Venom spitter | Venom sac | 100 | 430 | 1200 | 1.2 | 40% on impact, then 20% each second for three seconds |

Independent organs use the same ammo and BioEnergy rates as their corresponding hybrids. Their magazines live on the vessel. The catalogue supplies projectile type, damage, speed, range and cooldown. Surface shots travel at 18% speed up to 90 m and use 30% base damage plus lens bonuses. The 35 damage cap covers the entire venom sequence.

The engine launches a MissileProjectile (PMIS) from the animated outlet. DynamicForms copies the installed thorn PROJ, sets the model for plasma, venom or kinetic rounds and removes hitscan, penetration and the donor explosion. Starfield handles flight, collision and destruction. The first unprocessed engine contact other than the shooter consumes the payload. A wall, friendly or miss deals no biological damage. An intervening hostile can take the hit. Only a confirmed hostile hit awards growth. Venom follows that victim for three more pulses.

A failed launch rolls back the resource bill. Successful misses still cost ammunition and energy. Batteries require DynamicForms, the LiveProjectile missile hook and a supported launcher. There is no fallback shot. For in-game verification, compare the first twelve PMIS launch and hostile contact entries in the MadScience log. Test obstruction, dodging, friendly crossings, animated outlets, single billing and venom ticks on land and in space.

## Casting from the mouth

While flying in space, at the atmospheric helm or driving a horned ship, open the usual SpellGrid key (F7 by default). The mouth reads the live spell bank. Hold the configured fusion modifier and tap the loadout switch (middle mouse + Z by default) to swap the live and stored spells. The editor's Swap button only changes the board being edited. Changing the live bank also changes the pilot's active grid.

Use Numpad 0 while at the helm. No weapon graft or handheld Conduit is required. The living body casts from Living_MouthCast on its jaw or head. The active spell determines how the control works.

| Spell behavior | Numpad 0 |
|---|---|
| Tap or self | Press once. Self spells target the living body. |
| Channel | Hold to sustain, release to stop. The spell controls minimum duration, maximum duration, upkeep and any finishing burst. Dragon Breath, Flame Lance and other spells with their own charge stages start on press and use the same hold. |
| Charge | Hold to build power at the mouth and release to cast. Quick releases use the spell's minimum power. The configured full charge time determines when power reaches 100%. |
| Place | Hold to project a marker along the animated mouth direction. Steer the ship and release to confirm. On planets the marker needs a floor within 50 m below the aim point. In space it can sit at maximum aim range. |

The mouth snapshots the grid on press. Changing live banks, losing the helm or entering a blocking menu cancels a pending charge or placement. Placement also uses the configured aim timeout. A missing surface or cancelled preview costs nothing. Placement uses an independent marker during the ship cast, leaving the on-foot two-pull controls intact.

The pilot HUD shows essence and weapon power as percentages. Cast notices give the bank and remaining essence. A charged shot spends the normal grid price at release. Channels pay once on initial dispatch and deduct the spell's ongoing essence costs from the same vessel. Weapon power and stamina can still replenish the reserve while casting.

Each vessel has 1,000 Arc_DAV_LivingShipEssence. The normal grid cost including its essence multiplier is paid once from this pool. Failed dispatch refunds the cost. Every 1.5 seconds the organ system can turn 6 Arc_DAV_ShipPower and 1.5 percentage points of animal stamina into 30 essence. Partial fills scale both inputs. Conversion stops at full essence, 20 remaining weapon power or 20% stamina. Other actions may spend those reserves.

For verification, run MouthTest.cpp. In game, compare tap and full charge, turn while sustaining a beam, exhaust the reserve, place a glyph, cancel an aim by switching banks and try releasing after dismount. Check delayed triggers, power and stamina floors, vessel changes and save/reload. Confirm that the player's personal essence and ammo remain unchanged.

## Effects and limits

Up to two of each functional graft count toward bonuses. A relay reduces weapon power cost by 10%, a fin adds 10% travel speed outside precision mode, a lens adds 3 surface gun damage (35 cap) and 0.6 planetary bite damage, a boost vein saves 3 power per boost and a heart adds 10% health to the recovery organ. The linked vessel stores these counts in Arc_DAV_LivingDesign. No credits are charged.

The editor changes the creature's growth and traits. A cabin rib is a visual frame. The editor does not move hab interiors, rebuild vanilla modules, change the fleet registry or repaint the entire creature. The optional call sign is for the living bond. The linked vessel supplies the displayed ship statistics.

## Rebuilding and testing

After staging creature models run growth.py --actors-only --stage, designer_hulls.py, build_livingships_plugin.py --stage and check_growth.py from tools/living_ships using Python. Compile arc_livingdesigner, arc_shipgrowth and arc_livingshell and rebuild MadScience.dll with the CreatureMount module. Ship the designer view, skeletons, ESM, tinted meshes, scripts and DLL together.

Run MadScience/test/LivingDesignerTest.cpp with C++20 and the nlohmann/json include path from the build. Use Build as the executable's working directory so it reads the staged catalogue. Run AtmosphereTest.cpp with C++20. For a game check, test a tinted fin and child lens, rotate the parent, apply and inspect during animation. Check balances before and after adding a hybrid, moving it, removing its source and re-binding it. Save and reload, fly beyond 180 m, land, switch vessels, revisit the original layout and reset it. Check the horned ground mode, surface and space power draw, and that cancel leaves the last applied design intact.
