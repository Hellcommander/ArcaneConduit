"""Rebuild the four Conduit kits using the staged review inputs, CPU only.
Run from Starfield. Never writes the live Data folder.
"""
from pathlib import Path
import sys,struct,json,hashlib,shutil,subprocess
sys.path[:0]=['SFMAG/tools','PluginForge','.']
import numpy as np
import trimesh as tm
from PIL import Image
from math import sin,cos,pi
import conduit_orrery as co
from conduit_support import graft_support
from nif_collision import NifFile,Node
import ba2_pack

studio=Path('Build/ConduitStudio')
variants=studio/'Variants'
stage=studio/'Release'
out=stage/'Data'
data=Path('Data')
rel=Path('Meshes/ArcaneConduit/weap_conduit.nif')
original=stage/'baseline.nif'
if not original.exists():
    assert hashlib.sha256((data/rel).read_bytes()).hexdigest()=='f6f35c7e6fcbb31c06a1dec93f7081d89062e6330084b7057d25e71faf2fe1fe'
    shutil.copy2(data/rel,original)
f=NifFile(original.read_bytes())
review=NifFile((studio/'Data'/rel).read_bytes())
def name(file,g):
    return file.strings[struct.unpack_from('<I',g)[0]]
def ids():
    return {name(f,g):i for i,(kind,g) in enumerate(f.blocks) if kind=='NiNode'}
def save(path,blob):
    dest=out/path
    dest.parent.mkdir(exist_ok=True,parents=True)
    dest.write_bytes(blob)
def child(i,j,remove=False):
    node=Node.parse(f.blocks[i][1])
    if remove: node.children.remove(j)
    else: node.children.append(j)
    f.blocks[i]=('NiNode',node.encode())
def emit(parent,label,chunk,lit=False,existing=None):
    path,blob,verts=co.bake(chunk,np.zeros(3))
    save(Path('Geometries')/(path+'.mesh'),blob)
    if existing is None:
        g=bytearray(f.blocks[45][1])
        idx=len(f.blocks)
        shader=bytearray(f.blocks[struct.unpack_from('<I',g,120)[0]][1])
        mat=co.tint.MAT_DIR+('studio_flux' if lit else 'studio')+'.mat'
        struct.pack_into('<I',shader,0,f.string(mat))
        struct.pack_into('<I',g,0,f.string(label))
        struct.pack_into('<I',g,8,idx)
        struct.pack_into('<I',g,120,idx+1)
        g[16]&=254
        extra=bytearray(struct.pack('<iI',f.string('MaterialID'),co.tint.material_id(mat)))
        f.blocks.extend([('NiIntegerExtraData',extra),('BSLightingShaderProperty',shader),('BSGeometry',g)])
        child(ids()[parent],idx+2)
    else:
        g=f.blocks[existing][1]
        assert name(f,g)==label
    assert np.allclose(struct.unpack_from('<13f',g,20),[0,0,0,1,0,0,0,1,0,0,0,1,1])
    mid=(verts.min(0)+verts.max(0))*.5
    half=verts.max(0)-mid+.00001
    struct.pack_into('<10f',g,76,*mid,np.linalg.norm(half),*mid,*half)
    struct.pack_into('<II',g,129,len(verts),len(verts))
    g[145:186]=path.encode()
    return verts

# Use local coordinates only. Every original rest transform stays in the NIF.
rot=np.array([[1,0,0],[0,0,-1],[0,1,0]])
sources={'smg':variants/'smg.glb','bow':variants/'BowClearance/bow_shelf_proposal.glb',
         'forearm':variants/'Mechanics/forearm_relief.glb','launcher':variants/'Mechanics/launcher_relief.glb'}
for kit,src in sources.items():
    scene=tm.load_scene(src,process=False)
    baseline=tm.load_scene(variants/(kit+'.glb'),process=False)
    manifest=json.loads((variants/(kit+'.json')).read_text())
    assert scene.graph.transforms.parents==baseline.graph.transforms.parents
    for row in manifest:
        key=row['name']
        assert np.allclose(scene.graph[key][0],baseline.graph[key][0])
        if 'triangles' not in row:continue
        i=row['block']
        s=scene.geometry[scene.graph[key][1]]
        old=baseline.geometry[baseline.graph[key][1]]
        trim=key.startswith('Inlay_')
        if not trim and np.array_equal(s.vertices,old.vertices) and np.array_equal(s.vertex_normals,old.vertex_normals):continue
        assert np.array_equal(s.visual.uv,old.visual.uv)
        assert np.array_equal(s.faces,old.faces)
        assert name(review,review.blocks[i][1])==key
        tri=(s.vertices@rot.T)[s.faces]
        normals=(s.vertex_normals@rot.T)[s.faces]
        uvs=np.asarray(s.visual.uv)[s.faces]
        label=scene.graph.transforms.parents[key]
        v=emit(label,key,[(tri,dict(n=normals,uv=uvs))],key.endswith('_light'),None if trim else i)
        assert len(v)==tri.size//3,(key,len(v),tri.shape)
        print('Rebuilt',key,len(v))

# Millimetres in weapon space except for the explicitly local release nodes.
groups={}
def part(mesh,c):
    groups.setdefault(parent,[]).append((mesh.triangles/1000,c))
def pipe(a,b,r,c):
    part(tm.creation.cylinder(radius=r,segment=[a,b],sections=12),c)
def ring(y0,y1,inside,outside,c,z=155.16):
    obj=tm.creation.annulus(r_min=inside,r_max=outside,height=y1-y0,sections=48)
    obj.apply_transform(tm.transformations.rotation_matrix(-pi/2,[1,0,0]))
    obj.apply_translation([0,(y0+y1)*.5,z])
    part(obj,c)
def bead(a,y,r,z=155.16):
    return np.array([r*cos(a),y,z+r*sin(a)])
parent='ArcKit_launcher'
# A fixed breech socket carries two guides outside the full 106 mm drum sweep.
ring(288,302,74,111,0)
ring(294,299,110,114,2)
ring(301,339,108.5,112,1)
ring(332,340,108.5,115,2)
ring(324,328,111.8,113,5)
for a in (0,pi):
    pipe(bead(a,329,120),bead(a,465,120),7,1)
    pipe(bead(a,330,126),bead(a,464,126),2.2,4)
    for y in [339,453]:
        pipe(bead(a,y,113),bead(a,y,129),8,2)
        pipe(bead(a,y,128),bead(a,y,131),4.5,0)
ring(448,493,112,116,1)
for y in [448,483]: ring(y,y+8,112,119,2)
ring(471,475,116,117,5)
parent='ArcKit_launcher_Ram'
# This sleeve follows the real ram by inheritance. Its bearing overlaps
# the fixed shroud even at full extension, without entering the drum.
ring(-46,27,107,110,0,0)
for y in [-22,-11,0,11]: ring(y,y+3,109.9,110.7,3,0)
ring(21,31,82,111,1,0)
ring(24,28,109,113,2,0)
for k in range(8):
    a=k*pi/4
    pipe(bead(a,29,102,0),bead(a,35,102,0),4,5)

# Hinge knuckles pivot with the plates. A thin illuminated edge follows the hinge.
for side,sign in [('L',-1),('R',1)]:
    for i in range(4):
        parent='ArcKit_forearm_Fin'+side+str(i)
        pipe([sign*1,-15,0],[sign*1,13,0],3.6,1)
        pipe([sign*1,-16,0],[sign*1,-10,0],4.5,2)
        pipe([sign*1,9,0],[sign*1,14,0],4.5,2)
        pipe([sign*1,-9,0],[sign*1,-6,0],4.2,4)
# Segmented light rails, driven once per rig by the existing cast clock.
for kit,center,radius,col,count in [
    ('smg',[0,421,39.33],29,4,6),('bow',[-48,137.2,50],17,5,3),
    ('forearm',[0,130,78.25],23,4,4),('launcher',[0,482,155.16],121,5,8)]:
    owner='ArcKit_'+kit
    parent=owner+'_ReleaseFlux'
    co.add_node(f,parent,list(np.array(center)/1000))
    q=ids()[parent]
    if kit=='bow': f.blocks[q][1][16]|=1
    child(0,q,True);child(ids()[owner],q)
    for j in range(count):
        a=2*pi*j/count
        for i in range(5):
            def spot(k):return bead(a+k*.73*2*pi/(5*count),0,radius,0)
            pipe(spot(i),spot(i+1),1.7 if kit=='launcher' else 1.15,col if i<4 else 7)
for parent,parts in groups.items():
    for lit in (False,True):
        chunk=[(t,c) for t,c in parts if (c>=4)==lit]
        if chunk:emit(parent,'Trim_'+parent[7:]+('_light' if lit else ''),chunk,lit)

for p in (studio/'Data/Materials/ArcaneConduit').glob('studio*.mat'):
    save('Materials/ArcaneConduit/'+p.name,p.read_bytes())
for p in (studio/'Data/Textures/ArcaneConduit').glob('studio*.dds'):
    save('Textures/ArcaneConduit/'+p.name,p.read_bytes())

# Preserve original artwork and UV islands. Microrelief and satin wear are
# synthesized at the existing texel density and kept out of emissive layers.
from scipy.ndimage import gaussian_filter
cache={}
def coat(key):
    label=key.replace('arc_forms','loom')
    doc=json.loads((data/'Materials/ArcaneConduit'/(key+'.mat')).read_text())
    cloned=co.tint.make_material(doc,label,(1,1,1))
    raw=json.dumps(cloned,indent=2).replace(co.tint.tint_mat_name(label),label).replace(key,label)
    save('Materials/ArcaneConduit/'+label+'.mat',raw.encode())
    def read(kind):
        im=Image.open(data/'Textures/ArcaneConduit'/(key+'_'+kind+'.dds'))
        return np.asarray(im).astype('f')
    base=read('color')
    normal=read('normal')[:,:,:2]
    rough=read('rough')
    rgb=base[:,:,:3]
    gray=rgb.mean(2)
    rng=np.random.default_rng(417)
    grain=rng.normal(size=gray.shape)
    brush=gaussian_filter(grain,(.48,3.4))*4
    edge=np.clip((gray-gaussian_filter(gray,1.6))/23,0,1)
    wear=np.clip(gaussian_filter(grain,2)*4+.35,0,1)*edge
    if key=='arc_forms':
        # Eight finish bands. Avoid mixing across material strip boundaries.
        wear*=0
        x,y=np.meshgrid(np.arange(gray.shape[1]),np.arange(gray.shape[0]))
        brush+=np.where(x<64,2*np.sin((x+y)*.65)*np.sin((x-y)*.65),0)
    base[:,:,:3]=(rgb-120)*1.055+120+(brush*2+grain+wear*14)[:,:,None]
    rough=rough+brush*4-wear*27+grain*2
    gy,gx=np.gradient(brush*1.25+grain*.7)
    if normal.shape[:2]!=gray.shape:
        normal=np.tile(normal,(gray.shape[0]//normal.shape[0],gray.shape[1]//normal.shape[1],1))
    normal=normal+np.stack([-gx,gy],axis=2)*2
    normal=np.dstack((normal,np.full_like(gray,255)))
    output=out/'Textures/ArcaneConduit'
    for suffix,img,fmt in [('color',base,'BC7_UNORM_SRGB'),('normal',normal,'BC5_UNORM'),('rough',rough,'BC4_UNORM')]:
        p=stage/(label+'_'+suffix+'.png')
        Image.fromarray(np.clip(img,0,255).astype('uint8')).save(p)
        subprocess.run([str(co.cs.sfpaths.location('texconv')),'-nologo','-y','-dx10','-nogpu','-f',fmt,
                        '-o',str(output),str(p)],check=True,capture_output=True)
    return co.tint.MAT_DIR+label+'.mat'
for t,g in f.blocks:
    if t!='BSGeometry' or not name(f,g).startswith(('ArcKit_launcher_','ArcKit_bow_','ArcKit_smg_','ArcKit_forearm_')):continue
    shader=f.blocks[struct.unpack_from('<I',g,120)[0]][1]
    key=Path(name(f,shader)).stem
    if key not in ('arc_forms','arc_forms_smg','arc_forms_bow','arc_forms_launcher'):continue
    if key not in cache:cache[key]=coat(key)
    new=cache[key]
    struct.pack_into('<I',shader,0,f.string(new))
    extra=f.blocks[struct.unpack_from('<I',g,8)[0]][1]
    struct.pack_into('<I',extra,4,co.tint.material_id(new))
assert len(cache)==4
for mesh in sorted(graft_support(f, review)):
    save(mesh, (studio/'Data'/mesh).read_bytes())
save(rel,f.encode())
