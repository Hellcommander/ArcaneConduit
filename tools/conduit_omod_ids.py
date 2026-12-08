"""Shared Arc_OMOD_* EditorID naming for build.py and export_partmods.py."""

from __future__ import annotations

import re


def pascal_id(ident: str) -> str:
    return "".join(p.capitalize() for p in re.split(r"[_\s]+", ident) if p)


def omod_edid(kind: str, vid: str, *, default_spine: str = "weave_bay") -> str:
    """Map catalog slot kind + variant id → OMOD EditorID.

    kind: spine | barrel | focus | rods | weave | cell | grip | mag
    """
    if kind == "spine":
        return "Arc_OMOD_Receiver" if vid == default_spine else f"Arc_OMOD_Spine_{pascal_id(vid)}"
    if kind == "barrel":
        return "Arc_OMOD_Barrel" if vid == "standard" else f"Arc_OMOD_Barrel_{pascal_id(vid)}"
    if kind == "focus":
        return f"Arc_OMOD_Focus_{pascal_id(vid)}"
    if kind == "rods":
        return f"Arc_OMOD_Rods_{pascal_id(vid)}"
    if kind == "weave":
        return "Arc_OMOD_Weave" if vid in ("mk1_plate", "standard") else f"Arc_OMOD_Weave_{pascal_id(vid)}"
    if kind == "cell":
        return "Arc_OMOD_Cell" if vid in ("core_cell", "standard") else f"Arc_OMOD_Cell_{pascal_id(vid)}"
    if kind == "grip":
        return "Arc_OMOD_Grip" if vid == "standard" else f"Arc_OMOD_Grip_{pascal_id(vid)}"
    if kind == "mag":
        return "Arc_OMOD_Mag" if vid == "standard" else f"Arc_OMOD_Mag_{pascal_id(vid)}"
    return f"Arc_OMOD_{pascal_id(kind)}_{pascal_id(vid)}"
