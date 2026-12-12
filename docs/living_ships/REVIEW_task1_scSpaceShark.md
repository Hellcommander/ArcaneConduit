# Review: Task 1 + 2, `scSpaceShark.blend` (ChatGPT, 2026-12-12 09:33)

Checked by Claude in Blender 5.2 (read-only, scripts in the blend disabled) against LIVING_SHIPS_HANDOFF.md Task 1/2
and living_ships_rig_spec.json. Ray checks use the hull at rest pose; "near" = hull vertices within 1.5 m.

## Passes
- Mesh untouched: 87,052 vertices, the same as `SFMAG/dist/jobs/scSpaceShark/input/model.glb`; at game size
  (12.09 x 24.05 x 10.63 m vs survey 12.1 x 24.0 x 10.6), nose at +Y, Z up.
- Weights: every vertex weighted, sums 1.0, at most 4 bones per vertex. 33 deform bones, all on one armature.
- Core: `Core_01..06` run nose to tail; the hull around every interior seat, bunk, workbench and kitten spot is
  weighted 100 % to core bones; core bones move 0.0 cm in every clip.
- Sockets: all 12 sockets the spec asked for at the time are there, as empties parented to `Core_04`. Every interior
  one is enclosed by the hull and sits 3-40 cm above the floor below it. Pilot seat floor: 3.9 deg, 3 cm unevenness.
- Clips: all 8 of Task 2 (`idle_breathe`, `cruise_swim`, `turn_L/R`, `boost`, `hit_head`, `land_deploy`,
  `disabled`); the looping ones end where they start.

## Fix list
1. **Kitten pod + tether missing** (spec added after this file was made; handoff 5.5a): `Mount_KittenPod`,
   `Kitten_Tether_Anchor`, `Pod_Petal_01..06` + the translucent membrane shape, behind the dorsal fin root on a core
   bone; clips `kitten_pod_open` / `kitten_pod_close`; Task 1b `KittenTether.glb`.
2. **Frame rate:** the file is 24 fps; deliver clips at **30 fps** (same durations).
3. **`Pad_Mount_*` (9 small platforms)** are loose meshes with no parent and no weights, so they would not export
   with the hull. They are useful (several floors under sockets are sloped: KittenPerch_01 14.4 deg, Workbench 11.9,
   KittenDock 11.1; the limit is 10): join them into the hull (or one `Pads` shape) and weight them 100 % to `Core_04`.
4. **`Mount_KittenPerch_01`** (-2.3, -3.8, -2.28) is wedged: wall 0.20 m on one side, 0.40 m on the other; the pad needs
   0.40 x 0.30 m clear plus room to jump on. Move it to open floor.
5. **`Light_Interior_01`** (-2.2, -3.6, 3.60) is inside the hull skin (5 cm from the wall, 14 cm under the ceiling
   surface): pull it into the open hall.
6. **`Mount_DockingPort`**: the hull around it is 43 % weighted to `Fin_Dorsal_01/02`, so the port surface moves when
   the dorsal fin flexes. Move the port off the fin base or weight that patch to core.
7. **Head motion:** `Head` never moves in any clip (turns should lead with the head; `hit_head` only moves `Jaw` and
   fins). Add head lead in `turn_L/R` and a head flinch in `hit_head`.
8. **Pectoral fins** sit 0.23 m (L) / 0.43 m (R) away from their rest pose in *every* clip, even `idle_breathe`.
   Either the rest pose is not the mesh's real fin shape, or the clips should start from rest: check which.
9. Delete the stray `Icosphere` object.

## Second delivery: `livingships_task1.zip` (2026-12-12 10:07): ACCEPTED
All nine fixes done, checked the same way:
1. Pod: `KittenPod_Membrane` (own translucent material, 3,744 tris), `Pod_Cradle`, `Pod_Cushion`, `Pod_Petal_01..06`
   on `Core_04`; `Mount_KittenPod` (-1.72, -3.62, 4.04) sits between the dorsal spines, hull around it 99 % core.
   `kitten_pod_open/close` (0.4 s) fold each petal 32 deg and shrink it; a 0.35 x 0.13 x 0.25 m kitten box fits under
   the closed dome and has a clear way straight up when open. `Kitten_Tether_Anchor` 0.36 m behind the pod centre.
   Tether `KittenTether.glb`: 24 bones `Tether_00..23`, 4.0 m cord 3.8 cm thick + hook and spring gate, 2,868 tris.
2. 30 fps, same durations.
3. Pads joined into one skinned `Pads` mesh on `Core_04`; floors under pilot seat, workbench and kitten dock now
   exactly level (0 deg).
4. `Mount_KittenPerch_01` moved to (-1.22, -3.78, -1.97): walls 0.70-1.94 m away, its pad is level.
5. `Light_Interior_01` moved into the open hall (1.2 m under the ceiling, 1.8 m+ from the walls).
6. Docking-port patch weighted to core (0 % fin).
7. Head leads `turn_L/R` (9.5 deg) and flinches in `hit_head` (9.2 deg + jaw).
8. `idle_breathe` no longer moves the pectoral fins; they move only in boost / cruise / disabled / land_deploy.
9. Stray object gone. Both GLBs carry the skin; `scSpaceShark_clips.glb` has all 10 animations.

Notes, no action needed from ChatGPT:
- Kitten perch pads are 0.42 x 0.31 m, just over the 0.40 x 0.30 minimum.
- `encounter_candidates.json` (placements for the third-party Dynamic Scenes Engine, on scFaunaResearch) is outside
  this task and is not used.
- Game-side next: Step 0 (does skinned geometry on a ship module follow moved bones in game), NIF / rig export,
  then the LivingHull driver, kitten pod and tether runtime.

## Not a problem
- `Link_Rear`, `Sensor_Window`, `Mount_DockingPort`, `Mount_LandingRamp` sit on or outside the skin by design.
- Connect-point names (`P-...`) can be added by the build from the socket names.
