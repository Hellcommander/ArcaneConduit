r"""Blender stage of an Flux creature build from a ChatGPT source GLB (rig + 4 actions).

Generalised from ArcaneConduit/assets/ArcaneSummons/actor.py (the Stone Golem route, proven in game):
writes the inputs that the assembler (summon_creature_stage.py, after assets/ArcaneSummons/golem.py)
turns into a Starfield creature:

  <out>/Actor/Meshes/Actors/<Name>/CharacterAssets/skeleton.rig
  <out>/Actor/Meshes/Actors/<Name>/Mesh/<Name>_Body/<Name>_Body.nif   (+ geometries\*.mesh, one shape per material)
  <out>/Actor/skeleton_bones.nif
  <out>/Bank/<Key>.af        Idle Walk Run Back Attack Cast Hit Left Right Left180 Right180 Left30 Right30 Death Rise

Source conventions (ChatGPT handoff): metres, Z up, forward -Y, root bone 'Root' stationary, hips 'C_Hips',
four actions <prefix>_Idle/_Walk|_Glide/_Run|_Surge/_Cast at 30 fps, a stray default 'Icosphere' mesh.
Root travel is added here (the engine moves creatures by Root motion), at the given speeds.

    blender -b --factory-startup --python-exit-code 1 -P summon_glb_actor.py -- --glb X.glb --name FluxFrostEnt \
        --out Build/FluxCreatures/FluxFrostEnt --walk 0.575 --run 1.27 --mat-dir Materials\FluxCreatures

No rendering. Material paths are set to <mat-dir>\<glb stem>_<material>.mat, the names unity2sf writes.
"""
from pathlib import Path
import bpy, math, sys, json, argparse
from mathutils import Matrix, Vector

argv = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
ap = argparse.ArgumentParser()
ap.add_argument('--glb', required=True)
ap.add_argument('--name', required=True)
ap.add_argument('--out', required=True)
ap.add_argument('--walk', type=float, required=True, help='walk/glide speed m/s')
ap.add_argument('--run', type=float, required=True, help='run/surge speed m/s')
ap.add_argument('--mat-dir', default=r'Materials\FluxCreatures')
args = ap.parse_args(argv)

root = next(p for p in Path(__file__).resolve().parents if (p / 'sfpaths.py').is_file())
name = args.name
glb = Path(args.glb)
out = Path(args.out)
dest = out / 'Actor/Meshes/Actors' / name
chars = dest / 'CharacterAssets'
chars.mkdir(parents=True, exist_ok=True)
bank = out / 'Bank'
bank.mkdir(parents=True, exist_ok=True)
sys.path[:0] = [str(root / 'SFMAG/tools/blender'), str(root / 'SFMAG/tools')]
from _bootstrap import bootstrap, enable_sf_animation_io

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.preferences.filepaths.save_version = 0
bootstrap(str(out / 'Actor'), str(root / 'Data'))
enable_sf_animation_io()
from API import AnimConverter
from _creature_rig import stamp_starfield_rig_props, export_skeleton_nif, _addon, revert_blender_side_names
from _mesh_ops import set_material_path, prep_for_export
from _hydromeycel_anim import _patch_load_from_blender
import bmesh

scene = bpy.context.scene
scene.render.fps = 30
bpy.ops.import_scene.gltf(filepath=str(glb))
arm = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
for o in list(bpy.data.objects):
    if o.type == 'MESH' and not any(m.type == 'ARMATURE' for m in o.modifiers) and o.parent != arm:
        bpy.data.objects.remove(o, do_unlink=True)              # the stray default Icosphere
bodies = [o for o in bpy.data.objects if o.type == 'MESH']
assert bodies, 'no skinned body mesh'
for o in list(bpy.data.objects):
    if o not in bodies and o is not arm:
        bpy.data.objects.remove(o, do_unlink=True)
actions = {a.name: a for a in bpy.data.actions}
def pick(*suffixes):
    for a in actions:
        if any(a.endswith('_' + s) for s in suffixes):
            return a
    raise SystemExit(f'no action ending in {suffixes}: {list(actions)}')
src = dict(Idle=pick('Idle'), Walk=pick('Walk', 'Glide'), Run=pick('Run', 'Surge'), Cast=pick('Cast'))


def activate(ob):
    bpy.ops.object.select_all(action='DESELECT')
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob


# Bake object transforms (glTF import parents the meshes to the armature with a world matrix).
arm.animation_data_clear()
for o in bodies:
    activate(o)
    mat = o.matrix_world.copy()
    o.parent = None
    o.matrix_world = mat
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
activate(arm)
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

# One body object: join, then split per material with bmesh copies (Blender 5.2 separate() bug).
activate(bodies[0])
for o in bodies[1:]:
    o.select_set(True)
if len(bodies) > 1:
    bpy.ops.object.join()
mesh = bpy.context.view_layer.objects.active
for mod in list(mesh.modifiers):
    if mod.type == 'ARMATURE':
        mesh.modifiers.remove(mod)
renames = revert_blender_side_names(arm, mesh)
for act in bpy.data.actions:
    for layer in act.layers:
        for strip in layer.strips:
            for bag in strip.channelbags:
                for fc in bag.fcurves:
                    for old, new in renames:
                        fc.data_path = fc.data_path.replace('"' + old + '"', '"' + new + '"')
arm.name = name + 'Actor'
arm.matrix_world = Matrix.Identity(4)
for pb in arm.pose.bones:
    pb.matrix_basis.identity()

# Face game forward: source forward is -Y; turn the mesh and every bone but Root by 180 degrees (as actor.py).
# Object-level turn, baked into both (EditBone.transform left the bones unturned on these GLB rigs: the rig
# kept the source -Y head while the mesh faced +Y, 2026-12-14). Root is reset to its canonical rest below.
for ob in (arm, mesh):
    ob.rotation_mode = 'XYZ'
    ob.rotation_euler = (0.0, 0.0, math.pi)
    activate(ob)
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=False)
activate(arm)
bpy.ops.object.mode_set(mode='EDIT')
eb = arm.data.edit_bones
assert eb['C_Head'].head.y > 0 or eb['C_Hips'].head.y >= eb['C_Head'].head.y - 1.0, 'turn not applied'


def bone(k, p, q, parent=None):
    b = eb.new(k)
    b.head = p; b.tail = q; b.use_deform = False
    b.parent = parent
    return b


hips = eb['C_Hips']
hip_z = hips.head.z
base = bone(name + '_mrRigRoot', (0, 0, 0), (-.08, 0, 0))
r = eb['Root']
r.head = (0, 0, 0); r.tail = (-.08, 0, 0); r.roll = 0; r.parent = base; r.use_deform = False
com = bone('COM', (0, 0, hip_z), (0, .12, hip_z), r)
hips.parent = com
bone('CharacterBumper', (0, 0, .02), (0, .14, .02), base)
bone('CharacterController', (0, 0, 0), (0, 0, .12), base)
bpy.ops.object.mode_set(mode='OBJECT')
bpy.ops.object.mode_set(mode='EDIT')
donor = AnimConverter.ImportRig(str(root / 'Data/Meshes/Actors/Burrowback/CharacterAssets/skeleton.rig'))
stamp = stamp_starfield_rig_props(arm, donor)
rig = chars / 'skeleton.rig'
AnimConverter.ExportRig(arm, str(rig))
bpy.ops.object.mode_set(mode='OBJECT')
assert rig.stat().st_size > 0
_, addon = _addon()
addon.RegisterSkeleton(name.lower(), addon.CreateArmatureDict(arm, []), overwrite=True)
export_skeleton_nif(arm, out / 'Actor/skeleton_bones.nif')

# Body: re-attach to the armature, one piece per material, one .mat per piece.
mod = mesh.modifiers.new('Armature', 'ARMATURE')
mod.object = arm
mesh.parent = arm


def keep_faces(obj, mask):
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bm.faces.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if not mask[f.index]], context='FACES')
    bm.to_mesh(obj.data)
    bm.free()
    obj.data.update()


mats = list(mesh.data.materials)
idx = [p.material_index for p in mesh.data.polygons]
used = sorted(set(idx))
pieces = []
for u in used[:-1]:
    part = mesh.copy(); part.data = mesh.data.copy()
    for coll in mesh.users_collection:
        coll.objects.link(part)
    keep_faces(part, [i == u for i in idx])
    pieces.append((part, u))
keep_faces(mesh, [i == used[-1] for i in idx])
pieces.append((mesh, used[-1]))
report = {'stamp': stamp, 'pieces': []}
for part, u in pieces:
    mname = mats[u].name if u < len(mats) and mats[u] else 'default'
    part.data.materials.clear()
    part.data.materials.append(mats[u] if u < len(mats) else None)
    part.data.polygons.foreach_set('material_index', [0] * len(part.data.polygons))
    part.name = f'{name}_{mname}'
    path = fr'{args.mat_dir}\{glb.stem}_{mname}.mat'
    set_material_path(part, path)
    prep_for_export(part)
    report['pieces'].append([part.name, len(part.data.vertices), path])
# One NIF per piece, each exported the proven single-mesh way (actor.py: the mesh alone, parented to the
# armature, Armature modifier on). An ExportScene-empty multi-mesh export wrote skin transforms that do not
# match the skeleton (2026-12-14). summon_creature_stage.py merges the parts (kitten_part_merge.merge).
body_dir = dest / 'Mesh' / (name + '_Body')
parts_dir = body_dir / 'parts'
parts_dir.mkdir(parents=True, exist_ok=True)
for i, (part, _u) in enumerate(pieces):
    part.parent = arm
    bpy.ops.object.select_all(action='DESELECT')
    part.select_set(True)
    bpy.context.view_layer.objects.active = part
    pnif = parts_dir / f'{i:02d}.nif'
    res = bpy.ops.export_scene.custom_nif(filepath=str(pnif), max_border=0., export_sf_mesh_hash_result=True,
                                           use_internal_geom_data=False, WEIGHTS=True)
    assert 'FINISHED' in res and pnif.is_file(), (part.name, res)
from bundle_fixup import fix_bundle
print('BODY', fix_bundle(out / 'Actor', move=False))

# Clip bank (actor.py's 15 keys), from the four source actions.
activate(arm)
bpy.ops.object.mode_set(mode='EDIT')
back = AnimConverter.ImportRig(str(rig))
stamp_starfield_rig_props(arm, back)
bpy.ops.object.mode_set(mode='OBJECT')
_patch_load_from_blender()
scene.frame_start = 0
arm.animation_data_create()
arm.sf_anim_props.is_anim = True


def clip(key, source, n=None, speed=0., yaw=0., part=1.0):
    act = actions[src[source]].copy()
    act.name = 'SF_' + key
    act.use_fake_user = True
    f0, f1 = act.frame_range
    span = (f1 - f0) * part
    n = n or max(2, round(span))
    for layer in act.layers:
        for strip in layer.strips:
            for bag in strip.channelbags:
                for fc in list(bag.fcurves):
                    if '"Root"' in fc.data_path:
                        bag.fcurves.remove(fc)            # Root travel is written below
                        continue
                    for p in fc.keyframe_points:
                        u = (p.co.x - f0) / span
                        p.co.x = (1 - u if key == 'Back' else u) * n
                        p.handle_left.x = p.handle_right.x = p.co.x
                        p.interpolation = 'LINEAR'
                    fc.update()
    arm.animation_data.action = act
    if act.slots:
        arm.animation_data.action_slot = act.slots[0]
    scene.frame_end = n
    pb = arm.pose.bones['Root']
    dist = speed * n / 30.
    for i in range(n + 1):
        u = i / n
        if key in ('Death', 'Rise'):
            a = u if key == 'Death' else 1 - u
            a = a * a * (3 - 2 * a)
            hb = arm.pose.bones['C_Hips']
            hb.rotation_mode = 'XYZ'
            hb.rotation_euler.x = math.radians(80 * a)
            hb.location = hb.bone.matrix_local.to_3x3().inverted() @ Vector((0, -.2 * a, -.45 * hip_z * a))
            hb.keyframe_insert('rotation_euler', frame=i)
            hb.keyframe_insert('location', frame=i)
        # The exported Root track comes out with this vector's sign flipped; the game (and the installed golem's
        # walkforward, +1.06 m) wants +Y travel, so write -dist here.
        pb.location = pb.bone.matrix_local.to_3x3().inverted() @ Vector((0, -dist * u, 0))
        pb.rotation_mode = 'XYZ'
        pb.rotation_euler = (0, 0, math.radians(yaw) * u)
        pb.keyframe_insert('location', frame=i)
        pb.keyframe_insert('rotation_euler', frame=i)
    arm.sf_anim_props.anim_name = key
    target = bank / (key + '.af')
    AnimConverter.ExportAnimation(str(target), arm, str(rig))
    assert target.stat().st_size > 0
    report.setdefault('clips', {})[key] = [n, round(dist, 3)]
    print('CLIP', key, n, round(dist, 3), target.stat().st_size)


clip('Idle', 'Idle')
clip('Walk', 'Walk', speed=args.walk)
clip('Run', 'Run', speed=args.run)
clip('Back', 'Walk', speed=-.8 * args.walk)
clip('Attack', 'Cast', part=.6)
clip('Cast', 'Cast')
clip('Hit', 'Idle', n=8, part=.1)
for k, yaw, n in [('Left', 90, 23), ('Right', -90, 23), ('Left180', 180, 32), ('Right180', -180, 32),
                  ('Left30', 30, 14), ('Right30', -30, 14)]:
    clip(k, 'Walk', n=n, yaw=yaw)
clip('Death', 'Idle', n=37, part=.4)
clip('Rise', 'Idle', n=42, part=.4)
arm.animation_data.action = bpy.data.actions['SF_Idle']
scene.frame_end = report['clips']['Idle'][0]
scene.frame_set(0)
(out / 'actor_report.json').write_text(json.dumps(report, indent=1))
bpy.ops.wm.save_as_mainfile(filepath=str(out / (name + '.blend')))
print('DONE', name)
