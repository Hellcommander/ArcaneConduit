"""Import the vanilla creature scaffold into a custom creature skeleton.nif, keeping the creature's own bones.

A vanilla creature skeleton.nif (QuadrupedC, checked 2026-12-07) holds no animation bones (those are in
skeleton.rig) - only the engine scaffold the actor is moved and hit with:

  * `COM` (under Root): a dynamic hit sphere (motion 2, filter 520, mass 10);
  * one keyframed capsule system (motion 0, filter 30) with three bodies:
      body 0 on `CharacterBumper`, body 1 on `AlwaysOnCharacterBumper`, body 2 on `CharacterController`;
  * a BSConnectPoint::Parents "CPA" on the rig root with `P-CCStabilityFront/Back/Left/Right`: the controller's
    footprint diamond.

Our creature exports had none of it (no Havok at all on nine of them; the Critter's two bodies on the kitten),
and an actor without a controller never moves (2026-12-07 pathing probes). This tool copies all of it from the
vanilla skeleton and fits it to the creature: everything vanilla places in rig-root space is mapped by

    p' = Rz(yaw) * s * (p - vanilla_centre) + creature_centre      (z: s * z)

with s = creature COM height / vanilla COM height, centre = COM's ground point, yaw = turn from vanilla's
forward (+Y) to the creature's (COM -> head). Capsule radii, end points and penetration scale by s; the sphere
radius by s and its mass by s^3. The body records are identity (the nodes place them), so nothing else moves.
The creature's own bones, rig and its COM / CharacterController / CharacterBumper nodes stay; only their scaffold
transforms (controller, bumper) are set, and missing scaffold nodes are added.

    python creature_scaffold.py --skeleton <bones-only skeleton.nif> --out <skeleton.nif> [--head Head]
    python creature_scaffold.py --batch            # the ArcaneConduit creatures, from their pre-collision exports
"""
from __future__ import annotations

import argparse
import math
import struct
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import creature_collision as cc  # noqa: E402
import nif_collision as nc  # noqa: E402

VANILLA = "meshes/actors/quadrupedc/characterassets/skeleton.nif"
ARCHIVES = ("Starfield - Meshes01.ba2", "Starfield - Meshes02.ba2")
SCAFFOLD = ("CharacterBumper", "AlwaysOnCharacterBumper", "CharacterController")  # capsule bodies 0, 1, 2


def vanilla_skeleton() -> nc.NifFile:
    for name in ARCHIVES:
        arc = nc.sfpaths.DATA / name
        if not arc.is_file():
            continue
        for n in nc.ba2.iter_names(arc, ("meshes/actors/quadrupedc/characterassets/",)):
            if n[1] == VANILLA:
                return nc.NifFile(nc.ba2.extract_one(arc, n[2], n[3], n[4]))
    raise nc.CollisionError(f"{VANILLA} not found in {ARCHIVES}")


def _names(nif: nc.NifFile) -> dict[str, int]:
    return {cc._node_name(nif, b): i for i, (t, b) in enumerate(nif.blocks) if t == "NiNode"}


def _local(nif: nc.NifFile, root: int) -> dict[str, np.ndarray]:
    """name -> position in the rig root's own space."""
    world = cc._world(nif)
    rname = cc._node_name(nif, nif.blocks[root][1])
    _i, rt, rr = world[rname]
    return {k: (t - rt) @ rr.T for k, (_i2, t, _r) in world.items()}


def _rz(yaw: float) -> np.ndarray:
    c, s = math.cos(yaw), math.sin(yaw)
    return np.array([[c, -s, 0.0], [s, c, 0.0], [0.0, 0.0, 1.0]])


def _items(tf: nc.Tagfile, name: str) -> list[int]:
    return [tf.data_start + off for ti, _f, off, _c in tf.items[1:] if tf.type_name(ti) == name]


def scale_capsules(blob: bytes, s: float) -> bytes:
    tf = nc.Tagfile(blob)
    out = bytearray(blob)
    for base in _items(tf, "hknpCapsuleShape"):
        r = struct.unpack_from("<f", out, base + 32)[0]
        struct.pack_into("<f", out, base + 32, r * s)
        pen = struct.unpack("<f", b"\0\0" + out[base + 56:base + 58])[0]
        out[base + 56:base + 58] = cc._half(pen * s)
    for ti, _f, off, cnt in tf.items[1:]:
        if tf.type_name(ti) == "hkFloat3":
            o = tf.data_start + off
            vals = struct.unpack_from(f"<{3 * cnt}f", out, o)
            struct.pack_into(f"<{3 * cnt}f", out, o, *(v * s for v in vals))
    return bytes(out)


def _connect_points(body: bytes, nif: nc.NifFile, src: nc.NifFile, mapf) -> bytearray:
    """Copy a BSConnectPoint::Parents block, mapping each point's translation."""
    out = bytearray(struct.pack("<I", nif.string(src.strings[struct.unpack_from("<I", body, 0)[0]])))
    count = struct.unpack_from("<I", body, 4)[0]
    out += struct.pack("<I", count)
    o = 8
    for _ in range(count):
        n = struct.unpack_from("<I", body, o)[0]
        parent = body[o:o + 4 + n]
        o += 4 + n
        n = struct.unpack_from("<I", body, o)[0]
        name = body[o:o + 4 + n]
        o += 4 + n
        quat = body[o:o + 16]
        t = np.array(struct.unpack_from("<3f", body, o + 16))
        scale = body[o + 28:o + 32]
        o += 32
        out += parent + name + quat + struct.pack("<3f", *mapf(t)) + scale
    if o != len(body):
        raise nc.CollisionError("BSConnectPoint::Parents layout not understood")
    return out


def _set_transform(nif: nc.NifFile, idx: int, t: np.ndarray, rot: np.ndarray) -> None:
    node = nc.Node.parse(nif.blocks[idx][1])
    m = bytearray(node.middle)
    struct.pack_into("<3f", m, 8, *t)
    struct.pack_into("<9f", m, 20, *rot.reshape(-1))
    node.middle = bytes(m)
    nif.blocks[idx] = ("NiNode", node.encode())


def build(skeleton: bytes, *, head: str = "Head", van: nc.NifFile | None = None) -> tuple[bytes, dict]:
    nif = nc.NifFile(skeleton)
    if any(t.startswith("bhk") or t.startswith("BSConnectPoint") for t, _ in nif.blocks):
        raise nc.CollisionError("skeleton already has Havok / connect-point blocks (use the bones-only export)")
    van = van or vanilla_skeleton()
    vroot, root = 0, 0
    vn, on = _names(van), _names(nif)
    for need in ("COM", "CharacterController", "CharacterBumper"):
        if need not in on:
            raise nc.CollisionError(f"skeleton has no {need} node")
    vl, ol = _local(van, vroot), _local(nif, root)
    if head and head not in ol:
        raise nc.CollisionError(f"skeleton has no {head} bone (pass --head, or an empty one for a rig facing +Y)")

    s = float(ol["COM"][2] / vl["COM"][2])
    # A LivingShark has a separate static, walkable shell. Its height is
    # not a locomotion scale. Leave other actor scaffolds unchanged.
    shark = any(k.casefold() in ("livingshark_mrrigroot", "livingdragon_mrrigroot", "livingwhale_mrrigroot", "livingleviathan_mrrigroot", "livingceratotitan_mrrigroot", "livinghornram_mrrigroot", "livinghornscythe_mrrigroot", "livingmanta_mrrigroot", "livingmantascout_mrrigroot", "livingmantaguardian_mrrigroot", "livingmantarift_mrrigroot") for k in on)
    visual_scale = s
    if shark:
        # Fit the largest capsule to the Shark's navigation envelope.
        # Only the three capsule shapes share this factor. Preserve their
        # relative sizes, penetration ratios and controller ground contact.
        template = next(bytes(b[4:]) for t,b in van.blocks
                        if t == "bhkPhysicsSystem" and b"hknpCapsuleShape" in b)
        radii = [struct.unpack_from("<f", template, off + 32)[0]
                 for off in _items(nc.Tagfile(template), "hknpCapsuleShape")]
        if not radii or not all(math.isfinite(r) and r > 0 for r in radii):
            raise nc.CollisionError("Invalid LivingShark capsule template")
        s = min(1.0, 0.22 / max(radii))
        # build_shark_creature.py bakes the facing (head on the actor's +Y). Deep bones such as Head/Tail_01 are
        # not read here: _local composes nested node rotations wrongly for this rig (2026-12-12, Head came out
        # 90 deg off while COM was right), so the scaffold keeps the vanilla +Y forward (yaw 0).
        head = ""
    yaw = 0.0
    if head:
        fwd = ol[head][:2] - ol["COM"][:2]
        yaw = math.atan2(fwd[1], fwd[0]) - math.pi / 2      # vanilla forward is +Y
        yaw = round(yaw / (math.pi / 2)) * (math.pi / 2)    # heads sit off-centre: snap to the rig's axis
    rz = _rz(yaw)
    vc = np.array([vl["COM"][0], vl["COM"][1], 0.0])
    oc = np.array([ol["COM"][0], ol["COM"][1], 0.0])
    if shark:
        # Put both bumpers and all four stability points in the same
        # donor-relative footprint as the origin-centred controller.
        oc = np.zeros(3)
    # Lengths along the ground follow the body's length, not its height: QuadrupedC is long for its height, so the
    # front bumper scaled by height alone landed ahead of the Thornquill Rat's head. Vanilla's front bumper stands
    # for the head end; the creature's head bone gives its own. Never longer than the height scale.
    sh = s
    if head and not shark:
        v_len = float(np.linalg.norm(vl["CharacterBumper"][:2] - vl["COM"][:2]))
        o_len = float(np.linalg.norm(ol[head][:2] - ol["COM"][:2]))
        if v_len > 0 and o_len > 0:
            sh = min(s, o_len / v_len)

    if shark:
        reach = max(float(np.linalg.norm(vl[k][:2] - vc[:2])) for k in SCAFFOLD[:2])
        if reach > 0:
            sh = min(sh, 0.30 / reach)

    def mapf(p: np.ndarray) -> np.ndarray:
        d = np.asarray(p) - vc
        return rz @ np.array([sh * d[0], sh * d[1], s * d[2]]) + oc

    # Scaffold nodes: same transform as vanilla, mapped. AlwaysOnCharacterBumper is added when absent.
    keep = nif.string("sgoKeep")
    rnode = nc.Node.parse(nif.blocks[root][1])
    for name in SCAFFOLD:
        vi = vn[name]
        vnode = nc.Node.parse(van.blocks[vi][1])
        vt = np.array(struct.unpack_from("<3f", vnode.middle, 8))
        vr = np.array(struct.unpack_from("<9f", vnode.middle, 20)).reshape(3, 3)
        if name not in on:
            ex = len(nif.blocks)
            nif.blocks.append(("NiStringExtraData", bytearray(struct.pack("<II", keep, keep))))
            new = nc.Node(struct.pack("<I", nif.string(name)), [ex], vnode.middle, -1, [])
            nif.blocks.append(("NiNode", new.encode()))
            on[name] = len(nif.blocks) - 1
            rnode.children.append(on[name])
        # The controller stays on the actor origin, as vanilla's: only its height scales.
        pos = np.array([0.0, 0.0, s * vt[2]]) if name == "CharacterController" else mapf(vt)
        _set_transform(nif, on[name], pos, vr @ rz.T)
    nif.blocks[root] = ("NiNode", rnode.encode())

    # Physics: the vanilla sphere on COM, the three-body capsule system on the scaffold nodes.
    systems = {}
    for i, (t, b) in enumerate(van.blocks):
        if t == "bhkPhysicsSystem":
            blob = bytes(b[4:])
            systems["sphere" if b"hknpSphereShape" in blob else "capsule"] = blob
    sph = systems["sphere"]
    tf = nc.Tagfile(sph)
    vr_s = struct.unpack_from("<f", sph, _items(tf, "hknpSphereShape")[0] + 32)[0]
    mass = 10.0 if shark else max(10.0 * s ** 3, 2.0)
    sphere_radius = 0.14 if shark else vr_s * s
    cc.attach(nif, on["COM"], cc.sphere_system(sph, sphere_radius, mass))
    cap = scale_capsules(systems["capsule"], s)
    sys_i = len(nif.blocks) + len(SCAFFOLD)
    for body, name in enumerate(SCAFFOLD):
        node = nc.Node.parse(nif.blocks[on[name]][1])
        node.collision = len(nif.blocks)
        nif.blocks.append(("bhkNPCollisionObject", bytearray(struct.pack("<iHii", on[name], 0x0080, sys_i, body))))
        nif.blocks[on[name]] = ("NiNode", node.encode())
    nif.blocks.append(("bhkPhysicsSystem", bytearray(struct.pack("<I", len(cap)) + cap)))

    # Footprint: the CPA connect points, on the rig root.
    cpa = next(b for t, b in van.blocks if t == "BSConnectPoint::Parents")
    rnode = nc.Node.parse(nif.blocks[root][1])
    rnode.extra.append(len(nif.blocks))
    nif.blocks.append(("BSConnectPoint::Parents", _connect_points(bytes(cpa), nif, van, mapf)))
    nif.blocks[root] = ("NiNode", rnode.encode())

    # BSX: vanilla's flags (havok, ragdoll-less creature) on top of ours.
    bsx = next((b for t, b in nif.blocks if t == "BSXFlags"), None)
    vbsx = next((b for t, b in van.blocks if t == "BSXFlags"), None)
    if bsx is not None and vbsx is not None:
        struct.pack_into("<I", bsx, 4, struct.unpack_from("<I", bsx, 4)[0] | struct.unpack_from("<I", vbsx, 4)[0])

    out = nif.encode()
    back = nc.NifFile(out)
    for t, b in back.blocks:
        if t == "bhkPhysicsSystem":
            nc.Tagfile(bytes(b[4:]))
    info = {"scale": round(s, 3), "ground_scale": round(sh, 3), "yaw_deg": round(math.degrees(yaw), 1), "sphere_r": round(sphere_radius, 3),
            "mass": round(mass, 2), "diamond_centre": [round(float(v), 3) for v in oc]}
    if shark:
        info.update(profile=next(n.split("_")[0] for n in on if n.lower().startswith("living") and n.lower().endswith("_mrrigroot")), visual_scale=round(visual_scale, 3),
                    max_capsule_radius=round(max(radii)*s, 4))
    return out, info


# Pre-collision (bones-only) exports: the loose files install_build replaced at 22:04 on 2026-12-07.
BATCH = ("ThornquillRat", "RatSwarm", "Burrowback", "Mycohydra", "BoneGarden", "FogWisp", "Hydromeycel",
         "Myconidra", "MagitechMech")
# Facing bone per rig ("" = the rig already faces +Y, or is radial).
HEADS = {"Mycohydra": "Head_Sensor", "Myconidra": "", "BoneGarden": "", "FogWisp": "", "Hydromeycel": "",
         "MagitechMech": ""}


def _bones_only(folder: str) -> Path | None:
    rel = Path("Data", "Meshes", "Actors", folder, "CharacterAssets", "skeleton.nif")
    for b in sorted((nc.sfpaths.GAME_ROOT / "Backup").glob("install-20261207-220[45]*")):
        for p in b.rglob("skeleton.nif"):
            if p.parent.parent.name.lower() == folder.lower():
                data = p.read_bytes()
                if b"bhkPhysicsSystem" not in data:
                    return p
    return None


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--skeleton", type=Path)
    ap.add_argument("--out", type=Path)
    ap.add_argument("--head", default="Head")
    ap.add_argument("--batch", action="store_true")
    args = ap.parse_args(argv)
    van = vanilla_skeleton()
    jobs: list[tuple[str, Path, Path, str]] = []
    if args.batch:
        for f in BATCH:
            src = _bones_only(f)
            if not src:
                print(f"{f}: no bones-only export found in Backup/install-20261207-2204*")
                continue
            jobs.append((f, src, nc.sfpaths.STAGE / "Meshes" / "Actors" / f / "CharacterAssets" / "skeleton.nif",
                         HEADS.get(f, "Head")))
    elif args.skeleton and args.out:
        jobs.append((args.skeleton.stem, args.skeleton, args.out, args.head))
    else:
        ap.error("--batch, or --skeleton and --out")
    bad = 0
    for name, src, out, head in jobs:
        try:
            data, info = build(src.read_bytes(), head=head, van=van)
        except Exception as e:  # noqa: BLE001
            print(f"{name}: {e}")
            bad += 1
            continue
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(data)
        print(f"{name}: {out} ({len(data)} bytes) {info}")
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main())
