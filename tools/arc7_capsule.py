"""Compact ARC-7 containment round. Y forward, millimetres before baking."""
from pathlib import Path
from math import sin, cos, pi
import struct
import numpy as np
import trimesh as tm
import conduit_orrery as co
from nif_collision import NifFile, Node

MODEL = r"ArcaneConduit\ARC7_Capsule.nif"
COLORS = ['191e28','4c5666','c47640','e5e2db','12d9ff','86faff','d5af6d','adb7c6']

def build(data: Path, preview: Path):
    f = NifFile((data/'Meshes/ArcaneConduit/proj_lobbinggrenade.nif').read_bytes())
    root = Node.parse(f.blocks[0][1])
    template = f.blocks[1][1]
    assert len(template)==189 and co.cs.mesh_slots_at(template)==128
    shader = f.blocks[struct.unpack_from('<i',template,120)[0]][1]
    flags, = root.extra
    assert f.blocks[flags][0]=='BSXFlags' and root.collision==-1
    root.children=[]
    root.extra=[1]
    f.blocks[:]=[f.blocks[0],f.blocks[flags]]
    groups=[[],[]]
    scene=tm.Scene()
    def add(mesh,c):
        groups[int(c in (4,5))].append((mesh.triangles*.001,c))
        mesh.visual.face_colors=[*bytes.fromhex(COLORS[c]),255]
        scene.add_geometry(mesh.copy().apply_scale(.001))
    def point(a,y,r):return [r*cos(a),y,r*sin(a)]
    def tube(a,b,r,c):add(tm.creation.cylinder(radius=r,segment=[a,b],sections=10),c)
    def ring(y,r,width,c):
        m=tm.creation.torus(major_radius=r,minor_radius=width,major_sections=32,minor_sections=8)
        m.apply_transform(tm.transformations.rotation_matrix(pi/2,[1,0,0]))
        add(m.apply_translation([0,y,0]),c)
    # A floating faceted core held between two ceramic end caps by six curved ribs.
    add(tm.creation.icosphere(subdivisions=1,radius=18).apply_scale([1,1.45,1]),4)
    for sign in (-1,1):
        tube([0,24*sign,0],[0,33*sign,0],22,1)
        tube([0,33*sign,0],[0,38*sign,0],17,3)
        tube([0,38*sign,0],[0,40*sign,0],11,0)
        tube([0,40*sign,0],[0,41*sign,0],8,5)
        for y,r,w,c in [(23,21,1.4,5),(27,22,1.7,2),(32,21,1.6,7),(36,17,1,2)]:
            ring(sign*y,r,w,c)
    for i in range(6):
        a=i*pi/3
        path=[point(a,y,r) for y,r in [(-26,21),(-16,26),(16,26),(26,21)]]
        for x,z in zip(path,path[1:]):tube(x,z,2.65,3 if i%2 else 7)
        tube(point(a,-15,28),point(a,15,28),.85,4)
    for sign in (-1,1):
        helix=[point(sign*u*2*pi,-21+42*u,20) for u in np.linspace(0,1,25)]
        for x,z in zip(helix,helix[1:]):tube(x,z,.68,5)
    ring(0,30,.85,4)
    entries={}
    for lit,parts in enumerate(groups):
        path,blob,v=co.bake(parts,np.zeros(3))
        entries['geometries/'+path.replace(chr(92),'/')+'.mesh']=blob
        idx=len(f.blocks)
        g=bytearray(template)
        struct.pack_into('<I',g,0,f.string('ARC7_Capsule_'+('Flux' if lit else 'Shell')))
        assert struct.unpack_from('<I',g,4)[0]==1
        struct.pack_into('<I',g,8,idx)
        g[16]&=254
        struct.pack_into('<13f',g,20,0,0,0,1,0,0,0,1,0,0,0,1,1)
        mid=(v.max(0)+v.min(0))/2
        half=v.max(0)-mid+.00001
        struct.pack_into('<10f',g,76,*mid,np.linalg.norm(half),*mid,*half)
        struct.pack_into('<I',g,120,idx+1)
        struct.pack_into('<II',g,129,len(v),len(v))
        g[145:186]=path.encode()
        mat=co.tint.MAT_DIR+('arc7_flux' if lit else 'arc7')+'.mat'
        assert (data/mat).is_file()
        sh=bytearray(shader)
        struct.pack_into('<I',sh,0,f.string(mat))
        extra=bytearray(struct.pack('<iI',f.string('MaterialID'),co.tint.material_id(mat)))
        f.blocks.extend([('NiIntegerExtraData',extra),('BSLightingShaderProperty',sh),('BSGeometry',g)])
        root.children.append(idx+2)
    f.blocks[0]=('NiNode',root.encode())
    raw=f.encode()
    assert Node.parse(NifFile(raw).blocks[0][1]).children==[4,7]
    entries['meshes/'+MODEL.replace(chr(92),'/').lower()]=raw
    preview.parent.mkdir(exist_ok=True,parents=True)
    scene.apply_transform(tm.transformations.rotation_matrix(-pi/2,[1,0,0]))
    scene.export(preview)
    print('Capsule',len(scene.geometry),'parts',scene.bounds)
    return entries

CRYSTAL = r"ArcaneConduit\ARC7_Crystal.nif"

def crystal(data, weapon, entries):
    """Share both actual fork meshes. Only the projectile root and local references change."""
    f = NifFile((data/'Meshes/ArcaneConduit/proj_lobbinggrenade.nif').read_bytes())
    root = Node.parse(f.blocks[0][1])
    flags, = root.extra
    assert f.blocks[flags][0]=='BSXFlags' and root.collision==-1
    root.children=[]
    root.extra=[1]
    f.blocks[:]=[f.blocks[0],f.blocks[flags]]
    for part in ('Gem','Halo'):
        name = 'ArcKit_sling_'+part
        node, = [Node.parse(buf) for kind,buf in weapon.blocks if kind=='NiNode'
                 and weapon.strings[struct.unpack_from('<I',buf)[0]]==name]
        child, = node.children
        kind, original = weapon.blocks[child]
        assert kind=='BSGeometry' and len(original)==189
        g=bytearray(original)
        assert struct.unpack_from('<I',g,4)[0]==1
        assert 'geometries/'+g[145:186].decode().replace(chr(92),'/')+'.mesh' in entries
        idx=len(f.blocks)
        for off,expected in [(8,'NiIntegerExtraData'),(120,'BSLightingShaderProperty')]:
            kind,src=weapon.blocks[struct.unpack_from('<I',g,off)[0]]
            assert kind==expected
            block=bytearray(src)
            label=weapon.strings[struct.unpack_from('<I',block)[0]]
            struct.pack_into('<I',block,0,f.string(label))
            struct.pack_into('<I',g,off,len(f.blocks))
            f.blocks.append((kind,block))
        struct.pack_into('<I',g,0,f.string('ARC7_Crystal_'+part))
        g[16]&=254
        root.children.append(idx+2)
        f.blocks.append(('BSGeometry',g))
    f.blocks[0]=('NiNode',root.encode())
    raw=f.encode()
    assert Node.parse(NifFile(raw).blocks[0][1]).children==[4,7]
    entries['meshes/'+CRYSTAL.replace(chr(92),'/').lower()]=raw
