import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
from selection import stem,model,knight,skeletal,organic
"""Starfield skeleton and weighted NIF from the editable Elin summon rig."""
from pathlib import Path
import bpy, math, sys, json
from mathutils import Matrix, Vector
D=Path(__file__).resolve().parent
root=D.parents[2]
name='ElinStoneGolem'
out=root/'Build/ElinConstruct'/model
dest=out/'Meshes/Actors'/name
chars=dest/'CharacterAssets'
chars.mkdir(parents=True,exist_ok=True)
sys.path[:0]=[str(root/'SFMAG/tools/blender'),str(root/'SFMAG/tools')]
from _bootstrap import bootstrap,enable_sf_animation_io
bpy.ops.wm.open_mainfile(filepath=str(D/(stem+'.blend')))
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
set_material_path(mesh,fr'Materials\ElinGolemBake\{model}_{model}Surface.mat')
prep_for_export(mesh)
activate(mesh)
body=dest/'Mesh'/mesh.name/(mesh.name+'.nif')
body.parent.mkdir(parents=True,exist_ok=True)
res=bpy.ops.export_scene.custom_nif(filepath=str(body),max_border=0.,export_sf_mesh_hash_result=True,use_internal_geom_data=False,WEIGHTS=True)
assert 'FINISHED' in res and body.is_file()
from bundle_fixup import fix_bundle
print('BODY',fix_bundle(out,move=False))
