"""Build the spell cannon and its parts from Arcane Conduit's own field layouts.

The JSON preserves ordered Starfield subrecords from the maintained mod. Local
references, models, labels and chamber links are supplied by the current build.
"""
import json
from pathlib import Path
import struct

from sfplugin import Record, Sub
from sfform import pack_obts

_LAYOUTS = json.loads(Path(__file__).with_suffix(".json").read_text())
# Native grip, classification, sound and display keywords from the authored weapon.
_NATIVE = (0x16759, 0x103805, 0xf4aea, 0x10c485, 0x17f13, 0x245a0, 0x2119ca,
           0x4a0a3, 0x2b714)
_PART = dict(spine="Receiver", barrel="Barrel", grip="Grip", mag="Mag",
             weave="Weave", cell="Cell", rods="Weave", focus="Weave")


def _ids(values):
    return struct.pack(f"<{len(values)}I", *values)


def _record(kind, key, form_id, values):
    layout = _LAYOUTS[key]
    rec = Record(kind, form_id, layout["flags"], bytes.fromhex(layout["version"]), b"")
    for tag, raw in layout["fields"]:
        rec.subs.append(Sub(tag.encode(), values.get(tag, bytes.fromhex(raw))))
    rec.sync()
    return rec


def weapon(form_id, model, family, sockets, *, archetype=None):
    spine, barrel, grip, mag, weave, cell, rods, focus = sockets
    points = (spine, 0x1e32c8, barrel, weave, mag, 0x329abc, 0x329abd, grip,
              0x1f076c, 0x3197c9, 0x3197e8, cell, rods, focus, 0x22499)
    tags = (*_NATIVE, family, 0x2811cf)
    if archetype:
        tags += (archetype,)
    mesh = model.encode() + bytes(1)
    return _record(b"WEAP", "Conduit", form_id, {
        "EDID": b"Arc_Weap_Conduit\x00", "MODL": mesh, "MOD4": mesh,
        "KWDA": _ids(tags), "KSIZ": _ids([len(tags)]), "APPR": _ids(points),
        "OBTS": defaults({}),
    })


def defaults(stock):
    # Retain the native quality and legendary defaults. A missing optional
    # mesh cannot leave a reference to a different weapon's stock part.
    ordered = [stock[k] for k in ("cell", "spine", "mag", "grip", "barrel", "weave") if k in stock]
    ordered.extend((0x157d47, 0x3197cb, 0x319814))
    if "sights" in stock:
        ordered.append(stock["sights"])
    return pack_obts(includes=[(fid, 0, 0, 1) for fid in ordered])


def part(kind, form_id, edid, full, desc, mesh, family, socket):
    def text(s):
        return s.encode("utf-8") + bytes(1)
    record = _record(b"OMOD", _PART[kind], form_id, {
        "EDID": text(edid), "FULL": text(full), "DESC": text(desc),
        "MODL": text(mesh), "MNAM": _ids([family]),
    })
    data = record.sub(b"DATA")
    offset = 16 + struct.unpack_from("<I", data, 10)[0]
    if data[14:offset-2] != b"TESObjectWEAP_InstanceData\x00" or data[offset:offset+4] != bytes(4):
        raise ValueError(f"Invalid attachment layout for {edid}")
    record.set_sub(b"DATA", data[:offset] + _ids([socket]) + data[offset+4:])
    return record
