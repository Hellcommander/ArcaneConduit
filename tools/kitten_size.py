"""Bake the Robo-Kitten's body size into its assets and set its actor scale to 1 (Claude, 2026-12-10).

Why. The NPC had height 2.8 on a body authored 0.34 m long. In game the engine multiplied the root travel of
the clips by 2.8 but drew a freshly placed kitten's body at 1.0 (bone world scale 1.0 in 340 probes; it took the
2.8 only after a 3D rebuild such as a plating change). Body and travel disagreed, so paws slid, and the kitten's
size depended on how it had been spawned. User (2026-12-10): make the mesh bigger and keep the actor at scale 1.

What this does, with S = kitten_gaits.WORLD_SCALE, on the gait-rebuilt bank kitten_gaits.py stages:
  * skeleton.rig        every bone position x S
  * skeleton.nif        every node translation x S, connect points x S, collision capsules and COM sphere x S
  * body NIFs           skin bone bounds and bind translations x S
  * the body .mesh      position scale and meshlet bounds x S (vertices are 16-bit, so nothing is lost)
  * every clip          bone translation keys x S (root travel included: a planted paw stays planted)
  * AnimationOffsets    records of the kitten's clips regenerated
  * the plugin          Arc_NPC_RoboKitten height 1.0 (movement speeds already set by kitten_gaits.py)
Stage: Build/RoboKitten-Size/Data.  --install copies it into the MO2 mod; the files it replaces are kept in
Build/RoboKitten-Gaits/before (first install only, so that folder is always the pre-gait, unscaled state).

    python ArcaneConduit/tools/kitten_size.py             rebuild gaits, bake, stage, report
    python ArcaneConduit/tools/kitten_size.py --install   ... and install (game closed)
"""
from __future__ import annotations

import argparse
import re
import shutil
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p / "sfpaths.py").is_file())
sys.path[:0] = [str(HERE), str(ROOT / "SFMAG" / "tools"), str(ROOT / "SFMAG" / "tools" / "blender"), str(ROOT)]

import numpy as np  # noqa: E402

import kitten_gaits as gaits  # noqa: E402

S = gaits.WORLD_SCALE
STAGE = ROOT / "Build" / "RoboKitten-Size"
BASE = gaits.BASE
NPC_EDID = "Arc_NPC_RoboKitten"
BS = chr(92)


# ------------------------------------------------------------------------------------------------ rig
def scale_rig(api, rig: Path) -> None:
    from _robo_kitten_walk import rig_frames, quaternion
    names, parents, local, world = rig_frames(api, rig)
    source = api._LoadSFBGSSkeletonRigFromFileC(str(rig), False)
    dest = api._CreateSkeletonRigC(api._GetSkeletonRigNameC(source))
    msg = api._CreateStringContainerC()
    api._SFBGSRigPackage_AddPackageToSkeletonRigC(dest, msg, True)
    for i, name in enumerate(names):
        q = quaternion(local[i][:3, :3])
        raw = name.encode()
        api._AddBoneToSkeletonRigC(dest, *q, *(local[i][:3, 3] * S), raw, parents[i], True, msg)
        old = api._GetSkeletonBoneC(source, i, False)
        new = api._GetSkeletonBoneC(dest, i, False)
        api._SetBoneTypeC(new, api._GetBoneTypeC(old))
        api._SetMirrorIndexC(new, api._GetMirrorIndexC(old))
        if api._GetBoneTypeAsStringC(old).lower() == b"twist":
            api._SetTwistBonePropertiesC(new, True, api._GetTwistBoneDriverIndexC(old, False),
                                         api._GetTwistBoneDriverWeightC(old, False), msg)
        key = api._SFBGSRigPackage_GetBoneKeyC(source, raw)
        if key != 255:
            assert api._SFBGSRigPackage_AddBoneNameToMapC(dest, key, raw, msg, False)
    api._SFBGSRigPackage_SetMannequinC(dest, bool(api._SFBGSRigPackage_IsMannequinC(source)))
    if api._SFBGSRigPackage_GetPrecisionTypeC(source):
        api._SFBGSRigPackage_SetPrecisionToCustomC(dest, api._SFBGSRigPackage_GetHighPrecisionValueC(source),
                                                    api._SFBGSRigPackage_GetLowPrecisionValueC(source))
    out = rig.with_suffix(".scaled.rig")
    if not api._SaveSkeletonRigToSFBGSFormatDirectC(dest, str(out), msg):
        raise ValueError("kitten rig export failed")
    after, links, _local, posed = rig_frames(api, out)
    assert after == names and links == parents
    for i in range(len(names)):
        assert np.allclose(posed[i][:3, 3], world[i][:3, 3] * S, atol=2e-5), names[i]
        assert np.allclose(posed[i][:3, :3], world[i][:3, :3], atol=1e-5), names[i]
    out.replace(rig)


# ------------------------------------------------------------------------------------------------ NIFs
def scale_skeleton(blob: bytes) -> tuple[bytes, dict]:
    import creature_collision as cc
    import creature_scaffold as cs
    import nif_collision as nc
    nif = nc.NifFile(blob)
    info = {"nodes": 0, "capsules": 0, "spheres": 0, "connect_points": 0}
    for i, (kind, body) in enumerate(list(nif.blocks)):
        if kind == "NiNode":
            node = nc.Node.parse(body)
            mid = bytearray(node.middle)
            struct.pack_into("<3f", mid, 8, *(v * S for v in struct.unpack_from("<3f", mid, 8)))
            node.middle = bytes(mid)
            nif.blocks[i] = (kind, node.encode())
            info["nodes"] += 1
        elif kind == "BSConnectPoint::Parents":
            nif.blocks[i] = (kind, cs._connect_points(bytes(body), nif, nif, lambda t: t * S))
            info["connect_points"] = struct.unpack_from("<I", body, 4)[0]
        elif kind == "bhkPhysicsSystem":
            phys = bytes(body[4:])
            if b"hknpSphereShape" in phys:
                tf = nc.Tagfile(phys)
                base, _ = cc._item(tf, "hknpSphereShape")
                radius = struct.unpack_from("<f", phys, base + 32)[0]
                bt = next(ti for ti, *_ in tf.items[1:]
                          if tf.type_name(ti) == "hknpPhysicsSystemData::bodyCinfoWithAttachment")
                at, _ = cc._item(tf, "hknpPhysicsSystemData::bodyCinfoWithAttachment")
                mass = struct.unpack_from("<f", phys, at + tf.field(bt, "mass").offset)[0]
                phys = cc.sphere_system(phys, radius * S, mass * S ** 3)
                info["spheres"] += 1
                info["sphere_radius"] = round(radius * S, 4)
            else:
                phys = cs.scale_capsules(phys, S)
                info["capsules"] += 1
            nc.Tagfile(phys)
            nif.blocks[i] = (kind, bytearray(struct.pack("<I", len(phys)) + phys))
    out = nif.encode()
    nc.NifFile(out)
    return out, info


def scale_body_nif(blob: bytes) -> tuple[bytes, int]:
    import nif_collision as nc
    nif = nc.NifFile(blob)
    bones = 0
    for kind, body in nif.blocks:
        if kind != "BSSkin::BoneData":
            continue
        count = struct.unpack_from("<I", body, 0)[0]
        assert len(body) == 4 + 68 * count, "BSSkin::BoneData layout not understood"
        for b in range(count):
            o = 4 + 68 * b
            struct.pack_into("<4f", body, o, *(v * S for v in struct.unpack_from("<4f", body, o)))            # bound
            struct.pack_into("<3f", body, o + 52, *(v * S for v in struct.unpack_from("<3f", body, o + 52)))  # bind
        bones += count
    assert bones, "no skin bone data in the body NIF"
    return nif.encode(), bones


def body_mesh_key(nif_blob: bytes) -> str:
    key = re.search(rb"[0-9a-f]{20}.[0-9a-f]{20}", nif_blob).group().decode()
    return "geometries/" + key.replace(BS, "/") + ".mesh"


def body_mesh_keys(nif_blob: bytes) -> list[str]:
    """Every mesh a model names, in order: LOD0 of each shape and its distance LODs (_robo_kitten_lods.py
    adds up to three per shape, 2026-12-12). body_mesh_key() is the first of these."""
    out = []
    for m in re.findall(rb"[0-9a-f]{20}\\[0-9a-f]{20}", nif_blob):
        key = "geometries/" + m.decode().replace(BS, "/") + ".mesh"
        if key not in out:
            out.append(key)
    return out


def scale_mesh(blob: bytes) -> tuple[bytes, dict]:
    """Starfield .mesh as export_skin.py writes it: positions are int16 x a scale float; meshlet bounds are floats."""
    out = bytearray(blob)
    indices = struct.unpack_from("<I", out, 4)[0]
    o = 8 + 2 * indices
    scale, per_vertex, verts = struct.unpack_from("<fII", out, o)
    struct.pack_into("<f", out, o, scale * S)
    o += 12 + 6 * verts
    for width in (4, 4, 4, 4, 4):                  # uv, uv2, colours, normals, tangents
        (n,) = struct.unpack_from("<I", out, o)
        o += 4 + width * n
    (n,) = struct.unpack_from("<I", out, o)        # weights: n = verts x per_vertex pairs of u16
    assert n == verts * per_vertex, "mesh weight stream not where expected"
    o += 4 + 4 * n
    (lods,) = struct.unpack_from("<I", out, o)
    assert lods == 0, "mesh has LOD index lists: not handled"
    o += 4
    (meshlets,) = struct.unpack_from("<I", out, o)
    o += 4 + 16 * meshlets
    (bounds,) = struct.unpack_from("<I", out, o)
    o += 4
    assert bounds == meshlets and o + 24 * bounds == len(out), "mesh tail not understood"
    vals = np.frombuffer(bytes(out[o:]), dtype="<f4") * np.float32(S)
    out[o:] = vals.astype("<f4").tobytes()
    return bytes(out), {"verts": verts, "meshlets": meshlets, "extent": round(scale * S, 4)}


# ------------------------------------------------------------------------------------------------ plugin
def patch_npc(buf: bytes) -> tuple[bytes, list[str]]:
    import patch_record
    one = struct.pack("<f", 1.0)

    def edit(sig, _fid, body):
        if sig != b"NPC_":
            return None
        subs = patch_record._subs(body)
        edid = next((body[s + 6:e].split(b"\0", 1)[0].decode("latin1") for tag, s, e in subs if tag == b"EDID"), "")
        if edid != NPC_EDID:
            return None
        out = bytearray(body)
        notes = []
        for tag, s, e in subs:
            if tag in (b"NAM6", b"NAM4") and e - s == 10:
                notes.append(f"{tag.decode()} {struct.unpack_from('<f', out, s + 6)[0]:.2f} -> 1.00")
                out[s + 6:e] = one
        return (bytes(out), notes) if notes else None

    new, changed = patch_record.rewrite(buf, edit)
    return new, [f"{edid}: {', '.join(notes)}" for edid, notes in changed]


# ------------------------------------------------------------------------------------------------ main
def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--install", action="store_true", help="copy the staged files into the MO2 mod (game closed)")
    args = ap.parse_args(argv)
    import ba2_pack as ba
    import kitten_quadc as qc
    import anim_offsets_gen as offsets

    print(f"== gaits (rig size), then body size x {S}")
    gaits.main([])
    arc_name = next(gaits.MOD.glob("*Main.ba2")).name
    files = dict(ba.read(gaits.STAGE / "Data" / arc_name))
    plugin = (gaits.STAGE / "Data" / gaits.PLUGIN).read_bytes()

    work = STAGE / "work"
    if work.exists():
        shutil.rmtree(work)
    tree = work / "tree"
    api = qc._api()
    changes: dict[str, bytes] = {}

    rig_key = BASE + "characterassets/skeleton.rig"
    old_rig = work / "old" / "skeleton.rig"
    old_rig.parent.mkdir(parents=True)
    old_rig.write_bytes(files[rig_key])
    new_rig = work / "skeleton.rig"
    new_rig.write_bytes(files[rig_key])
    scale_rig(api, new_rig)
    changes[rig_key] = new_rig.read_bytes()

    clips = [k for k in files if k.startswith(BASE + "animations/") and k.endswith(".af")]
    for key in clips:
        f = tree / key
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_bytes(files[key])
        if key[:-3] + ".afx" in files:
            f.with_suffix(".afx").write_bytes(files[key[:-3] + ".afx"])
        title, tracks, last = gaits.read_clip(api, old_rig, f)
        for _name, _index, channels in tracks:
            if "Translation" in channels:
                channels["Translation"] = [(fr, tuple(float(v) * S for v in val)) for fr, val in channels["Translation"]]
        gaits.write_clip(api, new_rig, f, title, tracks, last)
        changes[key] = f.read_bytes()
    print(f"clips scaled: {len(clips)}")

    sk_key = BASE + "characterassets/skeleton.nif"
    changes[sk_key], info = scale_skeleton(files[sk_key])
    print("skeleton:", info)
    mesh_keys = set()
    for key in [k for k in files if k.endswith(".nif") and "/mesh/" in k and k.startswith(BASE)]:
        mesh_keys.update(body_mesh_keys(files[key]))   # LOD0 and the distance LODs
        changes[key], bones = scale_body_nif(files[key])
        print(f"body nif {key.rsplit('/', 1)[-1]}: {bones} skin bones")
    for key in sorted(mesh_keys):
        changes[key], info = scale_mesh(files[key])
        print(f"mesh {key}: {info}")

    regenerated = 0
    for key, blob in files.items():
        if "/animationoffsets/" not in key or not Path(key).stem.isdigit():
            continue
        table = offsets.parse(blob)
        records, changed = [], False
        for rec in table["records"]:
            rel = "meshes/" + rec["path"].lower().replace(BS, "/") + ".af"
            if rel in changes:
                afx = tree / (rel[:-3] + ".afx")
                records.append(offsets.clip_record(new_rig, tree / rel,
                                                   afx.read_bytes().decode("utf-8") if afx.is_file() else "<root></root>",
                                                   rec["path"]))
                changed = True
                regenerated += 1
            else:
                records.append(rec["raw"])
        if changed:
            changes[key] = offsets.write(table["graph"], table["tags"], records)
    print(f"offset records regenerated: {regenerated}")

    plugin, notes = patch_npc(plugin)
    print("plugin:", "; ".join(notes) or "NPC height NOT PATCHED")
    assert notes

    # Checks on the result: a walk-cycle root travel and paw planting at the new size.
    from _robo_kitten_walk import rig_frames
    rig_data = rig_frames(api, new_rig)
    names, rest = rig_data[0], rig_data[3]
    head, com = rest[names.index("Head")][:3, 3], rest[names.index("COM")][:3, 3]
    print(f"rig: COM height {com[2]:.3f} m, head {head[1]:.3f} m ahead of the root")
    print(f"{'clip':14s} frames  travel   m/s   planted-paw step")
    for stem in ("walkforward", "jogforward", "runforward", "sprint"):
        clip = tree / (BASE + "animations/" + stem + ".af")
        last, keys, _rot = offsets.root_track(new_rig, clip)
        dist = keys[-1][1][1] - keys[0][1][1]
        print(f"{stem:14s} {last:4d}  {dist:7.3f}  {dist / (last / gaits.FPS):5.2f}   "
              f"{gaits.planted_error(api, new_rig, rig_data, clip) * 1000:5.1f} mm")

    files.update(changes)
    # Direct gait samples must not add root travel to the scripted position.
    if b"KittenMoveSwitch" in files.get("meshes/animtextdata/tables/graphs/robokitten_root.agx", b""):
        import kitten_steering
        kitten_steering.apply(files, work / "steering")
    data = STAGE / "Data"
    if data.exists():
        shutil.rmtree(data)
    out = data / arc_name
    out.parent.mkdir(parents=True)
    ba.write(list(files.items()), out)
    assert dict(ba.read(out)) == files
    (data / gaits.PLUGIN).write_bytes(plugin)
    for key in mesh_keys:                                  # the body mesh is also read loose
        p = data / key
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(files[key])
    print(f"staged in {data}")

    if args.install:
        mod, backup = gaits.MOD, gaits.STAGE / "before"

        def put(rel: str, blob: bytes) -> None:
            live, keep = mod / rel, backup / rel
            if live.exists() and not keep.exists():
                keep.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(live, keep)
            tmp = live.with_suffix(live.suffix + ".installing")
            tmp.write_bytes(blob)
            tmp.replace(live)

        put(arc_name, out.read_bytes())
        put(gaits.PLUGIN, plugin)
        loose = 0
        for key, blob in files.items():                    # refresh loose copies the mod already carries
            if (mod / key).is_file() and (mod / key).read_bytes() != blob:
                put(key, blob)
                loose += 1
        print(f"installed into {mod} (archive, plugin, {loose} loose copies; originals in {backup})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
