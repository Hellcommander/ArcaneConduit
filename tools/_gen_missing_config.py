#!/usr/bin/env python3
"""Fill Config.h/cpp getters that modules call but Config never declared."""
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
ini_path = Path(
    str((sfpaths.GAME_ROOT / r"ArcaneConduit\MadScience\plugins\ArcaneConduit\ArcaneConduit.ini"))
)

hdr = hdr_path.read_text(encoding="utf-8", errors="replace")
cpp = cpp_path.read_text(encoding="utf-8", errors="replace")
ini = ini_path.read_text(encoding="utf-8", errors="replace")

declared = set(
    re.findall(r"\b([A-Za-z_][A-Za-z0-9_]*)\s*\([^;]*\)\s*(?:const\s+)?noexcept", hdr)
)
declared |= set(
    re.findall(r"\b(?:void|bool|float|std::\w+[^\n]*?)\s+([A-Z][A-Za-z0-9]*)\s*\(", hdr)
)
declared |= {"Load", "Get", "AppendForm", "AppendElement", "AppendModifier"}

used: set[str] = set()
sites: dict[str, list[tuple[str, str]]] = {}
for p in root.rglob("*.cpp"):
    if p.name == "Config.cpp":
        continue
    t = p.read_text(encoding="utf-8", errors="replace")
    for m in re.finditer(
        r"(?:cfg|Config::Get\(\)|scfg)\s*\.\s*([A-Z][A-Za-z0-9]*)\s*\(", t
    ):
        name = m.group(1)
        used.add(name)
        ctx = t[max(0, m.start() - 100) : m.end() + 60].replace("\n", " ")
        sites.setdefault(name, []).append((p.name, ctx))

missing = sorted(n for n in used if n not in declared)
print("missing", len(missing))

sections: dict[str, dict[str, str]] = {}
cur = None
for line in ini.splitlines():
    s = line.strip()
    if s.startswith("[") and s.endswith("]"):
        cur = s[1:-1]
        sections.setdefault(cur, {})
        continue
    if not cur or not s or s.startswith(";") or "=" not in s:
        continue
    k, v = s.split("=", 1)
    sections[cur][k.strip()] = v.strip()


def split_camel(name: str) -> list[str]:
    return re.findall(r"[A-Z]?[a-z0-9]+|[A-Z]+(?![a-z])", name)


def infer_type(name: str, samples: list[tuple[str, str]]) -> str:
    ctx = " ".join(c for _, c in samples[:4])
    if "Enabled" in name or name.endswith("Hazard") or "HurtsCaster" in name:
        return "bool"
    if re.search(rf"static_cast<\s*int\s*>\s*\([^)]*{re.escape(name)}", ctx):
        return "uint"
    if re.search(rf"static_cast<\s*std::uint32_t\s*>\s*\([^)]*{re.escape(name)}", ctx):
        return "uint"
    if "size_t" in ctx and name in ctx:
        return "size"
    uintish = (
        "Hits",
        "Charges",
        "MaxLive",
        "MaxObjects",
        "MaxCaught",
        "MaxAllies",
        "MaxCharges",
        "Volley",
        "Shrapnel",
        "Added",
        "Broadside",
    )
    if any(x in name for x in uintish) and "Mul" not in name and "Speed" not in name:
        if "MaxLive" in name or "MaxObjects" in name or "MaxCaught" in name or "MaxAllies" in name:
            return "size"
        return "uint"
    return "float"


def member_name(getter: str) -> str:
    return "_" + getter[0].lower() + getter[1:]


def ini_lookup(getter: str) -> tuple[str | None, str | None]:
    parts = split_camel(getter)
    section = None
    rest: list[str] = []
    for n in range(len(parts), 0, -1):
        cand = "".join(parts[:n])
        if cand in sections:
            section = cand
            rest = parts[n:]
            break
    if section is None:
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
            if getter.startswith(cand):
                section = cand
                rest = split_camel(getter[len(cand) :])
                break
    if section is None:
        return None, None
    if not rest:
        return section, None
    key_body = "".join(rest)
    typ = infer_type(getter, sites.get(getter, [("", "")]))
    if typ == "bool":
        key = "b" + key_body
    elif typ in ("uint", "size"):
        key = "u" + key_body
    else:
        key = "f" + key_body
    keys = sections.get(section, {})
    if key in keys:
        return section, key
    body_l = key_body.lower()
    for k in keys:
        if k[1:].lower() == body_l or k.lower() == body_l:
            return section, k
    return section, key


def default_for(name: str, typ: str, section: str | None, key: str | None) -> str:
    if section and key and key in sections.get(section, {}):
        raw = sections[section][key]
        if typ == "bool":
            return "true" if raw.lower() in ("1", "true", "yes") else "false"
        if typ in ("uint", "size"):
            try:
                return str(int(float(raw)))
            except ValueError:
                return "1"
        try:
            return f"{float(raw)}f"
        except ValueError:
            return "1.0f"
    if "Enabled" in name:
        return "true"
    if "Mul" in name or "Scale" in name:
        return "1.0f"
    if "Chance" in name:
        return "0.25f"
    if "Pressure" in name:
        return "0.05f"
    if "Cooldown" in name:
        return "8.0f"
    if "Duration" in name or name.endswith("Life"):
        return "4.0f"
    if "Speed" in name:
        return "200.0f"
    if "Radius" in name or "Range" in name:
        return "300.0f"
    if "Impulse" in name or "Dash" in name:
        return "400.0f"
    if "Dps" in name or "Damage" in name:
        return "20.0f"
    if "Heat" in name:
        return "10.0f"
    if "Cap" in name and typ == "float":
        return "100.0f"
    if typ == "bool":
        return "true"
    if typ == "uint":
        return "4"
    if typ == "size":
        return "8"
    return "1.0f"


final_decls: list[str] = []
final_members: list[str] = []
final_loads: list[str] = []

for name in missing:
    typ = infer_type(name, sites.get(name, [("", "")]))
    section, key = ini_lookup(name)
    mem = member_name(name)
    if f"{name}()" in hdr or mem + "{" in hdr or f"{mem} " in hdr:
        continue
    dval = default_for(name, typ, section, key)
    if typ == "bool":
        final_decls.append(
            f"\t\t[[nodiscard]] bool          {name}() const noexcept {{ return {mem}; }}"
        )
        final_members.append(f"\t\tbool          {mem}{{ {dval} }};")
        if section and key:
            final_loads.append(f'\t\t{mem} = ini.GetBool("{section}", "{key}", {mem});')
    elif typ == "uint":
        final_decls.append(
            f"\t\t[[nodiscard]] std::uint32_t {name}() const noexcept {{ return {mem}; }}"
        )
        final_members.append(f"\t\tstd::uint32_t {mem}{{ {dval} }};")
        if section and key:
            final_loads.append(
                f'\t\t{mem} = static_cast<std::uint32_t>(ini.GetUInt("{section}", "{key}", {mem}));'
            )
    elif typ == "size":
        final_decls.append(
            f"\t\t[[nodiscard]] std::size_t   {name}() const noexcept {{ return {mem}; }}"
        )
        final_members.append(f"\t\tstd::size_t   {mem}{{ {dval} }};")
        if section and key:
            final_loads.append(
                f'\t\t{mem} = static_cast<std::size_t>(ini.GetUInt("{section}", "{key}", {mem}));'
            )
    else:
        final_decls.append(
            f"\t\t[[nodiscard]] float         {name}() const noexcept {{ return {mem}; }}"
        )
        final_members.append(f"\t\tfloat         {mem}{{ {dval} }};")
        if section and key:
            final_loads.append(f'\t\t{mem} = ini.GetFloat("{section}", "{key}", {mem});')

anchor = "[[nodiscard]] float                MagitechFlamelordHeatMul() const noexcept { return _magitechFlamelordHeatMul; }"
mem_anchor = "float         _magitechFlamelordHeatMul{ 1.25f };"
load_anchor = "_magitechFlamelordHeatMul = std::clamp(_magitechFlamelordHeatMul, 0.05f, 4.0f);"
if anchor not in hdr:
    raise SystemExit("decl anchor missing")
if mem_anchor not in hdr:
    raise SystemExit("mem anchor missing")
if load_anchor not in cpp:
    raise SystemExit("load anchor missing")

hdr2 = hdr.replace(anchor, anchor + "\n\n" + "\n".join(final_decls), 1)
hdr2 = hdr2.replace(mem_anchor, mem_anchor + "\n" + "\n".join(final_members), 1)
if "AppendModifier" not in hdr2:
    hdr2 = hdr2.replace(
        "void AppendElement(ElementDef a_def);",
        "void AppendElement(ElementDef a_def);\n\t\tvoid AppendModifier(ModifierDef a_def);",
    )

cpp2 = cpp.replace(load_anchor, load_anchor + "\n" + "\n".join(final_loads), 1)
if "Config::AppendModifier" not in cpp2:
    cpp2 += """

\tvoid Config::AppendModifier(ModifierDef a_def)
\t{
\t\tif (a_def.editorID.empty()) {
\t\t\treturn;
\t\t}
\t\t_modifiers.push_back(std::move(a_def));
\t}
"""

hdr_path.write_text(hdr2, encoding="utf-8")
cpp_path.write_text(cpp2, encoding="utf-8")
print(f"wrote {len(final_decls)} getters, {len(final_loads)} loads")
