# Art brief for Astra (ChatGPT): Robo-Kitten and friends

Written 2026-12-07. Each task below is sized to fit one ~5-hour usage window, and ends in files Claude can drop into the
build without hand fixes. Claude does the game side (rigging, material files, archives, plugin records, scripts), so
Astra's job ends at clean art files.

**General rules for every task**
- Deliver **GLB** for meshes and **PNG** for textures and images. No FBX, no Blender files needed.
- **Keep the orientation and rough proportions of the file you start from.** The build scales and places it.
- **Textures: 2048 x 2048 PNG, no transparency unless asked.** The build converts to DDS and drops to 1024 in game.
- **UV rule (important):** keep UV islands **large** (whole plates, whole limbs). Thousands of tiny islands bleed
  together in the game's mipmaps and the model turns to "confetti" at a distance. That is what broke the first kitten.
  If the UVs from the AI generator are tiny-island soup, re-unwrap into big islands, or paint onto a simple spherical
  or cylindrical projection.
- **Look:** dark brushed gunmetal, not mirror chrome (average colour brightness about 15 %, roughness 0.5-0.8). Red
  accents for the optics and seams, like the concept art. Pink-red claw tips are fine.
- **Separate maps per material** (file names in each task): `_color`, `_rough` (white = rough), `_metal` (white =
  metal), `_glow` (black everywhere except what should light up), and `_normal` only if it is a real sculpted-detail
  normal map (OpenGL style, green up). If unsure, skip the normal map; a wrong one makes the surface look crumpled.
- Polygon budget: kitten body up to 60,000 triangles; props up to 15,000.
- Put everything for one task in one folder named after the task (for example `astra_task1/`).

---

## Task 1: finish the kitten's textures (in progress: the edited GLB)

Start from the hand-edited GLB already in progress (the one with the red slit optics, brow plates and sensors).

Deliver `astra_task1/`:
- `model.glb`: the edited kitten, **one mesh, one material**, big UV islands (see the UV rule).
- `RoboKitten_Body_color.png`, `_rough.png`, `_metal.png`, `_glow.png` (optics, seam lines, tail-blade edge),
  optional `_normal.png`. All on the GLB's own UV layout.
- Two screenshots: three-quarter view and face close-up (for checking it against the game).

Keep: the four-legged stance, the raised segmented tail with the blade tip, the ears and the claws. The rig is fitted
automatically to the body, so do not merge the legs together or fuse the tail to the back.

## Task 2: upgrade looks (Mk II-IV per part)

The kitten has five upgradeable parts: **Plating, Blades, Servos, Optics, Core** (marks I-IV). Visible upgrades,
texture-only, on Task 1's UV layout:
- Plating Mk II-IV: progressively thicker-looking plates, rivets, battle scratches on Mk IV.
- Blades Mk II-IV: brighter, sharper claw and tail-blade edges (Mk IV with a faint red edge glow).
- Optics Mk II-IV: stronger optic glow, an extra sensor ring on Mk IV.

Deliver `astra_task2/`: `RoboKitten_Body_color_MkII.png` / `_MkIII` / `_MkIV` and matching `_glow_MkII...`.
If a full colour map per mark is too much, deliver **overlay masks** instead (white = the area that changes) plus one
example of each finished mark.

## Task 3: the Kitten Dock

The dock is currently a borrowed vanilla robot pod. Wanted: a **cat-sized charging bed** the player builds at an
outpost. The kitten is boot-high (about 25 cm at the shoulder, 45 cm long without the tail).
- Low round or hexagonal base, about 70 cm across and 20 cm tall, with a cushioned hollow it curls up in.
- A small charging arm or cradle at the back with a red status light; a slot for the Caelumite core on the side.
- Same industrial gunmetal style as the kitten; it should look like Starfield outpost hardware (NASA-punk), not a pet bed.

Deliver `astra_task3/`: `KittenDock.glb` (one mesh, base flat on the ground at height 0), `KittenDock_color.png`,
`_rough.png`, `_metal.png`, `_glow.png` (status light, charging contacts), and a screenshot.

## Task 4: the Packed Robo-Kitten (travel shell)

The kitten folds into an inventory item to carry it through the Unity. Starfield shows inventory items as small 3D
models, so this needs a mesh:
- A palm-sized (about 20 cm) armoured egg or capsule with cat-ear bumps on top, a red optic slit, and a carry handle.
- Same style and colours as the kitten.

Deliver `astra_task4/`: `PackedKitten.glb`, `PackedKitten_color.png`, `_rough.png`, `_metal.png`, `_glow.png`.

The **Kitten Remote** (the item that opens the command wheel) can be done in the same window if there is time: a
small handheld fob with a paw-print button and a red light, `KittenRemote.glb` plus the same four maps.

## Task 5: command wheel icons and a portrait

The command wheel is an HTML/SVG radial menu. Wanted: simple, bold, single-colour icons that read at 48 px.
- Branch icons (6): MOVE, ENGAGE, STEALTH, GADGETS, CARE, TRICKS.
- Order icons (27): Follow, Hold here, Come back, Attack target, Distract target, Free to engage, Stay hidden, Scout
  ahead, Snatch item, Silent hunt, Mission log, Ride shoulder, Disarm, Pounce, Spell relay, Pet, Status, Rename, Silent
  mode, Send to dock, Compartment, Journal, Chase tail, Sit and stare, Bat a toy, Hop up.
- A small **portrait** of the kitten (head and shoulders, 512 x 512) for the Status and Journal screens.

Deliver `astra_task5/`: **SVG** preferred (one file per icon, white strokes or fills on transparent, named like
`icon_follow.svg`), otherwise 128 x 128 PNG with transparency; `portrait.png`.

## Task 6: animation key poses (only if Astra can edit armature poses in a GLB)

The kitten's animation set lacks these. They must be made **on the kitten's own skeleton**: Claude will hand over a
rigged GLB (`robo_kitten_rigged.glb`) before this task starts. Do not rename, add or remove bones.

Bones (child < parent): Root, COM < Root, Spine_01 < COM, Spine_02 < Spine_01, Spine_03 < Spine_02, Neck < Spine_03,
Head < Neck, Jaw < Head, Ear_L / Ear_R < Head, Tail_01 < COM, Tail_02-Tail_04 (chain), Leg_FL_01-03, Leg_FR_01-03,
Leg_BL_01-03, Leg_BR_01-03 (each chain from COM). Leave RatSwarm_mrRigRoot, CharacterBumper and CharacterController
alone.

Wanted (each as a named GLB animation, 30 fps; if only static poses are possible, 3-5 key poses per clip is enough
and Claude fills in the motion):
| Clip name | What | Length |
|---|---|---|
| `knead` | front paws alternately press down, eyes half closed | 3 s loop |
| `stretch` | front legs forward, rump up, then back to standing | 2.5 s |
| `groom` | licks a front paw, wipes it over the ear | 4 s |
| `stealth_walk` | crouched low walk, belly near the ground, tail low | 1.2 s loop |
| `swim_paddle` | head up, all four legs paddling | 1 s loop |
| `jump_up` | crouch, spring, front paws reach, land | 1 s |
| `tail_chase` | spins after its own tail | 2.5 s loop |

Deliver `astra_task6/robo_kitten_anims.glb` (the rigged kitten with those animations).

## Task 7: Thornquill Rat clean-up (when the kitten work is done)

The Thornquill Rat (the other custom creature) has the same problems the kitten had: confetti UVs and a too-glossy
material. Same deliverables and rules as Task 1, on its GLB (Claude will hand it over), files named
`ThornquillRat_Body_*.png` and `model.glb` in `astra_task7/`.

---

**Suggested order:** 1 (in progress) -> 3 -> 4 -> 5 -> 2 -> 6 -> 7. Tasks 3, 4 and 5 are self-contained: nothing in the
game has to change before they can be used.

---

## Feedback on delivery v2 (1), 2026-12-07

Taken into the game: the mesh, the textures (darkened to the agreed ~15 % brightness) and the walk with planted paws.
Two fixes were made on our side, so please keep them in later work:
- **Left leg glitch:** the leg solver's knee direction came from the rest pose, which on the nearly straight front legs
  is almost along the leg, so it flipped sides mid-swing (left front leg 55-67 degrees a frame, run up to 131).
  `_robo_kitten_walk.py` now uses a fixed fore/aft knee direction and keeps every rotation track on one hemisphere
  (no sign flips). Your original is kept as `_robo_kitten_walk.py.astra`.
- **Plates moving too much:** the seam-pivot pass (`_robo_kitten_pivots.json`) added 1-10 cm of per-frame movement to
  the leg bones. It is off now (`KITTEN_PLATE_PIVOTS=1` turns it back on). If seams need hiding, prefer overlapping
  plates in the mesh over moving pivots.
- Check new clips for speed: no leg bone should turn more than about 20 degrees per frame in a walk, 30 in a run.
