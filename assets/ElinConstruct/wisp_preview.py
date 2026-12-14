from pathlib import Path
import bpy,sys,math
from mathutils import Vector
D=Path(__file__).resolve().parent
sys.path.insert(0,str(D))
from wisp_roster import wisp_names
out=D.parents[2]/'Build/ElinConstruct/Wisps'
bpy.ops.wm.read_factory_settings(use_empty=True)
scene=bpy.context.scene
familiar='--familiar' in sys.argv
scanner='--scanner' in sys.argv or familiar
for i,name in enumerate(['ElinFamiliar'] if familiar else ['ElinScannerDrone'] if scanner else wisp_names[:6]):
    with bpy.data.libraries.load(str(out/(name+'.blend'))) as (_,dest):
        dest.objects=[name+'_Body']
    ob=dest.objects[0]
    for obj in [ob.parent,ob]:scene.collection.objects.link(obj)
    ob.parent.location=((i%3-1)*2,0,.91-1.83*(i//3))
    if scanner:ob.parent.location=(0,0,0)
    ob.parent.rotation_euler.z=.24
def aim(obj):obj.rotation_euler=(Vector((0,0,.66))-obj.location).to_track_quat('-Z','Y').to_euler()
bpy.ops.object.camera_add(location=(0,10,2.11))
cam=scene.camera=bpy.context.object
cam.scale.x=1
cam.data.type='ORTHO';cam.data.ortho_scale=2.35 if scanner else 6.04
aim(cam)
for ob in scene.objects:
    if ob.type=='ARMATURE':ob.location.x*=-1
for pos,energy,col in [((-3,4,5),455,(1,.87,.75)),((2,-2,5),690,(.56,.72,1)),((4,3,0),240,(1,.91,.81))]:
    bpy.ops.object.light_add(type='AREA',location=pos)
    lamp=bpy.context.object;lamp.data.energy=energy;lamp.data.color=col;lamp.data.size=3
    aim(lamp)
scene.world=bpy.data.worlds.new('Dusk');scene.world.color=(.018,.029,.058)
scene.render.engine='CYCLES';scene.cycles.samples=6;scene.cycles.use_denoising=True
scene.render.resolution_x=1140;scene.render.resolution_y=720
scene.render.filepath=str(D/('Moonwing.png' if familiar else 'ScannerDrone.png' if scanner else 'Wisps.png'))
bpy.ops.render.render(write_still=True)
