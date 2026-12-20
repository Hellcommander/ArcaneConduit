"""Bake the decoded in-place poses into editable quaternion actions."""
from pathlib import Path
import sys,bpy,numpy as np
from mathutils import Matrix
out=Path(__file__).resolve().parents[3]/'Build/FluxMotion'
if '--digits' in sys.argv:out=out/'Digits'
name=sys.argv[-1] if '--model' in sys.argv else 'FluxStoneGolem'
bpy.ops.wm.open_mainfile(filepath=str(out/(name+'.blend')))
bpy.context.preferences.filepaths.save_version=0
scene=bpy.context.scene
scene.render.fps=30
arm=bpy.data.objects[name+'_Body'].parent
arm.animation_data_create()
checks={}
model=name
for name in ['idle','ready_idle','walkforward','walkbackward','jogforward','runforward','meleeattack_claw01','meleeattackpower_claw01','staggerleft','ready_turninplace_left90']:
    action=bpy.data.actions.new(name)
    action.use_fake_user=True
    arm.animation_data.action=action
    a=np.load(out/(name+'.npz'))
    bones=list(a['names'])
    prev={}
    for f,frame in enumerate(a['new']):
        matrices={k:Matrix(m)@arm.pose.bones[k].bone.matrix_local for k,m in zip(bones,frame)}
        for k,m in matrices.items():
            b=arm.pose.bones[k]
            base=b.bone.matrix_local
            if b.parent:base=matrices[b.parent.name]@b.parent.bone.matrix_local.inverted()@base
            local=base.inverted()@m
            b.rotation_mode='QUATERNION'
            rot=local.to_quaternion()
            if k in prev and rot.dot(prev[k])<0:rot.negate()
            prev[k]=rot
            b.rotation_quaternion=rot
            b.location=local.translation
            b.keyframe_insert('rotation_quaternion',frame=f)
            b.keyframe_insert('location',frame=f)
    arm.animation_data.action_slot=action.slots[0]
    for f in [0,len(a['new'])//2,len(a['new'])-1]:
        scene.frame_set(f)
        for k,m in zip(bones,a['new'][f]):
            b=arm.pose.bones[k]
            assert np.allclose(np.array(b.matrix),m@np.array(b.bone.matrix_local),atol=.0002),(name,k,f)
    print('Verified',name)
arm.animation_data.action=bpy.data.actions['walkforward']
scene.frame_start=0;scene.frame_end=23;scene.frame_set(6)
bpy.ops.wm.save_as_mainfile(filepath=str(out/(model+'-Motion.blend')))

