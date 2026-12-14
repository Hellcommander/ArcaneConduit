"""Write the Robo-Kitten's mod table: what every object mod does, read from the plugin files (Claude, 2026-12-11).

User (2026-12-11): kitten equipment "making use of omod system of the game"; "claw equipment ... that takes melee
weapon mods"; "rescale mods on them to the cat ... as in weakening it". The kitten's items are carried, not
engine-equipped, so the engine never applies their mods; the brain (RoboKitten.cpp GearOfMod) applies a WEAKENED
copy of each fitted mod's numbers from this table. Design: ArcaneConduit/docs/ROBO_KITTEN.md "Kitten equipment".

Reads (read-only reference; other mods' records only, never their source): Starfield.esm, the official masters in
Data (BlueprintShips, Constellation, OldMars, ShatteredSpace, SFBGS*), the kitten plugin, and any --plugin given.
Later files win per EditorID. Includes (a mod that pulls a template mod's properties, as every vanilla melee
blade / handle mod does) are resolved, so a row lists what the mod really does.

Output (LF, '|' separated), default Build/Data/SFSE/Plugins/MadScience/KittenGear/mods.txt:
    #factors damage=0.40 defence=0.50 stealth=0.75        weakening factors (first guesses; edit this line to tune)
    <omod edid>|<code>|<op>|<value>|<ref edid or ->|<own index or -1>|<extra>
        op: 0 set, 1 multiply-add (value = the part above x1), 2 add. ref = the form a property names
        (damage type, actor value, enchantment). own index = the property's place in the mod's own list (Mod
        Assembly effect ids are "<edid>#<index>"); -1 = it came from an included template.
        WENC / AENC rows: value = the first effect's magnitude, extra = "<MGEF edid>:<duration>".
    @item|<slot>|<item edid>|<name>|<cost>|<bone>
    @fam|<slot>|<family>|<family name>
    @opt|<slot>|<family>|<omod edid>|<name>|<level>|<research edid or ->|<cost: edid*count;...>
        what the Kitten Dock offers. Slots 0 Claws, 1 Collar, 2 Barding, 3 Paws, 4 Pack.

    python ArcaneConduit/tools/kitten_gear_mods.py [--kitten-plugin <esm>] [--plugin <esm> ...] [--out <file>]
"""
from __future__ import annotations

import argparse
import re
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p / "sfpaths.py").is_file())
sys.path[:0] = [str(HERE), str(ROOT)]
import sfpaths  # noqa: E402
import sfplugin  # noqa: E402

FACTORS = "#factors damage=0.40 defence=0.50 stealth=0.75"
OFFICIAL = ("Starfield.esm", "Constellation.esm", "OldMars.esm", "BlueprintShips-Starfield.esm", "ShatteredSpace.esm")
SIGS = {b"OMOD", b"KYWD", b"ENCH", b"MGEF", b"AVIF", b"DMGT", b"COBJ", b"IRES", b"MISC", b"RSPJ", b"ALCH", b"BOOK"}
SKIP_CODES = ("WKEY", "AKEY", "GVAL", "AVAL", "WACV")    # keywords, item value, counters: nothing for the kitten

# Dock families: slot -> [(family name, attach point edid, OMOD edid regex)]. Vanilla melee mods exist once per
# weapon with identical templates; the CombatKnife copies stand for all of them.
FAMILIES = {
    0: [("Blade", "ap_melee_blade", r"^mod_CombatKnife_Blade_(?!Standard)"),
        ("Handle", "ap_melee_handle", r"^mod_CombatKnife_Handle_(?!Standard)"),
        ("Tuning", "ap_weapon_melee_StatUpgrade", r"^mod_wep_melee_statUpgrade_(?!None)"),
        ("Module", "Arc_ap_KittenGear_Module", r"^Arc_OMOD_KittenGear_Module_Claws_")],
    1: [("Quality", "ap_armor_Quality", r"^mod_Armor_Helmet_Quality_0[2-5]$"),
        ("Lining", "ap_armor_Slot01", r"^mod_Armor_Helmet_Slot01_(?!Null)"),
        ("Sensor", "ap_armor_Slot02", r"^mod_Armor_Helmet_Slot02_(?!Null)"),
        ("Stealth", "ap_armor_Slot04", r"^mod_Armor_Helmet_Slot04_(?!Null)"),
        ("Module", "Arc_ap_KittenGear_Module", r"^Arc_OMOD_KittenGear_Module_Collar_")],
    2: [("Quality", "ap_armor_Quality", r"^mod_Armor_Spacesuit_Quality_0[2-5]$"),
        ("Resist", "ap_armor_Slot01", r"^mod_Armor_Spacesuit_Slot01_(?!Null)"),
        ("Support", "ap_armor_Slot02", r"^mod_Armor_Spacesuit_Slot02_(?!Null)"),
        ("Plating", "ap_armor_Slot03", r"^mod_Armor_Spacesuit_Slot03_(?!Null)"),
        ("Utility", "ap_armor_Slot04", r"^mod_Armor_Spacesuit_Slot04_(?!Null)"),
        ("Module", "Arc_ap_KittenGear_Module", r"^Arc_OMOD_KittenGear_Module_Barding_")],
    3: [("Quality", "ap_armor_Quality", r"^mod_Armor_Spacesuit_Quality_0[2-5]$"),
        ("Module", "Arc_ap_KittenGear_Module", r"^Arc_OMOD_KittenGear_Module_Paws_")],
    4: [("Quality", "ap_armor_Quality", r"^mod_Armor_Backpack_Quality_0[2-5]$"),
        ("Power", "ap_armor_Slot01", r"^mod_Armor_Backpack_Slot01_(?!None)"),
        ("Support", "ap_armor_Slot02", r"^mod_Armor_Backpack_Slot02_(?!None)"),
        ("Module", "Arc_ap_KittenGear_Module", r"^Arc_OMOD_KittenGear_Module_Pack_")],
}
ITEMS = {
    0: ("Arc_WEAP_KittenGear_Claws", "Kitten Claws", "ResInorgRareTitanium*2;ResInorgCommonIron*3", "forepaws (Mount_Paw_FL/FR, future)"),
    1: ("Arc_ARMO_KittenGear_Collar", "Kitten Collar", "ResInorgCommonAluminum*3;ResInorgCommonCopper*1", "Clothing_Collar"),
    2: ("Arc_ARMO_KittenGear_Barding", "Kitten Barding", "ResInorgRareTitanium*3;ResInorgCommonAluminum*2", "Armor_Spine"),
    3: ("Arc_ARMO_KittenGear_Paws", "Kitten Paw Guards", "ResInorgCommonAluminum*2;ResOrgCommonFiber*2", "lower-leg bones (Mount_Paw_*, future)"),
    4: ("Arc_ARMO_KittenGear_Pack", "Kitten Pack", "ResInorgCommonAluminum*2;ResOrgCommonFiber*3", "Mount_BackCargo"),
}
# Armor quality comes with looted armor in the game (no recipe): the dock charges this and gates on player level.
QUALITY = {2: ("Calibrated", 10, "ResInorgCommonAluminum*4;ResInorgRareTitanium*1"),
           3: ("Refined", 25, "ResInorgRareTitanium*3;ResInorgUncommonTungsten*2"),
           4: ("Advanced", 40, "ResInorgUncommonTungsten*3;ResMfg_Tier02_PositronBattery*1"),
           5: ("Superior", 60, "ResInorgUniqueCaelumite*1;ResMfg_Tier01_ZeroWire*2")}
MODULE_COST = {1: "ResInorgCommonCopper*2;ResInorgRareTitanium*1", 2: "ResMfg_Tier01_ZeroWire*1;ResInorgUncommonTungsten*2"}
MODULE_NAMES = {"Claws_1": "Serrated Edge", "Claws_2": "Whisper Edge", "Collar_1": "Capacitor", "Collar_2": "Repair Nanites",
                "Barding_1": "Reactive Plating", "Barding_2": "Insulated Lining", "Paws_1": "Sprint Servos",
                "Paws_2": "Silent Pads", "Pack_1": "Cargo Panniers", "Pack_2": "Field Charger"}


class Forms:
    """Every record of the types we need, keyed by a load-order FormID and by EditorID, across the files read."""

    def __init__(self, load_index: dict[str, int]) -> None:
        self.load = load_index
        self.by_id: dict[int, sfplugin.Record] = {}
        self.by_edid: dict[str, sfplugin.Record] = {}
        self.names_of: dict[int, list[str]] = {}    # global id -> the master list of the file it came from

    def add(self, path: Path, master_names: list[str]) -> int:
        names = [m.lower() for m in master_names] + [path.name.lower()]
        n = 0
        for rec in sfplugin.iter_records(path, SIGS):
            rec.form_id = self.globalize(rec.form_id, names)
            self.by_id[rec.form_id] = rec
            self.names_of[rec.form_id] = names
            if rec.editor_id:
                self.by_edid[rec.editor_id] = rec
            n += 1
        return n

    def globalize(self, fid: int, names: list[str]) -> int:
        """A file-local FormID (high byte = index in that file's masters, the file itself last) as a load-order id."""
        hi = fid >> 24
        name = names[-1] if hi >= 0xFD else names[min(hi, len(names) - 1)]
        low = fid & (0xFFF if hi == 0xFE else 0xFFFF if hi == 0xFD else 0xFFFFFF)
        return (self.load.get(name, 0xEE) << 24) | low

    def ref(self, owner, fid: int):
        """The record a property of `owner` names."""
        return self.by_id.get(self.globalize(fid, self.names_of.get(owner.form_id, ["starfield.esm"])))


def edid_of(forms: Forms, owner, fid: int) -> str:
    rec = forms.ref(owner, fid)
    return rec.editor_id if rec else f"{fid:08X}"


def decode_omod(rec) -> tuple[int, list, list]:
    """(attach point, includes [(fid, ...)], properties [(code, vtype, op, a, b)]) from OMOD.DATA."""
    d = rec.sub(b"DATA")
    n_inc, n_prop = struct.unpack_from("<II", d, 0)
    o = 10
    ln = struct.unpack_from("<I", d, o)[0]
    o += 4 + ln
    _rank, _tier, ap = struct.unpack_from("<BBI", d, o)
    o += 6
    ns = struct.unpack_from("<I", d, o)[0]
    o += 4 + 4 * ns + 4
    inc = [struct.unpack_from("<IBBB", d, o + 7 * i) for i in range(n_inc)]
    o += 7 * n_inc
    props = []
    for i in range(n_prop):
        vt, fn, tag, v1, v2, _step = struct.unpack_from("<B3xB3xI4s4sf", d, o + 24 * i)
        code = struct.pack("<I", tag).decode("latin1")
        if vt == 1:
            a, b = struct.unpack("<f", v1)[0], struct.unpack("<f", v2)[0]
        elif vt == 6:
            a, b = struct.unpack("<I", v1)[0], struct.unpack("<f", v2)[0]
        else:
            a, b = struct.unpack("<I", v1)[0], struct.unpack("<I", v2)[0]
        props.append((code, vt, fn, a, b))
    return ap, inc, props


def first_effect(forms: Forms, ench) -> tuple[str, float, int]:
    mgef, mag, dur = "", 0.0, 0
    for s in ench.subs:
        if s.tag == b"EFID" and not mgef:
            mgef = edid_of(forms, ench, struct.unpack("<I", s.data[:4])[0])
        elif s.tag == b"EFIT" and len(s.data) >= 12:
            mag, _area, dur = struct.unpack_from("<fII", s.data)
            break
    return mgef, mag, dur


def rows_for(forms: Forms, rec, seen: set[int] | None = None) -> list[str]:
    """Rows for one OMOD: its own properties (with their index), then included templates' (index -1)."""
    own = seen is None
    seen = set() if seen is None else seen
    if rec.form_id in seen:
        return []
    seen.add(rec.form_id)
    _ap, inc, props = decode_omod(rec)
    out = []
    for i, (code, vt, op, a, b) in enumerate(props):
        if code in SKIP_CODES:
            continue
        extra = ""
        if vt in (4, 6):           # a form, with a float (6) or nothing (4)
            ref = forms.ref(rec, a)
            value = b if vt == 6 else 0.0
            if code in ("WENC", "AENC") and ref is not None and ref.signature == b"ENCH":
                mgef, mag, dur = first_effect(forms, ref)
                value, extra = mag, f"{mgef}:{dur}"
            ref_edid = ref.editor_id if ref is not None else f"{a:08X}"
        elif vt == 1:
            value, ref_edid = a, "-"
        elif vt in (0, 5):
            value, ref_edid = float(a), "-"
        else:                      # bool / string
            continue
        out.append(f"{code}|{op}|{value:.6g}|{ref_edid}|{i if own else -1}|{extra}")
    for fid, *_ in inc:
        t = forms.ref(rec, fid)
        if t is not None and t.signature == b"OMOD":
            out += rows_for(forms, t, seen)
    return out


def recipes(forms: Forms) -> dict[str, tuple[str, str]]:
    """OMOD edid -> (research edid or '-', cost text) from the game's COBJ recipes."""
    out = {}
    for rec in forms.by_id.values():
        if rec.signature != b"COBJ":
            continue
        cnam = rec.sub(b"CNAM")
        if not cnam:
            continue
        made = forms.ref(rec, struct.unpack("<I", cnam[:4])[0])
        if made is None or made.signature != b"OMOD":
            continue
        cost = []
        fvpa = rec.sub(b"FVPA") or b""
        for o in range(0, len(fvpa) - 11, 12):       # (component, count, curve) rows
            fid, n = struct.unpack_from("<II", fvpa, o)
            cost.append(f"{edid_of(forms, rec, fid)}*{n}")
        research = "-"
        for s in rec.subs:
            if s.tag == b"CTDA" and len(s.data) >= 16:      # function u16 at +8, first parameter at +12
                ref = forms.ref(rec, struct.unpack_from("<I", s.data, 12)[0])
                if ref is not None and ref.signature == b"RSPJ":
                    research = ref.editor_id
        out[made.editor_id] = (research, ";".join(cost))
    return out


def carried(forms: Forms, cost: str) -> str:
    """Recipes name resource TYPES (IRES "ResInorgRareTitanium"); the player carries the item (MISC
    "InorgRareTitanium"), which is what a script can count. Swap each IRES for the MISC whose CVPA (components) is
    that resource; with several (fauna variants), the one named like the resource, else the shortest name."""
    if not hasattr(forms, "_ires_misc"):
        table: dict[str, list[str]] = {}
        for rec in forms.by_id.values():
            cvpa = rec.sub(b"CVPA") if rec.signature == b"MISC" else None
            if cvpa and len(cvpa) >= 8:
                ires = forms.ref(rec, struct.unpack_from("<I", cvpa, 0)[0])
                if ires is not None and ires.signature == b"IRES":
                    table.setdefault(ires.editor_id, []).append(rec.editor_id)
        forms._ires_misc = {k: sorted(v, key=lambda e: (e != k[3:], len(e), e))[0] for k, v in table.items()}
    out = []
    for part in filter(None, cost.split(";")):
        edid, _, n = part.partition("*")
        out.append(f"{forms._ires_misc.get(edid, edid)}*{n}")
    return ";".join(out)


def nice(edid: str) -> str:
    """A readable English name from an EditorID (the game's own names are localized strings)."""
    m = re.match(r"^Arc_OMOD_KittenGear_Module_(\w+)$", edid)
    if m:
        return MODULE_NAMES.get(m.group(1), m.group(1))
    m = re.search(r"_Quality_0(\d)$", edid)
    if m:
        return QUALITY.get(int(m.group(1)), (f"Quality {m.group(1)}",))[0]
    tail = re.sub(r"^mod_(CombatKnife_|wep_melee_statUpgrade_|Armor_(Helmet|Spacesuit|Backpack)_Slot0\d_)", "", edid)
    tail = tail.replace("_new", "")
    words = re.sub(r"(?<=[a-z])(?=[A-Z])|_", " ", tail).split()
    return " ".join(words).replace("Damage Resist", "Resist") or edid


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--kitten-plugin", type=Path, help="the kitten set's plugin (default: Build/RoboKitten-Gear/Mod, then Data)")
    ap.add_argument("--plugin", type=Path, action="append", default=[], help="another plugin to read (load order = order given)")
    ap.add_argument("--out", type=Path, default=sfpaths.STAGE / "SFSE" / "Plugins" / "MadScience" / "KittenGear" / "mods.txt")
    args = ap.parse_args(argv)
    if args.out.resolve().is_relative_to(sfpaths.DATA.resolve()):
        print("refusing to write into Data/: stage it and install it with the set", file=sys.stderr)
        return 1
    files = [sfpaths.DATA / n for n in OFFICIAL if (sfpaths.DATA / n).is_file()]
    files += sorted(sfpaths.DATA.glob("SFBGS*.esm"))
    kitten = args.kitten_plugin
    if kitten is None:
        for cand in (sfpaths.GAME_ROOT / "Build" / "RoboKitten-Gear" / "Mod" / "ArcaneConduit_RoboKitten.esm",
                     sfpaths.DATA / "ArcaneConduit_RoboKitten.esm"):
            if cand.is_file():
                kitten = cand
                break
    files += list(args.plugin) + ([kitten] if kitten else [])
    load = {p.name.lower(): i for i, p in enumerate(files)}
    forms = Forms(load)
    for p in files:
        n = forms.add(p, sfplugin.read_tes4(p).masters)
        print(f"read {n:6d} records  {p}")
    lines = ["# Robo-Kitten mod table (kitten_gear_mods.py). The kitten gets each bonus times its family's factor;",
             "# penalties count in full. Families: damage (claw damage, attack speed, elemental), defence (armor, resist,",
             "# hull, carry, speed), stealth (detection, laceration, unaware-target hits, lighter). Edit the line below to tune.",
             FACTORS]
    count = 0
    for edid, rec in sorted(forms.by_edid.items()):
        if rec.signature != b"OMOD" or edid.startswith("_Template"):
            continue
        try:
            rows = rows_for(forms, rec)
        except struct.error:
            continue
        for row in rows:
            lines.append(f"{edid}|{row}")
            count += 1
    cobj = recipes(forms)
    opts = 0
    for slot, fams in FAMILIES.items():
        item, name, cost, bone = ITEMS[slot]
        lines.append(f"@item|{slot}|{item}|{name}|{carried(forms, cost)}|{bone}")
        for f, (fam, ap_edid, pattern) in enumerate(fams):
            lines.append(f"@fam|{slot}|{f}|{fam}")
            rx = re.compile(pattern)
            ap_rec = forms.by_edid.get(ap_edid)
            for edid, rec in sorted(forms.by_edid.items()):
                if rec.signature != b"OMOD" or not rx.search(edid):
                    continue
                if ap_rec is not None and forms.ref(rec, decode_omod(rec)[0]) is not ap_rec:
                    continue
                level, research, price = 1, "-", ""
                if edid in cobj:
                    research, price = cobj[edid]
                q = re.search(r"_Quality_0(\d)$", edid)
                if q:
                    _n, level, price = QUALITY[int(q.group(1))]
                if edid.startswith("Arc_OMOD_KittenGear_Module_"):
                    level, price = (5, MODULE_COST[1]) if edid.endswith("_1") else (20, MODULE_COST[2])
                lines.append(f"@opt|{slot}|{f}|{edid}|{nice(edid)}|{level}|{research}|{carried(forms, price or 'ResInorgRareTitanium*2')}")
                opts += 1
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(("\n".join(lines) + "\n").encode("utf-8"))
    print(f"wrote {args.out}: {count} property rows, {opts} dock options")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
