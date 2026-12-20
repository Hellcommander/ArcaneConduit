from pathlib import Path
import bpy, sys, json
D=Path(__file__).resolve().parents[2]/'assets/ArcaneConstructs'
root=D.parents[2]
src=root/'Build/FluxWild'
out=root/'Build/FluxWild'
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
path=root/'Data/Meshes/Actors/Burrowback/CharacterAssets/skeleton.rig'
bpy.ops.import_scene.import_custom_starfield_rig(filepath=str(path))
arm=bpy.context.object
bones={b.name:list(b.head_local) for b in arm.data.bones}
(out/'Burrowback.json').write_text(json.dumps(bones))
print(list(bones)[:18])
sys.path.insert(0,str(D))
from beast_roster import beast_names
if '--bones' in sys.argv:sys.exit(0)
_,addon=_addon()
arm.name='Burrowback'
addon.RegisterSkeleton('burrowback',addon.CreateArmatureDict(arm,[]),overwrite=True)
bpy.context.preferences.filepaths.save_version=0
for name in beast_names:
    if '--only' in sys.argv and name!=sys.argv[-1]:continue
    verts,faces,tiles,keys,indices,weights,details=json.loads((src/(name+'_skin.json')).read_text())
    groups={key:[] for key in keys}
    for bone,tile,v,f in details:
        offset=len(verts)
        groups.setdefault(bone,[]).extend(range(offset,offset+len(v)))
        verts.extend(v)
        faces.extend([[k+offset for k in face] for face in f])
        tiles.extend([tile]*len(f))
    data=bpy.data.meshes.new(name+'_Body')
    data.from_pydata(verts,[],faces);data.update()
    uv=data.uv_layers.new()
    for poly,tile in zip(data.polygons,tiles):
        poly.use_smooth=True
        axis=max(range(3),key=lambda i:abs(poly.normal[i]))
        for idx in poly.loop_indices:
            co=data.vertices[data.loops[idx].vertex_index].co
            u,v=[co[i] for i in range(3) if i!=axis]
            if tile==1:
                x,y,z=co
                uv.data[idx].uv=((y+.19*abs(x)+3.65)*240/2048,1-(4.92-z-.11*abs(x))*280/2048)
            else:
                uv.data[idx].uv=((tile%3+.5+.096*u)*682/2048,1-(1440+(tile//3+.5-.096*v)*202)/2048)
    ob=bpy.data.objects.new(name+'_Body',data)
    bpy.context.collection.objects.link(ob)
    ob.parent=arm
    ob.modifiers.new('Skin','ARMATURE').object=arm
    for key,ids in groups.items():ob.vertex_groups.new(name=key).add(ids,1,'REPLACE')
    for index,(ids,ww) in enumerate(zip(indices,weights)):
        for key,weight in zip(ids,ww):
            if weight>0:ob.vertex_groups[keys[key]].add([index],weight,'REPLACE')
    assert len(groups)>=19 and all(1<=len(v.groups)<=4 and abs(sum(g.weight for g in v.groups)-1)<.001 for v in data.vertices)
    mat=bpy.data.materials.new(name+'Surface')
    mat.use_nodes=True
    tex=mat.node_tree.nodes.new('ShaderNodeTexImage')
    tex.image=bpy.data.images.load(str(out/(name+'_'+name+'Surface_color.png')))
    tex.image.pack()
    bs=mat.node_tree.nodes.get('Principled BSDF')
    bs.inputs['Roughness'].default_value=.62
    mat.node_tree.links.new(tex.outputs['Color'],bs.inputs['Base Color'])
    for tag in ('normal','rough'):
        img=mat.node_tree.nodes.new('ShaderNodeTexImage')
        img.image=bpy.data.images.load(str(out/(name+'_'+name+'Surface_'+tag+'.png')))
        img.image.colorspace_settings.name='Non-Color'
        img.image.pack()
        if tag=='normal':
            nm=mat.node_tree.nodes.new('ShaderNodeNormalMap')
            mat.node_tree.links.new(img.outputs['Color'],nm.inputs['Color'])
            mat.node_tree.links.new(nm.outputs['Normal'],bs.inputs['Normal'])
        else:mat.node_tree.links.new(img.outputs['Color'],bs.inputs['Roughness'])
    data.materials.append(mat)
    bpy.ops.object.select_all(action='DESELECT')
    ob.select_set(True);arm.select_set(True)
    bpy.context.view_layer.objects.active=ob
    bpy.ops.wm.save_as_mainfile(filepath=str(out/(name+'.blend')))
    bpy.ops.export_scene.gltf(filepath=str(out/(name+'.glb')),use_selection=True,export_format='GLB',export_animations=False)
    arm.select_set(False)
    set_material_path(ob,fr'Materials\FluxWisps\{name}_{name}Surface.mat')
    prep_for_export(ob)
    body=out/'Meshes/Actors/Burrowback/Mesh'/ob.name/(ob.name+'.nif')
    body.parent.mkdir(parents=True,exist_ok=True)
    res=bpy.ops.export_scene.custom_nif(filepath=str(body),max_border=0.,export_sf_mesh_hash_result=True,use_internal_geom_data=False,WEIGHTS=True)
    assert 'FINISHED' in res and body.is_file()
    bpy.data.objects.remove(ob,do_unlink=True)
print(fix_bundle(out,move=False))
