"""Cut planets out of the installed ArcaneConduit.esm, in place.

The ESM is CK-maintained and is never regenerated. This removes whole records
and groups and rewrites only the enclosing group sizes and the TES4 record
count; every surviving record keeps its bytes. The result is staged to
Build/Data (install with tools/install_build.py) and a journal is written
next to it.

    python trim_planets.py --plan                 # what would go, nothing written
    python trim_planets.py --stage                # write Build/Data/ArcaneConduit.esm
    python trim_planets.py --stage --stems A,B    # another set than rift_levels.json

Per planet stem (e.g. "Clockwork") these go: Arc_Pndt_<stem>, its landing
WRLD with every cell and placed ref, and the LCTN / BIOM / SFBK / SFTR that
carry the stem in their EditorID. The cut is refused if any surviving record
still points at a removed FormID.

The default stem list is the "levels" of rift_levels.json: worlds that left
the star map to become Infinite Rift levels.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import struct
import sys
import zlib
from collections import Counter
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(next(p for p in HERE.parents if (p / "sfpaths.py").is_file())))
import sfpaths  # noqa: E402

PLUGIN = "ArcaneConduit.esm"
STEM_SIGS = {b"PNDT", b"WRLD", b"LCTN", b"BIOM", b"SFBK", b"SFTR", b"CELL", b"REFR", b"ACHR"}
COMPRESSED = 0x40000


def _body(buf: bytes, off: int) -> bytes:
    size, flags = struct.unpack_from("<II", buf, off + 4)
    raw = buf[off + 24: off + 24 + size]
    return zlib.decompress(raw[4:]) if flags & COMPRESSED else raw


def _subs(body: bytes):
    i = big = 0
    while i + 6 <= len(body):
        tag = body[i:i + 4]
        n = struct.unpack_from("<H", body, i + 4)[0]
        if big:
            n, big = big, 0
        if tag == b"XXXX":
            big = struct.unpack_from("<I", body, i + 6)[0]
        else:
            yield tag, body[i + 6:i + 6 + n]
        i += 6 + n


def _edid(body: bytes) -> str:
    for tag, data in _subs(body):
        if tag == b"EDID":
            return data.split(b"\0", 1)[0].decode("latin1")
    return ""


def _stem_of(edid: str, stems_lower: dict[str, str]) -> str | None:
    """The stem an EditorID belongs to. Longest match wins, and the stem must be
    followed by a capital, a digit or the end ("Conflux" must not eat a longer name)."""
    low = edid.lower()
    best = None
    for s_low, stem in stems_lower.items():
        at = low.find(s_low)
        if at < 0:
            continue
        tail = edid[at + len(s_low): at + len(s_low) + 1]
        if tail and tail.islower():
            continue
        if best is None or len(s_low) > len(best[0]):
            best = (s_low, stem)
    return best[1] if best else None


def plan(buf: bytes, stems: list[str]) -> dict:
    stems_lower = {s.lower(): s for s in stems}
    records = []  # (off, sig, form_id, edid, world_label)

    def walk(off: int, end: int, world: int | None) -> None:
        while off < end:
            sig = buf[off:off + 4]
            size = struct.unpack_from("<I", buf, off + 4)[0]
            if sig == b"GRUP":
                label, gtype = struct.unpack_from("<Ii", buf, off + 8)
                walk(off + 24, off + size, label if gtype == 1 else world)
                off += size
            else:
                records.append((off, sig, struct.unpack_from("<I", buf, off + 12)[0], _edid(_body(buf, off)), world))
                off += 24 + size

    tes4 = struct.unpack_from("<I", buf, 4)[0]
    walk(24 + tes4, len(buf), None)

    remove: dict[int, tuple[str, str, str]] = {}  # form_id -> (sig, edid, stem)
    worlds: dict[int, str] = {}
    for _off, sig, fid, edid, _world in records:
        if sig in STEM_SIGS and (stem := _stem_of(edid, stems_lower)):
            remove[fid] = (sig.decode(), edid, stem)
            if sig == b"WRLD":
                worlds[fid] = stem
    for _off, sig, fid, edid, world in records:
        if world in worlds and fid not in remove:
            remove[fid] = (sig.decode(), edid, worlds[world])

    found = {stem for _s, _e, stem in remove.values()}
    missing = [s for s in stems if s not in found]

    # Anything left that still points at a removed form?
    dangling = []
    for off, sig, fid, edid, _world in records:
        if fid in remove:
            continue
        for tag, data in _subs(_body(buf, off)):
            for i in range(0, len(data) - 3):
                if struct.unpack_from("<I", data, i)[0] in remove:
                    dangling.append((sig.decode(), edid or f"{fid:08X}", tag.decode("latin1"),
                                     remove[struct.unpack_from("<I", data, i)[0]][1]))
                    break
    return {"remove": remove, "worlds": worlds, "missing": missing, "dangling": dangling,
            "records": len(records)}


def cut(buf: bytes, remove: set[int], worlds: set[int]) -> tuple[bytes, int, int]:
    """New file bytes, records removed, groups removed."""
    gone_recs = gone_groups = 0

    def rebuild(off: int, end: int, top: bool) -> bytes:
        nonlocal gone_recs, gone_groups
        out = []
        while off < end:
            sig = buf[off:off + 4]
            size = struct.unpack_from("<I", buf, off + 4)[0]
            if sig == b"GRUP":
                label, gtype = struct.unpack_from("<Ii", buf, off + 8)
                # World children (1) and cell children (6, 8, 9) of a removed parent go whole.
                if gtype in (1, 6, 8, 9) and label in remove:
                    gone_groups += 1
                    gone_recs += _count(off + 24, off + size)
                else:
                    inner = rebuild(off + 24, off + size, False)
                    if inner or top:
                        if len(inner) == size - 24:
                            out.append(buf[off:off + size])  # untouched: same bytes
                        else:
                            out.append(buf[off:off + 4] + struct.pack("<I", len(inner) + 24)
                                       + buf[off + 8:off + 24] + inner)
                    else:
                        gone_groups += 1  # emptied block / sub-block
                off += size
            else:
                if struct.unpack_from("<I", buf, off + 12)[0] in remove:
                    gone_recs += 1
                else:
                    out.append(buf[off:off + 24 + size])
                off += 24 + size
        return b"".join(out)

    def _count(off: int, end: int) -> int:
        n = 0
        while off < end:
            size = struct.unpack_from("<I", buf, off + 4)[0]
            if buf[off:off + 4] == b"GRUP":
                n += _count(off + 24, off + size)
                off += size
            else:
                n += 1
                off += 24 + size
        return n

    tes4_size = struct.unpack_from("<I", buf, 4)[0]
    head = bytearray(buf[:24 + tes4_size])
    body = rebuild(24 + tes4_size, len(buf), True)

    # HEDR: f32 version, u32 record count, u32 next object id.
    i = 24
    while i + 6 <= len(head):
        tag = bytes(head[i:i + 4])
        n = struct.unpack_from("<H", head, i + 4)[0]
        if tag == b"HEDR":
            count = struct.unpack_from("<I", head, i + 10)[0]
            struct.pack_into("<I", head, i + 10, count - gone_recs)
            break
        i += 6 + n
    else:
        raise SystemExit("TES4 has no HEDR")
    return bytes(head) + body, gone_recs, gone_groups


def default_stems() -> list[str]:
    doc = json.loads((HERE / "rift_levels.json").read_text(encoding="utf-8"))
    return [lv["stem"] for lv in doc["levels"]]


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--plan", action="store_true", help="show the cut; write nothing")
    ap.add_argument("--stage", action="store_true", help="write the trimmed plugin to Build/Data")
    ap.add_argument("--stems", help="comma list of planet stems (default: rift_levels.json levels)")
    args = ap.parse_args(argv)
    if not (args.plan or args.stage):
        ap.error("pick --plan or --stage")

    stems = [s.strip() for s in args.stems.split(",")] if args.stems else default_stems()
    src = sfpaths.DATA / PLUGIN
    buf = src.read_bytes()
    p = plan(buf, stems)

    by_sig = Counter(sig for sig, _e, _s in p["remove"].values())
    print(f"{src}: {p['records']} records; cutting {len(p['remove'])} for {len(stems)} planet(s)")
    print("  " + ", ".join(f"{sig} {n}" for sig, n in sorted(by_sig.items())))
    if p["missing"]:
        print("  not in the plugin (already cut?): " + ", ".join(p["missing"]))
    if p["dangling"]:
        print(f"REFUSED: {len(p['dangling'])} surviving record(s) still point at a removed form:")
        for sig, edid, tag, target in p["dangling"][:20]:
            print(f"  {sig} {edid} .{tag} -> {target}")
        return 1
    if not p["remove"]:
        print("nothing to cut.")
        return 0
    if args.plan and not args.stage:
        return 0

    out, gone_recs, gone_groups = cut(buf, set(p["remove"]), set(p["worlds"]))
    if gone_recs != len(p["remove"]):
        raise SystemExit(f"cut removed {gone_recs} records, the plan listed {len(p['remove'])}; nothing written")

    dest = sfpaths.STAGE / PLUGIN
    dest.parent.mkdir(parents=True, exist_ok=True)
    dest.write_bytes(out)
    from pforge_gate import finish as _pforge_finish  # PluginForge mends, checks and rewrites the staged file
    _pforge_finish(dest)
    out = dest.read_bytes()
    journal = {
        "source_sha256": hashlib.sha256(buf).hexdigest(),
        "result_sha256": hashlib.sha256(out).hexdigest(),
        "stems": stems,
        "records_removed": gone_recs,
        "groups_removed": gone_groups,
        "removed": [{"form": f"{fid & 0xFFFFFF:06X}", "sig": sig, "edid": edid, "stem": stem}
                    for fid, (sig, edid, stem) in sorted(p["remove"].items())],
    }
    (dest.parent / (PLUGIN + ".trim.json")).write_text(json.dumps(journal, indent=1), encoding="utf-8")
    print(f"staged {dest} ({len(buf)} -> {len(out)} bytes; {gone_recs} records, {gone_groups} groups removed)")
    print("install: python tools/install_build.py --only ArcaneConduit.esm --apply")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
