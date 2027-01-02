"""Clean the TRELLIS mesh and export the Chaos Anchorage star NIF.

Run with "-- --prepare" to save the cleaned GLB. Run chaos_star.py textures,
then run this script again without arguments to export the painted NIF.
"""
from pathlib import Path
import sys

import bpy
from mathutils import Matrix, Vector

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path[:0] = [str(HERE), str(ROOT), str(ROOT / "SFMAG/tools"), str(ROOT / "SFMAG/tools/blender")]
from _bootstrap import bootstrap
from _mesh_cleanup import clean
from _mesh_ops import set_material_path
from bundle_fixup import fix_bundle
from chaos_star import BUILD, NIF, STAGE, material_path


def load_corona(filename):
    bpy.ops.import_scene.gltf(filepath=str(BUILD / filename))
    meshes = [obj for obj in bpy.context.scene.objects if obj.type == "MESH"]
    if len(meshes) != 1 or len(meshes[0].data.materials) != 1:
        raise ValueError("Expected one TRELLIS surface with one baked material atlas")
    obj = meshes[0]
    obj.name = "Corona"
    return obj


def clean_corona():
    obj = load_corona("ChaosStar-raw.glb")
    transform = obj.matrix_world.copy()
    obj.parent = None
    obj.matrix_world = Matrix.Identity(4)
    obj.data.transform(transform)
    print("Mesh cleanup", clean(obj, merge=1e-6, degenerate=1e-7))

    # Keep the visible corona close to the 1,000-unit radius of the vanilla star.
    low = Vector([min(v.co[i] for v in obj.data.vertices) for i in range(3)])
    high = Vector([max(v.co[i] for v in obj.data.vertices) for i in range(3)])
    center = (low + high) / 2
    radius = max((v.co - center).length for v in obj.data.vertices)
    if radius <= 0 or not obj.data.uv_layers:
        raise ValueError("TRELLIS surface lacks valid positions or UVs")
    for vertex in obj.data.vertices:
        vertex.co = (vertex.co - center) * (1060 / radius)
    for face in obj.data.polygons:
        face.use_smooth = True
    obj.data.update()
    print(len(obj.data.vertices), "vertices", len(obj.data.polygons), "faces")
    return obj


def remove_metal_v(obj):
    """Flatten the imported raised V into the surrounding cloud surface."""
    import numpy as np

    # Trace the two ridges in the 825px front clay render. Its projection is
    # orthographic, so these points also locate the affected mesh vertices.
    left = [(210, 194), (275, 243), (333, 292), (370, 350), (396, 408), (411, 494)]
    right = [(411, 494), (426, 416), (450, 359), (480, 312), (524, 271),
             (568, 240), (615, 212), (650, 206), (663, 216)]
    vertices = np.array([tuple(v.co) for v in obj.data.vertices])
    view = np.array(tuple(Vector((0, -4500, 150)).normalized()))
    up = np.cross(view, (1, 0, 0))
    scale = 825 / 2350
    points = np.column_stack((412.5 + vertices[:, 0]*scale, 412.5 - (vertices @ up)*scale))
    depth = (vertices @ view)*scale
    ridge_distance = np.full(len(points), np.inf)
    for ridge in (left, right):
        for start, stop in zip(ridge, ridge[1:]):
            segment = np.subtract(stop, start)
            relative = points - start
            t = np.clip((relative @ segment)/(segment @ segment), 0, 1)
            ridge_distance = np.minimum(ridge_distance, np.linalg.norm(relative-t[:, None]*segment, axis=1))

    # Fit the local globe surface from vertices on either side of the cut.
    # Blend at the perimeter so neighboring folds keep their original shape.
    radius = 34
    front = depth > 50
    reference = (ridge_distance > radius) & front
    samples, sample_depth = points[reference], depth[reference]
    t = np.clip((radius-ridge_distance)/16, 0, 1)
    factors = t*t*(3-2*t)*front
    affected = np.flatnonzero(factors)

    # Relax the tangential coordinates before reprojection. The raised lip
    # folds over itself in the front projection, which otherwise leaves
    # overlapping triangles even after all points share the same depth.
    edges = np.array([tuple(edge.vertices) for edge in obj.data.edges])
    a = np.concatenate((edges[:, 0], edges[:, 1]))
    b = np.concatenate((edges[:, 1], edges[:, 0]))
    degree = np.maximum(np.bincount(a, minlength=len(points)), 1)
    smoothed = points.copy()
    for _ in range(24):
        mean = np.column_stack([np.bincount(a, weights=smoothed[b, j], minlength=len(points))/degree
                                for j in range(2)])
        smoothed += .43*factors[:, None]*(mean-smoothed)

    for i in affected:
        offset = samples - smoothed[i]
        distance = np.sum(offset**2, axis=1)
        neighborhood = distance < (radius*2.4)**2
        x, y = offset[neighborhood].T / radius
        w = (1-distance[neighborhood]/(radius*2.4)**2)**2
        rows = np.column_stack((np.ones_like(x), x, y, x*x, x*y, y*y))
        expected = np.linalg.lstsq(rows*w[:, None], sample_depth[neighborhood]*w, rcond=None)[0][0]
        dx, dy = (smoothed[i]-points[i])/scale
        vertices[i] += (dx, 0, 0)
        vertices[i] -= up*dy
        vertices[i] += view * np.clip(expected-depth[i], -85, 85) * factors[i]/scale
    for vertex, position in zip(obj.data.vertices, vertices):
        vertex.co = position
    obj.data.update()
    print(f"V ridge cleanup adjusted {len(affected)} surface vertices")

def soften_cloud_silhouette(obj):
    """Tone down the protruding folds while retaining the TRELLIS topology and UVs."""
    radii = sorted(v.co.length for v in obj.data.vertices)
    median = radii[len(radii)//2]
    for vertex in obj.data.vertices:
        radius = vertex.co.length
        if radius > 0:
            vertex.co *= (1000 + .14*(radius-median))/radius
    obj.data.update()


def material(obj):
    set_material_path(obj, material_path(obj.name))
    mat = obj.data.materials[0]
    nodes = mat.node_tree.nodes
    nodes.clear()
    output = nodes.new("ShaderNodeOutputMaterial")
    emission = nodes.new("ShaderNodeEmission")
    emission.inputs["Strength"].default_value = 1.0
    texture = nodes.new("ShaderNodeTexImage")
    texture.image = bpy.data.images.load(str(BUILD / "Textures/Corona_color.png"))
    texture.image.pack()
    mat.node_tree.links.new(texture.outputs["Color"], emission.inputs["Color"])
    mat.node_tree.links.new(emission.outputs[0], output.inputs["Surface"])


def export(obj):
    bootstrap(str(STAGE), str(STAGE))
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    nif = STAGE / NIF
    nif.parent.mkdir(parents=True, exist_ok=True)
    result = bpy.ops.export_scene.custom_nif(filepath=str(nif), max_border=0,
                                            export_sf_mesh_hash_result=True,
                                            use_internal_geom_data=False, WEIGHTS=False,
                                            collision_handling="STRIP", export_material=False)
    if result != {"FINISHED"}:
        raise RuntimeError(result)
    fix_bundle(STAGE, move=True)


def preview():
    scene = bpy.context.scene
    bpy.ops.object.camera_add(location=(0, -4500, 150))
    scene.camera = bpy.context.object
    scene.camera.rotation_euler = (-scene.camera.location).to_track_quat("-Z", "Y").to_euler()
    scene.camera.data.type = "ORTHO"
    scene.camera.data.ortho_scale = 2350
    scene.camera.data.clip_end = 10000
    scene.world = bpy.data.worlds.new("Deep space")
    scene.world.use_nodes = True
    scene.world.node_tree.nodes["Background"].inputs["Color"].default_value = (.0015, .001, .003, 1)
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 12
    scene.cycles.max_bounces = 0
    scene.render.resolution_x = 960
    scene.render.resolution_y = 960
    scene.render.resolution_percentage = 100
    scene.view_settings.view_transform = "AgX"
    # Render a preview from the likely image-facing side and a three-quarter view.
    bpy.context.preferences.filepaths.save_version = 0
    scene.render.filepath = str(BUILD / "ChaosStar-front.png")
    bpy.ops.wm.save_as_mainfile(filepath=str(BUILD / "ChaosStar.blend"))
    bpy.ops.render.render(write_still=True)
    scene.camera.location = (2800, -3800, 1200)
    scene.camera.rotation_euler = (-scene.camera.location).to_track_quat("-Z", "Y").to_euler()
    scene.render.filepath = str(BUILD / "ChaosStar-oblique.png")
    bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    bpy.ops.wm.read_factory_settings(use_empty=True)
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    if "--prepare" in args:
        corona = clean_corona()
        remove_metal_v(corona)
        soften_cloud_silhouette(corona)
        print("Final mesh cleanup", clean(corona, merge=1e-6, degenerate=1e-7))
        bpy.ops.object.select_all(action="DESELECT")
        corona.select_set(True)
        bpy.context.view_layer.objects.active = corona
        bpy.ops.export_scene.gltf(filepath=str(BUILD / "ChaosGiant-clean.glb"),
                                  export_format="GLB", use_selection=True, export_animations=False)
    else:
        corona = load_corona("ChaosGiant-clean.glb")
        material(corona)
        export(corona)
        preview()
