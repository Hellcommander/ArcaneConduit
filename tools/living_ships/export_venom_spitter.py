"""Stage the approved graft with Blender -b --disable-autoexec <blend> --python-exit-code 1 --python this_file."""
import json
from pathlib import Path
import re
from shutil import copyfile
import sys
from tempfile import TemporaryDirectory

import bpy
from mathutils import Matrix, Vector

ROOT = Path(__file__).resolve().parents[3]
sys.path[:0] = [str(ROOT), str(ROOT / "SFMAG/tools/blender"), str(ROOT / "SFMAG/tools")]
from sfpaths import STAGE
from _bootstrap import bootstrap
from _mesh_ops import set_material_path
from bundle_fixup import fix_bundle

PROJECT = ROOT / "ArcaneConduit"
MODEL = STAGE / "Meshes/ArcaneConduit/LivingShips/Growth_venom_spitter.nif"
PREVIEW = PROJECT / "UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/designer/grafts.js"
MATERIAL = r"Materials\ArcaneConduit\Interiors\int_scSpaceShark_gill_pad.mat"


def main():
    module = next(row for row in json.loads((PROJECT / "MadScience/LivingModules.json").read_text(
        encoding="utf-8"))["modules"] if row["id"] == 23)
    mesh = bpy.data.objects["Venom_Spitter"]
    muzzle = bpy.data.objects["Muzzle"]
    # Seat the authored Y=0 base on the legacy inlet, retaining the mesh's metre scale.
    offset = Vector((0, -module["growthNodes"]["outlet"], 0))
    point = muzzle.matrix_world.translation + offset
    if module["mesh"] != "venom_spitter" or any(abs(a-b) > 1e-6 for a,b in zip(point, module["muzzle"])):
        raise ValueError(f"Catalogue muzzle must match the Blender marker: {tuple(point)}")

    mesh.data.transform(mesh.matrix_world)
    mesh.data.transform(Matrix.Translation(offset))
    mesh.matrix_world = Matrix.Identity(4)
    # The control cage retains the lip and throat for the designer's canvas.
    mesh.data.calc_loop_triangles()
    preview = {"vertices": [[round(n, 5) for n in v.co] for v in mesh.data.vertices],
               "faces": [list(t.vertices) for t in mesh.data.loop_triangles]}

    # The marker is authoring metadata. The catalogue carries it at runtime.
    bpy.data.objects.remove(muzzle, do_unlink=True)
    set_material_path(mesh, MATERIAL)
    bpy.ops.object.select_all(action="DESELECT")
    mesh.select_set(True)
    bpy.context.view_layer.objects.active = mesh
    for modifier in list(mesh.modifiers):
        bpy.ops.object.modifier_apply(modifier=modifier.name)
    with TemporaryDirectory(dir=STAGE.parent) as work:
        bundle = Path(work)
        nif = bundle / MODEL.relative_to(STAGE)
        nif.parent.mkdir(parents=True)
        bootstrap(str(bundle), str(STAGE))
        result = bpy.ops.export_scene.custom_nif(filepath=str(nif), max_border=0,
                                                export_sf_mesh_hash_result=True,
                                                use_internal_geom_data=False, WEIGHTS=False)
        if result != {"FINISHED"}:
            raise RuntimeError(result)
        fix_bundle(bundle, move=False)
        refs = set(re.findall(rb"[0-9a-f]{20}\\[0-9a-f]{20}", nif.read_bytes()))
        geometries = [Path("geometries") / (ref.decode() + ".mesh") for ref in sorted(refs)]
        if not geometries or not all((bundle / path).is_file() for path in geometries):
            raise RuntimeError("Exported NIF has missing external geometry")
        for path in [*geometries, MODEL.relative_to(STAGE)]:
            destination = STAGE / path
            destination.parent.mkdir(parents=True, exist_ok=True)
            copyfile(bundle / path, destination)
    PREVIEW.write_text("window.graftMeshes=" + json.dumps(
        {"venom_spitter": preview}, separators=(",", ":")) + ";\n", encoding="utf-8")
    print(MODEL, len(mesh.data.vertices), "vertices", len(refs), "external meshes")


if __name__ == "__main__":
    main()
