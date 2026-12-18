#!/usr/bin/env python3
"""Add Config getters that were skipped due to substring false positives."""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import re
from pathlib import Path

root = (sfpaths.GAME_ROOT / r"ArcaneConduit\MadScience\plugins\ArcaneConduit\src")
hdr_path = root / "Config.h"
cpp_path = root / "Config.cpp"
hdr = hdr_path.read_text(encoding="utf-8")
cpp = cpp_path.read_text(encoding="utf-8")


def has_getter(name: str, text: str) -> bool:
    return re.search(rf"\b{re.escape(name)}\s*\(\s*\)", text) is not None


used: set[str] = set()
for p in root.rglob("*.cpp"):
    if p.name == "Config.cpp":
        continue
    t = p.read_text(encoding="utf-8", errors="replace")
    for m in re.finditer(
        r"(?:cfg|Config::Get\(\)|scfg)\s*\.\s*([A-Z][A-Za-z0-9]*)\s*\(", t
    ):
        used.add(m.group(1))

missing = sorted(
    n
    for n in used
    if not has_getter(n, hdr)
    and n not in {"Load", "Get", "AppendForm", "AppendElement", "AppendModifier"}
)
print("still missing", len(missing))
for n in missing:
    print(" ", n)

defaults = {
    "VortexMaxLive": ("size", "8", "Vortex", "uMaxLive"),
    "VortexHurtsCaster": ("bool", "false", "Vortex", "bHurtsCaster"),
    "VortexEnabled": ("bool", "true", "Vortex", "bEnabled"),
}


def classify(name: str):
    if name in defaults:
        return defaults[name]
    if "Enabled" in name or "Hurts" in name or name.endswith("Hazard"):
        typ, dval = "bool", "false" if "Hurts" in name else "true"
    elif any(
        x in name
        for x in (
            "MaxLive",
            "MaxObjects",
            "MaxCaught",
            "MaxAllies",
            "Hits",
            "Charges",
            "Volley",
            "Shrapnel",
            "Added",
            "Broadside",
        )
    ):
        typ, dval = ("size", "8") if "Max" in name else ("uint", "4")
    else:
        typ, dval = "float", "1.0f"
    section = key = None
    for cand in (
        "DragonBreath",
        "Device",
        "PhantomStrike",
        "StrafingStrikes",
        "VoidSlice",
        "Vortex",
        "WarpStrike",
        "Apotheosis",
    ):
        if name.startswith(cand):
            section = cand
            rest = name[len(cand) :]
            prefix = "b" if typ == "bool" else "u" if typ in ("uint", "size") else "f"
            key = prefix + rest
            break
    return typ, dval, section, key


adds: list[str] = []
members: list[str] = []
loads: list[str] = []
for name in missing:
    typ, dval, section, key = classify(name)
    mem = "_" + name[0].lower() + name[1:]
    if has_getter(name, hdr) or re.search(rf"\b{re.escape(mem)}\b", hdr):
        # member may already exist without getter
        if has_getter(name, hdr):
            continue
    if typ == "bool":
        adds.append(
            f"\t\t[[nodiscard]] bool          {name}() const noexcept {{ return {mem}; }}"
        )
        if not re.search(rf"\b{re.escape(mem)}\b", hdr):
            members.append(f"\t\tbool          {mem}{{ {dval} }};")
        if section and key:
            loads.append(f'\t\t{mem} = ini.GetBool("{section}", "{key}", {mem});')
    elif typ == "uint":
        adds.append(
            f"\t\t[[nodiscard]] std::uint32_t {name}() const noexcept {{ return {mem}; }}"
        )
        if not re.search(rf"\b{re.escape(mem)}\b", hdr):
            members.append(f"\t\tstd::uint32_t {mem}{{ {dval} }};")
        if section and key:
            loads.append(
                f'\t\t{mem} = static_cast<std::uint32_t>(ini.GetUInt("{section}", "{key}", {mem}));'
            )
    elif typ == "size":
        adds.append(
            f"\t\t[[nodiscard]] std::size_t   {name}() const noexcept {{ return {mem}; }}"
        )
        if not re.search(rf"\b{re.escape(mem)}\b", hdr):
            members.append(f"\t\tstd::size_t   {mem}{{ {dval} }};")
        if section and key:
            loads.append(
                f'\t\t{mem} = static_cast<std::size_t>(ini.GetUInt("{section}", "{key}", {mem}));'
            )
    else:
        adds.append(
            f"\t\t[[nodiscard]] float         {name}() const noexcept {{ return {mem}; }}"
        )
        if not re.search(rf"\b{re.escape(mem)}\b", hdr):
            members.append(f"\t\tfloat         {mem}{{ {dval} }};")
        if section and key:
            loads.append(f'\t\t{mem} = ini.GetFloat("{section}", "{key}", {mem});')

anchor = "[[nodiscard]] float         WarpStrikeTrigger() const noexcept { return _warpStrikeTrigger; }"
if anchor not in hdr:
    raise SystemExit("decl anchor missing")
hdr2 = hdr.replace(anchor, anchor + "\n" + "\n".join(adds), 1)

mem_anchor = None
for cand in (
    r"float\s+_warpStrikeTrigger\{[^}]+\};",
    r"float\s+_vortexTravelSpeed\{[^}]+\};",
    r"bool\s+_apotheosisEnabled\{[^}]+\};",
):
    m = re.search(cand, hdr2)
    if m:
        mem_anchor = m.group(0)
        break
if not mem_anchor:
    raise SystemExit("mem anchor missing")
if members:
    hdr2 = hdr2.replace(mem_anchor, mem_anchor + "\n" + "\n".join(members), 1)

load_anchor = "_magitechFlamelordHeatMul = std::clamp(_magitechFlamelordHeatMul, 0.05f, 4.0f);"
if loads:
    cpp2 = cpp.replace(load_anchor, load_anchor + "\n" + "\n".join(loads), 1)
else:
    cpp2 = cpp

hdr_path.write_text(hdr2, encoding="utf-8")
cpp_path.write_text(cpp2, encoding="utf-8")
print(f"added {len(adds)} getters, {len(members)} members, {len(loads)} loads")
