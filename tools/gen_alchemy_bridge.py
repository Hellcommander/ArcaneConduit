"""Generate arc_alchemybridge.psc from Lost Art of Alchemy.

The Creations title is Lost Art of Alchemy (SenterPat). The plugin file is
still poisons.esm — GetFormFromFile / IsPluginInstalled use that filename.
It is a Small Master, so ArcaneConduit cannot list it as MAST; FormIDs are
resolved at runtime. Starfield has no Ingredient type: ALCH is Potion,
IRES is Resource, HAZD is Hazard.

Also writes AlchemyBind.json (EditorID map for native COBJ FVPA restore).

    python ArcaneConduit/tools/gen_alchemy_bridge.py
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import sys
from pathlib import Path

ROOT = sfpaths.GAME_ROOT
POISONS = ROOT / "Data" / "poisons.esm"
OUT = ROOT / "ArcaneConduit" / "Papyrus" / "Source" / "arc_alchemybridge.psc"
PLUGIN = "poisons.esm"
CHUNK = 48

sys.path.insert(0, str(ROOT / "XEditAssist" / "tools"))
from sfplugin import build_fid_index  # noqa: E402


def local_id(form_id: int) -> int:
    """Last 24 bits as stored in the plugin. GetFormFromFile does not take FE."""
    return form_id & 0xFFFFFF


def collect(index: dict) -> dict[str, list[tuple[str, int]]]:
    potions: list[tuple[str, int]] = []
    resources: list[tuple[str, int]] = []
    hazards: list[tuple[str, int]] = []
    for rec in index.values():
        if (rec.form_id >> 24) == 0:
            continue
        edid = rec.editor_id
        if not edid:
            continue
        lid = local_id(rec.form_id)
        if rec.signature == "ALCH":
            if edid.startswith("ICON_") or "PickPocket" in edid or edid.startswith("PSNBlank"):
                continue
            potions.append((edid, lid))
        elif rec.signature == "IRES":
            resources.append((edid, lid))
        elif rec.signature == "HAZD" and edid.startswith("PSN_Hazard_"):
            hazards.append((edid, lid))
    potions.sort()
    resources.sort()
    hazards.sort()
    return {"potion": potions, "resource": resources, "hazard": hazards}


def natural_fn(edid: str) -> str | None:
    """ResOrgCommonToxin_Natural -> GetNaturalToxin."""
    if not edid.endswith("_Natural"):
        return None
    stem = edid[: -len("_Natural")]
    for prefix in (
        "ResOrgCommon",
        "ResOrgUncommon",
        "ResOrgRare",
        "ResOrgExotic",
        "ResOrgUnique",
        "ResOrg",
    ):
        if stem.startswith(prefix):
            stem = stem[len(prefix) :]
            break
    if not stem or not stem.isalnum():
        return None
    return "GetNatural" + stem


def emit_natural_wrappers(resources: list[tuple[str, int]]) -> str:
    lines = [
        "; Named Lost Art of Alchemy Natural IRES. These are Resource, not MiscObject.",
        "",
    ]
    for edid, _lid in resources:
        fn = natural_fn(edid)
        if not fn:
            continue
        lines.append(f"Resource Function {fn}() Global")
        lines.append(f'    Return GetResource("{edid}")')
        lines.append("EndFunction")
        lines.append("")
    return "\n".join(lines)


def emit_lookup(name: str, entries: list[tuple[str, int]], indent: str = "\t") -> str:
    lines: list[str] = []
    for i in range(0, len(entries), CHUNK):
        chunk = entries[i : i + CHUNK]
        suffix = "" if i == 0 else f"_{i // CHUNK}"
        fn = f"{name}{suffix}"
        lines.append(f"Int Function {fn}(String asEditorID) Global")
        for edid, lid in chunk:
            lines.append(f'{indent}If asEditorID == "{edid}"')
            lines.append(f"{indent}\tReturn {lid}")
            lines.append(f"{indent}EndIf")
        if i + CHUNK < len(entries):
            nxt = f"{name}_{i // CHUNK + 1}"
            lines.append(f"{indent}Return {nxt}(asEditorID)")
        else:
            lines.append(f"{indent}Return 0")
        lines.append("EndFunction")
        lines.append("")
    return "\n".join(lines)


def emit_script(groups: dict[str, list[tuple[str, int]]]) -> str:
    n_p, n_r, n_h = (len(groups[k]) for k in ("potion", "resource", "hazard"))
    body = f'''Scriptname arc_alchemybridge Hidden
{{Runtime lookup for Lost Art of Alchemy without mastering it.

 The Creation is Lost Art of Alchemy (SenterPat). Its plugin file is
 poisons.esm — that is the name Game.IsPluginInstalled / GetFormFromFile
 need. It is a Small Master (FE), so this plugin must not list it as MAST
 and must not bake its FormIDs. Pass the in-file object ID (last six hex
 digits, no FE prefix).

 Starfield types: ALCH = Potion, IRES = Resource, HAZD = Hazard.
 There is no Ingredient script type.

    If arc_alchemybridge.IsLoaded()
        Potion venom = arc_alchemybridge.GetPotion("PSN_01_Venom_Proxy")
        Resource toxin = arc_alchemybridge.GetNaturalToxin()
        Game.GetPlayer().AddItem(venom, 1)
        Game.GetPlayer().AddItem(toxin, 1)
    EndIf
}}

String Function PluginFile() Global
    Return "{PLUGIN}"
EndFunction

Bool Function IsLoaded() Global
    Return Game.IsPluginInstalled("{PLUGIN}")
EndFunction

Form Function Lookup(Int aiLocalID) Global
    If aiLocalID == 0 || !IsLoaded()
        Return None
    EndIf
    ; Compact object ID first (ESL/Small convention). If the engine wants the
    ; in-file master index (Starfield = 00, local = 01), try 0x01xxxxxx next.
    Form found = Game.GetFormFromFile(aiLocalID, "{PLUGIN}")
    If found
        Return found
    EndIf
    Return Game.GetFormFromFile(aiLocalID + 0x01000000, "{PLUGIN}")
EndFunction

Potion Function GetPotion(String asEditorID) Global
    Return Lookup(PotionID(asEditorID)) as Potion
EndFunction

Resource Function GetResource(String asEditorID) Global
    Return Lookup(ResourceID(asEditorID)) as Resource
EndFunction

Hazard Function GetHazard(String asEditorID) Global
    Return Lookup(HazardID(asEditorID)) as Hazard
EndFunction

Form Function GetAlchemyForm(String asEditorID) Global
    Form found = GetPotion(asEditorID) as Form
    If found
        Return found
    EndIf
    found = GetResource(asEditorID) as Form
    If found
        Return found
    EndIf
    Return GetHazard(asEditorID) as Form
EndFunction

Int Function PlayerCount(String asEditorID) Global
    Form item = GetAlchemyForm(asEditorID)
    If !item
        Return 0
    EndIf
    Return Game.GetPlayer().GetItemCount(item)
EndFunction

Function GiveToPlayer(String asEditorID, Int aiCount = 1) Global
    Form item = GetAlchemyForm(asEditorID)
    If !item || aiCount <= 0
        Return
    EndIf
    Game.GetPlayer().AddItem(item, aiCount, True)
EndFunction

Int Function PotionCount() Global
    Return {n_p}
EndFunction

Int Function ResourceCount() Global
    Return {n_r}
EndFunction

Int Function HazardCount() Global
    Return {n_h}
EndFunction

; Generated lookups ({n_p} potions, {n_r} resources, {n_h} hazards).
; Re-run gen_alchemy_bridge.py after a Lost Art of Alchemy update.

'''
    body += emit_natural_wrappers(groups["resource"])
    body += emit_lookup("PotionID", groups["potion"])
    body += emit_lookup("ResourceID", groups["resource"])
    body += emit_lookup("HazardID", groups["hazard"])
    return body


def main() -> int:
    if not POISONS.is_file():
        print(f"missing {POISONS}")
        return 1
    groups = collect(build_fid_index(POISONS.read_bytes()))
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text(emit_script(groups), encoding="utf-8")
    print(
        f"wrote {OUT.name}  potions={len(groups['potion'])}  "
        f"resources={len(groups['resource'])}  hazards={len(groups['hazard'])}"
    )
    from build_alchemist_bombs import collect_alchemy_bind, write_alchemy_bind

    # Staged like every other build product; tools/install_build.py installs it.
    write_alchemy_bind(collect_alchemy_bind(), sfpaths.STAGE)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
