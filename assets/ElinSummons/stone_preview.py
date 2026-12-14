from pathlib import Path
import bpy,sys,numpy as np
from mathutils import Vector,Matrix
D=Path(__file__).resolve().parent
out=D.parents[2]/'Build/ElinMotion'
bpy.ops.wm.open_mainfile(filepath=str(out/'ElinStoneGolem.blend'))
ob=bpy.data.objects['ElinStoneGolem_Body']
arm=ob.parent
scene=bpy.context.scene
def aim(obj):obj.rotation_euler=(Vector((0,.24,1.12))-obj.location).to_track_quat('-Z','Y').to_euler()
bpy.ops.object.camera_add(location=(8.9,3.45,2.28))
cam=scene.camera=bpy.context.object
cam.data.type='ORTHO';cam.data.ortho_scale=3.49
aim(cam)
for pos,energy,col,size in [((-3,4,5),595,(1,.85,.69),3),((2,-2,4),840,(.57,.78,1),2),((4,3,1),125,(1,.93,.81),4)]:
    bpy.ops.object.light_add(type='AREA',location=pos)
    lamp=bpy.context.object;lamp.data.energy=energy;lamp.data.color=col;lamp.data.size=size
    aim(lamp)
bpy.ops.mesh.primitive_plane_add(size=200,location=(0,0,-.003))
floor=bpy.context.object
mat=bpy.data.materials.new('Slate');mat.diffuse_color=(.042,.056,.073,1)
floor.data.materials.append(mat)
scene.world=bpy.data.worlds.new('Dusk');scene.world.color=(.08,.10,.15)
scene.render.engine='CYCLES';scene.cycles.samples=3;scene.cycles.use_denoising=True
scene.render.resolution_x=scene.render.resolution_y=500
scene.render.resolution_percentage=100
scene.render.image_settings.file_format='PNG'
def pose(clip,f):
    a=np.load(out/(clip+'.npz'))
    for k,m in zip(a['names'],a['new'][f]):
        b=arm.pose.bones[k]
        b.matrix=Matrix(m)@b.bone.matrix_local
        bpy.context.view_layer.update()
    for k,m in zip(a['names'],a['new'][f]):
        b=arm.pose.bones[k]
        assert np.allclose(np.array(b.matrix),m@np.array(b.bone.matrix_local),atol=.0001),k
def render(p):
    scene.render.filepath=str(p)
    bpy.ops.render.render(write_still=True)
if '--feet' in sys.argv:
    cam.location=(4.9,6.8,2.72)
    def lock():cam.rotation_euler=(Vector((0,.113,.29))-cam.location).to_track_quat('-Z','Y').to_euler()
    lock()
    cam.data.ortho_scale=1.87
    scene.render.resolution_x=784;scene.render.resolution_y=430
    scene.cycles.samples=10
    pose('ready_idle',14)
    render(out/'Claws.png')
    cam.location=(7.4,4.9,1.91);lock()
    cam.data.ortho_scale=2.23
    scene.cycles.samples=4
    folder=out/'footwork';folder.mkdir(exist_ok=True)
    for f in range(24):
        pose('walkforward',f)
        render(folder/('%03d.png'%f))
elif '--movie' not in sys.argv:
    scene.render.resolution_x=scene.render.resolution_y=900
    scene.cycles.samples=12
    pose('ready_idle',14)
    render(out/'Stance.png')
    pose('meleeattack_claw01',15)
    render(out/'Impact.png')
else:
    folder=out/'stride';folder.mkdir(exist_ok=True)
    j=0
    for k,n in ([('walkforward',24)] if '--walk-only' in sys.argv else [('walkforward',24),('meleeattack_claw01',44)]):
        for f in range(n):
            pose(k,f%(len(np.load(out/(k+'.npz'))['new'])-1))
            render(folder/('%03d.png'%j));j+=1
