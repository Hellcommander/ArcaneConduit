import bpy, math, numpy as np,json
from mathutils import Vector,Quaternion,Matrix
from mathutils.bvhtree import BVHTree
from math import pi,sin,cos
from pathlib import Path
dest=Path(__file__).resolve().parent/'output/livingships_task1'
obj=bpy.data.objects
scene=bpy.context.scene
arm=obj['scSpaceShark']
hull=obj['geometry_0']
ad=arm.animation_data
ad.action=None
ad.nla_tracks.clear() if hasattr(ad.nla_tracks,'clear') else [ad.nla_tracks.remove(t) for t in list(ad.nla_tracks)]
for b in arm.pose.bones: b.matrix_basis=Matrix.Identity(4)
arm.update_tag()
bpy.context.view_layer.update()
tree=BVHTree.FromObject(hull,bpy.context.evaluated_depsgraph_get())
def cast(x,y,z=10):
    p=tree.ray_cast((x,y,z),(0,0,-1))[0]
    return round(p.z,4) if p else -50


scene.render.fps=30
scene.render.fps_base=1
bpy.context.preferences.filepaths.save_version=0
for o in list(scene.objects):
    if o.name.startswith('Icosphere'): bpy.data.objects.remove(o,do_unlink=True)
def select(items):
    bpy.ops.object.select_all(action='DESELECT')
    for o in items: o.select_set(True)
    bpy.context.view_layer.objects.active=items[0]
def socket(name,pos):
    if name in obj: o=obj[name]
    else:
        o=bpy.data.objects.new(name,None)
        scene.collection.objects.link(o)
        o.parent=arm
        o.parent_type='BONE'
        o.parent_bone='Core_04'
    o.empty_display_size=.08
    o.matrix_world=Matrix.Translation(pos)
    o['connect_point']='P-'+name
    bpy.context.view_layer.update()
    assert (o.matrix_world.translation-Vector(pos)).length<.001
    return o
def bind(o,rig,groups):
    o.parent=rig
    o.modifiers.new('Skin','ARMATURE').object=rig
    for name,ids in groups.items():
        o.vertex_groups.new(name=name).add(list(ids),1,'REPLACE')
def rigid(o,bone='Core_04',rig=arm):
    bind(o,rig,{bone:range(len(o.data.vertices))})
def material(name,color,rough=.36,tex=None,alpha=False):
    m=bpy.data.materials.new(name)
    m.use_nodes=True
    m.diffuse_color=(*color,.43 if alpha else 1.)
    nt=m.node_tree
    bs=nt.nodes.get('Principled BSDF')
    bs.inputs['Base Color'].default_value=(*color,1.)
    bs.inputs['Roughness'].default_value=rough
    if tex:
        for i,(suffix,slot) in enumerate([('color','Base Color'),('glow','Emission Color'),('rough','Roughness')]):
            path=dest/(tex+'_'+suffix+'.png')
            if not path.exists(): continue
            node=nt.nodes.new('ShaderNodeTexImage')
            node.location=(-670,350-i*335)
            node.image=bpy.data.images.load(str(path))
            if suffix=='rough': node.image.colorspace_settings.name='Non-Color'
            node.image.pack()
            nt.links.new(node.outputs[0],bs.inputs[slot])
            if i==0 and alpha:
                nt.links.new(node.outputs[1],bs.inputs['Alpha'])
                m.surface_render_method='BLENDED'
        bs.inputs['Emission Strength'].default_value=.48
    return m
def shape(name,verts,faces,mat,uv=None):
    mesh=bpy.data.meshes.new(name)
    mesh.from_pydata(verts,[],faces)
    mesh.update()
    mesh.materials.append(mat)
    if uv:
        layer=mesh.uv_layers.new()
        for loop in mesh.loops: layer.data[loop.index].uv=uv[loop.vertex_index]
    for p in mesh.polygons: p.use_smooth=True
    o=bpy.data.objects.new(name,mesh)
    scene.collection.objects.link(o)
    return o

# Sample the original floor and relocate the perch with its pad.
x,y=-1.22,-3.78
z=max(cast(x+i,y+j,0) for i in np.linspace(-.21,.21,11) for j in np.linspace(-.16,.16,9))+.018
name='Mount_KittenPerch_01'
pad=obj['Pad_'+name]
pad.location+=Vector((x,y,z))-obj[name].matrix_world.translation
socket(name,(x,y,z))
socket('Light_Interior_01',(-1.42,-2.1,2.35))
for key in [name,'Light_Interior_01']:
    p=obj[key].matrix_world.translation.copy()
    if key==name: p.z+=.28
    distances=[tree.ray_cast(p,(cos(a),sin(a),0))[3] for a in np.arange(16)*pi/8]
    print('clearance',key,p,distances)
    assert min(distances)>.4
pads=[o for o in scene.objects if o.name.startswith('Pad_Mount_')]
assert len(pads)==9
select(pads)
bpy.ops.object.join()
pads=bpy.context.object
pads.name='Pads'
bpy.ops.object.transform_apply(location=True,rotation=True,scale=True)
pads.data.materials.clear()
pads.data.materials.append(material('Cartilage',(.038,.136,.155)))
rigid(pads)

# Protect the port with a fixed centre and a soft boundary.
center=Vector((-1.72,-3.62,4.04))
port=obj['Mount_DockingPort'].matrix_world.translation.copy()
fixed=[]
core=hull.vertex_groups['Core_04']
for v in hull.data.vertices:
    d=min((v.co-port).length-1.55,(v.co-center).length-1.03)
    if d<=0: fixed.append(v.index)
    elif d<.42:
        t=d/.42
        t=t*t*(3-2*t)
        for g in v.groups: g.weight*=t
        core.add([v.index],1-t,'ADD')
for g in hull.vertex_groups: g.remove(fixed)
core.add(fixed,1,'REPLACE')
for v in hull.data.vertices:
    if len(v.groups)>4:
        weights=sorted((g.weight,g.group) for g in v.groups)
        hull.vertex_groups[weights[0][1]].remove([v.index])
        total=sum(w for w,i in weights[1:])
        for g in v.groups: g.weight/=total
print('pinned vertices',len(fixed))
socket('Mount_KittenPod',center)
socket('Kitten_Tether_Anchor',center+Vector((0,-.361,.058)))
select([arm])
bpy.ops.object.mode_set(mode='EDIT')
hinges={}
for i in range(6):
    angle=i*pi/3
    radial=Vector((cos(angle),sin(angle),0))
    tangent=Vector((-sin(angle),cos(angle),0))
    b=arm.data.edit_bones.new(f'Pod_Petal_{i+1:02}')
    b.head=center+.47*radial
    b.tail=b.head+tangent*.15
    b.parent=arm.data.edit_bones['Core_04']
    hinges[b.name]=tangent
bpy.ops.object.mode_set(mode='OBJECT')
shell=material('Pod • vascular rim',(.026,.116,.152))
lining=material('Pod • soft inner cushion',(.065,.245,.24))
glass=material('Pod • translucent cyan membrane',(.1,.56,.68),tex='scSpaceShark_KittenPod',alpha=True)
glass['occupied_glow_multiplier']=1.6
def lathe(name,profile,mat):
    verts=[];faces=[]
    for j,(r,h) in enumerate(profile):
        for i in range(96):
            a=i*pi/48
            rr=r*(1+.025*cos(6*a))
            verts.append(center+Vector((rr*cos(a),rr*sin(a),h)))
            if j:
                k=(j-1)*96+i
                n=(j-1)*96+(i+1)%96
                faces.append((k,n,n+96,k+96))
    o=shape(name,verts,faces,mat)
    rigid(o)
lathe('Pod_Cradle',[(.12,-.97),(.42,-.79),(.505,-.42),(.54,-.18),(.519,-.034),(.48,.016),(.444,.028),(.393,-.02),(.315,-.042),(.01,-.061)],shell)
lathe('Pod_Cushion',[(.32,-.063),(.36,-.035),(.347,-.008),(.317,0),(.001,0)],lining)
verts=[];uv=[];faces=[];groups={}
for i,b in enumerate(hinges):
    base=len(verts)
    for j in range(21):
        t=j*pi/40
        for k in range(17):
            a=i*pi/3+(k/16-.5)*pi/3
            r=.47*cos(t)
            verts.append(center+Vector((r*cos(a),r*sin(a),.716*sin(t))))
            uv.append((k/16,j/20))
            if j and k:
                n=len(verts)-1
                faces.append((n-18,n-17,n) if j==20 else (n-18,n-17,n,n-1))
    groups[b]=range(base,len(verts))
membrane=shape('KittenPod_Membrane',verts,faces,glass,uv)
bind(membrane,arm,groups)


# Retain authored curves by resampling their original 24 fps time base.
# Explicit neutral keys on every animated channel prevent stale pose carryover.
actions={}
original=list(bpy.data.actions)
channels=set()
for a in original:
    fs=a.layers[0].strips[0].channelbags[0].fcurves
    channels.update(f.data_path.split('"')[1] for f in fs)
    actions[a.name]=(round(a.frame_range[1]*1.25),{(f.data_path.split('"')[1],f.array_index):f for f in fs})
actions.update(kitten_pod_open=(12,{}),kitten_pod_close=(12,{}))
channels.update(hinges)
for a in original: a.name='source_'+a.name
def axislocal(k,v): return arm.data.bones[k].matrix_local.to_3x3().inverted()@Vector(v)
def rotation(k,axis,angle): return Quaternion(axislocal(k,axis),math.radians(angle))
def keys(bag,key,prop,data):
    for idx,values in enumerate(zip(*data)):
        f=bag.fcurves.new(data_path=f'pose.bones["{key}"].{prop}',index=idx)
        f.keyframe_points.add(len(values))
        f.keyframe_points.foreach_set('co',np.column_stack((np.arange(len(values)),values)).astype('f').ravel())
        for p in f.keyframe_points: p.interpolation='LINEAR'
        f.update()
for name,(frames,fs) in actions.items():
    a=bpy.data.actions.new(name)
    a.use_fake_user=True
    slot=a.slots.new('OBJECT',arm.name)
    bag=a.layers.new('Animation').strips.new(type='KEYFRAME').channelbags.new(slot)
    for key in sorted(channels):
        rotations=[];translations=[];scales=[]
        for frame in range(frames+1):
            t=frame/frames
            q=Quaternion()
            shift=Vector((0,0,0))
            if (key,0) in fs:
                q=Quaternion([fs[key,i].evaluate(frame*.8) for i in range(4)]).normalized()
            if name=='disabled' and key.startswith('Fin_Pectoral'):
                q=Quaternion().slerp(q,sin(pi*t)**2)
            if key=='Head':
                if name.startswith('turn'):
                    lead=(1 if name=='turn_L' else -1)*sin(pi*t)**2*(1+.68*cos(pi*t))
                    q=rotation(key,(0,0,1),8.7*lead)
                    shift.x=-.115*lead
                if name=='hit_head':
                    kick=sin(3*pi*t)*(1-t)**2
                    q=rotation(key,(1,0,0),-13*kick)
                    shift=Vector((0,-.125*kick,-.11*kick))
                translations.append(axislocal(key,shift))
            fold=0
            if key in hinges and name.startswith('kitten_pod'):
                u=t if name.endswith('open') else 1-t
                fold=u*u*(3-2*u)
                q=rotation(key,hinges[key],32*fold)
            if key in hinges: scales.append((1-.48*fold,)*3)
            rotations.append(q)
        keys(bag,key,'rotation_quaternion',rotations)
        if scales: keys(bag,key,'scale',scales)
        if translations: keys(bag,key,'location',translations)
for a in original: bpy.data.actions.remove(a)
def play(name,f):
    ad.action=bpy.data.actions[name]
    ad.action_slot=ad.action.slots[0]
    scene.frame_set(f)
def evaluated(o):
    return o.evaluated_get(bpy.context.evaluated_depsgraph_get())
def points(o):
    m=evaluated(o).data
    p=np.empty(3*len(m.vertices),np.float32)
    m.vertices.foreach_get('co',p)
    return p.reshape(-1,3)
def check():
    results={}
    static=BVHTree.FromObject(hull,bpy.context.evaluated_depsgraph_get())
    for name,(n,_) in actions.items():
        peaks=np.zeros(3)
        for frame in range(n+1):
            play(name,frame)
            pose=arm.pose.bones
            for b in pose:
                if b.name.startswith('Core_'): assert (b.head-b.bone.head_local).length<1e-5
            if frame==0 or name=='idle_breathe':
                for b in pose:
                    if b.name.startswith('Fin_Pectoral'):
                        assert (b.tail-b.bone.tail_local).length<1e-5,(name,b.name,b.tail)
            head=pose['Head']
            peaks[0]=max(peaks[0],(head.head-head.bone.head_local).length)
            if frame in (0,n):
                if frame==0: start=points(hull)
                else: peaks[1]=abs(points(hull)-start).max()
            if name.startswith('kitten_pod'):
                assert not static.overlap(BVHTree.FromObject(membrane,bpy.context.evaluated_depsgraph_get())),(frame,name)
                p=points(membrane)-np.array(center)
                radius=np.linalg.norm(p[:,:2],axis=1).min()
                peaks[2]=max(radius,peaks[2])
                if frame in (0,n):
                    if (frame==n)==name.endswith('open'): assert radius>.34,radius
                    else:
                        dome=BVHTree.FromObject(membrane,bpy.context.evaluated_depsgraph_get())
                        heights=[dome.ray_cast(center+Vector((dx,dy,0)),(0,0,1))[3] for dx in [-.225,.225] for dy in [-.175,.175]]
                        assert min(heights)>.5
                        print('pod headroom',heights)
        if name in ['turn_L','turn_R','hit_head']: assert peaks[0]>.06
        if name!='land_deploy': assert peaks[1]<.0001,(name,peaks)
        results[name]=dict(frames=n,seconds=n/30,head_pivot_m=peaks[0],hull_endpoint_delta_m=peaks[1],pod_open_radius_m=peaks[2])
    print('motion',results,flush=True)
    (dest/'review_motion.json').write_text(json.dumps(results,indent=2))
check()
play('kitten_pod_open',0)
scene.frame_start=0
scene.frame_end=12
select([arm])
arm.show_in_front=True
for o in scene.objects:
    if o.type=='EMPTY': o.empty_display_size=.055
for s in bpy.data.screens:
    for area in s.areas:
        if area.type=='VIEW_3D':
            view=area.spaces.active
            view.region_3d.view_location=center
            view.region_3d.view_distance=2.9
            view.region_3d.view_rotation=Vector((2,-3,2.8)).to_track_quat('Z','Y')
            view.overlay.show_overlays=False
            view.shading.type='MATERIAL'
bpy.ops.wm.save_as_mainfile(filepath=str(dest/'scSpaceShark.blend'),compress=True)
def export(name,anim):
    bpy.ops.export_scene.gltf(filepath=str(dest/(name+'.glb')),export_format='GLB',
        export_animations=anim,export_animation_mode='ACTIONS',export_frame_range=False,
        export_force_sampling=True,export_optimize_animation_size=False,
        export_extras=True,export_yup=True,export_all_influences=False)
export('scSpaceShark_clips',True)


export('scSpaceShark_rigged',False)
# A separate scene keeps the runtime rope independent of the ship skeleton.
bpy.ops.wm.read_factory_settings(use_empty=True)
scene=bpy.context.scene
scene.render.fps=30
bpy.ops.object.armature_add(enter_editmode=True)
rope=bpy.context.object
rope.name='KittenTether'
eb=rope.data.edit_bones
eb.remove(eb[0])
parent=None
for i in range(24):
    b=eb.new(f'Tether_{i:02}')
    b.head=(0,4*i/24,0)
    b.tail=(0,4*(i+1)/24,0)
    if parent:
        b.parent=parent
        b.use_connect=True
    parent=b
bpy.ops.object.mode_set(mode='OBJECT')
cordmat=material('Tether • spiral sinew',(.08,.22,.26),tex='KittenTether')
verts=[];faces=[];uv=[]
for j in range(97):
    t=j/96
    for k in range(13):
        a=k*pi/6
        r=.0174+.0014*cos(3*a+2*pi*t*12)+.0007*sin(2*pi*t*24)
        verts.append((r*cos(a),4*t,r*sin(a)))
        uv.append((k/12,t*8))
        if j and k:
            n=len(verts)-1
            faces.append((n-14,n-1,n,n-13))
cord=shape('Living_Cord',verts,faces,cordmat,uv)
bind(cord,rope,{})
vg=[cord.vertex_groups.new(name=f'Tether_{i:02}') for i in range(24)]
for j in range(97):
    f=np.clip(j/4-.5,0,23)
    ids=list(range(j*13,j*13+13))
    for i in set([math.floor(f),math.ceil(f)]): vg[i].add(ids,1-abs(i-f),'REPLACE')
metal=material('Clip • blue chitin',(.072,.25,.29),.24)
metal.node_tree.nodes['Principled BSDF'].inputs['Metallic'].default_value=.52
latchmat=material('Clip • tendon',(.13,.56,.57))
def fitting(name,rows,mat):
    vs=[];fs=[]
    for j,(p,normal,r) in enumerate(rows):
        for k in range(8):
            t=k*pi/4
            vs.append(Vector(p)+Vector(normal)*r*cos(t)+Vector((0,0,r*sin(t))))
            if j:
                a=8*(j-1)+k
                b=8*(j-1)+(k+1)%8
                fs.append((a,a+8,b+8,b))
    fs.extend([tuple(range(8)),tuple(range(len(vs)-1,len(vs)-9,-1))])
    piece=shape(name,vs,fs,mat)
    rigid(piece,'Tether_23',rope)
fitting('Harness_Ferrule',[((0,y,0),(1,0,0),r) for y,r in [(3.957,.017),(3.963,.02),(3.973,.021),(3.99,.019),(4,.018),(4.012,.009),(4.016,.007)]],metal)
angles=np.linspace(.56,2*pi-.56,23)
fitting('Harness_Hook',[((.021*cos(a),4.044+.033*sin(a),0),(cos(a),sin(a),0),.0053+.001*cos(2*a)) for a in angles],metal)
fitting('Spring_Gate',[((.0178,y,0),(1,0,0),r) for y,r in [(4.022,.004),(4.026,.006),(4.031,.0043),(4.056,.0043),(4.061,.005),(4.064,.004)]],latchmat)
rope['anchor_socket']='Kitten_Tether_Anchor'
rope['harness_socket']='Mount_TetherClip'
rope['rest_length_m']=4.
rope['texture_repeat_m']=.5
triangles=sum(len(p.vertices)-2 for o in scene.objects if o.type=='MESH' for p in o.data.polygons)
assert triangles<=3000
print('tether triangles',triangles,flush=True)
export('KittenTether',False)

