"""Dump Houdini PCCC BETH/STRT layout from vanilla PNDTs.

Identity strings (HDAComponentIdx / HDAFilePath / AssetName) plus PSI_PRESET
opvalues in PresetData. ParametersA is empty on measured vanilla blobs.
Overlay landings retarget planet_name, biomecount, rock_* , and ocean/surface
presets that exist on the Linnaeus compact donor.

  python dump_pccc.py
"""
from __future__ import annotations

import struct
import sys
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from index import load_index, read_record  # noqa: E402
from sfform import parse_houdini_pccc  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
MASTER = ROOT / "Data" / "Starfield.esm"
OUR = ROOT / "Data" / "ArcaneConduit.esm"

WANT = (
    "LinnaeusIV-bPlanetData",
    "JemisonPlanetData",
    "KreetPlanetData",
    "VecteraPlanetData",
)


def chunks(blob: bytes) -> list[tuple[str, bytes]]:
    if blob[:4] != b"BETH":
        return []
    _size, _ver, _count = struct.unpack_from("<III", blob, 4)
    out = []
    pos = 16
    while pos + 8 <= len(blob):
        sig = blob[pos : pos + 4].decode("latin1")
        size = struct.unpack_from("<I", blob, pos + 4)[0]
        data = blob[pos + 8 : pos + 8 + size]
        out.append((sig, data))
        pos += 8 + size
        if pos < len(blob) and blob[pos : pos + 2] == b"\xff\xff":
            break
    leftover = len(blob) - pos
    if leftover:
        out.append(("TAIL", blob[pos:]))
    return out


def strt_strings(data: bytes) -> list[str]:
    return [s.decode("utf-8", "replace") for s in data.split(b"\x00") if s]


def strt_map(data: bytes) -> list[tuple[int, str]]:
    out: list[tuple[int, str]] = []
    off = 0
    while off < len(data):
        z = data.find(b"\x00", off)
        if z < 0:
            break
        if z > off:
            out.append((off, data[off:z].decode("utf-8", "replace")))
        off = z + 1
    return out


def lookup(table: list[tuple[int, str]], off: int) -> str:
    if off < 0:
        return f"type:{off & 0xFFFFFFFF:08X}"
    for start, name in table:
        if start == off:
            return name
    return f"off:{off}"


def parse_clas(data: bytes, table: list[tuple[int, str]]) -> None:
    name, form, flags = struct.unpack_from("<iiH", data, 0)
    print(
        f"  class {lookup(table, name)!r} form={lookup(table, form)!r} "
        f"flags={flags:04X}"
    )
    pos = 10
    if pos % 4:
        pos += 2
    while pos + 12 <= len(data):
        fname, ftype, foff, fsize = struct.unpack_from("<iiHH", data, pos)
        print(
            f"    {lookup(table, fname)!r:22} type={lookup(table, ftype)!r:22} "
            f"off={foff} size={fsize}"
        )
        pos += 12
    if pos < len(data):
        print(f"    leftover {data[pos:].hex()}")


def dump_one(label: str, blob: bytes) -> None:
    print(f"\n=== {label}  PCCC {len(blob)}  head={blob[:16].hex()} ===")
    if blob[:4] != b"BETH":
        print("  not BETH")
        ascii_hits = []
        buf = b""
        for b in blob + b"\x00":
            if 32 <= b < 127:
                buf += bytes([b])
            else:
                if len(buf) >= 4:
                    ascii_hits.append(buf.decode("ascii"))
                buf = b""
        print("  ascii:", ascii_hits[:40])
        return
    hdr = struct.unpack_from("<III", blob, 4)
    print(f"  BETH size={hdr[0]} ver={hdr[1]} chunks={hdr[2]}")
    table: list[tuple[int, str]] = []
    lists: list[bytes] = []
    for sig, data in chunks(blob):
        if sig == "STRT":
            table = strt_map(data)
            print(f"  STRT [{len(data)}] n={len(table)}")
            for off, s in table:
                print(f"    +{off:3} {s!r}")
        elif sig == "TYPE":
            n = struct.unpack_from("<I", data, 0)[0] if len(data) >= 4 else None
            print(f"  TYPE [{len(data)}] class_count={n}")
        elif sig == "CLAS":
            parse_clas(data, table)
        elif sig == "OBJT":
            print(f"  OBJT [{len(data)}] {data.hex()} ascii={data!r}")
        elif sig == "LIST":
            lists.append(data)
            print(f"  LIST [{len(data)}] head={data[:48]!r}")
        else:
            print(f"  {sig} [{len(data)}] head={data[:24].hex()}")
    if lists:
        body = lists[0]
        print(f"  LIST0 u32s={struct.unpack_from('<II', body, 0)} u16={struct.unpack_from('<H', body, 8)[0]}")
        nlen = struct.unpack_from("<H", body, 8)[0]
        path = body[10 : 10 + nlen]
        print(f"  HDAFilePath [{nlen}] {path!r}")
        pos = 10 + nlen
        if pos + 2 <= len(body):
            n2 = struct.unpack_from("<H", body, pos)[0]
            name = body[pos + 2 : pos + 2 + n2]
            print(f"  AssetName [{n2}] {name!r} next={pos+2+n2}")


def main() -> int:
    idx = load_index(MASTER)
    by_edid = {e.edid: e for e in idx if e.edid}
    for edid in WANT:
        e = by_edid.get(edid)
        if e is None:
            print(f"missing {edid}")
            continue
        rec = read_record(MASTER, e)
        pccc = next((s.data for s in rec.subs if s.tag == b"PCCC"), None)
        if pccc is None:
            print(f"{edid} no PCCC")
            continue
        dump_one(edid, pccc)

    sizes: Counter = Counter()
    strt_first: Counter = Counter()
    n = 0
    for e in idx:
        if e.sig != "PNDT":
            continue
        rec = read_record(MASTER, e)
        pccc = next((s.data for s in rec.subs if s.tag == b"PCCC"), None)
        if not pccc:
            continue
        n += 1
        sizes[len(pccc)] += 1
        if pccc[:4] == b"BETH":
            ch = chunks(pccc)
            strt = next((d for s, d in ch if s == "STRT"), b"")
            ss = tuple(strt_strings(strt)[:8])
            strt_first[ss] += 1
    print(f"\n=== PNDT with PCCC: {n} ===")
    print("sizes (top):")
    for k, v in sizes.most_common(12):
        print(f"  {k} x{v}")
    print("STRT prefixes (top):")
    for k, v in strt_first.most_common(8):
        print(f"  {k} x{v}")

    if OUR.is_file():
        oidx = load_index(OUR)
        veil = next(e for e in oidx if e.edid == "Arc_Pndt_VeilNursery")
        rec = read_record(OUR, veil)
        pccc = next(s.data for s in rec.subs if s.tag == b"PCCC")
        dump_one("Arc_Pndt_VeilNursery", pccc)
        lin = by_edid["LinnaeusIV-bPlanetData"]
        lrec = read_record(MASTER, lin)
        lp = next(s.data for s in lrec.subs if s.tag == b"PCCC")
        print(f"\nVeil PCCC identical to LinnaeusIV-b: {pccc == lp}")
        veil_info = parse_houdini_pccc(pccc)
        print(
            f"Veil preset planet_name={veil_info['planet_name']!r} "
            f"biomecount={veil_info['biomecount']} "
            f"terrain={veil_info['terrain_name']} "
            f"ocean={veil_info['preset_gp_ocean']} "
            f"has_ocean={veil_info['has_ocean']} "
            f"sea={veil_info['sea_level']} "
            f"surface={veil_info['preset_gp_surface']}"
        )
        idxs, paths, assets, names = [], [], [], []
        vanilla = 0
        linnaeus_name = 0
        for e in oidx:
            if e.sig != "PNDT" or not (e.edid or "").startswith("Arc_Pndt_"):
                continue
            rec = read_record(OUR, e)
            blob = next((s.data for s in rec.subs if s.tag == b"PCCC"), b"")
            if not blob:
                continue
            info = parse_houdini_pccc(blob)
            idxs.append(info["component_idx"])
            paths.append(info["hda_path"])
            assets.append(info["asset_name"])
            names.append(info["planet_name"])
            if info["component_idx"] == "PlanetData" or "Genesis_Planet" in info["asset_name"]:
                vanilla += 1
            if "Linnaeus" in info["planet_name"]:
                linnaeus_name += 1
            print(
                f"  {e.edid}  name={info['planet_name']!r} "
                f"biomes={info['biomecount']} rock={info['terrain_name']} "
                f"ocean={info['preset_gp_ocean']} has={info['has_ocean']} "
                f"surf={info['preset_gp_surface']} "
                f"biome1={info['preset_gp_biome1'] or '-'} "
                f"parms={len(info.get('preset') or {})} "
                f"ero={info['preset'].get('terrain_erosion_type', '')} "
                f"res={info['preset'].get('resolution', '')}"
            )
        print(
            f"Arc PNDT {len(idxs)}  unique idx={len(set(idxs))} "
            f"hda={len(set(paths))} asset={len(set(assets))} "
            f"names={len(set(names))} vanilla_names={vanilla} "
            f"linnaeus_name={linnaeus_name}"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
