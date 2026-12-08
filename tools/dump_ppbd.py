"""Dump PNDT PPBD biome-paint layout from Starfield.esm.

xEdit: Biome, Chance, Unknown, Resource Generation, Fauna[], Keywords[],
Flora {count, entry_size=9, entries}, Unknown[]. Overlay landings pack
named PPBD via pack_ppbd (unique paint id, BIOM RNAM, endemic fauna,
palette flora). Vanilla keywords stay empty.

  python dump_ppbd.py
"""
from __future__ import annotations

import sys
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from index import DATA, load_index, read_record  # noqa: E402
from sfform import unpack_ppbd  # noqa: E402

OUT = Path(__file__).resolve().parent / "_planet_ppbd_dump.txt"

NAMED = (
    "JemisonPlanetData",
    "LinnaeusIV-bPlanetData",
    "KreetPlanetData",
    "VecteraPlanetData",
    "AkilaPlanetData",
    "VenusPlanetData",
    "MarsPlanetData",
)


def main() -> int:
    src = DATA / "Starfield.esm"
    print(f"indexing {src} ...")
    idx = load_index(src)
    by_id = {e.form_id: e for e in idx}
    pndt = [e for e in idx if e.sig == "PNDT"]
    sizes = Counter()
    parsed_ok = 0
    fail = Counter()
    fauna_n = Counter()
    flora_n = Counter()
    kw_n = Counter()
    unk_vals = Counter()
    rsgd_n = 0
    named_lines: list[str] = []
    fat: list[tuple[str, dict]] = []

    for e in pndt:
        rec = read_record(src, e)
        blobs = [s.data for s in rec.subs if s.tag == b"PPBD"]
        if not blobs:
            continue
        for blob in blobs:
            sizes[len(blob)] += 1
            info = unpack_ppbd(blob)
            if not info:
                fail["none"] += 1
                continue
            if info.get("fail"):
                fail[str(info["fail"])] += 1
                continue
            if not info.get("ok"):
                fail[f"left{info.get('left')}"] += 1
                continue
            parsed_ok += 1
            fauna_n[len(info["fauna"])] += 1
            flora_n[len(info["flora"])] += 1
            kw_n[len(info["keywords"])] += 1
            unk_vals[info["unk"]] += 1
            if info["rsgd"]:
                rsgd_n += 1
            if len(info["fauna"]) or len(info["flora"]) or len(info["keywords"]) or info["unk_rows"]:
                fat.append((e.edid, info))
        if e.edid in NAMED:
            named_lines.append(f"{e.edid}  nPPBD={len(blobs)} sizes={[len(b) for b in blobs]}")
            for blob in blobs:
                info = unpack_ppbd(blob)
                if not info or not info.get("ok"):
                    named_lines.append(f"  FAIL {info}")
                    continue
                bname = by_id.get(info["biome"])
                rname = by_id.get(info["rsgd"])
                named_lines.append(
                    f"  biom={info['biome']:08X} {bname.edid if bname else '?'}  "
                    f"chance={info['chance']:.3f} unk={info['unk']:08X}  "
                    f"rsgd={info['rsgd']:08X} {rname.edid if rname else '-'}  "
                    f"fauna={len(info['fauna'])} kw={len(info['keywords'])} "
                    f"flora={len(info['flora'])} unkrows={len(info['unk_rows'])} "
                    f"bytes={info['raw']}"
                )
                if info["fauna"][:6]:
                    named_lines.append(
                        "    fauna "
                        + ", ".join(
                            (by_id[i].edid if i in by_id else f"{i:08X}")
                            for i in info["fauna"][:6]
                        )
                    )
                if info["keywords"][:8]:
                    named_lines.append(
                        "    kw "
                        + ", ".join(
                            (by_id[i].edid if i in by_id else f"{i:08X}")
                            for i in info["keywords"][:8]
                        )
                    )
                if info["flora"][:4]:
                    bits = []
                    for flor, misc, freq in info["flora"][:4]:
                        fe = by_id.get(flor)
                        me = by_id.get(misc)
                        bits.append(
                            f"{fe.edid if fe else f'{flor:08X}'}+"
                            f"{me.edid if me else f'{misc:08X}'}@{freq}"
                        )
                    named_lines.append("    flora " + ", ".join(bits))

    lines = ["Starfield PNDT PPBD dump", "", *named_lines, ""]
    lines.append(f"=== {sum(sizes.values())} PPBD blobs, parsed_ok={parsed_ok} ===")
    lines.append(f"sizes {sizes.most_common(16)}")
    lines.append(f"fail {dict(fail)}")
    lines.append(f"fauna counts {fauna_n.most_common(8)}")
    lines.append(f"flora counts {flora_n.most_common(8)}")
    lines.append(f"keyword counts {kw_n.most_common(8)}")
    lines.append(f"unk values {unk_vals.most_common(12)}")
    lines.append(f"with RSGD {rsgd_n}")
    lines.append(f"with fauna/flora/kw/unkrows {len(fat)}")
    lines.append("")
    lines.append("=== fattest paints (flora+fauna) ===")
    fat.sort(key=lambda p: len(p[1]["fauna"]) + len(p[1]["flora"]), reverse=True)
    for edid, info in fat[:16]:
        lines.append(
            f"  {edid}  fauna={len(info['fauna'])} flora={len(info['flora'])} "
            f"kw={len(info['keywords'])} chance={info['chance']:.1f} bytes={info['raw']}"
        )

    our = DATA / "ArcaneConduit.esm"
    if our.is_file():
        lines.append("")
        lines.append("=== ArcaneConduit PPBD ===")
        oidx = load_index(our)
        for e in oidx:
            if e.sig != "PNDT" or not (e.edid or "").startswith("Arc_Pndt_"):
                continue
            rec = read_record(our, e)
            blobs = [s.data for s in rec.subs if s.tag == b"PPBD"]
            if not blobs:
                lines.append(f"{e.edid}  no PPBD")
                continue
            bits = []
            for blob in blobs:
                info = unpack_ppbd(blob)
                if not info or not info.get("ok"):
                    bits.append(f"FAIL:{len(blob)}")
                    continue
                bits.append(
                    f"{info['biome']:08X}@{info['chance']:.0f} "
                    f"fau={len(info['fauna'])} flo={len(info['flora'])} "
                    f"unk={info['unk']:08X} rsgd={info['rsgd']:08X}"
                )
            lines.append(f"{e.edid}  n={len(blobs)}  " + "; ".join(bits))

    OUT.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"wrote {OUT} parsed_ok={parsed_ok} sizes={sizes.most_common(6)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
