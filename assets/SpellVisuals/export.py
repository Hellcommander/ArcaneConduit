from pathlib import Path
import bpy,sys,json,time,os
D=Path(__file__).resolve().parent
root=D.parents[2]
sys.path[:0]=[str(D),str(root/'SFMAG/tools/blender'),str(root/'SFMAG/tools')]
from shapes import build
from _bootstrap import bootstrap
from _mesh_ops import set_material_path,prep_for_export
from _collision_bind import select_export_tree
from bundle_fixup import fix_bundle
out=root/'Build/SpellVisuals'
dest=out/'Data'
bpy.ops.wm.read_factory_settings(use_empty=True)
bootstrap(str(dest),str(root/'Data'))
jobs=json.loads((out/'jobs.json').read_text())
if '--sample' in sys.argv:jobs=jobs[:5]
for index,job in enumerate(jobs):
    tag=job['tag']
    nif=dest/'Meshes/ArcaneConduit/Runes'/(tag+'.nif')
    nif.parent.mkdir(parents=True,exist_ok=True)
    if nif.exists() and '--resume' in sys.argv:continue
    v,f,u=build(job)
    mesh=bpy.data.meshes.new(tag)
    mesh.from_pydata(v,[],f)
    mesh.update()
    assert not mesh.validate(),tag
    uv=mesh.uv_layers.new()
    for loop in mesh.loops:uv.data[loop.index].uv=u[loop.vertex_index]
    for poly in mesh.polygons:poly.use_smooth=True
    obj=bpy.data.objects.new(tag,mesh)
    bpy.context.collection.objects.link(obj)
    obj.select_set(True)
    bpy.context.view_layer.objects.active=obj
    set_material_path(obj,fr'Materials\ArcaneConduit\Runes\{tag}.mat')
    prep_for_export(obj)
    tree=bpy.data.objects.new('ExportScene',None)
    bpy.context.collection.objects.link(tree)
    obj.parent=tree
    select_export_tree(tree)
    assert 'FINISHED' in bpy.ops.export_scene.custom_nif(filepath=str(nif),max_border=0,export_sf_mesh_hash_result=True,use_internal_geom_data=False,WEIGHTS=False)
    assert nif.exists()
    bpy.data.objects.remove(obj,do_unlink=True)
    bpy.data.objects.remove(tree,do_unlink=True)
    bpy.data.meshes.remove(mesh)
    if index%25==0:print('Completed',index+1,tag,flush=True)
print(fix_bundle(dest,move=True))
