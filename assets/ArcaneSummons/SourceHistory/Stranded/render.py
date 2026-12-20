def aim(o,focus):o.rotation_euler=(Vector(focus)-o.location).to_track_quat('-Z','Y').to_euler()
bpy.ops.object.camera_add()
cam=scene.camera=bpy.context.object
cam.data.type='ORTHO'
scene.world=bpy.data.worlds.new('night');scene.world.color=(.015,.023,.032)
scene.render.engine='CYCLES';scene.cycles.samples=4;scene.cycles.use_denoising=True;scene.render.use_persistent_data=True
scene.view_settings.look='AgX - Medium High Contrast'
for p,col,pow,size in [((-2,-3,3.3),(1,.82,.67),245,2),((2,-2,1.6),(.57,.73,1),85,2),((.3,1.4,2.1),(.62,.83,1),165,1)]:
 bpy.ops.object.light_add(type='AREA',location=p)
 l=bpy.context.object;l.data.color=col;l.data.energy=pow;l.data.size=size;aim(l,(0,0,1.2))
def shot(f,name,close=False,angle=.32):
 scene.frame_set(f)
 focus=rig.pose.bones['C_Head'].head+Vector((0,-.03,.052)) if close else Vector((0,-.14,.866))
 cam.location=focus+Vector((4*sin(angle),-4*cos(angle),.15))
 aim(cam,focus);cam.data.ortho_scale=.405 if close else 1.93
 scene.render.resolution_x,scene.render.resolution_y=(610,610) if close else (520,800)
 scene.render.filepath=str(D/(name+'.png'))
 bpy.ops.render.render(write_still=True)
shot(1,'face',True);shot(1,'body');shot(49,'reach',False,1.1);shot(49,'jaw',True,-.6)
