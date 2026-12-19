"""Build the Arcane Conduit as ONE assembled weapon.

Default art comes from assets/ConduitOrrery. Edit the master GLBs directly.
Export stages the NIFs, geometry, finishes and Main archive. Check verifies
the staged files. Cut inspects the separate masters without modifying them.
Pass --legacy-art before the subcommand for the original workflow below.

Why this exists (measured 2026-12-05). The Conduit showed in game as loose
pieces for three reasons:

* Art. Every slot piece was generated on its own and normalised to its own
  origin, so nothing was sized or placed as part of a gun.
* Sockets. The exporter writes every CPA:* empty into BSConnectPoint::Parents.
  The C-* name of a part belongs in a BSConnectPoint::Children block (vanilla
  BigBang: receiver has Children C-Receiver, barrel has Children C-Barrel), and
  the spine's P-* points all sat at one position.
* Base model. A vanilla gun's WEAP model is a geometry-less dummy with one
  parent point (Weapons\\Bullpup\\BullpupDummyReceiver.nif, P-Receiver); the
  receiver part mod carries the receiver mesh. The Conduit's WEAP model was the
  spine mesh itself, the same file Arc_OMOD_Receiver uses.

Route chosen with the user (concept: assets/concept/conduit-mk1-side.png): one
whole gun is meshed locally (TRELLIS, job weap_conduit_mk1) and cut into the
slots, so the pieces fit each other by construction. Each piece is written
relative to its seat; the seat is the P-* point on its parent.

    python conduit_weapon.py cut      [--job weap_conduit_mk1]   # pieces + preview, writes nothing outside the job
    python conduit_weapon.py export                              # Blender export, sockets, stage to Build/Data
    python conduit_weapon.py textures                            # material + DDS from the same GLB, staged
    python conduit_weapon.py record --plan | --stage             # WEAP model + default template, in place
    python conduit_weapon.py check                               # read the staged NIFs back: sockets and sizes

Everything is staged (sfpaths.STAGE); install with tools/install_build.py, then
pack with anim_textdata.py --stage (models) and pack_textures.py --stage.

Rods and Focus part mods have no art of their own yet: the barrel piece carries
the rod ring and the lens, and those two models are empty socketed nodes, so
attaching one adds nothing on top of the barrel.
"""
from __future__ import annotations

import argparse
import json
import struct
import subprocess
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p / "sfpaths.py").is_file())
sys.path[:0] = [str(ROOT), str(HERE)]
import sfpaths  # noqa: E402
from nif_collision import IDENTITY_NODE, NifFile, Node, read_mesh  # noqa: E402

PLUGIN = "ArcaneConduit.esm"
WEAPON = "Arc_Weap_Conduit"
JOBS = sfpaths.SFMAG_TOOLS.parent / "dist" / "jobs"
DEFAULT_JOB = "weap_conduit_mk1"
MESH_REL = Path("Meshes") / "ArcaneConduit"
MATERIAL = "Materials\\ArcaneConduit\\weap_conduit.mat"
BASE_MODEL = "ArcaneConduit\\weap_conduit_base.nif"
VANILLA_DUMMY = "meshes/weapons/bullpup/bullpupdummyreceiver.nif"
VANILLA_MUZZLE = 0x000965DC          # mod_Bigbang_Muzzle_Standard, a leftover of the BigBang clone

NAMES = {"spine": "weap_conduit", "grip": "weap_conduit_grip", "cell": "weap_conduit_cell", "mag": "weap_conduit_mag",
         "weave": "weap_conduit_weave", "barrel": "weap_conduit_barrel", "rods": "weap_conduit_rods",
         "focus": "weap_conduit_focus"}
PARENT = {"spine": None, "grip": "spine", "cell": "spine", "mag": "spine", "weave": "spine", "barrel": "spine",
          "rods": "barrel", "focus": "barrel"}
EMPTY = ("rods", "focus")            # socket-only models (see module text)
COLOURS = {"spine": (200, 200, 210), "grip": (80, 170, 255), "cell": (90, 220, 140), "mag": (240, 190, 70),
           "weave": (220, 110, 230), "barrel": (250, 110, 90), "rods": (255, 255, 0), "focus": (0, 255, 255)}

# Where the gun is cut. u runs rear (0) to muzzle (1) along the length, v runs
# bottom (0) to top (1). A job's own layout.json overrides any of these.
LAYOUT = {
    "length": 0.88,          # metres, rear to lens
    "trigger_u": 0.175,      # this u sits at trigger_y: the right hand's place in the BigBang animations
    "trigger_y": 0.05,
    "bore_z": 0.06,          # height of the barrel axis above the WEAPON origin
    "flip_length": None,     # None = find the muzzle end (the wide round end); True/False forces it
    "flip_up": None,
    "grip_u": 0.215,         # rear of this: grip piece (grip, trigger guard, rear frame)
    "under_u0": 0.255,       # the block under the body: cell (rear half) and mag (front half)
    "under_mid": 0.395,
    "under_u1": 0.545,
    "under_v": 0.40,         # top of that block
    "rail_u0": 0.38,         # the lit strip on top of the body: weave piece
    "rail_v": 0.86,
    "barrel_u": 0.545,       # front of this: barrel piece (rod ring, chamber, vents, lens)
    "rods_u": 0.545,         # seats on the barrel for the rod ring and the lens
    "focus_u": 0.905,
}


# --------------------------------------------------------------------------- #
# The gun in game axes: +Y muzzle, +Z up, metres
# --------------------------------------------------------------------------- #

def job_dir(job: str) -> Path:
    return JOBS / job


SOURCES = {"prep": "prep/model_prep.glb", "raw": "input/model.glb"}


def job_glb(job: str, source: str | None = None) -> Path:
    """The whole-gun GLB. `source` picks one; by default the one the last cut used, else prep.

    2026-12-06: cut from "raw" (79k tris) instead of "prep" (55k): the reduced
    surface looked crumpled filling the screen in first person."""
    if source is None:
        cut = job_dir(job) / "pieces" / "cut.json"
        if cut.is_file():
            used = json.loads(cut.read_text(encoding="utf-8")).get("source", "")
            if used and (job_dir(job) / used).is_file():
                return job_dir(job) / used
    order = [SOURCES[source]] if source else list(SOURCES.values())
    for sub in order:
        if (job_dir(job) / sub).is_file():
            return job_dir(job) / sub
    raise SystemExit(f"no GLB {order} in {job_dir(job)} (run asset_pipeline.py generate / prep first)")


def layout_for(job: str) -> dict:
    lay = dict(LAYOUT)
    own = job_dir(job) / "layout.json"
    if own.is_file():
        lay.update(json.loads(own.read_text(encoding="utf-8")))
    return lay


class Gun:
    """The whole mesh, oriented and scaled, with (u, v) per vertex."""

    def __init__(self, glb: Path, lay: dict) -> None:
        import trimesh

        self.mesh = trimesh.load(glb, force="mesh", process=False)
        v = np.asarray(self.mesh.vertices, dtype=np.float64)
        ext = v.max(0) - v.min(0)
        along, side = int(np.argmax(ext)), int(np.argmin(ext))
        up = 3 - along - side
        p = np.stack([v[:, side], v[:, along], v[:, up]], axis=1)
        p -= (p.max(0) + p.min(0)) / 2
        length = ext[along]

        def band(lo: float, hi: float) -> np.ndarray:
            t = (p[:, 1] / length) + 0.5
            return p[(t >= lo) & (t <= hi)]

        # Muzzle end: the barrel is a wide drum, the grip end is a thin slab.
        flip = lay["flip_length"]
        if flip is None:
            front, rear = band(0.70, 0.95), band(0.03, 0.20)
            flip = bool(np.ptp(front[:, 0]) < np.ptp(rear[:, 0]))
        if flip:
            p[:, 1] *= -1
        # Up: grip and cell block hang below the barrel axis.
        flip_up = lay["flip_up"]
        if flip_up is None:
            drum = band(0.65, 0.80)
            flip_up = bool((drum[:, 2].max() + drum[:, 2].min()) / 2 < 0)
        if flip_up:
            p[:, 2] *= -1
        # No mirror: keep the mesh right-handed whatever the source axes were.
        src = np.zeros((3, 3))
        src[0, side], src[1, along], src[2, up] = 1, (-1 if flip else 1), (-1 if flip_up else 1)
        if np.linalg.det(src) < 0:
            p[:, 0] *= -1
        self.flips = {"length": bool(flip), "up": bool(flip_up), "mirror_fixed": bool(np.linalg.det(src) < 0)}

        p *= lay["length"] / length
        self.u = p[:, 1] / lay["length"] + 0.5
        zmin, zmax = p[:, 2].min(), p[:, 2].max()
        self.v = (p[:, 2] - zmin) / (zmax - zmin)
        drum = p[(self.u >= 0.65) & (self.u <= 0.80)]
        bore_x = (drum[:, 0].max() + drum[:, 0].min()) / 2
        bore_z = (drum[:, 2].max() + drum[:, 2].min()) / 2
        self.shift = np.array([-bore_x, lay["trigger_y"] - (lay["trigger_u"] - 0.5) * lay["length"], lay["bore_z"] - bore_z])
        self.points = p + self.shift
        self.lay = lay
        self.zmin, self.zmax = zmin + self.shift[2], zmax + self.shift[2]

    def y(self, u: float) -> float:
        return (u - 0.5) * self.lay["length"] + self.shift[1]

    def z(self, v: float) -> float:
        return self.zmin + v * (self.zmax - self.zmin)

    def assign(self) -> np.ndarray:
        """Piece name per triangle, by the triangle's centre. Whole triangles only: neighbours stay a perfect fit."""
        lay = self.lay
        faces = np.asarray(self.mesh.faces)
        u, v = self.u[faces].mean(1), self.v[faces].mean(1)
        out = np.full(len(faces), "spine", dtype=object)
        under = v < lay["under_v"]
        out[(u >= lay["rail_u0"]) & (v > lay["rail_v"])] = "weave"
        out[under & (u >= lay["under_u0"]) & (u < lay["under_mid"])] = "cell"
        out[under & (u >= lay["under_mid"])] = "mag"
        out[under & (u < lay["under_u0"])] = "grip"
        out[u < lay["grip_u"]] = "grip"
        out[u >= lay["barrel_u"]] = "barrel"
        return out

    def seats(self) -> dict[str, list[float]]:
        """Seat of each piece in the gun's frame (WEAPON origin), metres."""
        lay, bz = self.lay, self.lay["bore_z"]
        return {
            "spine": [0.0, 0.0, 0.0],
            "grip": [0.0, self.y(lay["grip_u"]), self.z(0.55)],
            "cell": [0.0, self.y((lay["under_u0"] + lay["under_mid"]) / 2), self.z(lay["under_v"])],
            "mag": [0.0, self.y((lay["under_mid"] + lay["under_u1"]) / 2), self.z(lay["under_v"])],
            "weave": [0.0, self.y(lay["rail_u0"]), self.z(lay["rail_v"])],
            "barrel": [0.0, self.y(lay["barrel_u"]), bz],
            "rods": [0.0, self.y(lay["rods_u"]), bz],
            "focus": [0.0, self.y(lay["focus_u"]), bz],
            "muzzle": [0.0, self.y(1.0) + 0.01, bz],
        }


def preview(gun: Gun, piece_of: np.ndarray, dest: Path) -> None:
    """Side and top view, triangles coloured by piece, seats marked."""
    from PIL import Image, ImageDraw

    faces = np.asarray(gun.mesh.faces)
    pts = gun.points
    scale, pad = 1500.0, 60
    y0, y1 = pts[:, 1].min(), pts[:, 1].max()
    z0, z1 = pts[:, 2].min(), pts[:, 2].max()
    x0, x1 = pts[:, 0].min(), pts[:, 0].max()
    w = int((y1 - y0) * scale) + 2 * pad
    h_side, h_top = int((z1 - z0) * scale) + 2 * pad, int((x1 - x0) * scale) + 2 * pad
    img = Image.new("RGB", (w, h_side + h_top), (30, 30, 34))
    draw = ImageDraw.Draw(img)

    def to_side(q):
        return (pad + (q[1] - y0) * scale, pad + (z1 - q[2]) * scale)

    def to_top(q):
        return (pad + (q[1] - y0) * scale, h_side + pad + (q[0] - x0) * scale)

    normals = np.cross(pts[faces[:, 1]] - pts[faces[:, 0]], pts[faces[:, 2]] - pts[faces[:, 0]])
    normals /= np.maximum(np.linalg.norm(normals, axis=1, keepdims=True), 1e-12)
    for view, axis, sign in ((to_side, 0, 1.0), (to_top, 2, 1.0)):
        depth = pts[faces][:, :, axis].mean(1) * sign
        for i in np.argsort(depth):
            shade = 0.35 + 0.65 * abs(normals[i, axis])
            c = tuple(int(k * shade) for k in COLOURS[piece_of[i]])
            draw.polygon([view(pts[j]) for j in faces[i]], fill=c)
    for name, seat in gun.seats().items():
        for view in (to_side, to_top):
            cx, cy = view(seat)
            draw.ellipse([cx - 5, cy - 5, cx + 5, cy + 5], outline=(255, 255, 255), width=2)
            draw.text((cx + 7, cy - 6), name, fill=(255, 255, 255))
    ox, oy = to_side((0, 0, 0))
    draw.line([ox - 12, oy, ox + 12, oy], fill=(255, 60, 60), width=2)
    draw.line([ox, oy - 12, ox, oy + 12], fill=(255, 60, 60), width=2)
    img.save(dest)


def cmd_cut(args) -> int:
    import trimesh

    lay = layout_for(args.job)
    glb = job_glb(args.job, args.source)
    gun = Gun(glb, lay)
    piece_of = gun.assign()
    seats = gun.seats()
    out = job_dir(args.job) / "pieces"
    out.mkdir(parents=True, exist_ok=True)
    faces = np.asarray(gun.mesh.faces)
    report = {"source": str(glb.relative_to(job_dir(args.job))), "layout": lay, "flips": gun.flips, "seats": seats,
              "size": [round(float(k), 4) for k in np.ptp(gun.points, axis=0)], "pieces": {}}
    for piece, name in NAMES.items():
        if piece in EMPTY:
            continue
        mask = piece_of == piece
        if not mask.any():
            raise SystemExit(f"cut leaves no triangles for {piece}: adjust layout.json")
        part = gun.mesh.submesh([np.nonzero(mask)[0]], append=True, repair=False)
        used = np.unique(faces[mask])
        local = gun.points[used] - np.array(seats[piece])
        # submesh keeps vertex order of first use per face; redo the mapping explicitly.
        index = -np.ones(len(gun.points), dtype=np.int64)
        index[used] = np.arange(len(used))
        part = trimesh.Trimesh(vertices=local, faces=index[faces[mask]], process=False)
        uv = getattr(gun.mesh.visual, "uv", None)
        if uv is not None:
            part.visual = trimesh.visual.TextureVisuals(uv=np.asarray(uv)[used], material=gun.mesh.visual.material)
        # Blender's glTF import turns (x, y, z) into (x, -z, y): write (X, Z, -Y) to land in game axes.
        g = np.asarray(part.vertices)
        part.vertices = np.stack([g[:, 0], g[:, 2], -g[:, 1]], axis=1)
        part.export(out / f"{name}.glb")
        report["pieces"][piece] = {"model": name, "tris": int(mask.sum()),
                                   "min": [round(float(k), 4) for k in local.min(0)],
                                   "max": [round(float(k), 4) for k in local.max(0)]}
        print(f"  {piece:7} {int(mask.sum()):6} tris  seat ({seats[piece][0]:+.3f}, {seats[piece][1]:+.3f}, {seats[piece][2]:+.3f})")
    (out / "cut.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
    preview(gun, piece_of, out / "cut_preview.png")
    print(f"gun {report['size'][1]:.3f} long, {report['size'][2]:.3f} high, {report['size'][0]:.3f} wide; flips {gun.flips}")
    print(f"wrote {out}\\cut.json and cut_preview.png")
    return 0


# --------------------------------------------------------------------------- #
# Sockets
# --------------------------------------------------------------------------- #

def _sized(text: str) -> bytes:
    raw = text.encode("latin1")
    return struct.pack("<I", len(raw)) + raw


def parents_block(nif: NifFile, points: dict[str, list[float]]) -> bytearray:
    body = bytearray(struct.pack("<II", nif.string("CPA"), len(points)))
    for name in sorted(points):
        x, y, z = points[name]
        body += _sized("") + _sized(name) + struct.pack("<4f3ff", 1.0, 0.0, 0.0, 0.0, x, y, z, 1.0)
    return body


def children_block(nif: NifFile, names: list[str]) -> bytearray:
    body = bytearray(struct.pack("<IBI", nif.string("CPT"), 0, len(names)))
    for name in names:
        body += _sized(name)
    return body


def set_sockets(nif: NifFile, child: str | None, points: dict[str, list[float]]) -> None:
    """Give the model exactly these connect points: Children [child], Parents {name: position}.

    No block is removed (indices stay valid): an existing block is rewritten in
    place, a block that is no longer wanted becomes the other kind or is left
    with no entries, and a missing one is appended and listed on the root node.
    """
    kinds = {"BSConnectPoint::Parents": parents_block(nif, points) if points else None,
             "BSConnectPoint::Children": children_block(nif, [child]) if child else None}
    have = {t: i for i, (t, _b) in enumerate(nif.blocks) if t in kinds}
    spare = [i for t, i in have.items() if kinds[t] is None]
    root = Node.parse(nif.blocks[0][1])
    for kind, body in kinds.items():
        if body is None:
            continue
        if kind in have:
            nif.blocks[have[kind]] = (kind, body)
        elif spare:
            nif.blocks[spare.pop()] = (kind, body)
        else:
            root.extra.append(len(nif.blocks))
            nif.blocks.append((kind, body))
    for i in spare:                                    # an unwanted block with nothing to turn into: empty it
        kind = nif.blocks[i][0]
        nif.blocks[i] = (kind, parents_block(nif, {}) if kind.endswith("Parents") else children_block(nif, []))
    nif.blocks[0] = (nif.blocks[0][0], root.encode())


def add_node(nif: NifFile, name: str, at: list[float]) -> None:
    """A named empty child of the root (the muzzle: vanilla receivers carry a ProjectileNode)."""
    idx = struct.pack("<I", nif.string(name))
    if any(t == "NiNode" and i and bytes(b[:4]) == idx for i, (t, b) in enumerate(nif.blocks)):
        return
    root = Node.parse(nif.blocks[0][1])
    keep = len(nif.blocks)
    nif.blocks.append(("NiStringExtraData", bytearray(struct.pack("<II", nif.string("sgoKeep"), nif.string("sgoKeep")))))
    old = next((bytes(b) for t, b in nif.blocks if t == "NiStringExtraData"
                and struct.unpack_from("<I", b, 0)[0] == nif.strings.index("sgoKeep")), None)
    if old:
        nif.blocks[keep] = ("NiStringExtraData", bytearray(old))
    middle = bytearray(IDENTITY_NODE[:60])
    struct.pack_into("<3f", middle, 8, *at)
    root.children.append(len(nif.blocks))
    nif.blocks.append(("NiNode", bytearray(idx + struct.pack("<Ii", 1, keep) + bytes(middle) + struct.pack("<iI", -1, 0))))
    nif.blocks[0] = (nif.blocks[0][0], root.encode())


def points_of(piece: str, seats: dict[str, list[float]]) -> dict[str, list[float]]:
    """P-* points a piece offers, relative to its own seat."""
    own = np.array(seats[piece])
    out = {f"P-{kid.capitalize()}": [round(float(k), 5) for k in np.array(seats[kid]) - own]
           for kid, parent in PARENT.items() if parent == piece}
    if piece == "barrel":
        out["P-ProjectileNode"] = [round(float(k), 5) for k in np.array(seats["muzzle"]) - own]
    return out


def vanilla_dummy() -> bytes:
    sys.path.insert(0, str(sfpaths.SFMAG_TOOLS))
    import ba2

    for arc in sorted(sfpaths.DATA.glob("Starfield - Meshes*.ba2")):
        for _i, name, off, packed, unpacked in ba2.iter_names(arc, ("bullpupdummyreceiver",)):
            if name.replace("\\", "/").lower() == VANILLA_DUMMY:
                return ba2.extract_one(arc, off, packed, unpacked)
    raise SystemExit(f"{VANILLA_DUMMY} not found in the vanilla mesh archives")


def socket_only(name: str, child: str | None, points: dict[str, list[float]]) -> bytes:
    """A geometry-less model: the vanilla dummy receiver's node (and its collision box) with our points."""
    nif = NifFile(vanilla_dummy())
    nif.strings[struct.unpack_from("<I", nif.blocks[0][1], 0)[0]] = name
    if child:
        # A part, not the weapon's base: it must not bring a second gun-sized collision box.
        root = Node.parse(nif.blocks[0][1])
        if [t for t, _b in nif.blocks[-2:]] != ["bhkNPCollisionObject", "bhkPhysicsSystem"]:
            raise SystemExit("vanilla dummy receiver is not laid out as expected (collision blocks last)")
        del nif.blocks[-2:]
        root.collision = -1
        nif.blocks[0] = (nif.blocks[0][0], root.encode())
    set_sockets(nif, child, points)
    return nif.encode()


def rename_root(nif: NifFile, name: str) -> None:
    """Only the spine is the WEAPON node; a part with a root of that name is a second attach token."""
    struct.pack_into("<I", nif.blocks[0][1], 0, nif.string(name))


# --------------------------------------------------------------------------- #
# Export and stage
# --------------------------------------------------------------------------- #

def mesh_paths(nif: NifFile, model_only: bool = False) -> list[str]:
    import re

    out = []
    for kind, body in nif.blocks:
        label = nif.strings[struct.unpack_from("<i", body, 0)[0]] if kind == "BSGeometry" else ""
        if kind == "BSGeometry" and not (model_only and label.lower().startswith("collision")):
            out += [f"geometries/{a.decode()}/{b.decode()}.mesh"
                    for a, b in re.findall(rb"([0-9a-f]{20})[^0-9a-f]([0-9a-f]{20})", bytes(body))]
    return out


def cmd_export(args) -> int:
    import shutil

    job = job_dir(args.job)
    cut = json.loads((job / "pieces" / "cut.json").read_text(encoding="utf-8"))
    seats = cut["seats"]
    export_root = job / "sgb_export"
    stage_meshes = sfpaths.STAGE / MESH_REL
    stage_meshes.mkdir(parents=True, exist_ok=True)
    for piece, name in NAMES.items():
        dest = stage_meshes / f"{name}.nif"
        child = f"C-{piece.capitalize()}"
        if piece in EMPTY:
            dest.write_bytes(socket_only(name, child, {}))
            print(f"  {name}.nif  socket only ({child})")
            continue
        out_nif = export_root / MESH_REL / f"{name}.nif"
        if not args.sockets_only:
            done = subprocess.run(
                [sys.executable, str(sfpaths.SFMAG_TOOLS / "blender_runner.py"), "export-conduit-weapon",
                 "--model", str(job / "pieces" / f"{name}.glb"), "--output", str(out_nif), "--piece", piece,
                 "--keep-transform", "--target-tris", "0", "--material", MATERIAL,
                 "--smooth-angle", str(args.smooth_angle), "--weld", str(args.weld)],
                capture_output=True, text=True, check=False)
            if done.returncode or not out_nif.is_file():
                print(done.stdout[-3000:], done.stderr[-2000:])
                raise SystemExit(f"Blender export failed for {piece}")
        nif = NifFile(out_nif.read_bytes())
        points = points_of(piece, seats)
        set_sockets(nif, child, points)
        if piece == "spine":
            add_node(nif, "ProjectileNode", seats["muzzle"])
        else:
            rename_root(nif, name)
        dest.write_bytes(nif.encode())
        copied = 0
        for rel in mesh_paths(nif):
            src = next((r / rel for r in (export_root, export_root / MESH_REL) if (r / rel).is_file()), None)
            if src is None:
                raise SystemExit(f"{name}: exported NIF names {rel} but the file is not in {export_root}")
            (sfpaths.STAGE / rel).parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(src, sfpaths.STAGE / rel)
            copied += 1
        print(f"  {name}.nif  {child}  {sorted(points) or '-'}  {copied} .mesh")
    base = stage_meshes / Path(BASE_MODEL).name
    base.write_bytes(socket_only("ConduitDummySpine", None, {"P-Spine": [0.0, 0.0, 0.0]}))
    print(f"  {base.name}  WEAP model: P-Spine")
    print(f"staged under {sfpaths.STAGE}\ninstall: python tools/install_build.py --only Meshes --only geometries --apply")
    return 0


def cmd_files(_args) -> int:
    """The staged files that are this weapon's, one per line, for install_build.py --only (staging is shared)."""
    rels = []
    for name in list(NAMES.values()) + [Path(BASE_MODEL).stem]:
        path = sfpaths.STAGE / MESH_REL / f"{name}.nif"
        if path.is_file():
            rels.append((MESH_REL / path.name).as_posix())
            rels += mesh_paths(NifFile(path.read_bytes()))
    rels.append("Materials/ArcaneConduit/weap_conduit.mat")
    rels += [f"Textures/ArcaneConduit/weap_conduit_{kind}.dds" for kind in ("color", "normal", "rough")]
    for rel in rels:
        print(rel if (sfpaths.STAGE / rel).is_file() else f"# not staged: {rel}")
    return 0


GLOW_RGB = (0.16, 0.45, 1.0)         # the concept's blue
GLOW_CLIP = 0.30                     # albedo above this glows; the graded metal stays far below it


def grade_to_concept(color_png: Path) -> None:
    """Grade the TRELLIS atlas to the Mk1 concept: near-black metal, every lit panel the concept's blue.

    In game the raw atlas (mid grey metal, cyan and stray green panels) read as pale grey (bot run
    conduit_look_20261205-021856). Lit panels are the saturated pixels; everything else is metal.
    """
    from PIL import Image

    rgb = np.asarray(Image.open(color_png).convert("RGB"), dtype=np.float64) / 255.0
    hi, lo = rgb.max(-1), rgb.min(-1)
    sat = np.where(hi > 1e-6, (hi - lo) / np.maximum(hi, 1e-6), 0.0)
    lit = np.clip((sat - 0.30) / 0.20, 0, 1) * np.clip((hi - 0.25) / 0.15, 0, 1)
    metal = rgb.mean(-1, keepdims=True) * 0.34 * np.array([0.92, 0.96, 1.08])
    glow = np.array(GLOW_RGB) * np.clip(0.75 + 0.35 * hi, 0, 1.05)[..., None]
    out = metal * (1 - lit[..., None]) + glow * lit[..., None]
    Image.fromarray((np.clip(out, 0, 1) * 255).astype("uint8"), "RGB").save(color_png)


def add_glow(mat: Path) -> bool:
    """Emissivity block (from a creature material of this mod that glows in game) so the blue panels emit."""
    donor = sfpaths.DATA / "Materials" / "Actors" / "Mycohydra" / "Mycohydra_Body.mat"
    if not donor.is_file():
        return False
    doc = json.loads(mat.read_bytes().decode("utf-8-sig"))
    block = next((c for o in json.loads(donor.read_bytes().decode("utf-8-sig"))["Objects"] for c in o.get("Components", [])
                  if c.get("Type") == "BSMaterial::LayeredEmissivityComponent"), None)
    root = next((o for o in doc["Objects"] if "ID" not in o), None)
    if block is None or root is None:
        return False
    root["Components"] = [c for c in root["Components"] if c.get("Type") != block["Type"]]
    block["Data"].update({"Enabled": "true", "AdaptiveEmittance": "true", "EmissiveClipThreshold": f"{GLOW_CLIP:.2f}",
                          "LuminousEmittance": "40"})
    tint = block["Data"]["FirstLayerTint"]["Data"]["Value"]["Data"]
    tint.update({k: f"{v:.2f}" for k, v in zip("xyz", GLOW_RGB)})
    root["Components"].append(block)
    mat.write_text(json.dumps(doc, indent="\t"), encoding="utf-8")
    return True


def cmd_textures(args) -> int:
    import material_links
    import weapon_assets
    from texture_pipeline import convert_pngs

    glb = job_glb(args.job)
    weapon_assets.derive_normal = material_links._derive_normal
    png_dir = job_dir(args.job) / "input" / "textures"
    maps = weapon_assets.extract_pbr(glb, png_dir, "weap_conduit")
    # The Sobel-from-albedo normal tilts every atlas island its own way (mirror foil, 2026-12-05): keep it flat.
    from PIL import Image
    Image.new("RGB", Image.open(maps["color"]).size, (128, 128, 255)).save(maps["normal"])
    grade_to_concept(maps["color"])
    weapon_assets.TEX_DEST.mkdir(parents=True, exist_ok=True)
    result = convert_pngs(png_dir, weapon_assets.TEX_DEST, resize=2048, strict=False)
    if not result.get("ok"):
        raise SystemExit(str(result))
    mat = weapon_assets.write_mat("weap_conduit")
    print("  glow block added" if add_glow(mat) else "  !! no glow block (donor material missing)")
    print(f"staged {mat} and {result.get('converted')} texture(s) in {weapon_assets.TEX_DEST}")
    return 0


def cmd_check(args) -> int:
    """Read the staged models back: connect points, and each piece's extent in the gun's frame."""
    cut = json.loads((job_dir(args.job) / "pieces" / "cut.json").read_text(encoding="utf-8"))
    lo, hi = np.full(3, np.inf), np.full(3, -np.inf)
    bad = 0
    for piece, name in list(NAMES.items()) + [("base", Path(BASE_MODEL).stem)]:
        path = sfpaths.STAGE / MESH_REL / f"{name}.nif"
        if not path.is_file():
            print(f"  !! {name}.nif not staged")
            bad += 1
            continue
        nif = NifFile(path.read_bytes())
        kids, pars = [], {}
        for kind, b in nif.blocks:
            if kind == "BSConnectPoint::Children":
                o = 9
                for _ in range(struct.unpack_from("<I", b, 5)[0]):
                    (n,) = struct.unpack_from("<I", b, o)
                    kids.append(bytes(b[o + 4:o + 4 + n]).decode())
                    o += 4 + n
            if kind == "BSConnectPoint::Parents":
                o = 8
                for _ in range(struct.unpack_from("<I", b, 4)[0]):
                    (n,) = struct.unpack_from("<I", b, o)
                    o += 4 + n
                    (n,) = struct.unpack_from("<I", b, o)
                    pname = bytes(b[o + 4:o + 4 + n]).decode()
                    o += 4 + n
                    pars[pname] = [round(k, 3) for k in struct.unpack_from("<3f", b, o + 16)]
                    o += 32
        note = ""
        if piece not in EMPTY and piece != "base":
            seat = np.array(cut["seats"][piece])
            for rel in mesh_paths(nif, model_only=True)[:1]:
                verts, _tris = read_mesh(sfpaths.STAGE / rel)
                lo, hi = np.minimum(lo, verts.min(0) + seat), np.maximum(hi, verts.max(0) + seat)
                want = np.array(cut["pieces"][piece]["max"]) - np.array(cut["pieces"][piece]["min"])
                got = np.ptp(verts, axis=0)
                ok = np.allclose(got, want, atol=0.004)
                bad += not ok
                note = f"size {got.round(3).tolist()}" + ("" if ok else f"  !! cut was {want.round(3).tolist()}")
        want_child = None if piece == "base" else f"C-{piece.capitalize()}"
        if (kids or [None])[0] != want_child:
            note += f"  !! Children {kids}"
            bad += 1
        print(f"  {name:22} children={kids} parents={pars} {note}")
    if np.isfinite(lo).all():
        print(f"assembled: {np.round(hi - lo, 3).tolist()} m (x, y, z), y {lo[1]:+.3f}..{hi[1]:+.3f}")
    print("OK" if not bad else f"{bad} problem(s)")
    return 1 if bad else 0


# --------------------------------------------------------------------------- #
# WEAP record: base model and default parts, patched in place
# --------------------------------------------------------------------------- #

def patch_weapon(body: bytes, cell_id: int, pr) -> tuple[bytes, list[str]]:
    notes: list[str] = []
    out = bytearray()
    for tag, s, e in pr._subs(body):
        data = bytes(body[s + 6:e])
        if tag in (b"MODL", b"MOD4") and data.rstrip(b"\0").decode("latin1").lower() != BASE_MODEL.lower():
            notes.append(f"{tag.decode()} {data.rstrip(bytes(1)).decode('latin1')} -> {BASE_MODEL}")
            data = BASE_MODEL.encode("latin1") + b"\0"
        elif tag == b"OBTS" and len(data) >= 18 and (len(data) - 18) % 7 == 0:
            count = struct.unpack_from("<I", data, 0)[0]
            if count * 7 == len(data) - 18:           # the default template: header + 7-byte includes
                ids = [struct.unpack_from("<I", data, 18 + 7 * i)[0] for i in range(count)]
                if cell_id not in ids and VANILLA_MUZZLE in ids:
                    # The BigBang muzzle has no socket on the Conduit; its place goes to the cell,
                    # which the default build lacked.
                    data = bytearray(data)
                    struct.pack_into("<I", data, 18 + 7 * ids.index(VANILLA_MUZZLE), cell_id)
                    data = bytes(data)
                    notes.append("default parts: mod_Bigbang_Muzzle_Standard -> Arc_OMOD_Cell")
        out += tag + struct.pack("<H", len(data)) + data
    return bytes(out), notes


def cmd_record(args) -> int:
    import patch_record as pr
    from index import load_index

    if not (args.plan or args.stage):
        raise SystemExit("pick --plan or --stage")
    staged, installed = sfpaths.STAGE / PLUGIN, sfpaths.DATA / PLUGIN
    # Another builder's pending plugin in staging already carries its own patch: build on it, not over it.
    src = staged if staged.is_file() and staged.read_bytes() != installed.read_bytes() else installed
    entries = load_index(src)
    cell = next((e.form_id for e in entries if e.sig == "OMOD" and e.edid == "Arc_OMOD_Cell"), None)
    weap = next((e.form_id for e in entries if e.sig == "WEAP" and e.edid == WEAPON), None)
    if cell is None or weap is None:
        raise SystemExit(f"{src}: {WEAPON} or Arc_OMOD_Cell not found")

    def edit(sig: bytes, fid: int, body: bytes):
        return patch_weapon(body, cell, pr) if sig == b"WEAP" and fid == weap else None

    buf = src.read_bytes()
    out, changed = pr.rewrite(buf, edit)
    print(f"source {src}")
    for edid, notes in changed:
        for n in notes:
            print(f"  {edid}: {n}")
    print(f"{len(changed)} record(s) change; {len(out) - len(buf):+d} bytes")
    if args.stage and changed:
        staged.parent.mkdir(parents=True, exist_ok=True)
        staged.write_bytes(out)
        from pforge_gate import finish
        finish(staged)
        print(f"staged {staged}\ninstall: python tools/install_build.py --only {PLUGIN} --allow-factory-esm --apply")
    return 0


# --------------------------------------------------------------------------- #
# Identity: stop presenting as a Big Bang (stage 1 of CONDUIT_WEAPON_TYPE.md)
# --------------------------------------------------------------------------- #

# Keywords the clone kept from the Big Bang that make it look, animate or count as one.
DROP_KEYWORDS = {
    0x0016ADB9: "AnimBigBang",                         # Big Bang clip folder; the grip's generic set plays instead
    0x001F70E5: "ma_BigBang",                          # lets Big Bang mods attach
    0x00237720: "UI_Icon_BigBang",
    0x00298ED2: "WeaponTypeDisplay_ParticleShotgun",
    0x00226454: "WeaponTypeShotgun",
    0x00077C2E: "ManufacturerCombaTech",
}
# Keep one skill family and match both the inventory and display racks.
SWAP_KEYWORDS = {0x000FAEC0: 0x00103805,  # DisplayObjectTypeToolAndHeavyWeapon
                 0x0027BAFE: 0x0004A0A3,  # WeaponTypeHeavyGun
                 0x0002459F: 0x000245A0}               # ReticleTypeShotgun -> ReticleTypeLaser
# Kept on purpose: AnimGripExtendedVertical (hands), s_40_Hand_Shotgun_Bigbang (sound switch for the
# Big Bang WAUD the weapon still uses), ma_Arc_Conduit, generic type/holster keywords.
DROP_COMPONENTS = {
    b"BGSQualityUpgrade_Component",                    # QUPA: Big Bang quality tiers
    b"BGSAnimationGraph_Component",                    # FXAmmoCounterIndex.agx: the Big Bang's ammo counter
    b"BGSEffectSequenceComponent",                     # WeapFX_AmmoCount_BigBang_Seq01
    b"ParticleSystem_Component",
}
DROP_TEMPLATE_MODS = {0x00298ED3: "mod_BigBang_ParticleWeapons"}   # MNAM ma_BigBang; cannot attach any more


def patch_identity(body: bytes, pr) -> tuple[bytes, list[str]]:
    notes: list[str] = []
    out = bytearray()
    skip_until_bfce = False
    first_obts = True
    for tag, s, e in pr._subs(body):
        data = bytes(body[s + 6:e])
        if skip_until_bfce:
            if tag == b"BFCE":
                skip_until_bfce = False
            continue
        if tag == b"BFCB" and data.rstrip(b"\0") in DROP_COMPONENTS:
            notes.append(f"component {data.rstrip(bytes(1)).decode()} removed")
            skip_until_bfce = True
            continue
        if tag == b"KWDA":
            ids = list(struct.unpack(f"<{len(data) // 4}I", data))
            kept = []
            for fid in ids:
                if fid in DROP_KEYWORDS:
                    notes.append(f"keyword {DROP_KEYWORDS[fid]} removed")
                elif fid in SWAP_KEYWORDS:
                    notes.append(f"keyword {fid:08X} -> {SWAP_KEYWORDS[fid]:08X}")
                    kept.append(SWAP_KEYWORDS[fid])
                else:
                    kept.append(fid)
            # Also repair a fresh clone without a particle keyword, or an older export.
            for required in (0x0004A0A3, 0x002811CF, 0x00103805):
                if required not in kept:
                    kept.append(required)
                    notes.append(f"added heavy keyword {required:08X}")
            kept = list(dict.fromkeys(kept))
            data = struct.pack(f"<{len(kept)}I", *kept)
            # KSIZ precedes KWDA; fix it in what was already written.
            ksiz = out.rfind(b"KSIZ")
            if ksiz >= 0:
                struct.pack_into("<I", out, ksiz + 6, len(kept))
        elif tag == b"OBTS" and first_obts and len(data) >= 18 and (len(data) - 18) % 7 == 0:
            first_obts = False
            count = struct.unpack_from("<I", data, 0)[0]
            if count * 7 == len(data) - 18:
                incs = [data[18 + 7 * i:25 + 7 * i] for i in range(count)]
                keep = [inc for inc in incs if struct.unpack_from("<I", inc, 0)[0] not in DROP_TEMPLATE_MODS]
                for inc in incs:
                    fid = struct.unpack_from("<I", inc, 0)[0]
                    if fid in DROP_TEMPLATE_MODS:
                        notes.append(f"default parts: {DROP_TEMPLATE_MODS[fid]} removed")
                data = struct.pack("<I", len(keep)) + data[4:18] + b"".join(keep)
        out += tag + struct.pack("<H", len(data)) + data
    if skip_until_bfce:
        raise SystemExit("unterminated BFCB component in the WEAP record; nothing written")
    return bytes(out), notes


def _patch_conduit(args, edit_weapon) -> int:
    import patch_record as pr
    from index import load_index

    if not (args.plan or args.stage):
        raise SystemExit("pick --plan or --stage")
    staged, installed = sfpaths.STAGE / PLUGIN, sfpaths.DATA / PLUGIN
    # Another builder's pending plugin in staging already carries its own patch: build on it, not over it.
    src = staged if staged.is_file() and staged.read_bytes() != installed.read_bytes() else installed
    entries = load_index(src)
    weap = next((e.form_id for e in entries if e.sig == "WEAP" and e.edid == WEAPON), None)
    if weap is None:
        raise SystemExit(f"{src}: {WEAPON} not found")

    def edit(sig: bytes, fid: int, body: bytes):
        return edit_weapon(body, pr) if sig == b"WEAP" and fid == weap else None

    buf = src.read_bytes()
    out, changed = pr.rewrite(buf, edit)
    print(f"source {src}")
    for edid, notes in changed:
        for n in notes:
            print(f"  {edid}: {n}")
    print(f"{len(changed)} record(s) change; {len(out) - len(buf):+d} bytes")
    if args.stage and changed:
        staged.parent.mkdir(parents=True, exist_ok=True)
        staged.write_bytes(out)
        from pforge_gate import finish
        finish(staged)
        print(f"staged {staged}\ninstall: python tools/install_build.py --only {PLUGIN} --allow-factory-esm --apply")
    return 0


def cmd_identity(args) -> int:
    return _patch_conduit(args, patch_identity)


# WAM2 (23 bytes): ammo u32, magazine capacity u32, ammo list, projectile, shell casing, count u8, ...
WAM2_CAPACITY_AT = 4


def cmd_noreload(args) -> int:
    """Magazine so large that every fuse cell the player owns loads at once: no reload between casts.

    Spell cost stays on essence and fuse cells (Essence::RebateEnergyCell); the trigger is still the
    cell drop (Triggers.cpp PollFire). A reload can only come when the whole stock is spent and
    refunded cells are waiting, or when the player presses reload after picking cells up.
    """
    def edit(body: bytes, pr) -> tuple[bytes, list[str]]:
        notes: list[str] = []
        out = bytearray()
        for tag, s, e in pr._subs(body):
            data = bytearray(body[s + 6:e])
            if tag == b"WAM2" and len(data) >= 8:
                old = struct.unpack_from("<I", data, WAM2_CAPACITY_AT)[0]
                if old != args.capacity:
                    struct.pack_into("<I", data, WAM2_CAPACITY_AT, args.capacity)
                    notes.append(f"magazine capacity {old} -> {args.capacity}")
            out += tag + struct.pack("<H", len(data)) + data
        return bytes(out), notes

    return _patch_conduit(args, edit)


GRIP_KEYWORDS = {"extendedvertical": 0x0001EC33,   # AnimGripExtendedVertical: two-hand rifle (AR99, MagSniper)
                 "heavy": 0x00016759}              # AnimGripHeavy: heavy weapons, held at the hip


def cmd_grip(args) -> int:
    """Swap the weapon's grip animation keyword (the first folder of its clip path).

    The Aster's long rear body sat over the first-person camera with the rifle grip (12-14); the
    user asked for it to handle like a spell-casting heavy weapon. Only existing vanilla keywords.
    """
    new = GRIP_KEYWORDS[args.to]

    def edit(body: bytes, pr) -> tuple[bytes, list[str]]:
        notes: list[str] = []
        out = bytearray()
        for tag, s, e in pr._subs(body):
            data = body[s + 6:e]
            if tag == b"KWDA":
                ids = list(struct.unpack(f"<{len(data) // 4}I", data))
                old = [i for i in ids if i in GRIP_KEYWORDS.values() and i != new]
                if old:
                    ids = [new if i in old else i for i in ids]
                    ids = list(dict.fromkeys(ids))
                    notes.append(f"grip keyword {old[0]:08X} -> {new:08X} ({args.to})")
                    data = struct.pack(f"<{len(ids)}I", *ids)
                    ksiz = out.rfind(b"KSIZ")
                    if ksiz >= 0:
                        struct.pack_into("<I", out, ksiz + 6, len(ids))
            out += tag + struct.pack("<H", len(data)) + data
        return bytes(out), notes

    return _patch_conduit(args, edit)


ARCHETYPE_ID = 0xFE000800
ARCHETYPE_KEYWORD = "AnimArcConduit"   # folder gun\\gripheavy\\arcconduit (conduit_grip_archetype.py)


def cmd_archetype(args) -> int:
    """Give the Conduit its own animation archetype keyword next to AnimGripHeavy (user 12-14: "give it its own
    unique grip setting"). The KYWD is new in ArcaneConduit.esm and keeps the vanilla anim-keyword shape (CNAM
    white, TNAM 0); the game resolves it by EditorID from our GeneratedSubgraphData rows."""
    from plugin_doc import PluginDocument
    from sfform import kywd

    if not (args.plan or args.stage):
        raise SystemExit("pick --plan or --stage")
    staged, installed = sfpaths.STAGE / PLUGIN, sfpaths.DATA / PLUGIN
    src = staged if staged.is_file() and staged.read_bytes() != installed.read_bytes() else installed
    doc = PluginDocument.load(src)
    live = doc.by_edid()
    if ARCHETYPE_KEYWORD in live:
        fid = live[ARCHETYPE_KEYWORD].form_id
        print(f"{ARCHETYPE_KEYWORD} already in {src.name}: {fid:08X}")
    else:
        # A gap below the test range's reserved block (A80-FFF); the allocator would hand out FD0 inside it.
        # Claimed on the agent hub (formid block FE000800) 2026-12-14.
        if ARCHETYPE_ID & 0xFFF in doc.object_ids():
            raise SystemExit(f"{ARCHETYPE_ID:08X} is taken in {src.name}")
        print(f"{ARCHETYPE_KEYWORD}: new KYWD {ARCHETYPE_ID:08X} in {src.name}")
        if args.plan:
            return 0
        rec = kywd(ARCHETYPE_KEYWORD, ARCHETYPE_ID,
                   notes="Arcane Conduit animation archetype: gun\\gripheavy\\arcconduit (conduit_grip_archetype.py).")
        doc.inject_records([rec])
        doc.sync_hedr()
        staged.parent.mkdir(parents=True, exist_ok=True)
        doc.save(staged)
        fid = PluginDocument.load(staged).by_edid()[ARCHETYPE_KEYWORD].form_id
        print(f"  added {ARCHETYPE_KEYWORD} {fid:08X} to {staged}")

    def edit(body: bytes, pr) -> tuple[bytes, list[str]]:
        notes: list[str] = []
        out = bytearray()
        for tag, s, e in pr._subs(body):
            data = body[s + 6:e]
            if tag == b"KWDA":
                ids = list(struct.unpack(f"<{len(data) // 4}I", data))
                if fid not in ids:
                    ids.append(fid)
                    notes.append(f"+ keyword {ARCHETYPE_KEYWORD} {fid:08X}")
                    data = struct.pack(f"<{len(ids)}I", *ids)
                    ksiz = out.rfind(b"KSIZ")
                    if ksiz >= 0:
                        struct.pack_into("<I", out, ksiz + 6, len(ids))
            out += tag + struct.pack("<H", len(data)) + data
        return bytes(out), notes

    return _patch_conduit(args, edit)


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--job", default=DEFAULT_JOB, help=f"SFMAG job holding the whole-gun GLB (default {DEFAULT_JOB})")
    sub = ap.add_subparsers(dest="command", required=True)
    p = sub.add_parser("cut")
    p.add_argument("--source", choices=sorted(SOURCES), default="raw",
                   help="whole-gun GLB to cut: raw TRELLIS mesh (default) or the reduced prep copy")
    p = sub.add_parser("export")
    p.add_argument("--sockets-only", action="store_true", help="reuse the last Blender export, redo sockets and staging")
    p.add_argument("--smooth-angle", type=float, default=75.0,
                   help="shading crease angle in degrees (generated meshes need a wide one; 25 = old hard-surface)")
    p.add_argument("--weld", type=float, default=0.0005, help="weld vertices closer than this (metres) before shading")
    sub.add_parser("textures")
    sub.add_parser("check")
    sub.add_parser("files")
    p = sub.add_parser("record")
    p.add_argument("--plan", action="store_true")
    p.add_argument("--stage", action="store_true")
    p = sub.add_parser("identity", help="drop the Big Bang keywords/components (CONDUIT_WEAPON_TYPE.md stage 1)")
    p.add_argument("--plan", action="store_true")
    p.add_argument("--stage", action="store_true")
    p = sub.add_parser("noreload", help="huge magazine, no reload between casts (CONDUIT_WEAPON_TYPE.md stage 2)")
    p.add_argument("--capacity", type=int, default=999)
    p.add_argument("--plan", action="store_true")
    p.add_argument("--stage", action="store_true")
    p = sub.add_parser("grip", help="swap the grip animation keyword (heavy = hip-held heavy weapon)")
    p.add_argument("--to", choices=sorted(GRIP_KEYWORDS), default="heavy")
    p.add_argument("--plan", action="store_true")
    p.add_argument("--stage", action="store_true")
    p = sub.add_parser("archetype", help="add the Conduit's own animation archetype keyword (AnimArcConduit)")
    p.add_argument("--plan", action="store_true")
    p.add_argument("--stage", action="store_true")
    ap.add_argument("--legacy-art", action="store_true", help="use the original cut-up TRELLIS artwork")
    args = ap.parse_args(argv)
    if (args.job == DEFAULT_JOB and not args.legacy_art and
            args.command in ("cut", "export", "textures", "files", "check")):
        import conduit_orrery
        return conduit_orrery.stage(args.command)
    return {"cut": cmd_cut, "export": cmd_export, "textures": cmd_textures, "check": cmd_check,
            "files": cmd_files, "record": cmd_record, "identity": cmd_identity,
            "noreload": cmd_noreload, "grip": cmd_grip, "archetype": cmd_archetype}[args.command](args)


if __name__ == "__main__":
    raise SystemExit(main())
