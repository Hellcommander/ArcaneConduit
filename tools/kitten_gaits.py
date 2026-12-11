"""Rebuild the Robo-Kitten's ground gaits with real strides and matching root travel (Claude, 2026-12-10).

Why. Starfield moves a creature by the root travel of the locomotion clip it plays (times the actor's scale):
the Dogs N Cats tabby (scale 0.24) closed on the player at 0.31-0.36 m/s, its walk clip travels 1.49 m/s.
The kitten's clips travelled 0.06 m per walk cycle and 0.14 m per run cycle (0.05 and 0.19 m/s), against
1.99 / 3.75 m in the vanilla quadruped clips. So the engine could only crawl the kitten, the brain saw a
stall and took over with position steering: the glide. Front and hind strides also differed (50 / 38 mm), so
one pair of paws always slid.

What this does, for every ground clip of the installed kitten bank:
  1. retime the clip to its gear's cadence (all bone tracks resampled, .afx event frames scaled);
  2. re-solve the four legs (walk_keys in SFMAG/tools/blender/_robo_kitten_walk.py, GAIT override) with one
     paw sweep for all four legs, inside the shortest leg's reach;
  3. write the Root travel that sweep implies: sweep / duty per cycle, so a planted paw stays planted;
  4. regenerate the AnimationOffsets records of the changed clips;
  5. set the movement type's speeds to the clips' speeds (world m/s = rig m/s x actor scale).
Everything is staged under Build/RoboKitten-Gaits, at the rig's own size. kitten_size.py then bakes the body
size (WORLD_SCALE) into rig, skeleton, mesh and every clip, sets the actor scale to 1 and installs: run that.

Why the size is baked (in-game test 2026-12-10): with the NPC height at 2.8 the engine scaled the root travel by
2.8 but drew a freshly placed kitten's body at 1.0 (it only took the 2.8 after a 3D rebuild), so paws slid and
the kitten's size depended on how it was spawned. User: bigger mesh, actor scale 1.

Gears are in rig units; world speed = rig speed x WORLD_SCALE.

    python ArcaneConduit/tools/kitten_gaits.py     stage + report (first run with --install-unscaled took the backup)
"""
from __future__ import annotations

import argparse
import re
import shutil
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p / "sfpaths.py").is_file())
sys.path[:0] = [str(HERE), str(ROOT / "SFMAG" / "tools"), str(ROOT / "SFMAG" / "tools" / "blender"), str(ROOT)]

import numpy as np  # noqa: E402

MOD = Path("D:/ModOrganizer/Starfield/mods/RoboKitten-Handoff-Repair")
STAGE = ROOT / "Build" / "RoboKitten-Gaits"
BASE = "meshes/actors/robokitten/"
PLUGIN = "ArcaneConduit_RoboKitten.esm"
# Body size baked by kitten_size.py. 2.8 = the size first picked in game (2026-12-07, then as NPC height): 0.95 m
# nose to rump, back 0.33 m high, about boot-top. 1.5 was tried first on 2026-12-10; user: "currently small and
# hard to see even with human eyes", "making it bigger would also help with fixing things".
# The big size is TEMPORARY (user, 2026-12-10: "it can be made back to its normal micro size when everything is
# fixed"): set this back (1.0 = the authored 0.34 m body) and rerun kitten_size.py --install once the walk, the
# plating look and the boosters are right. The gears below are tuned per size: retune them with it.
WORLD_SCALE = 2.8
FPS = 30.0

# last = last frame of one cycle (cycle time = last / 30 s); sweep = paw travel on the ground in one stance (m, rig);
# duty = planted part of the cycle. Body travel per cycle = sweep / duty. The hind-left leg reaches 0.109 m, so the
# sweep stays at or under 0.10. World speeds at WORLD_SCALE 2.8: walk 0.79, jog 2.2, run 5.2, sprint 7.8 m/s
# (the player: 1.09 / 3.3 / 5.5 / 7.7). Run and sprint are bounding gallops: short contacts, long flight.
# Cadences: walk 1.9, jog 3.0, run and sprint 3.3 cycles a second.
GEARS = {
    "walk":   dict(last=16, sweep=0.090, duty=0.60, lift=1.0),
    "jog":    dict(last=10, sweep=0.095, duty=0.36, lift=1.2),
    "run":    dict(last=9,  sweep=0.100, duty=0.18, lift=1.3),
    "sprint": dict(last=9,  sweep=0.100, duty=0.12, lift=1.3),
}
OLD_CYCLE = {"walk": 35, "jog": 23, "run": 23, "sprint": 23}   # last frame of the cycle the bank was authored at
VEER = {"": (0.70, 1.10), "_tight": (0.45, 1.18)}                # inner / outer stride factors in walk_keys
START_PART = 0.58                                                 # part of a cycle a start / stop clip covers (walk_keys)
OLD_SPEEDS = (2.3, 4.025, 6.325, 8.625)                          # Arc_MOVT_RoboKitten walk / jog / run / sprint before


def classify(stem: str):
    """(gear, walk_keys profile, kind) for a ground clip; kind: cycle | start | stop."""
    base = re.sub(r"^(?:sneak_|relaxed_|ready_|bleedout_)", "", stem.lower())
    m = re.fullmatch(r"walkforward_turn(left|right)(tight)?", base)
    if m:
        return "walk", f"veer_{m.group(1)}" + ("_tight" if m.group(2) else ""), "cycle"
    m = re.fullmatch(r"(walk|run)departure_(left|right)\d+", base)
    if m:
        return m.group(1), f"veer_{m.group(2)}", "cycle"
    if base in ("walkforward_start", "walkforwardstart"):
        return "walk", "walk_start", "start"
    if base.startswith("walkforward_stop"):
        return "walk", "walk_stop", "stop"
    if base == "runforward_start":
        return "run", "walk_start", "start"
    table = {"walkforward": ("walk", "walk"), "walkbackward": ("walk", "backwalk"), "jogforward": ("jog", "walk"),
             "runforward": ("run", "run"), "sprint": ("sprint", "run")}
    if base in table:
        return (*table[base], "cycle")
    raise ValueError(f"no gait rule for {stem}")


def travel(gear: dict, profile: str, kind: str, t: float) -> float:
    """Root travel (rig metres, +Y forward) at clip time t in 0..1; the integral of the paw sweep walk_keys plants."""
    per_cycle = gear["sweep"] / gear["duty"]
    if profile == "backwalk":
        per_cycle *= -0.78
    if profile.startswith("veer_"):
        per_cycle *= sum(VEER["_tight" if profile.endswith("_tight") else ""]) / 2
    if kind == "start":      # amount = smooth(t), phase runs START_PART of a cycle
        return START_PART * per_cycle * (t**3 - t**4 / 2)
    if kind == "stop":       # amount = smooth(1 - t)
        u = 1 - t
        return START_PART * per_cycle * (0.5 - (u**3 - u**4 / 2))
    return per_cycle * t


def retime_afx(text: str, old_last: int, new_last: int) -> str:
    scale = new_last / max(old_last, 1)

    def fr(f: int) -> int:
        return f if f < 0 else max(0, min(new_last, round(f * scale)))

    text = re.sub(r"<frame>(-?\d+)</frame>", lambda m: f"<frame>{fr(int(m.group(1)))}</frame>", text)
    text = re.sub(r"<start>(\d+)</start><end>(\d+)</end>",
                  lambda m: f"<start>{fr(int(m.group(1)))}</start><end>{fr(int(m.group(2)))}</end>", text)
    return re.sub(r"<rampout>(\d+)</rampout>",
                  lambda m: f"<rampout>{max(2, min(new_last // 2, round(int(m.group(1)) * scale)))}</rampout>", text)


def read_clip(api, rig: Path, src: Path):
    scene = api._LoadAnimationSceneFromSFBGSFormatC(api._list_to_wchar_arr([str(rig), str(src)]), 2, False)
    if not scene or api._GetAnimationCountC(scene) != 1:
        raise ValueError(src)
    old = api._GetAnimationC(scene, 0, False)
    tracks = []
    for i in range(api._GetAnimationBlockCountC(old)):
        block = api._GetAnimationBlockC(old, i, False)
        channels = {}
        for kind in ("Scalar", "Translation", "Rotation", "Priority"):
            rows = []
            for j in range(getattr(api, f"_Get{kind}SqSizeC")(block)):
                key = getattr(api, f"_Get{kind}FromSqC")(block, j, False)
                frame = getattr(api, f"_GetFrameFrom{kind}EntryC")(key)
                val = getattr(api, f"_GetValueFrom{kind}EntryC")(key)
                if kind in ("Rotation", "Translation"):
                    prefix = "_GetQuaternion" if kind == "Rotation" else "_GetVector3D"
                    values = tuple(getattr(api, prefix + axis)(val) for axis in ("XYZW" if kind == "Rotation" else "XYZ"))
                else:
                    values = (val,)
                rows.append((frame, values))
            if rows:
                channels[kind] = rows
        tracks.append((api._GetAnimBlockBoneNameC(block), api._GetAnimBlockBoneIndexC(block), channels))
    last = max(frame for _n, _i, ch in tracks for rows in ch.values() for frame, _v in rows)
    return api._GetAnimationTitleC(old), tracks, last


def write_clip(api, rig: Path, dst: Path, title, tracks, last: int) -> None:
    result = api._CreateAnimationC(title, len(tracks))
    for name, index, channels in tracks:
        out = api._CreateAnimBlockC(name, index, False)
        for kind, rows in channels.items():
            add = getattr(api, f"_Add{kind}SqToAnimBlockC")
            create = getattr(api, f"_Create{kind}EntryC")
            for frame, value in rows:
                add(out, create(int(frame), *[float(v) if kind != "Priority" else v for v in value]), 1, True)
        api._AddAnimBlockToAnimationC(result, out, True, False)
    tmp = dst.with_suffix(".building.af")
    if not api._SaveAnimationToSFBGSFormatWithExistingRigDirectC(result, str(tmp), str(rig), False):
        raise ValueError(dst)
    _t, check, got = read_clip(api, rig, tmp)
    if len(check) != len(tracks) or got != last:
        raise ValueError(f"timing or rig mismatch in {dst}: {got} != {last}")
    tmp.replace(dst)


def retime(tracks, old_last: int, new_last: int) -> None:
    from _robo_kitten_walk import sample
    k = old_last / new_last
    for _name, _index, channels in tracks:
        for kind, rows in list(channels.items()):
            if len(rows) < 2:
                continue
            if kind in ("Rotation", "Translation"):
                channels[kind] = [(f, tuple(float(x) for x in sample(rows, f * k, kind == "Rotation")))
                                  for f in range(new_last + 1)]
            else:
                moved = {}
                for f, v in rows:
                    moved[min(new_last, round(f / k))] = v
                channels[kind] = sorted(moved.items())


def rebuild(api, rig: Path, rig_data, clip: Path) -> dict:
    """Rewrite one ground clip in place (and its .afx); returns the numbers for the report."""
    import _robo_kitten_walk as walk
    gear_name, profile, kind = classify(clip.stem)
    gear = GEARS[gear_name]
    title, tracks, old_last = read_clip(api, rig, clip)
    new_last = gear["last"] if kind == "cycle" else max(3, round(old_last * gear["last"] / OLD_CYCLE[gear_name]))
    retime(tracks, old_last, new_last)
    afx = clip.with_suffix(".afx")
    afx.write_bytes(retime_afx(afx.read_bytes().decode("utf-8"), old_last, new_last).encode("utf-8"))   # keeps CRLF
    channels = {name.decode(): ch for name, _i, ch in tracks}
    origin = np.array(channels["Root"]["Translation"][0][1], dtype=float)
    # The paw goals are in the rig's frame: the root must stand still while the legs are solved.
    channels["Root"]["Translation"] = [(f, tuple(origin)) for f in range(new_last + 1)]
    # walk_keys was written for the rig as it first was, head toward -Y: a planted paw travels +Y. The rig now
    # faces +Y (kitten_facing.face_forward), so the sweep is mirrored and a planted paw travels -Y, toward the tail.
    names, rest = rig_data[0], rig_data[3]
    faces_plus_y = rest[names.index("Head")][1, 3] > rest[names.index("COM")][1, 3]
    walk.GAIT = dict(sweep=-gear["sweep"] if faces_plus_y else gear["sweep"], duty=gear["duty"], lift=gear["lift"],
                     body=False)
    try:
        walk.walk_keys(rig_data, {}, clip, tracks, new_last, profile)
    finally:
        walk.GAIT = None
    channels["Root"]["Translation"] = [
        (f, tuple(float(x) for x in origin + [0.0, travel(gear, profile, kind, f / new_last), 0.0]))
        for f in range(new_last + 1)]
    write_clip(api, rig, clip, title, tracks, new_last)
    dist = travel(gear, profile, kind, 1.0)
    return dict(clip=clip.stem, gear=gear_name, profile=profile, kind=kind, frames=(old_last, new_last),
                travel=dist, speed=dist / (new_last / FPS))


def planted_error(api, rig: Path, rig_data, clip: Path) -> float:
    """Worst drift (m) of a planted paw over the ground while it is down: body travel + paw motion in the rig."""
    from _robo_kitten_walk import rotation, sample
    names, parents, bind, _rest = rig_data
    _title, tracks, last = read_clip(api, rig, clip)
    channels = {name.decode(): ch for name, _i, ch in tracks}
    paws = [names.index(f"Leg_{leg}_03") for leg in ("FL", "FR", "BL", "BR")]
    need = set()
    for i in paws:
        while i >= 0:
            need.add(i)
            i = parents[i]
    pos = []
    for frame in range(last + 1):
        world = {}
        for i in sorted(need):
            ch = channels.get(names[i], {})
            delta = np.eye(4)
            if ch.get("Rotation"):
                delta[:3, :3] = rotation(sample(ch["Rotation"], frame, True))
            if ch.get("Translation"):
                delta[:3, 3] = sample(ch["Translation"], frame, False)
            local = bind[i] @ delta
            world[i] = world[parents[i]] @ local if parents[i] >= 0 else local
        pos.append([world[i][:3, 3] for i in paws])
    pos = np.array(pos)                       # frame, paw, xyz in the world the root travels through
    worst = 0.0
    for p in range(4):
        z = pos[:, p, 2]
        down = z <= z.min() + 0.0004
        for a in range(last):
            if down[a] and down[a + 1]:
                worst = max(worst, abs(pos[a + 1, p, 1] - pos[a, p, 1]))
    return worst


def patch_movt(buf: bytes, speeds: tuple) -> tuple[bytes, list[str]]:
    import patch_record
    olds = [struct.pack("<f", v) for v in OLD_SPEEDS]
    news = [struct.pack("<f", v) for v in speeds]

    def edit(sig, _fid, body):
        if sig != b"MOVT":
            return None
        out = bytearray(body)
        n = 0
        for tag, s, e in patch_record._subs(body):
            if tag != b"SPED":
                continue
            for i in range(s + 6, e, 4):
                for old, new in zip(olds, news):
                    if bytes(out[i:i + 4]) == old:
                        out[i:i + 4] = new
                        n += 1
        return (bytes(out), [f"{n} speed values"]) if n else None

    new, changed = patch_record.rewrite(buf, edit)
    return new, [f"{edid}: {', '.join(notes)}" for edid, notes in changed]


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--install-unscaled", dest="install", action="store_true",
                    help="copy the unscaled stage into the MO2 mod (only right with an actor scale that the body follows)")
    args = ap.parse_args(argv)
    import ba2_pack as ba
    import kitten_quadc as qc
    import anim_offsets_gen as offsets
    from _robo_kitten_walk import rig_frames

    arc = next(MOD.glob("*Main.ba2"))
    # Always rebuild from the bank as it was before the first install (unscaled, old timing): the steps are not
    # repeatable on their own output.
    before = STAGE / "before"
    source = before / arc.name if (before / arc.name).is_file() else arc
    plugin_source = before / PLUGIN if (before / PLUGIN).is_file() else MOD / PLUGIN
    print(f"source: {source}")
    files = dict(ba.read(source))
    work = STAGE / "work"
    if work.exists():
        shutil.rmtree(work)
    folder = work / "Animations"
    folder.mkdir(parents=True)
    rig = work / "skeleton.rig"
    rig.write_bytes(files[BASE + "characterassets/skeleton.rig"])
    api = qc._api()
    rig_data = rig_frames(api, rig)
    names, rest = rig_data[0], rig_data[3]
    assert rest[names.index("Head")][1, 3] > rest[names.index("COM")][1, 3], "rig does not face +Y"

    for key, blob in files.items():
        p = Path(key)
        if key.startswith(BASE + "animations/") and key.count("/") == 4 and qc.ground_clip(p.stem):
            (folder / p.name).write_bytes(blob)
    changes: dict[str, bytes] = {}
    rows = []
    for clip in sorted(folder.glob("*.af")):
        row = rebuild(api, rig, rig_data, clip)
        row["slide"] = planted_error(api, rig, rig_data, clip)
        rows.append(row)
        changes[BASE + "animations/" + clip.name] = clip.read_bytes()
        changes[BASE + "animations/" + clip.with_suffix(".afx").name] = clip.with_suffix(".afx").read_bytes()
    print(f"{'clip':40s} gear   frames    travel   rig m/s  world m/s  planted-paw step")
    for r in rows:
        print(f"{r['clip']:40s} {r['gear']:6s} {r['frames'][0]:3d}->{r['frames'][1]:<3d} {r['travel']:+7.3f}  "
              f"{r['speed']:7.2f}  {r['speed'] * WORLD_SCALE:8.2f}   {r['slide'] * 1000:5.1f} mm")

    for key, blob in files.items():
        if "/animationoffsets/" not in key or not Path(key).stem.isdigit():
            continue
        table = offsets.parse(blob)
        records, changed = [], False
        for rec in table["records"]:
            rel = rec["path"].lower().replace("\\", "/")
            name = rel.rsplit("/", 1)[-1]
            if "meshes/" + rel + ".af" in changes:
                records.append(offsets.clip_record(rig, folder / (name + ".af"),
                                                   (folder / (name + ".afx")).read_bytes().decode("utf-8"), rec["path"]))
                changed = True
            else:
                records.append(rec["raw"])
        if changed:
            changes[key] = offsets.write(table["graph"], table["tags"], records)

    by_clip = {r["clip"]: r["speed"] * WORLD_SCALE for r in rows}
    speeds = tuple(round(by_clip[c], 3) for c in ("walkforward", "jogforward", "runforward", "sprint"))
    plugin, notes = patch_movt(plugin_source.read_bytes(), speeds)
    print("movement type speeds (world m/s) walk/jog/run/sprint:", speeds, "|", "; ".join(notes) or "NOT PATCHED")

    files.update(changes)
    data = STAGE / "Data"
    out = data / arc.name
    out.parent.mkdir(parents=True, exist_ok=True)
    ba.write(list(files.items()), out)
    assert dict(ba.read(out)) == files
    (data / PLUGIN).write_bytes(plugin)
    for key, blob in changes.items():
        p = data / key
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(blob)
    print(f"staged {len(changes)} archive members + {PLUGIN} in {data}")

    if args.install:
        backup = STAGE / "before"
        for name in (arc.name, PLUGIN):
            live, keep = MOD / name, backup / name
            keep.parent.mkdir(parents=True, exist_ok=True)
            if not keep.exists():
                shutil.copy2(live, keep)
            tmp = live.with_suffix(live.suffix + ".installing")
            shutil.copy2(data / name, tmp)
            tmp.replace(live)
        # Loose copies of archive members in the mod folder would shadow nothing useful; refresh the ones that exist.
        for key, blob in changes.items():
            live = MOD / key
            if live.exists():
                keep = backup / key
                keep.parent.mkdir(parents=True, exist_ok=True)
                if not keep.exists():
                    shutil.copy2(live, keep)
                live.write_bytes(blob)
        print(f"installed into {MOD} (previous files in {backup})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
