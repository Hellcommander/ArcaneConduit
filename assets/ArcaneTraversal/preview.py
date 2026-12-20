"""Render decoded BA2 joint matrices on the matching rigid source meshes."""
import bpy,sys,json,math
from mathutils import Vector,Matrix
from pathlib import Path
d=Path(__file__).resolve().parent
w=d.parents[2]/'Build/FluxTraversal'
poses=json.loads((w/'skin-poses.json').read_text())
frames=w/'preview'
frames.mkdir(exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene=bpy.context.scene
scene.render.engine='CYCLES'
scene.cycles.device='CPU'
scene.cycles.samples=3
scene.cycles.use_denoising=True
scene.cycles.denoiser="OPENIMAGEDENOISE"
scene.cycles.denoising_use_gpu=False
scene.render.threads_mode='FIXED'
scene.render.threads=12
scene.render.use_persistent_data=False
scene.render.resolution_x=640
scene.render.resolution_y=384
scene.render.resolution_percentage=100
scene.render.image_settings.file_format='PNG'
scene.world=bpy.data.worlds.new('Studio')
scene.world.color=(.105,.14,.21)
scene.render.fps=30
bpy.ops.object.camera_add(location=(3.8,-9,3.3))
cam=scene.camera=bpy.context.object
def aim(o,target):
    o.rotation_euler=(Vector(target)-o.location).to_track_quat('-Z','Y').to_euler()
aim(cam,(0,0,1.38))
cam.data.type='ORTHO'
cam.data.ortho_scale=6.32
bpy.ops.mesh.primitive_plane_add(size=120,location=(0,0,-.001))
floor=bpy.context.object
mat=bpy.data.materials.new('Slate')
mat.diffuse_color=(.025,.048,.075,1)
floor.data.materials.append(mat)
for pos,power,col in [((-4,-4,5),650,(1,.86,.7)),((2,3,4),880,(.48,.83,1)),((4,-3,3),380,(.86,.91,1))]:
    bpy.ops.object.light_add(type='AREA',location=pos)
    light=bpy.context.object
    light.data.energy=power
    light.data.color=col
    light.data.size=4
    aim(light,(0,0,1))
parts=[]
flip=Matrix.Rotation(math.pi,4,'Z')
for name,source,x in [('FluxTreant','ArcaneSummons/Treant.blend',-1.31),('FluxBoneGolem','ArcaneConstructs/BoneGolem.blend',1.31)]:
    with bpy.data.libraries.load(str(d.parent/source),link=False) as (a,b):
        assert name in a.objects
        b.objects=[name]
    ob=b.objects[0]
    ob.parent=None
    ob.modifiers.clear()
    ob.animation_data_clear()
    ob.matrix_world=Matrix.Identity(4)
    scene.collection.objects.link(ob)
    base=Matrix.Translation((x*.92,x*.39,0))@Matrix.Rotation(-.12 if x<0 else .72,4,'Z')
    # Source vertices face -Y. Move them into NIF space, animate, then face the camera.
    groups={}
    for v in ob.data.vertices:
        g=ob.vertex_groups[v.groups[0].group].name
        if '.' in g:g=g[-1]+'_'+g[:-2]
        groups.setdefault(g,[]).append((v,flip@v.co))
    assert len(groups)==15,(name,groups.keys())
    parts.append((ob,base@flip,groups))
timeline=[(k,i) for k,end in [('walkforward',24),('runforward',15),('meleeattack_claw01',44),('meleeattackpower_claw01',64)] for i in range(0,end,3)]
def update(k,i):
    for ob,base,groups in parts:
        for g,verts in groups.items():
            m=base@Matrix(poses[k][g][i])
            for v,co in verts:v.co=m@co
        ob.data.update()
for idx,(k,i) in enumerate(timeline):
    if '--sample' in sys.argv and idx not in (0,18,35):continue
    update(k,i)
    scene.render.filepath=str(frames/f'{idx:03}.png')
    bpy.ops.render.render(write_still=True)
print('preview frames',len(timeline))

