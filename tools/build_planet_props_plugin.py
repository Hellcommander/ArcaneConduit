"""ArcaneConduit_Planets.esm: the Chaos Anchorage planets' own ground props (small master).

Each exported planet prop (planet_props.py -> NIF under Meshes/ArcaneConduit/
Planets/<Stem>/) becomes:

    STAT  Arc_PlanetProp_<Stem>_<label>       the mesh
    CELL  Arc_PlanetPropCell_<Stem>_<label>   pack-in cell, one REFR of the STAT
    PKIN  Arc_PlanetPI_<Stem>_<label>         pack-in -> that cell

The PKIN and its cell are cloned from the vanilla rock pack-in
PIRocksLayeredMedium06 (Starfield.esm 0x0001E80B), the kind a vanilla biome's
GNAM placement entries point at.

Why a separate plugin: ArcaneConduit.esm is a small master with 3,613 of 4,096
IDs used (2026-12-05), and the house rule is companions = own small master with
Starfield.esm as the only master, bound by EditorID. The biome records stay in
ArcaneConduit.esm; their placement slots are bound to these PKINs at data
load by the DLL (TerrainOverlay planet scatter bind) from PlanetScatter.json,
also written here:

    {"plugin": "ArcaneConduit_Planets.esm",
     "biomes": {"Arc_BIOM_Foldwake": [{"mask": "Talus", "index": 0,
                                       "pkin": "Arc_PlanetPI_Foldwake_...", "density": 0.06}, ...]}}

The slots themselves (disabled placeholders) are added to the BIOM by
planet_scatter_slots.py.

    python build_planet_props_plugin.py --plan
    python build_planet_props_plugin.py --stage

Stages Build/Data/ArcaneConduit_Planets.esm and
Build/Data/SFSE/Plugins/ArcaneConduit/PlanetScatter.json. Nothing goes into Data/.
"""
from __future__ import annotations

import argparse
import json
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(next(p for p in HERE.parents if (p / "sfpaths.py").is_file())))
import sfpaths  # noqa: E402
from index import load_index, read_record  # noqa: E402
from planet_props import PLANETS, work_dir  # noqa: E402
from sfform import from_record, refr, stat  # noqa: E402
from sfplugin import (  # noqa: E402
    _read_record,
    build_group,
    build_tes4,
    local_form_id,
    pack_interiors,
    validate_plugin,
)

PLUGIN = "ArcaneConduit_Planets.esm"
OUT = sfpaths.STAGE / PLUGIN
BIND = sfpaths.STAGE / "SFSE" / "Plugins" / "ArcaneConduit" / "PlanetScatter.json"
MASTER = sfpaths.DATA / "Starfield.esm"
MASTERS = ["Starfield.esm"]
DONOR_PKIN = "PIRocksLayeredMedium06"
FIRST_ID = 0x800
PLANET_BLOCK = 0x80      # object IDs per planet: up to 32 props x 4 records, fixed by plan order

# role -> (biome mask tier, density). Densities follow vanilla GNAM f[14]
# (layered rocks 0.09, sharp 0.016, rough 0.2) scaled by how loud the prop is.
ROLE_SLOT = {
    "hero": ("FlatOuter", 0.012),
    "cluster": ("Talus", 0.06),
    "scatter": ("Base", 0.22),
}
# planet stem -> biomes that get its props
PLANET_BIOMES = {
    "Foldwake": ["Arc_BIOM_Foldwake"],
}


def _fid(obj: int) -> int:
    return local_form_id(len(MASTERS), obj, small=True)


def _u32(v: int) -> bytes:
    return struct.pack("<I", v)


class Source:
    def __init__(self) -> None:
        self.entries = load_index(MASTER)
        self.by_edid = {e.edid.lower(): e for e in self.entries if e.edid}
        self.by_fid = {e.form_id: e for e in self.entries}

    def record(self, edid: str):
        e = self.by_edid.get(edid.lower())
        return read_record(MASTER, e) if e else None

    def record_fid(self, fid: int):
        e = self.by_fid.get(fid)
        return read_record(MASTER, e) if e else None

    def cell_children(self, cell_fid: int) -> dict[int, list]:
        e = self.by_fid[cell_fid]
        with MASTER.open("rb") as fh:
            fh.seek(e.offset + 4)
            size = struct.unpack("<I", fh.read(4))[0]
            fh.seek(e.offset + 24 + size)
            head = fh.read(24)
            gsize, label, gtype = struct.unpack_from("<IIi", head, 4)
            if head[:4] != b"GRUP" or gtype != 6 or label != cell_fid:
                raise SystemExit(f"{e.edid}: no cell-children group after the CELL")
            body = fh.read(gsize - 24)
        out: dict[int, list] = {}
        off = 0
        while off < len(body):
            sz, _label, typ = struct.unpack_from("<IIi", body, off + 4)
            sub, o, recs = body[off + 24: off + sz], 0, []
            while o < len(sub):
                rec, o = _read_record(sub, o)
                recs.append(rec)
            out[typ] = recs
            off += sz
        return out


def exported(nif_rel: str) -> bool:
    return (sfpaths.STAGE / nif_rel).is_file() or (sfpaths.DATA / nif_rel).is_file()


def build(stage: bool) -> int:
    src = Source()
    donor_pkin = src.record(DONOR_PKIN)
    if donor_pkin is None:
        raise SystemExit(f"donor {DONOR_PKIN} not in Starfield.esm")
    donor_cell_fid = struct.unpack("<I", donor_pkin.sub(b"CNAM"))[0]
    donor_cell = src.record_fid(donor_cell_fid)
    kids = src.cell_children(donor_cell_fid)
    donor_ref = (kids.get(9) or kids.get(8) or [None])[0]
    if donor_ref is None:
        raise SystemExit("donor pack-in cell has no refs")

    next_obj = FIRST_ID
    records, cells = [], []
    planet_index = {stem: i for i, stem in enumerate(PLANETS)}
    bind: dict[str, list] = {}
    missing = []
    for stem in PLANETS:
        props_json = work_dir(stem) / "props.json"
        if not props_json.is_file():
            continue
        plan = json.loads(props_json.read_text(encoding="utf-8"))
        slot_next: dict[tuple[str, str], int] = {}
        for prop_index, p in enumerate(plan["props"]):
            if not exported(p["nif"]):
                missing.append(p["nif"])
                continue
            label = p["label"]
            base = FIRST_ID + planet_index[stem] * PLANET_BLOCK + prop_index * 4
            stat_id, cell_id, pkin_id, ref_id = (_fid(base + i) for i in range(4))
            next_obj = max(next_obj, base + 4)
            model = p["nif"].removeprefix("Meshes/").replace("/", "\\")
            records.append(stat(f"Arc_PlanetProp_{stem}_{label}", stat_id, model=model))
            cell = from_record(donor_cell, edid=f"Arc_PlanetPropCell_{stem}_{label}", form_id=cell_id)
            ref = refr("", ref_id, base=stat_id)
            cells.append((cell, [], [ref]))
            pkin = from_record(donor_pkin, edid=f"Arc_PlanetPI_{stem}_{label}", form_id=pkin_id)
            pkin.set_sub(b"CNAM", _u32(cell_id))
            records.append(pkin)
            mask, density = ROLE_SLOT[p["role"]]
            for biome in PLANET_BIOMES.get(stem, []):
                idx = slot_next.get((biome, mask), 0)
                slot_next[(biome, mask)] = idx + 1
                bind.setdefault(biome, []).append(
                    {"mask": mask, "index": idx, "pkin": f"Arc_PlanetPI_{stem}_{label}", "density": density})
            print(f"  {stem:<10} {label:<22} STAT {stat_id:08X}  PKIN {pkin_id:08X} -> CELL {cell_id:08X}  [{p['role']} -> {mask}]")
    for m in missing:
        print(f"  not exported yet: {m}")
    if not records:
        print("nothing exported yet; no plugin written")
        return 1
    total = len(records) + 2 * len(cells)
    print(f"{len(records) // 2} prop(s), {total} records")
    if not stage:
        return 0

    groups: dict[str, list] = {}
    for rec in records:
        groups.setdefault(rec.sig, []).append(rec)
    body = b""
    for sig in ("STAT", "PKIN"):
        if sig in groups:
            body += build_group(sig.encode(), b"".join(r.encode() for r in sorted(groups[sig], key=lambda r: r.form_id)))
    body += build_group(b"CELL", pack_interiors(cells))
    tes4 = build_tes4(masters=MASTERS, record_count=total + 1, next_object_id=next_obj, author="ArcaneConduit",
                      description="Chaos Anchorage planets: own ground props (small master)",
                      is_esm=True, small=True, interior_cell_count=len(cells))
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_bytes(tes4 + body)
    from pforge_gate import finish as _pforge_finish  # noqa: PLC0415
    _pforge_finish(OUT)
    problems = validate_plugin(OUT)
    summary = problems.pop(0) if problems and problems[0].startswith("[") else ""
    if problems:
        print(f"VALIDATION FAILED {summary}")
        for p in problems:
            print(f"  - {p}")
        return 1
    BIND.parent.mkdir(parents=True, exist_ok=True)
    BIND.write_text(json.dumps({"plugin": PLUGIN, "biomes": bind}, indent=1), encoding="utf-8")
    print(f"staged {OUT} ({OUT.stat().st_size:,} bytes) and {BIND}")
    print(f"install: python tools/install_build.py --only {PLUGIN} --only SFSE/Plugins/ArcaneConduit/PlanetScatter.json --apply --enable")
    return 0


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--plan", action="store_true")
    ap.add_argument("--stage", action="store_true")
    a = ap.parse_args(argv)
    return build(a.stage)


if __name__ == "__main__":
    raise SystemExit(main())
