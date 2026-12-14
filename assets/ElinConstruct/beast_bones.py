from pathlib import Path
import bpy, sys, json
D=Path(__file__).resolve().parent
root=D.parents[2]
out=root/'Build/ElinConstruct/Wisps'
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
for race in ['ThornquillRat','Burrowback','Mycohydra']:
    path=root/'Data/Meshes/Actors'/race/'CharacterAssets/skeleton.rig'
    bpy.ops.import_scene.import_custom_starfield_rig(filepath=str(path))
    bones={b.name:list(b.head_local) for b in bpy.context.object.data.bones}
    (out/(race+'.json')).write_text(json.dumps(bones))
