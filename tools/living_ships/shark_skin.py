"""Run after build_shark_creature on the saved actor blend. Preserve the actor rig and animations."""
from pathlib import Path
import sys
import bpy, bmesh
from mathutils import Matrix
GAME=next(p for p in Path(__file__).resolve().parents if (p/'sfpaths.py').is_file())
sys.path[:0]=[str(GAME),str(GAME/'SFMAG/tools'),str(GAME/'SFMAG/tools/blender')]
import sfpaths
from _bootstrap import bootstrap
from _creature_rig import _addon
from _mesh_ops import prep_for_export,set_material_path
stage=sfpaths.STAGE
bootstrap(str(stage),str(sfpaths.DATA))
arm=bpy.data.objects['LivingShark']
body=bpy.data.objects['LivingShark_Body']
arm.data.pose_position='REST'
art=GAME/'ArcaneConduit/art/living_ships/scSpaceShark'
out=stage/'Meshes/Actors/LivingShark/Mesh/LivingShark_Body/LivingShark_Body.nif'
out.parent.mkdir(exist_ok=True,parents=True)
skin=r'Materials\ArcaneConduit\hull_scSpaceShark.mat'
film=r'Materials\ArcaneConduit\LivingShips\SharkFilm.mat'
def activate(o):
    bpy.ops.object.select_all(action='DESELECT')
    o.select_set(True)
    bpy.context.view_layer.objects.active=o
def duplicate(o,name):
    result=o.copy()
    result.data=o.data.copy()
    result.name=name
    bpy.context.scene.collection.objects.link(result)
    return result
def crop(o,front):
    mesh=bmesh.new()
    mesh.from_mesh(o.data)
    # Bind space is yawed 180 degrees. The cockpit faces negative Y.
    bmesh.ops.delete(mesh,geom=[f for f in mesh.faces if (f.calc_center_median().y < -4.65)!=front],context='FACES')
    mesh.to_mesh(o.data)
    mesh.free()
    assert o.data.polygons
front=duplicate(body,'View_Front')
crop(front,True)
crop(body,False)
assert len(body.data.polygons)+len(front.data.polygons)==44000
inner=duplicate(front,'View_Front_Inner')
# Keep triangle winding towards the pilot on the inside surface.
for v in inner.data.vertices:
    v.co.x=1.5+.995*(v.co.x-1.5)
    v.co.z=5.5+.995*(v.co.z-5.5)
shapes=[(body,skin),(front,skin),(inner,film)]
with bpy.data.libraries.load(str(art/'scSpaceShark.blend'),link=False) as (source,chosen):
    chosen.objects=['Pads','Pod_Cradle','Pod_Cushion','KittenPod_Membrane']
for o in chosen.objects:
    bpy.context.scene.collection.objects.link(o)
    o.parent=arm
    o.matrix_parent_inverse=Matrix.Identity(4)
    o.matrix_basis=Matrix.Identity(4)
    o.data.transform(Matrix.Translation((0,0,5.5)) @ Matrix.Diagonal((-1.,-1.,1.,1.)))
    for mod in o.modifiers:
        if mod.type=='ARMATURE': mod.object=arm
    if not o.data.uv_layers:
        layer=o.data.uv_layers.new()
        for loop in o.data.loops:
            v=o.data.vertices[loop.vertex_index].co
            layer.data[loop.index].uv=(v.x*.21,v.y*.21+v.z*.18)
    shapes.append((o,film if 'Membrane' in o.name else skin))
sys.path.insert(0,str(Path(__file__).parent))
from crew_deck import points
vertices=[]
faces=[]
for panel in points():
    start=len(vertices)
    vertices.extend((-x,-y,z) for x,y,z in panel)
    for face in [(3,2,1,0),(4,5,6,7),(0,1,5,4),(1,2,6,5),(2,3,7,6),(3,0,4,7)]:
        faces.append(tuple(start+i for i in face))
mesh=bpy.data.meshes.new('Cabin_Deck')
mesh.from_pydata(vertices,[],faces)
mesh.update()
deck=bpy.data.objects.new(mesh.name,mesh)
bpy.context.scene.collection.objects.link(deck)
deck.parent=arm
deck.modifiers.new('Spine','ARMATURE').object=arm
deck.vertex_groups.new(name='Core_04').add(list(range(len(vertices))),1.,'REPLACE')
layer=mesh.uv_layers.new()
for loop in mesh.loops:
    v=mesh.vertices[loop.vertex_index].co
    layer.data[loop.index].uv=(v.x*.25+v.z*.1,v.y*.25+v.z*.1)
shapes.append((deck,skin))
# Reuse one tile of the original rigged cord. Runtime bends 24 named
# rigid shapes in actor space. The armature itself stays unchanged.
import math
before=set(bpy.data.objects)
bpy.ops.import_scene.gltf(filepath=str(art/'KittenTether.glb'))
parts=[o for o in bpy.data.objects if o not in before]
cord=next(o for o in parts if o.type=='MESH' and len(o.data.vertices)>1000)
cord.modifiers.clear()
cord.vertex_groups.clear()
cord.parent=None
cord.matrix_world=Matrix.Identity(4)
bm=bmesh.new()
bm.from_mesh(cord.data)
bmesh.ops.delete(bm,geom=[v for v in bm.verts if v.co.y>1/6+.0001],context='VERTS')
bm.to_mesh(cord.data)
bm.free()
assert len(cord.data.polygons)==96,len(cord.data.polygons)
cord.data.transform(Matrix.Rotation(math.pi/2,4,'X'))
cord.name='Cord_00'
cord.data.name=cord.name
for o in parts:
    if o!=cord: bpy.data.objects.remove(o,do_unlink=True)
for i in range(24):
    tile=cord if not i else duplicate(cord,f'Cord_{i:02}')
    tile.data.name=tile.name
    shapes.append((tile,r'Materials\ArcaneConduit\LivingShips\KittenCord.mat'))
activate(arm)
# Keep the converter's writable registration cache private to this build.
from _addon_resolve import import_utils_blender
import tempfile,shutil
utils=import_utils_blender()
cache=tempfile.TemporaryDirectory(prefix='shark_')
assets=Path(utils.PluginAssetsFolderPath())
for file in assets.glob('*'):
    if file.suffix in ('.meta','.json') and file.is_file():
        shutil.copyfile(file,Path(cache.name)/file.name)
utils.PluginAssetsFolderPath=lambda: cache.name
_,io=_addon()
io.RegisterSkeleton('livingshark',io.CreateArmatureDict(arm,[]),overwrite=True)
for o,mat in shapes:
    activate(o)
    if o in (front,inner,body):
        for holder in (o,o.data):
            for key in list(holder.keys()):
                if isinstance(holder[key],str) and holder[key]=='geometry_0':
                    holder[key]=o.name
        o.data.name=o.name
    set_material_path(o,mat)
    prep_for_export(o)
    print('Skin shape',o.name,len(o.data.vertices),mat)
root=bpy.data.objects.new('ExportScene',None)
bpy.context.scene.collection.objects.link(root)
for o,_ in shapes:
    o.parent=root
    o.matrix_parent_inverse=Matrix.Identity(4)
activate(root)
result=bpy.ops.export_scene.custom_nif(filepath=str(out),max_border=0.0,export_sf_mesh_hash_result=True,use_internal_geom_data=False,WEIGHTS=True)
assert 'FINISHED' in result
blob=out.read_bytes()
for name in [b'View_Front',b'View_Front_Inner',b'KittenPod_Membrane',b'Pads',b'Cord_23',b'Cabin_Deck']:
    assert name in blob,name
print('Staged',out)

