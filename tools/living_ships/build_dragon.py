"""Build a linked Dragon, Space Whale or Leviathan from weighted GLBs."""
import sys, math, shutil, tempfile
from pathlib import Path
import bpy
from mathutils import Vector, Matrix
HERE=Path(__file__).resolve().parent
GAME=HERE.parents[2]
sys.path[:0]=[str(HERE),str(GAME),str(GAME/'SFMAG/tools'),str(GAME/'SFMAG/tools/blender')]
from dragon_cabin import points
from linked_species import Species
species=Species.from_args(sys.argv)
LIFT=species.lift
actor=species.actor
import sfpaths
from _bootstrap import bootstrap, enable_sf_animation_io
from _creature_rig import stamp_starfield_rig_props, export_skeleton_nif, _addon
from _mesh_ops import set_material_path,prep_for_export
out=HERE/'output'/(species.name+'Actor')
dest=out/'Meshes/Actors'/actor
char=dest/'CharacterAssets'
char.mkdir(parents=True,exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.preferences.filepaths.save_version=0
bootstrap(str(out),str(sfpaths.DATA))
from _addon_resolve import import_utils_blender
utils=import_utils_blender()
cache=tempfile.TemporaryDirectory(prefix='dragon_')
for file in Path(utils.PluginAssetsFolderPath()).glob('*'):
    if file.is_file() and file.suffix in ('.meta','.json'):
        shutil.copyfile(file,Path(cache.name)/file.name)
utils.PluginAssetsFolderPath=lambda:cache.name
scene=bpy.context.scene
scene.render.fps=30
def activate(o):
    bpy.ops.object.select_all(action='DESELECT')
    o.select_set(True)
    bpy.context.view_layer.objects.active=o
def place(v):
    return Vector((-v[0],-v[1],v[2]+LIFT))
def make(name,data):
    o=bpy.data.objects.new(name,data)
    scene.collection.objects.link(o)
    return o
offsets=species.offsets
arm=make(actor,bpy.data.armatures.new(actor))
activate(arm)
bpy.ops.object.mode_set(mode='EDIT')
eb=arm.data.edit_bones
def add(name,parent,h,t=None,deform=False):
    assert name not in eb,name
    b=eb.new(name)
    b.head=h
    b.tail=t if t is not None else Vector(h)+Vector((0,.25,0))
    if parent:b.parent=eb[parent]
    b.use_deform=deform
    return b
add(actor+'_mrRigRoot',None,(0,0,0),(-.08,0,0))
add('Root',actor+'_mrRigRoot',(0,0,0),(-.08,0,0))
maps=[]
for i,(name,offset) in enumerate(offsets.items()):
    spec=species.spec(name)
    if species.scythe:
        # The draft right foreleg extends below ground. Fit its pivots to the
        # existing weighted blade from the socket out to the tip.
        chain=[(7.,1.95,-3.1),(7.72,2.75,-3.55),(8.38,3.53,-4.12),(8.7,3.98,-4.53)]
        for bone in spec['bones']:
            if bone['name'].startswith('Leg_R_1_'):
                k=int(bone['name'][-1])
                bone['head'],bone['tail']=chain[k-1:k+1]
    if species.variant=='Rift':
        from manta_rig import fit_rift
        fit_rift(spec)
    if species.ceratotitan:
        import ceratotitan_rig
        ceratotitan_rig.configure(spec)
    sockets={s['name']:place(Vector(s['pos'])+Vector(offset)) for s in spec['sockets']}
    names={b['name']:b['name'] for b in spec['bones']}
    if i:
        pivot='Section_0'+str(i)
        assert (rear-sockets['Link_Front']).length<.01
        add(pivot,'Core_04' if species.leviathan else 'Tail_04' if i==1 else ('Mid_Core_03' if species.whale else 'Mid_Spine_03'),rear)
        names={n:('Mid_' if i==1 else 'Rear_')+n for n in names}
        names['Root']=pivot
    for b in spec['bones']:
        if b['name']=='Root':continue
        h,t=[place(Vector(b[k])+Vector(offset)) for k in ('head','tail')]
        add(names[b['name']],names[b['parent']],h,t,b['name']!='COM')
    if not i:
        for n,(x,y,z) in species.anchors.items():sockets[n]=Vector((-x,-y,z))
        for n,v in sockets.items():
            if species.leviathan and n in ('Mount_KittenPerch_02','Mount_Hatch_Main'):continue
            add(n,species.core,v)
    elif species.leviathan:
        for n in ('Mount_KittenPerch_02','Mount_Hatch_Main'):
            x,y,z=species.anchors[n]
            add(n,'Mid_Core_02',Vector((-x,-y,z)))
    rear=sockets.get('Link_Rear')
    maps.append(names)
if species.leviathan:
    import leviathan_spine
    leviathan_spine.skeleton(add,rear,Vector)
for n,z in [('CharacterBumper',.02),('CharacterController',0)]:
    add(n,actor+'_mrRigRoot',(0,0,z),(0,.15,z) if z else (0,0,.12))
bpy.ops.object.mode_set(mode='OBJECT')
shapes=[]
def bind(o,mat):
    o.parent=arm
    o.matrix_parent_inverse=Matrix.Identity(4)
    o.modifiers.new('Skin','ARMATURE').object=arm
    shapes.append((o,mat))
for i,(name,offset) in enumerate(offsets.items()):
    before=set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=str(species.folder(name)/(name+'_rigged.glb')))
    objects=set(bpy.data.objects)-before
    o,=[x for x in objects if x.type=='MESH' and x.vertex_groups]
    transform=Matrix.Translation(place(offset)) @ Matrix.Diagonal((-1.,-1.,1.,1.)) @ o.matrix_world
    o.modifiers.clear()
    o.parent=None
    o.matrix_world=Matrix.Identity(4)
    o.data.transform(transform)
    if species.manta:
        from manta_rig import belly
        for v in o.data.vertices:
            v.co.z-=belly(-v.co.x,-v.co.y,v.co.z-LIFT,species.variant)
        if species.variant=='Rift':
            from manta_rig import weight_rift
            weight_rift(o,LIFT)
    for obj in objects-{o}:bpy.data.objects.remove(obj,do_unlink=True)
    for g in o.vertex_groups:g.name=maps[i][g.name]
    o.name=name
    o.data.name=name
    activate(o)
    if species.scythe:
        # Preserve the original total influence, blending along the fitted blade.
        groups=[o.vertex_groups[f'Leg_R_1_{k:02}'] for k in (1,2,3)]
        indices={g.index for g in groups}
        for v in o.data.vertices:
            weight=sum(g.weight for g in v.groups if g.group in indices)
            if weight<=0:continue
            u=max(0.,min(2.,(-v.co.x-v.co.y-9.7)/1.25))
            for k,g in enumerate(groups):
                g.add([v.index],weight*max(0.,1.-abs(u-k)),'REPLACE')
    if species.ceratotitan:ceratotitan_rig.weight_body(o,LIFT)
    bpy.ops.object.vertex_group_limit_total(group_select_mode='ALL',limit=4)
    bpy.ops.object.vertex_group_normalize_all(lock_active=False)
    assert all(v.groups for v in o.data.vertices)
    print(name,len(o.data.vertices),[tuple(round(x,2) for x in c) for c in (o.bound_box[0],o.bound_box[6])])
    bind(o,rf'Materials\ArcaneConduit\hull_{name}.mat')
# Split the exact same triangles for outside and inside views. Keep bone weights.
import bmesh
body,skin=shapes[0]
if species.ceratotitan:
    bind(ceratotitan_rig.make_legs(bpy,make,place),skin)
def duplicate(o,name):
    other=o.copy()
    other.data=o.data.copy()
    other.name=other.data.name=name
    scene.collection.objects.link(other)
    return other
front=duplicate(body,'View_Front')
total=len(body.data.polygons)
for o in (body,front):
    bm=bmesh.new()
    bm.from_mesh(o.data)
    bmesh.ops.delete(bm,geom=[f for f in bm.faces if (f.calc_center_median().y < -(species.helm-1.))!=(o==front)],context='FACES')
    bm.to_mesh(o.data)
    bm.free()
assert len(body.data.polygons)+len(front.data.polygons)==total
inner=duplicate(front,'View_Front_Inner')
for v in inner.data.vertices:
    v.co.x*=.996
    v.co.z=species.height+.35+.996*(v.co.z-species.height-.35)
shapes.extend([(front,skin),(inner,r'Materials\ArcaneConduit\LivingShips\SharkFilm.mat')])
# Port boarding tendril. Its outer lip meets the hatch trigger at ground level.
verts=[]
faces=[]
for i in range(33):
    t=i/32
    width=(1.05-.48*t)*(1+.07*math.cos(t*math.tau*8))
    for k in range(16):
        a=k*math.tau/16
        if species.horn or species.manta:
            y=-species.anchors['Mount_LandingRamp'][1]
            verts.append((species.port-(species.port-(.45 if species.manta else 1.5))*t,y+.6*width*math.cos(a),
                          .22+(species.height-.35)*t*t+.17*width*math.sin(a)))
        elif species.ceratotitan:
            verts.append((species.port-(species.port-2)*t,2.25+.70*width*math.cos(a),.22+3.15*t*t+width*.17*math.sin(a)))
        elif species.leviathan:
            verts.append((-3.45-7*t,20.52+width*math.cos(a),.22+3.82*t*t+width*.17*math.sin(a)))
        else:
            verts.append((species.port-(species.port-3)*t,-3+width*math.cos(a),.22+(species.height-.35)*t*t+width*.17*math.sin(a)))
        if i:
            v=16*(i-1)
            j=(k+1)%16
            faces.append((v+k,v+k+16,v+j+16,v+j))
faces.extend([tuple(range(16)),tuple(reversed(range(512,528)))])
rampmesh=bpy.data.meshes.new('Boarding_Tendril')
rampmesh.from_pydata(verts,[],faces)
rampmesh.update()
ramp=make(rampmesh.name,rampmesh)
ramp.vertex_groups.new(name='Mid_Core_02' if species.leviathan else species.core).add(list(range(len(verts))),1,'REPLACE')
uv=rampmesh.uv_layers.new()
for loop in rampmesh.loops:
    x,y,z=rampmesh.vertices[loop.vertex_index].co
    uv.data[loop.index].uv=(x*.2,y*.3+z*.1)
bind(ramp,skin)
verts=[]
faces=[]
for panel in points(species):
    a=len(verts)
    verts.extend((-x,-y,z) for x,y,z in panel)
    for f in [(3,2,1,0),(4,5,6,7),(0,1,5,4),(1,2,6,5),(2,3,7,6),(3,0,4,7)]:
        faces.append(tuple(a+j for j in f))
mesh=bpy.data.meshes.new('Cabin_Deck')
mesh.from_pydata(verts,[],faces)
mesh.update()
deck=make(mesh.name,mesh)
if species.leviathan:
    # Bind each floor to its own section. Only the upper deck follows the head core.
    for bone,lower in [('Mid_Core_02',True),('Core_04',False)]:
        deck.vertex_groups.new(name=bone).add([j for j,v in enumerate(verts) if (v[2]<10)==lower],1,'REPLACE')
else:
    deck.vertex_groups.new(name=species.core).add(list(range(len(verts))),1,'REPLACE')
uv=mesh.uv_layers.new()
for loop in mesh.loops:
    x,y,z=mesh.vertices[loop.vertex_index].co
    uv.data[loop.index].uv=(x*.25+z*.1,y*.25+z*.1)
bind(deck,shapes[0][1])
if species.leviathan:
    bind(leviathan_spine.skin(bpy,make,rear),shapes[1][1])
activate(arm)
enable_sf_animation_io()
from API import AnimConverter,AnimationIOWrappers
from _hydromeycel_anim import _patch_load_from_blender
donor=sfpaths.STAGE/'Meshes/Actors/LivingShark'
rig=char/'skeleton.rig'
bpy.ops.object.mode_set(mode='EDIT')
stamp_starfield_rig_props(arm,AnimConverter.ImportRig(str(donor/'CharacterAssets/skeleton.rig')))
revert=AnimationIOWrappers.RevertRigCorrectBones
def roots(bones,obj,subset=None,parent=None):
    if parent is None:
        for b in bones:
            if not b.parent_name:revert(bones,obj,[b],None)
    else:return revert(bones,obj,subset,parent)
AnimationIOWrappers.RevertRigCorrectBones=roots
try:AnimConverter.ExportRig(arm,str(rig))
finally:
    AnimationIOWrappers.RevertRigCorrectBones=revert
    bpy.ops.object.mode_set(mode='OBJECT')
_,io=_addon()
io.RegisterSkeleton(actor.lower(),io.CreateArmatureDict(arm,[]),overwrite=True)
print(export_skeleton_nif(arm,out/'skeleton_bones.nif'))
from mesh_parts import partition
shapes=[(part,mat) for o,mat in shapes for part in partition(o,duplicate)]
for o,mat in shapes:
    activate(o)
    set_material_path(o,mat)
    prep_for_export(o)
bpy.ops.wm.save_as_mainfile(filepath=str(out/(actor+'.blend')))
root=make('ExportScene',None)
for o,_ in shapes:o.parent=root
activate(root)
path=dest/f'Mesh/{actor}_Body/{actor}_Body.nif'
path.parent.mkdir(parents=True,exist_ok=True)
assert 'FINISHED' in bpy.ops.export_scene.custom_nif(filepath=str(path),max_border=0.,export_sf_mesh_hash_result=True,use_internal_geom_data=False,WEIGHTS=True)
from bundle_fixup import fix_bundle
print(fix_bundle(out,move=False))
print(actor,'SKIN',path.stat().st_size)
# Author cycles on this rig. The swimmer graph supplies the event track names only.
activate(arm)
bpy.ops.object.mode_set(mode='EDIT')
stamp_starfield_rig_props(arm,AnimConverter.ImportRig(str(rig)))
bpy.ops.object.mode_set(mode='OBJECT')
_patch_load_from_blender()
anim=dest/'Animations'
bank=donor/'Animations'
done={}
arm.animation_data_create()
for file in sorted(bank.rglob('*.af')):
    target=anim/file.relative_to(bank)
    target.parent.mkdir(exist_ok=True,parents=True)
    shutil.copyfile(file.with_suffix('.afx'),target.with_suffix('.afx'))
    n=file.stem.lower()
    mode=next((k for k in ['death','stagger','attack','fire','run','turnleft','turnright','crawl'] if k in n),'idle')
    if mode in done:
        shutil.copyfile(done[mode],target)
        continue
    action=bpy.data.actions.new(species.name+'_'+mode)
    action.use_fake_user=True
    arm.animation_data.action=action
    length={'idle':120,'run':36,'death':75,'stagger':24,'attack':30,'fire':42}.get(mode,60)
    scene.frame_start=1
    scene.frame_end=length+1
    for frame in range(length+1):
        phase=math.tau*frame/length
        for b in arm.pose.bones:
            name=b.name
            b.rotation_mode='XYZ'
            side=-1 if '_R_' in name else 1
            if species.horn and name=='Horn':
                strike=math.sin(phase*.5)**4 if mode in ('attack','fire','stagger') else 0.
                angle=.012*math.sin(phase)+(-.055 if mode=='stagger' else .05)*strike
            elif (species.ceratotitan or species.horn) and name.startswith(('Pincer_','Mandible_','Elytra_')):
                side=1 if name.endswith('_L') else -1
                attack=math.sin(phase*.5)**6 if mode in ('attack','fire') else 0.
                if name.startswith('Elytra_'):
                    angle=side*(.025+.02*math.sin(phase))
                else:
                    angle=side*(.018*math.sin(phase)-attack*(.12 if name.startswith('Pincer_') else .16))
            elif name.startswith('Fin_Spike_'):
                wave=phase-.44*int(name[-2:])
                angle=.055*math.sin(wave)+(.18*math.sin(phase/2)**2 if mode in ('attack','fire','stagger') else 0.)
            elif species.leviathan and name.startswith('Section_'):
                # No baked sway under an occupied workshop. Flight drives this pivot.
                continue
            elif name.startswith('Flipper_'):
                angle=side*(.13 if mode=='run' else .055)*math.sin(phase-.44*int(name[-2:]))
            elif name.startswith(('Fluke_','Rear_Fluke_')):
                angle=(.14 if mode=='run' else .06)*math.sin(phase-1.25)
            elif name.startswith('Throat_'):
                angle=.1*math.sin(phase/2)**4 if mode in ('attack','fire') else .02*math.sin(phase)
            elif species.manta and name.startswith('Cephalic_'):
                angle=(1 if name.endswith('_L') else -1)*(.04*math.sin(phase)-(.22*math.sin(phase/2)**4 if mode in ('attack','fire') else 0.))
            elif species.manta and name.startswith('Tail_'):
                angle=.045*math.sin(phase-.48*int(name[-2:]))
            elif name.startswith('Wing_'):
                angle=side*((.09 if mode=='run' else .026)*math.sin(phase-.32*int(name[-2:])) if mode!='death' else -.16*frame/length)
            elif name.startswith(('Section_','Rear_Tail_')):
                angle=.035*math.sin(phase-.55*int(name[-2:])) + {'turnleft':.05,'turnright':-.05}.get(mode,0)
            elif name=='Jaw':
                angle=-.35*math.sin(phase/2)**4 if mode in ('attack','fire') else -.014*math.sin(phase)
            elif name=='Head':
                angle=-.15*math.sin(phase/2)**2 if mode=='stagger' else .018*math.sin(phase)
            else:continue
            axis=0 if name.startswith('Fin_Spike_') or name in ('Head','Jaw') or (species.whale and not name.startswith('Flipper_') and not mode.startswith('turn')) else 2
            if (species.ceratotitan or species.horn) and name.startswith('Elytra_'):axis=1
            if species.manta:
                if name.startswith('Wing_'):axis=0
                if name=='Head':angle*=.1
            if species.horn:
                if name=='Horn':axis=2 if species.scythe else 0
                else:angle*=.35
            b.rotation_euler[axis]=angle
            b.keyframe_insert('rotation_euler',index=axis,frame=frame+1)
    arm.sf_anim_props.is_anim=True
    arm.sf_anim_props.anim_name=file.stem
    AnimConverter.ExportAnimation(str(target),arm,str(rig))
    assert target.stat().st_size>0
    done[mode]=target
for o,_ in shapes:o.parent=arm
bpy.data.objects.remove(root,do_unlink=True)
arm.animation_data.action=bpy.data.actions[species.name+'_idle']
scene.frame_end=121
scene.frame_set(1)
bpy.ops.wm.save_as_mainfile(filepath=str(out/(actor+'.blend')))
print(actor,'clips',list(done))
