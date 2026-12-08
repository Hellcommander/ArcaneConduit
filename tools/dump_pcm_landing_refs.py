"""Dump extra REFR subrecords on PCMShipLanding01 (map marker, patrol, links).

    python ArcaneConduit/tools/dump_pcm_landing_refs.py
"""
from __future__ import annotations

import sys
from collections import defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from index import load_index, read_record  # noqa: E402
from world_map import extract_one_world  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
src = ROOT / "Data" / "Starfield.esm"


def main() -> int:
    payload = extract_one_world(src, "PCMShipLanding01", limit_refs=80)
    entries = load_index(src)
    by = {e.form_id: e for e in entries}
    seen: dict[str, list] = defaultdict(list)
    for world in payload["worlds"]:
        for cell in world["cells"]:
            for ref in cell["refs"]:
                rec = read_record(src, by[ref["form_id"]])
                tags = [s.tag.decode("latin1") for s in rec.subs]
                extra = [t for t in tags if t not in ("NAME", "DATA")]
                seen[ref["base_edid"]].append((ref["form_id"], rec.flags, extra, rec.subs))
    for base, rows in sorted(seen.items()):
        _fid, flags, extra, subs = rows[0]
        print(f"{base}  n={len(rows)}  flags={flags:08X}  extra={extra}")
        if extra:
            for sub in subs:
                tag = sub.tag.decode("latin1")
                if tag in ("NAME", "DATA"):
                    continue
                preview = sub.data[:32].hex()
                print(f"    {tag:4} [{len(sub.data):4}] {preview}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
