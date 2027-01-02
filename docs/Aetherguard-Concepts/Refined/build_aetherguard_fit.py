"""Build the four Aetherguard fit assets in Blender 5.2.

Run with blender -b -t 6 --python-exit-code 1 -P build_aetherguard_fit.py.
"""
from pathlib import Path
from math import cos, sin, tau

import bmesh
import bpy
import numpy as np
from mathutils import Vector

OUT = Path(__file__).resolve().parent
SOURCE = OUT.parent / "TRELLIS"
PARTS = (
    ("left-gauntlet-guard", "Left Glove", "Z"),
    ("right-gauntlet-chain-lunge", "Right Glove", "Z"),
    ("left-overshoe-guard", "Left Overshoe", "X"),
    ("right-overshoe-guard", "Right Overshoe", "X"),
)
RANGE = (0.62, 1.65)



def refine(mesh, name):
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.remove_doubles(bm, verts=list(bm.verts), dist=0.000015)
    bmesh.ops.dissolve_degenerate(bm, edges=list(bm.edges), dist=0.000005)
    if "gauntlet" in name:
        left = name.startswith("left")
        # Height of the glove edge, sampled across the generated finger openings.
        profile = (
            [(-.18, .325), (-.125, .326), (-.119, .390), (-.052, .410),
             (.018, .400), (.084, .376), (.102, .363), (.108, .200), (.197, .192)]
            if left else
            [(-.214, .137), (-.165, .157), (-.111, .189), (-.101, .309),
             (.142, .308), (.152, .271), (.220, .257)]
        )
        xs, zs = np.asarray(profile).T
        faces = []
        for face in bm.faces:
            point = face.calc_center_median()
            if point.z > np.interp(point.x, xs, zs):
                faces.append(face)
        bmesh.ops.delete(bm, geom=faces, context="FACES")
        # Open the baked cap at the forearm end while keeping the cuff's raised rim.
        cut = -.473 if left else -.477
        bmesh.ops.bisect_plane(
            bm, geom=list(bm.verts) + list(bm.edges) + list(bm.faces),
            dist=0.00003, plane_co=(0, 0, cut), plane_no=(0, 0, 1), clear_inner=True,
        )
    else:
        min_z = min(v.co.z for v in bm.verts)
        # Open the tread aperture through the baked sole. Keep the toe and heel
        # stops and the side rails, with a narrower cut where the arch pinches in.
        profiles = (
            [(-.46, .035), (-.34, .075), (-.19, .062), (.02, .062),
             (.13, .084), (.31, .116), (.40, .098), (.46, .045)]
            if name.startswith("left") else
            [(-.46, .030), (-.34, .077), (-.19, .082), (.03, .076),
             (.14, .092), (.32, .107), (.42, .096), (.47, .035)]
        )
        xs, widths = np.asarray(profiles).T
        faces = []
        for face in bm.faces:
            point = face.calc_center_median()
            if xs[0] < point.x < xs[-1] and point.z < min_z + .092:
                if abs(point.y) < np.interp(point.x, xs, widths):
                    faces.append(face)
        bmesh.ops.delete(bm, geom=faces, context="FACES")
    seen = set()
    tiny = []
    for vertex in bm.verts:
        if vertex in seen:
            continue
        seen.add(vertex)
        stack = [vertex]
        island = []
        while stack:
            current = stack.pop()
            island.append(current)
            for edge in current.link_edges:
                other = edge.other_vert(current)
                if other not in seen:
                    seen.add(other)
                    stack.append(other)
        if len(island) < 21:
            tiny.extend(island)
    if tiny:
        bmesh.ops.delete(bm, geom=tiny, context="VERTS")
    rim = [vertex for vertex in bm.verts if vertex.is_boundary]
    if rim:
        bmesh.ops.smooth_vert(bm, verts=rim, factor=.32, use_axis_x=True, use_axis_y=True, use_axis_z=True)
    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
    bm.to_mesh(mesh)
    bm.free()
    mesh.validate()
    mesh.update()


class FitGraph:
    """Build nodes and wire constant values or sockets with the same helpers."""

    def __init__(self, axis):
        self.axis = axis
        self.slot = "XYZ".index(axis)
        self.tree = tree = bpy.data.node_groups.new(f"Aetherguard Fit {axis}", "GeometryNodeTree")
        tree.description = "Rest-to-target bounds deformation with high-frequency detail retention."
        tree.is_modifier = True
        self.level = 0
        self.rows = {}
        for name, kind, default, desc in (
            ("Geometry", "NodeSocketGeometry", None, "Cleaned armor mesh with original UVs."),
            ("Rest Limb", "NodeSocketObject", None, "Reference sizing envelope, in the armor rest alignment."),
            ("Player Limb", "NodeSocketObject", None, "Aligned, isolated player glove, hand, boot or spacesuit mesh."),
            ("Fit", "NodeSocketFloat", 1.0, "Blend from original geometry to the fitted shape."),
            ("Detail Retention", "NodeSocketFloat", .75, "Retain the depth of small surface details as the ore resizes."),
            ("Clearance", "NodeSocketFloat", 0., "Additional transverse clearance as a fraction of the target span."),
        ):
            sock = tree.interface.new_socket(name=name, in_out="INPUT", socket_type=kind)
            sock.description = desc
            if default is not None:
                sock.min_value, sock.max_value, sock.default_value = 0.0, (.2 if name == "Clearance" else 1.0), default
        tree.interface.new_socket(name="Geometry", in_out="OUTPUT", socket_type="NodeSocketGeometry")
        self.input = self.node("NodeGroupInput", "Fit controls").outputs
        self.position = self.node("GeometryNodeInputPosition", "Armor position").outputs["Position"]

    def node(self, kind, label=""):
        n = self.tree.nodes.new(kind)
        n.label = label
        row = self.rows.get(self.level, 0)
        self.rows[self.level] = row + 1
        n.location = (self.level * 235, row * -157)
        return n

    def bind(self, target, source):
        if isinstance(source, bpy.types.NodeSocket):
            self.tree.links.new(source, target)
        else:
            target.default_value = source

    def math(self, operation, a, b):
        n = self.node("ShaderNodeMath")
        n.operation = operation
        self.bind(n.inputs[0], a)
        self.bind(n.inputs[1], b)
        return n.outputs[0]

    def vector(self, operation, a, b):
        n = self.node("ShaderNodeVectorMath")
        n.operation = operation
        self.bind(n.inputs[0], a)
        self.bind(n.inputs["Scale"] if operation == "SCALE" else n.inputs[1], b)
        return n.outputs[0]

    def combine(self, *values):
        n = self.node("ShaderNodeCombineXYZ")
        for pin, value in zip(n.inputs, values):
            self.bind(pin, value)
        return n.outputs[0]

    def lerp(self, a, b, t):
        return self.vector("ADD", a, self.vector("SCALE", self.vector("SUBTRACT", b, a), t))

    def profile(self, name, level):
        self.level = level
        info = self.node("GeometryNodeObjectInfo", name)
        info.transform_space = "RELATIVE"
        self.bind(info.inputs["Object"], self.input[name])
        bounds = self.node("GeometryNodeBoundBox", f"{name} bounds")
        self.bind(bounds.inputs["Geometry"], info.outputs["Geometry"])
        low, high = bounds.outputs["Min"], bounds.outputs["Max"]
        center = self.vector("SCALE", self.vector("ADD", low, high), .5)
        size = self.vector("SUBTRACT", high, low)
        count = self.node("GeometryNodeAttributeDomainSize")
        count.component = "MESH"
        self.bind(count.inputs["Geometry"], info.outputs["Geometry"])
        valid = self.math("GREATER_THAN", count.outputs["Point Count"], 3)
        extent = self.node("ShaderNodeSeparateXYZ")
        self.bind(extent.inputs[0], size)
        for dimension in extent.outputs:
            valid = self.math("MULTIPLY", valid, self.math("GREATER_THAN", dimension, .00001))
        return center, size, valid

    def build(self):
        center_r, size_r, valid_r = self.profile("Rest Limb", 1)
        center_t, size_t, valid_t = self.profile("Player Limb", 2)
        self.level = 3
        clearance = self.math("ADD", 1., self.input["Clearance"])
        transverse = [clearance] * 3
        transverse[self.slot] = 1.
        padded = self.vector("MULTIPLY", size_t, self.combine(*transverse))
        ratios = self.vector("DIVIDE", padded, self.vector("MAXIMUM", size_r, (.00001,) * 3))
        scaled = self.vector("MINIMUM", self.vector("MAXIMUM", ratios, (RANGE[0],) * 3),
                             (RANGE[1],) * 3)
        fit = self.math("MULTIPLY", self.input["Fit"], self.math("MULTIPLY", valid_r, valid_t))
        scale = self.lerp((1., 1., 1.), scaled, fit)
        offset = self.vector("SCALE", self.vector("SUBTRACT", center_t, center_r), fit)
        self.level = 4
        move = self.node("GeometryNodeTransform", "Center on rest limb")
        self.bind(move.inputs["Geometry"], self.input["Geometry"])
        self.bind(move.inputs["Translation"], self.vector("SCALE", center_r, -1.))
        self.level = 5
        resize = self.node("GeometryNodeTransform", "Resize the ore shell")
        self.bind(resize.inputs["Geometry"], move.outputs["Geometry"])
        self.bind(resize.inputs["Scale"], scale)
        self.bind(resize.inputs["Translation"], self.vector("ADD", center_r, offset))
        self.level = 6
        attribute = self.node("GeometryNodeInputNamedAttribute", "Original fine detail")
        attribute.data_type = "FLOAT_VECTOR"
        attribute.inputs["Name"].default_value = "aetherguard_fit_detail"
        correction = self.vector("MULTIPLY", attribute.outputs["Attribute"],
                                 self.vector("SUBTRACT", (1., 1., 1.), scale))
        preserve = self.node("GeometryNodeSetPosition", "Restore local surface relief")
        self.bind(preserve.inputs["Geometry"], resize.outputs["Geometry"])
        self.bind(preserve.inputs["Offset"], self.vector("SCALE", correction, self.input["Detail Retention"]))
        output = self.node("NodeGroupOutput")
        self.bind(output.inputs["Geometry"], preserve.outputs["Geometry"])
        return self.tree

def materials():
    specs = (
        ("Aether Ore - Brushed", (.28, .31, .35, 1), .75, .37, 0.0),
        ("Aether Ore - Edge", (.44, .48, .53, 1), .79, .26, 0.0),
        ("Hatch and Strap Recess", (.025, .033, .042, 1), .26, .48, 0.0),
        ("Cyan Aether Inlay", (.02, .68, .85, 1), .32, .29, 2.4),
    )
    result = []
    for name, color, metal, roughness, emission in specs:
        mat = bpy.data.materials.new(name)
        mat.diffuse_color = color
        mat.use_nodes = True
        shader = mat.node_tree.nodes.get("Principled BSDF")
        shader.inputs["Base Color"].default_value = color
        shader.inputs["Metallic"].default_value = metal
        shader.inputs["Roughness"].default_value = roughness
        shader.inputs["Emission Color"].default_value = color
        shader.inputs["Emission Strength"].default_value = emission
        result.append(mat)
    return result


class SurfaceDetails:
    """Conform modeled details to the refined shell before the fit modifier."""

    def __init__(self, armor, foot):
        from mathutils.bvhtree import BVHTree

        mesh = armor.data
        self.tree = BVHTree.FromPolygons([v.co for v in mesh.vertices],
                                        [p.vertices[:] for p in mesh.polygons], all_triangles=False)
        self.foot = foot
        self.points = []
        self.faces = []
        self.indices = []

    def point(self, u, v, lift):
        start = (u, v, 1.5) if self.foot else (u, -1.5, v)
        direction = Vector((0, 0, -1) if self.foot else (0, 1, 0))
        hit, _, _, _ = self.tree.ray_cast(Vector(start), direction, 2.5)
        if hit is None:
            return None
        point = hit - direction * lift
        self.points.append(tuple(point))
        return len(self.points) - 1

    def face(self, ids, material):
        if None not in ids:
            self.faces.append(ids)
            self.indices.append(material)

    def plate(self, u, v, w, h, lift=.009, bevel=.65, material=0):
        shape = ((-1, -.55), (-.66, -1), (.62, -1), (1, -.55),
                 (1, .57), (.65, 1), (-.63, 1), (-1, .57))
        rings = []
        for factor, depth in ((1.0, .0008), (.95, lift * bevel), (.77, lift)):
            rings.append([self.point(u+x*w*factor, v+y*h*factor, depth) for x, y in shape])
        center = self.point(u, v, lift)
        if any(point is None for ring in rings for point in ring) or center is None:
            return
        for outer, inner, trim in zip(rings, rings[1:], (2, 1)):
            for i in range(8):
                j = (i + 1) % 8
                self.face((outer[i], outer[j], inner[j], inner[i]), trim)
        for i in range(8):
            self.face((rings[-1][i], rings[-1][(i + 1) % 8], center), material)

    def line(self, points, width, lift, material):
        for (u, v), (x, y) in zip(points, points[1:]):
            length = ((x-u)**2 + (y-v)**2)**.5
            if length < .00001:
                continue
            steps = max(2, round(length / .007))
            side_u, side_v = -(y-v) / length * width, (x-u) / length * width
            last = None
            for step in range(steps + 1):
                t = step / steps
                a, b = u + (x-u)*t, v + (y-v)*t
                rim = (self.point(a+side_u, b+side_v, lift),
                       self.point(a-side_u, b-side_v, lift))
                if last is not None:
                    self.face((last[0], last[1], rim[1], rim[0]), material)
                last = rim

    def append(self, armor, palette):
        used = sorted({i for face in self.faces for i in face})
        new_index = {old: index for index, old in enumerate(used)}
        detail = bpy.data.meshes.new(f"{armor.name} authored inlays and plates")
        detail.from_pydata([self.points[i] for i in used], [],
                           [[new_index[i] for i in face] for face in self.faces])
        if not len(detail.polygons):
            raise RuntimeError(f"No authored details on {armor.name}")
        for mat in palette:
            detail.materials.append(mat)
        for poly, index in zip(detail.polygons, self.indices):
            poly.material_index = index
        obj = bpy.data.objects.new(detail.name, detail)
        bpy.context.collection.objects.link(obj)
        bpy.ops.object.select_all(action="DESELECT")
        obj.select_set(True)
        armor.select_set(True)
        bpy.context.view_layer.objects.active = armor
        bpy.ops.object.join()
        return len(self.faces)


def restore_details(armor, name, palette):
    foot = "overshoe" in name
    left = name.startswith("left")
    details = SurfaceDetails(armor, foot)
    if foot:
        # Runes trace the central instep spine, following its slope.
        for x, shape in ((-.055, ((0,0), (.026,.024), (.047,-.002), (.029,-.019), (.055,-.035))),
                         (.022, ((0,-.024), (.022,.012), (.048,.027), (.042,-.007), (.063,-.027))),
                         (.10, ((0,.017), (.021,-.012), (.049,.013)))):
            details.line([(x+a,b) for a,b in shape], .0031, .0022, 3)
    else:
        # Articulated bevels for the four knuckles. A separate shell break
        # remains over each finger joint instead of a single broad plate.
        knuckles = (
            ((-.139,.261,.020,.028),(-.093,.278,.023,.031),
             (-.020,.282,.027,.034),(.052,.265,.025,.031))
            if left else
            ((-.054,.194,.025,.037),(.020,.187,.029,.039),
             (.099,.174,.030,.036),(.178,.161,.022,.032))
        )
        for x, z, w, h in knuckles:
            details.plate(x, z, w, h, .012)
        center_x = -.022 if left else .038
        for z in (.005, .078):
            details.line([(center_x-.027,z+.009),(center_x-.011,z+.026),
                          (center_x+.007,z+.003),(center_x-.009,z-.010),
                          (center_x+.017,z-.027)], .0031, .0026, 3)
        if left:
            for z,w in ((-.176,.055),(-.273,.056),(-.366,.045)):
                details.plate(-.014,z,w,.030,.008)
        else:
            # Closed grapple cassette and inset status marks follow the right bracer.
            x, z = .009, -.333
            details.plate(x,z,.053,.088,.013,material=2)
            details.plate(x,z,.032,.060,.018,material=0)
            for side in (-1, 1):
                details.line([(x+side*.061,z-.053),(x+side*.074,z-.020),
                              (x+side*.074,z+.032),(x+side*.060,z+.058)], .0030,.0030,3)
    return details.append(armor, palette)


def target_objects(armor, axis, label, collection):
    primary = "XYZ".index(axis)
    other = [i for i in range(3) if i != primary]
    xyz = np.array([tuple(v.co) for v in armor.data.vertices])
    low, high = np.quantile(xyz[:, primary], (.015, .985))
    span = high-low
    points, faces = [], []
    for i in range(25):
        u = i/24
        a = low + span*u
        distance = np.abs(xyz[:, primary] - a)
        section = xyz[distance <= max(.055*span, np.sort(distance)[80])]
        extent = np.quantile(section[:, other], (.07, .93), axis=0)
        center = extent.mean(axis=0)
        radius = np.maximum((extent[1]-extent[0]) * .34, .018)
        for j in range(16):
            angle = tau*j/16
            pos = [0., 0., 0.]
            pos[primary] = a
            pos[other[0]] = center[0] + radius[0]*cos(angle)
            pos[other[1]] = center[1] + radius[1]*sin(angle)
            points.append(pos)
            if i:
                previous = (i-1)*16
                ring = i*16
                next_j = (j+1)%16
                faces.append((previous+j, previous+next_j, ring+next_j, ring+j))
    model = bpy.data.meshes.new(f"{label} Fit Reference")
    model.from_pydata(points, [], faces)
    rest = bpy.data.objects.new(f"{label} | Rest Limb", model)
    target = bpy.data.objects.new(f"{label} | Player Limb", model.copy())
    for obj in (rest, target):
        collection.objects.link(obj)
        obj.location = armor.location
        obj.display_type = "WIRE"
        obj.hide_render = True
        obj.hide_set(True)
    target.shape_key_add(name="Basis")
    compact = target.shape_key_add(name="Compact", from_mix=False)
    heavy = target.shape_key_add(name="Heavy Spacesuit", from_mix=False)
    for key, scale in ((compact, (.82,.80,.86)), (heavy,(1.21,1.38,1.19))):
        for vertex in key.data:
            vertex.co = Vector([a*b for a,b in zip(vertex.co, scale)])
    compact.value = heavy.value = 0.0
    return rest, target


def build_shape_carrier(mesh):
    coords = np.empty(len(mesh.vertices)*3, np.float32)
    mesh.vertices.foreach_get("co", coords)
    coords = coords.reshape(-1, 3)
    edges = np.empty(len(mesh.edges)*2, np.int32)
    mesh.edges.foreach_get("vertices", edges)
    edges = edges.reshape(-1,2)
    a = edges.ravel()
    b = edges[:,::-1].ravel()
    degree = np.bincount(a, minlength=len(coords))
    valid = degree > 0
    smooth = coords.copy()
    for _ in range(6):
        total = np.stack([np.bincount(a, smooth[b,i], minlength=len(coords)) for i in range(3)], axis=1)
        smooth[valid] = .55*smooth[valid] + .45*total[valid]/degree[valid,None]
    field = mesh.attributes.new("aetherguard_fit_detail", "FLOAT_VECTOR", "POINT")
    field.data.foreach_set("vector", (coords-smooth).ravel())


def evaluated(armor):
    bpy.context.view_layer.update()
    evaluated = armor.evaluated_get(bpy.context.evaluated_depsgraph_get())
    mesh = evaluated.to_mesh()
    try:
        pos = np.empty(len(mesh.vertices)*3, dtype=np.float32)
        mesh.vertices.foreach_get("co", pos)
        uv = np.empty(len(mesh.uv_layers.active.uv)*2, dtype=np.float32)
        mesh.uv_layers.active.uv.foreach_get("vector", uv)
        return pos.reshape(-1,3), uv
    finally:
        evaluated.to_mesh_clear()


def fit_settings(armor):
    modifier = armor.modifiers["Aether Ore Fit"]
    values = modifier.properties.inputs if hasattr(modifier, "properties") else modifier
    sockets = {sock.name: sock.identifier for sock in modifier.node_group.interface.items_tree
               if sock.item_type == "SOCKET" and sock.in_out == "INPUT"}
    return values, sockets


def set_input(values, sockets, name, value):
    identifier = sockets[name]
    if hasattr(values, identifier):
        getattr(values, identifier).value = value
    else:
        values[identifier] = value


def verify(armor, rest_limb, target):
    values, sockets = fit_settings(armor)
    set_input(values, sockets, "Rest Limb", rest_limb)
    set_input(values, sockets, "Player Limb", target)
    armor.update_tag()
    rest, uv = evaluated(armor)
    set_input(values, sockets, "Fit", 0.)
    armor.update_tag()
    bypass, _ = evaluated(armor)
    assert np.allclose(rest, bypass, atol=1e-6), f"{armor.name}: identity drift"
    set_input(values, sockets, "Fit", 1.)
    log = []
    for shape, larger in (("Compact", False), ("Heavy Spacesuit", True)):
        key = target.data.shape_keys.key_blocks[shape]
        key.value = 1.
        armor.update_tag()
        fitted, fitted_uv = evaluated(armor)
        assert np.array_equal(uv, fitted_uv) and np.isfinite(fitted).all()
        scale = np.ptp(fitted, axis=0)/np.ptp(rest, axis=0)
        assert ((scale > 1.11) if larger else (scale < .93)).all(), (armor.name, shape, scale)
        # The ore silhouette moves, while its fine-detail residual stays adjustable.
        set_input(values, sockets, "Detail Retention", 0.)
        armor.update_tag()
        no_detail, _ = evaluated(armor)
        assert np.max(np.abs(fitted-no_detail)) > .0001
        set_input(values, sockets, "Detail Retention", .75)
        key.value = 0.
        armor.update_tag()
        log.append(f"{shape} XYZ {', '.join(f'{x:.3f}' for x in scale)}")
    set_input(values, sockets, "Clearance", .10)
    armor.update_tag()
    roomy, roomy_uv = evaluated(armor)
    ratio = np.ptp(roomy, axis=0)/np.ptp(rest, axis=0)
    axial = "XYZ".index(armor.modifiers["Aether Ore Fit"].node_group.name[-1])
    assert abs(ratio[axial]-1.0) < 1e-5 and min(np.delete(ratio, axial)) > 1.075
    assert np.array_equal(uv, roomy_uv)
    set_input(values, sockets, "Clearance", 0.)
    set_input(values, sockets, "Player Limb", None)
    armor.update_tag()
    assert np.allclose(rest, evaluated(armor)[0], atol=1e-6), f"{armor.name}: missing-target fallback"
    set_input(values, sockets, "Player Limb", target)
    armor.update_tag()
    assert np.allclose(rest, evaluated(armor)[0], atol=1e-6), f"{armor.name}: neutral restore"
    return "; ".join(log)


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.unit_settings.system = "METRIC"
    palette = materials()
    groups = {axis: FitGraph(axis).build() for axis in ("X", "Z")}
    fit_collection = bpy.data.collections.new("Player limb fitting targets")
    bpy.context.scene.collection.children.link(fit_collection)
    for index, (name, label, axis) in enumerate(PARTS):
        bpy.ops.import_scene.gltf(filepath=str(SOURCE / f"{name}.glb"))
        armor = next(obj for obj in bpy.context.selected_objects if obj.type == "MESH")
        armor.name = label
        bpy.context.view_layer.objects.active = armor
        bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
        initial_count = len(armor.data.polygons)
        refine(armor.data, name)
        cleaned_count = len(armor.data.polygons)
        details = restore_details(armor, name, palette)
        build_shape_carrier(armor.data)
        armor.location = ((index % 2)*1.45, 0., -(index//2)*1.08)
        rest, target = target_objects(armor, axis, label, fit_collection)
        modifier = armor.modifiers.new("Aether Ore Fit", "NODES")
        modifier.node_group = groups[axis]
        armor["rest_limb"] = rest.name
        armor["preset_limb"] = target.name
        print(f"Evaluating {label} fitting tests...", flush=True)
        sizes = verify(armor, rest, target)
        print(f"{label}: {initial_count} input, {cleaned_count} cleaned, {details} authored faces. {sizes}", flush=True)

        # Export one neutral fitted GLB in local coordinates, retaining the material UVs.
        layout = armor.location.copy()
        armor.location = rest.location = target.location = (0,0,0)
        bpy.ops.object.select_all(action="DESELECT")
        armor.select_set(True)
        bpy.context.view_layer.objects.active = armor
        bpy.context.view_layer.update()
        bpy.ops.export_scene.gltf(filepath=str(OUT/f"{name}-refined.glb"), use_selection=True,
                                 export_apply=True, export_format="GLB", export_yup=True)
        armor.location = rest.location = target.location = layout
    bpy.ops.object.select_all(action="DESELECT")
    right = bpy.data.objects["Right Glove"]
    right.select_set(True)
    bpy.context.view_layer.objects.active = right
    for area in bpy.context.screen.areas:
        if area.type == "VIEW_3D":
            area.spaces.active.region_3d.view_distance = 4.2
            area.spaces.active.region_3d.view_location = (.71,0,-.50)
            from mathutils import Euler
            area.spaces.active.region_3d.view_rotation = Euler((1.45,0,.12)).to_quaternion()
            area.spaces.active.shading.color_type = "MATERIAL"
        if area.type == "PROPERTIES":
            area.spaces.active.context = "MODIFIER"
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.file.pack_all()
    bpy.ops.wm.save_as_mainfile(filepath=str(OUT / "Aetherguard-Fit.blend"))


if __name__ == "__main__":
    main()














