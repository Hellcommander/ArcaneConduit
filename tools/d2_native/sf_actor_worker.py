"""Blender worker. Run through creature_sf.py. Uses the project's Flux actor export conventions."""
from pathlib import Path
import bpy, math, sys, json
from mathutils import Matrix, Vector
folder, actor, source, scale, angle = sys.argv[sys.argv.index('--')+1:]
out = Path(folder)
name = actor
scale = float(scale)
root = next(p for p in Path(__file__).resolve().parents if (p / 'sfpaths.py').is_file())
dest = out/'Actor/Meshes/Actors'/name
chars = dest/'CharacterAssets'
chars.mkdir(parents=True,exist_ok=True)
bank = out/'Bank'
bank.mkdir(exist_ok=True)
sys.path[:0] = [str(root / 'SFMAG/tools/blender'), str(root / 'SFMAG/tools')]
from _bootstrap import bootstrap, enable_sf_animation_io

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.preferences.filepaths.save_version = 0
bootstrap(str(out / 'Actor'), str(root / 'Data'))
enable_sf_animation_io()
from API import AnimConverter
from _creature_rig import stamp_starfield_rig_props, export_skeleton_nif, _addon
from _mesh_ops import set_material_path, prep_for_export
from _hydromeycel_anim import _patch_load_from_blender
import bmesh

def activate(ob):
    bpy.ops.object.select_all(action='DESELECT')
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
scene = bpy.context.scene
scene.render.fps = 30
converted = out/'Input'
actions = {}
bodies = []
for lod in range(5):
    glb = converted/f'{source}_lod{lod}.glb'
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=str(glb))
    new = set(bpy.data.objects)-before
    rig_obj, = [o for o in new if o.type=='ARMATURE']
    mesh, = [o for o in new if o.type=='MESH' and o.find_armature()==rig_obj]
    rig_obj.animation_data_clear()
    for pb in rig_obj.pose.bones:
        pb.matrix_basis.identity()
    bpy.context.view_layer.update()
    world = mesh.matrix_world.copy()
    mesh.parent = None
    mesh.matrix_world = world
    mesh.modifiers.clear()
    bodies.append(mesh)
    if not lod:
        arm = rig_obj
        actions = {a.name:a for a in bpy.data.actions}
        print('SOURCE',list(actions),arm.scale,mesh.dimensions,flush=True)
    else:
        assert set(rig_obj.data.bones.keys())==set(arm.data.bones.keys())
        bpy.data.objects.remove(rig_obj,do_unlink=True)
for ob in [arm]+bodies:
    activate(ob)
    ob.matrix_world = Matrix.Rotation(math.radians(float(angle)),4,'Z') @ Matrix.Scale(scale,4) @ ob.matrix_world
    bpy.ops.object.transform_apply(location=True,rotation=True,scale=True)
arm.name = name+'Actor'
activate(arm)
bpy.ops.object.mode_set(mode='EDIT')
eb = arm.data.edit_bones
roots = [b for b in eb if not b.parent]
hips, = roots
hip_z = hips.head.z
print('HIP',hips.name,hips.head,'HEAD',eb['bone_5' if source=='qr_thornbear' else 'bone_4'].head,flush=True)
def bone(k, p, q, parent=None):
    b = eb.new(k)
    b.head = p; b.tail = q; b.use_deform = False
    b.parent = parent
    return b

base = bone(name + '_mrRigRoot', (0, 0, 0), (-.08, 0, 0))
r = eb.new('Root')
r.head = (0, 0, 0); r.tail = (-.08, 0, 0); r.roll = 0; r.parent = base; r.use_deform = False
com = bone('COM', (0, 0, hip_z), (0, .12, hip_z), r)
hips.parent = com
bone('CharacterBumper', (0, 0, .02), (0, .14, .02), base)
bone('CharacterController', (0, 0, 0), (0, 0, .12), base)
bpy.ops.object.mode_set(mode='OBJECT')
bpy.ops.object.mode_set(mode='EDIT')
donor = AnimConverter.ImportRig(str(root / 'Data/Meshes/Actors/Burrowback/CharacterAssets/skeleton.rig'))
stamp = stamp_starfield_rig_props(arm, donor)
rig = chars / 'skeleton.rig'
AnimConverter.ExportRig(arm, str(rig))
bpy.ops.object.mode_set(mode='OBJECT')
assert rig.stat().st_size > 0
_, addon = _addon()
addon.RegisterSkeleton(name.lower(), addon.CreateArmatureDict(arm, []), overwrite=True)
export_skeleton_nif(arm, out / 'Actor/skeleton_bones.nif')


# Keep triangles together while respecting the bridge's 16-bit vertex index limit.
report = {'clips':{},'lods':{}}
for lod, mesh in enumerate(bodies):
    mesh.parent = arm
    mesh.modifiers.new('Armature','ARMATURE').object = arm
    material = fr'Materials\ArcaneConduit\ArendethD2\d2_body_{source}.mat'
    parts = dest/'Mesh'/f'{name}_Body'/f'lod{lod}'
    parts.mkdir(parents=True, exist_ok=True)
    count = len(mesh.data.polygons)
    report['lods'][lod] = count
    print('LOD',lod,count,mesh.dimensions,flush=True)
    for i,start in enumerate(range(0,count,18000)):
        part = mesh.copy()
        part.data = mesh.data.copy()
        bpy.context.collection.objects.link(part)
        bm = bmesh.new()
        bm.from_mesh(part.data)
        bm.faces.index_update()
        bmesh.ops.delete(bm,geom=[f for f in bm.faces if not start<=f.index<start+18000],context='FACES')
        bm.to_mesh(part.data)
        bm.free()
        part.name = f'{name}_Body_LOD{lod}_{i:02d}'
        set_material_path(part,material)
        prep_for_export(part)
        activate(part)
        pnif = parts/f'{i:02d}.nif'
        res = bpy.ops.export_scene.custom_nif(filepath=str(pnif),max_border=0.,export_sf_mesh_hash_result=True,
                                               use_internal_geom_data=False,WEIGHTS=True)
        assert 'FINISHED' in res and pnif.is_file()
        bpy.data.objects.remove(part,do_unlink=True)
from bundle_fixup import fix_bundle
print('BODY', fix_bundle(out / 'Actor', move=False))

# Preserve every named source action in the native animation bank.
activate(arm)
bpy.ops.object.mode_set(mode='EDIT')
back = AnimConverter.ImportRig(str(rig))
stamp_starfield_rig_props(arm, back)
bpy.ops.object.mode_set(mode='OBJECT')
_patch_load_from_blender()
scene.frame_start = 0
arm.animation_data_create()
arm.sf_anim_props.is_anim = True
# Duplicate before adding Root travel. Derived actions must not inherit the
# forward vector of the walk or the previous action's pose.
derived = {'back':('walk',-0.96,0,True,1), 'rise':('death',0,0,True,1)}
if 'run' not in actions:
    derived['run'] = ('walk',2.4,0,False,.5)
for side,sign in [('left',1),('right',-1)]:
    for degrees,frames in [(30,14),(90,23),(180,32)]:
        derived[f'{side}{degrees}'] = ('walk',0,sign*degrees,False,frames/actions['walk'].frame_range[1])
for key,(original,_,_,reverse,ratio) in derived.items():
    copy = actions[original].copy()
    copy.name = 'Derived_'+key
    end = copy.frame_range[1]
    for layer in copy.layers:
        for strip in layer.strips:
            for bag in strip.channelbags:
                for curve in bag.fcurves:
                    for point in curve.keyframe_points:
                        point.co.x = (end-point.co.x if reverse else point.co.x)*ratio
                        point.interpolation = 'LINEAR'
                    curve.update()
    actions[key] = copy
report['derived'] = derived
for key,act in actions.items():
    n = max(2,round(act.frame_range[1]))
    speed = {'walk':1.2,'run':3.8,'charge':5.5}.get(key,0.)
    yaw = 0
    if key in derived:
        _,speed,yaw,_,_ = derived[key]
    for pose in arm.pose.bones:
        pose.matrix_basis.identity()
    arm.animation_data.action = act
    if act.slots:
        arm.animation_data.action_slot = act.slots[0]
    scene.frame_end = n
    pb = arm.pose.bones['Root']
    dist = speed * n / 30.
    for i in range(n + 1):
        u = i / n
        # The exported Root track comes out with this vector's sign flipped; the game (and the installed golem's
        # walkforward, +1.06 m) wants +Y travel, so write -dist here.
        pb.location = pb.bone.matrix_local.to_3x3().inverted() @ Vector((0, -dist * u, 0))
        pb.rotation_mode = 'XYZ'
        pb.rotation_euler = (0, 0, math.radians(yaw) * u)
        pb.keyframe_insert('location', frame=i)
        pb.keyframe_insert('rotation_euler', frame=i)
    arm.sf_anim_props.anim_name = key
    target = bank / (key + '.af')
    AnimConverter.ExportAnimation(str(target), arm, str(rig))
    assert target.stat().st_size > 0
    report.setdefault('clips', {})[key] = [n, round(dist, 3)]
    print('CLIP', key, n, round(dist, 3), target.stat().st_size)
(out/'export.json').write_text(json.dumps(report,indent=2))

