import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
from selection import stem,model,knight,skeletal,organic
import bpy,sys
from pathlib import Path
D=Path(__file__).resolve().parent
tree='--tree' in sys.argv
variants='--variants' in sys.argv
bpy.ops.wm.open_mainfile(filepath=str((D.parent/'ArcaneSummons/Treant.blend' if tree else D/(stem+'.blend'))))
s=bpy.context.scene
pair='--pair' in sys.argv
if pair and (skeletal or organic):
    assert stem in ('SkeletonWarrior','Ghoul','BoneGolem')
    second='BoneSpecterGolem' if stem=='BoneGolem' else 'LesserDemon' if organic else 'CrystalSkeleton'
    with bpy.data.libraries.load(str(D/(second+'.blend'))) as (src,dst):
        dst.objects=['Flux'+second+'Rig','Flux'+second]
    for ob in dst.objects:s.collection.objects.link(ob)
    bpy.data.objects[model+'Rig'].location.x=-1.25
    other=bpy.data.objects['Flux'+second+'Rig']
    other.location.x=1.25
    other.rotation_euler.z=.23
    s.camera.data.ortho_scale=5.84
elif pair:
    with bpy.data.libraries.load(str(D.parent/'ArcaneSummons/Treant.blend')) as (src,dst):
        dst.objects=['FluxTreantRig','FluxTreant']
    for ob in dst.objects:s.collection.objects.link(ob)
    bpy.data.objects['FluxDeathKnightRig' if knight else 'FluxAnimatedConstructRig'].location.x=-1.34
    other=bpy.data.objects['FluxTreantRig']
    other.location.x=1.34
    other.rotation_euler.z=.24
    s.camera.data.ortho_scale=6.16
    s.camera.location.z+=.135
s.render.resolution_x=752 if pair else 560;s.render.resolution_y=384
s.cycles.samples=4
s.render.resolution_percentage=100
s.cycles.device='CPU'
s.render.threads_mode='FIXED'
s.render.threads=16
s.cycles.use_denoising=True
s.render.use_persistent_data=False
mat=bpy.data.materials['Midnight']
mat.use_nodes=True
bs=mat.node_tree.nodes.get('Principled BSDF')
bs.inputs['Base Color'].default_value=(.024,.038,.062,1)
bs.inputs['Roughness'].default_value=.74
s.world.color=(.085,.12,.18)
folder=D.parents[2]/'Build/FluxConstruct'/'low_load'/('treeframes' if tree else 'variantframes' if variants else 'frames')
if pair:folder=folder.parent/"pair"
if skeletal:folder=folder.parent/('skeletons' if pair else stem)
if stem in ('BoneGolem','BoneSpecterGolem'):folder=folder.parent/('bone_pair' if pair else stem)
if organic:folder=folder.parent/('undead_pact' if pair else stem)
if knight:folder=folder.parent/'knight'
if variants:
    s.camera.data.ortho_scale=5.9
    for rig in [o for o in s.objects if o.type=='ARMATURE']:
        rig.location.x*=1.22
if '--full-preview' not in sys.argv:
    folder=folder/'sample'
folder.mkdir(parents=True,exist_ok=True)
index=0
for part,length in [('Idle',60),('Walk',24),('Attack',12),('Cast',16),('Hit',8)]:
    if index and '--full-preview' not in sys.argv:
        break
    for rig in [o for o in s.objects if o.type=='ARMATURE']:
        for track in rig.animation_data.nla_tracks:
            track.mute=not track.name.endswith(part)
    for i in range(0,length if '--full-preview' in sys.argv else 1,2):
        s.frame_set(1+i)
        s.render.filepath=str(folder/f'{index:03}.png')
        bpy.ops.render.render(write_still=True)
        index+=1

