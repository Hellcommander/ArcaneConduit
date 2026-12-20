"""Starfield skeleton, weighted NIF and action bank from the editable Flux summon rig."""
from pathlib import Path
import bpy, math, sys, json
from mathutils import Matrix, Vector
D=Path(__file__).resolve().parent
root=D.parents[2]
name='FluxStoneGolem'
model=sys.argv[sys.argv.index('--variant')+1] if '--variant' in sys.argv else name
assert model in (name,'FluxClayGolem','FluxIronGolem','FluxTreant')
out=root/'Build/FluxSummons'/('Actor' if model==name else model)
dest=out/'Meshes/Actors'/name
chars=dest/'CharacterAssets'
chars.mkdir(parents=True,exist_ok=True)
bank=out/'Bank'
bank.mkdir(exist_ok=True)
sys.path[:0]=[str(root/'SFMAG/tools/blender'),str(root/'SFMAG/tools')]
from _bootstrap import bootstrap,enable_sf_animation_io
bpy.ops.wm.open_mainfile(filepath=str(D/('ArcaneSummons.blend' if model==name else 'Treant.blend' if model=='FluxTreant' else 'Variants.blend')))
bootstrap(str(out),str(root/'Data'))
enable_sf_animation_io()
from API import AnimConverter
from _creature_rig import stamp_starfield_rig_props,export_skeleton_nif,_addon
from _mesh_ops import set_material_path,prep_for_export
from _hydromeycel_anim import _patch_load_from_blender
scene=bpy.context.scene
arm=bpy.data.objects[model+'Rig']
mesh=bpy.data.objects[model]
arm.animation_data_clear()
for ob in list(bpy.data.objects):
    if ob not in (arm,mesh):bpy.data.objects.remove(ob,do_unlink=True)
def activate(ob):
    bpy.ops.object.select_all(action='DESELECT')
    ob.select_set(True)
    bpy.context.view_layer.objects.active=ob
activate(arm)
from _creature_rig import revert_blender_side_names
renames=revert_blender_side_names(arm,mesh)
for act in bpy.data.actions:
    if not act.name.startswith(model+'_'):continue
    for layer in act.layers:
        for strip in layer.strips:
            for bag in strip.channelbags:
                for fc in bag.fcurves:
                    for old,new in renames:
                        fc.data_path=fc.data_path.replace('"'+old+'"','"'+new+'"')
                    assert arm.path_resolve(fc.data_path) is not None
arm.name=name+'Actor'
mesh.name=model+'_Body'
mesh.data.name=mesh.name
arm.matrix_world=Matrix.Identity(4)
mesh.matrix_basis=Matrix.Identity(4)
mesh.matrix_parent_inverse=Matrix.Identity(4)
for pb in arm.pose.bones:pb.matrix_basis.identity()
turn=Matrix.Rotation(math.pi,4,'Z')
mesh.data.transform(turn)
bpy.ops.object.mode_set(mode='EDIT')
eb=arm.data.edit_bones
for b in eb:
    if b.name!='Root':b.transform(turn,scale=False,roll=True)
def bone(k,p,q,parent=None):
    b=eb.new(k)
    b.head=p;b.tail=q;b.use_deform=False
    b.parent=parent
    return b
base=bone(name+'_mrRigRoot',(0,0,0),(-.08,0,0))
r=eb['Root']
r.head=(0,0,0);r.tail=(-.08,0,0);r.roll=0;r.parent=base;r.use_deform=False
com=bone('COM',(0,0,1.06),(0,.12,1.06),r)
eb['Pelvis'].parent=com
bone('CharacterBumper',(0,0,.02),(0,.14,.02),base)
bone('CharacterController',(0,0,0),(0,0,.12),base)
bpy.ops.object.mode_set(mode='OBJECT')
bpy.ops.object.mode_set(mode='EDIT')
donor=AnimConverter.ImportRig(str(root/'Data/Meshes/Actors/Burrowback/CharacterAssets/skeleton.rig'))
stamp_starfield_rig_props(arm,donor)
rig=chars/'skeleton.rig'
AnimConverter.ExportRig(arm,str(rig))
bpy.ops.object.mode_set(mode='OBJECT')
assert rig.stat().st_size>0
assert all(len(v.groups)==1 and v.groups[0].weight>.999 for v in mesh.data.vertices)
assert all(g.name in arm.data.bones for g in mesh.vertex_groups)
_,addon=_addon()
addon.RegisterSkeleton(name.lower(),addon.CreateArmatureDict(arm,[]),overwrite=True)
export_skeleton_nif(arm,out/'skeleton_bones.nif')
set_material_path(mesh,fr'Materials\FluxGolemBake\{model}_{model}Surface.mat')
prep_for_export(mesh)
activate(mesh)
body=dest/'Mesh'/mesh.name/(mesh.name+'.nif')
body.parent.mkdir(parents=True,exist_ok=True)
res=bpy.ops.export_scene.custom_nif(filepath=str(body),max_border=0.,export_sf_mesh_hash_result=True,use_internal_geom_data=False,WEIGHTS=True)
assert 'FINISHED' in res and body.is_file()
from bundle_fixup import fix_bundle
print('BODY',fix_bundle(out,move=False))
if model!=name:
    sys.exit(0)
activate(arm)
bpy.ops.object.mode_set(mode='EDIT')
back=AnimConverter.ImportRig(str(rig))
stamp_starfield_rig_props(arm,back)
bpy.ops.object.mode_set(mode='OBJECT')
print('RIG',[(b.bone_name,b.parent_name) for b in back.bones])
_patch_load_from_blender()
scene.render.fps=30
scene.frame_start=0
arm.animation_data_create()
arm.sf_anim_props.is_anim=True
# Retain the local joint curves. Only Root travels across a gait cycle.
def clip(key,source,n,distance=0,yaw=0):
    act=bpy.data.actions[name+'_'+source].copy()
    act.name='SF_'+key
    act.use_fake_user=True
    end=act.frame_range[1]-1
    for layer in act.layers:
        for strip in layer.strips:
            for bag in strip.channelbags:
                for fc in bag.fcurves:
                    for p in fc.keyframe_points:
                        u=(p.co.x-1)/end
                        p.co.x=(1-u if key=='Back' else u)*n
                        p.interpolation='LINEAR'
                    fc.update()
    arm.animation_data.action=act
    arm.animation_data.action_slot=act.slots[0]
    scene.frame_end=n
    pb=arm.pose.bones['Root']
    for i in range(n+1):
        u=i/n
        if key in ('Death','Rise'):
            a=u if key=='Death' else 1-u
            a=a*a*(3-2*a)
            hip=arm.pose.bones['Pelvis']
            hip.rotation_euler.x=math.radians(88*a)
            # Pitch the whole body onto its back, keeping the torso above the ground.
            hip.location=hip.bone.matrix_local.to_3x3().inverted()@Vector((0,-.24*a,-.60*a))
            hip.keyframe_insert('rotation_euler',frame=i)
            hip.keyframe_insert('location',frame=i)
        pb.location=pb.bone.matrix_local.to_3x3().inverted()@Vector((0,distance*u,0))
        pb.rotation_euler=(0,0,math.radians(yaw)*u)
        pb.keyframe_insert('location',frame=i)
        pb.keyframe_insert('rotation_euler',frame=i)
    arm.sf_anim_props.anim_name=key
    target=bank/(key+'.af')
    AnimConverter.ExportAnimation(str(target),arm,str(rig))
    assert target.stat().st_size>0
    print('CLIP',key,target.stat().st_size)
for args in [('Idle','Idle',60),('Walk','Walk',24,1.06),('Run','Walk',15,1.44),
             ('Back','Walk',24,-.9),('Attack','Attack',12),('Cast','Cast',16),('Hit','Hit',8),
             ('Left','Walk',23,0,90),('Right','Walk',23,0,-90),
             ('Left180','Walk',32,0,180),('Right180','Walk',32,0,-180),
             ('Left30','Walk',14,0,30),('Right30','Walk',14,0,-30),
             ('Death','Idle',37),('Rise','Idle',42)]:
    clip(*args)
arm.animation_data.action=bpy.data.actions['SF_Idle']
scene.frame_end=60;scene.frame_set(0)
bpy.ops.wm.save_as_mainfile(filepath=str(out/'StarfieldGolem.blend'))
