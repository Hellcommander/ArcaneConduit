"""Inject Adaptive Magi-Tech mech NPCs from OpenStarbound Form JSON.

Does not --rebuild. New EditorIDs only. No GBFM clones (those hung the
previous assets inject). Segmented forms get FLP Seg_* + cockpit mount.
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import json
import re
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from plugin_doc import PluginDocument, inject_factory_records, resolve_plugin  # noqa: E402
from sfplugin import validate_plugin  # noqa: E402
from sfform import (  # noqa: E402
    ACBS,
    NPC_RESPAWN,
    NPC_UNIQUE,
    _kwda,
    cobj,
    from_record,
    misc,
    npc_from_record,
    patch,
)

STARFIELD = sfpaths.GAME_ROOT
MAGITECH = sfpaths.location("openstarbound_magitech")
MECH_DIR = MAGITECH / "Data" / "Config" / "Mechs"
SEG_CANON = MAGITECH / "Data" / "Config" / "SegmentedMechs"
SET_FILE = MECH_DIR / "MagitechAdaptiveMechSet.json"

FLP_DIRS = [
    STARFIELD / "Data" / "SFSE" / "Plugins" / "MadScience" / "Segments",
    STARFIELD / "SFCoreFixes" / "plugins" / "CreatureMount" / "Segments",
]
JSON_OUT = STARFIELD / "Data" / "SFSE" / "Plugins" / "MadScience" / "MagiTechMechs.json"


def pascal(ident: str) -> str:
    parts = re.findall(r"[A-Z]?[a-z0-9]+|[A-Z]+(?![a-z])", ident)
    if not parts:
        return ident[:1].upper() + ident[1:]
    return "".join(p[:1].upper() + p[1:] for p in parts)


def load_json(path: Path) -> dict:
    return json.loads(path.read_text(encoding="utf-8"))


def form_path(rel: str) -> Path:
    rel = rel.replace("\\", "/").lstrip("/")
    if rel.lower().startswith("data/"):
        rel = rel[5:]
    return MAGITECH / "Data" / rel


def overlay_segments(form_id: str, form: dict) -> dict:
    """Canonical SegmentedMechs/*.json wins on matching id."""
    for cand in SEG_CANON.glob("*Mech.json"):
        if cand.name == "SegmentedMechSystem.json":
            continue
        doc = load_json(cand)
        cid = str(doc.get("id") or cand.stem.replace("Mech", "")).lower()
        if cid == form_id.lower():
            segs = doc.get("segments") or doc.get("segmentList")
            if isinstance(segs, list) and segs:
                form = dict(form)
                form["segments"] = {
                    "enabled": True,
                    "segmentList": segs,
                    "totalHealth": doc.get("totalHealth") or form.get("segments", {}).get("totalHealth"),
                    "totalMass": doc.get("totalMass") or form.get("segments", {}).get("totalMass"),
                }
            break
    return form


def donor_key(form: dict) -> str:
    loc = str((form.get("locomotion") or {}).get("type") or "").lower()
    tags = " ".join(str(t) for t in (form.get("tags") or [])).lower()
    if loc in {"fly", "aerial"} or "aerial" in tags or "flight" in tags:
        return "sporeflier"
    if loc in {"hover", "snake", "wave"} or "serpent" in tags or "serpentine" in tags:
        return "hydromeycel"
    return "ironshell"


def health_of(form: dict, chassis_hp: float) -> int:
    segs = form.get("segments") or {}
    hp = segs.get("totalHealth")
    if hp:
        return min(0xFFFF, int(hp))
    armor = float((form.get("stats") or {}).get("armorMult") or 1.0)
    cap = int(form.get("levelCap") or 8)
    return min(0xFFFF, int(chassis_hp * armor * (0.7 + cap * 0.04)))


def speed_of(form: dict, chassis_speed: float) -> float:
    loc = form.get("locomotion") or {}
    raw = float(loc.get("maxSpeed") or chassis_speed)
    mult = float((form.get("stats") or {}).get("speedMult") or 1.0)
    return max(120.0, min(420.0, raw * mult * 40.0))


def bind_ability(name: str, spec: dict) -> dict | None:
    if not isinstance(spec, dict):
        return None
    kind = str(spec.get("type") or "press").lower()
    if kind == "passive":
        return None
    action = str(spec.get("inputAction") or "")
    if action and not action.startswith("mechFormAbility"):
        return None
    mana = float(spec.get("manaCost") or spec.get("manaDrain") or 10.0)
    cd = float(spec.get("cooldown") or 1.0)
    key = name.lower()
    if any(s in key for s in ("heal", "reforge", "repair", "reabsorb", "mend")):
        module, spell = "repair", "Arc_Spell_RepairSphere"
    elif any(s in key for s in ("web", "chain", "constrict", "snare")):
        module, spell = "hostOfChains", "Arc_Spell_HostOfChains"
    elif any(s in key for s in ("vine", "poison", "acid")):
        module, spell = "vineOrb", "Arc_Spell_CausticVineOrb"
    elif any(s in key for s in ("blade", "spin", "cyclone", "array", "volley", "saw")):
        module, spell = "saw", "Arc_Spell_Sawring"
    elif any(s in key for s in ("breath", "flame", "fire", "burn")):
        module, spell = "dragonBreath", "Arc_Spell_DragonBreath"
    elif any(s in key for s in ("dash", "jet", "boost", "thrust", "lunge")):
        module, spell = "boost", "Arc_Spell_Packdash"
    elif any(s in key for s in ("void", "blink", "teleport", "phase", "warp", "pulse", "emp")):
        module, spell = "shrinkwarp", "Arc_Spell_Shrinkwarp"
    elif any(s in key for s in ("trap", "mine")):
        module, spell = "device", "Arc_Spell_Tripcharge"
    elif any(s in key for s in ("shard", "drone", "swarm", "spawn")):
        module, spell = "device", "Arc_Spell_Loiterbit"
    else:
        module, spell = "dragonBreath", "Arc_Spell_DragonBreath"
    return {
        "id": name,
        "module": module,
        "spell": spell,
        "manaCost": mana,
        "cooldown": cd,
        "hold": kind == "hold",
    }


def abilities_of(form: dict) -> list[dict]:
    block = form.get("abilities") or {}
    ranked: list[tuple[int, dict]] = []
    for name, spec in block.items():
        if name == "passiveManaDrain" or not isinstance(spec, dict):
            continue
        bound = bind_ability(name, spec)
        if not bound:
            continue
        action = str(spec.get("inputAction") or "mechFormAbility")
        rank = 1
        if action.endswith("2"):
            rank = 2
        elif action.endswith("3"):
            rank = 3
        ranked.append((rank, bound))
    ranked.sort(key=lambda p: p[0])
    return [b for _, b in ranked[:3]]


def cockpit_index(segs: list) -> int:
    for i, seg in enumerate(segs):
        if str(seg.get("type") or "").lower() == "cockpit":
            return i
    return 0


def write_flp(npc_edid: str, form: dict, speed: float) -> None:
    segs = (form.get("segments") or {}).get("segmentList") or []
    cockpit = cockpit_index(segs) if segs else 0
    doc: dict = {
        "comment": (
            f"Magi-Tech {form.get('id')} cockpit. "
            "Temp donor mesh until unique TRELLIS MULTI_MESH."
        ),
        "mount": {
            "node": f"Seg_{cockpit:02d}" if segs else "COM",
            "offsetZ": 18.0 if segs else 22.0,
            "speed": speed,
        },
    }
    if segs:
        rows = []
        for i, seg in enumerate(segs):
            row = {
                "id": str(seg.get("id") or f"seg{i}"),
                "node": f"Seg_{i:02d}",
                "hp": int(seg.get("health") or 80),
                "group": str(seg.get("type") or "body"),
            }
            if i == cockpit:
                row["mount"] = True
            rows.append(row)
        doc["segments"] = rows
    text = json.dumps(doc, indent=2) + "\n"
    name = f"{npc_edid}.flp.json"
    for folder in FLP_DIRS:
        folder.mkdir(parents=True, exist_ok=True)
        (folder / name).write_text(text, encoding="utf-8")


def _fvpa_rows(raw: bytes) -> list[tuple[int, int]]:
    rows = []
    for i in range(0, len(raw), 12):
        fid, qty, _extra = struct.unpack_from("<III", raw, i)
        rows.append((fid, qty))
    return rows


def main() -> int:
    kit = load_json(SET_FILE)
    chassis = kit.get("baseChassis") or {}
    xform = kit.get("transformation") or {}
    print(f"set {kit.get('systemName')} forms {len(kit.get('forms') or [])}", flush=True)

    path = resolve_plugin()
    print(f"loading {path}", flush=True)
    doc = PluginDocument.load(path)
    live = doc.by_edid()
    print(f"EDIDs {len(live)} next_obj {doc.next_object_id():#x}", flush=True)

    needed = (
        "co_Arc_Weap_MagitechLauncher",
        "Arc_NPC_HydromeycelMistCrawler",
        "Arc_NPC_IronShellGrazer",
        "KW_MagitechMech",
    )
    missing_src = [e for e in needed if e not in live]
    if missing_src:
        print(f"missing source {missing_src}", flush=True)
        return 1

    cobj_src = live["co_Arc_Weap_MagitechLauncher"]
    workbench = struct.unpack("<I", cobj_src.sub(b"BNAM") or b"\x00" * 4)[0]
    recipe = _fvpa_rows(cobj_src.sub(b"FVPA") or b"")
    kw_mech = live["KW_MagitechMech"].form_id
    donors = {
        "hydromeycel": live["Arc_NPC_HydromeycelMistCrawler"],
        "ironshell": live["Arc_NPC_IronShellGrazer"],
    }
    if "Arc_NPC_SporeFlier" in live:
        donors["sporeflier"] = live["Arc_NPC_SporeFlier"]
    else:
        donors["sporeflier"] = donors["hydromeycel"]

    n = [0x0101A000]
    recs: list = []

    def next_id() -> int:
        n[0] += 1
        return n[0]

    def add(r):
        recs.append(r)
        return r

    runtime_forms: list[dict] = []
    for slot in kit.get("forms") or []:
        fid = str(slot["id"])
        cfg_rel = slot.get("configFile") or f"/Data/Config/Mechs/{pascal(fid)}Form.json"
        src = form_path(str(cfg_rel))
        if not src.is_file():
            print(f"missing form json {src}", flush=True)
            return 1
        form = overlay_segments(fid, load_json(src))
        key = pascal(fid)
        npc_edid = f"Arc_NPC_MagitechMech{key}"
        donor = donors[donor_key(form)]
        hp = health_of(form, float(chassis.get("baseHealth") or 1100))
        level = int(form.get("levelCap") or 8) + 20
        speed = speed_of(form, float(chassis.get("baseSpeed") or 5.5))
        full = str(form.get("displayName") or slot.get("displayName") or key)
        desc = str(form.get("description") or slot.get("description") or full)
        segs = (form.get("segments") or {}).get("segmentList") or []
        segmented = bool((form.get("segments") or {}).get("enabled")) or bool(segs)

        acbs = ACBS.unpack(donor.sub(b"ACBS") or b"")
        flags = int(acbs.get("flags") or 0)
        flags |= NPC_UNIQUE
        flags &= ~NPC_RESPAWN
        kws = _kwda(donor) + [kw_mech]
        add(
            npc_from_record(
                donor,
                edid=npc_edid,
                form_id=next_id(),
                full=full,
                keywords=kws,
                acbs={
                    "flags": flags,
                    "level": level,
                    "calc_min": max(1, level - 8),
                    "calc_max": level + 12,
                },
                dnam={"health": hp},
            )
        )
        core = add(
            misc(
                f"Arc_Misc_MagitechMechCore{key}",
                next_id(),
                full=f"{full} Core",
                value=int(4000 + hp * 4),
                weight=4.5,
                keywords=[kw_mech],
            )
        )
        core.set_sub(b"DESC", desc.encode("utf-8") + b"\x00")
        add(
            cobj(
                f"co_Arc_Misc_MagitechMechCore{key}",
                next_id(),
                workbench=workbench,
                created=core.form_id,
                components=recipe or None,
                desc=full,
            )
        )
        write_flp(npc_edid, form, speed)
        runtime_forms.append(
            {
                "id": fid,
                "slot": int(slot.get("slotIndex") or 0),
                "npc": npc_edid,
                "core": f"Arc_Misc_MagitechMechCore{key}",
                "displayName": full,
                "role": slot.get("role") or "",
                "segmented": segmented,
                "segmentCount": len(segs),
                "speed": speed,
                "armorMult": float((form.get("stats") or {}).get("armorMult") or 1.0),
                "locomotion": str((form.get("locomotion") or {}).get("type") or ""),
                "passiveDrain": float((form.get("abilities") or {}).get("passiveManaDrain") or 0.0),
                "abilities": abilities_of(form),
            }
        )

    runtime = {
        "comment": (
            "Adaptive Magi-Tech chassis. Same vehicle, swap forms. "
            "F on foot deploys a mech core; CreatureMount boards; "
            "Essence pays transformation.manaCost; dismount recalls the core."
        ),
        "sets": [
            {
                "id": "adaptive",
                "displayName": kit.get("systemName") or "Adaptive",
                "keyword": "KW_MagitechMech",
                "manaCost": float(xform.get("manaCost") or 22.0),
                "cooldown": float(xform.get("cooldown") or 2.0),
                "animationDuration": float(xform.get("animationDuration") or 1.5),
                "startingForms": list((kit.get("progression") or {}).get("startingForms") or []),
                "forms": runtime_forms,
            }
        ],
    }
    JSON_OUT.parent.mkdir(parents=True, exist_ok=True)
    JSON_OUT.write_text(json.dumps(runtime, indent=2) + "\n", encoding="utf-8")
    print(f"wrote {JSON_OUT}", flush=True)

    missing = [r.editor_id for r in recs if r.editor_id and r.editor_id not in live]
    print(f"missing {len(missing)} of {len(recs)} authored", flush=True)
    for edid in missing:
        print(f" + {edid}", flush=True)

    print("injecting", flush=True)
    added, refs = inject_factory_records(doc, recs)
    print(f"inject returned added={added} refs={refs}", flush=True)
    dest = doc.save()
    print(f"injected {added} records + {refs} cell refs -> {dest}", flush=True)
    print(f"next_object {doc.next_object_id():#x}", flush=True)

    problems = validate_plugin(dest)
    summary = problems.pop(0) if problems and problems[0].startswith("[") else ""
    if problems:
        print(f"validate FAIL {summary}", flush=True)
        for p in problems[:20]:
            print(f"  - {p}", flush=True)
        return 1
    print(f"validate OK {summary}", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
