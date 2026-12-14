"""Run with Python for mesh extraction, then Blender -b --python crew_layout.py."""
import json,sys,math
from pathlib import Path
here=Path(__file__).resolve().parent
sys.path.insert(0,str(here))
from crew_deck import STATIONS,model,points,HEIGHT
out=here/'output'
source=here.parents[1]/'art/living_ships/scSpaceShark/scSpaceShark.blend'
cache=here.parents[2]/'Build/cabin_geometry.json'
if 'bpy' not in sys.modules:
    from living_rig import _tris,np
    meshes={}
    for fid,prop,x,y,yaw in STATIONS:
        v,f=np.unique(_tris('Meshes/'+model(prop)).reshape(-1,3),axis=0,return_inverse=True)
        meshes[prop]=[v.round(6).tolist(),f.reshape(-1,3).tolist()]
    cache.write_text(json.dumps(meshes))
    sys.exit(0)

import bpy
from mathutils import Vector
bpy.ops.wm.open_mainfile(filepath=str(source))
bpy.context.preferences.filepaths.save_version=0
scene=bpy.context.scene
assert scene.render.fps==30
group=bpy.data.collections.new('Crew deck | landed')
scene.collection.children.link(group)
arm=bpy.data.objects['scSpaceShark']
def mesh(name,v,f,color):
    data=bpy.data.meshes.new(name)
    data.from_pydata(v,[],f)
    data.update()
    obj=bpy.data.objects.new(name,data)
    group.objects.link(obj)
    mat=bpy.data.materials.new(name)
    mat.diffuse_color=(*color,1)
    data.materials.append(mat)
    obj.color=mat.diffuse_color
    obj.parent=arm
    obj.vertex_groups.new(name="Core_04").add(list(range(len(data.vertices))),1.0,"REPLACE")
    obj.modifiers.new("Core","ARMATURE").object=arm
    return obj
for i,panel in enumerate(points()):
    obj=mesh('Deck_%02d'%i,[(x,y,z-5.5) for x,y,z in panel],
        [(3,2,1,0),(4,5,6,7),(0,1,5,4),(1,2,6,5),(2,3,7,6),(3,0,4,7)],(.09,.18,.21))
    bevel=obj.modifiers.new('Edge','BEVEL')
    bevel.width=.018
    bevel.segments=3
data=json.loads(cache.read_text())
for (fid,prop,x,y,yaw),color in zip(STATIONS,[(.1,.62,.7),(.88,.42,.16),(.44,.8,.53)]):
    obj=mesh(prop,*data[prop],color)
    obj.location=(x,y,HEIGHT-5.5)
    obj.rotation_euler.z=-math.radians(yaw)
    obj['form']=hex(fid)
    obj['mesh']=model(prop)
    for face in obj.data.polygons:face.use_smooth=True
scene.frame_set(0)
bpy.ops.wm.save_as_mainfile(filepath=str(out/'livingships_task1/scSpaceShark.blend'))
# Inspect only the cabin in a temporary view, leaving cameras and visibility intact on disk.
for obj in scene.objects: obj.hide_render=obj.name not in group.objects
bpy.ops.object.camera_add(location=(-7,-6,11))
cam=bpy.context.object
cam.rotation_euler=(Vector((-1,.5,-.5))-cam.location).to_track_quat('-Z','Y').to_euler()
cam.data.type='ORTHO'
cam.data.ortho_scale=8.6
scene.camera=cam
scene.render.engine='BLENDER_WORKBENCH'
scene.display.shading.color_type='MATERIAL'
scene.display.shading.show_cavity=True
scene.display.shading.show_shadows=True
scene.render.resolution_percentage=100
scene.render.resolution_x=900
scene.render.resolution_y=900
scene.render.filepath=str(out/'livingships_task1/cabin.png')
bpy.ops.render.render(write_still=True)
