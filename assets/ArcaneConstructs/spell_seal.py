from pathlib import Path
import bpy, sys, json
D=Path(__file__).resolve().parent
root=D.parents[2]
out=root/'Build/FluxConstruct/Seal'
out.mkdir(exist_ok=True)
sys.path[:0]=[str(root/'SFMAG/tools/blender'),str(root/'SFMAG/tools')]
from _bootstrap import bootstrap,enable_sf_animation_io
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.preferences.filepaths.save_version=0
bootstrap(str(out),str(root/'Data'))
enable_sf_animation_io()
from _creature_rig import _addon
from _mesh_ops import set_material_path,prep_for_export
from bundle_fixup import fix_bundle

from math import sin,cos,pi
matpath=r'Materials\FluxWisps\FluxPrismaticWisp_FluxPrismaticWispSurface.mat'
for key in ['Seed','Band','Crown']:
    verts=[];faces=[];tiles=[]
    def add(rings,tile):
        n=len(rings[0])
        start=len(verts)
        for ring in rings:verts.extend(ring)
        for j in range(len(rings)-1):
            for i in range(n):
                a=start+j*n+i;b=start+j*n+(i+1)%n
                faces.append((a,b,b+n,a+n));tiles.append(tile)
        faces.extend([tuple(reversed(range(start,start+n))),tuple(range(len(verts)-n,len(verts)))])
        tiles.extend([tile,tile])
    def gem(x,z,w,h,tile):
        add([[(x+w*r*cos(i*pi/3),w*r*sin(i*pi/3),z+y*h) for i in range(6)] for y,r in [(-1,.04),(-.18,1),(.32,.86),(1,.04)]],tile)
    if key=='Seed':
        gem(0,0,.29,.62,6)
    if key=='Crown':
        for j in range(8):
            a=j*pi/4
            gem(.97*cos(a),.97*sin(a),.081,.15 if j%2==0 else .096,5 if j%2==0 else 7)
    if key=='Band':
        for j in range(4):
            rings=[]
            for i in range(17):
                a=(j+.06+.88*i/16)*pi/2
                rings.append([(r*cos(a),y,r*sin(a)) for r,y in [(.73,-.032),(.82,-.032),(.82,.032),(.73,.032)]])
            add(rings,4)
    data=bpy.data.meshes.new(key);data.from_pydata(verts,[],faces);data.update()
    uv=data.uv_layers.new()
    for poly,tile in zip(data.polygons,tiles):
        for k in poly.loop_indices:
            x,y,z=data.vertices[data.loops[k].vertex_index].co
            uv.data[k].uv=((tile%3+.5+.31*x)/3,(2-tile//3+.5+.31*z)/3)
    ob=bpy.data.objects.new(key,data);bpy.context.collection.objects.link(ob)
    bpy.ops.object.select_all(action='DESELECT');ob.select_set(True);bpy.context.view_layer.objects.active=ob
    mat=bpy.data.materials.new(key);mat.use_nodes=True
    tex=mat.node_tree.nodes.new('ShaderNodeTexImage')
    tex.image=bpy.data.images.load(str(D/'ArcanePrismaticWispAtlas.png'));tex.image.pack()
    mat.node_tree.links.new(tex.outputs['Color'],mat.node_tree.nodes.get('Principled BSDF').inputs['Base Color'])
    data.materials.append(mat);set_material_path(ob,matpath);prep_for_export(ob)
    body=out/'Meshes'/(key+'.nif');body.parent.mkdir(exist_ok=True)
    assert 'FINISHED' in bpy.ops.export_scene.custom_nif(filepath=str(body),max_border=0.,export_sf_mesh_hash_result=True,use_internal_geom_data=False,WEIGHTS=False)
bpy.ops.wm.save_as_mainfile(filepath=str(out/'SpellSeal.blend'))
print(fix_bundle(out,move=False))
