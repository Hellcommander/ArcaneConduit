"""Run inside Blender with the Starfield Geometry Bridge add-on."""
from pathlib import Path
import sys, json, bpy, numpy as np
from mathutils import Matrix

GAME=Path(__file__).resolve().parents[3]
WORK=GAME/'Build/Aetherguard-Wear'
sys.path[:0]=[str(GAME/'SFMAG/tools/blender'),str(GAME/'SFMAG/tools'),str(GAME/'ArcaneConduit/tools')]
from _bootstrap import bootstrap
from _creature_rig import _addon

out=WORK/'export'
out.mkdir(exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
bootstrap(export_dir=str(out))
_,rig=_addon()
rig.utils_blender.PluginAssetsFolderPath=lambda:str(out)
skeleton=np.load(WORK/'player.npz')
names=skeleton['names'].tolist()
data=bpy.data.armatures.new('Human')
arm=bpy.data.objects.new('Human',data)
scene=bpy.context.scene
scene.collection.objects.link(arm)
bpy.context.view_layer.objects.active=arm
bpy.ops.object.mode_set(mode='EDIT')
for i,(n,parent,rest) in enumerate(zip(names,skeleton['parents'],skeleton['rest'])):
    b=data.edit_bones.new(n)
    if parent>=0:
        b.parent=data.edit_bones[names[parent]]
    b.tail=(0,.05,0)
    b.matrix=rig.BoneAxisCorrection(Matrix(rest.tolist()))
    b.length=.04
bpy.ops.object.mode_set(mode='OBJECT')
rig.RegisterSkeleton('aetherguard',rig.CreateArmatureDict(arm,[]),overwrite=True)
matpath=r'Materials\Actors\Aetherguard\Aetherguard.mat'
mat=bpy.data.materials.new(matpath)
def create(source):
    payload=np.load(source)
    meta=json.loads(str(payload['meta']))
    mesh=bpy.data.meshes.new(source.stem)
    mesh.from_pydata(payload['vertices'].tolist(),[],payload['faces'].tolist())
    mesh.update()
    obj=bpy.data.objects.new(source.stem,mesh)
    scene.collection.objects.link(obj)
    obj['Material_Path']=matpath
    obj.modifiers.new('Armature','ARMATURE').object=arm
    for bone,indices in meta['groups'].items():
        assert bone in data.bones,bone
        obj.vertex_groups.new(name=bone).add(indices,1,'REPLACE')
    mesh.materials.append(mat)
    uv=mesh.uv_layers.new(name='UVMap')
    tile=payload['tiles']
    xy=np.array([[.14,.14],[.86,.14],[.86,.86],[.14,.86]])
    tex=(xy[None,:,:]+np.column_stack((tile%4,tile//4))[:,None,:])/4
    tex[:,:,1]=1-tex[:,:,1]
    uv.data.foreach_set('uv',tex.astype('f').ravel())
    return obj,meta

for source in sorted((WORK/'armor').glob('*.npz')):
    root=bpy.data.objects.new('Aetherguard',None)
    scene.collection.objects.link(root)
    obj,meta=create(source)
    obj.parent=root
    bpy.ops.object.select_all(action='DESELECT')
    root.select_set(True)
    obj.select_set(True)
    bpy.context.view_layer.objects.active=root
    dest=out/(source.stem+'.nif')
    result=bpy.ops.export_scene.custom_nif(filepath=str(dest),max_border=0.,
            export_sf_mesh_hash_result=True,use_internal_geom_data=False,WEIGHTS=True)
    assert 'FINISHED' in result and dest.exists(),source
    bpy.data.objects.remove(obj,do_unlink=True)
    bpy.data.objects.remove(root,do_unlink=True)
    print('Exported',source.stem)

# Store all fits as relative shape keys on the four articulated pieces.
for key in ['L_glove','R_glove','L_shoe','R_shoe']:
    obj,meta=create(WORK/'armor'/('body_m_'+key+'.npz'))
    obj.shape_key_add(name='Basis')
    for file in sorted((WORK/'armor').glob('*_'+key+'.npz')):
        if file.stem==obj.name:
            continue
        sample=np.load(file)
        block=obj.shape_key_add(name=file.stem[:-len(key)-1],from_mix=False)
        block.data.foreach_set('co',sample['vertices'].astype('f').ravel())
    for name,(lo,hi) in meta['parts'].items():
        obj.vertex_groups.new(name='detail.'+name).add(list(range(lo,hi)),1,'REPLACE')
    if 'socket' in meta:
        hatch=obj.shape_key_add(name='LauncherClosed',from_mix=False)
        along=skeleton['rest'][names.index('R_Forearm'),:3,0]
        for sign in [-1,1]:
            for piece in ['Hatch','HatchLine']:
                a,b=meta['parts'][piece+str(sign)]
                for i in range(a,b):
                    hatch.data[i].co=tuple(np.array(hatch.data[i].co)-sign*.0215*along)
        for attr in ['socket','normal']:
            obj[attr]=meta[attr]
        socket=bpy.data.objects.new('ChainOrigin',None)
        scene.collection.objects.link(socket)
        socket.empty_display_size=.012
        socket.parent=arm
        socket.parent_type='BONE'
        socket.parent_bone='R_Forearm'
        bpy.context.view_layer.update()
        socket.matrix_world=Matrix.Translation(meta['socket'])
bpy.ops.wm.save_as_mainfile(filepath=str(WORK/'Aetherguard.blend'))
