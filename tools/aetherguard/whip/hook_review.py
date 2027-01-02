"""Blender export of the 60 Hz traversal test, in metres, at quarter speed."""
import bpy,math,json
from pathlib import Path
from mathutils import Vector,Matrix
out=Path(__file__).resolve().parents[4]/'Build/Aetherguard-Whip'
folder=out/'Trellis2'
scene=bpy.context.scene
objects=bpy.data.objects
scene.timeline_markers.clear()
parts=json.loads((out/'designer-surfaces.json').read_text())
for ob in list(scene.objects):
    ob.animation_data_clear()
    if ob.type in ('CAMERA','LIGHT'):
        bpy.data.objects.remove(ob,do_unlink=True)
    else:
        ob.rotation_mode='QUATERNION'
        ob.rotation_quaternion=(1,0,0,0)
        ob.scale=(1,1,1)
scene.frame_start=1
scene.render.fps=15
def orient(ob,axis):
    y=axis.normalized()
    x=y.cross(Vector((0,0,1))).normalized()
    q=Matrix((x,y,x.cross(y))).transposed().to_quaternion()
    if ob.rotation_quaternion.dot(q)<0:q.negate()
    ob.rotation_quaternion=q
def key(ob):
    for path in ['location','rotation_quaternion','scale']:
        ob.keyframe_insert(path,frame=frame)
for line in (folder/'Hook.txt').read_text().splitlines():
    f,point,hook,reach,*xyz=map(float,line.split())
    frame=1+int(f)
    p=[Vector(xyz[i:i+3]) for i in range(0,36,3)]
    for i,v in enumerate(p):
        ob=objects['Joint.%02d'%i]
        ob.location=v
        orient(ob,p[min(i+1,11)]-p[max(0,i-1)])
        key(ob)
    for r in parts:
        ob=objects[r['name']]
        i,k=r['index'],r['kind']
        if k=='Link':
            v=p[i]-p[i-1]
            orient(ob,v)
            ob.location=(p[i]+p[i-1])*.5
            axial=v.length/.086
            radial=max(.78,min(1.08,axial**(-.16)))
            ob.scale=(radial,axial,radial)
        elif k in ('Edge','Point','Hook'):
            ob.scale=(max(.0001,dict(Edge=0,Point=point,Hook=hook)[k]),)*3
        elif k=='Rune':
            ob.rotation_quaternion=Matrix.Rotation(4*f/60,3,'Y').to_quaternion()
        else:continue
        key(ob)
    socket=objects['ProjectileNode']
    socket.location=(0,reach,0)
    key(socket)
    if 17<=f<=31:
        scene.frame_set(frame)
        assert (socket.matrix_world.translation-Vector((0,5,1.5))).length<.0001
assert frame==37
scene.frame_end=frame
scene.frame_set(18)
# Thin target collar, separate from all exported weapon assets.
bpy.ops.mesh.primitive_torus_add(major_radius=.125,minor_radius=.004,location=(0,5,1.5),rotation=(math.pi/2,0,0))
ring=bpy.context.object
ring.name='Fixed target at 5 m'
ring.data.materials.append(bpy.data.materials['Inlay'])
bpy.ops.export_scene.gltf(filepath=str(folder/'Hook.glb'),export_format='GLB',export_animation_mode='SCENE')
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
from sync_glb import sync
sync(folder/'Hook.glb','Surface latch and pull')
