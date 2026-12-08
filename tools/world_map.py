"""CK Cell View analog — a top-down map GUI the agent can open and screenshot.

Creation Kit's Cell View (dialog 175.json) is: World Space combo, X/Y + Go,
cell list, object list. Overlay worldspaces use 100 units per cell (NAM0/NAM9).
Landing sites hang off PNDT.CNAM as (lat double, lon double, WRLD). Unique-cell
PNDT.DNAM is the *space* CELL editor ID, not the landing world.

    python ArcaneConduit/tools/world_map.py dump --world PCMShipLanding01
    python ArcaneConduit/tools/world_map.py dump --plugin Data/ArcaneConduit.esm --interiors
    python ArcaneConduit/tools/world_map.py dump --planet JemisonPlanetData
    python ArcaneConduit/tools/world_map.py html   # last JSON -> HTML

The HTML is the AI-visible GUI. JSON is the machine-readable twin.
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import argparse
import json
import math
import mmap
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from sfplugin import (  # noqa: E402
    FLAG_PERSISTENT,
    GROUP_CELL_CHILDREN,
    GROUP_CELL_PERSISTENT,
    GROUP_CELL_TEMPORARY,
    GROUP_CELL_VISIBLE_DISTANT,
    GROUP_WORLD_CHILDREN,
    GRUP_HEADER_SIZE,
    HEADER_SIZE,
    Record,
    _read_record,
)

ROOT = sfpaths.GAME_ROOT
DATA = ROOT / "Data"
MASTER = DATA / "Starfield.esm"
OUT_DIR = Path(__file__).resolve().parent
CELL_SIZE = 100.0  # overlay / CK Cell View units (sfform.CELL_SIZE, xEdit wbCellSizeFactor)

if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")


def _zstr(data: bytes | None) -> str:
    if not data:
        return ""
    return data.split(b"\x00", 1)[0].decode("utf-8", "replace")


def _u32(data: bytes | None, default: int = 0) -> int:
    if not data or len(data) < 4:
        return default
    return struct.unpack_from("<I", data, 0)[0]


def _f32(data: bytes | None, default: float = 0.0) -> float:
    if not data or len(data) < 4:
        return default
    return struct.unpack_from("<f", data, 0)[0]


def _xy(data: bytes | None) -> tuple[float, float] | None:
    if not data or len(data) < 8:
        return None
    return struct.unpack_from("<ff", data, 0)


# --------------------------------------------------------------------------
# GRUP walk — same stack as CK Cell View (world → cell → persistent/temp)
# --------------------------------------------------------------------------


def iter_placed(path: Path):
    """Yield (world_id, cell_id, bucket, record) for WRLD/CELL/REFR/ACHR.

    `bucket` is 'world', 'cell', 'persistent', 'temporary', 'distant', or ''.
    World/cell ids are 0 outside those GRUPs (top-level interiors).
    """
    with path.open("rb") as fh:
        mm = mmap.mmap(fh.fileno(), 0, access=mmap.ACCESS_READ)
        try:
            size = len(mm)
            tes4_size = struct.unpack_from("<I", mm, 4)[0]
            pos = HEADER_SIZE + tes4_size
            # (end, group_type, label)
            stack: list[tuple[int, int, int]] = []
            world_id = 0
            cell_id = 0
            bucket = ""
            while pos + 8 <= size:
                while stack and pos >= stack[-1][0]:
                    ended = stack.pop()
                    if ended[1] == GROUP_WORLD_CHILDREN:
                        world_id = 0
                    elif ended[1] == GROUP_CELL_CHILDREN:
                        cell_id = 0
                        bucket = ""
                    elif ended[1] in (
                        GROUP_CELL_PERSISTENT,
                        GROUP_CELL_TEMPORARY,
                        GROUP_CELL_VISIBLE_DISTANT,
                    ):
                        bucket = "cell" if cell_id else ""
                sig = bytes(mm[pos : pos + 4])
                if sig == b"GRUP":
                    gsize, label, gtype = struct.unpack_from("<IIi", mm, pos + 4)
                    stack.append((pos + gsize, gtype, label))
                    if gtype == GROUP_WORLD_CHILDREN:
                        world_id = label
                    elif gtype == GROUP_CELL_CHILDREN:
                        cell_id = label
                    elif gtype == GROUP_CELL_PERSISTENT:
                        bucket = "persistent"
                    elif gtype == GROUP_CELL_TEMPORARY:
                        bucket = "temporary"
                    elif gtype == GROUP_CELL_VISIBLE_DISTANT:
                        bucket = "distant"
                    pos += GRUP_HEADER_SIZE
                    continue
                rec, pos = _read_record(mm, pos)
                if rec.signature == b"WRLD":
                    yield world_id, cell_id, "world", rec
                elif rec.signature == b"CELL":
                    yield world_id, rec.form_id, "cell", rec
                elif rec.signature in (b"REFR", b"ACHR"):
                    yield world_id, cell_id, bucket or "temporary", rec
        finally:
            mm.close()


def overlay_component(rec: Record) -> dict | None:
    """BGSWorldSpaceOverlay_Component: SNAM star, PNAM planet, BNAM surface block."""
    in_comp = False
    star = planet = block = None
    for sub in rec.subs:
        if sub.tag == b"BFCB":
            in_comp = _zstr(sub.data) == "BGSWorldSpaceOverlay_Component"
        elif sub.tag == b"BFCE":
            in_comp = False
        elif in_comp and sub.tag == b"SNAM" and len(sub.data) == 4:
            star = struct.unpack("<i", sub.data)[0]
        elif in_comp and sub.tag == b"PNAM" and len(sub.data) == 4:
            planet = struct.unpack("<i", sub.data)[0]
        elif in_comp and sub.tag == b"BNAM" and len(sub.data) == 4:
            block = _u32(sub.data)
    if star is None and planet is None and block is None:
        return None
    return {"star_id": star, "planet_id": planet, "surface_block": block}


def world_fields(rec: Record) -> dict:
    flags = rec.sub(b"DATA") or b"\x00"
    wflags = rec.sub(b"FNAM") or b"\x00"
    dnam = rec.sub(b"DNAM") or bytes(8)
    land, water = struct.unpack_from("<ff", dnam, 0) if len(dnam) >= 8 else (0.0, 0.0)
    mn = _xy(rec.sub(b"NAM0"))
    mx = _xy(rec.sub(b"NAM9"))
    return {
        "edid": rec.editor_id,
        "form_id": rec.form_id,
        "full": _zstr(rec.sub(b"FULL")),
        "location": _u32(rec.sub(b"XLCN")),
        "biome": _u32(rec.sub(b"BNAM")),
        "flags": flags[0],
        "world_flags": wflags[0],
        "land_height": land,
        "water_height": water,
        "gravity": _f32(rec.sub(b"GNAM"), 1.0),
        "min": mn,
        "max": mx,
        "overlay": overlay_component(rec),
        "cells": [],
    }


def cell_fields(rec: Record, names: dict[int, str] | None = None) -> dict:
    grid = None
    raw = rec.sub(b"XCLC")
    if raw and len(raw) >= 8:
        gx, gy = struct.unpack_from("<ii", raw, 0)
        grid = [gx, gy]
    itype = None
    grav = None
    xcll = rec.sub(b"XCLL")
    if xcll and len(xcll) >= 108:
        grav = struct.unpack_from("<f", xcll, 28)[0]
        itype = xcll[104]
    loc = _u32(rec.sub(b"XLCN"))
    return {
        "edid": rec.editor_id,
        "form_id": rec.form_id,
        "full": _zstr(rec.sub(b"FULL")),
        "data_flags": _u32(rec.sub(b"DATA")),
        "persistent": bool(rec.flags & FLAG_PERSISTENT),
        "grid": grid,
        "interior_type": itype,
        "gravity": grav,
        "location": loc,
        "location_edid": (names or {}).get(loc, ""),
        "refs": [],
    }


def ref_fields(rec: Record, bucket: str, names: dict[int, str] | None = None) -> dict:
    data = rec.sub(b"DATA") or bytes(24)
    x = y = z = rx = ry = rz = 0.0
    if len(data) >= 24:
        x, y, z, rx, ry, rz = struct.unpack_from("<ffffff", data, 0)
    base = _u32(rec.sub(b"NAME"))
    full = _zstr(rec.sub(b"FULL"))
    tnam = rec.sub(b"TNAM")
    xprm = rec.sub(b"XPRM")
    xlrt = rec.sub(b"XLRT")
    loc_refs = []
    if xlrt:
        for i in range(0, len(xlrt) - 3, 4):
            fid = struct.unpack_from("<I", xlrt, i)[0]
            loc_refs.append(
                {"form_id": fid, "edid": (names or {}).get(fid, "")}
            )
    return {
        "edid": rec.editor_id,
        "form_id": rec.form_id,
        "sig": rec.sig,
        "base": base,
        "base_edid": (names or {}).get(base, ""),
        "full": full,
        "map_type": struct.unpack("<H", tnam)[0] if tnam and len(tnam) >= 2 else None,
        "primitive": len(xprm) if xprm else 0,
        "location_refs": loc_refs,
        "bucket": bucket,
        "persistent": bool(rec.flags & FLAG_PERSISTENT),
        "disabled": bool(rec.flags & 0x00000800),
        "x": x,
        "y": y,
        "z": z,
        "rx": rx,
        "ry": ry,
        "rz": rz,
        "scale": _f32(rec.sub(b"XSCL")) if rec.sub(b"XSCL") else 1.0,
        "cell": None,
        "world": None,
    }


def attach_overlay_blocks(payload: dict, path: Path) -> None:
    """Resolve WRLD overlay BNAM → unique SFBK EDID + ANAM (BTD path)."""
    want: set[int] = set()
    for world in payload.get("worlds") or []:
        ov = world.get("overlay") or {}
        fid = ov.get("surface_block")
        if fid:
            want.add(int(fid))
    if not want:
        payload.setdefault("surface_blocks", [])
        return
    from index import load_index, read_record  # noqa: PLC0415

    found: dict[int, dict] = {}
    for entry in load_index(path):
        if entry.sig != "SFBK" or entry.form_id not in want:
            continue
        rec = read_record(path, entry)
        dnam = rec.sub(b"DNAM") or b""
        grid = list(struct.unpack_from("<II", dnam, 0)) if len(dnam) >= 8 else None
        info = {
            "form_id": entry.form_id,
            "edid": entry.edid,
            "btd": _zstr(rec.sub(b"ANAM")),
            "kind": _zstr(rec.sub(b"NAM1")),
            "grid": grid,
        }
        found[entry.form_id] = info
    payload["surface_blocks"] = list(found.values())
    for world in payload.get("worlds") or []:
        ov = world.get("overlay")
        if not ov:
            continue
        info = found.get(int(ov.get("surface_block") or 0))
        if not info:
            continue
        ov["surface_block_edid"] = info["edid"]
        ov["btd"] = info["btd"]
        ov["kind"] = info["kind"]
        ov["grid"] = info["grid"]


def extract_one_world(path: Path, edid: str, *, limit_refs: int = 4000) -> dict:
    """Seek the WRLD record and walk only its type-1 children GRUP."""
    from index import load_index  # noqa: PLC0415

    idx = load_index(path)
    names = {e.form_id: e.edid for e in idx if e.edid}
    entry = next((e for e in idx if e.sig == "WRLD" and e.edid == edid), None)
    if entry is None:
        raise SystemExit(f"WRLD {edid} not in {path.name}")
    with path.open("rb") as fh:
        mm = mmap.mmap(fh.fileno(), 0, access=mmap.ACCESS_READ)
        try:
            rec, pos = _read_record(mm, entry.offset)
            world = world_fields(rec)
            cells: dict[int, dict] = {}
            if pos + 8 <= len(mm) and bytes(mm[pos : pos + 4]) == b"GRUP":
                gsize, label, gtype = struct.unpack_from("<IIi", mm, pos + 4)
                if gtype == GROUP_WORLD_CHILDREN and label == rec.form_id:
                    n_refs = 0
                    cell_id = 0
                    bucket = "temporary"
                    end = pos + gsize
                    pos += GRUP_HEADER_SIZE
                    stack = [end]
                    while pos + 8 <= end:
                        while stack and pos >= stack[-1]:
                            stack.pop()
                            if cell_id and pos >= end:
                                cell_id = 0
                        sig = bytes(mm[pos : pos + 4])
                        if sig == b"GRUP":
                            gs, lab, gt = struct.unpack_from("<IIi", mm, pos + 4)
                            stack.append(pos + gs)
                            if gt == GROUP_CELL_CHILDREN:
                                cell_id = lab
                            elif gt == GROUP_CELL_PERSISTENT:
                                bucket = "persistent"
                            elif gt == GROUP_CELL_TEMPORARY:
                                bucket = "temporary"
                            elif gt == GROUP_CELL_VISIBLE_DISTANT:
                                bucket = "distant"
                            pos += GRUP_HEADER_SIZE
                            continue
                        child, pos = _read_record(mm, pos)
                        if child.signature == b"CELL":
                            info = cell_fields(child, names)
                            cells[child.form_id] = info
                            world["cells"].append(info)
                            cell_id = child.form_id
                        elif child.signature in (b"REFR", b"ACHR") and n_refs < limit_refs:
                            info = ref_fields(child, bucket, names)
                            info["cell"] = cell_id
                            info["world"] = rec.form_id
                            if cell_id in cells:
                                cells[cell_id]["refs"].append(info)
                                n_refs += 1
            payload = {"plugin": path.name, "cell_size": CELL_SIZE, "worlds": [world], "interiors": []}
            attach_overlay_blocks(payload, path)
            return payload
        finally:
            mm.close()


def extract_plugin(
    path: Path,
    *,
    world_edid: str | None = None,
    interiors: bool = False,
    limit_refs: int = 4000,
) -> dict:
    if world_edid and not interiors:
        return extract_one_world(path, world_edid, limit_refs=limit_refs)

    worlds: dict[int, dict] = {}
    interiors_out: list[dict] = []
    current_cells: dict[int, dict] = {}
    n_refs = 0
    wanted = world_edid.lower() if world_edid else None
    names = edid_map(path)

    for world_id, cell_id, bucket, rec in iter_placed(path):
        if rec.signature == b"WRLD":
            info = world_fields(rec)
            if wanted and info["edid"].lower() != wanted:
                continue
            worlds[rec.form_id] = info
            continue
        if rec.signature == b"CELL":
            info = cell_fields(rec, names)
            current_cells[rec.form_id] = info
            if world_id and world_id in worlds:
                worlds[world_id]["cells"].append(info)
            elif interiors and world_id == 0:
                interiors_out.append(info)
            continue
        if n_refs >= limit_refs:
            continue
        if rec.signature not in (b"REFR", b"ACHR"):
            continue
        info = ref_fields(rec, bucket, names)
        info["cell"] = cell_id
        info["world"] = world_id
        cell = current_cells.get(cell_id)
        if cell is None:
            continue
        if world_id and world_id not in worlds and not interiors:
            continue
        if wanted and world_id and worlds.get(world_id, {}).get("edid", "").lower() != wanted:
            continue
        cell["refs"].append(info)
        n_refs += 1

    payload = {
        "plugin": path.name,
        "cell_size": CELL_SIZE,
        "worlds": list(worlds.values()),
        "interiors": interiors_out if interiors else [],
    }
    attach_overlay_blocks(payload, path)
    return payload


def extract_planet(path: Path, edid: str, names: dict[int, str] | None = None) -> dict:
    """PNDT overlay pins + biome paints. CNAM is (lat double, lon double, WRLD)."""
    names = names or {}
    from index import load_index, read_record  # noqa: PLC0415

    entry = next((e for e in load_index(path) if e.sig == "PNDT" and e.edid == edid), None)
    if entry is None:
        raise SystemExit(f"PNDT {edid} not in {path.name}")
    planet = read_record(path, entry)
    overlays = []
    biomes = []
    tree = 0
    pccc_len = 0
    model = ""
    unique = False
    space_cell = ""
    body = None
    name = ""
    for sub in planet.subs:
        if sub.tag == b"CNAM" and len(sub.data) >= 20 and len(sub.data) != 1:
            off = 0
            while off + 20 <= len(sub.data):
                lat, lon, fid = struct.unpack_from("<ddI", sub.data, off)
                overlays.append({
                    "lat": lat,
                    "lon": lon,
                    "lat_deg": math.degrees(lat),
                    "lon_deg": math.degrees(lon),
                    "world": fid,
                    "edid": names.get(fid, ""),
                })
                off += 20
        elif sub.tag == b"PPBD" and len(sub.data) >= 8:
            biom = _u32(sub.data[:4])
            chance = _f32(sub.data[4:8])
            biomes.append({"biome": biom, "edid": names.get(biom, ""), "chance": chance, "size": len(sub.data)})
        elif sub.tag == b"FNAM" and len(sub.data) == 4:
            tree = _u32(sub.data)
        elif sub.tag == b"PCCC":
            pccc_len = len(sub.data)
        elif sub.tag == b"MODL":
            model = _zstr(sub.data)
        elif sub.tag == b"ANAM":
            name = _zstr(sub.data)
        elif sub.tag == b"CNAM" and len(sub.data) == 1:
            body = sub.data[0]
        elif sub.tag == b"DNAM":
            n = struct.unpack_from("<I", sub.data, 0)[0]
            if n:
                space_cell = sub.data[4 : 4 + n].split(b"\x00", 1)[0].decode("utf-8", "replace")
            if 4 + n < len(sub.data):
                unique = bool(sub.data[4 + n])
    houdini = False
    pccc = planet.sub(b"PCCC") or b""
    houdini_info = {}
    if b"HoudiniDataComponent" in pccc or b"houdini" in model.lower().encode():
        houdini = True
        from sfform import parse_houdini_pccc  # noqa: PLC0415

        houdini_info = parse_houdini_pccc(pccc)
    return {
        "edid": planet.editor_id,
        "form_id": planet.form_id,
        "name": name,
        "body_type": body,
        "space_cell": space_cell,
        "unique_cell": unique,
        "surface_tree": tree,
        "surface_tree_edid": names.get(tree, ""),
        "model": model,
        "houdini": houdini,
        "houdini_idx": houdini_info.get("component_idx", ""),
        "houdini_hda": houdini_info.get("hda_path", ""),
        "houdini_asset": houdini_info.get("asset_name", ""),
        "pccc_bytes": pccc_len,
        "overlays": overlays,
        "biomes": biomes,
    }


def edid_map(path: Path) -> dict[int, str]:
    from index import load_index  # noqa: PLC0415

    return {e.form_id: e.edid for e in load_index(path) if e.edid}


# --------------------------------------------------------------------------
# HTML — CK Cell View layout + top-down overlay grid
# --------------------------------------------------------------------------

HTML = r"""<!doctype html>
<html lang="en">
<meta charset="utf-8">
<title>Cell View — __TITLE__</title>
<style>
  :root { color-scheme: dark; --bg:#1c1c1c; --panel:#252525; --line:#3a3a3a;
          --text:#d8d8d8; --muted:#8a8a8a; --accent:#c4a35a;
          --persist:#6ea8ff; --temp:#c8c8c8; --distant:#9b7ed9; }
  * { box-sizing: border-box; }
  body { margin:0; font: 12px/1.35 Consolas, "Cascadia Mono", monospace;
         background:var(--bg); color:var(--text); height:100vh; display:flex; flex-direction:column; }
  header { padding:8px 12px; border-bottom:1px solid var(--line); display:flex; gap:16px; align-items:baseline; }
  header h1 { font-size:14px; font-weight:600; margin:0; color:var(--accent); }
  header span { color:var(--muted); }
  main { flex:1; display:grid; grid-template-columns: 300px 1fr 360px; min-height:0; }
  aside { border-right:1px solid var(--line); display:flex; flex-direction:column; min-height:0; background:var(--panel); }
  aside.right { border-right:0; border-left:1px solid var(--line); }
  .toolbar { padding:6px 8px; border-bottom:1px solid var(--line); display:flex; flex-wrap:wrap; gap:6px; align-items:center; }
  label { color:var(--muted); }
  input, select, button { background:#111; color:var(--text); border:1px solid var(--line); padding:2px 6px; font:inherit; }
  button { cursor:pointer; }
  table { width:100%; border-collapse:collapse; font-size:11px; }
  th, td { padding:3px 6px; text-align:left; border-bottom:1px solid var(--line); white-space:nowrap; }
  th { color:var(--muted); font-weight:500; position:sticky; top:0; background:var(--panel); }
  tr.sel { background:#3a3220; }
  tr:hover { background:#2a2a2a; cursor:pointer; }
  .scroll { overflow:auto; flex:1; }
  #mapwrap { position:relative; overflow:hidden; background:#111; }
  svg { display:block; width:100%; height:100%; }
  .legend { position:absolute; right:8px; bottom:8px; background:var(--panel); padding:6px 8px;
            border:1px solid var(--line); color:var(--muted); max-width:280px; }
</style>
<body>
<header>
  <h1>Cell View</h1>
  <span>__PLUGIN__</span>
  <span>__SUMMARY__</span>
  <span>CK 175.json + top-down Render Window analog</span>
</header>
<main>
  <aside>
    <div class="toolbar">
      <label>World Space</label>
      <input id="wfilter" placeholder="filter" size="10">
      <select id="world"></select>
    </div>
    <div class="toolbar">
      <label>X</label><input id="gx" size="3">
      <label>Y</label><input id="gy" size="3">
      <button id="go">Go</button>
      <label><input type="checkbox" id="loadedtop"> Loaded at top</label>
    </div>
    <div class="toolbar"><label>Cell Filter</label><input id="cfilter" placeholder="editor id / name"></div>
    <div class="scroll"><table><thead><tr>
      <th>Editor ID</th><th>Form ID</th><th>Name</th><th>X</th><th>Y</th><th>Refs</th>
    </tr></thead><tbody id="cells"></tbody></table></div>
  </aside>
  <div id="mapwrap">
    <svg id="map" viewBox="-200 -200 500 500"></svg>
    <div class="legend">100 units / cell (Starfield, not Skyrim 4096). Click a tile or a ref. Blue = persistent, grey = temporary.</div>
  </div>
  <aside class="right">
    <div class="toolbar">
      <label>Filter</label><input id="rfilter" placeholder="editor id / base">
      <label><input type="checkbox" id="visibleonly"> Visible Only</label>
    </div>
    <div class="scroll"><table><thead><tr>
      <th>Editor ID</th><th>Form ID</th><th>Base</th><th>X</th><th>Y</th><th>Z</th><th>Bucket</th>
    </tr></thead><tbody id="refs"></tbody></table></div>
  </aside>
</main>
<script>
const DATA = __JSON__;
let world = DATA.worlds[0] || null;
let cell = null;
let refSel = null;

function hex(n){ return (n>>>0).toString(16).toUpperCase().padStart(8,'0'); }
function fillWorlds(){
  const sel = document.getElementById('world');
  const q = (document.getElementById('wfilter').value||'').toLowerCase();
  const cur = sel.value;
  sel.innerHTML = '';
  (DATA.worlds||[]).forEach((w,i)=>{
    const label = w.edid || ('WRLD '+hex(w.form_id));
    if (q && !label.toLowerCase().includes(q)) return;
    const o=document.createElement('option');
    o.value=i; o.textContent = label;
    sel.appendChild(o);
  });
  if (DATA.interiors && DATA.interiors.length){
    const o=document.createElement('option');
    o.value='int'; o.textContent = '(interiors)';
    sel.appendChild(o);
  }
  if ([...sel.options].some(o=>o.value===cur)) sel.value = cur;
}
function cellsOf(){
  if (!world) return DATA.interiors||[];
  return world.cells||[];
}
function isPersistGrid(c){
  return c.grid && c.grid[0] === 2147483647;
}
function draw(){
  const svg = document.getElementById('map');
  const cs = DATA.cell_size || 100;
  const cells = cellsOf();
  const focus = cell ? [cell] : cells;
  let minx=-200, miny=-200, maxx=300, maxy=300;
  if (world && world.min && world.max && world.min[0] < world.max[0]){
    minx = world.min[0]; miny = world.min[1];
    maxx = world.max[0]; maxy = world.max[1];
  } else {
    const xs=[], ys=[];
    focus.forEach(c=>{
      (c.refs||[]).forEach(r=>{ xs.push(r.x); ys.push(r.y); });
      if (c.grid && c.grid[0]!==2147483647){
        xs.push(c.grid[0]*cs, (c.grid[0]+1)*cs);
        ys.push(c.grid[1]*cs, (c.grid[1]+1)*cs);
      }
    });
    if (xs.length){ minx=Math.min(...xs)-20; maxx=Math.max(...xs)+20; miny=Math.min(...ys)-20; maxy=Math.max(...ys)+20; }
  }
  const pad = 20;
  svg.setAttribute('viewBox', `${minx-pad} ${-(maxy+pad)} ${maxx-minx+2*pad} ${maxy-miny+2*pad}`);
  let g = '';
  if (world){
    const gx0 = Math.floor(minx/cs), gx1 = Math.ceil(maxx/cs)-1;
    const gy0 = Math.floor(miny/cs), gy1 = Math.ceil(maxy/cs)-1;
    for (let x=gx0; x<=gx1; x++){
      for (let y=gy0; y<=gy1; y++){
        const sel = cell && cell.grid && cell.grid[0]===x && cell.grid[1]===y;
        g += `<rect data-gx="${x}" data-gy="${y}" x="${x*cs}" y="${-y*cs-cs}" width="${cs}" height="${cs}" fill="${sel?'#3a4a32':'#1a1a1a'}" stroke="#333" stroke-width="0.6"/>`;
        g += `<text x="${x*cs+4}" y="${-y*cs-cs+12}" fill="#666" font-size="8" pointer-events="none">${x},${y}</text>`;
      }
    }
  }
  const named = !world && cell && (cell.refs||[]).length <= 40;
  cells.forEach(c=>{
    if (cell && c.form_id!==cell.form_id && !world) return;
    (c.refs||[]).forEach(r=>{
      if (r.disabled && document.getElementById('visibleonly').checked) return;
      const col = r.bucket==='persistent' ? '#6ea8ff' : r.bucket==='distant' ? '#9b7ed9' : '#c8c8c8';
      const hot = refSel && refSel.form_id===r.form_id;
      const rsz = hot ? 4.2 : ((cell && c.form_id===cell.form_id) ? 2.8 : 1.4);
      const label = r.edid || r.base_edid || hex(r.form_id);
      g += `<circle cx="${r.x}" cy="${-r.y}" r="${rsz}" fill="${col}" stroke="${hot?'#c4a35a':'none'}" stroke-width="1.2" data-id="${r.form_id}"><title>${label}</title></circle>`;
      if (named && r.edid){
        g += `<text x="${r.x+5}" y="${-r.y-4}" fill="#8a8a8a" font-size="7">${r.edid.replace(/^Arc_(REFR|ACHR)_/,'')}</text>`;
      }
    });
  });
  svg.innerHTML = g;
  const leg = document.querySelector('.legend');
  if (leg){
    const ov = world && world.overlay;
    const extra = ov && (ov.btd || ov.surface_block_edid)
      ? (' Overlay ' + (ov.surface_block_edid||'') + ' → ' + (ov.btd || hex(ov.surface_block)))
      : '';
    leg.textContent = '100 units / cell (Starfield, not Skyrim 4096). Click a tile or a ref. Blue = persistent, grey = temporary.' + extra;
  }
}
function renderCells(){
  const q = (document.getElementById('cfilter').value||'').toLowerCase();
  const tb = document.getElementById('cells');
  tb.innerHTML = '';
  let rows = cellsOf().slice();
  if (document.getElementById('loadedtop').checked && cell){
    rows = [cell, ...rows.filter(c=>c.form_id!==cell.form_id)];
  }
  rows.forEach(c=>{
    const ed = (c.edid||'').toLowerCase();
    const nm = (c.full||'').toLowerCase();
    if (q && !ed.includes(q) && !nm.includes(q) && hex(c.form_id).toLowerCase().indexOf(q)<0) return;
    const tr = document.createElement('tr');
    if (cell && cell.form_id===c.form_id) tr.className='sel';
    const persist = isPersistGrid(c);
    const gx = persist ? 'P' : (c.grid ? c.grid[0] : '');
    const gy = persist ? 'P' : (c.grid ? c.grid[1] : '');
    tr.innerHTML = `<td>${c.edid||'(unnamed)'}</td><td>${hex(c.form_id)}</td><td>${c.full||''}</td><td>${gx}</td><td>${gy}</td><td>${(c.refs||[]).length}</td>`;
    tr.onclick = ()=>{ cell=c; refSel=null; if(c.grid && !persist){ document.getElementById('gx').value=c.grid[0]; document.getElementById('gy').value=c.grid[1]; } renderCells(); renderRefs(); draw(); };
    tb.appendChild(tr);
  });
}
function renderRefs(){
  const q = (document.getElementById('rfilter').value||'').toLowerCase();
  const vis = document.getElementById('visibleonly').checked;
  const tb = document.getElementById('refs');
  tb.innerHTML = '';
  const list = cell ? (cell.refs||[]) : [];
  list.forEach(r=>{
    if (vis && r.disabled) return;
    const ed=(r.edid||'').toLowerCase();
    const be=(r.base_edid||'').toLowerCase();
    if (q && !ed.includes(q) && !be.includes(q) && hex(r.form_id).toLowerCase().indexOf(q)<0 && hex(r.base).toLowerCase().indexOf(q)<0) return;
    const tr=document.createElement('tr');
    if (refSel && refSel.form_id===r.form_id) tr.className='sel';
    tr.innerHTML = `<td>${r.edid||''}</td><td>${hex(r.form_id)}</td><td>${r.base_edid||hex(r.base)}</td><td>${r.x.toFixed(1)}</td><td>${r.y.toFixed(1)}</td><td>${r.z.toFixed(1)}</td><td>${r.bucket}</td>`;
    tr.onclick = ()=>{ refSel=r; renderRefs(); draw(); };
    tb.appendChild(tr);
  });
}
document.getElementById('world').onchange = (e)=>{
  const v=e.target.value;
  refSel=null;
  if (v==='int'){ world=null; cell=(DATA.interiors||[])[0]||null; }
  else { world=DATA.worlds[+v]; cell=(world.cells||[]).find(c=>c.edid) || (world.cells||[])[0] || null; }
  renderCells(); renderRefs(); draw();
};
document.getElementById('wfilter').oninput = fillWorlds;
document.getElementById('cfilter').oninput = renderCells;
document.getElementById('rfilter').oninput = renderRefs;
document.getElementById('visibleonly').onchange = ()=>{ renderRefs(); draw(); };
document.getElementById('loadedtop').onchange = renderCells;
document.getElementById('go').onclick = ()=>{
  const x=+document.getElementById('gx').value, y=+document.getElementById('gy').value;
  cell = cellsOf().find(c=>c.grid && c.grid[0]===x && c.grid[1]===y) || cell;
  refSel=null;
  renderCells(); renderRefs(); draw();
};
document.getElementById('map').addEventListener('click', (ev)=>{
  const t = ev.target;
  if (t.dataset && t.dataset.id){
    const id = +t.dataset.id;
    const pool = [];
    cellsOf().forEach(c => (c.refs||[]).forEach(r => pool.push([c,r])));
    const hit = pool.find(([,r]) => r.form_id === id);
    if (hit){ cell=hit[0]; refSel=hit[1]; renderCells(); renderRefs(); draw(); }
    return;
  }
  if (t.dataset && t.dataset.gx !== undefined){
    const x=+t.dataset.gx, y=+t.dataset.gy;
    document.getElementById('gx').value=x;
    document.getElementById('gy').value=y;
    cell = cellsOf().find(c=>c.grid && c.grid[0]===x && c.grid[1]===y) || cell;
    refSel=null;
    renderCells(); renderRefs(); draw();
  }
});
fillWorlds();
if (DATA.worlds && DATA.worlds[0]) {
  world=DATA.worlds[0];
  const cells=world.cells||[];
  cell=cells.find(c=>c.edid)
    || cells.find(c=>c.grid && c.grid[0]===0 && c.grid[1]===0)
    || cells.find(c=>c.grid && c.grid[0]!==2147483647)
    || cells[0] || null;
} else { world=null; cell=(DATA.interiors||[])[0]||null; }
if (cell && cell.grid && cell.grid[0]!==2147483647){
  document.getElementById('gx').value=cell.grid[0];
  document.getElementById('gy').value=cell.grid[1];
}
renderCells(); renderRefs(); draw();
</script>
</body>
</html>
"""


def write_html(payload: dict, dest: Path) -> None:
    worlds = payload.get("worlds") or []
    interiors = payload.get("interiors") or []
    n_cells = sum(len(w.get("cells") or []) for w in worlds) + len(interiors)
    n_refs = 0
    for w in worlds:
        for c in w.get("cells") or []:
            n_refs += len(c.get("refs") or [])
    for c in interiors:
        n_refs += len(c.get("refs") or [])
    title = worlds[0]["edid"] if worlds else (interiors[0]["edid"] if interiors else "map")
    html = (
        HTML.replace("__TITLE__", title)
        .replace("__PLUGIN__", payload.get("plugin", ""))
        .replace("__SUMMARY__", f"{len(worlds)} worlds · {n_cells} cells · {n_refs} refs")
        .replace("__JSON__", json.dumps(payload, separators=(",", ":")))
    )
    dest.write_text(html, encoding="utf-8")


def write_planet_html(planet: dict, dest: Path) -> None:
    pins = planet.get("overlays") or []
    biomes = planet.get("biomes") or []
    rows = "".join(
        f"<tr><td>{p.get('edid') or hex(p['world'])}</td>"
        f"<td>{p['lat_deg']:.2f}</td><td>{p['lon_deg']:.2f}</td></tr>"
        for p in pins
    )
    biom = "".join(
        f"<tr><td>{b.get('edid') or hex(b['biome'])}</td><td>{b['chance']:.0f}%</td></tr>"
        for b in biomes
    )
    circles = "".join(
        f'<circle cx="{p["lon_deg"]}" cy="{-p["lat_deg"]}" r="3" fill="#c4a35a">'
        f'<title>{p.get("edid","")}</title></circle>'
        for p in pins
    )
    dest.write_text(
        f"""<!doctype html><html><meta charset=utf-8>
<title>Planet map — {planet['edid']}</title>
<style>
 body{{margin:0;background:#1c1c1c;color:#d8d8d8;font:12px Consolas,monospace}}
 header{{padding:8px 12px;border-bottom:1px solid #3a3a3a;color:#c4a35a}}
 main{{display:grid;grid-template-columns:1fr 280px;height:calc(100vh - 36px)}}
 svg{{width:100%;height:100%;background:#111}}
 aside{{border-left:1px solid #3a3a3a;overflow:auto;padding:8px}}
 table{{width:100%;border-collapse:collapse}} td,th{{padding:3px 6px;border-bottom:1px solid #3a3a3a;text-align:left}}
 .muted{{color:#8a8a8a}}
</style>
<header>Planet map · {planet.get('name') or planet['edid']} ·
 unique_cell={planet.get('unique_cell')} space={planet.get('space_cell') or '—'} ·
 tree={planet.get('surface_tree_edid') or 'none'} · houdini={planet.get('houdini')}</header>
<main>
<svg viewBox="-180 -90 360 180">
  <rect x="-180" y="-90" width="360" height="180" fill="#15202a"/>
  <line x1="-180" y1="0" x2="180" y2="0" stroke="#333"/><line x1="0" y1="-90" x2="0" y2="90" stroke="#333"/>
  {circles}
</svg>
<aside>
<p class=muted>PNDT.CNAM overlays (lat/lon degrees). CK stores radians.</p>
<table><tr><th>World</th><th>Lat</th><th>Lon</th></tr>{rows or '<tr><td colspan=3>none</td></tr>'}</table>
<p class=muted>PPBD biomes</p>
<table><tr><th>Biome</th><th>Chance</th></tr>{biom or '<tr><td colspan=2>none</td></tr>'}</table>
<p class=muted>Houdini PCCC {planet.get('pccc_bytes') or 0} bytes<br>
idx={planet.get('houdini_idx') or '—'}<br>
{planet.get('houdini_asset') or ''}<br>
{planet.get('houdini_hda') or planet.get('model') or ''}</p>
</aside></main></html>
""",
        encoding="utf-8",
    )


def cmd_dump(args: argparse.Namespace) -> int:
    plugin = Path(args.plugin) if args.plugin else MASTER
    if not plugin.is_absolute():
        plugin = ROOT / plugin
    names = {}
    if args.planet:
        names = edid_map(plugin)
        planet = extract_planet(plugin, args.planet, names)
        json_path = OUT_DIR / f"map_{planet['edid']}.json"
        html_path = OUT_DIR / f"map_{planet['edid']}.html"
        json_path.write_text(json.dumps(planet, indent=2) + "\n", encoding="utf-8")
        write_planet_html(planet, html_path)
        print(f"planet {planet['edid']}  overlays={len(planet['overlays'])}  biomes={len(planet['biomes'])}")
        print(f"  {json_path}")
        print(f"  {html_path}")
        return 0

    payload = extract_plugin(
        plugin,
        world_edid=args.world,
        interiors=args.interiors,
        limit_refs=args.limit,
    )
    stem = args.world or ("interiors" if args.interiors else plugin.stem)
    json_path = OUT_DIR / f"map_{stem}.json"
    html_path = OUT_DIR / f"map_{stem}.html"
    json_path.write_text(json.dumps(payload, indent=2) + "\n", encoding="utf-8")
    write_html(payload, html_path)
    n_w = len(payload["worlds"])
    n_c = sum(len(w["cells"]) for w in payload["worlds"]) + len(payload["interiors"])
    n_r = sum(len(c["refs"]) for w in payload["worlds"] for c in w["cells"])
    n_r += sum(len(c["refs"]) for c in payload["interiors"])
    print(f"{plugin.name}: {n_w} worlds  {n_c} cells  {n_r} refs")
    blocks = payload.get("surface_blocks") or []
    if blocks:
        print(f"  surface blocks {len(blocks)}")
        for b in blocks[:12]:
            print(f"    {b.get('edid','')}  {b.get('btd','')}")
        if len(blocks) > 12:
            print(f"    ... {len(blocks) - 12} more")
    print(f"  {json_path}")
    print(f"  {html_path}")
    return 0


def cmd_html(args: argparse.Namespace) -> int:
    src = Path(args.json) if args.json else sorted(OUT_DIR.glob("map_*.json"))[-1]
    payload = json.loads(src.read_text(encoding="utf-8"))
    dest = Path(args.out) if args.out else src.with_suffix(".html")
    if "overlays" in payload and "worlds" not in payload:
        write_planet_html(payload, dest)
    else:
        write_html(payload, dest)
    print(dest)
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("dump", help="plugin -> JSON + HTML Cell View")
    p.add_argument("--plugin", help="plugin path (default Starfield.esm)")
    p.add_argument("--world", help="WRLD editor ID")
    p.add_argument("--interiors", action="store_true", help="include top-level interior CELLs")
    p.add_argument("--planet", help="PNDT editor ID (lat/lon overlay map)")
    p.add_argument("--limit", type=int, default=4000, help="max refs")
    h = sub.add_parser("html", help="last (or given) JSON -> HTML")
    h.add_argument("--json")
    h.add_argument("--out")
    args = ap.parse_args()
    if args.cmd == "dump":
        return cmd_dump(args)
    if args.cmd == "html":
        return cmd_html(args)
    return 2


if __name__ == "__main__":
    sys.exit(main())
