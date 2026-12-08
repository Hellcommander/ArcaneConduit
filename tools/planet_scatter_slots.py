"""Give a planet biome placement slots for its own props, in place in ArcaneConduit.esm.

A biome's ground scatter is its placement run: tiers (FNAM mask name, BNAM,
GNAM x N, DNAM). Each GNAM is 84 bytes: a PKIN/LVLP FormID + 20 floats
(f[14] density, f[15] enabled). The runtime keeps one array per mask, sized
from the record; the DLL can rewrite a slot but cannot add one.

The planets' own props live in the companion small master
ArcaneConduit_Planets.esm (build_planet_props_plugin.py), which this plugin
cannot name. So this tool writes disabled placeholder slots (vanilla rock
PKIN, enabled 0, density 0: nothing spawns if the bind fails), one per
planned prop and tier, and the DLL fills them from PlanetScatter.json at data
load. The biome's old run (3 vanilla rock pack-ins) is replaced: the user
does not want base-game scatter on these worlds.

    python planet_scatter_slots.py --plan
    python planet_scatter_slots.py --stage
"""
from __future__ import annotations

import argparse
import struct
import sys
from collections import Counter
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(next(p for p in HERE.parents if (p / "sfpaths.py").is_file())))
import sfpaths  # noqa: E402
from build_planet_props_plugin import PLANET_BIOMES, ROLE_SLOT  # noqa: E402
from patch_record import _subs, rewrite  # noqa: E402
from planet_props import PLANETS  # noqa: E402

PLUGIN = "ArcaneConduit.esm"
PLACEHOLDER_PKIN = 0x0002B039  # vanilla rough rock pack-in, written disabled
PLACEMENT = {b"FNAM", b"BNAM", b"GNAM", b"DNAM"}
# DNAM per tier, from vanilla CanyonsLife09 (footprint / spacing floats).
TIER_DNAM = {
    "Talus": (1.0, 0.3, 0.25, 0.2),
    "FlatOuter": (0.2, 0.3, 0.25, 0.19),
    "FlatInner": (0.25, 0.18, 0.15, 0.11),
    "Base": (0.15, 0.15, 0.15, 0.11),
}
TIER_ORDER = ["Talus", "FlatOuter", "FlatInner", "Base"]


def _sub(tag: bytes, data: bytes) -> bytes:
    return tag + struct.pack("<H", len(data)) + data


def _placeholder() -> bytes:
    row = [0.0] * 20
    row[4] = 1.0
    row[12] = 1.0
    return struct.pack("<I20f", PLACEHOLDER_PKIN, *row)  # density 0, enabled 0


def wanted_slots() -> dict[str, Counter]:
    """biome EditorID -> {mask: slot count} from the planned props."""
    out: dict[str, Counter] = {}
    for stem, spec in PLANETS.items():
        for biome in PLANET_BIOMES.get(stem, []):
            c = out.setdefault(biome, Counter())
            for _key, _brief, _size, role, _tris in spec["props"]:
                c[ROLE_SLOT[role][0]] += 1
    return out


def placement_run(counts: Counter) -> bytes:
    out = []
    for tier in TIER_ORDER:
        n = counts.get(tier, 0)
        if not n:
            continue
        out.append(_sub(b"FNAM", tier.encode() + b"\0"))
        out.append(_sub(b"BNAM", struct.pack("<I", 1)))
        out += [_sub(b"GNAM", _placeholder()) for _ in range(n)]
        out.append(_sub(b"DNAM", struct.pack("<4f", *TIER_DNAM[tier])))
    return b"".join(out)


def edit_biome(body: bytes, counts: Counter) -> bytes | None:
    subs = _subs(body)
    start = next((i for i, (t, _s, _e) in enumerate(subs) if t == b"FNAM"), None)
    if start is None:
        raise ValueError("no placement run")
    end = start
    while end < len(subs) and subs[end][0] in PLACEMENT:
        end += 1
    run = placement_run(counts)
    old = body[subs[start][1]:subs[end - 1][2]]
    if old == run:
        return None
    return body[:subs[start][1]] + run + body[subs[end - 1][2]:]


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--plan", action="store_true")
    ap.add_argument("--stage", action="store_true")
    a = ap.parse_args(argv)
    want = wanted_slots()
    buf = (sfpaths.DATA / PLUGIN).read_bytes()

    def edit(sig, _fid, body):
        if sig != b"BIOM":
            return None
        ed = next((body[s + 6:e].split(b"\0", 1)[0].decode("latin1") for t, s, e in _subs(body) if t == b"EDID"), "")
        if ed not in want:
            return None
        new = edit_biome(body, want[ed])
        return (new, [", ".join(f"{k} x{v}" for k, v in want[ed].items())]) if new else None

    out, changed = rewrite(buf, edit)
    for ed, notes in changed:
        print(f"  {ed}: placeholder slots {notes[0]}")
    print(f"{len(changed)} biome(s) would change; {len(out) - len(buf):+d} bytes")
    if a.stage and changed:
        dest = sfpaths.STAGE / PLUGIN
        dest.write_bytes(out)
        from pforge_gate import finish  # noqa: PLC0415
        finish(dest)
        print(f"staged {dest}\ninstall: python tools/install_build.py --only {PLUGIN} --allow-factory-esm --apply")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
