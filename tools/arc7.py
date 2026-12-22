"""ARC-7 sling. CPU geometry in mm, Starfield +Y forward, Z up.
Append one hidden articulated group to the four-kit C-Spine receiver.
"""
import json,struct,subprocess,math,hashlib
from pathlib import Path
from collections import defaultdict
import numpy as np
import trimesh as tm
from PIL import Image
import conduit_orrery as co
from conduit_orrery import cs,tint,add_node
root=Path(__file__).resolve().parents[2]
live=root/'Data'
out=root/'Build/ARC7'
stage=out/'FilamentModel'
rel=Path('meshes/arcaneconduit/weap_conduit.nif')
out.mkdir(exist_ok=True,parents=True)
def write(path,b):
    path=stage/path
    path.parent.mkdir(exist_ok=True,parents=True)
    path.write_bytes(b)
palette=['191e28','4c5666','c47640','e5e2db','12d9ff','86faff','d5af6d','adb7c6']
colors=np.array([list(bytes.fromhex(x)) for x in palette],dtype=np.uint8)
Image.fromarray(np.tile(colors[None,:,:],(16,1,1))).resize((512,64),Image.Resampling.NEAREST).save(out/'arc7_color.png')
dest=stage/'textures/arcaneconduit'
dest.mkdir(exist_ok=True,parents=True)
subprocess.run([str(cs.sfpaths.location('texconv')),'-nologo','-y','-nogpu','-dx10','-f','BC7_UNORM_SRGB','-o',str(dest),str(out/'arc7_color.png')],check=True)
for suffix in ['','_flux']:
    name='arc7'+suffix
    src=live/('materials/arcaneconduit/arc_forms'+suffix+'.mat')
    base=json.loads(src.read_bytes())
    doc=tint.make_material(base,name,(1,1,1))
    text=json.dumps(doc,indent=2).replace(tint.tint_mat_name(name),name).replace('arc_forms_color.dds','arc7_color.dds')
    write('materials/arcaneconduit/'+name+'.mat',text.encode())
groups=defaultdict(list)
scene=tm.Scene()
pivots={'CordA':(0,254,84),'CordB':(0,254,12),'Frame':(0,0,0),'Carousel':(0,111,48),'Gem':(0,254,48),'Halo':(0,254,48),
        'Upper':(0,170,48),'Lower':(0,170,48),'Piston':(0,167,48)}
def part(m,c,j='Frame'):
    groups[j,c in (4,5)].append((m.triangles*.001,c))
def tube(a,b,r,c,j='Frame',n=16):
    part(tm.creation.cylinder(radius=r,segment=[a,b],sections=n),c,j)
def link(points,r,c,j='Frame'):
    for x,y in zip(points,points[1:]):tube(x,y,r,c,j,10)
def shell(profile,w,c,x=0,j='Frame',bevel=2):
    p=np.asarray(profile,float)
    v=[]
    for sign in [-1,1]:
        for u,s in [(w-bevel,1),(w,.90)]:
            v.extend([[x+sign*u,*yz] for yz in (p-p.mean(0))*s+p.mean(0)])
    part(tm.convex.convex_hull(np.array(v)),c,j)
def bolt(y,z,w,r=3):
    for sign in [-1,1]:
        tube((sign*(w-2),y,z),(sign*(w+1),y,z),r,1,n=12)
        tube((sign*w,y,z),(sign*(w+1.4),y,z),r*.55,6,n=6)
def sphere(center,r,c,j,scale=(1,1,1)):
    m=tm.creation.icosphere(subdivisions=1,radius=r)
    m.apply_scale(scale)
    m.apply_translation(center)
    part(m,c,j)
# The single concept pass has glTF +Z toward the heel. Weld only a
# topology copy so islands can be discarded without losing UV seams.
body=tm.load(Path(__file__).resolve().parents[1]/'assets/ARC7/base.glb',force='mesh',process=False)
topology=body.copy()
topology.merge_vertices(merge_tex=True,merge_norm=True)
islands=tm.graph.connected_components(topology.face_adjacency,nodes=np.arange(len(body.faces)),min_len=1)
body.update_faces(np.sort(max(islands,key=len)))
body.remove_unreferenced_vertices()
v=body.vertices[:,[0,2,1]]*[1,-1,1]
body.vertices=(v-v.min(0))/np.ptp(v,0)*[55,365,229]-[27.5,63,113]
# Cut away the baked drum, forks, crystal and stringing. The cut sits
# inside a solid stepped cuff behind the first moving chamber.
v,f,uv=tm.intersections.slice_faces_plane(body.vertices,body.faces,np.array([0,-1,0]),np.array([0,61,0]),uv=body.visual.uv)
body=tm.Trimesh(v,f,visual=tm.visual.TextureVisuals(uv=uv,material=body.visual.material),process=False)
body.update_faces(body.unique_faces() & body.nondegenerate_faces(height=.025))
body.remove_unreferenced_vertices()
# Share normals across the atlas seams, keeping separate UV corners.
points,idx=np.unique(body.vertices.round(5),axis=0,return_inverse=True)
idx=idx.ravel()
smooth=tm.Trimesh(points,idx[body.faces],process=False)
body.apply_scale(.001)
body.vertex_normals=smooth.vertex_normals[idx]
assert np.isfinite(body.visual.uv).all() and len(body.faces)>5000
print('Receiver',len(body.faces),'faces, section bounds',body.vertices[body.vertices[:,1]>.0609].min(0),body.vertices[body.vertices[:,1]>.0609].max(0))
scene.add_geometry(body,node_name='FrameReceiver')
groups['Frame',2].append((body.triangles,dict(uv=body.visual.uv[body.faces],n=body.vertex_normals[body.faces])))
body.visual.material.baseColorTexture.convert('RGB').save(out/'arc7_body.png')
subprocess.run([str(cs.sfpaths.location('texconv')),'-nologo','-y','-nogpu','-dx10','-f','BC7_UNORM_SRGB','-o',str(dest),str(out/'arc7_body.png')],check=True)
doc=tint.make_material(json.loads((live/'materials/arcaneconduit/arc_forms.mat').read_bytes()),'arc7_body',(1,1,1))
write('materials/arcaneconduit/arc7_body.mat',json.dumps(doc,indent=2).replace(tint.tint_mat_name('arc7_body'),'arc7_body').replace('arc_forms_color.dds','arc7_body.dds').encode())
shell([(56,2),(66,2),(66,86),(56,86)],29,0,bevel=1)
bolt(61,25,29);bolt(61,70,29)
# Heel cap, back strap, and rear sight bridge follow the ivory side study.
shell([(-62,-92),(-52,-104),(-9,-110),(-5,-96),(-51,-88)],20,3,bevel=2)
shell([(-60,-98),(-51,-107),(-10,-113),(-8,-107),(-52,-99)],16,0,bevel=1)
shell([(-43,58),(-31,79),(-13,86),(27,83),(33,73),(-13,70)],16,0)
# Enclose the reconstructed rear sight inside the stepped rail.
shell([(-16,77),(-10,98),(9,98),(18,94),(19,81)],13,0,bevel=1)
for s in [-1,1]:
    for y in [-6,-1,4]:
        tube((s*13,y,90),(s*13,y+2,96),.9,7,n=8)
    shell([(-53,-92),(-44,-82),(-12,-88),(-4,-92),(-10,-103),(-52,-101)],4,3,s*18,bevel=1)
    tube((s*18,-42,-93),(s*22.5,-42,-93),2.8,1,n=12)
shell([(-31,76),(-26,90),(-10,90),(-7,78)],11,1)
for s in [-1,1]:
    shell([(-29,85),(-25,94),(-12,94),(-11,84)],3,0,s*9,bevel=.6)
    shell([(-59,-92),(-36,-23),(-23,-12),(-31,-43),(-47,-93)],4,3,s*16,bevel=1)
    shell([(-18,-89),(-1,-34),(7,-20),(4,-43),(-9,-92)],3,1,s*14,bevel=1)
    shell([(8,26),(13,67),(32,77),(55,75),(55,64),(32,62),(24,29)],4,1,s*20,bevel=1)
    shell([(19,43),(27,73),(52,76),(48,67),(30,58)],3,3,s*23,bevel=1)
    shell([(-46,25),(-49,45),(-25,72),(-9,75),(6,71),(19,58),(13,25),(-18,19)],5,3,s*20,bevel=1.4)
    for y,z in [(-52,-94),(-32,-35)]:
        tube((s*12,y,z),(s*20,y,z),2.2,1,n=10)
shell([(55,-30),(64,-30),(72,-20),(72,9),(57,9),(60,-16)],11,1,bevel=1)
shell([(54,81),(54,94),(67,94),(71,81)],20,1,bevel=1)
# Hard-surface panels and recessed studs over the reconstructed receiver.
for s in [-1,1]:
    shell([(-40,35),(-23,68),(12,70),(20,57),(10,28),(-22,22)],4,3,20*s,bevel=1.4)
    shell([(-42,-28),(-25,-19),(-5,-30),(-22,-91),(-49,-85)],4,0,16*s,bevel=1.4)
    for i in range(9):
        y,z=-25-i*1.65,-34-5*i
        tube((s*20,y-7,z+3),(s*20,y+8,z-3),.76,1,n=8)
    link([(s*19,6,25),(s*22,20,21),(s*23,30,22)],2.6,4)
    for i in range(3):
        y=-21+i*6
        tube((s*25.6,y,45),(s*25.6,y+5,55),1.2,2,n=8)
bolt(-29,35,25,3.4);bolt(6,58,25);bolt(-37,-80,19,2.4)
# An eight-place rotary cage with individually framed crystal charges.
for a,b,r,c in [(49,160,21,0),(60,73,33,1),(72,77,34,7),(77,80,32,6),(141,145,32,6),(145,158,35,1),(158,163,32,7)]:
    tube((0,a,48),(0,b,48),r,c,n=32)
for i in range(8):
    angle=i*math.pi/4
    x,z=25*math.cos(angle),48+25*math.sin(angle)
    sphere([x,111,z],9,4,'Carousel',(1,1.65,1))
    for start,end,c in [(79,91,2),(91,96,7),(126,131,7),(131,142,2)]:
        tube((x,start,z),(x,end,z),8,c,'Carousel')
    a=angle+math.pi/8
    x,z=30*math.cos(a),48+30*math.sin(a)
    tube((x,78,z),(x,144,z),3,7,'Carousel',8)
for s in [-1,1]:
    for top in [-1,1]:
        z=48+top*32
        link([(s*23,28,48+top*20),(s*23,56,z),(s*18,88,z),(s*16,158,z)],2.6,2 if top>0 else 4)
    for i in range(4):
        tube((s*23,42+i*4,68),(s*23,46+i*4,76),1.1,7,n=8)
for t in [-1,1]:
    z=48+t*36
    shell([(54,z-5),(164,z-6),(198,z+t*9),(96,z+6),(61,z+5)],16,3)
    bolt(91,z,16,2.5);bolt(151,z,16,2.5)
tube((0,156,48),(0,208,48),17,0,'Piston')
link([(18*math.cos(q),164+q*.58,48+18*math.sin(q)) for q in np.linspace(0,16*math.pi,145)],1.65,2,'Piston')
tube((0,199,48),(0,205,48),12,4,'Piston')
# Separate fork shoes and recessed light guides. The front aperture stays open.
for sign,j in [(1,'Upper'),(-1,'Lower')]:
    def arc(r,theta,x=0):
        t=math.radians(theta)
        return (x,254-r*math.cos(t),48+sign*r*math.sin(t))
    # Wider split outboard tracks and insulated centre lead seen from above.
    for s in [-1,1]:
        for i in range(5):
            a,b=34+18*i,52.2+18*i
            shell([arc(r,t)[1:] for r in (58,71) for t in (a,b)],3.6,0,s*15,j,bevel=.75)
            shell([arc(r,t)[1:] for r in (69,72) for t in (a+1,b-1)],2.6,1,s*15,j,bevel=.4)
        link([arc(68,t,s*9) for t in range(44,122,5)],1.15,2,j)
        for t in [56,89,117]:
            y,z=arc(63,t)[1:]
            tube((s*17,y,z),(s*19,y,z),1.65,7,j,n=10)
    link([arc(68,t) for t in range(44,124,4)],2.65,0,j)
    for i in range(11):
        a,b=12+i*11,23.4+i*11
        shell([arc(r,t)[1:] for r in [43,66] for t in [a,b]],15,1,j=j,bevel=1)
        shell([arc(r,t)[1:] for r in [53,68] for t in [a,b]],16,3 if i!=9 else 6,j=j,bevel=1)
    for s in [-1,1]:
        link([arc(47,t,15*s) for t in range(14,119,5)],1.7,4,j)
        link([arc(51,t,15*s) for t in range(15,117,5)],1.2,2,j)
    shell([(153,48+sign*18),(181,48+sign*10),(218,48+sign*46),(172,48+sign*48)],18,7,j=j)
    tube((0,254,48+sign*46),(0,254,48+sign*38),6,6,j)
    tube((0,254,48+sign*38),(0,254,48+sign*36),4,5,j)
    cord='CordA' if sign>0 else 'CordB'
    tube((0,254,48+sign*36),(0,254,48),.65,5,cord,8)
    for s in [-1,1]:
        link([(s*1.1*math.sin(t*math.pi),254+s*.75*math.sin(t*2*math.pi),48+sign*36*t)
              for t in np.linspace(0,1,9)],.35,4,cord)
# Alternating clear and blue facets retain shape against a bright sky.
gem=tm.creation.icosphere(subdivisions=1,radius=17)
gem.apply_scale((1,1,1.17))
gem.apply_translation((0,254,48))
for i,face in enumerate(gem.triangles):
    groups['Gem',True].append((face[None]*.001,5 if i%5 in (0,3) else 4))
for s in [-1,1]:
    for start in [0,math.pi]:
        link([(23*math.cos(q),254+23*math.sin(q),48+s*9+3*math.cos(q)) for q in np.linspace(start,start+2.55,20)],.58,5,'Halo')
# Dorsal rails and charge windows from the text-only concept.
for s in [-1,1]:
    shell([(32,80),(45,89),(160,89),(186,96),(189,88),(159,80)],3,0,s*13,bevel=.7)
    link([(s*8,42,86),(s*8,56,91),(s*8,147,91),(s*8,166,93)],1.25,2)
shell([(8,76),(14,95),(144,95),(165,82)],8,0,bevel=1)
shell([(-9,78),(-5,94),(30,96),(39,85),(37,77)],18,0,bevel=1)
for s in [-1,1]:
    link([(s*14,20,91),(s*14,35,94),(s*11,43,94),(s*11,135,94),(s*16,146,92)],1.65,2)
    for y in [23,30,48,54,92,131]:
        tube((s*13,y,90),(s*13,y,95),2,1,n=10)
    tube((s*10,154,85),(s*10,154,96),9,0)
    tube((s*10,154,95),(s*10,154,97),7,2)
    sphere((s*10,154,97),6,4,'Frame',(1,1,.6))
    shell([(76,77),(80,87),(144,87),(168,92),(175,80),(156,74)],4,3,20*s,bevel=1)
    shell([(80,17),(87,8),(152,7),(161,16),(151,19)],4,3,20*s,bevel=1)
    for z in [13,81]:
        for y in [89,148]:
            tube((s*22,y,z),(s*25,y,z),2,1,n=10)
        for i in range(4):
            y=123+4*i
            tube((s*24.2,y,z-2),(s*24.2,y+2,z+2),.9,1,n=8)
    for z in [16,80]:
        link([(s*23,37,z),(s*28,53,z),(s*28,70,z),(s*20,83,z)],1.45,2)
for y in [-2,5,12]:
    tube((0,y,93),(0,y,95),2,1,n=8)
for i in range(4):
    y=42+29*i
    tube((0,y,94),(0,y,96),5,1)
    tube((0,y,95.7),(0,y,96.6),3.3,4)
# Append to the unmodified motion-switch receiver, retaining every old block index.
source=out/'receiver.nif'
if not source.exists():
    source.write_bytes((live/rel).read_bytes())
f=cs.NifFile(source.read_bytes())
assert 'ArcStock_frame' in f.strings and 'ArcKit_sling' not in f.strings
def child(parent,idx,remove=False):
    node=cs.Node.parse(f.blocks[parent][1])
    children=list(node.children)
    if remove: children.remove(idx)
    else: children.append(idx)
    node.children=children
    f.blocks[parent]=('NiNode',node.encode())
def branch(parent,name,loc=(0,0,0)):
    add_node(f,'ArcKit_sling'+name,list(np.array(loc)*.001))
    idx=len(f.blocks)-1
    if parent:
        child(0,idx,True)
        child(parent,idx)
    return idx
def label(buf):
    return f.strings[struct.unpack_from('<I',buf,0)[0]]
kit=branch(0,'')
f.blocks[kit][1][16]|=1
branch(kit,'_ProjectileNode',(0,301,48))
nodes={key:branch(kit,'_'+key,v) for key,v in pivots.items()}
template=next(buf for ty,buf in f.blocks if ty=='BSGeometry' and len(buf)==189 and label(buf).startswith('ArcKit_smg_'))
assert cs.mesh_slots_at(template)==128
sh=f.blocks[struct.unpack_from('<i',template,120)[0]][1]
triangles=0
for (joint,lit),parts in groups.items():
    pivot=np.array(pivots[joint])*.001
    for col in ([] if lit==2 else sorted(set(c for m,c in parts))):
        v=np.concatenate([m for m,c in parts if c==col]).reshape(-1,3)
        mesh=tm.Trimesh(vertices=v,faces=np.arange(len(v)).reshape(-1,3),process=False)
        mesh.visual.face_colors=[*colors[col],255]
        scene.add_geometry(mesh,node_name=joint+str(col))
    for k,chunk in enumerate(co.chunks(parts)):
        path,data,v=co.bake(chunk,pivot)
        write('geometries/'+path.replace(chr(92),'/')+'.mesh',data)
        triangles+=len(v)//3
        g=bytearray(template)
        name='ArcKit_sling_'+joint+str(int(lit))+'_'+str(k)
        struct.pack_into('<I',g,0,f.string(name))
        g[16]&=254
        struct.pack_into('<13f',g,20,0,0,0,1,0,0,0,1,0,0,0,1,1)
        mid=(v.max(0)+v.min(0))/2
        half=v.max(0)-mid+.00001
        struct.pack_into('<10f',g,76,*mid,np.linalg.norm(half),*mid,*half)
        struct.pack_into('<II',g,129,len(v),len(v))
        g[145:186]=path.encode()
        mat=tint.MAT_DIR+('arc7_body' if lit==2 else 'arc7_flux' if lit else 'arc7')+'.mat'
        idx=len(f.blocks)
        struct.pack_into('<I',g,8,idx)
        struct.pack_into('<I',g,120,idx+1)
        shader=bytearray(sh)
        struct.pack_into('<I',shader,0,f.string(mat))
        extra=bytearray(struct.pack('<iI',f.string('MaterialID'),tint.material_id(mat)))
        f.blocks.extend([('NiIntegerExtraData',extra),('BSLightingShaderProperty',shader),('BSGeometry',g)])
        child(nodes[joint],idx+2)
raw=f.encode()
check=cs.NifFile(raw)
old=cs.NifFile(source.read_bytes())
assert check.blocks[1:len(old.blocks)]==old.blocks[1:]
assert cs.read_parents(check)==cs.read_parents(old)
assert list(cs.Node.parse(check.blocks[0][1]).children)==list(cs.Node.parse(old.blocks[0][1]).children)+[kit]
for ty,b in check.blocks:
    if ty=='BSGeometry' and label(b).startswith('ArcKit_sling_'):
        meshpath=stage/'geometries'/(b[145:186].decode()+'.mesh')
        mesh=co.read_mesh(meshpath)
        assert mesh.ok and (3*mesh.triangle_count,mesh.vertex_count)==struct.unpack_from('<II',b,129)
        assert tint.material_id(label(check.blocks[struct.unpack_from('<i',b,120)[0]][1]))==struct.unpack_from('<I',check.blocks[struct.unpack_from('<i',b,8)[0]][1],4)[0]
        assert (stage/label(check.blocks[struct.unpack_from('<i',b,120)[0]][1])).is_file()
write(rel,raw)
scene.export(out/'ARC-7.glb')
print('ARC-7',triangles,'triangles',len(groups),'batches',scene.bounds)
