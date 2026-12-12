"""Living ships Step 0, stage B: export the rigged Space Shark hull as a skinned NIF (test only).

Run in Blender (the user profile, so the Void SFG Bridge add-on loads; the blend's own scripts stay off):
    blender -b --disable-autoexec <art/living_ships/scSpaceShark/scSpaceShark.blend>
            --python export_skin_test.py -- <game hull nif> <assets root of that nif> <out dir>

The rig in the blend weights the raw TRELLIS source (87k verts, too many for one .mesh). The game draws the
decimated hull from reexport_hulls.py, so this imports that game hull NIF, copies the shark's weights onto
it by nearest surface (the source and game hulls share the same frame), binds it to the shark armature and
exports <out dir>/hull_scSpaceShark.nif + hashed .mesh files under <out dir>/geometries.
Nothing is installed; collision is added afterwards by nif_collision.py like every other hull.
"""
import json
import sys
from pathlib import Path

import bpy

args = sys.argv[sys.argv.index("--") + 1:]
game_nif, assets, out = Path(args[0]), Path(args[1]), Path(args[2])
out.mkdir(parents=True, exist_ok=True)
sys.path.insert(0, str(next(p for p in Path(__file__).resolve().parents if (p / "sfpaths.py").is_file()) / "SFMAG/tools/blender"))
from _bootstrap import bootstrap  # noqa: E402
from _sgb_io import import_nif  # noqa: E402

report = {"bootstrap": str(bootstrap(str(out), str(assets)).get("addon"))}
src = bpy.data.objects["geometry_0"]
arm = bpy.data.objects["scSpaceShark"]
if arm.animation_data:
	arm.animation_data.action = None
for pb in arm.pose.bones:
	pb.matrix_basis.identity()
bpy.context.view_layer.update()

before = set(bpy.data.objects)
res = import_nif(str(game_nif.resolve()), str(assets))
new_meshes = [o for o in bpy.data.objects if o not in before and o.type == "MESH"]
report["import"] = {"ok": res.get("ok"), "meshes": [(o.name, len(o.data.vertices)) for o in new_meshes]}
# the visible hull = the biggest imported mesh (collision shapes are not imported as meshes, but be safe)
tgt = max(new_meshes, key=lambda o: len(o.data.vertices))
for o in [o for o in bpy.data.objects if o not in before and o is not tgt]:
	bpy.data.objects.remove(o, do_unlink=True)
bpy.context.view_layer.update()
mw = tgt.matrix_world
pts = [mw @ v.co for v in tgt.data.vertices]
report["target"] = {"name": tgt.name, "verts": len(tgt.data.vertices),
	"bbox_min": [round(min(p[i] for p in pts), 3) for i in range(3)],
	"bbox_max": [round(max(p[i] for p in pts), 3) for i in range(3)],
	"material": [m.name for m in tgt.data.materials if m], "matrix_world_identity": mw == mw.Identity(4)}

# weights: nearest-surface interpolated copy from the rigged source hull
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
bpy.context.view_layer.objects.active = tgt
for o in bpy.data.objects:
	o.select_set(False)
tgt.select_set(True)
bpy.ops.object.modifier_apply(modifier=dt.name)
bpy.ops.object.vertex_group_limit_total(group_select_mode="ALL", limit=4)
bpy.ops.object.vertex_group_normalize_all(group_select_mode="ALL", lock_active=False)
unweighted = sum(1 for v in tgt.data.vertices if not any(g.weight > 1e-5 for g in v.groups))
report["weights"] = {"groups": len(tgt.vertex_groups), "unweighted": unweighted}

# bind to the shark armature
for m in [m for m in tgt.modifiers if m.type == "ARMATURE"]:
	tgt.modifiers.remove(m)
am = tgt.modifiers.new("Armature", "ARMATURE")
am.object = arm
tgt.parent = arm
tgt.matrix_parent_inverse = arm.matrix_world.inverted()
tgt.name = "geometry_0_game"
# forget the donor NIF: otherwise the bridge tries a byte-preserving donor edit (its collision blocks) and
# refuses because the skin adds blocks. Collision is rebuilt by nif_collision.py afterwards.
for holder in (tgt, tgt.data):
	for k in [k for k in holder.keys() if k.startswith(("Import", "_VoidSFG", "_SGB", "Source", "source"))]:
		report.setdefault("dropped_props", []).append(k)
		del holder[k]
for m in tgt.data.materials:
	if m is not None and not m.get("Starfield_Material_Path"):
		m["Starfield_Material_Path"] = "Materials\\ArcaneConduit\\hull_scSpaceShark.mat"

# A static has no actor skeleton to bind the skin to, so the model carries its own bone nodes: one empty per
# bone, FLAT under the root (world = local, no doubt about how nested node matrices are written), posed with
# the same bone-axis correction the exporter uses for the skin bind, so rest pose = bind pose.
import importlib  # noqa: E402

nif_armature = importlib.import_module(report["bootstrap"] + ".nif_armature")
root = bpy.data.objects.new("hull_scSpaceShark", None)
bpy.context.scene.collection.objects.link(root)
for b in arm.data.bones:
	e = bpy.data.objects.new(b.name, None)
	bpy.context.scene.collection.objects.link(e)
	e.parent = root
	e.matrix_world = arm.matrix_world @ nif_armature.BoneAxisCorrectionRevert(b.matrix_local)
	report.setdefault("bone_nodes", 0)
	report["bone_nodes"] += 1
	if e.name != b.name:
		report.setdefault("renamed", []).append((b.name, e.name))
keep = tgt.matrix_world.copy()
tgt.parent = root
tgt.matrix_world = keep
bpy.context.view_layer.update()

for o in bpy.data.objects:
	o.select_set(False)
root.select_set(True)
tgt.select_set(True)
bpy.context.view_layer.objects.active = root
try:
	res = bpy.ops.export_scene.custom_nif(
		filepath=str(out / "hull_scSpaceShark.nif"),
		max_border=0,
		export_sf_mesh_hash_result=True,
		use_internal_geom_data=False,
		WEIGHTS=True,
		export_morph=False,
	)
	report["export"] = list(res)
except RuntimeError as e:
	report["export"] = ["ERROR", str(e)[:600]]
print("REPORT " + json.dumps(report))
