"""Bake Aetherguard fit variations into a guard with named Blender shape keys."""
import argparse
from pathlib import Path
import sys

import bpy
import numpy as np


def coordinates(mesh):
    xyz = np.empty((len(mesh.vertices), 3), dtype=np.float32)
    mesh.vertices.foreach_get("co", xyz.ravel())
    return xyz


def topology(mesh):
    loops = np.empty(len(mesh.loops), dtype=np.int32)
    mesh.loops.foreach_get("vertex_index", loops)
    return len(mesh.vertices), len(mesh.polygons), loops.tobytes()


def sample(armor):
    bpy.context.view_layer.update()
    live = armor.evaluated_get(bpy.context.evaluated_depsgraph_get())
    mesh = live.to_mesh()
    try:
        return coordinates(mesh), topology(mesh)
    finally:
        live.to_mesh_clear()


def player_target(armor):
    modifier = armor.modifiers.get("Aether Ore Fit")
    if modifier is None or modifier.type != "NODES" or modifier.node_group is None:
        raise ValueError("Select an armor object with the Aether Ore Fit modifier.")
    socket = next(sock for sock in modifier.node_group.interface.items_tree
                  if sock.name == "Player Limb" and sock.in_out == "INPUT")
    if hasattr(modifier, "properties"):
        return getattr(modifier.properties.inputs, socket.identifier).value
    return modifier.get(socket.identifier)


def bake_sliders(armor, slider_names=()):
    """Return the baked guard and warning lines from mixed-slider fit checks."""
    target = player_target(armor)
    if target is None or target.type != "MESH" or target == armor:
        raise ValueError("Assign the aligned body or outfit mesh as Player Limb.")
    keys = target.data.shape_keys
    if not keys or not keys.use_relative:
        raise ValueError("Player Limb needs relative Blender shape keys.")
    if keys.animation_data and (keys.animation_data.action or keys.animation_data.nla_tracks
                                or keys.animation_data.drivers):
        raise ValueError("Provide an undriven fitting copy of the target's shape keys.")
    basis = keys.reference_key
    candidates = [key for key in keys.key_blocks if key != basis and not key.mute]
    if slider_names:
        missing = set(slider_names) - {key.name for key in candidates}
        if missing:
            raise ValueError(f"Sliders are missing or muted: {', '.join(sorted(missing))}")
        candidates = [key for key in candidates if key.name in slider_names]
    if not candidates:
        raise ValueError("Player Limb has no selected, unmuted relative sliders.")

    source_values = [(key, key.value) for key in keys.key_blocks if key != basis]
    show_only = target.show_only_shape_key
    target.show_only_shape_key = False
    neutral_mesh = None
    variations = []
    warnings = []
    try:
        for key, _ in source_values:
            key.value = 0.
        bpy.context.view_layer.update()
        depsgraph = bpy.context.evaluated_depsgraph_get()
        neutral_mesh = bpy.data.meshes.new_from_object(armor.evaluated_get(depsgraph),
                                                       preserve_all_data_layers=True, depsgraph=depsgraph)
        neutral = coordinates(neutral_mesh)
        layout = topology(neutral_mesh)
        extent = max(float(np.ptp(neutral, axis=0).max()), .00001)
        epsilon = extent * .00001

        def fitted_sample():
            xyz, live_layout = sample(armor)
            if live_layout != layout:
                raise ValueError("Fit must preserve vertex order and topology across sliders.")
            if not np.isfinite(xyz).all():
                raise ValueError("Fit generated non-finite vertex coordinates.")
            return xyz

        for key in candidates:
            low, high = key.slider_min, key.slider_max
            low_factor = max(-1., low)
            high_factor = min(1., high)
            endpoints = [value for value in (high_factor, low_factor) if abs(value) > .00001]
            if not endpoints or not low <= 0 <= high:
                raise ValueError(f"{key.name}: slider range must include zero and a nonzero value.")
            factor = endpoints[0]
            key.value = factor
            delta = (fitted_sample() - neutral) / factor
            keep = float(np.abs(delta * factor).max()) > epsilon
            if len(endpoints) == 2:
                other = endpoints[1]
                key.value = other
                negative = fitted_sample()
                keep = keep or float(np.abs(negative-neutral).max()) > epsilon
                error = float(np.linalg.norm(negative-(neutral+delta*other), axis=1).max())/extent
                if error > .005:
                    warnings.append(f"{key.name}: reverse end differs from live fit by {error:.1%} of length.")
            key.value = 0.
            if keep:
                variations.append((key, delta, low_factor, high_factor))

        if len(variations) > 1:
            predicted = neutral.copy()
            for key, delta, low, high in variations:
                factor = .35 * (high if abs(high) > .00001 else low)
                key.value = factor
                predicted += delta * factor
            error = float(np.linalg.norm(fitted_sample()-predicted, axis=1).max())/extent
            if error > .005:
                warnings.append(f"Mixed-slider test differs from live fit by {error:.1%} of length.")
    except BaseException:
        if neutral_mesh is not None:
            bpy.data.meshes.remove(neutral_mesh)
        raise
    finally:
        for key, original in source_values:
            key.value = original
        target.show_only_shape_key = show_only
        bpy.context.view_layer.update()

    baked = bpy.data.objects.new(f"{armor.name} | Slider Bake", neutral_mesh)
    armor.users_collection[0].objects.link(baked)
    baked.matrix_world = armor.matrix_world
    baked["aetherguard_fit_target"] = target.name
    baked.shape_key_add(name="Basis", from_mix=False)
    for key, delta, low, high in variations:
        output_key = baked.shape_key_add(name=key.name, from_mix=False)
        output_key.slider_min = low
        output_key.slider_max = high
        output_key.data.foreach_set("co", (neutral+delta).ravel())
        output_key.value = 0.
    print(f"{baked.name}: {len(variations)} local sliders from {target.name}; "
          f"{len(candidates)-len(variations)} made no fit difference.")
    for warning in warnings:
        print(f"Fit warning: {warning}")
    return baked, warnings


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--part", help="Armor object name. Defaults to the active object.")
    parser.add_argument("--slider", action="append", default=[], help="Limit to a named target key. Repeat as needed.")
    parser.add_argument("--output", type=Path, help="Optional GLB export path.")
    args = parser.parse_args(sys.argv[sys.argv.index("--")+1:] if "--" in sys.argv else [])
    armor = bpy.data.objects.get(args.part) if args.part else bpy.context.view_layer.objects.active
    if armor is None:
        raise ValueError("Select a guard or pass its Blender object name with --part.")
    baked, _ = bake_sliders(armor, args.slider)
    bpy.ops.object.select_all(action="DESELECT")
    baked.select_set(True)
    bpy.context.view_layer.objects.active = baked
    if args.output:
        bpy.ops.export_scene.gltf(filepath=str(args.output), export_format="GLB",
                                 use_selection=True, export_morph=True, export_morph_normal=True)


if __name__ == "__main__":
    main()
