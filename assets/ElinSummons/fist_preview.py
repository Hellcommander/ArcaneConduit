from pathlib import Path
import bpy,sys
from mathutils import Vector
o=Path(__file__).resolve().parents[3]/'Build/ElinMotion'
for label,folder in [('previous',o/'v6backup'),('current',o)]:
    if not folder.exists():continue
    bpy.ops.wm.open_mainfile(filepath=str(folder/'ElinClayGolem-Motion.blend'))
    scene=bpy.context.scene
    arm=bpy.data.objects['ElinClayGolem_Body'].parent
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
    for action,f in [('idle',9),('meleeattack_claw01',6),('meleeattack_claw01',15)]:
        act=bpy.data.actions[action]
        arm.animation_data.action=act;arm.animation_data.action_slot=act.slots[0]
        scene.frame_set(f)
        pt=arm.pose.bones['R_Hand'].head.copy()
        pt+=(pt-arm.pose.bones['R_Forearm'].head).normalized()*.095
        for side,view in [('',(3,2.8,1.42)),('Palm',(-1,3,-2.8))]:
            cam.location=pt+Vector(view)
            for lamp,d in lamps:lamp.location=pt+d
            for obj in [cam]+[lamp for lamp,d in lamps]:obj.rotation_euler=(pt-obj.location).to_track_quat('-Z','Y').to_euler()
            scene.render.filepath=str(o/(label+side+str(f)+'.png'))
            bpy.ops.render.render(write_still=True)

if (o/'v6backup').exists():
    from PIL import Image, ImageDraw, ImageFont
    sheet=Image.new('RGB',(1046,916),'#161c22')
    draw=ImageDraw.Draw(sheet)
    font=ImageFont.truetype('C:/Windows/Fonts/arialbd.ttf',21)
    for i,(key,title) in enumerate([('previous','v6'),('current','v7')]):
        for j,(pose,caption) in enumerate([('9','Rest'),('Palm15','Contact')]):
            x,y=i*526,j*460
            draw.text((x+16,y+9),title+'    /    '+caption,font=font,fill='#9ce4d3' if i else '#d2dae3')
            sheet.paste(Image.open(o/(key+pose+'.png')),(x,y+42))
    sheet.save(o/'Hands.png')
