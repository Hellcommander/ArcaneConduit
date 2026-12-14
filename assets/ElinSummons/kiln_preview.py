import bpy,sys
from pathlib import Path
from mathutils import Vector
out=Path(__file__).resolve().parents[3]/'Build/ElinMotion'
bpy.ops.wm.read_factory_settings(use_empty=True)
scene=bpy.context.scene
rigs=[]
for i,name in enumerate(['ElinClayGolem','ElinIronGolem']):
    with bpy.data.libraries.load(str(out/(name+'-Motion.blend'))) as (_,dst):
        dst.objects=[name+'_Body']
        dst.actions=['ready_idle','walkforward','meleeattack_claw01','idle']
    ob=dst.objects[0]
    arm=ob.parent
    for obj in [arm,ob]:scene.collection.objects.link(obj)
    arm.location.x=1.975 if i==0 else -1.355
    arm.rotation_euler.z=1.04 if i==0 else .72
    rigs.append((arm,dst.actions))
def aim(o):o.rotation_euler=(Vector((0,0,1.1))-o.location).to_track_quat('-Z','Y').to_euler()
bpy.ops.object.camera_add(location=(0,9.2,2.85))
cam=scene.camera=bpy.context.object
cam.data.type='ORTHO';cam.data.ortho_scale=7.04;aim(cam)
for pos,e,col in [((3,4,5),540,(1,.81,.68)),((-4,3,4),470,(.71,.85,1)),((0,-3,4),780,(.74,.82,1))]:
    bpy.ops.object.light_add(type='AREA',location=pos)
    ob=bpy.context.object;ob.data.energy=e;ob.data.color=col;ob.data.size=3;aim(ob)
bpy.ops.mesh.primitive_plane_add(size=90,location=(0,0,-.003))
floor=bpy.context.object
mat=bpy.data.materials.new('Slate')
mat.use_nodes=True
mat.node_tree.nodes.get('Principled BSDF').inputs['Base Color'].default_value=(.045,.064,.085,1)
floor.data.materials.append(mat)
scene.world=bpy.data.worlds.new('Dusk');scene.world.color=(.16,.18,.22)
scene.render.engine='CYCLES';scene.cycles.samples=10;scene.cycles.use_denoising=True
scene.render.resolution_x=1440;scene.render.resolution_y=804
scene.render.image_settings.file_format='PNG'
def render(path,action,f):
    for arm,actions in rigs:
        arm.animation_data.action=actions[action]
        arm.animation_data.action_slot=actions[action].slots[0]
    scene.frame_set(f)
    scene.render.filepath=str(path)
    bpy.ops.render.render(write_still=True)
if '--movie' in sys.argv:
    scene.render.resolution_x=800;scene.render.resolution_y=344
    scene.cycles.samples=2
    folder=out/'grip';folder.mkdir(exist_ok=True)
    for i in range(68):
        render(folder/('%03d.png'%i),1 if i<24 else 2,i if i<24 else i-24)
else:
    render(out/'Grip.png',3,9)
    render(out/'GripCoil.png',2,6)
    render(out/'GripDrive.png',2,15)


