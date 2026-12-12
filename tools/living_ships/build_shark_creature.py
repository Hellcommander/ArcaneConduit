"""Living ships test 1: the Space Shark as a creature actor (Claude, 2026-12-12).

Run in Blender with the user profile (the Void SFG Bridge and sf_animation_io add-ons load), the blend's own
scripts off:
    blender -b --disable-autoexec art/living_ships/scSpaceShark/scSpaceShark.blend --python build_shark_creature.py --
        <game hull nif> <assets root> <out dir> <donor rig> <afx bank dir>

What it builds (nothing is installed), under <out dir>:
  LivingShark.blend                                         armature "LivingShark" + mesh "LivingShark_Body"
  Meshes/Actors/LivingShark/CharacterAssets/skeleton.rig    (NAM5)
  skeleton_bones.nif                                        bones-only skeleton (creature_scaffold.py adds Havok)
  Meshes/Actors/LivingShark/Mesh/LivingShark_Body/LivingShark_Body.nif  + geometries/   (skinned body)
  Meshes/Actors/LivingShark/Animations/*.af + .afx          the swimmer stems, filled from ChatGPT's actions
  report.json

How:
  * ChatGPT's rig weights the raw TRELLIS source (87k verts, too many for one .mesh); the game hull NIF is the
    decimated mesh (40,502 verts), so its weights are copied from the rigged source by nearest surface.
  * skeleton.rig needs "<X>_mrRigRoot" -> "Root" (both along -X, roll 0) -> COM, plus CharacterBumper and
    CharacterController (see _hydromeycel_rig.create_hydromeycel_armature). ChatGPT's bones are copied under that
    with their own head / tail / roll; the sockets (empties in the blend) become non-deform bones on Core_04 so
    they exist in the actor's 3D (CreatureMount seats, kitten perches, pod).
  * The body is lifted LIFT metres so its belly sits on the actor origin (the game puts the rig origin on the floor).
"""
import json
import shutil
import sys
from pathlib import Path

import bpy
from mathutils import Matrix, Vector

args = sys.argv[sys.argv.index("--") + 1:]
GAME_NIF, ASSETS, OUT, DONOR_RIG, AFX_SRC = (Path(a) for a in args[:5])
# The reported actor reverses the source Y axis on export. For a
# converter that preserves +Y, append --export-yaw 0 after the five paths.
export_yaw = int(args[args.index("--export-yaw")+1]) if "--export-yaw" in args else 180
if export_yaw not in (0, 180):
    raise ValueError("--export-yaw must be 0 or 180")
ACTOR = "LivingShark"
ARM = ACTOR
MESH = f"{ACTOR}_Body"
MAT = "Materials\\ArcaneConduit\\hull_scSpaceShark.mat"
LIFT = 5.5
SOCKET_PREFIX = ("Mount_", "Kitten_", "Link_", "Light_", "Sensor_")
NON_DEFORM = {f"{ACTOR}_mrRigRoot", "Root", "COM", "CharacterBumper", "CharacterController"}

GAME = next(p for p in Path(__file__).resolve().parents if (p / "sfpaths.py").is_file())
sys.path.insert(0, str(GAME / "SFMAG" / "tools" / "blender"))
sys.path.insert(0, str(GAME / "SFMAG" / "tools"))
from _bootstrap import bootstrap, enable_sf_animation_io  # noqa: E402
from _sgb_io import import_nif  # noqa: E402

report: dict = {}
OUT.mkdir(parents=True, exist_ok=True)
DEST = OUT / "Meshes" / "Actors" / ACTOR
(DEST / "CharacterAssets").mkdir(parents=True, exist_ok=True)
report["bootstrap"] = str(bootstrap(str(OUT), str(ASSETS)).get("addon"))


def objmode():
	if bpy.context.object and bpy.context.object.mode != "OBJECT":
		bpy.ops.object.mode_set(mode="OBJECT")


def activate(o):
	objmode()
	for x in bpy.context.view_layer.objects:
		x.select_set(False)
	o.select_set(True)
	bpy.context.view_layer.objects.active = o


# ---------------------------------------------------------------- source rig, rest pose
src = bpy.data.objects["geometry_0"]
old = bpy.data.objects["scSpaceShark"]
if old.animation_data:
	old.animation_data.action = None
for pb in old.pose.bones:
	pb.matrix_basis.identity()
bpy.context.view_layer.update()

activate(old)
bpy.ops.object.mode_set(mode="EDIT")
bones = [(b.name, b.head.copy(), b.tail.copy(), b.roll, b.parent.name if b.parent else None, b.use_deform)
         for b in old.data.edit_bones]
objmode()
sockets = [(o.name, o.matrix_world.translation.copy()) for o in bpy.data.objects
           if o.type == "EMPTY" and o.name.startswith(SOCKET_PREFIX)]
# A reversed source must not get a second half-turn. Preserve the local
# animation axes by transforming complete edit bones (including roll).
source_heads = {b[0]: b[1] for b in bones}
forward = source_heads["Head"] - source_heads["COM"]
if abs(forward.y) <= abs(forward.x):
    raise ValueError("Expected longitudinal Shark source along Y")
yaw = (export_yaw + (180 if forward.y < 0 else 0)) % 360
turn = Matrix.Diagonal((-1., -1., 1., 1.)) if yaw else Matrix.Identity(4)
report["facing"] = {"source_head_minus_com_y": forward.y, "baked_yaw": yaw, "export_yaw": export_yaw}
report["source"] = {"bones": len(bones), "sockets": [s for s, _ in sockets]}

# ---------------------------------------------------------------- game hull with the shark's weights
before = set(bpy.data.objects)
imp = import_nif(str(GAME_NIF.resolve()), str(ASSETS))
new_meshes = [o for o in bpy.data.objects if o not in before and o.type == "MESH"]
tgt = max(new_meshes, key=lambda o: len(o.data.vertices))
for o in [o for o in bpy.data.objects if o not in before and o is not tgt]:
	bpy.data.objects.remove(o, do_unlink=True)
for holder in (tgt, tgt.data):
	for k in [k for k in holder.keys() if k.startswith(("Import", "_VoidSFG", "_SGB"))]:
		del holder[k]
tgt.vertex_groups.clear()
for g in src.vertex_groups:
	tgt.vertex_groups.new(name=g.name)
dt = tgt.modifiers.new("wt", "DATA_TRANSFER")
dt.object = src
dt.use_vert_data = True
dt.data_types_verts = {"VGROUP_WEIGHTS"}
dt.vert_mapping = "POLYINTERP_NEAREST"
dt.layers_vgroup_select_src = "ALL"
dt.layers_vgroup_select_dst = "NAME"
activate(tgt)
bpy.ops.object.modifier_apply(modifier=dt.name)
bpy.ops.object.vertex_group_limit_total(group_select_mode="ALL", limit=4)
bpy.ops.object.vertex_group_normalize_all(group_select_mode="ALL", lock_active=False)
for g in list(tgt.vertex_groups):   # no weight on non-deform bones (Root / COM)
	if g.name in NON_DEFORM:
		tgt.vertex_groups.remove(g)
bpy.ops.object.vertex_group_normalize_all(group_select_mode="ALL", lock_active=False)
unweighted = sum(1 for v in tgt.data.vertices if not any(g.weight > 1e-5 for g in v.groups))
for m in list(tgt.modifiers):
	tgt.modifiers.remove(m)
# Transfer first in the shared source frame, then bake the same proper
# rotation as the armature. Do not rotate the required -X rig roots.
tgt.matrix_world = turn @ tgt.matrix_world
tgt.matrix_world.translation.z += LIFT
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
tgt.name = MESH
tgt.data.name = MESH
report["body"] = {"verts": len(tgt.data.vertices), "groups": len(tgt.vertex_groups), "unweighted": unweighted,
                  "import_ok": imp.get("ok")}

# ---------------------------------------------------------------- new armature
arm_data = bpy.data.armatures.new(ARM)
arm = bpy.data.objects.new(ARM, arm_data)
bpy.context.scene.collection.objects.link(arm)
activate(arm)
bpy.ops.object.mode_set(mode="EDIT")
eb = arm.data.edit_bones
lift = Vector((0.0, 0.0, LIFT))


def add(name, parent, head, tail, roll=0.0, deform=True):
	b = eb.new(name)
	b.head, b.tail, b.roll = head, tail, roll
	if (b.tail - b.head).length < 1e-4:
		b.tail = b.head + Vector((0.0, 0.05, 0.0))
	if parent:
		b.parent = eb[parent]
	b.use_deform = deform
	return b


origin = Vector((0.0, 0.0, 0.0))
add(f"{ACTOR}_mrRigRoot", None, origin, Vector((-0.08, 0.0, 0.0)), 0.0, False)
add("Root", f"{ACTOR}_mrRigRoot", origin, Vector((-0.08, 0.0, 0.0)), 0.0, False)
by_name = {b[0]: b for b in bones}
order = []                           # parents before children
pending = [b for b in bones if b[0] != "Root"]
while pending:
	nxt = []
	for b in pending:
		par = b[4]
		if par in (None, "Root") or par in [o[0] for o in order]:
			order.append(b)
		else:
			nxt.append(b)
	if len(nxt) == len(pending):
		order += nxt
		break
	pending = nxt
for name, head, tail, roll, par, deform in order:
	parent = "Root" if par in (None, "Root") else par
	bone = add(name, parent, head + lift, tail + lift, roll, deform and name not in NON_DEFORM)
	bone.transform(turn, scale=False, roll=True)
com = eb["COM"].head.copy()
add("CharacterBumper", f"{ACTOR}_mrRigRoot", Vector((com.x, com.y, 0.02)), Vector((com.x, com.y + 0.15, 0.02)), 0.0, False)
add("CharacterController", f"{ACTOR}_mrRigRoot", Vector((com.x, com.y, 0.0)), Vector((com.x, com.y, 0.12)), 0.0, False)
for name, pos in sockets:
	if name not in eb:
		socket = add(name, "Core_04", pos + lift, pos + lift + Vector((0.0, 0.3, 0.0)), 0.0, False)
		socket.transform(turn, scale=False, roll=True)
objmode()
report["armature"] = {"bones": len(arm.data.bones), "deform": sum(b.use_deform for b in arm.data.bones)}

# bind the body
mod = tgt.modifiers.new("Armature", "ARMATURE")
mod.object = arm
tgt.parent = arm
tgt.matrix_parent_inverse = arm.matrix_world.inverted()

# drop the source scene (actions stay in bpy.data)
for o in list(bpy.data.objects):
	if o not in (arm, tgt):
		bpy.data.objects.remove(o, do_unlink=True)
blend = OUT / f"{ACTOR}.blend"
bpy.ops.wm.save_as_mainfile(filepath=str(blend))
report["blend"] = str(blend)

# ---------------------------------------------------------------- skeleton.rig
io = enable_sf_animation_io()
from API import AnimConverter, AnimationIOWrappers  # type: ignore  # noqa: E402
from _creature_rig import stamp_starfield_rig_props, export_skeleton_nif, _addon  # noqa: E402

_orig_revert = AnimationIOWrappers.RevertRigCorrectBones


def _revert_all_roots(rig_bones, armature_obj, bones_, parent_world_mat=None):
	if parent_world_mat is None:
		roots = [b for b in rig_bones if not b.parent_name] or list(bones_ or [])
		for r in roots:
			_orig_revert(rig_bones, armature_obj, [r], None)
		return None
	return _orig_revert(rig_bones, armature_obj, bones_, parent_world_mat)


AnimationIOWrappers.RevertRigCorrectBones = _revert_all_roots
arm = bpy.data.objects[ARM]
activate(arm)
bpy.ops.object.mode_set(mode="EDIT")
donor = AnimConverter.ImportRig(str(DONOR_RIG))
report["stamp"] = stamp_starfield_rig_props(arm, donor)
out_rig = DEST / "CharacterAssets" / "skeleton.rig"
try:
	AnimConverter.ExportRig(arm, str(out_rig))
finally:
	AnimationIOWrappers.RevertRigCorrectBones = _orig_revert
	objmode()
report["rig"] = {"ok": out_rig.is_file(), "bytes": out_rig.stat().st_size if out_rig.is_file() else 0}

# ---------------------------------------------------------------- skeleton.nif (bones only) + skinned body
from _mesh_ops import set_material_path, prep_for_export  # noqa: E402

_NifIO, nif_armature = _addon()
bl: list = []
nif_armature.RegisterSkeleton(ACTOR.lower(), nif_armature.CreateArmatureDict(arm, bl), overwrite=True)
report["skeleton_nif"] = export_skeleton_nif(arm, OUT / "skeleton_bones.nif")
body = bpy.data.objects[MESH]
report["material"] = str(set_material_path(body, MAT))
prep_for_export(body)
activate(body)
out_nif = DEST / "Mesh" / MESH / f"{MESH}.nif"
out_nif.parent.mkdir(parents=True, exist_ok=True)
res = bpy.ops.export_scene.custom_nif(filepath=str(out_nif), max_border=0.0, export_sf_mesh_hash_result=True,
                                      use_internal_geom_data=False, WEIGHTS=True)
report["skin"] = {"result": list(res), "bytes": out_nif.stat().st_size if out_nif.is_file() else 0}
from bundle_fixup import fix_bundle  # noqa: E402

report["bundle_fixup"] = str(fix_bundle(OUT, move=False))[:300]
bpy.ops.wm.save_mainfile(filepath=str(blend))

# ---------------------------------------------------------------- clips: swimmer stems <- ChatGPT's actions
from _hydromeycel_anim import STEM_MOTION, _patch_load_from_blender, copy_afx_bank  # noqa: E402

PICK = {
	"idle": "idle_breathe", "ambush_idle": "idle_breathe", "ambush_enter": "idle_breathe", "ambush_exit": "idle_breathe",
	"flavor_a": "idle_breathe", "flavor_b": "idle_breathe", "flavor_c": "idle_breathe", "diversion": "idle_breathe",
	"crawl": "cruise_swim", "crawl_start": "cruise_swim", "crawl_stop": "cruise_swim",
	"run": "boost", "run_start": "boost", "run_stop": "cruise_swim",
	"turn_l": "turn_L", "turn_r": "turn_R", "tip_l90": "turn_L", "tip_r90": "turn_R",
	"depart_l90": "turn_L", "depart_r90": "turn_R", "lean_l": "turn_L", "lean_r": "turn_R",
	"pitch_up": "idle_breathe", "pitch_down": "idle_breathe",
	"attack_a": "hit_head", "attack_b": "hit_head", "attack_power": "hit_head", "spit": "hit_head",
	"stagger_f": "hit_head", "stagger_b": "hit_head", "stagger_l": "hit_head", "stagger_r": "hit_head",
	"death": "disabled", "getup": "idle_breathe",
}
anim_dir = DEST / "Animations"
anim_dir.mkdir(parents=True, exist_ok=True)
report["afx_copied"] = len(copy_afx_bank(AFX_SRC, anim_dir))
activate(arm)
bpy.ops.object.mode_set(mode="EDIT")
rig_back = AnimConverter.ImportRig(str(out_rig))
stamp_starfield_rig_props(arm, rig_back)
objmode()
_patch_load_from_blender()
clips = {"ok": [], "fail": []}
done: dict[str, Path] = {}
for stem, motion in STEM_MOTION.items():
	act_name = PICK.get(motion, "idle_breathe")
	out_af = anim_dir / f"{stem}.af"
	out_af.parent.mkdir(parents=True, exist_ok=True)
	if act_name in done:
		shutil.copy2(done[act_name], out_af)
		clips["ok"].append(stem)
		continue
	act = bpy.data.actions.get(act_name)
	if act is None:
		clips["fail"].append(f"{stem}: no action {act_name}")
		continue
	arm.animation_data_create()
	arm.animation_data.action = act
	try:
		if act.slots:
			arm.animation_data.action_slot = act.slots[0]
	except Exception:  # noqa: BLE001
		pass
	f0, f1 = int(act.frame_range[0]), int(act.frame_range[1])
	bpy.context.scene.render.fps = 30
	bpy.context.scene.frame_start = f0
	bpy.context.scene.frame_end = max(f0 + 1, f1)
	arm.sf_anim_props.is_anim = True
	arm.sf_anim_props.anim_name = Path(stem).name
	try:
		AnimConverter.ExportAnimation(str(out_af), arm, str(out_rig))
		done[act_name] = out_af
		clips["ok"].append(stem)
	except Exception as e:  # noqa: BLE001
		clips["fail"].append(f"{stem}: {e}")
report["clips"] = {"ok": len(clips["ok"]), "fail": clips["fail"][:10]}
(OUT / "report.json").write_text(json.dumps(report, indent=1, default=str))
print("REPORT " + json.dumps(report, default=str))
