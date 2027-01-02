"""Open AdaptiveWhip.blend in Blender, then run this script in background."""
import bpy, math
from pathlib import Path
from mathutils import Vector
s=bpy.context.scene
s.frame_set(106)
cam=s.camera
cam.animation_data_clear()
cam.data.animation_data_clear()
cam.data.ortho_scale=2.25
s.cycles.samples=6
s.render.resolution_percentage=90
out=Path(bpy.data.filepath).parent/'Review'
target=Vector((.84,0,0))
for i in range(8):
    a=math.pi*i/4
    cam.location=target+Vector((.42,3*math.sin(a),3*math.cos(a)))
    cam.rotation_euler=(target-cam.location).to_track_quat('-Z','X').to_euler()
    s.render.filepath=str(out/f'Turn{i}.png')
    bpy.ops.render.render(write_still=True)
for i,f in enumerate([46,76,91]):
    s.frame_set(f)
    point=bpy.data.objects['Joint.11'].location
    cam.location=point+Vector((.95,-1,1.5))
    cam.rotation_euler=(point-cam.location).to_track_quat('-Z','Y').to_euler()
    cam.data.ortho_scale=.49
    s.render.filepath=str(out/f'Tip{i}.png')
    bpy.ops.render.render(write_still=True)
for name,frame,index,width in [('Hilt',46,0,.29),('Shell',46,4,.19),('Heel',106,4,.37)]:
    s.frame_set(frame)
    point=bpy.data.objects['Joint.%02d'%index].location
    cam.location=point+Vector((.23,-.63,2))
    cam.rotation_euler=(point-cam.location).to_track_quat('-Z','Y').to_euler()
    cam.data.ortho_scale=width
    s.render.resolution_y=780
    s.render.filepath=str(out/f'{name}.png')
    bpy.ops.render.render(write_still=True)

