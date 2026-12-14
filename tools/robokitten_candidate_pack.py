"""Turn the staged new-body Robo-Kitten (robokitten_candidate_assets.py) into an installable set.

Everything stays under Build/RoboKitten-Smooth; nothing is written to Data, Build/Data or the MO2 mod.

    1. animation data + archive   anim_textdata.py on the candidate stage -> Data/"ArcaneConduit_RoboKitten - Main.ba2"
                                  (AnimationFileData / Offsets / DynamicIdleData, graph tables, furniture sets,
                                  the offset registry as the union of the game's and the installed kitten's)
    2. gaits                      kitten_gaits.py on that archive -> Gaits/Data (strides, root travel, speeds)
    3. size                       kitten_size.py -> Size/Data (WORLD_SCALE baked into rig, skeleton, mesh, clips)
    4. mod layout                 Mod/: the archive, plugin, body mesh, materials and textures as the MO2 mod has them

The plugin is the installed one (read only): the candidate keeps every record, path and EditorID.

    python ArcaneConduit/tools/robokitten_candidate_pack.py [--skip-size]
"""
from __future__ import annotations

import argparse
import shutil
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p / "sfpaths.py").is_file())
sys.path[:0] = [str(HERE), str(ROOT / "SFMAG" / "tools"), str(ROOT)]
import sfpaths  # noqa: E402

ARCHIVE = "ArcaneConduit_RoboKitten - Main.ba2"


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--root", type=Path, default=sfpaths.GAME_ROOT / "Build" / "RoboKitten-Smooth")
    ap.add_argument("--skip-size", action="store_true", help="stop after the archive (no gait and size passes)")
    ap.add_argument("--scale", type=float, default=None,
                    help="body size to bake instead of kitten_gaits.WORLD_SCALE (1 = the kitten's own tiny size); "
                         "the set goes to Mod-x<scale> beside Mod")
    ap.add_argument("--slow-gears", action="store_true",
                    help="with a small --scale: keep the shared gait gears instead of the fast set for the small body")
    args = ap.parse_args(argv)
    root = args.root.resolve()
    stage = root / "Data"
    main_stage = (sfpaths.GAME_ROOT / "Build" / "Data").resolve()
    data = sfpaths.DATA.resolve()
    if root in (data, main_stage, main_stage.parent) or data in root.parents or main_stage in root.parents:
        print(f"refusing to work in {root}", file=sys.stderr)
        return 1
    if not (stage / "Meshes" / "Actors" / "RoboKitten" / "CharacterAssets" / "skeleton.rig").is_file():
        print(f"no candidate in {stage}: run robokitten_candidate_assets.py first", file=sys.stderr)
        return 1

    import kitten_gaits as gaits

    live = gaits.MOD                     # the repair mod: read only (old archive, for the offset registry)
    plugin = stage / gaits.PLUGIN
    # The plugin is the one in the main stage, Build/Data: other sessions add records there (2026-12-10: the stealth
    # skins, 15390 bytes; this tool used to take the repair mod's 13150-byte copy and would have put that back).
    # Order of preference: Build/Data, the game's Data, the repair mod.
    for source in (sfpaths.GAME_ROOT / "Build" / "Data" / gaits.PLUGIN, sfpaths.DATA / gaits.PLUGIN, live / gaits.PLUGIN):
        if source.is_file():
            shutil.copyfile(source, plugin)
            print(f"plugin       {source} ({source.stat().st_size} bytes)")
            break

    print("== animation data and archive")
    sfpaths.STAGE = stage
    import anim_textdata

    code = anim_textdata.main(["--stage", "--asset-data", str(stage), "--source", str(plugin), "--archive", ARCHIVE,
                               "--no-models", "--offset-archive", str(live / ARCHIVE)])
    if code:
        return code
    # The body mesh goes into the archive as well, as in the installed kitten (kitten_size.py scales it there).
    import ba2_pack
    import kitten_size as size

    entries = dict(ba2_pack.read(stage / ARCHIVE))
    if (stage / "Materials/Actors/RoboKitten/RoboKitten_Gear.mat").is_file():
        bodies = [v for k,v in entries.items() if Path(k).name.lower().startswith("robokitten_body") and k.lower().endswith(".nif")]
        if not bodies or any(any(f"RKG_{i:02}".encode() not in body for i in range(98)) for body in bodies):
            raise ValueError("Equipment geometry missing from kitten body. Rebuild candidate assets from the fitted job.")
    added = []
    for name in [k for k in entries if "/mesh/" in k.lower().replace("\\", "/") and k.lower().endswith(".nif")]:
        for mesh_key in size.body_mesh_keys(entries[name]):   # every model's own meshes, distance LODs included
            if mesh_key in entries:
                continue
            loose = stage / mesh_key
            if not loose.is_file():
                print(f"{name} names {mesh_key}, which is not staged", file=sys.stderr)
                return 1
            entries[mesh_key] = loose.read_bytes()
            added.append(mesh_key)
    ba2_pack.write(list(entries.items()), stage / ARCHIVE)
    assert dict(ba2_pack.read(stage / ARCHIVE)) == entries
    print(f"archive      + {', '.join(added)} ({len(entries)} files)")
    if args.skip_size:
        return 0

    print("== gaits and body size")
    gaits.MOD = stage                    # both tools read "<MOD>/*Main.ba2" and the plugin beside it
    # The big body (WORLD_SCALE 2.8) was only ever to see the kitten better while it is being fixed (user,
    # 2026-12-10: 'it is a tiny cat after all'; the actor scale of 2.8 before it is what caused the sliding).
    # --scale builds the same set at another size without touching the shared tools: both read the size from
    # module globals, and the movement speeds are mapped from what the plugin holds now.
    tag = ""
    if args.scale is not None and abs(args.scale - gaits.WORLD_SCALE) > 1e-6:
        import struct as _struct

        import patch_record as _pr

        held: list[float] = []

        def _speeds(sig, _fid, body):
            if sig == b"MOVT" and not held:
                for t, s, e in _pr._subs(body):
                    if t == b"SPED":
                        held.extend(_struct.unpack_from("<4f", body, s + 10))   # walk, jog, run, sprint
            return None

        _pr.rewrite(plugin.read_bytes(), _speeds)
        if len(held) != 4 or min(held) <= 0.0:
            print(f"movement speeds not found in the plugin ({held})", file=sys.stderr)
            return 1
        gaits.OLD_SPEEDS = tuple(round(v, 3) for v in held)
        gaits.WORLD_SCALE = args.scale
        size.S = args.scale
        tag = f"-x{args.scale:g}"
        print(f"body size x {args.scale:g} (plugin speeds now {gaits.OLD_SPEEDS})")
        if args.scale < 1.5 and not args.slow_gears:
            # At its true size the shared gears give 0.28 / 0.79 / 1.85 / 2.78 m/s: it could not follow a
            # walking player on its legs (user, 2026-12-10: 'you could just make it be able to move faster').
            # A tiny cat moves by quick strides and long bounds, so: faster cadence and far less time on the
            # ground (the same full paw sweep, just under the leg's reach). Player for comparison: walk 1.09,
            # run 5.5, sprint 7.7 m/s.
            gaits.GEARS.update({
                "walk":   dict(last=12, sweep=0.095, duty=0.50, lift=1.0),   # 2.5 strides a second
                "jog":    dict(last=8,  sweep=0.100, duty=0.28, lift=1.2),   # keeps up with a walking player
                "run":    dict(last=7,  sweep=0.100, duty=0.12, lift=1.3),   # bounding
                "sprint": dict(last=6,  sweep=0.100, duty=0.07, lift=1.4),   # five long bounds a second
            })
            print("gears        fast set for the small body")
    gaits.STAGE = root / f"Gaits{tag}"   # no "before" folder here: the archive just built is the source
    size.STAGE = root / f"Size{tag}"
    # kitten_size.py insists on changing the NPC height (it starts from the pre-gait plugin). The installed
    # plugin already has height 1.0, so there is nothing to change: accept that, but only after reading it.
    patch_npc = size.patch_npc

    def npc_height(buf: bytes):
        new, notes = patch_npc(buf)
        if notes:
            return new, notes
        import struct

        import patch_record
        heights = []

        def look(sig, _fid, body):
            if sig == b"NPC_":
                subs = patch_record._subs(body)
                if any(t == b"EDID" and body[s + 6:e].split(b"\0", 1)[0] == size.NPC_EDID.encode() for t, s, e in subs):
                    heights.extend(struct.unpack_from("<f", body, s + 6)[0] for t, s, e in subs
                                   if t in (b"NAM6", b"NAM4") and e - s == 10)
            return None

        patch_record.rewrite(buf, look)
        if not heights or any(abs(h - 1.0) > 1e-6 for h in heights):
            raise SystemExit(f"{size.NPC_EDID}: heights {heights} are not 1.0 and were not patched")
        return new, [f"{size.NPC_EDID}: height already 1.00 in the installed plugin"]

    size.patch_npc = npc_height
    code = size.main([])
    if code:
        return code

    # The set as the MO2 mod folder holds it.
    mod = root / f"Mod{tag}"
    if mod.exists():
        shutil.rmtree(mod)
    shutil.copytree(size.STAGE / "Data", mod)
    for top in ("Materials", "Textures"):
        if (stage / top).is_dir():
            shutil.copytree(stage / top, mod / top)
    # Textures also go in their own archive, as in the installed mod (kitten_native_surface.py's command).
    import subprocess

    tex_arc = mod / "ArcaneConduit_RoboKitten - Textures.ba2"
    done = subprocess.run([str(sfpaths.GAME_ROOT / "Tools" / "Archive2" / "Archive2.exe"), str(mod / "Textures"),
                           f"-c={tex_arc}", f"-r={mod}", "-f=DDS"], capture_output=True, text=True, check=False)
    if not tex_arc.is_file():
        print(f"texture archive not written ({done.returncode}): {done.stdout}{done.stderr}", file=sys.stderr)
        return 1
    # The installed mod also carries loose copies of some archive members; a loose copy that differs from the
    # archive is a known fault there, so the same paths get this build's copies.
    packed = {k.lower().replace("\\", "/"): v for k, v in ba2_pack.read(mod / ARCHIVE)}
    loose = 0
    for path in live.rglob("*"):
        rel = path.relative_to(live).as_posix()
        blob = packed.get(rel.lower())
        if path.is_file() and blob is not None and not rel.lower().startswith("geometries/"):
            dest = mod / rel
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(blob)
            loose += 1
    print(f"textures     {tex_arc.name} ({tex_arc.stat().st_size / 1e6:.1f} MB); {loose} loose copies of archive members")
    files = [p for p in mod.rglob("*") if p.is_file()]
    print(f"mod layout{len(files)} files, {sum(p.stat().st_size for p in files) / 1e6:.1f} MB -> {mod}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
