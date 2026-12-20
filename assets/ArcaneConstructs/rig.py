import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
from selection import stem,model,knight,skeletal,organic
import bpy,sys,json,math
from mathutils import Vector
from pathlib import Path
from math import sin,cos,pi,radians
D=Path(__file__).resolve().parent
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.preferences.filepaths.save_version=0
s=bpy.context.scene
s.render.fps=30
tree=True
variants='--variants' in sys.argv or tree
data=json.loads((D/((stem.lower()+'.json') if tree else 'variants.json' if variants else 'geometry.json')).read_text())
for name,src in data.items():
    img=bpy.data.images.load(str(D/(name.replace('Flux','Arcane',1)+'Atlas.png' if variants else 'Minerals.png')),check_existing=True)
    if not img.packed_file:img.pack()
    turret=name=='FluxTurret'
    mat=bpy.data.materials.new(name+'Surface')
    mat.use_nodes=True
    n=mat.node_tree.nodes
    bs=n.get('Principled BSDF')
    bs.inputs['Metallic'].default_value=.58 if turret else .07
    bs.inputs['Roughness'].default_value=.39 if turret else .84
    if variants:
        bs.inputs['Metallic'].default_value=.025 if organic else .12 if skeletal else .72
        bs.inputs['Roughness'].default_value=.24 if stem=='CrystalSkeleton' else .63 if skeletal or organic else .42
    tex=n.new('ShaderNodeTexImage')
    tex.image=img
    mat.node_tree.links.new(tex.outputs['Color'],bs.inputs['Base Color'])
    verts=[];faces=[];groups={};tiles=[]
    for bone,tile,v,f in src['parts']:
        k=len(verts)
        groups.setdefault(bone,[]).extend(range(k,k+len(v)))
        verts+=v
        faces.extend([[k+i for i in face] for face in f])
        tiles.extend([tile]*len(f))
    mesh=bpy.data.meshes.new(name)
    mesh.from_pydata(verts,[],faces)
    mesh.update()
    uv=mesh.uv_layers.new()
    for poly,tile in zip(mesh.polygons,tiles):
        axis=max(range(3),key=lambda i:abs(poly.normal[i]))
        poly.use_smooth=organic and tile in (1,2,5,6)
        for l in poly.loop_indices:
            p=mesh.vertices[mesh.loops[l].vertex_index].co
            u,v=[p[i] for i in range(3) if i!=axis]
            uv.data[l].uv=((tile%3+.5+.205*u)/3,(2-tile//3+.5+(.165 if tree else .205)*v)/3)
    ob=bpy.data.objects.new(name,mesh)
    mesh.materials.append(mat)
    s.collection.objects.link(ob)
    arm=bpy.data.armatures.new(name+'Bones')
    rig=bpy.data.objects.new(name+'Rig',arm)
    s.collection.objects.link(rig)
    bpy.context.view_layer.objects.active=rig
    bpy.ops.object.mode_set(mode='EDIT')
    for k,(p,parent) in src['bones'].items():
        b=arm.edit_bones.new(k)
        b.head=p;b.tail=Vector(p)+Vector((0,.10,0))
        if parent:b.parent=arm.edit_bones[parent]
    bpy.ops.object.mode_set(mode='OBJECT')
    ob.parent=rig
    ob.modifiers.new('Skin','ARMATURE').object=rig
    for k,idx in groups.items():ob.vertex_groups.new(name=k).add(idx,1,'REPLACE')
    rig['FluxReference']=src['reference']
    anim=rig.animation_data_create()
    def rotate(key,x=0,y=0,z=0):
        rig.pose.bones[key].rotation_euler=tuple(map(radians,(x,y,z)))
    for action,frames in [('Idle',60),('Walk',24),('Attack',12),('Cast',16),('Hit',8)]:
        clip=bpy.data.actions.new(name+'_'+action)
        anim.action=clip
        clip.use_fake_user=True
        for i in range(frames+1):
            t=i/frames;w=2*pi*t
            for b in rig.pose.bones:
                b.rotation_mode='XYZ'
                b.location=(0,0,0);b.rotation_euler=(0,0,0)
            attack=sin(pi*t)**2 if action=='Attack' else 0
            pulse=sin(pi*t)**2 if action=='Cast' else 0
            hit=sin(pi*t) if action=='Hit' else 0
            walk=sin(w) if action=='Walk' else 0
            breath=sin(w) if action=='Idle' else 0
            if turret:
                rotate('Crown',-14*pulse+13*hit,6*hit,23*breath+6*walk)
                rig.pose.bones['Crown'].location.z=.051*pulse+.006*breath
                rig.pose.bones['Lens'].location.y=.087*attack-.035*pulse
                for sign in (-1,1):
                    rig.pose.bones['Runner'+str(sign)].location.y=.035*sign*walk
            else:
                drop=.042*walk**2+.075*attack+.045*hit
                rig.pose.bones['Pelvis'].location.z=-drop
                rig.pose.bones['Spine'].location.z=.012*breath
                rotate('Spine',2*breath+14*attack-12*pulse-14*hit,7*hit,9*walk+23*attack)
                rotate('Head',-3*breath-9*attack+16*pulse+9*hit,0,-5*walk-15*attack)
                for sign,suffix in [(-1,'.R'),(1,'.L')]:
                    swing=sign*walk
                    bend=28*max(0,-sign*cos(w))**2 if action=='Walk' else 0
                    if action in ('Attack','Hit'):
                        bend=2*math.degrees(math.acos(1-drop/.84))*.55
                    rotate('Thigh'+suffix,19*swing-.55*bend)
                    rotate('Shin'+suffix,bend)
                    rotate('Foot'+suffix,-19*swing-.45*bend)
                    if stem in ('SkeletonWarrior','CrystalSkeleton','Ghoul','LesserDemon'):
                        # Local X rotates a hanging arm forward at negative angles.
                        lead=attack if sign<0 else 0
                        guard=attack if sign>0 else 0
                        rest=-24 if stem=='Ghoul' else 5
                        rotate('Arm'+suffix,rest+21*swing-(74+rest)*lead-(49+rest)*pulse+13*hit,sign*(4+13*pulse-6*lead),sign*3*breath)
                        rotate('Forearm'+suffix,-12+6*swing-4*breath-46*pulse+19*lead-29*guard-8*hit)
                        rotate('Hand'+suffix,9*lead-8*pulse+4*breath,sign*8*guard)
                        continue
                    rotate('Arm'+suffix,14*swing-(79 if sign==-1 else 12)*attack-68*pulse+17*hit,sign*(-4-27*pulse),sign*5*breath)
                    rotate('Forearm'+suffix,-5*breath-18*pulse+19*attack)
                    rotate('Hand'+suffix,14*attack-9*pulse)
                bpy.context.view_layer.update()
                for sign,suffix in [(-1,'.R'),(1,'.L')]:
                    foot=rig.pose.bones['Foot'+suffix]
                    target=foot.bone.head_local.copy()
                    if action=='Walk':
                        target.y=foot.head.y
                        target.z+=.103*max(0,-sign*cos(w))**2
                    foot.location=foot.parent.matrix.to_3x3().inverted()@(target-foot.head)
            for b in rig.pose.bones:
                b.keyframe_insert('rotation_euler',frame=1+i)
                b.keyframe_insert('location',frame=1+i)
        track=anim.nla_tracks.new()
        track.name=clip.name
        track.strips.new(clip.name,1,clip)
        track.mute=True
        anim.action=None
    for track in anim.nla_tracks:track.mute=False
    bpy.ops.object.select_all(action='DESELECT')
    rig.select_set(True);ob.select_set(True)
    s.frame_set(1)
    bpy.ops.export_scene.gltf(filepath=str(D/(name.replace('Flux','Arcane',1)+'.glb')),use_selection=True,export_format='GLB',export_animation_mode='NLA_TRACKS',export_force_sampling=True,export_rest_position_armature=True)
    for track in anim.nla_tracks:track.mute=not track.name.endswith('Idle')
    rig.location.x=-.87 if turret else .72
    rig.rotation_euler.z=radians(-24 if turret else 12)
    if variants:
        rig.location.x=0 if tree else -1.14 if 'Clay' in name else 1.14
        rig.rotation_euler.z=radians(16 if 'Clay' in name else -16)
    rig.show_in_front=False
    rig.hide_render=True
s.frame_start=1;s.frame_end=61;s.frame_set(1)
def aim(ob,target):ob.rotation_euler=(Vector(target)-ob.location).to_track_quat('-Z','Y').to_euler()
bpy.ops.object.camera_add(location=(2.4,-7.3,3.18))
cam=s.camera=bpy.context.object
aim(cam,(.12,0,1.01));cam.data.type='ORTHO';cam.data.ortho_scale=3.92
if variants:
    cam.location=(0,-8,2.8)
    aim(cam,(0,0,1.12))
    cam.data.ortho_scale=4.96
    if tree:
        aim(cam,(0,0,1.22 if knight or skeletal or organic else 1.14))
        cam.data.ortho_scale=4.2 if knight or skeletal or organic else 3.86
bpy.ops.mesh.primitive_plane_add(size=200,location=(0,0,-.003))
floor=bpy.context.object
ground=bpy.data.materials.new('Midnight')
ground.diffuse_color=(.025,.038,.055,1)
floor.data.materials.append(ground)
for pos,energy,col in [((-3,-4,5),480,(1,.88,.71)),((2,2,4),630,(.56,.79,1)),((4,-2,2),180,(1,.85,.68))]:
    bpy.ops.object.light_add(type='AREA',location=pos)
    lamp=bpy.context.object;lamp.data.energy=energy;lamp.data.color=col;lamp.data.size=3
    aim(lamp,(0,0,1))
s.world=bpy.data.worlds.new('Studio');s.world.color=(.16,.19,.24)
s.render.engine='CYCLES';s.cycles.samples=6;s.cycles.use_denoising=True
s.render.resolution_x=1080;s.render.resolution_y=740;s.render.resolution_percentage=100
s.render.filepath=str(D/((stem+'.png') if tree else 'Variants.png' if variants else 'Summons.png'))
for area in bpy.context.screen.areas:
    if area.type=='VIEW_3D':
        area.spaces.active.region_3d.view_perspective='CAMERA'
        area.spaces.active.overlay.show_overlays=False
        area.spaces.active.shading.type='MATERIAL'
bpy.ops.wm.save_as_mainfile(filepath=str(D/((stem+'.blend') if tree else 'Variants.blend' if variants else 'ArcaneSummons.blend')))
bpy.ops.render.render(write_still=True)
