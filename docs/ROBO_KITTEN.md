# Robo-Kitten companion (design draft, 2026-12-07)

Status: **step 1 built and installed 2026-12-07 (mesh, rig, kitten clips, creature records); not yet seen in game.** Reference: `art/creature_refs/robo_kitten/a.webp`
(user image: chrome-plated kitten, red glowing eyes and seams, scorpion-like segmented tail with a red blade
tip, steel claws, low stalking pose).

The user's brief: a buildable robot kitten companion that you can repair when it is damaged or destroyed.
It is fast, it cuts (bleed), and it distracts enemies.

## Gameplay

| Pillar | How it plays |
|---|---|
| **Build** | You build a **Kitten Dock** at an outpost or in the ship (outpost build menu). The first time you activate it, it asks for parts and assembles the kitten. You can only have one kitten. |
| **Fast** | About 1.8x player run speed, small body, dashes at targets. A low capsule lets it run under enemy aim. |
| **Cuts** | Claw swipes and tail-blade stabs do low direct damage plus a stacking **Laceration** bleed (damage over time, 3 stacks max). The tail stab hits armoured targets harder. |
| **Distraction** | Every ~12 s in combat it **Pounces & Taunts**: it leaps at the enemy closest to the player. That enemy and up to 2 others nearby switch to attacking the kitten for ~6 s. It dodges sideways when it is shot at (evasion buff, not invulnerable). |
| **Damaged** | Below 100% health, activate it and choose "Patch up": spends 1 Med Pack or 2 Aluminum and heals it fully. It also heals slowly out of combat. |
| **Destroyed** | At 0 health it does not die. It **powers down** where it fell: sparks, red eyes off, cannot be targeted. Out of combat you activate the wreck and choose "Repair": spends 3 Aluminum, 2 Copper and 1 Isocentered Magnet. If you leave the planet, it goes back to the Dock as a wreck, and you repair it there for the same parts. It is never lost for good. |
| **Dismiss / call** | Talk options (no dialogue lines, menu only): Follow, Wait, Go to Dock, Rename (later). |

Kitten stats scale with player level (level-linked leveled NPC), so it stays useful without being a tank.

### Build costs (first draft, to tune)
- **Kitten Dock** (outpost structure): 6 Aluminum, 4 Iron, 2 Copper.
- **Assembly** (at the Dock, one time): 8 Aluminum, 4 Copper, 3 Beryllium, 2 Isocentered Magnet,
  1 Zero-G Gimbal, 1 Microsecond Regulator. Unlocked by an Outpost Engineering skill rank, or by a research
  project in the Industrial tree (to be decided).

## Technical plan

### Plugin
A separate **small master `ArcaneConduit_RoboKitten.esm`** that lists only the base game as masters, per
the companion-plugin rule. Anything it needs from ArcaneConduit.esm is bound by EditorID at runtime
(a `RoboKittenBind.json` like the other bind files), but nothing in the core loop needs that. The builder
writes only to Build/Data; `install_build.py` installs it as a separate step.

### Records (about 20)
| Record | What it is |
|---|---|
| RACE `Arc_Race_RoboKitten` | Grafted from the working Rat Swarm race (same method as `inject_thornquill_rat.py`), with its own skeleton, DNAM animation folder, unarmed attack data, and a small bound box. |
| NPC_ `Arc_RoboKitten` | Essential + bleedout (this gives the powered-down state), joins PlayerFaction/CurrentFollowerFaction, aggression Aggressive, confidence Foolhardy, speed mult ~180. |
| ARMA/ARMO skin | Body skin, like the rat. |
| WEAP unarmed claws + tail | Two attacks, each with an enchantment that applies Laceration. |
| MGEF/SPEL `Arc_RoboKitten_Laceration` | Health DoT, stacks up to 3. |
| MGEF/SPEL `Arc_RoboKitten_Taunt` | Area spell cast by the AI package / script; the script redirects enemy targets. |
| MGEF `Arc_RoboKitten_Evasion` | Short evasion buff while it is being shot. |
| STAT/ACTI/FURN `Arc_RoboKitten_Dock` + outpost build COBJ | The dock and its build menu entry. |
| MESG menus | Patch up / Repair / Follow / Wait / Go to Dock. |
| QUST `Arc_RoboKitten_Quest` | Holds the alias for the single kitten, the dock ref, and wreck state. |
| PACK | Follow, Wait at a spot, Sandbox at the Dock. |

### Scripts (Papyrus)
- `arc_robokitten_dock.psc` (on the dock): assembly check and parts removal, spawning the kitten, wreck repair at the dock.
- `arc_robokitten_actor.psc` (on the kitten): `OnEnterBleedout` switches to the powered-down state
  (cannot be targeted, FX off, and with `SetRestrained` / ignore combat). `OnActivate` brings up the Patch up / Repair menus.
  It also runs a combat timer for the taunt: `FindRandomActorFromRef`-style search near the player, then
  `enemy.StartCombat(kitten)` on up to 3 hostiles.
- Following: `SetPlayerTeammate(true)` plus the alias package. It is a creature follower, not a companion
  with affinity.

An SFSE hook is only needed if `StartCombat` turns out not to redirect aggro in practice. Test this first.

### Asset pipeline (local models only)
1. Clean up the reference: a side-view/three-quarter turnaround with local SD (gpu_hub lease), then
   **TRELLIS** image-to-mesh. Hard-surface mode, not `--organic`.
2. Blender: decimate with `weld=True` (about 15-25k tris), then split the tail into segments for bones.
3. Rig. Use the proven own-skeleton route (Rat Swarm bone tree with a `Root` bone, rotated -X like vanilla)
   plus 6 tail bones. Procedural clips: idle, stalk-walk, sprint, pounce, claw swipe, tail stab, dodge,
   power-down slump, reboot.
4. Materials: chrome-steel base, red emissive mask for the eyes, ear interiors and seams. Textures go in
   "ArcaneConduit - Textures.ba2", and the actor folder plus AnimTextData in "ArcaneConduit - Main.ba2"
   (loose NIF/DDS files do not load).
5. Fur tufts on the cheeks and ears: skip them in v1, or do them as alpha cards later.

### Build order and how each step is checked
1. Mesh + rig + clips. Check: spawn the NPC in the test range, `creature_check.json` photo, walks on four legs.
2. Records + follower AI. Check: it follows, attacks, and a bleed shows up on targets.
3. Bleedout/powered-down + repair menus. Check: knock it down by hand, repair it, it comes back.
4. Taunt. Check: enemies switch target (watch it by hand; the bot does not walk the player around).
5. Dock + outpost build entry + assembly costs.

Steps 3-5 need the user to test movement and combat by hand (the bot must not move the player).

## Step 1 state (2026-12-07)
- Mesh: TRELLIS 512 from `a.webp` (job `SFMAG/dist/jobs/robo_kitten`), 48k -> 16.6k tris.
- Rig: `SFMAG/tools/blender/_robo_kitten.py fit|export`. Rat Swarm bone tree, Root bone, 4 tail bones along the
  real raised tail (tail_line), body verts below the tail root keep no tail weight. 53 clip files (kitten set, see Stances and clips).
  Exported with Void SFG Bridge 1.8.10 (installed into Blender 5.2 the same day; 1.2.1 kept in
  `%APPDATA%/Blender Foundation/Blender/5.2/scripts/addon_backups`).
- Plugin: `ArcaneConduit/tools/build_robokitten_plugin.py` -> `ArcaneConduit_RoboKitten.esm`, FE000800-805
  (NPC `Arc_NPC_RoboKitten` = 0x805), height 2.8. Assets: `robokitten_assets.py`; own archives
  "ArcaneConduit_RoboKitten - Main.ba2" (anim_textdata.py --archive ... --no-models) and "- Textures.ba2"
  (pack_textures.py --archive ... --root RoboKitten).
- In-game check: `modbot.py run robokitten_check` after fresh_game in ArcCELLTestRange (spawns only, no player moves).
  First run 2026-12-07 07:45: spawned with 3D (FE03C805 at load index 03C), user saw it: tiny, frozen in the
  crouch, not moving. Clip headers match the rat's working clips. The run was wrecked by MadScience
  `Wetness: MaterialFx::Soak` stalling up to 2.4 s per call from 07:44:50 (fps 250 -> 39) before the
  spawn, so the frozen pose is not yet blamed on the clips; re-test once that stall is fixed.

## Stances and clips (user asked 2026-12-07; built the same day, unseen in game)
- The generated pose (low crouch, front paw reaching) is the **stealth stance**: the ambush clips
  (furniture/ambush idle/enter/exit) keep it. Every other clip sits on an **upright** base pose: COM raised and
  the legs straightened onto planted feet by IK (`_robo_kitten_anim.solve_upright`). The lift is the largest
  up to 45% of hip height that keeps every foot within 4 mm of the floor; it came out 25% (3 cm at model scale,
  about 8.5 cm in game at height 2.8).
- That needed knees where the mesh bends: `_robo_kitten.refit_legs` (the rat builder put them on the straight
  hip-foot line, so the bones had no reach left).
- Clips (`SFMAG/tools/blender/_robo_kitten_anim.py`, preview: `-- preview`, sheet `snapshots/anim_sheet.png`):
  lateral-sequence cat walk, bounding gallop with spine flex, tail held high with the sway in the curl,
  MeleeAttack01/02 = left/right paw swipe, MeleeAttack_Bite01 = tail stab over the back (the race's 2nd attack
  event), MeleeAttackPower01 = pounce (no race attack entry uses it yet), staggers = sidestep dodge hops
  (forward/back = recoil), death = power-down slump onto the floor, getup = reboot, diversion = taunt hops.
- Mesh tearing fixed 2026-12-07 (user: "mesh is stretched in at least 1 frame, same issue rat has").
  Audit `SFMAG/tools/blender/_robo_kitten_stretch.py` (every clip x 6 times, edge growth). Shipped mesh before
  -> after: worst stretch 23x -> 5x, stretched edges per frame ~1000 -> 200, the rump sheet in the tail stab gone.
  Causes and fixes (all in `_robo_kitten.py` / `_robo_kitten_anim.py`):
  * hard spine/tail weight cut at the back line -> continuous tail field (radial fade around the tail line,
    radius growing toward the bladed tip, smooth fade-in at the root);
  * leg weights reaching up into the rump -> `cap_legs`: leg weight fades out above each hip/shoulder over
    3.5 cm and toward the middle line;
  * glTF UV-seam splits -> weld before painting, then 20 passes of group smoothing;
  * upright IK turned the feet 66-93 deg -> IK aims the ankle; tail stab moved into the upper tail; pounce,
    groom, swipe and power-down leg extremes toned down.
  Still tearing up to ~4.4 cm (model scale, ~12 cm in game) at the leg/body boundary in the run, power-down
  and pounce: the mesh is bound in a crouch with thigh and body plates fused, so large leg swings pull them apart.
- Not done: the stealth stance only plays in ambush furniture; switching to it while the player sneaks needs
  the follower script (step 2) or a graph change. Clips are procedural and unseen in game.

## Brain v1 (built 2026-12-07, user: "build its brain first")
- `SFCoreFixes/plugins/ArcaneConduit/src/RoboKitten.{h,cpp}` (MadScience.dll) + Papyrus actuators
  `ArcaneConduit/Papyrus/Source/arc_robokitten.psc` (Befriend, FollowPlayer, Attack, Taunt, Calm, Dart).
- Finds every `Arc_Race_RoboKitten` actor near the player (EditorIDIndex), befriends it once (teammate, essential,
  off the stealth meter) and starts SurfaceMesh around it.
- Ladder every 0.25 s, first match wins: Attack order (15 s) > Wait order > Follow / Stealth follow (no foes;
  PathToReference to the player beyond 4 m, re-issued at most every 2 s, half speed and 1 m stop while sneaking)
  > Retreat (health < 40 % with a foe on it, 4 s) > Distract (>= 2 foes on the player: taunt the nearest onto the
  kitten, 12 s cooldown) > Guard (foe on the player within 6 m) > Harass (strike a foe that is not on the kitten
  for 1.2 s, withdraw to the player for 1.8 s, repeat).
- Engine calls only on changes. Bus out: `Companion.Kitten.State` (coalesced), `.Opening`, `.Taunt`; in:
  `.Command` (follow / wait / attack target / distract now). Sounds are a bus listener (hiss on strike/guard,
  servo on withdraw, hurt on retreat, power-down when downed, chirp on follow, meow on wait, swipe on an opening,
  taunt on a taunt).
- **Kitten Remote** (user, 2026-12-07: "silently command them via a remote item; thematic, and better for stealth
  which it is optimized for"). `Arc_Alch_KittenRemote` (aid item, so it fits a favourites hotkey; effect = vanilla
  RestoreHealthGeneric at magnitude 0) opens `Arc_MESG_KittenRemote`: Follow, Hold here, Attack my target, Distract
  my target, Come back now, Stay hidden (toggle: orders only, stealth follow), Cancel. The DLL catches the use
  (TESEquipEvent), Papyrus `arc_robokitten.ShowRemote` gives the item back and shows the menu, the pick returns via
  the native `arc_kittenremote_native.Choose`. Targets come from the player's aim (WorldRay aim point, nearest
  creature within 3 m of it; else the player's combat target). Silent: orders are confirmed by a short HUD line,
  never a sound, and the kitten's follow/wait/withdraw noises are muted while the player sneaks. Each kitten hands
  the player a remote when the brain first befriends it. Built 2026-12-07, untested in game.
- **Command wheel** (user, 2026-12-07: a UI element that opens to the command options, not a branching dialog,
  "like in some games like Mass Effect"). OSF UI menu view `arendeth.robokitten/command`
  (`ArcaneConduit/UI/SFSE/Plugins/OSFUI/views/...`): four branches on a ring, MOVE (Follow, Hold here, Come back),
  ENGAGE (Attack target, Distract target, Free to engage), STEALTH (Stay hidden; Hunt target and Ride shoulder greyed
  until built), GADGETS (Disarm, Pounce, Spell relay, greyed). Arrows/Enter/Esc or mouse. A pick sends
  `osfui.action("command", code)` to `arc_robokitten_ui.OnUIAction`, which closes the view and calls
  `arc_kittenremote_native.Choose(code)`; all decisions stay in the DLL. Codes 0-5 match the message box,
  7 = free to engage, 8 = stay hidden (explicit set/clear; 5 stays the message-box toggle). The remote opens the
  wheel when OSF UI is present and falls back to the message box otherwise; hotkey OpenWheelKey (OSF Settings,
  default F6, callback signature unverified). The DLL calls `arc_robokitten_ui.BindUi` once per game session
  (flag reset on kPreLoadGame) because OSF UI forgets registrations on load. Untested in game.
- **Hit reactions** (user, 2026-12-07). The donor creature bank has only stagger clips and the engine staggers only
  on heavy hits, so the brain does it: a TESHitEvent sink queues hits on kittens, the main tick plays vanilla
  `ActionStaggerStart` (Starfield.esm 0x138D2) via Papyrus `arc_robokitten.HitReact` (`PlayIdleAction`, after setting
  `staggerDirection` from where the attacker stands and `staggerMagnitude` 0.35), at most once per 0.9 s, never when
  downed. A hit during a harass strike ends the strike (withdraw at once). Bus `Companion.Kitten.Hit` -> hurt sound.
  The four stagger clips are now directional flinches (`flinch` in `_robo_kitten_anim.py`: jolt away from the blow,
  head ducks, jaw hisses, ears pin, tail bristles and shivers, a catch step on the knocked side, servo head shake).
  Untested in game: whether PlayIdleAction plays the stagger on this graph.
- **Mesh**: v2b again (user, after a v1 detour: "version 2 looks better in most ways, more armored"). The "broken"
  in-game look was the material, not the mesh: the normal map was a Sobel pass over the TRELLIS atlas (mean tilt
  0.25) = the conduit weapon's old "crumpled foil"; robokitten_assets.py now writes a flat normal map.
- **Navmesh fallback** (user: "build the surface mesh fallback"). `SurfaceMesh::Route` = A* over patches/links. The
  brain records a move intent (Follow -> player, Attack -> target); if the engine moves the kitten < 0.25 m in 1.5 s
  while it should go, it steers natively for 10 s (per-frame SetPosition + heading along the route: walk legs at
  4 m/s (1.6 sneaking), jump/drop legs as arcs, climb legs up the face then over), re-planning every 1 s, then
  hands back to the engine. Log: `engine path stuck ... steering over SurfaceMesh`. Untested; expect the walk
  animation not to play while steered (sliding) until the graph gets a speed input.
- **Jump away on melee hits** (user): a hit from an attacker within 3 m makes the kitten hop 2.5 m away from it,
  onto a perch (crate, barrel) within 3 m when there is one; ranged hits flinch instead. Log: `hops away from`.
- **Resting nap** (user: "idling for resting should be curling up like cats"): idle variation `flavor_b` (was groom)
  is a 12 s nap: lie down, curl to the right (left tore the chin from the right front paw, 73 mm; right = 41 mm),
  tail round the paws, slow breaths, ear flick, get up. Plays when the graph picks idle variations; a brain-driven
  rest (DynamicIdle) is not built.
- Not yet: perches/jumps/climbing (SurfaceMesh data is there, the brain does not use it yet), cover hiding
  (withdraws to the player instead), disarm, body-map climbing, infighting, carrier rune, stealth stance clips,
  command menu (the bus topic exists), power-down/repair.

## Overnight asset pass (2026-12-07, user asleep: "produce better assets")

### Smooth body and curl-up nap (2026-12-10)

The candidate preserves the 2048 painted atlas through DDS staging. Hip weights blend across the connected body skin, and the right foreleg clears the chin during the nap. The Blender audit found zero face-to-right-forepaw intersections across 360 nap frames. The main archive includes the correction in the nap state, relaxed idle and sleep furniture loop. In-game lighting, tail tracking and movement still need a live check.
Staged in Build/Data only; nothing installed, no game launched.
- **Mesh v2b**: the user's own image again (they asked why new references; the SD standing-pose attempts made
  spiders and bipeds and were dropped), TRELLIS hard-surface settings (25 steps, guidance 8, simplify 80,
  seed 77). Faithful to the image (cheek tufts, red ear interiors), crisper plates and tail. v1 GLB kept as
  `dist/jobs/robo_kitten/input/model_v1.glb`; candidates in jobs `robo_kitten_v2` (seed 1234) and `_v2b`.
  Stretch audit (undecimated, v1 -> v2b): worst tear 30.5 -> 26.9 mm, stretched edges/frame 730 -> 628;
  shipped (decimated 16.4k tris): stretched edges/frame 200 -> 118, median worst 3.25x -> 3.13x; the
  power-down pose is worse (48 mm).
- **Sound set**: 17 `robokitten_*.wav` in `Build/Data/Sound/ArcaneConduit` (meow, chirp, trill, purr, hiss,
  growl, taunt, hurt, step, servo, swipe, tailstab, pounce, powerdown, reboot, disarm, bat), robot-kitten
  voice per the user; DNA only from Noise Alchemy / Dark Fantasy packs (Cyborg, Robotic Steps, Metallic,
  Steam, Swords...). Not listened to by anyone yet; not wired to anything yet.
- **More frames** (user, morning 2026-12-07): every clip keyed on every frame (the rat bank keyed every 2nd/4th
  frame of long clips) and lengthened at 30 fps (idle 120, walk 36, run 24, swipe 28, tail stab 30, pounce 40,
  death/reboot 54...). **Event fix**: the .afx tags were the donor SwimmerA bank's frame numbers, far past the
  ends of the kitten's short clips (walk start `PathingBegin` at 74 in a 16-frame clip; departures, turns and
  deaths too), so they never fired: a likely cause of the kitten sitting still in game. `retime_events` now
  rescales them from each donor clip's real length (read from `Starfield - Animations.ba2`) and puts attack
  hit frames on the kitten's own strikes. Staged, not installed.
- **Smoother, more detailed motion** (user: "smoother animation by having more detailed frames"):
  overlapping action (`_with_follow`: tail segments and ears trail the body's change over the last 7% of the
  clip, more toward the tip; a rising body dips the tail), paws curl when lifted and roll off the toes at the
  back of the stride, weight shifts sideways in the walk with the head counter-turning, power-down head droops
  sideways (straight down it tore the chin off the fused right front paw). Upright solve now aims the toe
  with the foot bone locked (feet planted within 4 mm; lift 1.25 cm model / ~3.5 cm in game, the most the v2b
  legs allow with planted feet). Audit (shipped mesh): 196 stretched edges/frame (was 121 before the locked-foot
  IK; that is the price of grounded feet), worst 48.7 mm in power-down.
- **Collision added** (user: "it also needs collisions"). Vanilla creature skeletons (Critter, QuadrupedB,
  SwimmerA) turned out to carry no per-bone ragdoll, only a dynamic hit sphere on `COM` (motion type 2, filter
  520, with mass) and a floor capsule on `CharacterController` (motion type 0, filter 30; bigger rigs add bumper
  capsules). Our exports had neither (the Thornquill Rat neither). `tools/creature_collision.py` grafts the
  Critter's two physics systems onto those same-named nodes, resized: kitten sphere r 0.08 (model units, about
  22 cm in game), capsule r 0.07 nose to tail on the floor, mass 4 kg; volume/inertia/penetration rescaled, the
  capsule ends written in the controller node's own axes. `robokitten_assets.py` now runs it on every staging.
  Untested in game (hits, pushing, death fall).
- CREDITS.md has a Robo-Kitten section.
- To install (game closed), from the game root:
  `python tools/install_build.py --apply --only Meshes/Actors/RoboKitten --only geometries/74f9b4e6a1e278332c7e --only Textures/RoboKitten --only Materials/Actors/RoboKitten --only Sound/ArcaneConduit`
  then `python ArcaneConduit/tools/anim_textdata.py --stage --source Data/ArcaneConduit_RoboKitten.esm --archive "ArcaneConduit_RoboKitten - Main.ba2" --no-models`,
  `python ArcaneConduit/tools/pack_textures.py --stage --archive "ArcaneConduit_RoboKitten - Textures.ba2" --root RoboKitten`,
  and `python tools/install_build.py --apply --only "ArcaneConduit_RoboKitten - Main.ba2" --only "ArcaneConduit_RoboKitten - Textures.ba2"`.

## Requested additions (user, 2026-12-07): tactics, sound, AISS, commands

Not built. Order and details still to confirm with the user.

### Tactics
Combat behaviour the kitten picks by situation (Papyrus combat timer switches its combat style / package):
- **Ankle-biter** (default, user 2026-12-07): it fights from cover and only strikes when an opening shows.
  Loop: hide (behind cover, in the stealth crouch) -> wait for an opening -> sprint out -> slash the
  target's ankles in passing without stopping -> keep running to the next cover -> hide again.
  - **Opening** = any of: the target's combat target is not the kitten (busy with the player or someone
    else), the target cannot see the kitten (`IsDetectedBy` false: sneak attack), the target is reloading,
    staggered or turning away. No opening -> it stays in cover, so it rarely takes hits.
  - **Ankle slash**: low running swipe (new low-swipe clip, shared with the weapon "bat"), Laceration bleed
    plus a short leg hobble (SpeedMult -30% for 4 s, stacking to -50%) and a small stagger chance.
    **Sneak attack** when undetected: x2.5 damage and a guaranteed stagger.
  - **Cover**: cover-favouring combat style (CSTY cover search / flank weights high, "stay close" low) plus a
    script pick of the nearest cover point out of the target's line of sight (navmesh cover edges or
    furniture/large statics within 6 m); falls back to "behind the player" when nothing is near.
  - Pairs with the tiny size the user chose: hard to see, hard to hit.
- **Harass**: plain hit and run for open ground with no cover: swipe or tail stab, sidestep-hop out of
  reach, circle to the target's flank.
- **Guard**: stays within ~3 m of the player and goes for whoever is attacking the player in melee.
- **Hunt**: stealth stance (the crouch clips), stalks a target from behind, opens with a pounce (bonus damage
  and a short stagger). Uses the stealth stance the user asked for.
- **Distract**: the taunt (diversion clip) plus the aggro pull from the main design; picked when the player
  is low on health or several enemies focus the player.
- **Retreat**: below ~25% health it breaks off and runs to the player.

### Commands
Given through the kitten's activate menu, and a hotkey that targets what the player aims at:
Attack target, **Disarm target**, Distract, Hunt (stealth), Guard me, Follow / Wait, Return to Dock.
- **Disarm**: it pounces on the target's weapon arm (pounce clip), then the script unequips and drops the
  target's weapon (`GetEquippedWeapon` / `UnequipItem` / `DropObject`; check that these work on NPCs in
  1.16.244). Success chance from kitten level vs target level, ~30 s cooldown, never on bosses/essential NPCs.
  Check first whether Starfield still has Skyrim's Disarm effect archetype; if it does, use that instead.

### Built on the event bus (user, 2026-12-07: "make it use the eventbus")
The kitten's brain is a MadScience.dll module (`plugins/ArcaneConduit/src/RoboKitten.cpp`) on
`SFCF::Bus` (`SFCoreFixes/src/Util/Bus.h`), shaped like Casters' snapshot / plan / apply
(`AI.Caster.Plan.Result`). Papyrus shrinks to the menu and the dock; it publishes commands through one
native call. Bus rules hold: events carry FormIDs and scalars only, handlers re-resolve forms on the main
tick and expect them gone; loads drop queued events and bump the era.

| Topic | Delivery | Published by | Meaning (form / other / value) |
|---|---|---|---|
| `Companion.Kitten.Command` | main tick | Papyrus menu, hotkey | kitten / target / command id (attack, disarm, distract, hunt, guard, follow, wait, dock) |
| `Companion.Kitten.Plan.Result` | main tick (via `Offload`) | worker planner | kitten / target / mode; x,y,z = move-to point (cover spot, strike point) |
| `Companion.Kitten.Opening` | main tick | apply step | kitten / target / reason (busy, unseen, reloading, staggered) |
| `Companion.Kitten.Strike` | main tick | hit hook | kitten / victim / kind (ankle, sneak, tail, pounce); damage in x |
| `Companion.Kitten.Disarm.Result` | main tick | apply step | kitten / victim / weapon FormID or 0 on a miss |
| `Companion.Kitten.Weapon.Batted` | main tick | apply step | kitten / weapon ref / 1 = kept from its owner, 0 = play |
| `Companion.Kitten.State` | main tick, coalesced | apply step | kitten / 0 / follow, hidden, striking, playing, downed, rebooting |
| `Companion.Kitten.Repaired` | main tick | Papyrus repair | kitten / 0 / repair kind |

- **Planner** (Casters' snapshot / plan / apply on `Bus::Offload`): every ~0.25 s the main tick snapshots kitten,
  player, nearby foes and cover/perch candidates; a worker picks the mode (ankle-biter / harass / guard / hunt /
  distract / retreat / play) and the next point; `Plan.Result` comes back on the main tick, dropped if the era
  changed or it is stale. Which parts run where is settled per task by measurement (see the Broodmother notes).
- **Listeners, not calls**: sounds (`Audio::Play("robokitten_*")`) subscribe to `Companion.Kitten.**`
  (Strike -> swipe/tailstab, Opening -> tiny chirp, State downed -> powerdown, Disarm.Result -> disarm, Weapon.Batted -> bat);
  the HUD/notifications and any later AISS awareness feed subscribe the same way, so the brain never
  knows about them.
- `World.Load.Begin` (kNow): forget plans. `World.Ready`: re-find the kitten by FormID, resume follow.

### Behaviour graph (user, 2026-12-07: "needs animation behavior graphs")
**2026-12-07 late: own land graph, stances, own attacks, furniture (installed, untested in game).**
- `RoboKitten_NonStrafing.agx` (tools/kitten_graph.py) = vanilla Creature_NonStrafing + switches that prefix clip
  tags: ReadyRelaxSneakSwitch gains the engine's Sneak row (iSyncRelaxReadySneak 2); `iKittenSneak` 1 -> `Sneak_*`;
  `iKittenMove` 1/2/3 -> `Swim_*` / `Climb_*` / `Leap_*`; an assign node declares both ints (0 once). Prefixed
  rows all take the Ready branch, so attacks stay possible. Missing prefixed clips fall back to the plain tag.
- MadScience.dll `ApplyStance` sets them through the game's int setter (rva 0xF0A370, byte-checked; Climb's):
  sneak in Stealth/hidden/Scout/Hunt/Snatch; move = swimming, climb link (first 70 %), jump/drop link. Logs
  "stance: sneak N move N (set .. reads back ..)" for the first 20 changes: check it reads back.
- Clips (tools/kitten_quadc.py): QuadrupedC names one-to-one; Sneak (crouch: body down 34 %, legs re-solved to the
  same paw spots, tail low), Swim (nose up, paws stroke under the chest), Climb (stride turned nose-up), Leap (pounce
  minus its lunge) derived from the finished clips by `_robo_kitten_walk.variant_keys` (no Blender). Every .afx is
  QuadrupedC's, retimed to the kitten clip. QuadrupedC's additive flinches / lookdirections are left out.
- **2026-12-10: authored sets replace the stand-ins on the new body** (user: "implement real animations"). Before
  that, the Sneak, Swim and Climb sets were derived from the walk and run with no face motion, and about 39
  QuadrupedC names played the nearest kitten motion. `SFMAG/tools/blender/_robo_kitten_moves.py` (63 `k_*` motions,
  registered into `_robo_kitten_anim` so every kitten export writes them) authors each one, with the jaw, eyelids,
  whiskers and ears in it:
  - **Sneak** (from the crouched rest pose): a stalk with long planted phases, the head locked level, the tail low with
    the tip ticking and the eyes narrowed. Also a creeping trot, backing up, start/stop, pivot turns, and an idle
    that ends in the pre-pounce wiggle.
  - **Swim:** a dog paddle with the head held clear, squinting, whiskers fanned and the tail as a rudder. Treading,
    fast, start/stop and rudder turns.
  - **Climb:** belly to the wall, the body pitched 1.25 rad up about COM; diagonal reach-and-push, a bounding climb,
    clinging with a re-grip and a glance down, and sideways shifts.
  - **Attack variants:** side swipes (90/180), headbutt and side slam, lunge bite (which used to play the tail
    stab), mouth and tail shots with recoil, low tail sweep, and the power attacks: lunge bite with shake, rear-up
    double rake, charging ram and tail spin.
  - **Threats:** assess, back down, curious, intimidate (arched side-on hiss) and listen.
  - **Idles:** looking up, raking the ground.
  - **Wallow:** a roll on the back.
  - **Underground ambush:** dig in, buried watch, burst out.
  - **Others:** ambush to run, jump down, dodges, a jump launch/fall/land, knockdowns, critical hits, and a
    range-of-motion test.

  `robokitten_candidate_assets.use_authored_motions` maps the game names to them for the candidate stage only, and
  only for clips the export has (otherwise the old stand-in stays). Leap is still derived. Untested in game.
- Race attacks: Claw01 0.5, Claw02 0.5, Tail01 0.4, Bite01 0.45, Power01 (pounce) 0.6 (`KITTEN_ATTACKS`).
- Furniture: race SGNM Furniture.agx SRAF 7 and GeneratedSubgraphData rows AnimFurnAmbush / AmbushJumpDown / Graze
  / Sleep -> our furniture\<type> folders (sleep idle = curl-up nap). Nothing places such markers for it yet.
- Risks: prefix stacking and the NPC graph-holder cast are inferred, not seen; QuadrupedC attacks flagged Animation
  Driven use QuadrupedC root motion (lunge length may be big-creature sized).

**2026-12-07 evening: moved to the land graph.** Race SGNM is now `Creature_NonStrafing.agx` (QuadrupedC, like the Thornquill Rat and every vanilla small quadruped); root `RoboKitten_Root.agx` = Creature_Root with the QuadrupedC folder renamed. robokitten_assets.py copies the fixed kitten clips to QuadrupedC's 107 clip names (`QUADC_CLIPS`; turns, departures, stops, 15 attack variants, bleedout = ambush crouch); the race takes the rat's 24 attacks at 0.5 damage. Reason: on SwimmerA with soaring off the kitten never moved ("moved 0.00 m") or swung. Untested in game.

Before that the kitten borrowed the vanilla SwimmerA creature graph (race SGNM `Creature_Wrapping_SwimmerA.agx`, root
`RoboKitten_Root.agx` = Creature_Root with the folder renamed), so only the stems that graph asks for ever play,
and there is no state for the stealth stance, the low bat swat, the pounce as its own move or the taunt.
- **Step A, no graph edits:** one-off clips as `DynamicIdle` IDLE records (ENAM `DynamicIdle`, DNAM the
  kitten's root graph, GNAM the clip path; the route the Conduit weapon work found for the human graph),
  played by the DLL (`PlayIdle` / `NotifyAnimationGraph`) from the bus apply step: stealth enter/exit, bat,
  pounce, taunt, groom, power-down/reboot. First check: does DynamicIdle work on a creature graph at all.
- **Step B, own graph:** copy the wrapping graph to `RoboKitten_Wrapping.agx` (our file, so editing it is fine;
  never ship a replaced vanilla .agx) and add a stealth locomotion layer: graph variable `bKittenStealth`
  switching idle/walk/run/turn between the upright set and new crouched clips (`stealth_idle`,
  `stealth_walk`, `stealth_run`), set by the brain when the player sneaks or the tactic is Hunt/Ankle-biter
  in cover. The race SGNM then names our graph, so anim_textdata.py has to key the data to its path.
- The graphs are XML text (`.agx`); the AnimationFileData key low half = BSCRC32(graph path).

### Spell carrier: the kitten as the emit point (user idea 2026-12-07; "as part of the slotable spell grid")
**Built 2026-12-07 (v1, untested in game):** `Familiar Relay=1.15||||90||||Rare` in ArcaneConduit.ini (source
SFCoreFixes/plugins/ArcaneConduit/ArcaneConduit.ini; inserted into the installed copy, which keeps the user's own
settings). Compile flag `Branch::familiarCarrier` (SpellGrid.cpp, merged in DualCast.cpp); `Spells::FireBranch`
(player path) hands a flagged branch to `RoboKitten::RelayCaster()`: nearest working kitten within 40 m of the
player, turned toward the brain's target (else the player's aimed actor, and told to attack it), then the branch
fires with the kitten as caster, so spells go at the kitten's combat target or its nearest hostile
(`Targeting::PickSpellTarget`). No kitten: a HUD notice (at most every 10 s) and the normal cast. Synchronous on the
main thread, not the bus request/result in the plan. From the shoulder ride it leaves from the shoulder.
Not built: the forced charge, the tether VFX, `Familiar Pounce`. The wheel's "Spell relay" (code 16) only explains
the rune.

A **modifier rune in the spell grid** (not a weapon part), so it is a per-spell, per-branch choice:
- **`Familiar Relay`**, virtual grid rune (no loot SPEL), Rare: `[Modifiers]` line in ArcaneConduit.ini like
  `Familiar Relay=1.15||||90||||Rare` (essence x1.15, capacity 90). Compiling sets a new
  `Branch::familiarCarrier` flag, the same way `Recall Automate` / `Charged Frostshard` flag their branch
  (`SpellGrid.cpp`, displayName check after the modifier merge).
- **Charge modifier:** a flagged branch casts as a **charge** (hold, release) whatever its form's normal
  behaviour (Behaviour.cpp resolves tap/charge/channel; the flag forces charge). On release the charge arcs to
  the kitten (tether VFX), and the kitten fires that branch **from its own position at its own target** (the
  brain's current target; none -> the player's aim point). The player pays the essence and heat as usual.
- **Per branch, because the grid is:** on the root branch the whole spell leaves through the kitten; on a
  trigger's child branch only the follow-up does (e.g. the player's bolt hits, the impact trigger's chain
  bursts out of the kitten at the kitten's target).
- **Code path exists:** `FireBranch(compiled, branch, caster, ...)` already takes any actor as the caster
  (NPC casters). Spells.cpp: when `branch.familiarCarrier` and the kitten is available, publish
  `Companion.Kitten.Carry.Request` (form = kitten, value = branch index, x = charge fraction) instead of firing;
  the kitten module fires on the main tick with the kitten as caster and answers `Companion.Kitten.Carry.Result`.
- **Second rune, `Familiar Pounce`** (Epic): the kitten holds the charge (seams glow red), sprints in, and the
  branch discharges on its next strike's `HitFrame` as touch delivery; pairs with the ankle-biter sneak attacks.
- **Falls back to a normal cast** from the Conduit when no kitten is summoned, it is powered down or farther
  than ~40 m (one-line notice). Capacity still counts, so it competes with other modifiers for grid room.

### Jumping and climbing (user idea, 2026-12-07)
"Jump from location to location including on barrels, and climb." Cat traversal for the brain:
- **Perches:** the planner scores spots within ~6 m: tops of barrels, crates, containers, furniture, ledges and
  railings (flat, kitten-sized, reachable). Found with downward/forward rays from the **ArcaneConduit
  `WorldRay` cell-world cast** (the route that hits indoors; Climb's own `CastRay` wrapper hits nothing
  indoors and should move to it too). Perches double as **cover** for the ankle-biter loop (hide on a crate,
  drop onto the target's back = sneak attack) and as lookout spots when following.
- **Jump:** a ballistic arc to the chosen point. Driven from the DLL by setting the kitten's character-controller
  velocity each frame for the arc (Climb's mover / `SetBodyLinearVelocity` route, already used on NPCs by the
  grappling hook), AI movement held for the ~0.4-0.8 s of the leap; never per-frame SetPosition. Range about
  3 m up / 5 m across at in-game size. Clips: `jump_start` (crouch + spring, reuses the pounce wind-up),
  `jump_air` (stretched, tail out for balance), `jump_land` (paws absorb, tail settles).
- **Climb:** vertical surfaces up to ~4 m (walls, stacked crates, pipes): it runs up with an alternating-paw
  `climb_loop`, then `climb_mantle` over the top. Detection as Climb's ledge scan (wall ahead, top found
  above, free space on top). Higher than that: it finds another route or waits.
- **Bus:** `Companion.Kitten.Traverse` (form = kitten, value = jump/climb/drop, x,y,z = landing point),
  published by the apply step; sounds (pounce/servo) and the stealth logic listen.
- **Graph:** the new clips play as DynamicIdles (Step A) or as states in the own graph (Step B); landing
  must hand back to normal locomotion cleanly.
- Watch: no jumping onto actors' heads, onto the player's ship controls or through doorways it cannot
  pathfind back from; give up after 2 failed attempts at the same spot.

### Swimming (user idea, 2026-12-07: "able to swim if needed")
- **When:** only when needed: following the player across water, chasing a target, or reaching a perch;
  otherwise the planner routes around water (cats).
- **Water detection:** engine water (`IsUnderWater` / the actor's in-water bits) and the mod's own simulated
  volumes: `LandSegments.cpp` already binds WaveField lakes per cell and drives swim itself
  (`Actor::ProcessInWater` slot 0x10E, boolBits kInWater/kSwimming). The kitten module uses the same lever.
- **Motion:** surface paddle with the head and ears up and the tail as a rudder (new clips `swim_idle`,
  `swim_forward`, `swim_turn_l/r`); climbs out at the nearest low bank or perch (`climb_mantle`). The
  borrowed SwimmerA graph is a swimming creature's graph, so check its swim states first: they may give the
  water locomotion for free once the clips exist.
- **Robot details:** waterproof, no breath limit; a short dive (≤ 3 m, ≤ 10 s) to cross under obstacles or
  ambush from below (pairs with the Veil Nursery swamp and its underwater ambush predators); servo hum
  muffled underwater, a shake-off when it climbs out. Sounds to add: `robokitten_splash`,
  `robokitten_paddle` (loop), `robokitten_shake`.
- **Bus:** `Companion.Kitten.State` gains `swimming` / `diving`.

### Navmesh to navmesh (user, 2026-12-07)
Jumps, climbs and swims are the kitten's **off-mesh links**: they carry it between navmesh islands the
engine's pathing cannot connect (crate stacks, ledges, mezzanines reached only by climbing, the far bank of
water, perches that have no navmesh at all).
- **When the engine path fails** (follow/attack target on another island): detected as no path progress
  (distance to the goal not shrinking for ~2 s while the AI is trying, or a path query that reports
  failure once that call is mapped). The planner then searches for a link: from points on the kitten's
  island (sampled around it) to points on or near the goal's island, scored by length, height and danger,
  and checked with WorldRay rays (clear arc, landing surface, headroom).
- **A chain of links** when one is not enough: crate -> barrel -> ledge, each hop a jump or climb; max 4 hops.
- **Off-mesh states:** on a perch with no navmesh the kitten is `perched`: no engine pathing; it waits, watches,
  or jumps again (the next hop or down onto the nearest navmesh). The brain keeps its own position, since the
  engine's path state is meaningless there.
- **Back on the mesh:** after landing on navmesh it hands back to normal AI movement (follow, combat package).
- **Learning:** links that worked are remembered per cell (start point, landing point, kind) and reused,
  so a familiar room becomes fast to cross; failed ones are blacklisted for the session.
- **Tops as navmesh: `ARC::SurfaceMesh`** (user: "make it count the top of meshes as a nav mesh when none exists,
  add into Mad Science"; `SFCoreFixes/plugins/ArcaneConduit/src/SurfaceMesh.{h,cpp}`, built 2026-12-07, staged,
  not installed, untested in game). The engine cannot build NAVM at run time, so MadScience keeps its own surface
  map around a watched actor: a 0.25 m heightfield in a 6 m disc filled by WorldRay casts straight down (top hit,
  level normal, 0.45 m headroom ray), 48 rays/frame on the main tick, re-sampled every 1.5 s (barrels roll) and
  recentred when the actor moves 1 m. A Jobs worker (Bus::Offload) floods it into patches (step <= 0.12 m) and
  links them: walk / jump (up to 1.1 m up, 1.8 m across) / climb (to 1.5 m) / drop (to 2.5 m). Patches above the
  floor are perches. Bus: `Nav.Surface.Watch` / `.Unwatch` in, `Nav.Surface.Built` out (patch and perch counts);
  `Patches()`, `Links()`, `TopAt()` for the brain. Until the kitten brain exists it auto-watches any
  `Arc_Race_RoboKitten` actor near the player and logs `[SurfaceMesh]` lines, so a plain spawn tests it.
  Sizes are first guesses at in-game kitten scale.
- **Climbing on the same map** (user: "it could use the same for climbing"): rays start under the ceiling (one
  up-ray per map) as high as 4.5 m, so walls and stacks up to 4 m show as tops; a rise above the jump height
  next to the top becomes a `climb` link, kept only when a sideways ray at mid height confirms a face to run up.
- **Climbing living entities** (user: "maybe even climbing living entities"): each pass also lists
  `LivingMount`s: nearby creatures with a 3D bound radius >= 0.9 m (alive or dead) and the player, with their
  seat point from **CreatureMount's seat pick** (`CMT::SeatNode`, new public call: mesh tag / sidecar /
  keyword / fallback spine bone, the node the player would ride on; returned without the ini offsets, whose units
  are unsettled). Kitten behaviour on top of it (brain, unbuilt):
  - **Cling attack:** leap onto a big enemy's back, hold on (position follows the seat node every frame, AI
    paused, never the player), claw and tail-stab from there (sneak-attack bonus while the target cannot reach
    it); shaken off when the target staggers, rolls, dies or after ~6 s; jumps clear before a fall.
  - **Shoulder ride:** out of combat, when the player stands still or walks, it may hop onto the player's
    shoulders/back and ride (tiny size makes this work); hops off when the player sprints, enters combat,
    sits, or uses a ship/elevator.
  - **Dead giants as terrain:** a big corpse is a perch like a crate.
- **Creature bodies as climbing terrain** (user, 2026-12-07: "mapping creature meshes as a climbing surface to
  do actions for interesting gameplay"). Not one seat point but a **body map** per big creature: anchors on its
  bones (head, neck, spine, each limb, tail) taken from the live skeleton each frame, linked by short hops along
  the body (SurfaceMesh `LivingMount` grows a list of named anchors; CreatureMount's seat is one of them). The
  kitten moves anchor to anchor while the host moves; each anchor has an action:
  - **head:** claws at the optics/face: blinded (aim spread up, accuracy down) for a few seconds;
  - **weapon arm / hand:** the disarm move, from the arm itself (higher chance than from the ground);
  - **back / spine:** safe spot: claw damage over time, the host cannot reach it;
  - **legs:** hobble (speed down, stagger chance);
  - **tail / wings (creatures that have them):** pin or tangle, slows turning or flight.
  The host thrashes to shake it off (stagger events, rolls, a set time); the kitten jumps clear when a fall or
  the host's death would throw it.
- **Turning foes on each other** (same request: "getting them to try to fire at it"): while riding foe A the
  kitten taunts foe B (taunt clip + `robokitten_taunt` + the aggro pull). B fires at the kitten; shots that miss
  it hit A. The mod's hit listener (`TESHitEvent`, as BodyMaterial / Amalgam use) sees *B hit A while the
  kitten was on A*: it publishes `Companion.Kitten.FriendlyFire` (form = A, other = B) and makes A fight B
  (A's combat target set to B, a short infight). The kitten hops off to the next host and repeats. Same-faction
  allies normally shrug off friendly fire, so the brain forces it; bosses/essential NPCs are excluded.
- **The kitten mounting the player** (user: "could be an interesting design"), beyond the shoulder ride:
  - **Spotter:** from the shoulder it marks enemies it sees (outline/tag for ~10 s), calls out flankers with a chirp.
  - **Spell carrier from the shoulder:** with `Familiar Relay` slotted, a relayed cast leaves from the kitten
    on your shoulder toward its own target, so you can shoot one target while it fires at another.
  - **Launch:** a command throws it from your shoulder at a target (pounce from height, sneak-attack bonus).
  - **Guard:** if something grabs or melees you, it jumps off at the attacker.
  - Dismounts on sprint, ladder, ship controls, seats, elevators and loading doors.


  Built and staged 2026-12-07 (MadScience.dll), untested in game.
- **Open:** an engine call for "is this point on navmesh / nearest navmesh point" is still not mapped; SurfaceMesh
  covers the tops, the engine navmesh covers the floors, and the hand-over is judged by AI path progress.
- **Bus:** `Companion.Kitten.Traverse` (value = jump/climb/swim/drop, x,y,z = landing point) and
  `Companion.Kitten.Path.Blocked` (other = goal) for the planner.

### Lessons from the Broodmother Mutation mod (user's Caves of Qud mod, 2026-12-07)
`%LOCALAPPDATA%Low\Freehold Games\CavesOfQud\Mods\Broodmother Mutation\` (user: "useful as a reference for tactics").
What carries over to the kitten:
- **Worker vs main thread is decided per game and per task** (user: the Broodmother move back to the game thread
  was a Caves of Qud case; "event bus use cases depend on the game and tasks"). Qud is turn-based, so a result a
  turn late is a real cost there. Starfield is real-time and this mod already plans Casters on workers through
  the bus. For each kitten job, measure it with TickProfile and pick: offload when the work is heavy or spreads
  well across frames (SurfaceMesh patch/link building, cover/perch scoring, link-chain searches, the mode plan
  if its snapshot is cheap next to its scoring); keep it inline when it is a few comparisons. What does carry over
  regardless of thread: results keyed by (kitten, target, cell, generation), the decision tick stamped on every
  path including failures, stale results dropped, everything re-validated on apply, and never writing another
  actor's AI from a worker.
- **Decision ladder** (first match wins; thresholds to tune from Broodmother's): retreat when kitten health < 40%
  (Broodmother FleeWhenLowHP) or overwhelmed (threat ratio >= 1.4, or >= 2 foes on the kitten) -> guard the player
  if something is on the player -> distract if the player is outnumbered and >= 2 foes target the player ->
  ankle-biter if cover exists -> harass (circle) on open ground -> follow. Threat per foe as Broodmother:
  `level*15 + maxHP/3`, scaled by health, plus armour, +150 boss.
- **Ankle-biter = Broodmother Stealth:** foe <= 2 m strike with a one-shot ambush bonus (always tracked and undone),
  foe 3-5 m creep to cover, farther: wait in the best cover. Cover score `(next to an occluder ? 50 : 0) -
  dist_to_foe - dist_to_self`, over SurfaceMesh cells instead of a 9x9 grid.
- **Harass = Broodmother Circle/Kite:** circle at ~2 m, strike only every 3rd beat and only when adjacent, else
  2-beat attack window then a 3-beat retreat to a flee point scored `dist_from_threat*3 - dist_from_start`.
- **Distract target pick:** the foe targeting the player, nearest first within ~10 m; otherwise any foe.
- **Taunt / infighting caution:** Broodmother's AI-issued taunts hijacked unrelated fights (turret vs fish) and left
  foes idle, so they became player-only. The kitten's infighting trick must only touch foes already in the
  player's fight, never bystanders, and must restore their targets when it ends.
- **Standing orders beat the follow pull:** Hold / Guard / Wait / Hunt must not be dragged back by "follow" every
  tick (a Broodmother bug); a new order clears the old mode and gives back its temporary buffs.
- **Goal hygiene:** never re-push the same move every tick, never wipe an active flee or attack, step from the
  current position (knockback makes snapshots stale), don't stack moves.
- **Surface-mode discipline** (Broodmother wall climb): switch climb/perch mode *before* leaving the surface, re-sync
  after loads and teleports, open floor never keeps the climbing state.
- **Hearing around corners** (Broodmother wall sense): path-connected but out-of-sight foes are sensed within a
  radius; good for a robot's sensors (the spotter role).
- **Commands:** one menu with status labels (`[ACTIVE]`, `[CD n]`), exact label matching (a `Contains` match fired
  the wrong order), toggles cancel on re-issue, re-validate after any target picker. "Use your gadget on that"
  pattern: store a one-shot order, run it on the kitten's next decision, re-checked.
- **Personality:** sassy barks tailored to the target's real weakness (Broodmother's Shame insults), small
  imperfection (a little score jitter, a rare distraction by loot, an occasional "ignores your command" when its
  blood is up), telegraphed big moves (charge-up with a visible cue), short feedback for every order.

### Playing with dropped weapons (user idea, 2026-12-07)
- After a **disarm**, the kitten pounces on the dropped weapon and bats it away from its owner: a paw swipe
  plus a Havok impulse on the weapon ref (`ApplyHavokImpulse`, away from the enemy, 2-3 m), so the enemy
  can't just pick it up again. It keeps it out of reach until the fight ends.
- Out of combat it **plays** with loose weapons nearby (and the ones it took): stalks in the stealth
  crouch, pounces, bats them around a few times, then loses interest. After a fight it may drag one
  to the player (a gift).
- Needs a "bat" clip (short low paw swat, reusing the swipe at lower height) and the `robokitten_bat`
  sound. Watch out for weapons owned by the player (never bat those away during combat) and quest items.

### Sound
Own sound set, all generated locally (no hosted generators): servo whir and metallic paw taps on movement,
an engine-hum "purr" idle, synthetic meow/hiss for taunt and attacks, tail-blade swish, power-down wind-down,
reboot chime. Hooked through the clips' .afx event tags (the copied Rat Swarm tags have their audio stripped)
and the race's sound fields. Open: how this mod ships custom audio today (check `ArcaneConduit/audio` and the
Wwise/SealedAudio route) before building.

**Voice from real cat recordings (2026-12-08).** The Stable Audio vocals did not sound like a cat. The
vocal events are now built by `tools/kitten_voice_from_clips.py` from two CC0 Freesound clips in
`<game>/Sounds to use as base for robokitten` (pitch, length and order changed with plain DSP, plus a
quiet metallic/bit-crush/servo layer, `--robot` 0..1, default 0.22):
- meow, chirp, trill, growl, taunt: fully rebuilt from the clips.
- hurt, powerdown, pounce, reboot, bat, splash, shake, disarm: a short kitten call laid over the old take.
- purr, hiss, step, servo, swipe, tailstab, paddle: unchanged Stable Audio takes.
The replaced takes are kept in `Build/kept/robokitten_sa3_takes/` (outside staging).

Credits (CC0, no attribution required, credited anyway):
- "tiny meow 2" by Ineedfreesoundeffectspls, https://freesound.org/s/877612/
- "Cat Meowing" by qubodup (an edit of "cat meow II" by tuberatanka, CC0), https://freesound.org/s/813113/

### Tail weapon armor (user ideas, 2026-12-07 and 2026-12-08; not built)
Armor for the tail that is also a weapon, worn like the Mk plating (an ARMO on the tail's own attachment bones
from Astra's skeleton, equipped through `arc_robokitten.EquipPlating`-style equipping, never a 3D reload):
- **Blade tail** (first idea): a heavier blade over the stock tail stab; harder stab, more Laceration.
- **Laser tail** (2026-12-08): a beam emitter on the tail tip, fired over the back at the target; energy damage,
  short bursts with a heat/recharge limit. The tail tip is the emit point (see "Spell carrier").
- **Flamethrower tail** (2026-12-08): a nozzle on the tail tip spraying fire in a short cone; burn damage over
  time, sets flammable targets alight; fuel or heat limit, never fired while the player is in the cone.
**The tail is the kitten's only ranged weapon** (user, 2026-12-08): every ranged attack (laser, flamer, any later
gun-like part) mounts on the tail and fires from the tail tip. The claws stay melee only (and carry the robot
energy leech); nothing ranged on the body, head or back.

**Built 2026-12-09 (v1, untested in game):**
- **Fitting:** the command wheel's TAIL branch has codes 31 blade, 32 laser, 33 flamer and 34 bare, and calls
  `arc_robokitten.FitTail`. A piece is paid for once from the player's resources:
  - blade: 3 Titanium, 2 Tungsten;
  - laser: 4 Aluminum, 2 Zero Wire, 1 Isocentered Magnet;
  - flamer: 2 Titanium, 3 Aluminum, 2 Tungsten.

  After that it is swapped for free. State is kept in dynamic actor values (sidecar), not plugin records:
  `Arc_DAV_KittenTailKind` and `Arc_DAV_KittenTailOwned`.
- **No models yet.** The pieces have no mesh: worn tail art (ARMO on the tail attachment bones) is still to make.
- **Firing:** code 30 "Tail shot", at the target you aim at, only ever on this order. The tail aims for 0.45 s (the
  per-kitten tail-aim hook), then:
  - **Laser:** a burst of 3 plugin-flown pulses, 70 m/s, 40 m range, 9 damage each, drawn with FLP plasma. A pulse
    stops on cover (`WorldRay`) or on the first actor it passes; never the player. Each pulse costs 6 reserve.
  - **Flamer:** Dragon Breath cast by the kitten from `Sensor_TailTip` (`Muzzle::From`), sprays 1.4 s and needs 15
    reserve to start. Its Essence cost is paid from the reserve, 1.5 reserve per Essence (`Essence::Spend` ->
    `RoboKitten::SpendReserve`). It never touches the player's Conduit overheat; it has its own per-breath heat cap.
- **Hitscan:** none (user, 2026-12-09: "hitscan is boring and unrealistic").
- **Safety:** holds fire while the player stands in the line of fire (a 20-degree cone, closer than the target).
- **Reserve and debuff:** `Arc_DAV_KittenTailReserve`, 0–100, recharges 2/s after 8 s. While drained
  (`Arc_DAV_KittenDrain`), the kitten loses up to 150 SpeedMult and up to 50% UnarmedDamage. The blade adds 25%
  UnarmedDamage and costs nothing.
- **Sound:** the laser plays the event `robokitten_laser`, which has no sound yet.
- **Siphon tail = the energy leech** (kind 4, wheel code 35; user 2026-12-09: "tail that can drain robots can also
  drain shields from mods that add shields"; "it requires a melee attack while it is climbing a hostile, it should plug
  its tail at them to use the leech"). Costs 3 Aluminum, 2 Zero Wire, 2 Isocentered Magnet.
  - **Contact only, no range, no dart.** Tail shot while the kitten climbs, clings to or rides a hostile plugs its tail
    into that foe, whatever the player aims at. Not on a foe: it refuses ("get it climbing a foe first").
  - **While plugged in** (4 s, as long as it stays on the foe), it drains:
    - first shields from other mods: the actor value EditorIDs in `[RoboKitten] sSiphonShields`, comma-separated,
      50 points per second, through the dynamic actor values module, so no plugin dependency;
    - then machine power on robots and turrets (ActorTypeRobot 0x2702C9 / ActorTypeTurret 0x3C3672): 12 per second as
      damage, plus an `ElectricCharge` EMP discharge twice a second.
  - Organic foes without a shield have nothing to drain, so it lets go.
  - The claws are charged while it leeches (+15% UnarmedDamage, charge glow).
  - Energy visibly flows from the foe into the tail tip (FLP plasma).
  - **Stored charge** (`Arc_DAV_KittenSupercharge`, 0–50; user: "it can also hold that power in reserve to use that at
    any point on command"):
    - Drained power refills the reserve first; the rest is stored.
    - Wheel **Hold power** (code 37) is a toggle: every drained point goes into the store.
    - Wheel **Supercharge** (code 36) releases the store: it burns 5 per second for +60 SpeedMult and +30%
      UnarmedDamage, with charged, glowing claws. Pressing it again holds the rest back.
    - The store never decays on its own; tail shots never draw from it.
  - Open: vanilla `dtShield` damage with no shield mod; its sound (`robokitten_siphon`).

**Tail vision sensors** (user, 2026-12-08): the tail carries a rig of vision sensor nodes, so the kitten can see
from its tail as well as its head.
- Nodes (attachment nodes, not animated bones, parented along the tail chain): `Sensor_Tail_01`..`03` on the tail
  segments (wide, short-range ring) and `Sensor_TailTip` on the tip (narrow, long-range "eye" looking where the tip
  points). Each node's +Y is its view axis. Added to Astra's skeleton like the other attachment joints, and marked
  non-animated in the rig (the clip/rig mismatch fix).
- Uses: line-of-sight checks from the tip (peek over cover or round a corner with only the tail raised while the
  body stays hidden), the aim reference for the tail weapons (the tail aims with `Sensor_TailTip`), wider threat
  detection behind the kitten, and visible sensor lights on the plating and tail armor.
- **Built 2026-12-08** (`tools/kitten_tail_sensors.py`): the four nodes are plain NiNodes in skeleton.nif under
  Tail_01..03 / Mount_TailTip with P- connect points; the rig and clips are unchanged (the rig API cannot add a
  non-animated bone). Verified in game: all four present on the live kitten and following the tail.
- **Sight built 2026-12-08** (RoboKitten.cpp `SightOf`): a target is seen when a ray from the head (16 cm up) or from
  `Sensor_TailTip` reaches its body (a hit within its bound radius counts). The scout report now counts only hostiles
  it can see ("N seen (M only by its tail sensors), K more sensed out of sight") and marks only those; before, it
  counted every hostile within 25 m through walls. `[RoboKitten] bSightDebug=1` logs head/tail sight every 3 s.
  Verified in the test hall (scenario `kitten_sight_cover`): open floor, head and tail both see the rat; a 1.6 m wall
  placed between them, both blocked at the wall (~1 m). A low beam did not block (its origin sits mid-height, so
  placeatme sank it half into the floor). Peeking (head blocked, tail sees) needs the tail raised over the cover: the
  tip is only a few cm higher than the head at rest and sways with the animation, so it waits on the tail aim solver;
  with it, also let any of the four sensors count.
- Code side still open: the tail aim solver pointing `Sensor_TailTip` at the target; the wider sensor ring
  (Sensor_Tail_01..03) is not used yet. Originally planned: the brain's sight checks (`WorldRay`, from the head) also cast from the sensor nodes' world
  transforms; the tail aim solver points `Sensor_TailTip` at the target.

**Sharp hearing** (user, 2026-12-08: "cats have very good hearing even if it's not a real cat"): the ears are its
third sense, longer-reaching than sight and working through walls.
- Range scales with how loud the source is: a hostile firing or fighting is heard far (~60 m), running ~30 m, walking
  ~15 m, sneaking ~5 m; walls and doors between them cut the range (about half per blocking surface on the line).
- Heard is not seen: the scout report says "N seen, M heard (direction, rough distance)"; heard foes are not
  highlighted, but the kitten turns its head and ears toward the loudest one and can be sent to look.
- The ears point at what it hears: `Ear_L` / `Ear_R` swivel toward the sound (the same per-frame bone override as the
  tail aim, small angles), and flatten when it hisses.
- **Silent alerts through the device** (user, 2026-12-08): what it hears or sees reaches the player through the
  Kitten Remote (HUD line / remote screen ping with direction and distance), never as a meow, hiss or bark, so it does
  not break the player's stealth or give itself away. While the player sneaks or a stealth mission runs, all kitten
  sounds are suppressed (like the wheel's Silent mode) and alerts are device-only. This is what makes it a good
  scout: it listens far ahead and reports quietly.
- **Threat-aware routes** (user, 2026-12-08): what it has seen or heard goes into a short-lived threat map (hostiles,
  turrets, mines, hazard zones, fire/acid/radiation fields, each with a danger radius from its weapon range or
  hazard size and a confidence that fades over ~20 s unless refreshed). When it travels (scout, snatch, hunt, catch-up,
  coming back), it routes around those: it picks detour waypoints that keep out of each danger radius and out of each
  hostile's line of sight (reusing the hide/cover check that already casts from the foe's eyes), prefers cover and
  shadows, and crosses an unavoidable gap fast and low (sneak gait). If no safe route exists it stops and reports
  "path blocked by N threats" on the device instead of walking in.
- **Built 2026-12-09 (hearing and alerts; untested in game; RoboKitten.cpp `HearingTick`):**
  - **Listener:** once a second, the befriended kitten nearest the player listens for hostiles within 65 m.
  - **Loudness:** in combat 60 m, running (over 3 m/s, from how far it moved since the last check) 30 m, walking 15 m,
    standing 6 m, sneaking 5 m.
  - **Walls:** each surface on the line from its head to the foe halves the range (up to 3 casts).
  - **Seen vs heard:** sight (`SightOf`, head or tail sensors) counts as "spotted".
  - **Device alerts:** a Kitten Remote HUD line, at most one every 6 s; the same hostile at most once every 20 s.
    It names the loudest new contact ("hears fighting / running / movement" or "spotted"), its direction relative to
    the player's facing ("ahead-left", "behind"), its distance rounded to 5 m, and a count of the new contacts. Never a
    sound. `[RoboKitten] bHearingAlerts=0` turns the alerts off.
  - **Silence:** all kitten sounds are muted while the player sneaks or any stealth mission runs, on top of the CARE
    Silent mode.
  - **Scout report:** out-of-sight hostiles are split into "heard out of sight" and "more nearby, silent".
  - Contacts are remembered 20 s (`g_heard`): the seed of the threat map for threat-aware routes.
  - **Not built:** ears swivelling toward the sound (bone override), "send it to look".
- **Threat-aware routes built 2026-12-09 (untested in game; RoboKitten.cpp `PlanRoute` / `MissionGo`):**
  - **Threat map:** the hostiles it heard or saw in the last 20 s, each with a danger circle: 9 m, 14 m while fighting,
    25 m for turrets. The mission's own target is no threat.
  - **Routing:** all mission travel goes through it (scout, snatch, hunt, disarm, pounce, scavenge), re-planned once a
    second. If the straight line crosses a circle, it walks to a detour point beside it (radius + 2 m), picking the
    side no foe can see (a ray from the foe's eyes, as in SeekCover), then the shorter way. The engine path is
    re-issued whenever the waypoint changes.
  - **Blocked:** a goal inside a circle, or no usable detour: it stops and the device says "path blocked by N threats;
    holding" (every 10 s); it moves on once the map clears.
  - **Scouting** does not block: it watches from the edge of danger (the point pulled back toward the kitten until it
    is outside every circle), and that counts as arrived.
  - `[RoboKitten] bThreatRoutes=0` turns it off.
  - **Not covered:**
    - following and the trip back to the player (the follow package walks those);
    - hazard zones (fire, acid, radiation fields, mines);
    - a sneak gait across unavoidable gaps;
    - routes longer than one detour ahead (it re-plans as it goes);
    - the vertical: circles are 2D.

**Tail attacks only on command** (user, 2026-12-08): the brain never fires the tail on its own. Tail attacks run
only when the player orders them (command wheel / remote / hotkey, like the existing Attack-target command).
**Ranged tail shots draw from the kitten's reserves**: each laser burst or flamer spray spends the kitten's own
power, and afterwards it is **debuffed** for a while (slower, weaker claws, lower resistances, dimmer seams; maybe
it sits down to recharge), longer and deeper the more it spent. The blade tail (melee) has no such cost. The robot
energy leech can refill the reserves (a supercharged kitten has power to spare).

**Tail aims like an arm** (user, 2026-12-08): the tail is the kitten's weapon arm. Like a humanoid's arm that
points the gun at what it shoots, the tail curls up over the back and points its tip (blade, laser, nozzle) at the
target, tracking it while the body walks, turns or crouches.
- Route: an aim chain on the tail bones (Tail_01..tip), solved each frame after the animation pass so it layers on
  top of the walk/idle clips (CCD/FABRIK toward the target, joint limits per segment, tip axis = fire direction);
  the body keeps animating underneath, like a human's upper body aiming over the legs.
- Ready pose from the tail-stab clip (raised over the back); blend in when a target is picked, out when it is gone.
- The tip bone is the emit point for the laser/flamer (see "Spell carrier"), so shots leave where the tip points.
Open: which bone each piece hangs on (Astra's tail attachment bones), the attack animation (reuse the tail-stab
clip as the aim pose), projectiles/beams from vanilla laser and flamer weapons, and how the brain picks it.
Blocked first by the body-rebuild bug (2026-12-08: the kitten turns invisible after any equip or 3D reload).

### Energy leech on robots (user idea, 2026-12-08; not built)
Update 2026-12-09: the user chose a **siphon tail piece** for draining robots and mod shields from range (see "Tail weapon
armor", built). The claw leech below stays the close-in, latched version.
When the kitten has latched onto a robot (Model A/B, turrets, mechs, our MagiTech mechs), it sinks its **claws**
into it and leeches power. Claws only (user, 2026-12-08): the tail is not part of this ability.
- **EMP on the robot:** while latched, pulses an EMP into it: electromagnetic damage, stun/disable windows (vanilla
  EM damage stuns robots and turrets), its weapons and shields drop while it is drained.
- **Drain to supercharge:** the drained power flows into the kitten: a "supercharged" state for a while (faster,
  harder claws and tail, glowing seams; tail weapons fire stronger or without heat limits), capped and decaying.
- Only robots and machines (by race keyword / ActorTypeRobot), never organic creatures; allies only in Risk Mode.
- Builds on: the riding/latching code (kMount: climbs onto a creature's back, hostility and size checks), the
  existing `EnergyLeach` module (harvests energy into a pool on hit), `ElectricCharge` (EM effects), the
  charge EFSH the kitten already uses for pounces (`iChargeShader`), and the claw swipe clips (claws dug in).
- Sounds: an electric crackle under the kitten's purr, a rising whine while charging, a happy chirp when full.

### Modular armor and equipment (ChatGPT chat advice, 2026-12-10; user: "still useful for project so add to plans"; not built)
Source: a plain ChatGPT chat asked "advice for armor parts to implement for my robo kitten companion". It answered
from its memory of the project and **had not inspected the current skeleton, meshes or records** (its own words), so
every name and number below is a proposal to check against what is installed, not a spec.

**Principle:** modular pieces, not full suits, so the kitten stays recognizably a kitten: ears, tail, feline posture
and agility remain visible even at maximum armor ("an armored mechanical feline, not a generic quadrupedal combat
robot"). No piece may restrict a joint used by walking, sneaking, pouncing or climbing.

**Pieces by body area**
- Head: forehead plate, retractable sensor visor, cheek plates, separate ear guards, replaceable optical sensors.
- Chest and torso: reactor housing, segmented rib protection, belly armor, flexible abdominal plating,
  interchangeable dorsal armor.
- Legs and paws: upper and lower limb plates, floating joint guards, reinforced paws, retractable climbing claws,
  shock-absorbing landing assemblies.
- Tail: individually articulated segments, reinforced base, replaceable tip attachments, counterbalance upgrades,
  electrical or energy-channeling modules. (Overlaps "Tail weapon armor" above, which is the decided design for
  the tip: the tail is the only ranged weapon.)
- Shoulders and back: independent left and right mounts, miniature shield generators, recon equipment, cargo
  containers, optional utility modules. **No weapon modules on the back** (user, 2026-12-10: "that isn't what the
  back is for"; ChatGPT's list had them, removed). The back and shoulders carry protection, sensors, cargo and
  utility only; the tail stays the only ranged weapon (rule of 2026-12-08).

**Proposed attachment nodes** (reserve them now so later armor needs no new skeleton change):
`RK_Armor_Head`, `RK_Mount_Ear_L/R`, `RK_Mount_Optics`, `RK_Armor_Neck`, `RK_Armor_Chest`, `RK_Armor_Ventral`,
`RK_Armor_Spine_01-03`, `RK_Mount_Shoulder_L/R`, `RK_Mount_Back`, `RK_Armor_Hip_L/R`, `RK_Armor_Limb_*`,
`RK_Mount_Paw_*`, `RK_Armor_Tail_01-N`, `RK_Mount_TailTip`, `RK_Mount_Rider`, `RK_Mount_Collar`.
Check first against the rig that is installed: it already carries armor-only bones (`Armor_Spine`, `Armor_Head`,
`Armor_Shoulder_L/R`, `Armor_TailBlade`) and Astra's `Armor_` / `Clothing_` / `Mount_` attachment bones. Map the
proposal onto those and add only what is missing; do not rename existing bones.

**Armor families** (each with its own look, materials, strengths and weaknesses; pieces of different families mix):
- Explorer: light ceramic composite, environmental sealing, radiation protection, better sensor range, almost no
  mobility penalty.
- Specter: sound-dampened joints, non-reflective plating, lower detection, thermal suppression, better sneak attacks.
- Bastion: heavy ballistic protection, reinforced joints, EM shielding, stagger resistance; heavier, more power use.
- Arcane Conduit: energy-channeling alloy, glowing conduits, reactive energy barriers, stronger conduit abilities.
- Civilian and cosmetic: jackets, collars, scarves, boots, ear covers, small backpacks; cosmetic slots coexist with
  armor.

**Utility modules**
| Module | Effect |
|---|---|
| Magnetic paws | climbing and zero-g adhesion on metal |
| Gecko traction pads | climbing non-metal surfaces |
| Inertial stabilizer | better pounce and landing |
| Gravity compensator | higher jumps |
| Phase-field generator | temporary energy protection |
| Adaptive camouflage | better stealth |
| Repair nanites | slow self-repair |
| Medical support pack | helps injured allies |
| Resource scanner | finds nearby resources |
| Salvage module | recovers mechanical components |
| Cargo panniers | more carry capacity |
| Energy capacitor | larger ability reserve |
| Conduit amplifier | stronger Arcane Conduit abilities |
| Holographic decoy | distracts hostiles |
| Environmental regulator | resistance to extreme temperatures |
| Tail stabilizer | better balance and climbing |

**Progression:** upgrade individual pieces, never replace whole sets. Seven material tiers: reinforced polymer,
titanium alloy, ceramic composite, reactive metamaterial, adaptive nanocomposite, conduit-infused alloy, quantum
phase armor. Higher tiers add properties, not only armor rating. (Reconcile with the built Mk I-IV part upgrades
and plating looks under "Decisions": either the tiers extend the marks or they replace them, not both.)

**Suggested architecture:** unique skeleton with permanent bones and attachment nodes; ARMO / ARMA for the meshes;
OMOD for materials and upgrades; MadScience.dll for equipment state, abilities and the event bus; then animation
integration. Its implementation notes:
- Rigid bone-weighted plating for hard armor, flexible skinning for clothing.
- Attachment nodes separate from animation and deformation bones.
- The tail keeps full articulation when armored.
- Equipment-dependent abilities update through bus events, never by polling.
- Keep existing bone names, indices and transforms.
- Keep gameplay equipment state separate from temporary visual attachments.
- Validate native creature equipment behaviour before assigning custom biped slots.

**Suggested order**
1. Validate the existing skeleton and base mesh visibility (the equip / 3D-reload invisibility bug comes first).
2. Add the permanent armor and utility attachment nodes.
3. Modular head and torso armor.
4. Articulated limb and tail armor.
5. Test every existing locomotion animation with armor on.
6. Shoulder, back and paw utility modules.
7. Armor crafting and material upgrades.
8. Event-driven equipment abilities in MadScience.
9. Cosmetic clothing and miniature rider mounts.

Open: which of this the user wants (nothing here is decided); how families and tiers relate to the Mk marks; which
nodes already exist on the installed rig; whether creature ARMO pieces can be equipped without the body rebuild
that makes the kitten invisible.

### AISS (AI Settled Systems, Nexus 17392) integration
- Installed in MO2 but **switched off** in the Default profile (2026-12-07).
- Supported route: an AISS **add-on pack** (`addons/<pack>/manifest.json` with `required_plugins`
  ["ArcaneConduit_RoboKitten.esm"] and a `profiles/vanilla_starfield/npc_presets/robo_kitten.json` whose
  `match` block names the plugin + `Arc_NPC_RoboKitten`). Gives the kitten a conversation persona
  (talks in chirps and short machine readouts).
- Where the pack lives is open: our rule is never to put files into another mod's folder, so it has to
  ship in our own MO2 mod at the path AISS reads. Check that AISS_Backend.exe sees MO2's virtual files.
- **Not possible without the AISS author's permission:** new AISS voice/AI commands (its crew_command
  bridge has a fixed command set, and its license forbids modifying or building on its code). So the
  commands above work through our own menu/hotkey, not AISS.

## Decisions (user, 2026-12-07)
- Role: **fast skirmisher, not a damage dealer** ("it should move relatively fast for its size; this sort of
  companion isn't meant to be a big direct damage dealer"). Race SpeedMult 300 (was the Rat Swarm default 100;
  it walked ~0.13 m/s), attack damage multipliers 0.5 (swipe) / 0.4 (tail stab). Its value is bleed, hobble,
  distraction, disarms, infighting and the spell relay. `build_robokitten_plugin.py` SPEED_MULT / ATTACK_DAMAGE.
- **Caelumite in the recipe** (user, 2026-12-07: "part of its components to build it should be the magic-like ore
  you can mine in the tutorial part that turns you Starborn"; source chosen: the tutorial mine). That ore is vanilla
  **Caelumite**: `InorgUniqueCaelumite` (Starfield.esm MISC 0x788D6, resource IRES 0x252074), mined from
  `MineralDepositUniqueCaelumite01-04` (FLOR 0x788CC/0x788D3/0x788D4/0x788D5); `VecteraMine01` (CELL 0x1054C, the
  Argos Extractors tutorial mine around the first Artifact) holds 31 of those deposits, and deposits refill when the
  cell resets. It is a plain resource, not a quest item (the Artifact itself, MISC `Artifact_*`, is, and must never be
  a component), so no new item is needed. Role in the build: the kitten's core ("the magic in the machine"), 3 units.
  Kitten Dock recipe (draft amounts): 3 Caelumite (core), 4 Titanium + 2 Vanadium (frame: raw metals mixed, per
  the user, no separate alloy item; a light, strong, water-resistant Ti-V frame, it swims), 6 Aluminum, 2 Zero Wire,
  1 Isocentered Magnet. Vanilla items: InorgUniqueCaelumite 0x788D6, InorgRareTitanium 0x556D, InorgRareVanadium
  0x558B, InorgCommonAluminum 0x557D, Mfg_Tier01_ZeroWire 0x246B65, Mfg_Tier01_IsocenteredMagnet 0x246B77.
  **Repairs cost Titanium** (user: "repair with titanium"): damage and rebooting a wreck at the dock both take
  Titanium only, scaled by how badly it is hurt. **Dock built 2026-12-07** (installed, untested in game):
  outpost build menu, Crafting category (COBJ `co_Arc_Outpost_KittenDock` FE00080A, layout copied from the Industrial
  Workbench recipe; costs 6 Aluminum + 4 Iron resources) places `Arc_Acti_KittenDock` FE000808 (vanilla small robot
  pod model `Furniture\RobotPods\Small\RobotPodSmall_01.nif`, script `arc_kittendock`). Activate: message box
  `Arc_MESG_KittenDock` FE000809 with Assemble / Repair / Recall / Leave. Assemble checks and takes the parts (lists
  what is missing), one kitten per dock (kept in the dock's script variable). Repair = Titanium (1-4 by damage, 4 to
  reboot a wreck: resurrect if dead, back on the dock, full health). Recall moves it to the dock.
- **Upgradable parts** (user, 2026-12-07: "so it can scale through the game, upgradable components like a Fallout 4
  robot"). Dock button "Upgrade parts" -> `Arc_MESG_KittenUpgrade` FE00080B: Plating, Blades, Servos, Optics, Core,
  each Mk I (built) -> Mk IV. Gates: Mk II level 10, Mk III level 25 + Robotics skill (Skill_Robotics 0x2C5553),
  Mk IV level 40 + Robotics. Per mark: Plating +45 health, +15 DamageResist, +10 EnergyResist; Blades +4
  UnarmedDamage (claw and tail); Servos +20 SpeedMult; Optics +2 Perception; Core +0.5 HealRate, +10 EM resist.
  Costs climb from Titanium/Vanadium/Tungsten and tier-1 parts to Tantalum, Indicite/Tasine and Caelumite (tables in
  arc_kittendock.FillCost). Marks are actor values on the kitten (`Arc_AV_KittenMk*` FE00080C-FE000810), so any dock
  can upgrade any kitten (a dock with none adopts the nearest one the brain knows). Visual part swaps: the plating mark
  now has a look (2026-12-08). Mk II/III/IV are Astra's texture sets, re-baked onto the installed body's UVs
  (`tools/kitten_mk_bake.py`), as item mods on the kitten the way Starfield's creature skins work (mod_CCT_Skin_*):
  OMOD `Arc_OMOD_KittenPlating_MkII/III/IV` (FE000824 / 827 / 82A, TESNPC_InstanceData, NSKN = skin
  `Arc_ARMO_Skin_RoboKitten_Mk*` -> ARMA -> `RoboKitten_Body_Mk*.nif` -> `RoboKitten_Body_Mk*.mat`), attach point
  `Arc_ap_KittenPlating` (FE000820, in the kitten NPC's APPR), target keyword `Arc_ma_RoboKitten` (FE000821, in its
  KWDA). `arc_robokitten.SetMark` (dock upgrade, deploy, post-Unity restore) calls `ApplyPlatingLook`: RemoveMod our
  other marks, AttachMod the new one, then Cassiopeia Papyrus Extender's `UpdateAppearance` by name (soft dependency).
  Mk I = the base skin. Built by `tools/kitten_mk_assets.py`. Glow maps (red optics) baked but not used yet: the body
  material has no emissive layer.
  **Changed 2026-12-08:** the AttachMod / UpdateAppearance route above is superseded. The DLL now equips the mark's
  `Arc_ARMO_Skin_RoboKitten_Mk*` like humanoid armor (`arc_robokitten.EquipPlating`: AddItem + EquipItem, BODY slot
  over the race skin; Mk I removes them), with no 3D reload. Verified in game (bot close-up): Mk I silver, Mk II dark
  with red glowing seams, Mk III dark armored with red seams, Mk IV dark with red seams on legs and back (2 m
  close-up). The look only updates while the kitten's AI runs: an equip made while it is frozen (console `tai`) is
  not redrawn until it runs again (normal play is unaffected).
- **Kitten looks from other mods:** make an OMOD with instance `TESNPC_InstanceData`, attach point
  `Arc_ap_KittenPlating`, target keyword (MNAM) `Arc_ma_RoboKitten`, and an `NSKN` (set) property pointing at your own
  skin ARMO (ARMA race `Arc_Race_RoboKitten`, model skinned to the kitten rig). Attach it to a kitten with
  `ObjectReference.AttachMod`. Note: a dock plating upgrade removes only our own Mk mods.
- **Packed kitten / through the Unity** (user: "since it is small, option to pack it into an inventory object that
  serializes the upgrades and companion so you could bring it through the Unity"). Dock button "Pack it for travel":
  marks move onto the player (same AVs), the kitten is removed, the player gets `Arc_Alch_PackedKitten` FE000811
  (aid item; using it deploys the kitten at the player with its marks, via the DLL's equip sink ->
  arc_robokitten.Deploy). The Unity wipes inventory and player AVs, so MadScience.dll also writes
  `Documents/My Games/Starfield/SFSE/MadScience_RoboKitten_Unity.txt` (pending, Unity count, 5 marks) on packing;
  when PlayerUnityTimesEntered (AVIF 0x219529) rises above the saved count it gives the packed kitten back
  (arc_robokitten.RestorePacked); deploying clears the file. A new character (0 Unity entries) never picks it up.
  Free Lanes (1.16.236, April 2026) carries items through the Unity in the Quantum Entanglement Device, and transfer
  mods move items too (user, 2026-12-07). So the file is the one record of the packed kitten: Deploy reads the marks
  from it (natives GetPackedMark / IsPackedPending), and a shell used with nothing on file is a spare and unpacks
  nothing (no duplicate kittens). The DLL's own hand-back is a fallback: 120 s after a new universe is first seen, only
  if the player holds no shell, off with `[RoboKitten] bUnityHandBack=0` in ArcaneConduit.ini.
  Untested in game, above all the Unity hand-back.
- **Stealth missions** (user, 2026-12-07, picked from a comparison with the SIKU dog companion's field assignments).
  Orders in the wheel's STEALTH branch (codes 9-12), run by the brain (RoboKitten.cpp RunMission, ahead of the ladder):
  - *Scout ahead* (9): goes where the player aims (up to 40 m; else 20 m ahead), watches 4 s, reports on the HUD how
    many hostiles are within 25 m of it and the nearest distance, comes back.
  - *Snatch item* (10): fetches the loose item (weapon, aid, ammo, misc, book, key, apparel) nearest the aim point
    (2.5 m) into the player's pack, silently.
  - *Silent hunt* (11): stalks the aimed target and strikes; a strike on a target with no combat target = silent.
    Then the usual hit-and-run withdraw.
  - *Mission log* (12): message box with the goals.
  "Unseen" = no hostile had the kitten as combat target during the run. Movement goes to points through Papyrus
  GoTo (temporary XMarker + PathToReference) with the SurfaceMesh fallback. 45 s time-out; any other order cancels.
  Goals (repeatable, ranks at 3, 6, 10, 15, 21...): Ghost Run (unseen scouting runs), Silent Paws (silent strikes),
  Light Paws (unseen snatches); counters = player AVs `Arc_AV_KittenGoal*` FE000812-FE000814; each new rank pays
  100 XP x rank and 250 credits x rank. Bus `Companion.Kitten.Mission` (1 spotted, 2 snatched, 10+n scouted n).
  Detection (added the same day): every 1 s during a mission the DLL asks Papyrus `CheckSeen` whether the 3 nearest
  hostiles (and the hunt target) detect the kitten (`kitten.IsDetectedBy(foe)`); yes-answers come back through the
  native `ReportSeen` and mark the run spotted (a hunt target that noticed it makes the strike non-silent). On a snatch
  it also asks up to 3 bystanders within 15 m: a witness + an owned item (actor, ref or faction owner) =
  `SendStealAlarm` against the player; the item keeps its owner (shows as stolen) either way. Scout reports make up
  to 8 hostiles glow with the vanilla Recon targeting shader (`ReconTargetingFXS` 0x29591B) for 15 s.
  Untested in game.
- **Cover after strikes** (built 2026-12-07, from the user's ankle-biter tactic: "finding cover after attacking").
  When a hit-and-run strike ends, `SeekCover` takes surface-map patches 1.5-8 m from the kitten (at least 3 m from the
  foe, within 1.2 m of its height), nearest first, and casts up to 12 sight lines from the foe's eyes to each (kitten
  height); the first one blocked before the spot is the hiding place (mode Cover = 15, 2.6 s, then strike again).
  No cover found: back to the player as before. Log: `hides ... out of ...'s sight`.
- **Disarm** (wheel GADGETS, code 13; user: "commands like disarm a target", "play with the weapons that drop").
  Stalks the aimed target (mission kind 4), rakes the weapon hand: 35% + 15% per Blades mark above I + 25% if the
  target is unaware (Papyrus `Disarm`: GetEquippedWeapon -> UnequipItem -> DropObject). A loose weapon is reported
  back (`ReportDisarm`) and the kitten carries it to the player as a snatch run. Untested in game.
- **Perching** (built 2026-12-07; user: "jump from location to location including on barrels"). No foes and the
  player still for 4 s with the kitten within 5 m: it jumps onto the nearest perch patch (a top 0.2-1.1 m above it,
  within 3.5 m of the player, from SurfaceMesh) and sits there (mode Perch = 16, a trill unless the player sneaks);
  it comes down when the player moves 3 m or a fight starts. Log: `perches ... m up near the player`.
- **Pounce** (wheel GADGETS, code 14, 8 s cooldown): closes to 5 m, leaps (one jump leg) to land just short of the
  aimed target, attacks; Papyrus `Pounce` staggers it (ActionStaggerStart, magnitude 0.6) and deals 8 damage
  (+4 per Blades mark above I, doubled on an unaware target; that also counts for Silent Paws). Sounds: pounce /
  disarm clips on the bus topic `Companion.Kitten.Mission`. Untested in game.
- **Shoulder ride** (wheel STEALTH "Ride shoulder", code 15, a toggle; user: "having the kitten mount the player").
  Within 6 m it climbs on: every frame it is placed on the player's `L_Clavicle` node (+0.14 m up, 0.06 m back, out of
  the first-person view; `CMT::NodeWorld`, new helper in CreatureMount), facing the player's heading (mode Ride = 18).
  It stays up with no foes, or while told to stay hidden; otherwise it jumps down toward the nearest foe (within
  12 m). Missions start with it hopping down; the toggle drops it beside the player (onto the surface map's top
  there). Untested in game: whether the clavicle node moves in first person, and jitter from per-frame SetPosition.
- **Its own AI and walking** (2026-12-07, after QASmoke runs). The records grafted from the spell's Rat Swarm made it a
  gliding critter: Simple Actor flag, the vanilla creature package list (DefaultMaster_AmbushPackage = the crouch it sat
  in), aggressive, race health 50, no WKMV walk movement type (the engine moved it 0.00 m) and a graph table from the
  SwimmerA bank with `bUseSoaring = 1` (soaring = glide, no walk cycle). Now: Simple Actor off, own package list
  `Arc_FLST_RoboKittenPackages` FE000815 (DefaultMaster_FollowPackage / _SandboxPackage / _FallbackPackage), aggression
  0, Befriend raises health to 150 base, own movement type `Arc_MOVT_RoboKitten` FE000816 (CreatureStrafing_Default_MT
  x1.15: 2.3 / 4.0 / 6.3 / 8.6 m/s; user: "its own custom walking type"), race SpeedMult 100, `bUseSoaring = 0`.
  Hold here toggles teammate status (the follow package follows a teammate). Installed, not yet seen walking in game.
  Second pass (user: "still gliding, whistling and speaking like a pirate"): the race voice types were the Rat
  Swarm's GenericMaleRough / GenericFemaleRough (pirate barks, whistles) -> `_NPC_NoLines` 0x7C61A like the Thornquill
  Rat; the custom movement type keeps the vanilla internal name `CreatureStrafingDefault`; the race got the creature
  combat / pathing data the Rat Swarm never had (copied from the Thornquill Rat, whose walk animates): `UNWP`
  UnarmedQuadrupedC_Base, one `ATKW` per attack (attacks re-laid as ATKD/ATKE/ATKW triples; bite = CreatureMouth,
  swipe = CreatureClaw), `ENAM` AAPD_QuadrupedC, the QNAM/ZNAM equip-slot run, SPLO, NAM4, WED0/WED1.
- **Familiar Pounce rune** (built 2026-12-07): `Familiar Pounce=1.40||||160||||Epic` (source INI + inserted into the
  installed one). Flag `Branch::familiarPounce`; `Spells::FireBranch` hands the branch to `RoboKitten::HoldCharge` (a
  copy of the compiled spell in a closure): the nearest working kitten within 40 m runs mission kind 6 toward the
  brain's target / the aimed actor / its nearest hostile and calls the closure with itself as caster when in strike
  reach (point-blank discharge), then hit-and-run. Cut short (time-out, new order, target lost): discharges where it
  stands. No kitten or no target: normal cast. Seam glow not built.
- **Climbing creatures + infighting** (built 2026-12-07). In a fight with 2+ foes (not Stay hidden, 12 s cooldown), a
  big foe (SurfaceMesh living mount, bound radius >= 0.9 m) within 6 m: the kitten jumps onto its seat node
  (`CMT::SeatNode`), clings 8 s (mode Cling = 19, per-frame on the seat), taunts up to 2 other foes onto itself. A hit
  on the mount by another actor (TESHitEvent) makes the mount `StartCombat` that attacker (4 s cooldown per mount).
  Lets go when hurt (< 40%), on time-out, when the mount dies or no foes remain. Logs: `climbs onto`, `infighting:`.
- **Swimming** (built 2026-12-07). The animation bank has no swim states, so the brain does it: `IsInWater` + the
  loaded data's water height; deeper than 0.12 m: float with the feet 0.12 m under the surface and paddle toward the
  goal at 1.3 m/s (native, no controller), paddle sound every 0.9 s; leaving the water: splash + shake-off sounds.
  No swim animation (it glides through the water).
- **AISS add-on** (built 2026-12-07). AISS has no public live-state / command bridge for other mods: each live bridge
  is hard-coded in AISS (state INIs under `SFSE\AISS\state`, request/result INIs under `AISSridge`) and its license
  forbids reverse engineering. The public route is a data pack: `ArcaneConduit/AISS/addons/arendeth_robokitten_pack`
  (manifest gated on ArcaneConduit_RoboKitten.esm; profile matched by Arc_NPC_RoboKitten: a stealth robot kitten that
  answers in sounds and actions, never words). Delivered by MO2 mod `Arcane Conduit - AISS` (AISS folder = junction).
  Live status / orders through AISS would need X-2357 to add a reader.
- **Ankle slash** (built 2026-12-07, design "Ankle-biter"). Every melee hit the kitten lands (TESHitEvent, cause = kitten,
  within 3 m, one per victim per 0.5 s): SpeedMult -30 for 4 s, stacking to -50 (Papyrus `Hobble`: the restore waits on
  a Papyrus stack, so a save in between still gives the speed back). `AnkleSlash`: a victim that is not fighting the kitten
  and cannot see it takes 6 bonus damage (+3 per Blades mark above I) and always staggers; otherwise 15 % stagger.
  Swipe sound (bus Mission value 9). Log: `slashes ... ankles`.
- **Playing with weapons** (built 2026-12-07). Disarm now bats the dropped weapon 2-3 m away from its owner (Havok
  impulse 25) before the kitten fetches it. Out of combat, player within 6 m and not sneaking, every 90 s at most: a
  loose weapon within 8 m (WEAP ref) -> stalk, pounce, bat it 3 times (impulse 10, bat sound), then lose interest;
  35 % of the time it drags it to the player as a present (snatch run). Mode Play = 20. Log: `plays with`.
- **Fixes for the follower-mod known limits** (user, 2026-12-07):
  - *Far animation*: on 1.16.244 the distance cut is the animation interpolation of actors small on screen
    (`bAnimInterpEnable:Animation`, `fAnimInterpScreenSizeThreshold`), which a boot-high kitten hits after a few metres.
    `[RoboKitten] bKeepAnimating=1` (ArcaneConduit.ini) switches it off at runtime for every actor (CPU cost with many
    actors). The setting list is walked raw under SEH; the log says `far animation: bAnimInterpEnable was ..., now ...`.
    Unverified: whether the engine re-reads the setting after startup.
  - *Sliding while steered*: SurfaceMesh legs set the graph variable `Speed` (m/s) through Papyrus `SetGait` on leg start
    and 0 on stop, so the locomotion blend can play the walk. Unverified: the engine may overwrite it, and the unit.
  - *Stuck follower*: more than 12 m away (or in another cell) and not moving 0.5 m for 6 s, not busy (mission, ride,
    perch, cling, swim, wait): Papyrus `CatchUp` moves it 1.5 m behind the player, only while the player looks away
    (same cell). `[RoboKitten] bCatchUp`. Log: `stuck ... moved behind them`.
  - *General plugin* (user: "both"): `SFCoreFixes/plugins/FollowerFixes` (FollowerFixes.dll, standalone) now owns the
    far-animation switch for every follower (plus `bUseHighProcessDynamicRates` off) and catches up stuck followers in
    general; the kitten's `bKeepAnimating` defaults to 0. Record side: the kitten race's PRPS carries FollowerState
    (0x344) = 8 "self-managed" (Befriend sets it too), so FollowerFixes leaves it to the brain's own catch-up. No GMSTs:
    the useful knobs are INI settings, and a companion master must not change global game settings.
  - *Swim / jump animations*: still none in the bank (same wall); the brain's floats and hops stay.
  - *animationfiles.txt conflict*: not ours; the kitten keeps its animation data in its own archive.
- **Care and growth (SIKU comparison, built 2026-12-07, untested in game).** Wheel branch CARE (codes 17-20 + a text box):
  - *Pet* (19, within 4 m): once per game day bond +8 (days missed -3 each), purr sound; a second pet that day only leans in.
    Bond 0-100 (`Arc_AV_KittenBond` FE000819, last pet day `Arc_AV_KittenLastPet` FE00081A): Wary < 25 <= Friendly < 50 <=
    Loyal < 75 <= Devoted. Below 20 it ignores 1 in 10 attack / mission / gadget orders; Devoted retreats at 30 % health
    instead of 40 %.
  - *Levels 1-20* (`Arc_AV_KittenXP` FE000817, applied level `Arc_AV_KittenLevel` FE000818): XP from its kills 20
    (TESDeathEvent), assists 5 (a foe dying within 15 m of it in a fight), a new worldspace with it along 40 (once per
    session), stealth-mission goals 25. Level L needs 30 * L * (L - 1) XP (level 20 = 11400). Each level: +10 health,
    +4 DamageResist, +1 UnarmedDamage (Papyrus AddXP). Packing carries XP and bond (Unity file gains two fields).
  - *Status* (20): message box with name, level, XP to next, bond and part marks.
  - *Rename*: wheel text box -> view action `rename` -> native `Rename`: the base NPC's name (all kittens share it),
    kept in `Documents/My Games/Starfield/SFSE/MadScience_RoboKitten_Prefs.txt` and applied every session.
  - *Silent mode* (17, toggle, kept in the prefs file): no kitten sounds at all.
  - *Send to dock* (18): walks to the nearest Kitten Dock in the cell and stays there (mode Docked = 21, not a teammate),
    napping until Follow / Come back. No dock: a HUD line.
  - *Warning chirp*: when foes first show up (20 s cooldown) a HUD line, plus a growl unless the player sneaks.
- **Scavenging, compartment, tricks, journal (SIKU comparison, built 2026-12-07, untested in game).**
  - *Scavenging*: calm (no foes, player not sneaking, not Stay hidden), first trip 2 min after meeting, then every 3-5 min:
    trots 8 m out from the player, sniffs 3 s (mode Scavenge = 23), Papyrus `Scavenge` rolls the find into its own
    inventory: nothing 40 % (-8 % per Optics mark above I); else credits 15-60 (+5 per level) 35 %, 1-3 iron / aluminum
    / nickel 25 %, digipick 13 %, med pack 12 %, titanium or vanadium 10 %, Caelumite fleck 5 % (level 5+). A fight or a
    trick ends a trip.
  - *Compartment* (CARE 21, within 4 m): opens its inventory (`Actor.OpenInventory(true)`), the SIKU dog bag.
  - *Journal* (CARE 22): days together (since it was befriended), kills, new worlds, mission goals, finds, upgrades
    fitted, level, bond. Counters are actor values FE00081B-81F (Kills, Worlds, Missions, Finds, Since).
  - *Tricks* (wheel TRICKS, mode Trick = 22): Chase tail (23: spins 1.5 turns a second for 2.5 s), Sit and stare (24:
    faces the player 6 s, meow), Bat a toy (25: plays now if a loose weapon is near), Hop up (26: onto the nearest perch
    next to the player). Knead / stretch need clips the bank does not have.
- **Charge glow + personality (built 2026-12-07, untested in game).** While a Familiar Pounce charge is held the kitten
  plays an effect shader (Papyrus `ChargeGlow`; `[RoboKitten] iChargeShader`, default 0x141504
  ArtifactPower_InnerDemonFXS, colour unseen: swap if it looks wrong), stopped on discharge. Barks (`bBarks`): HUD lines
  in a machine voice, at most one per 40 s and never while the player sneaks: taunts picked by the foe's real weakness
  (robot / badly hurt / creature / human, Broodmother's Shame insults) off `Companion.Kitten.Taunt`, kills, retreat,
  idle chatter every 3-7 min, a worried line when the player is under 25 % in a fight. Prefixed with its name.
  Bot scenario `SFCoreFixes/tools/modbot/scenarios/robokitten_care.json` (QASmoke): rename, status, pet, tricks,
  silent mode, journal, kill XP, ankle slash, first scavenging trip, send to dock; not run yet.
- **QASmoke bot runs 2026-12-07 13:08-15:18 (`tools/modbot/scenarios/robokitten_care.json`, now 35/35).**
  - Crash at 13:09 in the Havok character controller's ground check 0.1 s after the first steered walk leg set the graph
    `Speed`: that tweak is off (`[RoboKitten] bSteerGait=0`); no crash since.
  - `Debug.MessageBox` shows nothing in this build: Status / Journal / mission log are HUD notifications now.
  - **FPS drop (user saw ~9 fps):** SurfaceMesh::GatherMounts -> CreatureMount `SeatNode` re-read FluidProbe.ini and
    probed `.flp.json` seat sidecars through MO2's virtual file system per actor per pass (5 s stalls), and walked the
    player's whole skeleton case-insensitively. Fixed: sidecars cached for the session (Mount.cpp), the player is not a
    climbing mount, seat names cached per actor, CreatureMount `Qualifies` cached 10 s. Mod work per frame 66-71 ms ->
    under 0.5 ms (no TickProfile line logged), 150-177 fps in QASmoke.
  - A scavenging trip due now gets the kitten off its perch (a still player kept it perched forever).
  - **Open:** in the fight with a spawned hostile Thornquill Rat neither creature landed a hit in 3 minutes (no
    TESHitEvent either way, kitten cycling Harass strike/withdraw then Guard), so no kill XP, ankle slash or scavenging
    was seen. Kitten melee attacks not connecting is the next thing to look at.
- **Later 2026-12-07:** game mesh re-exported decimated (user: "that mesh has 32k triangles, should be optimized"):
  `_robo_kitten.py export --target-tris 12000` -> 47,275 -> 14,097 triangles, geometry `geometries/9da355f5ae8052cd3562`
  (Astra's protected LOD had exported with no reduction). Clips re-exported with the walk fixes (no flips, max 23.5 deg/frame).
  `[RoboKitten] bUseBus` (default 1): 0 sends the kitten's events through a direct main-tick queue instead of SFCF::Bus,
  for measuring. Combat diagnostics in QASmoke: a vanilla spacer moves and shoots (AI works there); the kitten enters
  combat with a target but neither moves under the engine (0.00 m) nor swings; its behaviour graph answers (Speed 0,
  iState 0). New Atlantis runs at 4-5 fps in bot runs with or without the kitten and with FollowerFixes' switches off
  (our tick work 0.6-2 ms/frame): the city cost is outside our per-frame code.
- **Mesh v2 by Astra (ChatGPT), installed 2026-12-07.** Two deliveries: `RoboKitten-HandEdited-v2` (mesh + 7 clips)
  and `RoboKitten-HandEdited-v2 (1)` (mesh + all 50 clips: walk with ground-targeted paws and a raised upper spine, leg
  and tail plates rigidly bound with pivots at the seams; the user says it still has some bugs). Taken: (1). Source in
  the job (`input/model.glb`, protected gameplay LOD `input/model_game.glb` + `model_game.skin.npz`, baked atlas in
  `input/textures_baked`), its Blender scripts in SFMAG/tools/blender (`_robo_kitten.py` uses the LOD while its source
  hash matches; `_robo_kitten_motion_finish.py`, `_robo_kitten_walk.py`, `_robo_kitten_pivots.json` new). Its compiled
  export went into `sgb_export` (our skeleton + collision and the furniture/ambush clips kept), then the usual
  robokitten_assets.py (colour darkened 0.28 -> 0.15, roughness lifted, flat normal), anim_textdata, pack_textures.
  Geometry `geometries/c44401ab2345416b4438` (loose in Data, like before). Our previous job state:
  `SFMAG/dist/jobs/robo_kitten/_backup_pre_astra_v2_20261207`. Brief for further art: docs/ASTRA_BRIEF.md.
  Clip fixes the same day (user: "its left leg was glitching as it was walking", "some plating moves too much as it
  walks"). Measured with the CALUMI animation DLL: Astra's walk folded the left front leg 55-67 degrees a frame
  (frames 2-10; run up to 131, with sign flips on Leg_FR_03), the leg bones also carried 1-10 cm per-frame
  translations from the plate-pivot pass. Fixed in `_robo_kitten_walk.py` (fixed fore/aft knee pole instead of the
  near-degenerate rest pole; quaternion tracks kept on one hemisphere; Astra's original kept as `.astra`) and the
  pivot pass switched off (`_robo_kitten_anim.py`: only with KITTEN_PLATE_PIVOTS=1). The finishing pass was re-run on
  our base clips: now at most 12-18 degrees a frame, left = right, no flips, no leg translations.
- Unlock: **outpost Kitten Dock** (build the dock, assemble the kitten there, repair wrecks there). No research gate in v1.
- Size: first **bobcat size**; after seeing it in game at height 2.8 (boot-top, "tiny cat") the user kept it tiny
  (2026-12-07): "useful for stealth missions".
- Still open: the name ("Robo-Kitten" is a working label).

### Charging pod dock + ChatGPT asset build (installed 2026-12-10 23:52, untested in game)
- **ChatGPT's `RoboKitten-DynamicTracking` build** (zip in Downloads; its `source.patch` is applied to the project):
  2048 textures (the staging step no longer shrinks Astra's atlas to 1024), softer hip weights
  (`_robo_kitten_hip_weights.py`), the nap's right foreleg turned so the chin clears the paw, and the tail aim pose
  table with yaw on Tail_01 and pitch on Tail_03/04. 14 files differed from the installed set; clips otherwise identical.
- **Kitten Dock model** = a cat-eared charging pod: the user's Designer concept, cat and room removed, TRELLIS base
  mesh (ChatGPT), then `SFMAG/dist/jobs/kitten_dock/fit/fit.py` (glass canopy cut out, cushion, light guides; Claude
  added an inward-facing liner, since the shell is one-sided) and `ArcaneConduit/tools/kitten_dock_assets.py`
  (speckle-cleaned colour map, PodShell / PodCushion / KittenDock_Lens materials, pedestal collision 2.1 x 1.8 x
  0.58 m, NIF + meshes into the Main archive, dock record model -> `Actors\RoboKitten\Dock\KittenDock.nif`).
  The pod is 2.3 m wide and 2.0 m tall. The dome has no collision.
- **Seating:** `arc_robokitten.GoToDock` moves the kitten onto the pad (offset 0.006, -0.222, 0.579) once its walk ends
  within 3 m of the dock. The sleeping kitten in the pod is the real companion, not a baked model.
- **Open:** in-game look of the shell (TRELLIS atlas, partly cleaned), glass material (vanilla
  GlassCleanTransparent01), light strength, whether the kitten stays put on the pad, outpost placement bounds;
  the packed-item inventory preview with a sleeping kitten is not built.
- Undo: `Build/RoboKitten-Dock/DataBackup-20261210-235219` and `BuildDataBackup-20261210-235219`; script backup in
  `Backup/install-20261210-235246`.

### Packed-kitten preview, dock seating by the brain, dock recharge (installed 2026-12-10 23:58, untested in game)
- **Packed Robo-Kitten model** (ChatGPT's build, merged by `ArcaneConduit/tools/kitten_packed_merge.py`):
  `Actors\RoboKitten\Props\PackedKitten.nif` = an open travel shell with the skinned kitten body inside. The ALCH
  record carries a BGSAnimationGraph_Component (vanilla `SimpleIdleLoop01.agx`, the kitten rig, clip folder
  `Actors\RoboKitten\PackedSleep\Animations` = nap frames 65-305 looped), set up like the vanilla powered desk fan.
  Whether the inventory menu advances the loop is unknown. `build_robokitten_plugin.py` does NOT write this record
  yet: a plugin rebuild loses it (ChatGPT's builder hunk is in its zip's source.patch, not applied because it also
  moves the dock model).
- **Dock seating** (user: "it should just let the real robo kitten mount it"): `RoboKitten.cpp DockTick` holds the
  docked kitten on the pad every frame, in the dock's own axes (right 0.006, forward -0.222, up 0.579), the way
  MountTick holds it on a creature. kDockReach is 2.0 m (the pedestal is solid to ~1.05 m). Follow / Come back hops
  it down 1.7 m in front of the pod. The Papyrus MoveTo in GoToDock was removed again.
- **Dock recharge** (user: "it should refill the cats ability energy pool over time"): while docked the tail reserve
  (`Arc_DAV_KittenTailReserve`) refills at kDockCharge = 4 per second up to 100; HUD "Kitten: fully charged."; log
  "[RoboKitten] <id> seated on dock <ref>, reserve N." once per docking.
- Undo: `Build/RoboKitten-Packed/DataBackup-20261210-235833` + `BuildDataBackup-…`; DLL and script in
  `Backup/install-20261210-235848`.
- **2026-12-11 builder:** `build_robokitten_plugin.py` now writes the packed item's model and bounds. The animation
  graph component is opt-in (`KITTEN_PACKED_ANIMATED=1`) because PluginForge's gate stops the build with it: no ALCH
  of the game or of an installed mod carries a BGSAnimationGraph_Component (vanilla has it on one MISC, the desk
  fan). The installed plugin still has the component (merged without the gate). Decide after seeing the item in
  game: plays -> the gate needs a way to accept it; does not -> drop the component (the posed NIF still shows the
  kitten asleep).

### Bot test 2026-12-11: dock works, the smooth body is NOT DRAWN in game
Scenarios `kitten_dock` and `kitten_view` (SFCoreFixes/tools/modbot/scenarios), runs under tools/modbot/runs.
- Dock: model loads; kitten finds it, DockTick seats it on the pad (z 0.58 above the dock), Follow gets it down.
  The walk to a dock 5 m away took 42-54 s (engine path stuck three times, fallback steering). The front of the pod is
  washed out white: the light strips (glow material's ExposureOffset 6 / LuminousEmittance 150) are far too bright
  for strips this size. Dock recharge not measured (reserve was already 100 when it sat down).
- **The kitten's body is invisible**: alive, right place, scale 1, bones in place, but only 3-4 small specks are drawn.
  Same with the 16:30 state of 2026-12-10 reinstalled (before the authored clips and ChatGPT's build), so the
  smooth body has not rendered since its first install at 15:30. Ruled out by test: the body material (swapped
  for a known-good one), 6 vs 8 weights per vertex (padded: `kitten_mesh_weights8.py`, no change). Ruled out on
  disk: NIF structure (same as the glow part's), material id, textures present, mesh counts match the NIF. The old
  kitten (drawn on 12-09; Build/RoboKitten-Smooth/DataBackup-20261210-153021) has mesh scale 0.377, the new 1.215.
  Next: put the old body model back to confirm, then bisect (mesh scale / bone data / kitten_size pass).
- The packed item dropped in the world showed the same specks only (its body is the same mesh).
- The bot's Papyrus `spawn` / `additem` ops fail ("Type mismatch for argument 2, 3"): modbot_ops.pex and ModBot.dll
  disagree. Placing by console works.

### Invisible kitten: cause found and fixed (2026-12-11 01:19, bot-verified)
- **Cause:** the skin armors listed two addons for the kitten's race, the body and the separate glow part
  (`Arc_ARMA_RoboKittenGlow`, added 2026-12-10 by `kitten_mk_assets.py`). With both listed the game draws only the
  glow part. Compared against the Dogs N Cats cat (a working custom creature): its body is ONE model with five
  skinned shapes; everything else about our body (mesh layout, meshlets and cull bounds, bind matrices, skeleton,
  material id) matched a working mesh. Tests in game: glow addon in another biped slot = still invisible; glow
  addon off the skin = body drawn.
- **Fix:** `ArcaneConduit/tools/kitten_glow_merge.py` adds the glow shape as a second BSGeometry inside each lit
  body model (Mk I-IV) and takes the glow addon off the skins. Installed from `Build/RoboKitten-GlowMerged`; the
  bot screenshot shows the body with its glow marks. `kitten_mk_assets.py` no longer adds the addon
  (`KITTEN_GLOW_ADDON=1` for the old behaviour). **The merge is not yet part of `robokitten_candidate_pack.py`:
  run it on the packed set after any rebuild.**
- Seen in the same shots: the body reads as glossy dark metal, the tail and legs animate. Not re-checked: the dock
  with a visible kitten, the packed item (its model already carries body + glow as two shapes of one model).
- `Arc_FLST_RoboKittenPackages` in the installed plugin lists only the fallback package (0x4FB2B); the own follow
  package (FE00082D) is no longer the first entry. Not investigated.

### Dock pass 2 and the frame-rate fix (2026-12-11 07:40-08:45, bot-tested)
Installed set: `Build/RoboKitten-Pearl` (GlowMerged -> Lights -> Pearl). Scenarios: `kitten_dock`, `kitten_dock_perf`,
`kitten_packed_view` (not yet run).
- **Dock approach.** The dock's origin sits inside the pedestal's collision, so engine paths to it always failed
  (the old 45 s walk). The brain now walks to a floor point `kDockFront` (1.7 m) in front of the pod with mission-style
  `GoTo` (re-issued every 3 s), then hops onto the pad (`HopTo` + `DockPad`). Papyrus `GoToDock` no longer paths to
  the dock itself. `CheckProgress` has a closing check for point goals: not 1 m nearer after 5 s = steering fallback
  ("engine path not closing in"). Measured dock trip: 3-18 s for 5 m (was 42-60 s).
- **Recharge measured:** reserve 20 -> 97 in 16 s on the pad (log line "charging on its dock, reserve N" every 5 s;
  HUD "Kitten: fully charged." when full).
- **Dock lights:** the lens material's emissive is overridden in `kitten_dock_assets.py` (`LENS_EXPOSURE` 2 /
  `LENS_EMITTANCE` 12; the kitten's eyes keep 6 / 150). **Shell texture:** the generated colour map had a yellow port
  and dark smears on the pod's back; `pearl()` now squeezes the shell map into a light pearl band. The dent geometry
  of the port is still in the mesh.
- **Frame rate: 149 -> 44 fps with one kitten out was by-name skeleton searches, not ray casts.** `WhiskerPads`
  searched the scene graph for `Sensor_Whisker_L/R` and the head every frame (13-17 ms). Fix: per-root cache in
  `WhiskerPads` plus a general 0.5 s memo behind `FindNode` (misses kept too). Result: `RoboKitten::Update`
  0.05-0.115 ms/frame, 134-140 fps with a kitten out (dock alone 148-155). Final build 08:41: all of kitten_dock
  (35/35) and kitten_dock_perf pass, "Kitten: fully charged." seen at reserve 99. The same memo sits behind `FindNamed` in
  CreatureMount `Mount.cpp`, and FluidProbe `MorphDrive.cpp` keeps `ListSegments` / `BindAllCollision` results per
  reference for 0.5 s (dropped by `GraphChanged()` on any re-parent, discover or forget). The stage-system memo is
  built and installed but **not yet exercised by a staged-spell test** (`bolt_stages` needs window focus).
  `SFCF_TICK` timers around each part of `Update` are still in the code ([TickProfile] in MadScience.log).
- **Follow-package list:** by design. `install_native_follow` puts the follow package on the NPC (`PKID`) and takes
  it out of the default list, which keeps only the fallback.
- Packed item (run kitten_packed_view_20261211-084954): draws as an open clam-shell case with a small kitten sitting
  in it; the two shots 4 s apart are identical, so no visible motion in the world.
- Open: in QASmoke the area behind the
  player start is off the navmesh (engine circles, steering gets the kitten across); one launch stuck on the loading
  screen (not investigated); `kitten_glow_merge.py` still not in the pack tool.

### Dock panel (2026-12-11 09:10; built and staged, NOT yet installed or seen in game)
User: "implement a gui that updates with charge status and other data when pet is charging including the option to
repair it". OSF UI view `arendeth.robokitten/dock` (UI/SFSE/Plugins/OSFUI/views/arendeth.robokitten/dock), a
non-pausing panel on the right of the screen.
- Shows: name, level, state (off the dock / heading to it / charging / fully charged / wreck), tail reserve bar
  with the dock's rate and time to full, stored charge, hull, tail piece, bond, XP, part marks, repair cost and the
  Titanium carried. Buttons: Repair, Send to dock / Hop down and follow, Dock menu (the old message box: assemble,
  upgrade, pack), Close.
- Opens when a Kitten Dock with a working kitten is activated (`arc_kittendock.OnActivate` -> `arc_robokitten_ui.
  OpenDock`; no kitten, a wreck or no OSF UI = the message-box menu as before) and from the wheel (CARE: Dock panel).
- Data: the view sends `dockRefresh` twice a second while open; `arc_robokitten_ui.PushDock` sets two view strings,
  `dockStatus` (native `arc_kittenremote_native.DockStatus`: state, reserve, rate, stored, hull, tail, name) and
  `dockExtra` (level, XP, bond, marks, repair cost, Titanium, has dock). Nothing runs while it is closed.
- Repair is now one shared function, `arc_robokitten.Repair` / `RepairCost` (Titanium 1-4 by damage, 4 for a wreck);
  the dock's message-box "Repair my kitten" calls the same code.
- New natives: `DockKitten`, `DockOf`, `DockStatus`. Bot scenario: `kitten_dock_panel`.
