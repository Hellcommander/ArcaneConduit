"""Run with Blender --background --factory-startup -P review.py."""
from pathlib import Path
import bpy,json,math
from mathutils import Vector
out=Path(__file__).resolve().parents[4]/'Build/Aetherguard-Whip'
bpy.ops.wm.read_factory_settings(use_empty=True)
s=bpy.context.scene
s.render.engine='CYCLES'
s.cycles.samples=5
s.cycles.use_denoising=True
s.render.resolution_x=1200
s.render.resolution_y=440
s.render.resolution_percentage=100
s.render.fps=24
s.world=bpy.data.worlds.new('Orbit')
s.world.use_nodes=True
s.world.node_tree.nodes.get('Background').inputs[0].default_value=(.012,.016,.043,1)
s.view_settings.view_transform='AgX'
s.view_settings.look='AgX - Medium High Contrast'
def material(name,col,metal,glow=0):
    mat=bpy.data.materials.new(name)
    mat.diffuse_color=(*col,1)
    mat.use_nodes=True
    shader=mat.node_tree.nodes.get('Principled BSDF')
    for k,v in [('Base Color',(*col,1)),('Roughness',.26),('Metallic',metal),('Emission Color',(*col,1)),('Emission Strength',glow)]:
        shader.inputs[k].default_value=v
    return mat
mats={'solid':material('Starsteel',(.42,.52,.71),.85),'smoked':material('Grip',(.021,.014,.043),.24),
      'energy':material('Inlay',(.01,.67,.95),.47,2),'crystal':material('Arc',(.39,.045,1),.45,3),
      'enamel':material('Edge',(.66,.49,.86),.92)}
def obj(name,data=None):
    ob=bpy.data.objects.new(name,data)
    s.collection.objects.link(ob)
    return ob
joints=[obj('Joint.%02d'%i) for i in range(12)]
for j in joints: j.empty_display_size=.02
parts=[]
for row in json.loads((out/'surfaces.json').read_text()):
    mesh=bpy.data.meshes.new(row['name'])
    mesh.from_pydata(row['vertices'],[],row['faces'])
    mesh.update()
    ob=obj(row['name'],mesh)
    ob.parent=None if row['kind']=='Link' else joints[row['index']]
    mesh.materials.append(mats[row['material']])
    if row['kind'] not in ('Edge','Core','Point'):
        for tri in mesh.polygons: tri.use_smooth=True
    parts.append((ob,row['kind'],row['index']))
def smooth(t):
    t=max(0,min(1,t))
    return t*t*(3-2*t)
def pose(f,coil,reach,wave,blade,point,barb,turn=0):
    pos=Vector((0,0,0))
    for i,j in enumerate(joints):
        u=i/11
        angle=coil*(4.6*u+3.06*u*u)+wave*math.sin(7.4*u+f*.065)+turn*u
        if i:
            pitch=.142 if i==1 else .095 if coil==1 else (.142 if i==1 else .069+.082*reach)
            pos+=Vector((math.cos(angle),math.sin(angle),0))*pitch
        j.location=pos
        j.rotation_euler=(0,0,angle-math.pi/2)
        j.keyframe_insert('location',frame=f)
        j.keyframe_insert('rotation_euler',frame=f)
    for ob,k,i in parts:
        sc={'Hook':barb,'Point':point,'Edge':smooth(blade*2-i/11),'Link':1+.8*reach,'Rune':1-.5*coil}.get(k,1)
        if k=='Link':
            a,b=joints[i-1].location,joints[i].location
            ob.location=(a+b)*.5
            ob.rotation_euler.z=math.atan2(b.y-a.y,b.x-a.x)-math.pi/2
            ob.keyframe_insert('location',frame=f)
            ob.keyframe_insert('rotation_euler',frame=f)
            sc=(b-a).length/.086
        ob.scale=(max(.0001,sc),)*3
        ob.keyframe_insert('scale',frame=f)
        if k=='Rune':
            ob.rotation_euler.y=.09*f
            ob.keyframe_insert('rotation_euler',frame=f)
keys=[
 ('StowedCoil',1,0,0,0,0,0),('Draw',.46,.15,.15,0,0,0),('CompactIdle',0,0,.08,0,1,0),
 ('Extend',0,1,0,0,0,0),('Flex',0,.95,.61,0,0,0),('BladeTip',0,.93,.27,0,1,0),
 ('BarbedTip',0,.85,.28,0,0,1),('BladeDeploy',0,1,.11,1,1,0),
 ('JointedCut',0,0,.23,0,1,0),('UncoilingSlash',0,.8,.45,0,1,0),
 ('Crack',0,1,.13,0,0,0),('SerpentWave',0,.92,.78,0,1,0),
 ('SkyLash',0,1,.37,0,0,1),('CrescentReap',0,1,.16,1,1,0),
 ('ReturnSlash',0,.22,.17,1,1,0),('Guard',0,0,.1,0,0,0,1.3),
 ('Interrupt',0,0,.07,0,1,0),('Holster',1,0,0,0,0,0)]
for i,(name,*args) in enumerate(keys):
    f=i*15+1
    s.timeline_markers.new('Whip_'+name,frame=f)
    pose(f,*args)
s.frame_end=f
s.frame_set(31)
bpy.ops.export_scene.gltf(filepath=str(out/'Whip.glb'),export_format='GLB',export_animation_mode='SCENE')
cam=obj('Review',bpy.data.cameras.new('Review'))
s.camera=cam
cam.data.type='ORTHO'
for p,power,col,size in [((.4,-1,1.8),74,(.71,.87,1),1.8),((.9,1,.65),45,(.68,.28,1),1.2),((1.4,-.4,.35),19,(1,.8,.58),.65)]:
    light=obj('Strip',bpy.data.lights.new('Strip','AREA'))
    light.location=p
    light.data.energy=power
    light.data.color=col
    light.data.shape='DISK'
    light.data.size=size
    light.rotation_euler=(Vector((.76,0,0))-light.location).to_track_quat('-Z','Y').to_euler()
for i,(name,*_) in enumerate(keys):
    f=i*15+1
    s.frame_set(f)
    pts=[o.matrix_world@Vector(p) for o,_,_ in parts if o.scale.x>.01 for p in o.bound_box]
    x,y,z=zip(*pts)
    cam.location=((min(x)+max(x))/2,(min(y)+max(y))/2,3)
    cam.data.ortho_scale=max(max(x)-min(x),2.75*(max(y)-min(y)))*1.13
    cam.keyframe_insert('location',frame=f)
    cam.data.keyframe_insert('ortho_scale',frame=f)
s.frame_set(46)
bpy.ops.wm.save_as_mainfile(filepath=str(out/'AdaptiveWhip.blend'))
for i,(name,*_) in enumerate(keys):
    s.frame_set(i*15+1)
    s.render.filepath=str(out/'Review'/(name+'.png'))
    bpy.ops.render.render(write_still=True)

s.cycles.samples=2
s.render.resolution_percentage=60
s.render.image_settings.file_format='FFMPEG' if bpy.app.version<(5,0,0) else 'PNG'
if bpy.app.version>=(5,0,0):
    s.render.image_settings.media_type='VIDEO'
    s.render.image_settings.file_format='FFMPEG'
s.render.ffmpeg.format='MPEG4'
s.render.ffmpeg.codec='H264'
s.render.filepath=str(out/'Whip.mp4')
bpy.ops.render.render(animation=True)
