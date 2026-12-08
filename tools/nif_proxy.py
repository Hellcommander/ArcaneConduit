"""Stop the exporter's collision proxy from being drawn.

Every model exported through the Geometry Bridge route carries two
BSGeometry blocks: "geometry_0" (the model) and "collision_geometry_0", a
coarse stand-in (a hull: 4,245 triangles against 16,000; normals 55 degrees
off their faces, one face in six wound backwards). The stand-in has the same
flags as the model (0xE, visible), its own shader property and the model's
material, so the game draws it through and around the model: the "crumpled
foil" look of the ship yard (modbot run worlds_tour_20261205-001801). 1,027
models under Meshes\\ArcaneConduit and 96 bombs had it; the creature bodies
never did. Real collision, where a model has any, is the bhkPhysicsSystem
blocks nif_collision.py adds; nothing reads the stand-in at run time.

hide_proxy() takes the stand-in out of the scene two ways: its reference in
the parent NiNode's child list becomes "none", and its own flags get the
hidden bit. The block stays in the file, so no block index moves.

The packers call this on the copy they pack (anim_textdata.py,
XEditAssist/tools/pack_bomb_archives.py); the loose files in Data stay as
exported.

    python nif_proxy.py --plan            # count models with a drawn stand-in
"""
from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(next(p for p in HERE.parents if (p / "sfpaths.py").is_file())))
import sfpaths  # noqa: E402

sys.path.insert(0, str(HERE))
from material_links import Nif  # noqa: E402

PREFIX = "collision_geometry"
HIDDEN = 0x1
NONE = 0xFFFFFFFF
TRANSFORM = 12 + 36 + 4        # translation, rotation matrix, scale


def _av_header(body: bytes) -> tuple[int, int]:
    """(name string index, offset of the flags field) of a NiAVObject block."""
    (name, extras) = struct.unpack_from("<iI", body, 0)
    return name, 8 + 4 * extras + 4            # name, extra-data refs, controller ref


def hide_proxy(data: bytes) -> tuple[bytes, int]:
    """(model, number of stand-ins taken out of the scene). Unchanged data when there is none."""
    nif = Nif(data)
    if not any(s.startswith(PREFIX) for s in nif.strings):
        return data, 0
    starts, o = [], nif.blocks_at
    for size in nif.sizes:
        starts.append(o)
        o += size
    out = bytearray(data)
    proxies: set[int] = set()
    for i, (ti, size) in enumerate(zip(nif.type_index, nif.sizes)):
        if nif.types[ti] != "BSGeometry":
            continue
        body = data[starts[i]:starts[i] + size]
        name, flags_at = _av_header(body)
        if 0 <= name < len(nif.strings) and nif.strings[name].startswith(PREFIX):
            (flags,) = struct.unpack_from("<I", body, flags_at)
            struct.pack_into("<I", out, starts[i] + flags_at, flags | HIDDEN)
            proxies.add(i)
    if not proxies:
        return data, 0
    for i, (ti, size) in enumerate(zip(nif.type_index, nif.sizes)):
        if nif.types[ti] != "NiNode":
            continue
        body = data[starts[i]:starts[i] + size]
        _name, flags_at = _av_header(body)
        at = flags_at + 4 + TRANSFORM + 4          # flags, transform, collision ref
        if at + 4 > size:
            continue
        (children,) = struct.unpack_from("<I", body, at)
        if at + 4 + 4 * children > size:
            continue                               # not the layout this was written for: leave the node alone
        for k in range(children):
            (ref,) = struct.unpack_from("<I", body, at + 4 + 4 * k)
            if ref in proxies:
                struct.pack_into("<I", out, starts[i] + at + 4 + 4 * k, NONE)
    return bytes(out), len(proxies)


def drawn_proxies(data: bytes) -> int:
    """Stand-ins that are still in the scene: listed as a child and not hidden."""
    nif = Nif(data)
    starts, o = [], nif.blocks_at
    for size in nif.sizes:
        starts.append(o)
        o += size
    count = 0
    for i, (ti, size) in enumerate(zip(nif.type_index, nif.sizes)):
        if nif.types[ti] != "BSGeometry":
            continue
        body = data[starts[i]:starts[i] + size]
        name, flags_at = _av_header(body)
        if 0 <= name < len(nif.strings) and nif.strings[name].startswith(PREFIX):
            count += not struct.unpack_from("<I", body, flags_at)[0] & HIDDEN
    return count


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--plan", action="store_true", help="count loose models with a drawn stand-in; write nothing")
    args = ap.parse_args(argv)
    if not args.plan:
        ap.error("pick --plan (the packers apply the fix)")
    for root in ("ArcaneConduit", "MadScience", "SFMAG", "Actors"):
        folder = sfpaths.DATA / "Meshes" / root
        files = sorted(folder.rglob("*.nif")) if folder.is_dir() else []
        with_proxy = fixed = 0
        for f in files:
            data = f.read_bytes()
            try:
                n = drawn_proxies(data)
            except (struct.error, ValueError, IndexError):
                continue
            if n:
                with_proxy += 1
                fixed += drawn_proxies(hide_proxy(data)[0]) == 0
        print(f"Meshes\\{root}: {len(files)} model(s), {with_proxy} with a drawn stand-in, {fixed} of them fixable")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
