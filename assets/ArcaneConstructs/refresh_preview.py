"""Studio lineup of the four revised Flux models, using the actual Blender rigs."""
from pathlib import Path
import bpy, math, sys
from mathutils import Vector
D=Path(__file__).resolve().parent
names=['SkeletonWarrior','CrystalSkeleton','Ghoul','LesserDemon']
new='--invocations' in sys.argv
if new:names=['FireElemental','SpiritGuide','EchoSpirit']
bpy.ops.wm.open_mainfile(filepath=str(D/(names[0]+'.blend')),load_ui=False)
scene=bpy.context.scene
for i,key in enumerate(names):
    name='Flux'+key
    if i:
        with bpy.data.libraries.load(str(D/(key+'.blend'))) as (_,dest):
            dest.objects=[name+'Rig',name]
        for obj in dest.objects:scene.collection.objects.link(obj)
    rig=bpy.data.objects[name+'Rig']
    rig.location.x=(i-(len(names)-1)/2)*2.31
    rig.rotation_euler.z=math.radians([19, -19,22,-22][i])
    for t in rig.animation_data.nla_tracks:t.mute=not t.name.endswith('Idle')
scene.frame_set(1)
scene.camera.location=(0,-10,2.48)
scene.camera.rotation_euler=(Vector((0,0,1.23))-scene.camera.location).to_track_quat('-Z','Y').to_euler()
scene.camera.data.ortho_scale=7.64 if new else 9.75
scene.render.resolution_x=1370 if new else 1800
scene.render.resolution_y=570
scene.render.filepath=str(D/('Invocations.png' if new else 'ArcaneRefresh.png'))
bpy.ops.render.render(write_still=True)
