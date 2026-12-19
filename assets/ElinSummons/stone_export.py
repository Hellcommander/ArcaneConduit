from pathlib import Path
import bpy, sys, json
D=Path(__file__).resolve().parent
root=D.parents[2]
out=root/'Build/ElinMotion'
textures=out
if '--digits' in sys.argv:out=out/'Digits'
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
path=out/'skeleton.rig'
bpy.ops.import_scene.import_custom_starfield_rig(filepath=str(path))
arm=bpy.context.object
bones={b.name:list(b.head_local) for b in arm.data.bones}
(out/'bind.json').write_text(json.dumps(bones))
print(list(bones)[:18])
sys.path.insert(0,str(D))
wisp_names=['ElinClayGolem','ElinIronGolem'] if '--kiln' in sys.argv else ['ElinStoneGolem']
if '--bones' in sys.argv:sys.exit(0)
_,addon=_addon()
arm.name='ElinStoneGolem'
addon.RegisterSkeleton('elinstonegolem',addon.CreateArmatureDict(arm,[]),overwrite=True)
bpy.context.preferences.filepaths.save_version=0
ossuary='--ossuary' in sys.argv
if ossuary:
    assert '--digits' in sys.argv
    textures=root/'Build/ElinOssuary'
    wisp_names=['ElinSkeletonWarrior','ElinCrystalSkeleton']
for name in wisp_names:
    verts,faces,tiles,weights=json.loads((out/(name+'.json')).read_text())
    data=bpy.data.meshes.new(name+'_Body')
    data.from_pydata(verts,[],faces);data.update()
    uv=data.uv_layers.new()
    for poly,tile in zip(data.polygons,tiles):
        poly.use_smooth=tile not in (3,5,7,8) if ossuary else tile!=5
        axis=max(range(3),key=lambda i:abs(poly.normal[i]))
        for idx in poly.loop_indices:
            co=data.vertices[data.loops[idx].vertex_index].co
            u,v=[co[i] for i in range(3) if i!=axis]
            if ossuary:uv.data[idx].uv=((tile%3+.5+.308*u)/3,(2-tile//3+.5+.164*v)/3)
            else:uv.data[idx].uv=((tile%3+.5+.375*u)/3,(2-tile//3+.5+.375*(v-1.05 if axis!=2 else v))/3)
    ob=bpy.data.objects.new(name+'_Body',data)
    bpy.context.collection.objects.link(ob)
    ob.parent=arm
    ob.modifiers.new('Skin','ARMATURE').object=arm
    keys=sorted({g for w in weights for g in w})
    assert len(keys)==(35 if "--digits" in sys.argv else 15) and set(keys)<=set(bones)
    groups={g:ob.vertex_groups.new(name=g) for g in keys}
    for j,w in enumerate(weights):
        for g,value in w.items():
            if value>0:groups[g].add([j],value,'REPLACE')
    assert all(1<=len(v.groups)<=3 and abs(sum(g.weight for g in v.groups)-1)<.001 for v in data.vertices)
    mat=bpy.data.materials.new(name+'Surface')
    mat.use_nodes=True
    tex=mat.node_tree.nodes.new('ShaderNodeTexImage')
    tex.image=bpy.data.images.load(str(textures/(name+'_'+name+'Surface_color.png')))
    tex.image.pack()
    bs=mat.node_tree.nodes.get('Principled BSDF')
    bs.inputs['Roughness'].default_value=.62
    mat.node_tree.links.new(tex.outputs['Color'],bs.inputs['Base Color'])
    for tag in ('normal','rough'):
        img=mat.node_tree.nodes.new('ShaderNodeTexImage')
        img.image=bpy.data.images.load(str(textures/(name+'_'+name+'Surface_'+tag+'.png')))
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
    set_material_path(ob,fr'Materials\ElinGolemBake\{name}_{name}Surface.mat')
    prep_for_export(ob)
    body=out/'Meshes/Actors/ElinStoneGolem/Mesh'/ob.name/(ob.name+'.nif')
    body.parent.mkdir(parents=True,exist_ok=True)
    res=bpy.ops.export_scene.custom_nif(filepath=str(body),max_border=0.,export_sf_mesh_hash_result=True,use_internal_geom_data=False,WEIGHTS=True)
    assert 'FINISHED' in res and body.is_file()
    bpy.data.objects.remove(ob,do_unlink=True)
print(fix_bundle(out,move=False))
