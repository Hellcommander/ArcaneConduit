# Living Biometal ships: handoff for ChatGPT (Astra)

Written 2026-12-12 by Claude from the user's plan (ArcaneConduit/TODO.md, "Biometal ships as living animals you
pilot from inside", user 2026-12-08), the Cursor design canvases `biometal-space-fauna` / `fauna-field-guide` /
`creature-mount`, Astra's creature-rig package (`ArcaneConduit-Creature-Equipment.zip`) and the interior survey of
all 47 hulls. Companion file: `living_ships_rig_spec.json` (per-hull numbers: size, facing, interior decks, the
sockets each hull needs). Where this text and the JSON disagree, the JSON numbers win; where either disagrees with
something the user says later, the user wins.

Nothing here has been built yet. Every "must" below is a design decision already made by the user or a rule
learned the hard way in this project; every "proposed" is Claude's suggestion and may be changed.

---

## 1. The goal in one paragraph

The Biometal ships become **true space creatures**: living beings that happen to be ships, not ships dressed as
animals. Each one is **still a real Starfield ship** (ship records stay the source of truth, so the ship builder,
ship status, cargo, crew and the ship menu keep working), and **also a real creature with its own skeleton and
bones**. The body breathes, flexes fins and wings, turns its head toward targets and reacts to hits, all driven from
the ship's state. Segmented designs (dragon, leviathan, whale, sharks) move as intended only when **each segment
rides its own bone**. The player walks **inside** the animal and flies it from an **inner cockpit**. While seated,
the mod's own UI shows creature panels (mood, hunger, stamina, segment damage, limb state) next to the game's ship
UI. The **Robo-Kitten** has its own places inside the creature: a perch by the pilot, perches around the hall and a
charging spot.

## 2. Decisions already made (do not reopen)

- **It stays a real ship.** Ship records (GBFM modules, ship forms) drive the game's ship systems and UI. The creature
  body is driven *from* the ship's state; it never replaces the ship records.
- **Real skeleton, not an animated mesh.** Own rig, own bone names per creature (bone nodes are unique per creature;
  never squeeze a creature onto a donor's bones). Segments ride their own bones.
- **Every visible part is organic.** Cockpit, thrusters, windows, landing gear, docker, reactor, grav drive: each is an
  organic part of the animal ("no it has those, just organic"). Vanilla parts may supply only invisible function.
  Never use a vanilla ship as a template and never hide a vanilla module skeleton inside a hull.
- **The existing hulls are the ships.** The interiors are the hulls' own hollows plus the user's own interior props
  (`Meshes/ArcaneConduit/Interiors int_<family>_*`, `kit_*` wall/rib/ceiling pieces). Do not rebuild hulls from
  scratch; rig the ones that exist (`SFMAG/dist/jobs/<hull>/input/model.glb`).
- **Lore locks** (fauna canvases): Mesh is the field (shield) gland; brood/constructs are OverlayBurst / egg-stock,
  not independent Havok drones; Research is a living-lab carrier; lwViper / lwCarrier / lwSentinel stay unregistered.
- **Kitten rules:** the kitten is tiny (final body about 0.35 m nose to rump, actor scale 1.0). Nobody rides the
  kitten; there is **no saddle** anywhere for it. The kitten perches, rides and docks; it does not get rider gear.
- **Our UI is extra.** Creature panels show only while a pilot is seated; the game's own ship UI stays.

## 3. What exists today (facts to build on)

| Thing | Where | State |
| --- | --- | --- |
| 47 hull meshes (30 head hulls + segments, tails, wings, flukes, drones) | `SFMAG/dist/jobs/<hull>/input/model.glb` (source), `Data/Meshes/ArcaneConduit/hull_<hull>.nif` (game) | Static, organic export (~44k tris, .mesh under 65,535 verts), smooth normals |
| Size and facing tables | `SFMAG/tools/hull_sizes.py` (`HULL_SIZE_M` widest axis in metres, `HULL_YAW_DEG`) | Ship forward is **+Y**. TRELLIS models were turned by yaw only: Firefly, Horn Scythe, Viper, Dragon Tail and Space Shark Tail still point nose-up/down |
| Interior survey | `ArcaneConduit/assets/Transcendence/ship_queue.json` (copied into the JSON spec) | 33 of 47 hulls have a walkable deck; dragon hall verified in game |
| Ramps, grown decks, spiral | `SFMAG/tools/ramp_planner.py`, `deck_planner.py`, `spiral_planner.py`, `hull_edits.py` | Viper + Shark Apex ramps, Research deck z 3.75, Sentinel hall z -2.75 + spiral |
| Interior fit-out | `ArcaneConduit/tools/ship_fitout.py`, `assets/Transcendence/ship_fitout/<hull>.json` | Props dropped on the hull's own floor; dragon has a hand layout (throne, bunk) |
| Usable furniture | `ship_usables.py` (FURN clones of vanilla with our models) | Our props face **-Y**, vanilla markers face +Y: seat SNAM = template with y negated, rot + pi |
| Flyable prefab ships | `MadScience_Biometal.esm` (`build_biometal_plugin.py`), `arc_shipfield.psc` | Land / own / board / take off proven. Known problem: the head hull does not draw on a landed prefab (Cap05 struct clone) |
| Creature rig convention | Astra's `ArcaneConduit-Creature-Equipment.zip` (`README.md`, `attachment-points.json`) | `Armor_*`, `Clothing_*`, `Mount_*` sockets parented to deform bones; each socket has a native **P-** connect point, equipment uses the matching **C-** |
| Ride system | MadScience.dll `CreatureMount` (`SFCoreFixes/plugins/CreatureMount/`) | Player sits on a seat node and steers. Seat = mesh tag, `.flp.json` sidecar, `[Seats]` INI, keyword, FormList or EditorID |
| Kitten riding | `RoboKitten.cpp` Command::kMount (wheel code 29) | Kitten rides **actors** at `Mount_Saddle`, then `Mount_BackCargo`, then CreatureMount's seat pick; refuses mounts whose seat is lower than 1.25 x its own back |

## 4. Proposed architecture (how a ship becomes a creature)

### 4.1 Two layers on one ship
1. **Ship layer (unchanged):** GBFM modules + ship records. The ship's module list says which body parts the creature
   has (head hull, N segments, tail, wings, drones).
2. **Body layer (new):** the visible hull NIFs carry a **skeleton**. A new MadScience.dll module (proposed name
   `LivingHull`) reads ship state every frame (throttle, yaw/pitch rate, boost, grav-jump charge, shield, hull damage
   per module, weapon fire, landing/docking state, target direction) and writes the bone transforms on the ship's
   loaded 3D. No behaviour graph: ships are not actors, so the DLL is the animation driver (procedural layers plus
   baked loops sampled from clips).

### 4.2 Step 0, before any art (a must-prove)
Prove on **one** hull that moving a NiNode inside a ship module's loaded 3D moves (a) a rigid child shape and (b) a
skinned shape in game. Rigid children almost certainly follow; skinned geometry on a ship static is **not proven**.
If skinning does not update, the body is built from **rigid pieces per bone** with soft seams (the fallback still
works for every segmented design).

**Step 0 result (Claude, in game, 2026-12-12, test-yard hulls, bot runs living_hull_node_probe* / living_hull_skin_v1):**
- **Rigid: works.** Moving a node in a yard hull's loaded 3D (ModBot op `node_set`: local transform + Update /
  UpdateWorldData / UpdateTransformAndBounds + Set3DUpdateFlag) redraws at once: the Shark Apex hull pitched 20 deg
  and rose 4 m, and reset put it back.
- **Skinned: draws, but frozen.** A skinned Space Shark hull with its own 39 bone NiNodes inside the model, and the
  skin's bone refs pointed at them, renders correctly at rest. Moving its bone nodes 3 m (fin, tail tip, jaw) or
  turning the head changes the nodes but **not the drawn surface**: skinning on a static/activator ref is evaluated
  once at load, not per frame, at least with these refresh calls. (Skin refs left -1 also render the rest pose but
  bind to nothing; node rotations transposed = the hull does not draw.)
- **Consequence:** build the bodies from **rigid pieces, one per moving bone** (the fallback in 4.2), with soft
  overlapping seams, until someone finds how to make the engine re-evaluate a static's skin each frame.
- **Mesh source:** rig the **game hull** (the decimated mesh in `Data/Meshes/ArcaneConduit/hull_<hull>.nif`,
  under 65,535 vertices per shape), not the raw TRELLIS source GLB (87k vertices on the shark: the exporter refuses it).
- **Where hulls load from:** the MO2 profile loads loose files (`sResourceDataDirsFinal=` empty), so the yard draws the
  loose `Data/Meshes/ArcaneConduit/hull_*.nif`; `ArcaneConduitBiometal - Main.ba2` also carries 24 hull NIFs.

**Direction (user, 2026-12-12, after Step 0): "technically the ships will be living actors".** The visible body is
an **actor**: its own creature race, skeleton.nif/skeleton.rig and skinned body, like the other Arcane Conduit
creatures. Actors are skinned every frame by the engine, so the rig stays one skinned body (no rigid-piece
fallback needed), and the DLL moves its bones after the animation graph (precedent: Myconidra.cpp drives actor bones
with UpdateWorldData). The ship records still drive the game's ship systems and UI (decision 2 stands).
Static-skin reverse engineering is parked (start: `SFCoreFixes/tools/re/out/bsskin-instance-decomp.txt`).
**Seats are mount points on the actor (user, 2026-12-12: "that is why it uses mount point for the chair").** The
pilot chair is not ship furniture: `Mount_PilotSeat` is a CreatureMount seat on the creature body (seat named in a
`.flp.json` sidecar `mount.node` or `[Seats]`, the same way the Veil Nursery xenos are ridden), and sitting in it is
what puts the player in control of the ship. Crew seats can follow the same pattern. The Robo-Kitten's ride code
already accepts actors only, so on an actor body `Mount_KittenPod` and the `Mount_KittenPerch_*` sockets become
normal creature seats for it (add them to its seat names; no size-ratio check for them).
To prove next, in this order:
1. The shark rig as a creature actor (race + NPC in a small master, skeleton in `ArcaneConduit - Main.ba2`):
   renders, and DLL bone moves deform it in game.
2. The actor body stays locked to a landed ship (same place and facing as the ship's hull), with the walkable
   interior and its collision kept as the static hull (an actor has only a capsule).
3. The actor body exists and follows the ship in space (an actor in the space cell is unproven; same open point as
   the kitten's outside pod in space).

### 4.3 Segments become one body
Each module hull carries link sockets: `Link_Front` (where it attaches to the part ahead) and `Link_Rear` (where the
next part attaches). At runtime `LivingHull` walks the ship's modules in order (head, segments, tail) and treats each
module root as one bone of a single chain, so a wave or a turn travels down the whole animal. A missing module just
shortens the chain.

### 4.4 The interior-stable core (important)
The player, furniture and the kitten stand **inside** the animal. Bones whose region contains walkable floor are
**core bones**: they may move at most **2 cm** (breathing) relative to the ship root. Only bones outside the walkable
volume (fins, wings, jaw, tail, tentacles, landing legs, outer plates) animate freely. Every interior socket is
parented to a core bone. This keeps seats, perches and ramps from jittering and keeps collision valid. The hollow
regions per hull are in the JSON (`interior.main_deck`, `other_decks`).

### 4.5 One frame of reference for inside and outside
Interior sockets are authored in the **hull's own frame**. The same coordinates then serve the walk-in hull in the
test yard / on a landed ship *and* any interior cell later built from the same mesh, so nothing is placed twice.

### 4.6 Collision
Collision stays per module (`nif_collision.py --mode columns --cell 0.5` for hollows). Collision is **not** skinned:
core bones barely move, and free bones (fins, jaw, wings) get no walkable collision. Open: whether outer collision
should follow big wing/tail motion in space (proposed: no, ship collision stays the rest pose).

## 5. Skeleton specification

### 5.1 Frame and units
- Metres. Game frame: **+Y nose, +Z up, +X starboard**. GLB deliveries use glTF **Y-up** metres (Astra convention;
  the build converts). Keep the hull's current orientation and size: the build already applied `HULL_YAW_DEG` and
  `HULL_SIZE_M`; rig the hull as it is in the game NIF.
- `Root` at the module origin (0,0,0), no rotation. `COM` at the centre of mass.

### 5.2 Naming
- Deform bones: `Root`, `COM`, `Spine_01..NN` (nose to tail), `Neck_01..`, `Head`, `Jaw`, then per anatomy:
  `Fin_<Name>_<L|R>_01..`, `Wing_<L|R>_01..`, `Tail_01..`, `Tentacle_<NN>_01..`, `Leg_<L|R>_<1..3>_01..`,
  `Mandible_<L|R>`, `Elytra_<L|R>`, `Gill_<L|R>_01..`, `Organ_<Name>` (pulsing organs: Heart, Lung_L/R, Glow sacs).
- Core bones are named `Core_01..NN` (they replace the middle `Spine_` bones that hold floors, see 4.4).
- Sockets (non-deform, never weighted), each with a matching **P-<socket name>** connect point:
  `Mount_*` (seats, perches, doors, docking), `Link_*` (module chaining), `Engine_*`, `Weapon_*`, `Sensor_*`,
  `Light_*`, `FX_*`. Equipment / props that plug in use **C-<same suffix>**.
- A creature may have unique extra bones (it should). Keep these prefixes so the runtime can find them by kind.
- Name rule from CreatureMount: do **not** put `FLP:` in socket names (that makes them FluidProbe break tiles).

### 5.3 Body-plan templates (minimum chains; add creature-unique bones freely)
| Plan (JSON `body_plan`) | Hulls | Minimum deform chains |
| --- | --- | --- |
| `fish` / `fish_lamprey` | Shark, Shark Apex/Scout, Void Shark/Oracle/Wraith, Assault, Spectre, Standard, Viper | Spine 6, Head, Jaw, Gill L/R x3, Fin_Dorsal x2, Fin_Pectoral L/R x2, Fin_Pelvic L/R, Tail 4, Fin_Caudal U/L. Lamprey adds Maw ring x6 + Tentacle L/R x4 |
| `ray`, `moth_ray` | Manta, Manta Guardian/Rift/Scout, Battery, Firefly | Spine 4, Head, Cephalic L/R, Wing L/R x5 (chained to the tip), Tail 6. Battery adds Rib L/R x5; Firefly adds Antenna L/R x3 + a hind wing pair |
| `whale` | Space Whale | Spine 6, Head, Jaw, Throat x2 (song/breath), Flipper L/R x2, Tail 4, Fluke L/R |
| `dragon` | Biometal Dragon | Neck 3, Head, Jaw, Spine 6 (core in the hall), Wing or fin L/R chains as the mesh shows, Tail 4 (the tail module chains on) |
| `serpent_head` | Leviathan Base | Head, Jaw, Neck 3, Spine 4, spike rows as `Fin_Spike_<NN>` |
| `hexapod_beetle` | Hullbreaker, Engineer, Ceratotitan, Horn Ram/Scythe | Spine 3, Head, Snout or Horn, Mandible L/R, Elytra L/R (open in flight), Leg L/R 1..3 x3 (these legs **are** the landing gear) |
| `radial_urchin` / `radial_jelly` / `radial_tree` | Sentinel, Research, Architect | Core 2, Dome/Bell x2, Ring_<NN> x8 radial spines or tentacles x4 each; Architect: Branch_<NN> x3 each + Bud sockets |
| `eel_ray` | Courser | Spine 8, Head, Fin L/R x4, Tentacle L/R x4 each |
| `cuttle` | Stealth | Mantle 3, Head, Fin_Skirt L/R x5, Arm_<NN> x3 each, Chromatophore plates as `Organ_Plate_<NN>` |
| `raft_brood` | Carrier | Spine 4, Head, Pouch_<NN> (brood sacs, scale-pulse), Fin L/R x3 |
| `*_segment`, `ring_segment` | Segment modules | Spine 2-3 (core if walkable) + local fins; `Link_Front`, `Link_Rear` |
| `*_tail`, `ray_tail`, `whale_fluke`, `ray_wing` | Tail / wing / fluke modules | Tail or wing chain 4-6; `Link_Front` |
| `drone_*` | Drones (4-6 m, no interior) | Small free creature: Spine 3, Head, Fin/Wing pair, Tail 2. Brood = OverlayBurst, not Havok drones |

Bone budget (proposed): head hulls 40-90 bones, segments 10-25, drones under 20. Up to 8 weights per vertex. Do
not decimate or re-mesh the hull to rig it: weight the existing mesh.

### 5.4 Required interior sockets (counts per hull are in the JSON `required_sockets`)
All interior sockets sit on level floor (or a level shelf) inside the hull hollow, parented to a core bone. Socket
+Y = the way the user (player or kitten) faces.

| Socket | Purpose | Placement rule |
| --- | --- | --- |
| `Mount_PilotSeat` | Inner cockpit; the CreatureMount-style seat the pilot uses | Forward end of the main deck, facing +Y, eye line toward an organic window (`Sensor_Window`) |
| `Mount_CrewSeat_NN` | Crew stations | Level floor, 1.0 m clear in front |
| `Mount_Bunk_NN` | Beds | Level floor, 2.2 x 1.0 m |
| `Mount_Workbench_NN` | Workbench / lab organ | Level floor; marker stands at the front and faces +Y (existing rule) |
| `Mount_Hatch_Main` | Way in / out (organic sphincter or gill door) | On the hull skin above floor level; marker inside on level floor (the arrival marker must sit on level floor, 3 x 3 within 0.15 m) |
| `Mount_LandingRamp` | Organic ramp/tongue down to the ground on landing | Under the main deck; ramp walk <= 28 deg |
| `Mount_DockingPort` | Docking | Dorsal or nose, outside |
| `Light_Interior_NN` | Bioluminescent interior light | Ceiling or wall over the walkable floor |
| `Link_Front` / `Link_Rear` | Module chaining | At the module joint faces |

### 5.5 Kitten sockets (the Robo-Kitten's places)
| Socket | Purpose | Rule |
| --- | --- | --- |
| `Mount_KittenPerch_Cockpit` | Kitten sits by the pilot | Within 1.5 m of `Mount_PilotSeat`, on the dash / an organ ledge, facing +Y (out the window) |
| `Mount_KittenPerch_NN` | Look-outs and shelves around the hall | Pad at least **0.40 x 0.30 m**, slope <= 10 deg, headroom >= 0.50 m, at most **1.2 m** above a floor the kitten can walk to (it jumps up) |
| `Mount_KittenDock` | Charging spot on board (the dock's on-ship twin) | Level floor 0.8 x 0.8 m, out of the walk line, a floor point 1.7 m in front of it reachable (the dock trip walks there, then hops on) |
| `Mount_KittenPod` | Kitten rides the **outside** in a secure, semi-transparent pod it is fired from on a tether | See 5.5a (user decision 2026-12-12; replaces the earlier optional open `Mount_KittenPassenger` idea) |
| `Kitten_Tether_Anchor` | Root of the tether in the pod | Back of the pod, see 5.5a |

### 5.5a Kitten launch pod and tether (user design, 2026-12-12)
User: the kitten "should be able to be fired off with a ropelike attachment that bridges it back in and mount the
outside in a secure area that is semi transparent that opens when the cat is unleashed".

**The pod (`Mount_KittenPod`).** A sheltered blister on the **outside** of the creature where the kitten rides.
- Secure: sunk into the body between protecting ridges / fins (shark: just behind the dorsal fin root, on the
  centre line), out of the line of fire of `Weapon_*` and the wash of `Engine_*`.
- **Semi-transparent membrane** over it (the kitten stays visible inside). Its own shape with its own material in the
  hull NIF (proposed: tinted organic glass, opacity about 0.35-0.5, faint cyan rim glow; glow brighter while the
  kitten is inside). Not part of the opaque hull material.
- **Opens when the kitten is unleashed:** the membrane is split into petals (an iris or a pair of lids) on their own
  bones `Pod_Petal_01..06` (or `Pod_Lid_L/R`) so it can open and close. Clips `kitten_pod_open`, `kitten_pod_close`.
- Inside the pod: `Mount_KittenPod` (where the kitten sits, +Y = nose direction, pad at least 0.45 x 0.35 m,
  headroom 0.5 m under the closed membrane) and `Kitten_Tether_Anchor` (the tether's root, at the back of the pod).
- Pod and its sockets are parented to a **core** bone, so the pod does not swing with fins.
- Getting in from inside the ship (proposed, not decided): `Mount_KittenPodAccess`, a kitten-sized passage from the
  hall up to the pod. Without it, the kitten is moved into the pod when outside mode is chosen.

**The tether (rope-like attachment).** An organic cord (tendril / living cable, same palette as the ship) from
`Kitten_Tether_Anchor` to a clip on the kitten.
- Kitten end: a new socket `Mount_TetherClip` on the kitten's back harness (parent `Clothing_Back`, Astra's kitten
  rig). The kitten rig belongs to the kitten sessions: propose it there, do not edit the kitten rig in this work.
- Look: separate asset `KittenTether` = a short tileable cord piece on a chain of 24 bones
  (`Tether_00..23`), or one tile repeated by the runtime. The runtime stretches the chain along a simulated rope.
- Physics (proposed): reuse the Climb mod's grapple rope (point-mass simulation with length constraint, damping,
  ray collision; `SFCoreFixes/plugins/Climb/src/Grapple.*`). That rope has no visible mesh yet, so the tether
  asset is new either way.

**Ride loop (proposed numbers, all INI):**
| Step | What happens |
| --- | --- |
| Stow | Kitten in the pod, membrane closed, tether reeled in, pod glow on |
| Unleash / fire | Command from the kitten wheel (new code) or a ship hotkey: petals open (`kitten_pod_open`, 0.4 s), kitten is fired along the aim / toward the target at about 20 m/s, tether pays out behind it |
| Out | Tether length up to `fTetherMax` (proposed 40 m). The kitten does its normal jobs at the far end (cling, slash, scout, siphon by contact) |
| Bridge back | Reel in: the tether winches the kitten home (proposed 8 m/s); the kitten may also run back along the cord. It lands in the pod, petals close (`kitten_pod_close`) |
| Auto reel | Kitten health low, tether snagged too long, ship boosts, or a grav jump starts: reel in at once. A grav jump waits for the kitten up to `fJumpWaitSec` (proposed 3 s), then moves it into the pod |
| Cut loose (optional) | Tether released: kitten free on the ground (landed ships only), recall walks it back |

**Unproven, check first (C++ side):**
1. Landed / atmospheric use works with normal actors. **In space**, an actor outside the ship in the space cell is
   not proven at all: test whether the kitten can exist and move there before building the space version.
2. Whether a translucent material on a ship hull shape draws correctly (sorting against the hull, glow).
3. The kitten's ride code accepts only Actors today; the pod is a node on the ship's 3D (same new path as the
   interior perches, below).

Runtime note for whoever writes the C++: today the kitten's ride command only accepts an **Actor** with
`Mount_Saddle` / `Mount_BackCargo`, and checks the 1.25 x height ratio. Ship perches need a new path: target = a
node on the player ship's 3D (or the interior marker), **no height-ratio check**, perch mode not ride mode. Cache
node lookups per 3D root (never search a skeleton by name every frame: that cost 149 -> 44 fps once).

### 5.6 Exterior function sockets
`Engine_<Name>_<L|R|NN>` (organic thrust orifices, VFX + glow scale with throttle), `Weapon_<Group A|B|C>_<NN>`
(organ hardpoints; jaw/maw for breath weapons), `Sensor_Eye_<L|R>` (head tracking target), `Sensor_Window`
(cockpit window organ), `Organ_Reactor` (heart), `Organ_GravDrive`, `Organ_Shield` (the Mesh gland), `FX_Hit_<Zone>`
(hit-reaction zones per segment), `Leg_*` or `Mount_LandingGear_<NN>` (organic landing gear: legs, tendrils or a belly
pad).

### 5.7 See-through front while flying (user idea, 2026-12-12)
While the ship flies, the front of the creature looks like clear glass to friendlies inside, so the pilot and crew
can see out. From outside it stays opaque creature skin. The game draws one view, the player's, so "one-way" only
means: switch the front to clear while the player's camera is inside the body, and back when it leaves.
- Art: the front (head and the skin over the cockpit) is its own mesh shape, `View_Front`. Keep it out of the main
  skin shape so it can change on its own. Give it a thin glass-like inner shell (`View_Front_Inner`, faint tint,
  veins/membrane pattern) that is hidden by default.
- Runtime (DLL): when the player is seated in `Mount_PilotSeat` or the camera is inside the body bound, hide
  `View_Front` (cull flag) or fade its alpha, and show `View_Front_Inner`. Reverse on exit. Optional: fade over
  0.3 s; the whole thing can stay "on" while landed with the boarding ramp open.
- Unproven: runtime alpha change on one shape of a skinned actor; the cull-flag swap is the safe first version
  (node moves on this actor are proven, 2026-12-12 bend test).

## 6. Animation set (driven from ship state)
Proposed names; 30 fps; loops are seamless. Clips only move **non-core** bones (core: breathing <= 2 cm).

| Clip | Trigger (ship state) | Notes |
| --- | --- | --- |
| `idle_breathe` | always, layered | Gills/organs pulse; rate goes up with stress |
| `cruise_swim` | throttle 0-1 (blend weight) | Fin/wing/tail wave travelling nose to tail across linked segments |
| `boost` | boost active | Wings tucked, tail driving hard |
| `turn_<L|R>`, `pitch_<U|D>` | yaw / pitch rate | Spine bend outside the core, head leads |
| `look_at` | target direction | Procedural on Neck/Head/Eyes, clamped |
| `fire_<weapon group>` | weapon fire | Jaw open, organ flash |
| `hit_<zone>` | damage to a module | Flinch of that segment |
| `grav_jump_charge`, `grav_jump` | grav jump spool | Curl, organ glow peaks |
| `land_deploy`, `land_idle`, `takeoff` | landing / takeoff | Legs or tendrils out, ramp tongue down |
| `dock` | docking | Port organ opens |
| `disabled` | ship disabled | Limp fins, slow breathing |
| `kitten_pod_open`, `kitten_pod_close` | kitten unleashed / back in the pod | Pod petals or lids only (0.4 s) |
| `mood_<content|hungry|tired|alarmed>` | creature panel state | Layered tone on the idle |

## 7. Creature panel (our UI)
OSF UI web view (like the F7/F8 Arcane Conduit menus), shown only while seated in `Mount_PilotSeat`. Proposed fields:
mood, hunger, stamina, per-segment health (from per-module hull damage), limb state (each free chain: ok / injured /
severed), organ status (heart = reactor, mesh gland = shield, grav organ). Values live in DynamicAV-style declared
actor values or a per-save sidecar (`SFCF::SaveSidecar`), never in a file keyed by save name.

## 8. Rules for anyone building this
- **Local models only** for art (local SD 3.5 + TRELLIS). No hosted image or mesh generators.
- **Clean room:** never use Creation Kit sources or other mods' source code. CommonLibSF stays a submodule.
- **Archives:** loose NIFs under `Data/Meshes/ArcaneConduit` do not load. Rigs and meshes go into
  `ArcaneConduit - Main.ba2` (Claude packs it with `anim_textdata.py --stage`).
- **Plugins:** new records go in a small-master `.esm` whose only master is the base game; other mods' records are
  bound by EditorID at runtime. Biometal ship records live in `MadScience_Biometal.esm` (free block 0xC40-0xFFF;
  claim the block on the agent hub before use). EditorIDs of Biometal ship parts must contain `Biometal`.
- **Builds stage only** (to `Build/Data`); installing is a separate step. No hard-coded paths in tools (use `sfpaths`).
- **Units:** game positions are metres; some older modules still use 70 units/m: check before trusting a radius.
- **Do not:** write `kIsAMount`, hook the horse camera, retarget the game's behaviour graphs, or move the player with
  `SetPosition`.
- **AI art credits:** label generated art (trainedAlgorithmicMedia) and add it to `ArcaneConduit/CREDITS.md`.

## 9. Work packages for ChatGPT
Each ends in files Claude can drop into the build. Put each in its own folder (`livingships_taskN/`) and zip it.

**Task 1: pilot rig, Space Shark (`scSpaceShark`)** (pilot hull decided by the user 2026-12-12: the Shark goes
first, the Dragon follows in Task 3). Start from `SFMAG/dist/jobs/scSpaceShark/input/model.glb`.
Deliver: `scSpaceShark_rigged.glb` (the same mesh, weighted to the `fish` skeleton, Y-up metres, orientation and
size unchanged); `scSpaceShark.skeleton.json` (schema in 10); a top and side render with bones and sockets shown;
the interior sockets on its main deck (floor z -1.48, y -7.3..6.7, x -3.8..1.2, headroom 4.4 m) including
`Mount_PilotSeat`, `Mount_KittenPerch_Cockpit`, two `Mount_KittenPerch_NN` and `Mount_KittenDock`.
Also on the Shark: the kitten pod (5.5a) behind the dorsal fin root: the membrane as its own shape and material
(`scSpaceShark_KittenPod_color/_rough/_glow.png` plus an opacity map), `Pod_Petal_*` bones, `Mount_KittenPod`,
`Kitten_Tether_Anchor`, and the `kitten_pod_open` / `kitten_pod_close` clips (can go with Task 2).
Acceptance: every vertex weighted (sums 1.0, max 8), core bones cover the whole deck volume, all sockets inside the
hollow on level floor, `Link_Rear` at the tail joint, the pod closes fully over a 0.35 m kitten and opens wide enough
for it to leave straight up.

**Task 1b: the tether.** `KittenTether.glb`: an organic cord on a 24-bone chain (`Tether_00..23`), about 4 m at rest
(the runtime stretches and repeats it), 3-4 cm thick, tileable texture along its length, plus a small end clip piece
shaped for the kitten's back harness. Up to 3,000 triangles.

**Task 2: clips for the pilot.** `idle_breathe`, `cruise_swim`, `turn_L/R`, `boost`, `hit_head`, `land_deploy`,
`disabled` as glTF animations on Task 1's rig (one GLB per clip or named actions in one GLB).

**Task 3: segmented proof, Biometal Dragon.** Head (`scBiometalDragon`, 60 m, the hall the user walked), one
`scBiometalDragonSegment`, `scBiometalDragonTail`. Same deliverables as Task 1 for each, plus `Link_*` sockets
that line up when the three are chained. Dragon interior: head chamber (cockpit) y +18..+27, floor about z -4.4;
great hall y -4..+16, floor about z -9 (survey main deck floor -6.32); aft gallery y -5..-22. The hall-to-head
3.5 m step still needs a ramp: leave `Mount_*` sockets on both levels.

**Task 4: remaining head hulls by body plan** (order: Manta Guardian, Whale, Void Shark, Sentinel, Research, the
other fauna). One rig + skeleton.json + renders each. Hulls with `interior.walkable: false` get no interior
sockets until a deck is grown.

**Task 5: segments, tails, wings, flukes, drones** (link sockets matter most).

**Not ChatGPT's job** (Claude does the game side): NIF export, skeleton.rig, Havok scaffold, archives, plugin
records, the `LivingHull` DLL module, CreatureMount / kitten perch code, the OSF UI panel, install and in-game tests.
ChatGPT may *propose* C++ for those as patches, but must base it on the current files.

## 10. skeleton.json schema (one per hull)
```json
{
  "hull": "scSpaceShark",
  "body_plan": "fish",
  "units": "metres",
  "frame": "glTF Y-up in the file; game +Y nose / +Z up after conversion",
  "bones": [
    {"name": "Root", "parent": null, "head": [0, 0, 0], "tail": [0, 0.5, 0], "roll_deg": 0, "kind": "root"},
    {"name": "Core_01", "parent": "Root", "head": [0, -2.0, -0.5], "tail": [0, 2.0, -0.5], "roll_deg": 0, "kind": "core"},
    {"name": "Fin_Dorsal_01", "parent": "Core_01", "head": [0, 0, 4.0], "tail": [0, -1.5, 5.5], "roll_deg": 0, "kind": "deform"}
  ],
  "sockets": [
    {"name": "Mount_PilotSeat", "parent": "Core_01", "pos": [0, 5.5, -1.48], "yaw_deg": 0, "connect_point": "P-Mount_PilotSeat",
     "floor_check": {"level": true, "headroom_m": 4.2}},
    {"name": "Mount_KittenPerch_Cockpit", "parent": "Core_01", "pos": [0.9, 6.2, -0.6], "yaw_deg": 0,
     "connect_point": "P-Mount_KittenPerch_Cockpit", "pad_m": [0.45, 0.32]}
  ],
  "core_bones": ["Core_01"],
  "notes": "free text: what is unsure"
}
```
Positions in that example are placeholders; use the hull's real geometry. `pos` is in the **game frame**
(+Y nose, +Z up) so it can be checked against the survey numbers directly.

## 11. Open questions for the user
1. ~~Pilot hull~~ Decided 2026-12-12: **Space Shark first** (`scSpaceShark`), then the Dragon.
2. ~~Kitten outside~~ Decided 2026-12-12: yes, in a secure semi-transparent pod it is fired from on a tether and
   reeled back into (5.5a). Still open: does the kitten reach the pod through an inside passage, and may it be cut
   loose from the tether?
3. Interiors in flight: keep walking the hull hollow itself (needs the ship's interior cell built from the hull mesh)
   or keep vanilla habs for now and use the hollow only when landed?
4. Should wings/tails get moving collision in space, or does collision stay in the rest pose?
