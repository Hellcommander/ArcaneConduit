"""Render exported Starfield geometry with the source albedos, at normalized sizes."""
import bpy,json,struct,sys,re
import numpy as np
from pathlib import Path
from mathutils import Vector,Euler
out=Path(__file__).resolve().parents[3]/'Build/SpellVisuals'
bpy.ops.wm.read_factory_settings(use_empty=True)
s=bpy.context.scene
s.world=bpy.data.worlds.new('Midnight')
s.world.color=(.003,.007,.016)
s.render.engine='CYCLES'
s.cycles.samples=5
s.cycles.device='CPU'
s.render.resolution_x=1440
s.render.resolution_y=1080
s.render.resolution_percentage=100
s.render.image_settings.file_format='PNG'
s.view_settings.view_transform='AgX'
bpy.ops.object.camera_add(location=(0,0,14))
s.camera=bpy.context.object
s.camera.data.type='ORTHO'
s.camera.data.ortho_scale=12
bpy.ops.object.light_add(type='AREA',location=(-2,2,6))
bpy.context.object.data.energy=480
bpy.context.object.data.shape='DISK'
bpy.context.object.data.size=7
def material(name,color,texture=None):
    m=bpy.data.materials.new(name)
    m.use_nodes=True
    tree=m.node_tree
    p=tree.nodes.get('Principled BSDF')
    p.inputs['Base Color'].default_value=(*color,1.)
    p.inputs['Emission Color'].default_value=(*color,1.)
    p.inputs['Emission Strength'].default_value=.8
    p.inputs['Roughness'].default_value=.27
    if texture:
        tex=tree.nodes.new('ShaderNodeTexImage')
        tex.image=bpy.data.images.load(str(texture))
        tex.image.pack()
        tex.location=(-420,220)
        for k in ('Base Color','Emission Color'):tree.links.new(tex.outputs['Color'],p.inputs[k])
    return m
label=material('Labels',(.58,.73,.89))
jobs=json.loads((out/'jobs.json').read_text())
selection='Emberlance GlacialSnare Overclock Mendfield IonSquall Darkphoton Gravlance Quantumspindle MiniTwister TidalWave FlashFreeze WaterSplash'.split()
world='--world' in sys.argv
if world:
    selection='Drainfield Tripcharge Gravitywell Hardpoint BallLightning Cryostorm Ballandchain Wildmagic Nanitecloud ChargedRune Burnfence RepairSphere'.split()
for i,key in enumerate(selection):
    job=next(j for j in jobs if j['id']==key and bool(j.get('hazard'))==(world or i>=8))
    tag=job['tag']
    nif=(out/'Data/Meshes/ArcaneConduit/Runes'/(tag+'.nif')).read_bytes()
    path=re.search(rb'[0-9a-f]{20}\\[0-9a-f]{20}',nif)[0].decode()
    b=(out/'Data/geometries'/(path+'.mesh')).read_bytes()
    n=struct.unpack_from('<I',b,4)[0]
    f=np.frombuffer(b,'<u2',n,8).reshape(-1,3)
    o=8+2*n
    scale,_,nv=struct.unpack_from('<fII',b,o)
    v=np.frombuffer(b,'<i2',3*nv,o+12).reshape(-1,3)*float(scale/32767.)
    uv=np.frombuffer(b,'<f2',2*nv,o+16+6*nv).reshape(-1,2).astype(float)
    uv[:,1]=1-uv[:,1]
    m=bpy.data.meshes.new(key)
    m.from_pydata(v.tolist(),[],f.tolist())
    layer=m.uv_layers.new()
    for loop in m.loops:layer.data[loop.index].uv=uv[loop.vertex_index]
    for p in m.polygons:p.use_smooth=True
    obj=bpy.data.objects.new(key,m)
    s.collection.objects.link(obj)
    m.materials.append(material(key,job['color'],out/'png'/(tag+'_c.png')))
    obj.rotation_euler=(.88,.1,-.26) if world or i>=8 else ((.97 if i in (2,3,5,7) else .43),.2,-.74)
    xy=v@np.array(obj.rotation_euler.to_matrix()).T
    size=2.03/max(np.ptp(xy,axis=0)[:2])
    x,y=(i%4-1.5)*3,(1-i//4)*3
    obj.scale=(size,)*3
    obj.location=Vector((x,y+.22,0))-Vector((xy.max(0)+xy.min(0))*.5*size)
    bpy.ops.object.text_add(location=(x,y-1.09,0))
    txt=bpy.context.object.data
    txt.body=job['name']
    txt.align_x='CENTER'
    txt.align_y='CENTER'
    txt.size=.203
    txt.materials.append(label)
stem='WorldVisuals' if world else 'SpellVisuals'
s.render.filepath=str(out/(stem+'.png'))
bpy.ops.wm.save_as_mainfile(filepath=str(out/(stem+'.blend')))
bpy.ops.render.render(write_still=True)
