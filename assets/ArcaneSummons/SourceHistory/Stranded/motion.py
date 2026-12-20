from pathlib import Path
import bpy,math
from mathutils import Vector
from math import sin,cos
D=Path(__file__).resolve().parent
bpy.ops.wm.read_factory_settings(use_empty=True)
scene=bpy.context.scene
scene.render.fps=24
bpy.ops.import_scene.gltf(filepath=str(D/'Stranded.glb'))
rig=next(x for x in scene.objects if x.type=='ARMATURE')
exec((D/'render.py').read_text().split('shot(1,')[0].replace('520,800','416,640').replace('samples=4','samples=3'))
for i in range(0,96,2):
 shot(i,'finished/%03d'%i,False,.36+.54*sin(i*math.pi/48))



