"""Arcane Conduit spell database: one file with every part a spell is built from.

Step 1 of the spell-DB design (2026-12-15). It reads the current sources and
writes staged files. Nothing it reads is changed:

  * spells/catalog.json        form runes, archetypes (MGEF), behaviours (KYWD)
  * ArcaneConduit.ini          [Spells] (only for the legacy rune order),
                               [Elements] [Modifiers] [Triggers] [ShotPatch]
  * schools.json, behaviours.json (ArcaneConduit/MadScience/plugins/ArcaneConduit)
  * spells/MagiTechModifiers.json, spells/SummonTames.json, spells/balance.json

Outputs (Build/Data/SFSE/Plugins/ArcaneConduit/SpellDB/):

  * components.json    projectile and impact donors
  * spell_parts.json   preset references and shared payloads and patterns
  * spells.db.json   readable form of the whole DB (also the DLL's fallback)
  * spells.acdb      the pack: chunked, zlib-compressed MessagePack, one chunk
                     per table (form runes one chunk per school), CRC-32 per
                     chunk, so a reader can inflate the chunks in parallel.

Rune ids are stable text ids ("form:Emberlance", "mod:Dense Impact") instead
of the row number. Every rune that exists today keeps a "legacyIndex" (its row
in the INI the saves were made with) for the one-time migration of saved grids.

    python tools/spell_db.py build            # write files to staging
    python tools/spell_db.py split PACK --out DIR  # export the unmodified pack

Edit spells/spell_parts.overrides.json to retain changes across builds.
Payload rows use [archetype key, magnitude, area metadata, seconds].
For example, add "spark": [["arc",12,0,2]] to payloads and assign
"form:Emberlance": {"payload":"spark"} in presets. A pattern is an
ordered list of behavior keys. Keep compatible handlers together.
A preset can override payload, pattern, school and material independently.
Editing a shared key updates all references. Use a new key to isolate edits.
Existing costs, progression, rune IDs and legacy indices remain unchanged.

    python tools/spell_db.py check            # parity with the INI + pack round trip
    python tools/spell_db.py info [pack]      # chunk table and timings

Pack layout (little endian), version 1:
    header  : magic b"ACDB", u32 version, u32 chunkCount, u32 dirBytes,
              16 bytes = first half of sha256 over the canonical DB JSON
    dir     : chunkCount x { u16 nameLen, name (utf-8), u8 codec (0 raw, 1 zlib),
              u32 rows, u64 offset, u32 storedSize, u32 rawSize, u32 crc32(raw) }
    data    : the chunks; offset is from the start of the file
    chunk   : MessagePack value. Table chunks are {"table": name, "rows": [...]};
              document chunks (balance, input, ...) hold the JSON document itself.
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import argparse
import hashlib
import json
import re
import struct
import sys
import time
import zlib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import spell_design as sd  # noqa: E402  (read-only use: spell_edid, default_life_for, emit_ini_block)

if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")

ROOT = sfpaths.GAME_ROOT
SPELLS_DIR = ROOT / "ArcaneConduit" / "spells"
PLUGIN_DIR = ROOT / "ArcaneConduit" / "MadScience" / "plugins" / "ArcaneConduit"
SRC_INI = PLUGIN_DIR / "ArcaneConduit.ini"
DATA_INI = sfpaths.SFSE_PLUGINS / "ArcaneConduit.ini"
OUT_DIR = sfpaths.STAGE_SFSE_PLUGINS / "ArcaneConduit" / "SpellDB"
PACK_NAME = "spells.acdb"
JSON_NAME = "spells.db.json"

MAGIC = b"ACDB"
VERSION = 1
SCHEMA = "arcane-conduit-spelldb"

# Art-pipeline fields: prompts and provenance used to make meshes and text.
# The game never reads them, so they stay out of the DB.
AUTHORING_ONLY = {"fx_prompt", "proj_prompt", "asset_hint", "inspired_by", "source", "starfield_seed"}


# --------------------------------------------------------------------------
# MessagePack (the subset JSON needs). nlohmann::json::from_msgpack reads it.
# --------------------------------------------------------------------------

def mp_pack(v, out: bytearray) -> None:
    if v is None:
        out.append(0xC0)
    elif v is True:
        out.append(0xC3)
    elif v is False:
        out.append(0xC2)
    elif isinstance(v, int):
        if 0 <= v <= 0x7F:
            out.append(v)
        elif -32 <= v < 0:
            out.append(v & 0xFF)
        elif 0 <= v <= 0xFFFFFFFF:
            out += struct.pack("<B", 0xCE) + struct.pack(">I", v)
        elif -0x80000000 <= v < 0:
            out += b"\xD2" + struct.pack(">i", v)
        else:
            out += b"\xD3" + struct.pack(">q", v)
    elif isinstance(v, float):
        f32 = struct.unpack(">f", struct.pack(">f", v))[0]
        if f32 == v:  # exact in float32: half the bytes, same value
            out += b"\xCA" + struct.pack(">f", v)
        else:
            out += b"\xCB" + struct.pack(">d", v)
    elif isinstance(v, str):
        b = v.encode("utf-8")
        n = len(b)
        if n < 32:
            out.append(0xA0 | n)
        elif n < 0x100:
            out += bytes((0xD9, n))
        elif n < 0x10000:
            out += b"\xDA" + struct.pack(">H", n)
        else:
            out += b"\xDB" + struct.pack(">I", n)
        out += b
    elif isinstance(v, (list, tuple)):
        n = len(v)
        if n < 16:
            out.append(0x90 | n)
        elif n < 0x10000:
            out += b"\xDC" + struct.pack(">H", n)
        else:
            out += b"\xDD" + struct.pack(">I", n)
        for x in v:
            mp_pack(x, out)
    elif isinstance(v, dict):
        n = len(v)
        if n < 16:
            out.append(0x80 | n)
        elif n < 0x10000:
            out += b"\xDE" + struct.pack(">H", n)
        else:
            out += b"\xDF" + struct.pack(">I", n)
        for k, x in v.items():
            mp_pack(str(k), out)
            mp_pack(x, out)
    else:
        raise TypeError(f"cannot pack {type(v).__name__}")


def mp_unpack(b: bytes):
    pos = 0

    def rd():
        nonlocal pos
        t = b[pos]
        pos += 1
        if t <= 0x7F:
            return t
        if t >= 0xE0:
            return t - 0x100
        if 0xA0 <= t <= 0xBF:
            return s(t & 0x1F)
        if 0x90 <= t <= 0x9F:
            return [rd() for _ in range(t & 0x0F)]
        if 0x80 <= t <= 0x8F:
            return m(t & 0x0F)
        if t == 0xC0:
            return None
        if t == 0xC2:
            return False
        if t == 0xC3:
            return True
        fmt = {0xCA: ">f", 0xCB: ">d", 0xCC: ">B", 0xCD: ">H", 0xCE: ">I", 0xCF: ">Q",
               0xD0: ">b", 0xD1: ">h", 0xD2: ">i", 0xD3: ">q"}.get(t)
        if fmt:
            n = struct.calcsize(fmt)
            val = struct.unpack_from(fmt, b, pos)[0]
            pos += n
            return val
        if t in (0xD9, 0xDA, 0xDB):
            n = {0xD9: 1, 0xDA: 2, 0xDB: 4}[t]
            ln = int.from_bytes(b[pos:pos + n], "big")
            pos += n
            return s(ln)
        if t in (0xDC, 0xDD):
            n = 2 if t == 0xDC else 4
            ln = int.from_bytes(b[pos:pos + n], "big")
            pos += n
            return [rd() for _ in range(ln)]
        if t in (0xDE, 0xDF):
            n = 2 if t == 0xDE else 4
            ln = int.from_bytes(b[pos:pos + n], "big")
            pos += n
            return m(ln)
        raise ValueError(f"msgpack type 0x{t:02X} not supported")

    def s(n):
        nonlocal pos
        v = b[pos:pos + n].decode("utf-8")
        pos += n
        return v

    def m(n):
        d = {}
        for _ in range(n):
            k = rd()
            d[k] = rd()
        return d

    v = rd()
    if pos != len(b):
        raise ValueError(f"msgpack: {len(b) - pos} trailing byte(s)")
    return v


# --------------------------------------------------------------------------
# Sources
# --------------------------------------------------------------------------

def load_json(path: Path):
    return json.loads(path.read_text(encoding="utf-8"))


def ini_sections(path: Path, names: set[str]) -> dict[str, list[tuple[str, str]]]:
    """key=value rows per section, in file order, read the way the DLL's
    GetPrivateProfileSection loop reads them: comment lines and lines without
    '=' are skipped, the first '=' splits, duplicates are kept."""
    out: dict[str, list[tuple[str, str]]] = {n: [] for n in names}
    cur = None
    for raw in path.read_text(encoding="utf-8", errors="replace").splitlines():
        line = raw.strip()
        if not line:
            continue
        if line.startswith("[") and line.endswith("]"):
            cur = line[1:-1].strip()
            continue
        if cur not in out or line.startswith((";", "#")) or "=" not in line:
            continue
        k, v = line.split("=", 1)
        out[cur].append((k.strip(), v.strip()))
    return out


def fields(value: str, n: int) -> list[str]:
    f = value.split("|")
    return [x.strip() for x in f] + [""] * max(0, n - len(f))


def num(text: str, default=None):
    text = text.strip()
    if not text:
        return default
    try:
        v = float(text)
    except ValueError:
        return default
    return int(v) if v.is_integer() and "." not in text else v


def slug(s: str) -> str:
    return re.sub(r"[^0-9a-z]+", "", s.lower())


def mkid(kind: str, name: str) -> str:
    return f"{kind}:{name}"


# --------------------------------------------------------------------------
# DB assembly
# --------------------------------------------------------------------------

def legacy_form_rows(ini_path: Path) -> list[str]:
    """SPEL EditorID of each [Spells] row, in row order = the rune index saves hold.

    Keyed by EditorID, not by the display name: 14 display names occur more
    than once (e.g. three "Chain Lightning" rows), EditorIDs are unique."""
    return [v.split("|", 1)[0].strip() for _k, v in ini_sections(ini_path, {"Spells"})["Spells"]]


def legacy_order(rows: list[tuple[str, str]]) -> dict[str, int]:
    order: dict[str, int] = {}
    for i, (k, _v) in enumerate(rows):
        order.setdefault(k, i)
    return order


def build_db(legacy_ini: Path) -> dict:
    cat = load_json(SPELLS_DIR / "catalog.json")
    meta = cat.get("meta") or {}
    mat_defaults = meta.get("material_defaults") or {}
    archetypes = cat["archetypes"]
    behaviors = cat["behaviors"]

    schools_map = load_json(PLUGIN_DIR / "schools.json")
    by_school_alias: dict[str, list[str]] = {}
    for alias, school in schools_map.items():
        by_school_alias.setdefault(school, []).append(alias)

    legacy_rows = legacy_form_rows(legacy_ini)
    legacy_forms = {e: i for i, e in reversed(list(enumerate(legacy_rows)))}

    # Same order as the INI the current generator would write, so a fresh
    # build without saves gets the same indices as today.
    current_block = sd.emit_ini_block(cat)
    current_order = {}
    for line in current_block.splitlines():
        if "=" in line and not line.startswith(";"):
            current_order.setdefault(line.split("=", 1)[1].split("|", 1)[0], len(current_order))

    # The live [Spells] rows win over the catalog: other pipelines write into
    # them directly (assets/SpellVisuals/hazards.py replaces the hazard column
    # with its own Arc_Hazd_SV_* records and does not touch catalog.json).
    # Matched by EditorID; the INI row order is the order Config sees.
    live = {}
    for i, (k, v) in enumerate(ini_sections(SRC_INI, {"Spells"})["Spells"]):
        f = fields(v, 6)
        live.setdefault(f[0], (i, k, f))

    forms = []
    for s in cat["spells"]:
        arch = archetypes[s["archetype"]]
        name = s["name"]
        edid = sd.spell_edid(s)
        aliases = sorted({name, s["id"], edid, name.replace(" ", "")} - {""})
        row = {
            "rune": mkid("form", s["id"]),
            "name": name,
            "school": s.get("school", ""),
            "archetype": s["archetype"],
            "behaviors": list(s.get("behaviors") or []),
            "behaviorKeywords": [behaviors[b]["keyword"] for b in (s.get("behaviors") or []) if b in behaviors],
            "effects": [{
                "mgef": arch["edid"],
                "magnitude": s["magnitude"],
                "area": s["area"],
                "duration": s["duration"],
            }],
            "cost": float(s["cost"]),
            "hazard": s.get("hazard", ""),
            "material": s.get("material") or mat_defaults.get(s.get("school", ""), "gel"),
            "life": round(float(s.get("life") or sd.default_life_for(s)), 2),
            "spellEditorID": edid,
            "desc": s.get("desc", ""),
            "aliases": aliases,
            "legacyIndex": legacy_forms.get(edid, -1),
            "order": current_order.get(edid, -1),
        }
        if edid in live:
            i, k, f = live[edid]
            row["name"] = k
            row["cost"] = num(f[1], row["cost"])
            row["hazard"] = f[2]
            row["material"] = f[3]
            row["school"] = f[4] or row["school"]
            row["life"] = num(f[5], row["life"])
            row["order"] = i
            if f[2] != (s.get("hazard") or ""):
                row["catalogHazard"] = s.get("hazard") or ""
        else:
            row["order"] = 100000 + row["order"]
        # Optional real delivery (design Ã‚Â§35): the DLL builds the runtime spell
        # and MGEF variants from these; catalog spells without them stay Touch.
        for key in ("delivery", "castType", "projectile", "explosion", "range"):
            if key in s:
                row[key] = s[key]
        extra = {k: v for k, v in s.items()
                 if k not in row and k not in AUTHORING_ONLY
                 and k not in {"id", "magnitude", "area", "duration"}}
        if extra:
            row["extra"] = extra
        forms.append(row)
    forms.sort(key=lambda r: r["order"])

    sec = ini_sections(SRC_INI, {"Elements", "Modifiers", "Triggers", "ShotPatch"})
    leg = ini_sections(legacy_ini, {"Elements", "Modifiers", "Triggers"})
    leg_e, leg_m, leg_t = (legacy_order(leg[n]) for n in ("Elements", "Modifiers", "Triggers"))

    # A blank INI field means "the DLL's default" (ModifierDef capacity 28,
    # TriggerDef delay 1.0 / threshold 0.25 ...), so blanks stay null here and
    # the DLL fills its own defaults, exactly as it does for the INI.
    def opt(text):
        return num(text, None) if text else None

    elements = []
    for k, v in sec["Elements"]:
        f = fields(v, 3)
        elements.append({"rune": mkid("elem", k), "name": k, "payloadSpell": f[0],
                         "costMult": opt(f[1]), "capacity": opt(f[2]),
                         "legacyIndex": leg_e.get(k, -1)})

    modifiers = []
    for k, v in sec["Modifiers"]:
        f = fields(v, 9)
        modifiers.append({"rune": mkid("mod", k), "name": k, "costMult": opt(f[0]),
                          "addSpell": f[1], "overrideSpell": f[2],
                          "extraProjectiles": opt(f[3]), "capacity": opt(f[4]),
                          "heatMult": opt(f[5]), "essenceMult": opt(f[6]),
                          "instability": opt(f[7]), "rank": f[8],
                          "legacyIndex": leg_m.get(k, -1)})

    triggers = []
    for k, v in sec["Triggers"]:
        f = fields(v, 8)
        triggers.append({"rune": mkid("trig", k), "name": k, "kind": f[0],
                         "costMult": opt(f[1]), "delay": opt(f[2]),
                         "repeats": opt(f[3]), "threshold": opt(f[4]),
                         "capacity": opt(f[5]), "consume": opt(f[6]),
                         "rank": f[7], "legacyIndex": leg_t.get(k, -1)})

    shot_names = ["material", "collisionLayer", "damageAV", "effect", "damage", "speedMult",
                  "range", "ricochet", "damageMult", "lifeScale", "bounceAdd", "knockBounce",
                  "homingBlend", "condBounce", "damageMultLo", "damageMultHi", "hollowBurstFrac"]
    shotpatch = []
    for k, v in sec["ShotPatch"]:
        f = fields(v, len(shot_names))
        row = {"name": k}
        for i, fname in enumerate(shot_names):
            if not f[i]:
                continue
            row[fname] = f[i] if i < 4 else num(f[i], f[i])
        shotpatch.append(row)

    db = {
        "schema": SCHEMA,
        "version": VERSION,
        "generatedFrom": {
            "catalog": "ArcaneConduit/spells/catalog.json",
            "ini": "ArcaneConduit/MadScience/plugins/ArcaneConduit/ArcaneConduit.ini",
            "legacyIni": str(legacy_ini.relative_to(ROOT)).replace("\\", "/"),
        },
        "materialDefaults": mat_defaults,
        "archetypes": [{"key": k, **v} for k, v in archetypes.items()],
        "behaviors": [{"key": k, **v} for k, v in behaviors.items()],
        "forms": forms,
        # Row -> rune id of the INI the saves were made with. A saved cell whose
        # display name is ambiguous (or missing) is resolved through its index here.
        "legacyForms": [mkid("form", e[len("Arc_Spell_"):] if e.startswith("Arc_Spell_") else e)
                        for e in legacy_rows],
        "elements": elements,
        "modifiers": modifiers,
        "triggers": triggers,
        "shotpatch": shotpatch,
        "schools": schools_map,
        "input": load_json(PLUGIN_DIR / "behaviours.json"),
        "magitech": load_json(SPELLS_DIR / "MagiTechModifiers.json"),
        "fluxTames": load_json(SPELLS_DIR / "SummonTames.json"),
        "balance": load_json(SPELLS_DIR / "balance.json"),
    }
    # Index: every name a cell may carry today -> rune id. A name that more
    # than one rune carries maps to "" (ambiguous): the reader must then use
    # the cell's saved index through legacyForms instead of guessing.
    index = {}
    for table in ("forms", "elements", "modifiers", "triggers"):
        for r in db[table]:
            index[r["rune"]] = r["rune"]
            for a in r.get("aliases", [r["name"]]):
                key = f"{table}/{a}"
                index[key] = r["rune"] if index.get(key, r["rune"]) == r["rune"] else ""
    from d2_disasters import dynamic_presets as disaster_presets
    from d2_knife_arts import dynamic_presets as knife_presets
    packed = {}
    from d2_components import dynamic_presets as element_presets, rift_presets, chain_presets, possess_presets, void_magic_presets, blood_presets
    for collect in (disaster_presets, knife_presets, element_presets, rift_presets, chain_presets, possess_presets, void_magic_presets, blood_presets):
        batch = collect()
        duplicate = packed.keys() & batch.keys()
        if duplicate:
            raise ValueError(f"Duplicate dynamic preset IDs: {sorted(duplicate)}")
        packed.update(batch)
    # Ship the exact portable Grid fallback as the canonical component recipe.
    astral = load_json(PLUGIN_DIR / "Templates" / "astral_fire.json")
    cell = astral["banks"][0]["cells"][0]
    key = cell["preset"]
    if key != "weave:astral_fire" or key in packed or cell["key"] != "craft:new":
        raise ValueError("Missing or conflicting Astral Fire preset identity")
    packed[key] = cell["recipe"]
    db["dynamicPresets"] = packed
    db["index"] = index
    return db


# --------------------------------------------------------------------------
# Pack
# --------------------------------------------------------------------------

TABLES = ("archetypes", "behaviors", "elements", "modifiers", "triggers", "shotpatch")
DOCS = ("schools", "input", "magitech", "fluxTames", "balance", "index", "materialDefaults", "legacyForms", "dynamicPresets")


def chunks_of(db: dict) -> list[tuple[str, object, int]]:
    out = [("meta", {k: db[k] for k in ("schema", "version", "generatedFrom")}, 0)]
    by_school: dict[str, list] = {}
    for r in db["forms"]:
        by_school.setdefault(r["school"] or "_", []).append(r)
    for school in sorted(by_school):
        rows = by_school[school]
        out.append((f"forms/{school}", {"table": "forms", "rows": rows}, len(rows)))
    for t in TABLES:
        out.append((t, {"table": t, "rows": db[t]}, len(db[t])))
    for d in DOCS:
        out.append((d, db[d], 0))
    return out


def canonical_hash(db: dict) -> bytes:
    text = json.dumps(db, sort_keys=True, ensure_ascii=False, separators=(",", ":"))
    return hashlib.sha256(text.encode("utf-8")).digest()[:16]


def write_pack(db: dict, path: Path) -> dict:
    chunks = []
    for name, value, rows in chunks_of(db):
        raw = bytearray()
        mp_pack(value, raw)
        raw = bytes(raw)
        comp = zlib.compress(raw, 9)
        codec, stored = (1, comp) if len(comp) < len(raw) else (0, raw)
        chunks.append((name, codec, rows, stored, len(raw), zlib.crc32(raw)))

    dir_bytes = sum(2 + len(n.encode()) + 1 + 4 + 8 + 4 + 4 + 4 for n, *_ in chunks)
    header = 4 + 4 + 4 + 4 + 16
    offset = header + dir_bytes
    d = bytearray()
    data = bytearray()
    for name, codec, rows, stored, raw_len, crc in chunks:
        nb = name.encode("utf-8")
        d += struct.pack("<H", len(nb)) + nb
        d += struct.pack("<BIQIII", codec, rows, offset + len(data), len(stored), raw_len, crc)
        data += stored
    assert len(d) == dir_bytes
    blob = MAGIC + struct.pack("<III", VERSION, len(chunks), dir_bytes) + canonical_hash(db) + bytes(d) + bytes(data)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(blob)
    return {"chunks": len(chunks), "bytes": len(blob), "raw": sum(c[4] for c in chunks)}


def read_dir(blob: bytes) -> tuple[bytes, list[dict]]:
    if blob[:4] != MAGIC:
        raise ValueError("not an ACDB pack")
    version, count, dir_bytes = struct.unpack_from("<III", blob, 4)
    if version != VERSION:
        raise ValueError(f"pack version {version}, reader {VERSION}")
    digest = blob[16:32]
    pos = 32
    entries = []
    for _ in range(count):
        (n,) = struct.unpack_from("<H", blob, pos)
        pos += 2
        name = blob[pos:pos + n].decode("utf-8")
        pos += n
        codec, rows, off, stored, raw, crc = struct.unpack_from("<BIQIII", blob, pos)
        pos += struct.calcsize("<BIQIII")
        entries.append(dict(name=name, codec=codec, rows=rows, offset=off, stored=stored, raw=raw, crc=crc))
    if pos != 32 + dir_bytes:
        raise ValueError("directory size mismatch")
    return digest, entries


def decode_chunk(blob: bytes, e: dict):
    data = blob[e["offset"]:e["offset"] + e["stored"]]
    raw = zlib.decompress(data) if e["codec"] == 1 else data
    if len(raw) != e["raw"] or zlib.crc32(raw) != e["crc"]:
        raise ValueError(f"chunk {e['name']}: size/CRC mismatch")
    return mp_unpack(raw)


def read_pack(path: Path, workers: int = 0) -> tuple[dict, float]:
    """Rebuild the DB dict from a pack. workers > 1 inflates chunks in parallel
    (zlib releases the GIL; the msgpack decode here does not, the DLL's will)."""
    blob = path.read_bytes()
    digest, entries = read_dir(blob)
    t0 = time.perf_counter()
    if workers > 1:
        with ThreadPoolExecutor(workers) as ex:
            values = list(ex.map(lambda e: decode_chunk(blob, e), entries))
    else:
        values = [decode_chunk(blob, e) for e in entries]
    dt = time.perf_counter() - t0
    db: dict = {}
    db.update(values[0])
    forms = []
    for e, v in zip(entries[1:], values[1:]):
        if e["name"].startswith("forms/"):
            forms.extend(v["rows"])
        elif e["name"] in TABLES:
            db[e["name"]] = v["rows"]
        else:
            db[e["name"]] = v
    forms.sort(key=lambda r: r["order"])
    db["forms"] = forms
    if canonical_hash(db) != digest:
        raise ValueError("pack content hash does not match its header")
    return db, dt


# --------------------------------------------------------------------------
# Checks
# --------------------------------------------------------------------------

def parity(db: dict, legacy_ini: Path) -> list[str]:
    """The DB must reproduce today's [Spells] rows exactly, and every INI
    row of the other rune sections must be present."""
    problems = []

    def same(a: str, b: str) -> bool:
        if a == b:
            return True
        try:
            return float(a) == float(b)
        except ValueError:
            return False

    # Against the live [Spells] rows: those are what the DLL reads today.
    live = ini_sections(SRC_INI, {"Spells"})["Spells"]
    if len(live) != len(db["forms"]):
        problems.append(f"forms: [Spells] has {len(live)} rows, DB {len(db['forms'])}")
    for (k, v), r in zip(live, db["forms"]):
        mine = [r["spellEditorID"], str(r["cost"]), r["hazard"], r["material"], r["school"], str(r["life"])]
        theirs = fields(v, 6)[:6]
        if k != r["name"] or not all(same(a, b) for a, b in zip(mine, theirs)):
            problems.append(f"form row differs:\n   ini {k}={v}\n   db  {r['name']}={'|'.join(mine)}")
    n_cat = sum(1 for r in db["forms"] if "catalogHazard" in r)
    if n_cat:
        print(f"note: {n_cat} form(s) use the INI's hazard instead of catalog.json's (SpellVisuals)")
    by_edid = {r["spellEditorID"]: r for r in db["forms"]}
    for i, e in enumerate(legacy_form_rows(legacy_ini)):
        r = by_edid.get(e)
        if r is None:
            problems.append(f"legacy rune {i} '{e}' has no DB form (saved cells would drop)")
        elif r["legacyIndex"] != i or db["legacyForms"][i] != r["rune"]:
            problems.append(f"legacy rune {i} '{e}': DB legacyIndex {r['legacyIndex']}")
    sec = ini_sections(SRC_INI, {"Elements", "Modifiers", "Triggers", "ShotPatch"})
    for t, s in (("elements", "Elements"), ("modifiers", "Modifiers"), ("triggers", "Triggers"), ("shotpatch", "ShotPatch")):
        if [k for k, _ in sec[s]] != [r["name"] for r in db[t]]:
            problems.append(f"{t}: names/order differ from [{s}]")
    runes = [r["rune"] for t in ("forms", "elements", "modifiers", "triggers") for r in db[t]]
    dup = {x for x in runes if runes.count(x) > 1}
    if dup:
        problems.append(f"duplicate rune ids: {sorted(dup)[:10]}")
    return problems


def legacy_ini_path() -> Path:
    """The INI the player's saves were made with: the installed one if present."""
    # A staged rebuild must never import spell IDs belonging to an older installation.
    if DATA_INI.is_file() and b"Arc_Behavior_Flux" in DATA_INI.read_bytes():
        return DATA_INI
    return SRC_INI


# --------------------------------------------------------------------------

def split_parts(db: dict) -> dict:
    """Use stable component keys, independent of preset order or runtime IDs."""
    effects = {a["edid"]: a["key"] for a in db["archetypes"]}
    flags = {b["keyword"]: b["key"] for b in db["behaviors"]}
    payloads, patterns, presets = {}, {}, {}
    for row in db["forms"]:
        payload = [[effects[e["mgef"]], e["magnitude"], e["area"], e["duration"]]
                   for e in row["effects"]]
        pattern = [flags[key] for key in row["behaviorKeywords"]]
        def intern(table, parts, key):
            if key in table and table[key] != parts:
                raise ValueError(f"Ambiguous spell component {key}")
            table[key] = parts
            return key
        payload_id = "+".join(":".join(map(str, effect)) for effect in payload)
        pattern_id = "+".join(pattern) or "direct"
        presets[row["rune"]] = {
            "payload": intern(payloads, payload, payload_id),
            "pattern": intern(patterns, pattern, pattern_id),
            "school": row["school"], "material": row["material"]}
    if len(presets) != len(db["forms"]):
        raise ValueError("Duplicate spell rune")
    return {"version": 1, "pack": canonical_hash(db).hex(),
            "payloads": payloads, "patterns": patterns, "presets": presets}


def authored_parts(db: dict, changes: dict) -> dict:
    doc = split_parts(db)
    if not isinstance(changes, dict) or changes.get("version") != 1 or changes.keys() - doc.keys() or "pack" in changes:
        raise ValueError("Invalid spell component override document")
    for group in ("payloads", "patterns", "presets"):
        entries = changes.get(group, {})
        if not isinstance(entries, dict):
            raise ValueError(f"Expected a map for {group}")
        for key, value in entries.items():
            if not key:
                raise ValueError(f"Empty {group} key")
            if group == "presets":
                if key not in doc[group] or not isinstance(value, dict) or value.keys() - doc[group][key].keys():
                    raise ValueError(f"Invalid preset override {key}")
                doc[group][key].update(value)
            else:
                doc[group][key] = value
    effects = {a["key"] for a in db["archetypes"]}
    flags = {b["key"] for b in db["behaviors"]}
    for key, payload in doc["payloads"].items():
        if not isinstance(payload, list) or not 1 <= len(payload) <= 12:
            raise ValueError(f"Invalid effect count in {key}")
        for row in payload:
            if (not isinstance(row, list) or len(row) != 4 or not isinstance(row[0], str) or row[0] not in effects or
                    any(type(n) not in (int, float) or not 0 <= n <= limit
                        for n, limit in zip(row[1:], (10_000_000, 1400, 60)))):
                raise ValueError(f"Invalid effect in {key}")
    for key, pattern in doc["patterns"].items():
        if (not isinstance(pattern, list) or len(pattern) > 7 or
                any(not isinstance(b, str) or b not in flags for b in pattern) or len(set(pattern)) != len(pattern)):
            raise ValueError(f"Invalid behavior pattern {key}")
    allowed = {"pattern": doc["patterns"], "payload": doc["payloads"],
               "material": {r["material"] for r in db["forms"]}, "school": {r["school"] for r in db["forms"]}}
    for key, preset in doc["presets"].items():
        for field, value in preset.items():
            if not isinstance(value, str) or value not in allowed[field]:
                raise ValueError(f"Unknown {field} for {key}")
    return doc


def write_parts(doc: dict, out: Path):
    path = out / "spell_parts.json"
    path.write_text(json.dumps(doc, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(f"{path}: {len(doc['presets'])} presets, {len(doc['payloads'])} payloads, {len(doc['patterns'])} patterns")


def cmd_split(args):
    db, _ = read_pack(Path(args.pack))
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    write_parts(split_parts(db), out)
    return 0


def cmd_build(args) -> int:
    legacy = Path(args.legacy_ini) if args.legacy_ini else legacy_ini_path()
    db = build_db(legacy)
    out = Path(args.out) if args.out else OUT_DIR
    out.mkdir(parents=True, exist_ok=True)
    parts = authored_parts(db, load_json(SPELLS_DIR / "spell_parts.overrides.json"))
    (out / JSON_NAME).write_text(json.dumps(db, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    # Keep independently editable projectile and impact donors beside the pack.
    components = SPELLS_DIR / "components.json"
    if load_json(components).get("version") != 1:
        raise ValueError("Incompatible Spell Grid component catalog")
    (out / "components.json").write_bytes(components.read_bytes())
    info = write_pack(db, out / PACK_NAME)
    write_parts(parts, out)
    print(f"legacy order from {legacy}")
    print(f"forms {len(db['forms'])}, elements {len(db['elements'])}, modifiers {len(db['modifiers'])}, "
          f"triggers {len(db['triggers'])}, shotpatch {len(db['shotpatch'])}")
    print(f"wrote {out / JSON_NAME} ({(out / JSON_NAME).stat().st_size:,} bytes)")
    print(f"wrote {out / PACK_NAME} ({info['bytes']:,} bytes, {info['chunks']} chunks, raw {info['raw']:,})")
    return 0


def cmd_check(args) -> int:
    legacy = Path(args.legacy_ini) if args.legacy_ini else legacy_ini_path()
    db = build_db(legacy)
    problems = parity(db, legacy)
    out = Path(args.out) if args.out else OUT_DIR
    expected = authored_parts(db, load_json(SPELLS_DIR / "spell_parts.overrides.json"))
    if not (out / "spell_parts.json").is_file() or load_json(out / "spell_parts.json") != expected:
        problems.append("spell_parts.json missing or stale")
    pack = out / PACK_NAME
    if pack.is_file():
        back, _ = read_pack(pack, workers=8)
        if json.dumps(back, sort_keys=True) != json.dumps(db, sort_keys=True):
            problems.append(f"{pack}: round trip differs from the sources (rebuild it)")
    else:
        problems.append(f"{pack} missing (run build)")
    for p in problems:
        print("FAIL", p)
    print("OK" if not problems else f"{len(problems)} problem(s)")
    return 1 if problems else 0


def cmd_info(args) -> int:
    pack = Path(args.pack) if args.pack else OUT_DIR / PACK_NAME
    blob = pack.read_bytes()
    digest, entries = read_dir(blob)
    print(f"{pack}: {len(blob):,} bytes, {len(entries)} chunks, hash {digest.hex()}")
    for e in entries:
        print(f"  {e['name']:<28} rows {e['rows']:>4}  {e['stored']:>8,} / {e['raw']:>8,}  {'zlib' if e['codec'] else 'raw '}")
    for w in (1, 8):
        times = [read_pack(pack, workers=w)[1] for _ in range(3)]
        print(f"  decode, {w} worker(s): best {min(times) * 1000:.1f} ms")
    return 0


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    for name in ("build", "check"):
        p = sub.add_parser(name)
        p.add_argument("--out", help=f"output folder (default {OUT_DIR})")
        p.add_argument("--legacy-ini", help="INI whose row order saved grids use (default: installed Data INI)")
    p = sub.add_parser("split", help="export editable components from an existing pack")
    p.add_argument("pack")
    p.add_argument("--out", required=True)
    p = sub.add_parser("info")
    p.add_argument("pack", nargs="?")
    args = ap.parse_args(argv)
    return {"build": cmd_build, "check": cmd_check, "info": cmd_info, "split": cmd_split}[args.cmd](args)


if __name__ == "__main__":
    raise SystemExit(main())
