"""Blender background export of authored raw models, retaining meshes/armatures
and named nodes. For NIF enable PyNifly in the local Blender environment.
"""
import argparse
import json
import sys
from pathlib import Path

import bpy

def main():
    p=argparse.ArgumentParser()
    p.add_argument("--source",type=Path,required=True)
    p.add_argument("--output",type=Path,required=True)
    p.add_argument("--format",choices=("glb","nif"),required=True)
    p.add_argument("--nif-options",default="{}")
    p.add_argument("--kind",choices=("model","skeleton","animation"),default="model")
    args=p.parse_args(sys.argv[sys.argv.index("--")+1:])
    src=args.source
    ext=src.suffix.lower()
    if ext==".blend":
        bpy.ops.wm.open_mainfile(filepath=str(src),load_ui=False,use_scripts=False)
    else:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        if ext in (".glb",".gltf"): bpy.ops.import_scene.gltf(filepath=str(src))
        elif ext==".fbx": bpy.ops.import_scene.fbx(filepath=str(src))
        elif ext==".obj": bpy.ops.wm.obj_import(filepath=str(src))
        else: raise ValueError("Unsupported raw model "+str(src))
    if args.format=="nif":
        # Factory settings above can disable user addons; explicitly ensure the
        # locally installed PyNifly addon is enabled (no download/install).
        import addon_utils
        if not addon_utils.check("io_scene_nifly")[1]:
            addon_utils.enable("io_scene_nifly",default_set=False)
    if args.kind=="model" and not any(o.type=="MESH" and len(o.data.vertices)>0 for o in bpy.context.scene.objects):
        raise ValueError("No mesh geometry")
    if args.kind in ("skeleton","animation") and not any(o.type=="ARMATURE" and len(o.data.bones)>0 for o in bpy.context.scene.objects):
        raise ValueError("No armature bones")
    # Do not apply transforms, decimate, rename nodes or bake a pose. Rig
    # retargeting and physically meaningful units belong to the authored file.
    bpy.ops.object.select_all(action="DESELECT")
    objects=[o for o in bpy.context.scene.objects if o.type in ("MESH","ARMATURE","EMPTY")]
    for o in objects:
        o.hide_set(False)
        o.select_set(True)
    bpy.context.view_layer.objects.active=next(o for o in objects if o.type==("MESH" if args.kind=="model" else "ARMATURE"))
    args.output.parent.mkdir(parents=True,exist_ok=True)
    if args.format=="glb":
        result=bpy.ops.export_scene.gltf(filepath=str(args.output),export_format="GLB",use_selection=True,
                                         export_animations=True,export_extras=True)
    else:
        # PyNifly versions differ in option names. The developer's manifest
        # records the options validated against their installed exporter.
        opts=json.loads(args.nif_options)
        if not isinstance(opts,dict) or "filepath" in opts: raise ValueError("Bad NIF options")
        opts.setdefault("target_game","SKYRIMSE")
        result=bpy.ops.export_scene.pynifly(filepath=str(args.output),**opts)
    if "FINISHED" not in result or not args.output.is_file():
        raise RuntimeError("Model exporter did not finish")
    print(json.dumps({"objects":[{"name":o.name,"type":o.type} for o in objects],
                      "meshCount":sum(o.type=="MESH" for o in objects),"file":str(args.output)}))
if __name__=="__main__": main()
