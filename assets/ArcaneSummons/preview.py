import bpy,sys
from pathlib import Path
D=Path(__file__).resolve().parent
tree='--tree' in sys.argv
variants='--variants' in sys.argv
bpy.ops.wm.open_mainfile(filepath=str(D/('Treant.blend' if tree else 'Variants.blend' if variants else 'ArcaneSummons.blend')))
s=bpy.context.scene
s.render.resolution_x=560;s.render.resolution_y=384
s.cycles.samples=2
s.render.resolution_percentage=100
s.cycles.device='CPU'
s.render.threads_mode='FIXED'
s.render.threads=2
s.cycles.use_denoising=False
s.render.use_persistent_data=False
mat=bpy.data.materials['Midnight']
mat.use_nodes=True
bs=mat.node_tree.nodes.get('Principled BSDF')
bs.inputs['Base Color'].default_value=(.024,.038,.062,1)
bs.inputs['Roughness'].default_value=.74
s.world.color=(.085,.12,.18)
folder=D.parents[2]/'Build/FluxSummons'/'low_load'/('treeframes' if tree else 'variantframes' if variants else 'frames')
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
