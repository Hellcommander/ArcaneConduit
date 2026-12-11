# Handoff: Robo-Kitten mesh fixes and improvements (2026-12-10)

For: ChatGPT. From: Claude, on the user's request ("handoff to chat gpt Fix Robokitten Mesh to improve the work more").
All paths are relative to the game folder `D:\games\Steam\steamapps\common\Starfield`.

## What you are working on

The new-body Robo-Kitten. It has one soft creature-style skin with rigid armour plates, baked colour, roughness, normal
and metal maps, round eyes with lids, a mouth that opens, boosters and a bladed tail.

- **Source of truth:** `SFMAG/dist/jobs/robo_kitten_smooth/rig/robo_kitten.blend`.
- **Built by:** `SFMAG/tools/blender/_robo_kitten.py` (fit / export), run with `KITTEN_SMOOTH_BODY=1` and `KITTEN_ART`.
- **Installed in the game:** the 16:33 install of 2026-12-10, which added the new clips (below). Its mesh is the 15:52
  fit of the blend.

### Pipeline: fit/export → stage → pack → install

1. Fit and export the job with `_robo_kitten.py`, which writes `sgb_export/`.
2. Stage it:

   ```
   python ArcaneConduit/tools/robokitten_candidate_assets.py
   ```

   This writes to `Build/RoboKitten-Smooth/Data`. Pass `--stage <folder>` to stage elsewhere.
3. Pack it:

   ```
   python ArcaneConduit/tools/robokitten_candidate_pack.py
   ```

   This writes to `Build/RoboKitten-Smooth/Mod`. Pass `--root <folder>` for another set.
4. Install it, with the game closed:

   ```
   python ArcaneConduit/tools/robokitten_candidate_install.py --data-plan
   python ArcaneConduit/tools/robokitten_candidate_install.py --data-apply
   ```

   `--data-plan` shows what would change; `--data-apply` backs up, installs into Data and Build/Data, and verifies.

## Known defects (mesh QA audit, 2026-12-10)

The audit is `SFMAG/tools/blender/_mesh_cleanup.py audit --model <blend or glb>`, run on 11,527 vertices /
21,931 triangles.

**Clean:**
- skin weights: all weighted and normalised, max 6 influences;
- UVs;
- no degenerate or duplicate faces, and no edges shared by 3 or more faces;
- transforms applied.

**28 flipped edge pairs in the installed mesh:**

| Where | Pairs | State |
|---|---|---|
| Lit core at the bottom of each booster nozzle (faces into the pod) | 16 | fixed in `_robo_kitten.py` and the blend; not exported or installed |
| Tail joint plug and cap | 8 | fixed in `_robo_kitten.py` and the blend; not exported or installed |
| Rim of `Eyelid_R` | 4 | not fixed |

For the eyelid: in `add_eyelids` (`_robo_kitten.py`, about line 2428; the winding test is near line 2550), orient the
lid faces away from the eyeball centre `ball` instead of testing against `out_dir`.

A re-export, stage, pack and install puts the booster and tail fixes in the game.

## Do not

- **No generic cleanup on this body:** don't run `_mesh_cleanup.py clean`, merge by distance, or delete loose islands.
  These are deliberate separate pieces:
  - 71 separate pieces: 16 armour plates, 24 teeth, the tongue, 10 whiskers, 2 booster pods with their plates, the tail
    ring, 2 eyelids, and the tail section with its plug and cap;
  - 983 open edges (the plates are open sheets, the teeth open cones);
  - 51 coincident vertex groups (the lip line, the tail joint rim).
- **No renaming or removing these bones:** the animation graph, the brain plugin and the equipment look them up by
  name.
  - `COM`, `Root`, `Spine_01..03`, `Neck`, `Head`, `Jaw`;
  - `Eyelid_L/R`, `Whisker_L/R`, `Ear_L/R`;
  - `Tail_01..04`, the `Leg_*_01..03` bones;
  - `DirectAt`, `C_Head1`;
  - every `Sensor_*`, `Mount_*`, `Armor_*`, `Clothing_*` and `BoosterExhaust_*` node.
- **Keep the tail tip:** `Sensor_TailTip`, at the blade point (child of `Tail_04`, +Y along the blade), is where the
  laser, flamer and siphon fire from.
- **Keep the per-bone custom properties** the clips read:
  - `close_x` on the eyelid bones;
  - `open_x` on `Jaw`;
  - `blade_dir` on `Tail_04`.
- **Don't change the rest pose** without re-checking the clips. The crouched rest pose is the sneak/stalk base, and
  every other clip stands on the upright base solved from it.
- **Local models only** for any generated texture or mesh (local SD / TRELLIS through the GPU lease). No hosted
  generators.
- **Never install while Starfield is running.** Use only the install tool above. Don't touch other mods' files.
- **No bot test runs that take focus** while the user is working. Launch the game only through MO2.

## Animation clips you get for free

Since 2026-12-10, 63 authored clips (`k_*` stems) come with every export. They are in
`SFMAG/tools/blender/_robo_kitten_moves.py`, registered in `_robo_kitten_anim.py`. They cover:
- the sneak, swim and climb sets;
- attack variants, threats, wallow, underground ambush, dodges, jumps, knockdowns and heavy hits.

They move the jaw, eyelids, whiskers and ears.

If the mesh changes proportions, re-render key poses and check for floor sinking or tearing. The Blender rig is about
1/2.8 of game scale (hip height 0.14), so the clips' body moves are sized for that.

## Worth improving (open)

- **Textures:** they are Astra's set re-baked at 1024 onto the new UVs, not her 2048 paintings. A 2048 bake would bring
  back detail.
- **Tearing in deep poses:** check these spots in the new poses as well, especially wallow (on its back), knockdown
  (on its side), climb (body pitched 72°) and the rear-up claw. Known spots, noted in `_robo_kitten_anim.py`:
  - the chin fuses to the right front paw in a crouch: the nap curl and the power-down were bent away from it;
  - the hind thigh plates tear off the body plates when the hips swing far.
- **Check renders:** `SFMAG/dist/jobs/robo_kitten_smooth/compare/`, in particular:
  - `face_concept.png`, `astra_look.png`;
  - `tail_section.png`, `boosters_concept.png`;
  - `move_clips_fixed.png`.

## When done

Re-run the audit and confirm 0 flipped pairs. Re-stage, pack and install with the game closed. Then add a dated note
under the mesh section of `ArcaneConduit/docs/ROBO_KITTEN.md` saying what changed.
