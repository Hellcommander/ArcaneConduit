"""Background Blender QA. No writes to game data or the user's scene."""
import bpy, json, numpy as np
from pathlib import Path
from mathutils import Vector
out=Path(__file__).resolve().parent/'output'
pilot=out/'livingships_task1'
clips=out/'livingships_task2'
info=json.loads((pilot/'scSpaceShark.skeleton.json').read_text())
bpy.ops.wm.read_homefile(use_empty=True)
bpy.ops.import_scene.gltf(filepath=str(clips/'scSpaceShark_clips.glb'),bone_heuristic='BLENDER')
arm=next(o for o in bpy.context.scene.objects if o.type=='ARMATURE')
mesh=next(o for o in bpy.context.scene.objects if o.type=='MESH')
print('ARM',arm.name,len(arm.data.bones),len(mesh.data.vertices))
print('ACTIONS',[(a.name,[s.identifier for s in a.slots]) for a in bpy.data.actions])
print('TRACKS',[t.name for t in arm.animation_data.nla_tracks])
dims=np.array(mesh.dimensions[:])
def coords():
    ev=mesh.evaluated_get(bpy.context.evaluated_depsgraph_get())
    p=np.empty(len(ev.data.vertices)*3,np.float32)
    ev.data.vertices.foreach_get('co',p)
    return p.reshape(-1,3)
ad=arm.animation_data
ad.use_nla=False
ad.action=None
def reset():
    for b in arm.pose.bones: b.matrix_basis.identity()
    arm.update_tag()
    bpy.context.view_layer.update()
reset()
rest=coords()
core={g.index for g in mesh.vertex_groups if g.name.startswith('Core_')}
protected=np.array([all(g.group in core for g in v.groups if g.weight>0) for v in mesh.data.vertices])
results={}
for a in bpy.data.actions:
    reset()
    ad.action=a
    ad.action_slot=a.slots[0]
    peak=drift=0.
    for frame in np.linspace(*a.frame_range,17):
        bpy.context.scene.frame_set(int(frame),subframe=float(frame%1))
        delta=np.linalg.norm(coords()-rest,axis=1)
        peak=max(peak,float(delta.max()))
        drift=max(drift,float(delta[protected].max()))
    results[a.name]=[peak,drift]
    ad.action=None
print('RESULT',results,flush=True)
assert len(results)==8 and all(p>.001 and c<.02 for p,c in results.values())
reset()
ad.use_nla=True
for track in ad.nla_tracks: track.mute=True
ad.action=next(a for a in bpy.data.actions if a.name.startswith("cruise_swim"))
ad.action_slot=ad.action.slots[0]
bpy.ops.import_scene.gltf(filepath=str(pilot/'scSpaceShark_supports.glb'))
arm.show_in_front=True
arm.data.display_type='STICK'
bpy.context.scene.render.fps=24
bpy.context.scene.frame_end=72
bpy.context.scene.frame_set(1)
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(clips/'scSpaceShark.blend'),compress=True)
bpy.ops.wm.read_homefile(use_empty=True)
data=out.parents[3]/'Data'
path=data/'Meshes/ArcaneConduit/hull_scSpaceShark.nif'
print(path,flush=True)
assert path.is_file()
bpy.ops.import_scene.custom_nif(filepath=str(path),directory=str(path.parent),files=[{'name':path.name}],assets_folder=str(data),load_havok_skeleten=False)
print('REFERENCE',[(o.name,o.dimensions[:]) for o in bpy.context.scene.objects if o.type=='MESH'][:6])
ref=np.array(bpy.data.objects['geometry_0'].dimensions[:])
assert np.max(abs(ref-dims))<.02
(clips/'motion_check.json').write_text(json.dumps(dict(bridge_nif_m=ref.tolist(),interchange_m=dims.tolist(),blender=bpy.app.version_string,peak_and_core_displacement_m=results,core_vertices=int(protected.sum())),indent=2))


