"""Assemble Dragon rig, supports, linked sections and an editable 30 Hz swim cycle."""
import bpy,math,json
from pathlib import Path
from mathutils import Vector
base=Path(__file__).parent/'output/livingships_task3'
offsets=json.loads((base/'dragon_offsets_game_m.json').read_text())
bpy.ops.wm.read_factory_settings(use_empty=True)
scene=bpy.context.scene
scene.render.fps=30
scene.frame_start=1
scene.frame_end=120
previous=None
for i,(name,offset) in enumerate(offsets.items()):
    spec=json.loads((base/(name+'.skeleton.json')).read_text())
    pos={s['name']:Vector(offset)+Vector(s['pos']) for s in spec['sockets']}
    if previous is not None:
        assert (previous-pos['Link_Front']).length<.01
    previous=pos.get('Link_Rear')
    section=bpy.data.objects.new(name+'_Pivot',None)
    scene.collection.objects.link(section)
    section.location=pos.get('Link_Front',Vector(offset))
    before=set(scene.objects)
    bpy.ops.import_scene.gltf(filepath=str(base/(name+'_rigged.glb')))
    if i==0:bpy.ops.import_scene.gltf(filepath=str(base/(name+'_supports.glb')))
    objects=set(scene.objects)-before
    arm=next(o for o in objects if o.type=='ARMATURE')
    arm.name=name
    for o in objects:
        if o.parent is None:
            o.parent=section
            o.location+=Vector(offset)-section.location
    if i:
        p=last.location.copy()
        section.parent=last
        section.location-=last_world
    last=section
    bpy.context.view_layer.update()
    last_world=section.matrix_world.translation.copy()
    for frame in range(1,122):
        phase=math.tau*(frame-1)/120
        if i:
            section.rotation_euler.z=.085*math.sin(phase-.85*i)
            section.keyframe_insert('rotation_euler',index=2,frame=frame)
        for bone in arm.pose.bones:
            if not bone.name.startswith(('Wing_','Tail_','Fin_')):continue
            try: index=int(bone.name[-2:])
            except ValueError:continue
            bone.rotation_mode='XYZ'
            sign=-1 if '_R_' in bone.name else 1
            bone.rotation_euler.z=sign*.044*math.sin(phase-.28*index-.8*i)
            bone.keyframe_insert('rotation_euler',index=2,frame=frame)
    scene.frame_set(1)
    if i==0:
        assert sum(n.startswith('Mount_CrewSeat') for n in pos)==6
        assert sum(n.startswith('Mount_Bunk') for n in pos)==4
scene.frame_set(1)
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(base/'LivingDragon.blend'))
