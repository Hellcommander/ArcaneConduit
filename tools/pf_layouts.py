"""The struct tables of sfform.py, made from PluginForge's measured fields.

sfform.py used to carry 76 hand-written tables (name -> format and offset inside a subrecord),
taken from xEdit, CommonLibSF and notes on the Creation Kit. They are gone. A table is now built
when sfform is imported:

    SPIT = Layout(*pf_layouts.table("SPIT"))      # (size, {name: (format, offset)})

from `PluginForge/fields/<TYPE>.json`: every field PluginForge has measured inside that subrecord,
under PluginForge's name and under the name the builders have always used (pf_layout_aliases.json:
old name -> PluginForge name, made by pf_layout_check.py from fields at the same offset holding
the same kind of value). A name of the old tables that PluginForge's measurement did not bear out
is not in the table any more; using it raises KeyError with the reason.

    python pf_layout_check.py --md ../docs/pf_layout_check.md      # the comparison, and the alias file
    python pf_layouts.py                                           # prints every table as it is now

pf_layout_legacy.json is the old tables as they were on 2026-12-04, kept for that comparison only.
"""
from __future__ import annotations

import json
import sys
from functools import cache
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p / "pforge_gate.py").is_file())
if str(ROOT / "PluginForge") not in sys.path:
    sys.path.insert(0, str(ROOT / "PluginForge"))

# table name -> (record type, subrecord tag) it lays out
WHERE = {
    "SPIT": ("SPEL", "SPIT"), "MGEF_DATA": ("MGEF", "DATA"), "ENAM": ("EXPL", "ENAM"), "PROD": ("PROJ", "PROD"),
    "HAZD_DNAM": ("HAZD", "DNAM"), "QUST_DNAM": ("QUST", "DNAM"), "OBND": ("MISC", "OBND"), "OPDS": ("GBFM", "OPDS"),
    "STDT_BNAM": ("STDT", "BNAM"), "STDT_ORBITED": ("STDT", "DATA"), "PNDT_ORBITAL": ("PNDT", "ENAM"), "PNDT_ORBITED": ("PNDT", "FNAM"),
    "PNDT_GALAXY": ("PNDT", "GNAM"), "PNDT_ATMO": ("PNDT", "INAM"),
    "WAM2": ("WEAP", "WAM2"), "WAIM": ("WEAP", "WAIM"), "WDMG": ("WEAP", "WDMG"), "WFIR": ("WEAP", "WFIR"), "WCHG": ("WEAP", "WCHG"),
    "WGEN": ("WEAP", "WGEN"), "WFLG": ("WEAP", "WFLG"), "WTUR": ("WEAP", "WTUR"), "WMEL": ("WEAP", "WMEL"), "QNAM": ("WEAP", "QNAM"),
    "WRLO": ("WEAP", "WRLO"), "WVAR": ("WEAP", "WVAR"), "WVIS": ("WEAP", "WVIS"), "WTRM": ("WEAP", "WTRM"),
    "AMMO_DATA": ("AMMO", "DATA"), "AMMO_DNAM": ("AMMO", "DNAM"), "LCTN_DATA": ("LCTN", "DATA"),
    "ACBS": ("NPC_", "ACBS"), "AIDT": ("NPC_", "AIDT"), "NPC_DNAM": ("NPC_", "DNAM"), "MWGT": ("NPC_", "MWGT"),
    "RACE_DAT2": ("RACE", "DAT2"), "ATKD": ("RACE", "ATKD"), "ARMO_DATA": ("ARMO", "DATA"), "ARMO_FNAM": ("ARMO", "FNAM"),
    "ARMA_DNAM": ("ARMA", "DNAM"), "FACT_CRVA": ("FACT", "CRVA"), "FACT_VENV": ("FACT", "VENV"),
    "CSGD": ("CSTY", "CSGD"), "CSME": ("CSTY", "CSME"), "CSRA": ("CSTY", "CSRA"), "CSCR": ("CSTY", "CSCR"), "CSLR": ("CSTY", "CSLR"),
    "CSCV": ("CSTY", "CSCV"), "CSFL": ("CSTY", "CSFL"), "CSTN": ("CSTY", "CSTN"),
    "MISC_DATA": ("MISC", "DATA"), "KEYM_DATA": ("KEYM", "DATA"), "ENCH_ENIT": ("ENCH", "ENIT"), "ALCH_ENIT": ("ALCH", "ENIT"),
    "STAT_DNAM": ("STAT", "DNAM"), "BOOK_DNAM": ("BOOK", "DNAM"), "AMDL_ANAM": ("AMDL", "ANAM"),
    "PACK_PKDT": ("PACK", "PKDT"), "PACK_PSDT": ("PACK", "PSDT"), "PACK_PKCU": ("PACK", "PKCU"), "PACK_PLDT": ("PACK", "PLDT"),
    "PERK_DATA": ("PERK", "DATA"), "BPD2": ("BPTD", "BPD2"), "IPCT_DATA": ("IPCT", "DATA"), "LIGH_DAT2": ("LIGH", "DAT2"),
    "MOVT_SPED": ("MOVT", "SPED"), "CELL_XCLL": ("CELL", "XCLL"), "CELL_XCLC": ("CELL", "XCLC"), "REFR_DATA": ("REFR", "DATA"),
    "XPRM": ("REFR", "XPRM"), "XTEL": ("REFR", "XTEL"), "XESP": ("REFR", "XESP"), "WRLD_DNAM": ("WRLD", "DNAM"), "WRLD_ONAM": ("WRLD", "ONAM"),
}

# Two subrecords PluginForge reads through its own modules, not through fields/<TYPE>.json. The tables
# say the same as those modules: pforge/effects.py (EFIT = magnitude, area, duration) and pforge/conditions.py
# (CTDA = one byte of comparison and flags, the value at 4, then function, two parameters, run-on, reference, last).
MODULE_TABLES = {
    "EFIT": (12, {"magnitude": ("<f", 0), "area": ("<f", 4), "duration": ("<I", 8)}),
    "CTDA": (32, {"flags": ("<B", 0), "value": ("<f", 4), "function": ("<H", 8), "unk": ("<H", 10), "param1": ("<I", 12),
                  "param2": ("<I", 16), "run_on": ("<I", 20), "reference": ("<I", 24), "param3": ("<i", 28)}),
}
ALIASES = HERE / "pf_layout_aliases.json"


def measured(rtype: str, tag: str) -> dict:
    """{offset: (PluginForge field name, PluginForge format, size in bytes)} inside one subrecord."""
    from pforge.fields import SIZES, spec
    out = {}
    try:
        sp = spec(rtype)
    except Exception:
        return out
    for name, f in sp.items():
        if f["tag"] != tag or f.get("component"):
            continue
        k = f["kind"]
        if k == "struct":
            out[f["off"]] = (name, f["fmt"], SIZES[f["fmt"]])
        elif k in ("scalar", "formid"):
            fmt = f.get("fmt", "formid")
            out[0] = (name, fmt, SIZES[fmt])
        elif k == "floats":
            for i in range(f["count"]):
                out[4 * i] = (f"{name}[{i}]", "f", 4)
    return out


@cache
def _aliases() -> dict:
    return json.loads(ALIASES.read_text(encoding="utf-8")) if ALIASES.is_file() else {}


@cache
def _table(name: str) -> tuple:
    if name in MODULE_TABLES:
        size, fields = MODULE_TABLES[name]
        return size, dict(fields), {}
    rtype, tag = WHERE[name]
    entry = _aliases().get(name, {})
    fields, extent = {}, 0
    by_name = {}
    for off, (new_name, fmt, size) in sorted(measured(rtype, tag).items()):
        code = "<I" if fmt == "formid" else "<" + fmt
        fields[new_name] = (code, off)
        by_name[new_name] = (code, off)
        extent = max(extent, off + size)
    for old, new_name in entry.get("aliases", {}).items():
        if new_name in by_name:
            fields[old] = by_name[new_name]
    return max(extent, entry.get("size", 0)), fields, entry.get("dropped", {})


def table(name: str) -> tuple:
    """(size, fields) for sfform.Layout: `SPIT = Layout(*pf_layouts.table("SPIT"))`."""
    size, fields, dropped = _table(name)
    return size, _Fields(fields, name, dropped)


class _Fields(dict):
    """A table's fields; asking for a name the measurement did not bear out says why."""

    def __init__(self, fields: dict, table_name: str, dropped: dict):
        super().__init__(fields)
        self.table_name = table_name
        self.dropped = dropped

    def __missing__(self, key):
        why = self.dropped.get(key)
        raise KeyError(f"{key!r} is not in {self.table_name}" + (f": {why}" if why else f" (have {', '.join(self)})"))

    def __contains__(self, key) -> bool:
        if dict.__contains__(self, key):
            return True
        if key in self.dropped:
            raise KeyError(f"{key!r} was in the old {self.table_name} table and is not in PluginForge's: {self.dropped[key]}")
        return False


if __name__ == "__main__":
    for n in sorted(list(WHERE) + list(MODULE_TABLES)):
        size, fields, dropped = _table(n)
        print(f"{n}: {size} bytes, {len(fields)} names" + (f"; not carried over: {', '.join(dropped)}" if dropped else ""))
