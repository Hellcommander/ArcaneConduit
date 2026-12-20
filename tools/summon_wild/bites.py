from pathlib import Path
import bpy,sys,math
import json
from mathutils import Vector,Matrix
D=Path(__file__).resolve().parents[2]/'assets/ArcaneConstructs'
sys.path.insert(0,str(D))
from beast_roster import beast_names
out=D.parents[2]/'Build/FluxWild'
bpy.ops.wm.read_factory_settings(use_empty=True)
scene=bpy.context.scene
for i,name in enumerate(beast_names):
    with bpy.data.libraries.load(str(out/(name+'.blend'))) as (_,dest):
        dest.objects=[name+'_Body']
    ob=dest.objects[0]
    for obj in [ob.parent,ob]:scene.collection.objects.link(obj)
    mat=Matrix(json.loads((D.parents[2]/'Build/FluxAnatomy'/(name+'_jaw.json')).read_text())[1])
    bone=ob.parent.pose.bones['Jaw']
    bone.matrix=mat@bone.bone.matrix_local
    ob.parent.rotation_euler.z=1.06
    h=[2.83,2.26,3.18][i]
    ob.parent.location=((i-1)*3.6-2.75,-1.53-i*4.1,1.89-h-i*.31)
    bpy.context.view_layer.update()
def aim(obj):obj.rotation_euler=(Vector((0,0,1.85))-obj.location).to_track_quat('-Z','Y').to_euler()
bpy.ops.object.camera_add(location=(0,28,4))
cam=scene.camera=bpy.context.object
cam.scale.x=1
cam.data.type='ORTHO';cam.data.ortho_scale=11.1
aim(cam)
for ob in scene.objects:
    if ob.type=='ARMATURE':ob.location.x*=-1
for pos,energy,col in [((-3,4,5),455,(1,.87,.75)),((2,-2,5),690,(.56,.72,1)),((4,3,0),240,(1,.91,.81))]:
    bpy.ops.object.light_add(type='AREA',location=tuple(4*x for x in pos))
    lamp=bpy.context.object;lamp.data.energy=energy*18;lamp.data.color=col;lamp.data.size=12
    aim(lamp)
scene.world=bpy.data.worlds.new('Dusk');scene.world.color=(.018,.029,.058)
scene.render.engine='CYCLES';scene.cycles.samples=10;scene.cycles.use_denoising=True
scene.render.resolution_x=1680;scene.render.resolution_y=550
scene.render.filepath=str(out/'Bites.png')
bpy.ops.render.render(write_still=True)

