"""Robo-Kitten Mk II-IV plating looks: materials, body models and the item-mod records that switch them.

The plating marks (dock "Upgrade parts", Arc_AV_KittenMkPlating) had no look (ROBO_KITTEN.md: "Visual part swaps: not
yet"). Astra's Mk II-IV texture sets, re-baked onto the installed body's UVs by kitten_mk_bake.py, become:

* Materials\\Actors\\RoboKitten\\RoboKitten_Body_Mk{II,III,IV}.mat: clones of RoboKitten_Body.mat (fresh local IDs,
  the Mk colour map; normal and roughness shared);
* Meshes\\Actors\\RoboKitten\\Mesh\\RoboKitten_Body\\RoboKitten_Body_Mk*.nif: the installed body pointed at them
  (material path + MaterialID, material_links.Nif);
* records in ArcaneConduit_RoboKitten.esm, built the way Starfield's own creature skins are (mod_CCT_Skin_*: an
  OMOD on TESNPC_InstanceData whose NSKN property sets the skin):
    KYWD Arc_ap_KittenPlating (attach point, type 2) - in the kitten NPC's APPR;
    KYWD Arc_ma_RoboKitten (mod association, type 5) - in the kitten NPC's KWDA, the OMODs' MNAM;
    ARMA/ARMO Arc_ARMA_RoboKittenBody_Mk* / Arc_ARMO_Skin_RoboKitten_Mk* (clones of the live skin, Mk model);
    OMOD Arc_OMOD_KittenPlating_Mk* (NSKN = that skin).
  Mk I is the base skin (no mod). arc_kittendock swaps the mod on the kitten (ObjectReference.AttachMod/RemoveMod).
  Other plugins add their own kitten looks the same way: an OMOD on Arc_ap_KittenPlating targeting Arc_ma_RoboKitten.

New records go in by EditorID (plugin_doc.inject_factory_records); the existing records are left as they are, except
the kitten NPC (APPR added, KWDA extended). Everything is staged under Build/Data.

    python kitten_mk_assets.py            # stage
    python kitten_mk_assets.py --apply    # stage, then install (tools/install_build.py) - game closed
"""
from __future__ import annotations

import argparse
import json
import struct
import subprocess
import sys
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(next(p for p in HERE.parents if (p / "sfpaths.py").is_file())))
import sfpaths  # noqa: E402

sys.path.insert(0, str(HERE))
from material_links import Nif  # noqa: E402
from plugin_doc import PluginDocument, inject_factory_records  # noqa: E402
from sfform import OMOD_FORMID_INT, OMOD_SET, flst, from_record, kywd, omod, pack_omod_property  # noqa: E402

PLUGIN = "ArcaneConduit_RoboKitten.esm"
BS = "\\"
MARKS = (("MkII", "Mk II"), ("MkIII", "Mk III"), ("MkIV", "Mk IV"))
BODY_DIR = Path("Meshes/Actors/RoboKitten/Mesh/RoboKitten_Body")
BODY_NIF = BODY_DIR / "RoboKitten_Body.nif"
MAT_DIR = Path("Materials/Actors/RoboKitten")
BASE_MAT = MAT_DIR / "RoboKitten_Body.mat"
TEX_DIR = "Data\\Textures\\RoboKitten\\RoboKitten_Body"
ARMA_EDID = "Arc_ARMA_RoboKittenBody"
SKIN_EDID = "Arc_ARMO_Skin_RoboKitten"
NPC_EDID = "Arc_NPC_RoboKitten"
AP_EDID = "Arc_ap_KittenPlating"
MA_EDID = "Arc_ma_RoboKitten"
LIST_EDID = "Arc_FLST_KittenPlatingSkins"   # [Mk I base skin, Mk II, Mk III, Mk IV]: what the DLL applies
KYWD_ATTACH_POINT = 2   # ap_CCT_Skin's TNAM
KYWD_MOD_ASSOC = 5      # ma_CCT's TNAM


def mat_path(rel: Path) -> str:
    return "Materials" + BS + BS.join(rel.parts[1:])


def stage_material(mark: str) -> Path:
    rel = MAT_DIR / f"RoboKitten_Body_{mark}.mat"
    doc = json.loads((sfpaths.DATA / BASE_MAT).read_bytes().decode("utf-8-sig"))
    ids = [o["ID"] for o in doc["Objects"] if str(o.get("ID", "")).startswith("res:")]
    id_map = {}
    for i, old in enumerate(ids):   # material_links._clone_material's scheme: unique local IDs per file
        parts = old.split(":")
        id_map[old] = f"res:{zlib.crc32(mat_path(rel).lower().encode() + bytes([i])) & 0xFFFFFFFF:08X}:{parts[2]}:{parts[3]}"
    color = f"{TEX_DIR}{BS}RoboKitten_Body_{mark}_color.dds"

    def walk(node):
        if isinstance(node, dict):
            return {k: walk(v) for k, v in node.items()}
        if isinstance(node, list):
            return [walk(v) for v in node]
        if isinstance(node, str):
            if node in id_map:
                return id_map[node]
            if node.startswith("RoboKitten_Body") and not node.endswith(".dds"):   # CTName labels
                return node.replace("RoboKitten_Body", f"RoboKitten_Body_{mark}", 1)
        return node

    doc = walk(doc)
    doc["Filename"] = "MATERIALS" + BS + BS.join(rel.parts[1:])
    hits = 0
    for obj in doc["Objects"]:
        for comp in obj.get("Components", []):
            if comp.get("Type") == "BSMaterial::MRTextureFile" and comp.get("Index") == 0:
                comp["Data"]["FileName"] = color
                hits += 1
    slots = doc.get("Summary", {}).get("Layer1", {}).get("Textures", {})
    if "Albedo" in slots:
        slots["Albedo"]["File"] = color
    if hits != 1:
        raise SystemExit(f"{BASE_MAT}: expected one colour texture slot, found {hits}")
    dest = sfpaths.STAGE / rel
    dest.parent.mkdir(parents=True, exist_ok=True)
    dest.write_text(json.dumps(doc, indent="\t"), encoding="utf-8")
    return dest


def stage_body(mark: str) -> tuple[Path, str]:
    data = (sfpaths.DATA / BODY_NIF).read_bytes()
    old = Nif(data).materials()
    base = next((m for m in old if m.lower().endswith("robokitten_body.mat")), None)
    if not base:
        raise SystemExit(f"{BODY_NIF}: no RoboKitten_Body.mat reference ({old})")
    new = base[: -len("RoboKitten_Body.mat")] + f"RoboKitten_Body_{mark}.mat"
    out = Nif(data).with_material(base, new)
    rel = BODY_DIR / f"RoboKitten_Body_{mark}.nif"
    dest = sfpaths.STAGE / rel
    dest.parent.mkdir(parents=True, exist_ok=True)
    dest.write_bytes(out)
    return dest, BS.join(rel.parts[1:])   # model path as ARMA MOD2 stores it (no "Meshes\")


def stage_plugin() -> Path:
    doc = PluginDocument.load(sfpaths.DATA / PLUGIN)
    live = doc.by_edid()
    for need in (ARMA_EDID, SKIN_EDID, NPC_EDID):
        if need not in live:
            raise SystemExit(f"{PLUGIN}: {need} missing")
    fid = iter(range(0x00F00000, 0x00F00100))   # factory IDs; inject_factory_records maps them onto the plugin
    ap = kywd(AP_EDID, next(fid), type=KYWD_ATTACH_POINT, full="Kitten plating",
              notes="Robo-Kitten look slot. OMODs on this attach point targeting Arc_ma_RoboKitten change its skin.")
    ma = kywd(MA_EDID, next(fid), type=KYWD_MOD_ASSOC, notes="Mods that may go on a Robo-Kitten.")
    recs = [ap, ma]
    skins = [live[SKIN_EDID].form_id]
    for mark, label in MARKS:
        _dest, model = stage_body(mark)
        arma = from_record(live[ARMA_EDID], edid=f"{ARMA_EDID}_{mark}", form_id=next(fid))
        arma.set_sub(b"MOD2", model.encode("latin1") + b"\0")
        armo = from_record(live[SKIN_EDID], edid=f"{SKIN_EDID}_{mark}", form_id=next(fid), full=f"Robo-Kitten Plating {label}")
        armo.set_sub(b"MODL", struct.pack("<I", arma.form_id))
        mod = omod(f"Arc_OMOD_KittenPlating_{mark}", next(fid), full=f"Kitten Plating {label}",
                   desc=f"{label} plating finish for the Robo-Kitten.", attach_point=ap.form_id,
                   instance="TESNPC_InstanceData", target_keywords=[ma.form_id],
                   properties=[pack_omod_property("NSKN", armo.form_id, vtype=OMOD_FORMID_INT, function=OMOD_SET)])
        recs += [arma, armo, mod]
        skins.append(armo.form_id)
    # Bot test 2026-12-08: AttachMod on a live kitten returns true but the mod does not stay (the next RemoveMod
    # cannot find it; skin unchanged). So the DLL sets the kitten's skin itself from this list by plating mark
    # (RoboKitten.cpp ApplyPlatingSkin). Other plugins change the looks by editing this list (or patch it with
    # Real Time Form Patcher); the OMODs stay for spawn-time templates.
    recs.append(flst(LIST_EDID, next(fid), *skins, full="Robo-Kitten plating skins by mark"))
    added, _ = inject_factory_records(doc, recs)
    live = doc.by_edid()
    ap_id, ma_id = live[AP_EDID].form_id, live[MA_EDID].form_id

    npc = live[NPC_EDID]
    kw = list(struct.unpack(f"<{len(npc.sub(b'KWDA') or b'') // 4}I", npc.sub(b"KWDA") or b""))
    if ma_id not in kw:
        kw.append(ma_id)
        npc.set_sub(b"KWDA", struct.pack(f"<{len(kw)}I", *kw))
        npc.set_sub(b"KSIZ", struct.pack("<I", len(kw)))
    appr = list(struct.unpack(f"<{len(npc.sub(b'APPR') or b'') // 4}I", npc.sub(b"APPR") or b""))
    if ap_id not in appr:
        appr.append(ap_id)
        data = struct.pack(f"<{len(appr)}I", *appr)
        if npc.sub(b"APPR") is None:   # vanilla order: ... KSIZ KWDA APPR ...
            subs = npc.subs
            at = next(i for i, s in enumerate(subs) if s.tag == b"KWDA") + 1
            subs.insert(at, type(subs[0])(b"APPR", data))
            npc.sync()
        else:
            npc.set_sub(b"APPR", data)
    dest = doc.save(sfpaths.STAGE / PLUGIN)
    print(f"plugin       {dest} ({added} new record(s); {NPC_EDID}: APPR {AP_EDID}, KWDA + {MA_EDID})")
    return dest


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--apply", action="store_true", help="install the staged files (game closed)")
    args = ap.parse_args(argv)
    for mark, _label in MARKS:
        tex = sfpaths.STAGE / "Textures/RoboKitten/RoboKitten_Body" / f"RoboKitten_Body_{mark}_color.dds"
        if not tex.is_file():
            raise SystemExit(f"{tex} missing: run kitten_mk_bake.py and convert the colour maps first")
        print(f"material     {stage_material(mark)}")
    stage_plugin()
    if args.apply:
        rels = [f"Textures/RoboKitten/RoboKitten_Body/RoboKitten_Body_{m}_color.dds" for m, _ in MARKS]
        rels += [f"Materials/Actors/RoboKitten/RoboKitten_Body_{m}.mat" for m, _ in MARKS]
        rels += [f"{BODY_DIR.as_posix()}/RoboKitten_Body_{m}.nif" for m, _ in MARKS]
        for rel in rels:
            subprocess.run([sys.executable, "-B", str(sfpaths.GAME_ROOT / "tools/install_build.py"), "--only", rel, "--apply"],
                           check=True)
        subprocess.run([sys.executable, "-B", str(sfpaths.GAME_ROOT / "tools/install_build.py"), "--only", PLUGIN,
                        "--allow-factory-esm", "--apply"], check=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
