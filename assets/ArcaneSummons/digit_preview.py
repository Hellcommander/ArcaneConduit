from pathlib import Path
import bpy,sys
from mathutils import Vector
o=Path(__file__).resolve().parents[3]/'Build/FluxMotion/Digits'
models=[('Warrior','FluxSkeletonWarrior'),('Crystal','FluxCrystalSkeleton')] if '--ossuary' in sys.argv else [('current','FluxClayGolem')]
for label,model in models:
    if '--only' in sys.argv and label!=sys.argv[-1]:continue
    folder=o
    if not folder.exists():continue
    bpy.ops.wm.open_mainfile(filepath=str(folder/(model+'-Motion.blend')))
    scene=bpy.context.scene
    arm=bpy.data.objects[model+'_Body'].parent
    bpy.ops.object.camera_add()
    cam=scene.camera=bpy.context.object
    cam.data.type='ORTHO';cam.data.ortho_scale=.8
    lamps=[]
    for pos,e,col in [((2,3,4),270,(1,.89,.77)),((-2,1,3),180,(.75,.86,1)),((1,-3,2),420,(.77,.88,1))]:
        bpy.ops.object.light_add(type='AREA',location=pos)
        lamp=bpy.context.object;lamp.data.energy=e;lamp.data.color=col;lamp.data.size=2.2
        lamps.append((lamp,Vector(pos)))
    scene.world=bpy.data.worlds.new('Dusk');scene.world.color=(.12,.15,.19)
    scene.render.engine='CYCLES';scene.cycles.samples=5;scene.cycles.use_denoising=True
    scene.render.resolution_x=520;scene.render.resolution_y=414;scene.render.resolution_percentage=100
    scene.render.image_settings.file_format='PNG'
    poses=[('idle',9),('meleeattack_claw01',6),('walkforward',2),('meleeattack_claw01',15)]
    film='curl' if label=='current' else label+'Curl'
    movie='--movie' in sys.argv
    if movie:
        poses=[('meleeattack_claw01',i) for i in range(45)]
        scene.cycles.samples=3
        (o/film).mkdir(exist_ok=True)
    for action,f in poses:
        act=bpy.data.actions[action]
        arm.animation_data.action=act;arm.animation_data.action_slot=act.slots[0]
        scene.frame_set(f)
        pt=arm.pose.bones['R_Hand'].head.copy()
        pt+=(pt-arm.pose.bones['R_Forearm'].head).normalized()*.145
        views=[('',(3,2.8,1.42)),('Palm',(-1,3,-2.8))]
        if movie:
            hand=arm.pose.bones['R_Hand']
            rot=(hand.matrix@hand.bone.matrix_local.inverted()).to_quaternion()
            views=[('',rot@Vector((1.55,3,-3.1)))]
        for side,view in views:
            cam.location=pt+Vector(view)
            for lamp,d in lamps:lamp.location=pt+d
            for obj in [cam]+[lamp for lamp,d in lamps]:obj.rotation_euler=(pt-obj.location).to_track_quat('-Z','Y').to_euler()
            scene.render.filepath=str(o/(label+side+str(f)+'.png'))
            if movie:scene.render.filepath=str(o/film/("%03d.png"%f))
            bpy.ops.render.render(write_still=True)



