from pathlib import Path
import bpy,sys,math
from mathutils import Vector
D=Path(__file__).resolve().parents[2]/'assets/ArcaneConstructs'
sys.path.insert(0,str(D))
from wisp_roster import wisp_names
out=D.parents[2]/'Build/FluxFliers'
bpy.ops.wm.read_factory_settings(use_empty=True)
scene=bpy.context.scene
for i,name in enumerate(wisp_names[6:][::-1]):
    with bpy.data.libraries.load(str(out/(name+'.blend'))) as (_,dest):
        dest.objects=[name+'_Body']
    ob=dest.objects[0]
    for obj in [ob.parent,ob]:scene.collection.objects.link(obj)
    ob.parent.location=((-1.02 if i==0 else 1.18),0,0)

    ob.parent.rotation_euler.z=.32 if not i else -.46
def aim(obj):obj.rotation_euler=(Vector((0,0,.66))-obj.location).to_track_quat('-Z','Y').to_euler()
bpy.ops.object.camera_add(location=(0,10,3.1))
cam=scene.camera=bpy.context.object
cam.scale.x=1
cam.data.type='ORTHO';cam.data.ortho_scale=4.46
aim(cam)
for ob in scene.objects:
    if ob.type=='ARMATURE':ob.location.x*=-1
for pos,energy,col in [((-3,4,5),455,(1,.87,.75)),((2,-2,5),690,(.56,.72,1)),((4,3,0),240,(1,.91,.81))]:
    bpy.ops.object.light_add(type='AREA',location=pos)
    lamp=bpy.context.object;lamp.data.energy=energy;lamp.data.color=col;lamp.data.size=3
    aim(lamp)
scene.world=bpy.data.worlds.new('Dusk');scene.world.color=(.018,.029,.058)
scene.render.engine='CYCLES';scene.cycles.samples=9;scene.cycles.use_denoising=True
scene.render.resolution_x=1560;scene.render.resolution_y=680
scene.render.filepath=str(out/'Fliers.png')
bpy.ops.render.render(write_still=True)
