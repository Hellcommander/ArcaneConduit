"""Merge ChatGPT's animated Packed Robo-Kitten preview into a packed kitten set (Claude, 2026-12-10).

ChatGPT built it (RoboKitten-Dock-and-Packed-Sleep.zip, its sleepmodels.py): an open travel shell with the
skinned kitten body inside, posed in the nap; the ALCH record carries a BGSAnimationGraph_Component (vanilla
SimpleIdleLoop01.agx, the kitten rig, clip folder Actors\\RoboKitten\\PackedSleep\\Animations = frames 65-305
of the nap, looped), the way the vanilla powered desk fan is set up. That zip sits on an older dock, so only
the packed-kitten parts are taken:

    archive   props/packedkitten.nif + its meshes, packedsleep/animations/idle.af(x), the two animation data
              pairs for the idle graph, the offset registry lines, the two PackedKitten materials
    loose     the same meshes and materials, textures PackedKitten/* and Props/Flat_normal.dds
    plugin    the Arc_Alch_PackedKitten record as ChatGPT built it (model, bounds, graph component)

    python ArcaneConduit/tools/kitten_packed_merge.py --base Build/RoboKitten-Dock --donor <unzipped>/Mod --root Build/RoboKitten-Packed
"""
from __future__ import annotations

import argparse
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p / "sfpaths.py").is_file())
sys.path[:0] = [str(HERE), str(ROOT / "SFMAG" / "tools"), str(ROOT)]
import sfpaths  # noqa: E402

ARCHIVE = "arcaneconduit_robokitten - main.ba2"
PLUGIN = "arcaneconduit_robokitten.esm"
EDID = b"Arc_Alch_PackedKitten\0"
NIF = "meshes/actors/robokitten/props/packedkitten.nif"
REGISTRY = "meshes/animtextdata/animationoffsets/persistantsubgraphinfoandoffsetdata.txt"
TAKE = ("meshes/actors/robokitten/packedsleep/", "materials/actors/robokitten/packedkitten")
LOOSE = ("materials/actors/robokitten/packedkitten", "textures/robokitten/packedkitten/", "textures/robokitten/props/")


def tree(folder: Path) -> dict[str, Path]:
    return {p.relative_to(folder).as_posix().lower(): p for p in folder.rglob("*") if p.is_file()}


def place(mod: Path, rel: str) -> Path:
    at = mod
    for part in Path(rel).parts:
        match = next((c for c in at.iterdir() if c.name.lower() == part.lower()), None) if at.is_dir() else None
        at = match if match is not None else at / part
    return at


def rescale(mine: dict, theirs: dict, meshes: list[str], scale: float, work: Path, skip_clip: bool = False) -> list[str]:
    """The donor's packed kitten was built for another body size. The model carries its own bone nodes, the
    skinned body and the shell; the idle clip holds bone translations. Shrink all of them by `scale`, the way
    kitten_size.py sizes the kitten itself, so they match the set's (already sized) skeleton.rig."""
    import struct

    import kitten_gaits as gaits
    import kitten_quadc as qc
    import kitten_size as size
    import nif_collision as nc

    held, size.S = size.S, scale
    try:
        nif = nc.NifFile(mine[NIF])
        for i, (kind, body) in enumerate(list(nif.blocks)):
            if kind == "NiNode":
                node = nc.Node.parse(body)
                mid = bytearray(node.middle)
                struct.pack_into("<3f", mid, 8, *(v * scale for v in struct.unpack_from("<3f", mid, 8)))
                node.middle = bytes(mid)
                nif.blocks[i] = (kind, node.encode())
        mine[NIF] = size.scale_body_nif(nif.encode())[0]
        done = [NIF]
        for key in meshes:
            mine[key] = size.scale_mesh(theirs[key])[0]
            done.append(key)
    finally:
        size.S = held
    rig_key = "meshes/actors/robokitten/characterassets/skeleton.rig"
    clip_key = TAKE[0] + "animations/idle.af"
    if work.exists():
        shutil.rmtree(work)
    work.mkdir(parents=True)
    old_rig, new_rig, clip = work / "old.rig", work / "skeleton.rig", work / "idle.af"
    old_rig.write_bytes(theirs[rig_key])
    new_rig.write_bytes(mine[rig_key])
    clip.write_bytes(theirs[clip_key])
    if skip_clip:
        print(f"packed size  x {scale:g}: model nodes, skin, {len(meshes)} meshes; idle clip left as the donor's (--skip-clip)")
        return done
    api = qc._api()
    # The donor's clip is keyed on the donor's skeleton. A set with another bone list (a new body without the
    # eyelid bones, say) cannot take it: the writer then raises, or writes tracks on the wrong bones. Keep the
    # donor's clip unscaled in that case and say so: the packed kitten then needs rebuilding for the new body.
    try:
        title, tracks, last = gaits.read_clip(api, old_rig, clip)
        for _name, _index, channels in tracks:
            if "Translation" in channels:
                channels["Translation"] = [(fr, tuple(float(v) * scale for v in val)) for fr, val in channels["Translation"]]
        gaits.write_clip(api, new_rig, clip, title, tracks, last)
        mine[clip_key] = clip.read_bytes()
        done.append(clip_key)
        print(f"packed size  x {scale:g}: model nodes, skin, {len(meshes)} meshes, idle clip ({last} frames)")
    except Exception as exc:                                   # noqa: BLE001 (the animation DLL raises OSError)
        print(f"packed size  x {scale:g}: model nodes, skin, {len(meshes)} meshes; IDLE CLIP NOT RESIZED "
              f"({type(exc).__name__}: the set's skeleton does not match the donor's): rebuild the packed kitten for this body")
    return done


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--base", type=Path, required=True)
    ap.add_argument("--donor", type=Path, required=True, help="the Mod folder of ChatGPT's packed-sleep build")
    ap.add_argument("--root", type=Path, default=sfpaths.GAME_ROOT / "Build" / "RoboKitten-Packed")
    ap.add_argument("--scale", type=float, default=1.0,
                    help="shrink the donor's packed kitten by this (donor body size -> the set's body size), e.g. 0.357")
    ap.add_argument("--skip-clip", action="store_true",
                    help="with --scale: leave the donor's idle clip as it is (a set whose skeleton differs from the "
                         "donor's: the animation writer hangs or raises on it, 2026-12-11)")
    args = ap.parse_args()
    import ba2_pack
    import patch_record as pr

    base, donor, mod = args.base.resolve() / "Mod", args.donor.resolve(), args.root.resolve() / "Mod"
    if mod.exists():
        shutil.rmtree(mod)
    shutil.copytree(base, mod)
    have, give = tree(mod), tree(donor)

    def bank(path: Path) -> dict[str, bytes]:
        return {k.lower().replace("\\", "/"): v for k, v in ba2_pack.read(path)}

    mine, theirs = bank(have[ARCHIVE]), bank(give[ARCHIVE])
    nif = theirs[NIF]
    meshes = ["geometries/" + m.decode().replace("\\", "/") + ".mesh" for m in set(re.findall(rb"[0-9a-f]{20}\\[0-9a-f]{20}", nif))]
    added = []
    for key in [NIF, *meshes, *(k for k in theirs if k.startswith(TAKE))]:
        if key in mine and key != NIF:
            if mine[key] != theirs[key]:
                print(f"kept the set's own {key} (differs from the donor)")
            continue
        mine[key] = theirs[key]
        added.append(key)
    if args.scale != 1.0:
        added += rescale(mine, theirs, meshes, args.scale, args.root.resolve() / "packed_scale_work", args.skip_clip)
    # Animation data for the idle graph: every data pair the donor has and the set lacks, plus the registry lines.
    for key in theirs:
        if key.startswith(("meshes/animtextdata/animationfiledata/", "meshes/animtextdata/animationoffsets/")) and key not in mine:
            mine[key] = theirs[key]
            added.append(key)
    lines = set(mine[REGISTRY].decode().split()) | set(theirs[REGISTRY].decode().split())
    mine[REGISTRY] = ("\n".join(sorted(lines, key=lambda s: int(s[:-4]))) + "\n").encode()
    ba2_pack.write(list(mine.items()), have[ARCHIVE])
    problems = ba2_pack.check(have[ARCHIVE])
    print(f"archive      + {len(added)} members ({len(mine)} in all)" + (f"; CHECK {problems}" if problems else ""))
    reg = place(mod, REGISTRY)
    if reg.is_file():
        reg.write_bytes(mine[REGISTRY])                    # the loose copy must match the archive

    loose = 0
    for rel, src in give.items():
        if rel.startswith(LOOSE) or rel in meshes:
            dest = place(mod, rel)
            if dest.is_file() and dest.read_bytes() != src.read_bytes() and rel in meshes and args.scale == 1.0:
                continue
            dest.parent.mkdir(parents=True, exist_ok=True)
            if rel in meshes and args.scale != 1.0:
                dest.write_bytes(mine[rel])
            else:
                shutil.copyfile(src, dest)
            loose += 1
    print(f"loose        {loose} files (materials, textures, meshes)")

    tex_arc = next(p for p in mod.iterdir() if p.name.lower().endswith("- textures.ba2"))
    tex_arc.unlink()
    tex_dir = next(p for p in mod.iterdir() if p.is_dir() and p.name.lower() == "textures")
    subprocess.run([str(sfpaths.GAME_ROOT / "Tools" / "Archive2" / "Archive2.exe"), str(tex_dir), f"-c={tex_arc}", f"-r={mod}",
                    "-f=DDS"], capture_output=True, text=True, check=False)
    if not tex_arc.is_file():
        print("texture archive not written", file=sys.stderr)
        return 1
    print(f"textures ba2 {tex_arc.stat().st_size / 1e6:.1f} MB")

    record = {}

    def without_graph(body: bytes) -> bytes:
        # The plugin builder leaves the graph component out unless KITTEN_PACKED_ANIMATED=1 (PluginForge's gate
        # refuses it: no ALCH of the game or of an installed mod carries one). The donor record has it, so drop
        # the BFCB "BGSAnimationGraph_Component" .. BFCE run here by the same rule (2026-12-11).
        if os.environ.get("KITTEN_PACKED_ANIMATED") == "1":
            return body
        out, at, skip = bytearray(), 0, False
        while at + 6 <= len(body):
            tag = body[at:at + 4]
            size = int.from_bytes(body[at + 4:at + 6], "little")
            sub = body[at:at + 6 + size]
            if tag == b"BFCB" and body[at + 6:at + 6 + size].startswith(b"BGSAnimationGraph_Component"):
                skip = True
            if not skip:
                out += sub
            elif tag == b"BFCE":
                skip = False
            at += 6 + size
        return bytes(out + body[at:])

    def grab(sig: bytes, form_id: int, body: bytes):
        if sig == b"ALCH" and EDID in body:
            record[form_id] = without_graph(body)
        return None

    pr.rewrite(give[PLUGIN].read_bytes(), grab)
    if len(record) != 1:
        print("the donor plugin has no packed-kitten record", file=sys.stderr)
        return 1

    def swap(sig: bytes, form_id: int, body: bytes):
        if sig == b"ALCH" and EDID in body and form_id in record:
            return record[form_id], ["packed kitten: model, bounds" + (", idle graph component" if os.environ.get("KITTEN_PACKED_ANIMATED") == "1" else " (graph component left out)")]
        return None

    plugin = have[PLUGIN]
    data, changed = pr.rewrite(plugin.read_bytes(), swap)
    if len(changed) != 1:
        print("the set's plugin has no matching packed-kitten record (form id differs?)", file=sys.stderr)
        return 1
    plugin.write_bytes(data)
    import sfplugin

    notes = sfplugin.validate_plugin(plugin)
    print(f"plugin       {changed[0][1][0]}; validate: {'ok' if all(s.startswith('[walked') for s in notes) else notes}")
    files = [p for p in mod.rglob("*") if p.is_file()]
    print(f"set          {len(files)} files, {sum(p.stat().st_size for p in files) / 1e6:.1f} MB -> {mod}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
