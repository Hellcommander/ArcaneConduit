"""Stage the new-body Robo-Kitten candidate into its own folder (never Build/Data, never Data).

The candidate is the SFMAG job `robo_kitten_smooth`: one soft creature-style skin with rigid
armour plates, baked colour / roughness / normal maps, round eyes with lids, an opening mouth and
voice clips (SFMAG/tools/blender/_robo_kitten.py with KITTEN_SMOOTH_BODY=1). The current kitten
keeps its own job (`robo_kitten`) and its staged files; this tool only reuses robokitten_assets.py
with the job and the stage folder pointed elsewhere:

    python ArcaneConduit/tools/robokitten_candidate_assets.py
        -> Build/RoboKitten-Smooth/Data/...

Differences from robokitten_assets.py:
* the normal map is the one baked from the detailed model, not the flat stand-in. Blender bakes
  tangent normals with +Y up (OpenGL); the green channel is flipped here for the game
  (assumed DirectX convention like earlier Creation Engine games: NOT yet confirmed in game).
* the eye glow map is staged as <stem>_glow.dds next to the others, but the material does not
  use it yet (the 1LayerStandard clone has no emissive layer).
"""
from __future__ import annotations

import argparse
import json
import os
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p / "sfpaths.py").is_file())
sys.path.insert(0, str(ROOT))
import sfpaths  # noqa: E402

sys.path.insert(0, str(HERE))

VOICE_CLIPS = ("talk", "meow", "chirp", "trill", "purr", "hiss", "growl", "yowl", "yelp")
# What a voice moves when it is laid over the body as an additive layer (kitten_graph.VOICE_TAGS). Measured on the
# exported clips 2026-12-11: these turn 3-73 degrees; the tail (1-17 degrees, left to the tail's own layers) and
# Spine_02 (under 4 degrees) are dropped.
VOICE_BONES = ("Jaw", "Head", "Neck", "Ear_L", "Ear_R", "Eyelid_L", "Eyelid_R")
# Additive layers (the .afx carries the Additive flag: without it the game plays them as full poses).
# staged stem -> (export stem, QuadrupedC .afx to copy, tag prefix, bones whose tracks are kept).
_NECK = ("Neck", "Head")
_SPINE = ("Spine_01", "Spine_02", "Spine_03")
ADDITIVE_CLIPS = {
    "lookdirections": ("lookdirections", "lookdirections", None, _NECK),
    "lookdirections_head": ("lookdirections", "lookdirections_head", None, _NECK),
    "tail_lookdirections": ("tail_lookdirections", "lookdirections", "Tail", ("Tail_01", "Tail_02", "Tail_03", "Tail_04")),
    "flinch_head01": ("flinch_head01", "flinch_head01", None, _NECK),
    "flinch_head02": ("flinch_head02", "flinch_head02", None, _NECK),
    "flinch_torso01": ("flinch_torso01", "flinch_torso01", None, _SPINE),
    "flinch_torso02": ("flinch_torso02", "flinch_torso02", None, _SPINE),
}
# QuadrupedC clip names the installed kitten answers and kitten_quadc.CLIPS does not list (found by
# comparing the installed archive with this stage, 2026-12-10). Each is the kitten motion nearest
# to what the quadruped does there; the new voice clips stand in for the howl and the threats.
_AMB_IN, _AMB_OUT, _AMB_IDLE = "furniture/ambush/enterfromstand", "furniture/ambush/exittostand", "furniture/ambush/idle"
EXTRA_CLIPS = {
    "firesingle_mouth1": "firesingle_mouth1", "firesingle_mouth2": "firesingle_mouth1",
    "firesingle_tail": "meleeattack_bite01",                       # the tail stab
    "frontexittorun": _AMB_OUT, "frontexittostand": _AMB_OUT, "frontexittostand_jumpdown": _AMB_OUT,
    "idle_howl01": "yowl", "idle_lookingup01": "relaxed_idle_flavor01", "idle_rakingground01": "relaxed_idle_flavor03",
    "meleeattack_bite02": "firesingle_mouth1", "creaturesmall/meleeattack_bite02": "firesingle_mouth1",
    "meleeattack_head01": "firesingle_mouth1", "meleeattack_head02": "firesingle_mouth1",
    **{f"meleeattack_{side}{angle}": "meleeattack_claw01" for side in ("left", "right") for angle in ("90", "180")},
    "meleeattack_tail02": "meleeattack_bite01",
    "meleeattackpower_bite01": "meleeattackpower01", "meleeattackpower_claw01": "meleeattackpower01",
    "meleeattackpower_head01": "meleeattackpower01", "meleeattackpower_tail01": "meleeattackpower01",
    "test_rom": "idle",
    "threat_assess01": "growl", "threat_backdown01": "staggerbackwardmedium", "threat_curious01": "relaxed_idle_flavor01",
    "threat_intimidate01": "hiss", "threat_listen01": "relaxed_idle",
}
EXTRA_FURNITURE = {
    "ambushfromunderground": {"enterfromstand": _AMB_IN, "exittostand": _AMB_OUT, "idle": _AMB_IDLE},
    "wallow": {"enterfromstand": _AMB_IN, "exittostand": _AMB_OUT, "idle": "relaxed_idle_flavor02"},
}
# Skeleton nodes that are not rig bones (the brain plugin and equipment look them up by name), and the
# P-<name> connect points the installed skeleton has for every attachment bone and sensor.
CONNECT = (
    "Clothing_Collar", "Clothing_Chest", "Clothing_Back", "Clothing_Belt", "Mount_Saddle", "Mount_BackCargo",
    "Mount_Shoulder_L", "Mount_Shoulder_R", "Armor_Helmet", "Mount_UnityCore", "Armor_Spine", "Armor_Head",
    "Armor_Shoulder_L", "Armor_Shoulder_R", "Armor_TailBase", "Armor_TailGuard", "Armor_TailBlade", "Mount_TailTip",
    "Clothing_TailBand", "Mount_KittenPassenger", "Mount_KittenShoulderHarness", "Sensor_TailTip",
    *(f"Sensor_TailRing_{i:02}" for i in range(8)),
    "BoosterExhaust_L", "BoosterExhaust_R",   # rig bones since the nozzles were added (the fit places them at the barrel ends)
    "Sensor_Whisker_L", "Sensor_Whisker_R",   # where the brain measures air disturbance (whisker pads, +Y outward)
)


def skeleton_extras(data: bytes) -> tuple[bytes, dict]:
    """Add BoosterExhaust_L/R and Sensor_Tail_01..03 nodes and the missing P- connect points."""
    import numpy as np

    import creature_scaffold as cs
    import kitten_tail_sensors as sensors
    import nif_collision as nc

    nif = nc.NifFile(data)
    names = cs._names(nif)
    world = {}

    def walk(i, parent):
        node = nc.Node.parse(nif.blocks[i][1])
        m = np.eye(4)
        m[:3, :3] = np.array(struct.unpack_from("<9f", node.middle, 20)).reshape(3, 3)
        m[:3, 3] = struct.unpack_from("<3f", node.middle, 8)
        world[i] = parent @ m
        for child in node.children:
            if child >= 0 and nif.blocks[child][0] == "NiNode":
                walk(child, world[i])

    walk(0, np.eye(4))

    def unit(v):
        return v / np.linalg.norm(v)

    def local(parent: str, point) -> tuple:
        m = world[names[parent]]
        return tuple(float(v) for v in np.linalg.solve(m[:3, :3], np.asarray(point) - m[:3, 3]))

    up = np.array([0.0, 0.0, 1.0])
    ahead = world[names["Head"]][:3, 3] - world[names["COM"]][:3, 3]
    ahead = unit(ahead - up * ahead.dot(up))
    right = np.cross(ahead, up)
    extra = []
    # Boosters: two exhaust sockets on the back cargo mount, pointing back and down (the layout the
    # installed kitten has: 32 mm either side, 9 mm up, 26 mm along the thrust line).
    cargo = world[names["Mount_BackCargo"]][:3, 3]
    thrust = unit(-0.90 * ahead - 0.44 * up)
    for sign, label in ((-1.0, "L"), (1.0, "R")):
        extra.append((f"BoosterExhaust_{label}", "Mount_BackCargo",
                      local("Mount_BackCargo", cargo + right * sign * 0.032 + up * 0.009 + thrust * 0.026)))
    # The old three shaft sensors, kept as sockets: on the upper side of each tail segment.
    for i, lift in ((1, 0.012), (2, 0.010), (3, 0.008)):
        bone, nxt = world[names[f"Tail_0{i}"]], world[names[f"Tail_0{i + 1}"]]
        axis = unit(nxt[:3, 3] - bone[:3, 3])
        out = up - axis * up.dot(axis)
        out = unit(out) if np.linalg.norm(out) > 1e-4 else unit(np.cross(axis, right))
        extra.append((f"Sensor_Tail_0{i}", f"Tail_0{i}", local(f"Tail_0{i}", bone[:3, 3] + out * lift)))
    sensors.SENSORS = [e for e in extra if e[0] not in names]
    data, added = sensors.add_sensors(data)

    nif = nc.NifFile(data)
    names = cs._names(nif)
    cp = next(i for i, (k, _b) in enumerate(nif.blocks) if k == "BSConnectPoint::Parents")
    blob = bytearray(nif.blocks[cp][1])
    have = set(re.findall(rb"P-[A-Za-z0-9_]+", bytes(blob)))
    points = [n for n in CONNECT if n in names and b"P-" + n.encode() not in have]
    struct.pack_into("<I", blob, 4, struct.unpack_from("<I", blob, 4)[0] + len(points))
    for name in points:
        for text in (name, "P-" + name):
            raw = text.encode()
            blob += struct.pack("<I", len(raw)) + raw
        blob += struct.pack("<8f", 1, 0, 0, 0, 0, 0, 0, 1)
    nif.blocks[cp] = ("BSConnectPoint::Parents", blob)
    out = nif.encode()
    check = nc.NifFile(out)
    total = struct.unpack_from("<I", check.blocks[cp][1], 4)[0]
    return out, {"nodes": added, "connect_points": len(points) + len(added), "connect_total": total,
                 "absent": [n for n in CONNECT if n not in names]}


GLOW_STEM = "RoboKitten_Glow"


def glow_material(name: str, glow_dds: str, like_id: str) -> dict:
    """An emissive material laid out like a working one (the 'Glowing Eyes - Contact Lenses' mod's, which the
    user pointed to): a layered-material root with shader model ColorEmissive and an enabled emissive block, one
    layer / material / texture set / UV stream / blender, and the glow map in texture slot 7. Only the layout
    is taken from the example; names, ids, texture and numbers are the kitten's."""
    import zlib

    tail = ":".join(like_id.split(":")[2:])         # the id's two trailing parts, as the kitten's own materials have

    def rid(tag: str) -> str:
        return f"res:{zlib.crc32((name + '/' + tag).lower().encode()) & 0xFFFFFFFF:08X}:{tail}"

    def colour(x, y, z):
        return {"Data": {"Value": {"Data": {"w": "1.000000", "x": f"{x:.6f}", "y": f"{y:.6f}", "z": f"{z:.6f}"}, "Type": "XMFLOAT4"}},
                "Type": "BSMaterial::Color"}

    def comp(kind, data, index=0):
        return {"Data": data, "Index": index, "Type": kind}

    layer, material, textures, uvs, blender = (rid(t) for t in ("layer", "material", "textureset", "uvstream", "blender"))
    return {"Objects": [
        {"Components": [
            comp("BSComponentDB::CTName", {"Name": name}),
            comp("BSMaterial::BlenderID", {"ID": blender}),
            comp("BSMaterial::LayerID", {"ID": layer}),
            comp("BSMaterial::AlphaSettingsComponent", {"AlphaTestThreshold": "0.000000",
                                                         "Blender": {"Data": {"VertexColorChannel": "Alpha"}, "Type": "BSMaterial::AlphaBlenderSettings"}}),
            comp("BSMaterial::EmissiveSettingsComponent", {"Enabled": "true", "Settings": {"Data": {
                "AdaptiveEmittance": "true", "EmissiveClipThreshold": "0.080000", "EmissiveTint": colour(1.0, 1.0, 1.0),
                "ExposureOffset": "6.000000", "LuminousEmittance": "150.000000"}, "Type": "BSMaterial::EmittanceSettings"}}),
            comp("BSMaterial::ShaderModelComponent", {"FileName": "ColorEmissive"}),
        ], "Parent": "materials\\layered\\root\\layeredmaterials.mat"},
        {"Components": [comp("BSComponentDB::CTName", {"Name": f"{name}_Layer1"}), comp("BSMaterial::MaterialID", {"ID": material}),
                        comp("BSMaterial::UVStreamID", {"ID": uvs})], "ID": layer, "Parent": "materials\\layered\\root\\layers.mat"},
        {"Components": [comp("BSComponentDB::CTName", {"Name": f"{name}_UVStream1"})], "ID": uvs,
         "Parent": "materials\\layered\\root\\uvstreams.mat"},
        {"Components": [comp("BSComponentDB::CTName", {"Name": f"{name}_Material1"}), comp("BSMaterial::TextureSetID", {"ID": textures}),
                        comp("BSMaterial::Color", colour(1.0, 1.0, 1.0)["Data"])], "ID": material,
         "Parent": "materials\\layered\\root\\materials.mat"},
        {"Components": [comp("BSComponentDB::CTName", {"Name": f"{name}_TextureSet1"}),
                        comp("BSMaterial::TextureReplacement", {"Color": colour(1.0, 1.0, 1.0), "Enabled": "false"}, 7),
                        comp("BSMaterial::TextureReplacement", {"Color": colour(0.3, 0.3, 0.3)}, 3),      # roughness: a constant
                        comp("BSMaterial::TextureReplacement", {"Color": colour(0.0, 0.0, 0.0)}, 4),      # metal: none
                        comp("BSMaterial::MRTextureFile", {"FileName": glow_dds}, 7)],
         "ID": textures, "Parent": "materials\\layered\\root\\texturesets.mat"},
        {"Components": [comp("BSComponentDB::CTName", {"Name": f"{name}_Blender1"}), comp("BSMaterial::UVStreamID", {"ID": ""})],
         "ID": blender, "Parent": "materials\\layered\\root\\blenders.mat"},
    ], "Version": 1}


def build_glow_part(stage: Path, base, glow, glow_dds: str, lift: float = 0.0004) -> dict:
    """The body's fully lit triangles as a second skinned model (see the call). Reads the staged body .mesh
    (layout: sf_mesh_weights.py), keeps each chosen triangle's vertices with their UVs, normals, tangents and
    weights, moves them `lift` metres out along the surface, and writes a new .mesh, a copy of the body's NIF
    that names it and the glow material."""
    import hashlib

    import numpy as np

    from material_links import Nif
    from sf_mesh_weights import check

    body_dir = stage / "Meshes" / "Actors" / base.ACTOR / "Mesh" / base.STEM
    nif_file = body_dir / f"{base.STEM}.nif"
    nif = nif_file.read_bytes()
    ref = re.search(rb"([\x00-\xff]{4})([\x00-\xff]{4})\x40\x00\x00\x00\x29\x00\x00\x00([0-9a-f]{20}\\[0-9a-f]{20})", nif)
    if not ref:
        return {"ok": False, "why": "the body model's mesh reference was not found"}
    old_key = ref.group(3)
    mesh_file = stage / "geometries" / (old_key.decode().replace("\\", "/") + ".mesh")
    data = mesh_file.read_bytes()
    lay = check(data)
    n_idx = struct.unpack_from("<I", data, 4)[0]
    tris = np.frombuffer(data, "<u2", n_idx, 8).astype(np.int64).reshape(-1, 3)
    at = 8 + 2 * n_idx
    scale, wpv, n = struct.unpack_from("<fII", data, at)
    if struct.unpack_from("<II", nif, ref.start(1)) != (n_idx, n):
        return {"ok": False, "why": "index / vertex counts in the body model do not match its mesh"}
    pos = np.frombuffer(data, "<i2", 3 * n, at + 12).astype(np.float64).reshape(n, 3) * (scale / 32767.0)
    at += 12 + 6 * n
    streams = []
    for _ in range(5):                               # uv, uv2, colours, normals, tangents (4 bytes a vertex)
        count = struct.unpack_from("<I", data, at)[0]
        if count not in (0, n):
            return {"ok": False, "why": "a vertex stream of the body mesh has an unexpected length"}
        streams.append(np.frombuffer(data, "<u4", count, at + 4))
        at += 4 + 4 * count
    weights = np.frombuffer(data, "<u2", 2 * n * wpv, lay["weights_at"] + 4).reshape(n, 2 * wpv)
    uv = streams[0].view("<f2").reshape(n, 2).astype(np.float64)
    h, w = glow.shape[:2]
    lum = glow.max(axis=2).astype(np.float64)

    def lit(points):
        x = np.clip((points[:, 0] % 1.0) * w, 0, w - 1).astype(int)
        y = np.clip((points[:, 1] % 1.0) * h, 0, h - 1).astype(int)
        return lum[y, x] > 40.0

    corners = uv[tris]                               # triangle, corner, uv
    keep = lit(corners[:, 0]) & lit(corners[:, 1]) & lit(corners[:, 2]) & lit(corners.mean(axis=1))
    for a, b in ((0, 1), (1, 2), (2, 0)):
        keep &= lit((corners[:, a] + corners[:, b]) * 0.5)
    chosen = tris[keep]
    if not len(chosen):
        return {"ok": False, "why": "no triangle of the body is lit all over"}
    # vertices in order of first use (the order the body's own mesh writer uses)
    flat = chosen.ravel()
    _u, first = np.unique(flat, return_index=True)
    order = flat[np.sort(first)]
    remap = -np.ones(n, dtype=np.int64)
    remap[order] = np.arange(len(order))
    idx = remap[chosen]
    p = pos[order]
    # out along the surface: the mean of the chosen triangles' own normals at each vertex, checked against the
    # stored vertex normals so the winding convention does not matter
    tri_n = np.cross(pos[chosen[:, 1]] - pos[chosen[:, 0]], pos[chosen[:, 2]] - pos[chosen[:, 0]])
    vn = np.zeros((len(order), 3))
    for c in range(3):
        np.add.at(vn, idx[:, c], tri_n)
    raw = streams[3][order]
    stored = np.stack([(raw & 1023), (raw >> 10) & 1023, (raw >> 20) & 1023], 1).astype(np.float64) / 511.5 - 1.0
    length = np.linalg.norm(vn, axis=1, keepdims=True)
    vn = np.where(length > 1e-12, vn / np.maximum(length, 1e-12), stored)
    vn[(vn * stored).sum(axis=1) < 0.0] *= -1.0
    p = p + vn * lift
    new_scale = float(max(scale, np.abs(p).max() * 1.0001))

    def stream(arr):
        return struct.pack("<I", len(arr)) + arr.tobytes()

    out = bytearray(data[:4] + struct.pack("<I", idx.size) + idx.astype("<u2").tobytes()
                    + struct.pack("<fII", new_scale, wpv, len(order)) + np.rint(p * 32767.0 / new_scale).astype("<i2").tobytes())
    for s in streams:
        out += stream(s[order] if len(s) else s)
    out += struct.pack("<I", len(order) * wpv) + weights[order].astype("<u2").tobytes() + struct.pack("<I", 0)
    groups, bounds, i, vo, io = [], [], 0, 0, 0
    while i < len(idx):                              # meshlets: up to 96 triangles on up to 96 vertices
        end = min(i + 96, len(idx))
        while len(np.unique(idx[i:end])) > 96:
            end -= 1
        ids = np.unique(idx[i:end])
        lo, hi = p[ids].min(0), p[ids].max(0)
        groups.append((len(ids), vo, end - i, io))
        bounds.append(np.r_[(lo + hi) * 0.5, (hi - lo) * 0.5])
        vo += len(ids)
        io += (3 * (end - i) + 3) & ~3
        i = end
    out += stream(np.array(groups, dtype="<u4")) + stream(np.array(bounds, dtype="<f4"))
    blob = bytes(out)
    check(blob)
    digest = hashlib.sha256(blob).hexdigest()
    new_key = (digest[:20] + "\\" + digest[20:40]).encode()
    geo = stage / "geometries" / digest[:20] / f"{digest[20:40]}.mesh"
    geo.parent.mkdir(parents=True, exist_ok=True)
    geo.write_bytes(blob)
    part = nif[:ref.start(1)] + struct.pack("<II", idx.size, len(order)) + nif[ref.end(2):ref.start(3)] + new_key + nif[ref.end(3):]
    old_mat = next((m for m in Nif(part).materials() if m.lower().endswith(f"{base.STEM.lower()}.mat")), None)
    if old_mat is None:
        return {"ok": False, "why": "the body model does not name its material"}
    part = Nif(part).with_material(old_mat, old_mat[: -len(f"{base.STEM}.mat")] + f"{GLOW_STEM}.mat")
    part = _single_lod(part)   # the body's distance LODs stay on the body: the glow part draws its own mesh only
    (body_dir / f"{GLOW_STEM}.nif").write_bytes(part)
    mat_rel = base.MAT_REL.with_name(f"{GLOW_STEM}.mat")
    body_mat = json.loads((stage / base.MAT_REL).read_text(encoding="utf-8-sig"))
    like = next(o["ID"] for o in body_mat["Objects"] if str(o.get("ID", "")).startswith("res:"))
    doc = glow_material(GLOW_STEM, glow_dds, like)
    doc["Filename"] = "MATERIALS\\" + "\\".join(mat_rel.parts[1:])
    (stage / mat_rel).write_text(json.dumps(doc, indent="\t"), encoding="utf-8")
    return {"ok": True, "nif": f"{GLOW_STEM}.nif", "mat": mat_rel.name, "tris": int(len(idx)), "verts": int(len(order)),
            "mesh": geo.relative_to(stage).as_posix()}


def afx_frames(blob: bytes) -> int:
    """Frame count of a vanilla .af (u16 run 5, bones, frames, x at 0x28; x varies on additive clips)."""
    five, _bones, frames, _x = struct.unpack_from("<4H", blob, 0x28)
    if five != 5 or frames <= 0:
        raise ValueError("vanilla .af header not understood")
    return frames


def bc5_endpoints(dds: Path) -> tuple[float, float]:
    """Mean x and y of a BC5 signed map as stored (first endpoint of each block), -1..1."""
    import numpy as np

    data = dds.read_bytes()
    height, width = struct.unpack_from("<II", data, 12)
    n = max(1, width // 4) * max(1, height // 4)
    blocks = np.frombuffer(data, np.uint8, n * 16, 148).reshape(n, 16)
    return (float(blocks[:, 0].view(np.int8).mean()) / 127.0, float(blocks[:, 8].view(np.int8).mean()) / 127.0)


# Authored motions (SFMAG/tools/blender/_robo_kitten_moves.py, Claude 2026-12-10) for the game clips that
# played a derived stance set or the nearest kitten motion. game name -> exported k_* stem.
def _stance(prefix: str, back: str | None = None) -> dict:
    p = f"k_{prefix}"
    table = {"idle": f"{p}_idle", "walkforward": f"{p}" if prefix != "sneak" else f"{p}_walk",
             "jogforward": f"{p}_fast" if prefix != "sneak" else f"{p}_run",
             "runforward": f"{p}_fast" if prefix != "sneak" else f"{p}_run",
             "walkforward_start": f"{p}_start", "runforward_start": f"{p}_start",
             "walkforward_stop_leftfoot": f"{p}_stop", "walkforward_stop_rightfoot": f"{p}_stop",
             **{f"turninplace_{d}{a}": f"{p}_turn_{d[0]}" for d in ("left", "right") for a in ("30", "90", "180")}}
    if back:
        table["walkbackward"] = back
    return table


AUTHORED_VARIANTS = {"Sneak": _stance("sneak", "k_sneak_back"), "Swim": _stance("swim"), "Climb": _stance("climb")}
AUTHORED_CLIPS = {
    # attacks (meleeattack_bite01 / firesingle_mouth1 played the tail stab before)
    "meleeattack_bite01": "k_bite_lunge", "meleeattack_bite02": "k_bite_lunge",
    "creaturesmall/meleeattack_bite02": "k_bite_lunge",
    "firesingle_mouth1": "k_mouth_shot", "firesingle_mouth2": "k_mouth_shot", "firesingle_tail": "k_tail_shot",
    "meleeattack_head01": "k_headbutt", "meleeattack_head02": "k_headslam", "meleeattack_tail02": "k_tail_sweep",
    "meleeattack_left90": "k_swipe_l90", "meleeattack_right90": "k_swipe_r90",
    "meleeattack_left180": "k_swipe_l180", "meleeattack_right180": "k_swipe_r180",
    "meleeattackpower_bite01": "k_power_bite", "meleeattackpower_claw01": "k_power_claw",
    "meleeattackpower_head01": "k_power_head", "meleeattackpower_tail01": "k_power_tail",
    # threats and idles
    "threat_assess01": "k_threat_assess", "threat_backdown01": "k_threat_backdown",
    "threat_curious01": "k_threat_curious", "threat_intimidate01": "k_threat_intimidate",
    "threat_listen01": "k_threat_listen", "idle_lookingup01": "k_look_up", "idle_rakingground01": "k_rake_ground",
    "test_rom": "k_test_rom",
    # dodges, jumps, knockdowns, heavy hits, digging in / out
    "dodgeback": "k_dodge_b", "dodgeleft": "k_dodge_l", "dodgeright": "k_dodge_r",
    "evadeleft": "k_dodge_l", "evaderight": "k_dodge_r",
    "jumprunforward": "k_jump_launch", "jumptraversal": "k_jump_launch",
    "jumprunforwardfall": "k_jump_fall", "jumprunforwardfallloop": "k_jump_fall", "jumprunland": "k_jump_land",
    "knockdown_forward": "k_knockdown_f", "knockdown_backward": "k_knockdown_b",
    "criticalhit_head": "k_crit_head", "criticalhit_legs": "k_crit_legs", "criticalhit_torso": "k_crit_torso",
    "tunnelstart": "k_under_enter", "tunnelstop": "k_under_exit",
    "frontexittorun": "k_ambush_to_run", "frontexittostand_jumpdown": "k_ambush_jumpdown",
}
AUTHORED_FURNITURE = {
    "wallow": {"enterfromstand": "k_wallow_enter", "exittostand": "k_wallow_exit", "idle": "k_wallow_idle"},
    "ambushfromunderground": {"enterfromstand": "k_under_enter", "exittostand": "k_under_exit", "idle": "k_under_idle"},
    "ambush": {"frontexittorun": "k_ambush_to_run"},
}


def use_authored_motions(qc, export_anims: Path) -> dict:
    """Point kitten_quadc's tables (for this run only) at the authored k_* clips the export has. A clip
    missing from the export keeps its stand-in (an export made before the motions existed)."""
    have = {f.stem.lower() for f in export_anims.glob("k_*.af")}
    used, missing = 0, set()

    def ok(stem: str) -> bool:
        if stem in have:
            return True
        missing.add(stem)
        return False

    for prefix, table in AUTHORED_VARIANTS.items():
        for base_tag, stem in table.items():
            if ok(stem):
                qc.VARIANTS[prefix][base_tag] = (stem, None)       # authored: no derivation
                used += 1
    for name, stem in AUTHORED_CLIPS.items():
        if ok(stem):
            qc.CLIPS[name] = stem
            used += 1
    for folder, table in AUTHORED_FURNITURE.items():
        for clip, stem in table.items():
            if ok(stem):
                qc.FURNITURE.setdefault(folder, {})[clip] = stem
                used += 1
    sys.path.insert(0, str(sfpaths.SFMAG_TOOLS / "blender"))
    import _robo_kitten_moves as moves
    qc.ATTACK_TIMING.update({k: v for k, v in moves.ATTACK_TIMING.items() if k in have})
    return {"used": used, "missing": sorted(missing)}



def _additive_channels(rotation: list, last: int) -> dict:
    """A track laid out like the game's additive clips: Scalar 1 and Translation 0 on frames 0 and last."""
    return {"Scalar": [(0, (1.0,)), (last, (1.0,))], "Translation": [(0, (0.0, 0.0, 0.0)), (last, (0.0, 0.0, 0.0))],
            "Rotation": rotation}

def _single_lod(nif_blob: bytes) -> bytes:
    """Keep only the first mesh entry of every BSGeometry (2026-12-12). The glow part starts as a copy of the
    body's NIF; once the body carries distance LODs (_robo_kitten_lods.py) the copy would list the body's LOD
    meshes too and draw the whole body in the glow material at a distance. Layout as _robo_kitten_lods.py
    reads it: 132 header bytes, then 4 slots, each a 0 byte (empty) or 1 + 16 + path bytes."""
    import nif_collision as nc

    header, slots = 132, 4
    nif = nc.NifFile(nif_blob)
    changed = False
    for i, (kind, blob) in enumerate(nif.blocks):
        if kind != "BSGeometry":
            continue
        p, entries = header, []
        for _ in range(slots):
            if blob[p] == 0:
                p += 1
                continue
            n = struct.unpack_from("<I", blob, p + 13)[0]
            entries.append(bytes(blob[p:p + 17 + n]))
            p += 17 + n
        if len(entries) > 1:
            nif.blocks[i] = (kind, bytes(blob[:header]) + entries[0] + b"\x00" * (slots - 1) + bytes(blob[p:]))
            changed = True
    return nif.encode() if changed else nif_blob


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--job", type=Path, default=sfpaths.SFMAG_TOOLS.parent / "dist" / "jobs" / "robo_kitten_smooth")
    ap.add_argument("--stage", type=Path, default=sfpaths.GAME_ROOT / "Build" / "RoboKitten-Smooth" / "Data")
    ap.add_argument("--keep-green", action="store_true", help="do not flip the normal map's green channel")
    args = ap.parse_args()
    data = sfpaths.DATA.resolve()
    main_stage = (sfpaths.GAME_ROOT / "Build" / "Data").resolve()
    stage = args.stage.resolve()
    if stage in (data, main_stage) or data in stage.parents or main_stage in stage.parents:
        print(f"refusing to stage the candidate into {stage}", file=sys.stderr)
        return 1

    sfpaths.STAGE = stage
    import robokitten_assets as base

    base.JOB = args.job
    import kitten_quadc as qc

    # Only for this run: the shared tables in kitten_quadc.py stay as they are for the current kitten.
    qc.CLIPS.update(EXTRA_CLIPS)
    qc.FURNITURE.update(EXTRA_FURNITURE)
    authored = use_authored_motions(qc, args.job / "sgb_export" / "Meshes" / "Actors" / base.ACTOR / "Animations")
    print(f"authored     {authored['used']} game clips play authored k_* motions"
          + (f"; not in the export, stand-ins kept: {', '.join(authored['missing'])}" if authored["missing"] else ""))
    code = base.main()
    if code:
        return code

    # The scripted motions' animation nodes each need their own id. kitten_graph.build() clones them from one
    # template node, id included; the installed graph was given per-motion ids afterwards, in place
    # (Build/RoboKitten-NavRepair/update_assets.py). Same rule here, so a rebuilt graph matches the installed one.
    import uuid
    import xml.etree.ElementTree as ET

    import kitten_graph

    graph_file = stage / "Meshes" / "AnimTextData" / "Tables" / "Graphs" / base.GRAPH_NAME
    graph = ET.fromstring(graph_file.read_bytes())
    renamed = 0
    for node in graph.iter("node"):
        if node.findtext("node_type") != "NT_ANIMATION_NODE":
            continue
        props = {r.findtext("prop[1]/value"): r.findtext("prop[2]/value") for r in node.findall("property_sheet/row")}
        if props.get("TagName") in kitten_graph.MOTION_TAGS:
            want = str(uuid.uuid5(uuid.NAMESPACE_URL, "robokitten/motion/" + props["TagName"]))
            if node.findtext("guid") != want:
                node.find("guid").text = want
                renamed += 1
    # No two nodes may share an id either (the tail aim and tail look pose tables were cloned with one id;
    # the installed graph has no duplicates). The first keeps it, later ones get an id from their name.
    seen: set[str] = set()
    for node in graph.iter("node"):
        guid = node.find("guid")
        if guid is None or not guid.text:
            continue
        if guid.text in seen:
            name = next((r.findtext("prop[2]/value") for r in node.findall("property_sheet/row")
                         if r.findtext("prop[1]/value") == "Name"), None) or f"node{len(seen)}"
            guid.text = str(uuid.uuid5(uuid.NAMESPACE_URL, "robokitten/node/" + name))
            renamed += 1
        seen.add(guid.text)
    if renamed:
        graph_file.write_bytes(ET.tostring(graph, encoding="utf-8", short_empty_elements=False))
    print(f"graph        {renamed} nodes given their own ids (scripted motions, cloned tables)")

    skel = stage / "Meshes" / "Actors" / base.ACTOR / "CharacterAssets" / "skeleton.nif"
    blob, info = skeleton_extras(skel.read_bytes())
    skel.write_bytes(blob)
    print(f"skeleton     + nodes {', '.join(info['nodes']) or 'none'}; + {info['connect_points']} connect points "
          f"({info['connect_total']} in all)" + (f"; NOT in the rig: {info['absent']}" if info["absent"] else ""))

    # kitten_quadc.build keeps only the clips the QuadrupedC graph names; the speech clips have
    # their own names and are dropped there. Put them back as exported (nothing plays them yet).
    import re
    import shutil

    export_anims = args.job / "sgb_export" / "Meshes" / "Actors" / base.ACTOR / "Animations"
    staged_anims = stage / "Meshes" / "Actors" / base.ACTOR / "Animations"
    voice = []
    for name in VOICE_CLIPS:
        src = export_anims / f"{name}.af"
        if src.is_file():
            shutil.copy2(src, staged_anims / src.name)
            title = name.capitalize()
            # The export writes no .afx for these; the tag is what an idle or the brain will play.
            (staged_anims / f"{name}.afx").write_text(
                f"<root>\n\t<is_state>1</is_state>\n\t<tag>{title}</tag>\n\t<filename>{title}.af</filename>\n"
                f"\t<rampout>6</rampout>\n</root>\n", encoding="utf-8")
            voice.append(name)
    print(f"voice clips  {len(voice)}: {', '.join(voice)}")

    # Additive layers: the pose tables for the graph's aim nodes (LookDirections for head tracking,
    # the same tag under the tail node's "Tail" prefix) and the flinch twitches. Each keeps only the
    # bones it turns and takes QuadrupedC's own .afx (Additive flag, events) at the kitten clip's length.
    import kitten_gaits as gaits

    api = qc._api()
    van = qc._Vanilla()
    rig = stage / "Meshes" / "Actors" / base.ACTOR / "CharacterAssets" / "skeleton.rig"
    for name, (source, template, prefix, keep) in ADDITIVE_CLIPS.items():
        src = export_anims / f"{source}.af"
        if not src.is_file():
            print(f"additive     {name}: {source}.af is not in the export")
            continue
        dst = staged_anims / f"{name}.af"
        shutil.copy2(src, dst)
        title, tracks, last = gaits.read_clip(api, rig, dst)
        kept = [t for t in tracks if (t[0].decode() if isinstance(t[0], bytes) else t[0]) in keep]
        gaits.write_clip(api, rig, dst, title, kept, last)
        afx = van.read(f"{template}.afx").decode("utf-8")
        if "<flag>Additive</flag>" not in afx:
            raise SystemExit(f"{template}.afx is not an additive clip")
        afx = gaits.retime_afx(afx, afx_frames(van.read(f"{template}.af")) - 1, last)
        if prefix:
            afx = qc._with_prefix(afx, prefix)
        dst.with_suffix(".afx").write_bytes(afx.encode("utf-8"))
        print(f"additive     {name}: {len(kept)} of {len(tracks)} bone tracks kept, frames 0..{last}"
              + (f", prefix {prefix}" if prefix else ""))

    # The whisker tell's clips (kitten_graph.WHISKER_TAGS): additive, on the two whisker bones only. They have no
    # QuadrupedC counterpart, so their .afx is written here; a state clip, so the graph loops it while it is picked.
    whisk = []
    for tag in kitten_graph.WHISKER_TAGS:
        src = export_anims / f"{tag.lower()}.af"
        if not src.is_file():
            print(f"whisker      {tag}: {src.name} is not in the export")
            continue
        dst = staged_anims / src.name
        shutil.copy2(src, dst)
        title, tracks, last = gaits.read_clip(api, rig, dst)
        kept = [t for t in tracks if (t[0].decode() if isinstance(t[0], bytes) else t[0]) in ("Whisker_L", "Whisker_R")]
        gaits.write_clip(api, rig, dst, title, kept, last)
        dst.with_suffix(".afx").write_text(
            f"<root>\n\t<is_state>1</is_state>\n\t<tag>{tag}</tag>\n\t<filename>{tag}.af</filename>\n"
            f"\t<flags>\n\t\t<flag>Additive</flag>\n\t</flags>\n</root>\n", encoding="utf-8")
        whisk.append(f"{tag} ({len(kept)} bones, {last + 1} frames)")
    print(f"whisker tell {', '.join(whisk) if whisk else 'no clips'}")

    # The voice layer's clips (kitten_graph.VOICE_TAGS; 2026-12-11): additive, on the face bones only. The exported
    # voice clips are full poses over the upright stance, so each kept bone's rotation is turned into its change
    # since the clip's first frame, laid on the rig's rest rotation: frame 0 is then exactly the rest pose (mouth
    # shut, lids open), whichever of "rest pose" or "first frame" the engine takes as an additive clip's zero. The
    # flinch and look layers are keyed the same way (their frame 0 equals the exported rest pose).
    # VoiceRest = the rest pose held: what the layer plays while the brain's voice value is 0.
    # Rest rotations as the exporter writes them: the exported WhiskerRest clip keys every bone at the rest pose
    # (the rig file's own bone rotations are NOT the same numbers: Head is 85 degrees off, measured 2026-12-11).
    rest_src = export_anims / "whiskerrest.af"
    rest_q = {}
    if rest_src.is_file():
        for name, _index, channels in gaits.read_clip(api, rig, rest_src)[1]:
            if channels.get("Rotation"):
                rest_q[name.decode() if isinstance(name, bytes) else name] = channels["Rotation"][0][1]
    else:
        print("voice layer  no whiskerrest.af in the export (the rest pose reference): layer not staged")

    def mul(a, b):          # Hamilton product, (x, y, z, w)
        ax, ay, az, aw = a
        bx, by, bz, bw = b
        return (aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx,
                aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz)

    def inv(a):
        return (-a[0], -a[1], -a[2], a[3])

    voiced, rest_tracks = [], None
    for tag in (kitten_graph.VOICE_TAGS[1:] if rest_q else ()):
        stem = tag[len("Voice"):].lower()
        src = export_anims / f"{stem}.af"
        if not src.is_file():
            print(f"voice layer  {tag}: {src.name} is not in the export")
            continue
        dst = staged_anims / f"{tag.lower()}.af"
        shutil.copy2(src, dst)
        title, tracks, last = gaits.read_clip(api, rig, dst)
        kept = []
        for name, index, channels in tracks:
            bone = name.decode() if isinstance(name, bytes) else name
            rows = channels.get("Rotation")
            if bone not in VOICE_BONES or not rows or bone not in rest_q:
                continue
            first = rows[0][1]
            out = []
            for frame, value in rows:
                q = mul(rest_q[bone], mul(inv(first), value))
                n = sum(v * v for v in q) ** 0.5
                out.append((frame, tuple(v / n for v in q)))
            # Every clip the game plays carries Scalar, Translation and Rotation on each track; the voice clips had
            # Rotation only and never moved a bone in game (2026-12-11). Additive form as the flinch / whisker clips:
            # scale 1 and no translation, keyed on the first and last frame.
            if os.environ.get("KITTEN_VOICE_FULLPOSE") == "1":   # test: the exported full pose, its own scale / translation
                kept.append((name, index, {**{k: channels[k] for k in ("Scalar", "Translation") if channels.get(k)}, "Rotation": rows}))
            else:
                kept.append((name, index, _additive_channels(out, last)))
        gaits.write_clip(api, rig, dst, title, kept, last)
        dst.with_suffix(".afx").write_text(
            f"<root>\n\t<is_state>1</is_state>\n\t<tag>{tag}</tag>\n\t<filename>{tag}.af</filename>\n"
            + (f"\t<flags>\n\t\t<flag>Additive</flag>\n\t</flags>\n" if os.environ.get("KITTEN_VOICE_FULLPOSE") != "1" else "")  # test switch 2026-12-11: no Additive flag
            + "</root>\n", encoding="utf-8")
        voiced.append(f"{tag} ({len(kept)} bones, {last + 1} frames)")
        if rest_tracks is None:
            rest_tracks = (title, [(name, index, _additive_channels([(f, rest_q[name.decode() if isinstance(name, bytes) else name])
                                                                        for f in range(8)], 7)) for name, index, _ch in kept])
    if rest_tracks is not None:
        tag = kitten_graph.VOICE_TAGS[0]
        dst = staged_anims / f"{tag.lower()}.af"
        shutil.copy2(staged_anims / f"{kitten_graph.VOICE_TAGS[1].lower()}.af", dst)
        gaits.write_clip(api, rig, dst, rest_tracks[0], rest_tracks[1], 7)
        dst.with_suffix(".afx").write_text(
            f"<root>\n\t<is_state>1</is_state>\n\t<tag>{tag}</tag>\n\t<filename>{tag}.af</filename>\n"
            f"\t<flags>\n\t\t<flag>Additive</flag>\n\t</flags>\n</root>\n", encoding="utf-8")
        voiced.insert(0, f"{tag} (8 frames)")
    print(f"voice layer  {', '.join(voiced) if voiced else 'no clips'}")

    # The tail-ready layer's clips (kitten_graph.TAIL_READY_TAGS; 2026-12-11): additive, Tail_01..04 only.
    # TailReadyRest = the rest pose held (no change). TailReady = what must be added to the standing idle's tail
    # carriage to get the rest arch back (the scorpion arch the tail aim table is measured from): per bone
    # rest x inverse(idle carriage) x rest, so base x inverse(rest) x TailReady = rest when the base is the idle
    # carriage. Other clips' carriage differs a little from the idle's; the arch then differs by that much.
    tail_bones = ("Tail_01", "Tail_02", "Tail_03", "Tail_04")
    idle = staged_anims / "idle.af"
    if rest_q and idle.is_file() and all(b in rest_q for b in tail_bones):
        title, tracks, _last = gaits.read_clip(api, rig, idle)
        carried, index_of, raw_name = {}, {}, {}
        for name, index, channels in tracks:
            bone = name.decode() if isinstance(name, bytes) else name
            if bone in tail_bones and channels.get("Rotation"):
                carried[bone], index_of[bone], raw_name[bone] = channels["Rotation"][0][1], index, name
        if len(carried) == len(tail_bones):
            import math

            def unit(q):
                n = sum(v * v for v in q) ** 0.5
                return tuple(v / n for v in q)

            ready = {b: unit(mul(rest_q[b], mul(inv(carried[b]), rest_q[b]))) for b in tail_bones}
            turn = {b: round(math.degrees(2 * math.acos(min(1.0, abs(sum(x * y for x, y in zip(rest_q[b], carried[b])))))), 1)
                    for b in tail_bones}
            for tag, pose in zip(kitten_graph.TAIL_READY_TAGS, (rest_q, ready)):
                dst = staged_anims / f"{tag.lower()}.af"
                shutil.copy2(idle, dst)
                gaits.write_clip(api, rig, dst, title,
                                 [(raw_name[b], index_of[b], {"Rotation": [(f, pose[b]) for f in range(8)]}) for b in tail_bones], 7)
                dst.with_suffix(".afx").write_text(
                    f"<root>\n\t<is_state>1</is_state>\n\t<tag>{tag}</tag>\n\t<filename>{tag}.af</filename>\n"
                    f"\t<flags>\n\t\t<flag>Additive</flag>\n\t</flags>\n</root>\n", encoding="utf-8")
            print(f"tail ready   {', '.join(kitten_graph.TAIL_READY_TAGS)} (4 bones, 8 frames); the idle carries the tail "
                  f"{turn} degrees off the rest arch")
        else:
            print("tail ready   idle.af has no rotation tracks for the four tail bones: layer not staged")
    else:
        print("tail ready   no rest reference or no idle.af: layer not staged")

    # Every export leaves its own hash-named geometry in the job; stage only what the skin names.
    used = set()
    for nif in (stage / "Meshes" / "Actors" / base.ACTOR).rglob("*.nif"):
        used.update(m.decode().split("\\")[0] for m in re.findall(rb"[0-9a-f]{20}\\[0-9a-f]{20}", nif.read_bytes()))
    stale = 0
    geo = stage / "geometries"
    if used and geo.is_dir():
        for folder in list(geo.iterdir()):
            if folder.is_dir() and folder.name not in used:
                shutil.rmtree(folder)
                stale += 1
    print(f"geometry     kept {len(used)} referenced, removed {stale} from older exports")

    from PIL import Image

    tex_dest = stage / base.TEX_REL
    baked = args.job / "input" / "textures_baked"
    texconv = sfpaths.location("texconv")
    # Preserve the authored atlas resolution across all material channels and plating tiers.
    with Image.open(baked / f"{base.STEM}_color.png") as atlas:
        atlas_size = atlas.size
    normal_png = baked / f"{base.STEM}_normal.png"
    if normal_png.is_file():
        img = Image.open(normal_png).convert("RGB").resize(atlas_size, Image.LANCZOS)
        if not args.keep_green:
            r, g, b = img.split()
            img = Image.merge("RGB", (r, g.point(lambda v: 255 - v), b))
        with tempfile.TemporaryDirectory() as tmp:
            png = Path(tmp) / f"{base.STEM}_normal.png"
            img.save(png)
            subprocess.run([str(texconv), "-y", "-nologo", "-f", "BC5_SNORM", "-dx10", "-o", str(tex_dest), str(png)],
                           check=True, capture_output=True)
        x, y = bc5_endpoints(tex_dest / f"{base.STEM}_normal.dds")
        print(f"normal map   baked ({'green flipped' if not args.keep_green else 'green as baked'}); stored mean x {x:+.3f} y {y:+.3f} "
              f"(near 0 = the 0..1 PNG was biased to signed as intended)")
    else:
        print(f"normal map   {normal_png} missing: the flat stand-in stays")
    # Glow. The body's own glow map (round eyes, ring camera lenses, booster cores) and, with the art look,
    # Astra's (ear insides, red lines), whichever is brighter per texel. The material declares it the way a
    # working glowing material does (the user's example, 2026-12-10: the "Glowing Eyes - Contact Lenses" mod):
    # an EmissiveSettingsComponent on the material's root object and the glow texture in slot 7 of its texture
    # set. Only the layout is taken from that example; the numbers are the kitten's. Whether the kitten's
    # shader model (1LayerStandard; the example uses ColorEmissive) honours it is not yet seen in game.
    import json

    import numpy as np

    glow_png = baked / f"{base.STEM}_glow.png"
    if glow_png.is_file():
        glow = np.asarray(Image.open(glow_png).convert("RGB").resize(atlas_size, Image.LANCZOS), dtype=np.uint8)
        art_glow = baked / f"{base.STEM}_glow_art.png"
        if art_glow.is_file():
            glow = np.maximum(glow, np.asarray(Image.open(art_glow).convert("RGB").resize(atlas_size, Image.LANCZOS), dtype=np.uint8))
        with tempfile.TemporaryDirectory() as tmp:
            png = Path(tmp) / f"{base.STEM}_glow.png"
            Image.fromarray(glow).save(png)
            subprocess.run([str(texconv), "-y", "-nologo", "-f", "BC7_UNORM_SRGB", "-srgb", "-dx10", "-o", str(tex_dest), str(png)],
                           check=True, capture_output=True)
        # The glowing parts are their own piece (user, 2026-12-10: 'maybe have its eyes and other glowing parts
        # as split parts as another part instead'): every triangle of the body that is lit all over is copied,
        # raised a hair off the skin, into a second model with its own material, built like the example's
        # (shader model ColorEmissive, the glow map in slot 7). The body itself does not emit: under the glow
        # part its painted eyes and lenses stay as they are, so with the part taken off (sneaking) the kitten is
        # whole, only dark. The part needs an armour addon record on the lit skins to show at all (the brain
        # plugin's side); until then nothing glows.
        glow_dds = "Data\\" + str(base.TEX_REL / f"{base.STEM}_glow.dds")
        part = build_glow_part(stage, base, glow, glow_dds)
        lit = float((glow.max(axis=2) > 20).mean()) * 100.0
        print(f"glow         {'own + Astra' if art_glow.is_file() else 'own'} map, {lit:.1f}% of the atlas lit; "
              + (f"glow part {part['nif']}: {part['tris']} triangles, {part['verts']} vertices, material {part['mat']}"
                 if part.get("ok") else f"NO glow part: {part.get('why')}"))
    # Plating marks II-IV. `_robo_kitten.py mk` bakes the old marks' colour maps onto this body's
    # UVs; what a mark adds over mark I (its trims) is laid over this body's own colour, so the
    # eyes, lids, teeth and lenses painted after the bake stay as they are.
    import numpy as np

    # The installed kitten's look (fit with KITTEN_ART: Astra's colour, roughness and metal maps baked onto this
    # body; the sign is a baked metal map). Those maps are staged as painted: robokitten_assets.py darkens the
    # colour and lifts the roughness for an all-metal material, which this one no longer is. The material gets
    # the metal map in place of its constant, the way kitten_native_surface.py set up the installed one.
    import json

    metal_png = baked / f"{base.STEM}_metal.png"
    art_look = metal_png.is_file()
    if art_look:
        for kind, fmt, more in (("color", "BC7_UNORM_SRGB", ["-srgb"]), ("rough", "BC4_UNORM", []), ("metal", "BC4_UNORM", [])):
            with tempfile.TemporaryDirectory() as tmp:
                png = Path(tmp) / f"{base.STEM}_{kind}.png"
                img = Image.open(baked / png.name).convert("RGB" if kind == "color" else "L").resize(atlas_size, Image.LANCZOS)
                if kind == "rough":
                    # Astra's roughness file averages 0.75; the installed kitten's map averages 0.52 (read back
                    # from its texture), so the look the user knows is that much glossier. Same level here.
                    img = img.point(lambda v: int(v * 0.52 / 0.75 + 0.5))
                img.save(png)
                subprocess.run([str(texconv), "-y", "-nologo", "-f", fmt, *more, "-dx10", "-o", str(tex_dest), str(png)],
                               check=True, capture_output=True)
        mat_file = stage / base.MAT_REL
        mat = json.loads(mat_file.read_text(encoding="utf-8-sig"))
        metal_dds = "Data\\" + str(base.TEX_REL / f"{base.STEM}_metal.dds")
        slots = next(o["Components"] for o in mat["Objects"] if any(c["Type"] == "BSMaterial::MRTextureFile" for c in o["Components"]))
        # Metal is texture slot 4, not 2. kitten_native_surface.py put the metal map in slot 2 and I copied
        # that; but in the template slot 2 carries the opacity constant (white) and slot 4 the metal constant
        # (black), and the working example the user found has its roughness file in 3 and a grey constant in 4.
        # So the installed kitten's "metal map" sat in the opacity slot and its metal was a constant 0. Here the
        # map goes into slot 4 and replaces that constant; slot 2 keeps its opacity constant. Seen 2026-12-10;
        # the look in game changes with this (the plating becomes metallic for the first time).
        slots[:] = [c for c in slots if not (c["Index"] == 4 and c["Type"] in ("BSMaterial::MRTextureFile", "BSMaterial::TextureReplacement"))
                    and not (c["Index"] == 2 and c["Type"] == "BSMaterial::MRTextureFile")]
        if not any(c["Index"] == 2 and c["Type"] == "BSMaterial::TextureReplacement" for c in slots):
            slots.append({"Data": {"Enabled": "true"}, "Index": 2, "Type": "BSMaterial::TextureReplacement"})
        slots.append({"Data": {"FileName": metal_dds}, "Index": 4, "Type": "BSMaterial::MRTextureFile", "Version": 2})
        mat["Summary"]["Layer1"]["Textures"]["Metalness"].update(File=metal_dds, UseReplacement=False)
        mat_file.write_text(json.dumps(mat, indent="\t"), encoding="utf-8")
        print("look         Astra's colour, roughness and metal maps as painted; material uses the metal map")
    else:
        print("look         the detailed model's own colours, constant metal (fit with KITTEN_ART for the installed look)")

    mk_dir = baked / "mk"
    # as staged: darkened for the all-metal material, or as painted with the art look
    base_png = baked / f"{base.STEM}_color.png" if art_look else args.job / "input" / "textures" / f"{base.STEM}_color.png"
    first = mk_dir / f"{base.STEM}_color_MkI.png"
    marks = []
    if first.is_file() and base_png.is_file():
        import kitten_mk_assets as mk

        def load(path: Path):
            return np.asarray(Image.open(path).convert("RGB").resize(atlas_size, Image.LANCZOS), dtype=np.float32)

        own, one = load(base_png), load(first)
        real_data = sfpaths.DATA
        sfpaths.DATA = stage            # kitten_mk_assets reads the body and its material from "Data"
        try:
            for mark, _label in mk.MARKS:
                src = mk_dir / f"{base.STEM}_color_{mark}.png"
                if not src.is_file():
                    continue
                diff = load(src) - one
                changed = np.abs(diff).max(axis=2) > 8.0
                out = np.where(changed[..., None], np.clip(own + diff, 0, 255), own).astype(np.uint8)
                with tempfile.TemporaryDirectory() as tmp:
                    png = Path(tmp) / f"{base.STEM}_{mark}_color.png"
                    Image.fromarray(out).save(png)
                    subprocess.run([str(texconv), "-y", "-nologo", "-f", "BC7_UNORM_SRGB", "-srgb", "-dx10", "-o", str(tex_dest), str(png)],
                                   check=True, capture_output=True)
                mk.stage_material(mark)
                mk.stage_body(mark)
                marks.append(f"{mark} ({changed.mean() * 100:.1f}% of the atlas)")
        finally:
            sfpaths.DATA = real_data
    print(f"plating      {', '.join(marks) if marks else 'no baked marks (run _robo_kitten.py mk): Mk II-IV not staged'}")

    # Dark variants (user, 2026-12-10: 'glow should be disabled when robo kitten is trying to sneak'). A material's
    # glow is fixed, so each look gets a twin with the emissive block switched off and no glow texture, and a
    # body model that names it: <stem>[_Mk..]_Stealth. The brain swaps to them while the kitten sneaks (its side:
    # the same route as the plating skins, or a material swap); nothing uses them until it does.
    import zlib

    from material_links import Nif

    body_dir = stage / "Meshes" / "Actors" / base.ACTOR / "Mesh" / base.STEM
    dark = []
    for mat_file in sorted((stage / base.MAT_REL).parent.glob(f"{base.STEM}*.mat")):
        if mat_file.stem.endswith("_Stealth"):
            continue
        nif_file = body_dir / f"{mat_file.stem}.nif"
        if not nif_file.is_file():
            continue
        new_stem = f"{mat_file.stem}_Stealth"
        new_rel = base.MAT_REL.with_name(f"{new_stem}.mat")
        doc = json.loads(mat_file.read_text(encoding="utf-8-sig"))
        # Made even when the body material does not glow itself (the glow is a separate part now): the plugin's
        # stealth skins name these models (kitten_mk_assets.py --stealth-records), and a stealth skin is simply
        # the body without the glow part.
        ids = [o["ID"] for o in doc["Objects"] if str(o.get("ID", "")).startswith("res:")]
        key = ("Materials\\" + "\\".join(new_rel.parts[1:])).lower().encode()
        id_map = {old: f"res:{zlib.crc32(key + bytes([i])) & 0xFFFFFFFF:08X}:{old.split(':')[2]}:{old.split(':')[3]}"
                  for i, old in enumerate(ids)}          # own local ids per file, as kitten_mk_assets does

        def walk(node):
            if isinstance(node, dict):
                return {k: walk(v) for k, v in node.items()}
            if isinstance(node, list):
                return [walk(v) for v in node]
            if isinstance(node, str):
                if node in id_map:
                    return id_map[node]
                if node.startswith(mat_file.stem) and not node.lower().endswith(".dds"):
                    return node.replace(mat_file.stem, new_stem, 1)
            return node

        doc = walk(doc)
        doc["Filename"] = "MATERIALS\\" + "\\".join(new_rel.parts[1:])
        for comp in doc["Objects"][0]["Components"]:
            if comp["Type"] == "BSMaterial::EmissiveSettingsComponent":
                comp["Data"]["Enabled"] = "false"
        for obj in doc["Objects"]:
            obj["Components"] = [c for c in obj["Components"] if not (c["Type"] == "BSMaterial::MRTextureFile" and c["Index"] == 7)]
        (stage / new_rel).write_text(json.dumps(doc, indent="\t"), encoding="utf-8")
        data = nif_file.read_bytes()
        old = next((m for m in Nif(data).materials() if m.lower().endswith(f"{mat_file.stem.lower()}.mat")), None)
        if old is None:
            print(f"dark look    {nif_file.name} does not name {mat_file.name}: skipped")
            continue
        (body_dir / f"{new_stem}.nif").write_bytes(Nif(data).with_material(old, old[: -len(mat_file.name)] + f"{new_stem}.mat"))
        dark.append(new_stem)
    print(f"dark look    {len(dark)} no-glow twins for sneaking: {', '.join(dark) if dark else 'none (no glowing material)'}")

    # Do this after generation of the glow-only mesh, stealth twins, and geometry pruning.
    if (args.job / "gear").is_dir() or args.job.name in ("robo_kitten_v3b", "robo_kitten_v3o"):
        from kitten_gear_art import stage_gear
        stage_gear(args.job.resolve(), stage)

    files = [p for p in stage.rglob("*") if p.is_file()]
    print(f"staged       {len(files)} files, {sum(p.stat().st_size for p in files) / 1e6:.1f} MB -> {stage}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
