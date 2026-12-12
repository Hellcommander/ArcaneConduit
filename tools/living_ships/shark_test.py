import bpy,json
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from pathlib import Path
o=bpy.data.objects
dest=Path(bpy.data.filepath).parent
s=bpy.context.scene
a=o['scSpaceShark']
h=o['geometry_0']
assert len(a.data.bones)==39 and len(h.data.vertices)==87052 and s.render.fps==30
print('actions',len(bpy.data.actions))
for ob in s.objects:
    if ob.type!='MESH':continue
    print(ob.name,len(ob.data.vertices),max(len(v.groups) for v in ob.data.vertices),max(abs(sum(g.weight for g in v.groups)-1) for v in ob.data.vertices))
print('packed',[(i.name, bool(i.packed_file)) for i in bpy.data.images])
s.frame_set(0)
def tree(obj):return BVHTree.FromObject(obj,bpy.context.evaluated_depsgraph_get())
body=tree(h)
c=o['Mount_KittenPod'].matrix_world.translation
print('pod',c,'anchor',o['Kitten_Tether_Anchor'].matrix_world.translation)
for k in range(13):
    s.frame_set(k)
    m=tree(o['KittenPod_Membrane'])
    print(k,len(m.overlap(body)))
for dx in range(-5,6):
    for dy in range(-4,5):
        p=c+Vector((dx*.045,dy*.044,.01))
        for surface in [m,body]:
            assert surface.ray_cast(p,(0,0,1))[0] is None
for name in ['Mount_KittenPerch_01','Light_Interior_01','Mount_DockingPort','Mount_KittenPod']:
    pos=o[name].matrix_world.translation
    print(name,pos,body.find_nearest(pos)[3])




assert 'Icosphere' not in o
assert len(bpy.data.actions)==10
for mesh in (ob for ob in s.objects if ob.type=='MESH'):
    assert all(0<len(v.groups)<=4 and abs(sum(g.weight for g in v.groups)-1)<1e-5 for v in mesh.data.vertices)
    assert mesh.parent==a
info=json.loads((dest/'scSpaceShark.skeleton.json').read_text())
info['bones']=[b for b in info['bones'] if not b['name'].startswith('Pod_Petal')]
for b in a.data.bones:
    if b.name.startswith('Pod_Petal'):
        info['bones'].append(dict(name=b.name,head=list(b.head_local),tail=list(b.tail_local),parent=b.parent.name,kind='deform',roll_deg=0))
s.frame_set(0)
socks={x['name']:x for x in info['sockets']}
for ob in s.objects:
    if ob.type!='EMPTY':continue
    key=ob.name
    pt=ob.matrix_world.translation
    data=socks.setdefault(key,{})
    data.update(name=key,parent=ob.parent_bone,pos=list(pt),connect_point='P-'+key,yaw_deg=0)
    if key=='Mount_KittenPod':
        data.update(pad_m=[.45,.35],closed_min_headroom_m=.568,opening='vertical')
    if key in ('Mount_KittenPerch_01','Light_Interior_01'):
        data.pop('floor_check',None)
        data.pop('support_depth_m',None)
        data['nearest_hull_m']=body.find_nearest(pt)[3]
info['sockets']=list(socks.values())
info['protected_vertices']=sum(all(h.vertex_groups[g.group].name.startswith('Core_') for g in v.groups) for v in h.data.vertices)
info['notes']='Pads are already skinned inside both Shark GLBs. Tether is a separate runtime asset. Anchor is at the rear of the pod.'
(dest/'scSpaceShark.skeleton.json').write_text(json.dumps(info,indent=2))
print('validated')

