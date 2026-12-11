# Handoff 2026-12-09: Robo-Kitten walks, but glides (for Astra)

## Status in one line

The kitten now **follows the player on the engine's own movement** (fixed tonight), but **no walk animation
plays** while it moves: it glides. Fallback steering also glides. Both need a real walk cycle; anything that
must still glide has to look deliberate (user rule below).

## User rules for this work

- Fallback steering (brain's SurfaceMesh steering, `SteerTick` in RoboKitten.cpp) is a **brief, worst-case
  fallback only**, never the way the kitten normally walks.
- Steering must **play a real animation**. If it must glide (e.g. a long catch-up), it **fires rocket boosters**
  (visible VFX) so the glide reads as intended.
- Build from source; no prebuilt third-party binaries. Install only with the game closed, through
  `tools/install_build.py`. Custom NIFs/rigs/clips must be in `ArcaneConduit_RoboKitten - Main.ba2` (loose ones do
  not load). BA2 compression: vanilla per-type tags (`ArcaneConduit/tools/ba2_pack.py`).

## What was fixed tonight (do not undo)

1. **Own follow package** in `ArcaneConduit_RoboKitten.esm`:
   - `Arc_Pack_KittenFollowPlayer` (FE00082D) = vanilla `defaultFollowPlayerPKG` (0x21E76) + one CTDA:
     `GetValue(Arc_AV_KittenFollowOn) == 1` on the subject.
   - `Arc_AV_KittenFollowOn` (FE00082C), new actor value. 1 = follow. A wild kitten has 0 and never tags along.
   - The package list `Arc_FLST_RoboKittenPackages` (FE000815) is now `[FE00082D, 0x4FB2B DefaultMaster_FallbackPackage]`.
     The old `DefaultMaster_FollowPackage` / `_SandboxPackage` are gone: they were templates with no target, so the
     kitten sandboxed and wandered off.
   - Builder: `ArcaneConduit/tools/build_robokitten_plugin.py` (`follow_package()`, `FOLLOW_PACK_*`, `HOLD_AV_EDID`).
2. **Papyrus** `arc_robokitten.psc`:
   - `SetFollow(kitten, on)` now sets that actor value and calls `EvaluatePackage`. The old version toggled
     teammate status.
   - `TracePackage(kitten, why)` is a test aid. It uses `Debug.Trace`, which a `-release` compile strips.
   - `GoToDock` and `UseSpot` switch the follow package off.
3. **Brain** (`SFCoreFixes/plugins/ArcaneConduit/src/RoboKitten.cpp`):
   - `Follow()` no longer sends `PathToReference`: it fought the package every 2 s. It only watches.
   - After each `Decide()`, `SetFollow` is sent when the ladder's choice changes. The log line is
     `[RoboKitten] <id> follow package on/off`.
   - Steering takes over only when the kitten is more than 12 m behind and stuck (`kPackageFollowFar`), for 3 s
     (`kNoNavHold`, was 10 s).
4. **Bot**: `modbot_ops.pex` recompiled. It was the Nov 11 build, expecting 29 arguments where ModBot.dll now
   sends 44, so every bot `call` step failed. A remaining "Type mismatch for argument 9" (a Form arg) when the bot
   passes `{"ref": "kitten"}` is still open; it only affects bot `call` steps.

Bot result (`SFCoreFixes/tools/modbot/runs/kitten_follow_walk_20261209-003904`): the kitten was placed 8 m away and
walked to 1.1–3 m from the still player, then stayed close. Steering was off the whole time. Start delay: about
20 s in one run.

## The glide: evidence

- `[RoboKitten] anim:` lines (MadScience.log) read the graph variable **`Speed` = 0.00 on every sample**, including
  while the engine moved the kitten 3–19 m between samples. `iState 0`, `animDriven` / `IsMoving` unreadable.
  Once (run 2026-12-08 22:56) it read `Speed 3.39`.
- Race (`Arc_Race_RoboKitten` FE000803):
  - SGNM = vanilla `AnimTextData\Tables\Graphs\Creature_NonStrafing.agx` + `Furniture.agx`;
  - SAPT = `Actors\RoboKitten\Animations` (+ `\furniture`);
  - WKMV = own `Arc_MOVT_RoboKitten` FE000816 (a clone of CreatureStrafing_Default_MT, speeds scaled);
  - skeleton `actors\robokitten\characterassets\skeleton.rig/.nif` (Astra's expanded rig, 34 joints).
  The Thornquill Rat uses the same graph and walks with animation.
- Clips: the kitten's archive has 288 entries under `animations/` (QuadrupedC names, made by
  `ArcaneConduit/tools/kitten_quadc.py` `CLIPS` map). Against vanilla `meshes/actors/quadrupedc/animations` (122
  .af), the kitten **lacks these locomotion clips: `sprint.af`, `relaxed_walkforwardstart.af`** (note: no
  underscore; the kitten has `relaxed_walkforward_start`). It also lacks attacks, flinches, threat idles and
  `lookdirections`/`lookdirections_head`/`pitchup`/`pitchdown`.
  Full list: compare `meshes/actors/quadrupedc/animations/*.af` with the kitten archive.
- Not yet ruled out: per-graph AnimTextData (`AnimEventInfo` / `ClipGeneratorData` for the kitten), and whether
  the graph's `Speed` is fed at all for this race/MOVT pair. Compare with `Arc_Race_ThornquillRat` field by field.

## Unique animations (user 2026-12-09: "it needs unique animations like climbing too")

The kitten needs its **own clips** for every way the brain moves it, not just a vanilla walk. These moves exist in the
brain today but play no real animation, or only stance variants derived without Blender:

- **climbing:** wall and ledge climbs, the climb links up to 4 m in `ARC::SurfaceMesh` and the Climb mover;
- **jumping and leaping:** perch hops onto crates, barrels and ledges, drops, and the pounce;
- **swimming:** paddling, and short robot dives;
- **shoulder ride:** mount, dismount, and riding the player's shoulder;
- **clinging:** riding or climbing big creatures;
- **stealth stalk:** crouched walking (`Sneak_*`);
- **stances and idles:** the upright normal stance, and the curl-up nap.

State today:
- `kitten_quadc.py` `VARIANTS` makes `Sneak_*` / `Swim_*` / `Climb_*` / `Leap_*` clips from the finished walk and run
  clips, without Blender.
- Those clips are switched by the own graph `RoboKitten_NonStrafing.agx` (`tools/kitten_graph.py`, tag-prefix
  switches on `iRootSwitch` (sneak) and `State02Index` (move: 1 swim, 2 climb, 3 leap)). `ApplyStance` in
  RoboKitten.cpp sets those two variables.
- **That own graph is inactive.** On 12-07 the race went back to vanilla `Creature_NonStrafing.agx` (bisect for the
  engine-path bug, which turned out to be the packages and records). The own graph and its old archive are in
  `Backup\kitten-owngraph-20261207-190222`.
- So stance switches read back 0, and no climb, swim or leap clip plays.

Needed:
- real authored clips for each move above, on the kitten's own rig (no squeezing onto donor bones; user rule
  12-07);
- a graph that can play them: revive the own graph, or a wrapper or subgraph;
- the brain's move code (legs and links in SteerTick, perch, pounce, ride, cling, swim) triggering them, through
  the graph variables or events.

## Likely work

1. Make engine walking animate: add the missing locomotion clips (`sprint`, `relaxed_walkforwardstart`, and ideally
   the look/pitch additives), then find why `Speed` stays 0. Verify against the rat in the same bot run.
2. Steering animation:
   - In `SteerTick` / legs, set the graph's `Speed` (and direction) while the brain moves the kitten itself, so
     the walk or run cycle plays.
   - Long glides (catch-up, big hops) fire a rocket-booster VFX on the kitten (e.g. from Mount/back nodes of the
     expanded rig). Booster art must come from local models only, or reuse vanilla effects.
3. Re-test with `SFCoreFixes/tools/modbot/scenarios/kitten_walk_burst.json` (a window screenshot about every 1 s
   while it walks) and `kitten_follow_walk.json` (6 position probes). Run `fresh_game` first, in QASmoke.

## Bot notes

- Screenshots now capture the game window by its handle (PrintWindow), so other windows don't get into them.
  Pass `--full-data` before `run` for full resolution.
- ModBot sets `bAlwaysActive:General=1` in memory during bot runs. modbot turns power throttling off for the game.
- Never move the player in bot tests. Launch through MO2 only.
- **Never steal focus from the user.** Since 2026-12-09 modbot only brings the game to the front with
  `MODBOT_FOCUS=1`. Without it a fresh launch waits at "press any button" until someone clicks into the game. Don't
  run bot launches while the user is working at the PC unless they ask.
