"""CPU-only Conduit art pass. Run from the game root. Writes only to Build/ConduitStudio."""
from pathlib import Path
import sys, json, struct, subprocess, itertools
from math import pi, sin, cos
import numpy as np
import trimesh as tm
from PIL import Image
sys.path[:0]=['SFMAG/tools','PluginForge','.']
import conduit_orrery as co
from nif_collision import NifFile,Node

D=Path('Build/ConduitStudio')
OUT=D/'Data'
D.mkdir(parents=True,exist_ok=True)
colors=['20212b','495768','b98644','ddcfaa','33daf9','9450ef','ff892d','ebf9ff']
parts={}
def put(m,c):
    parts.setdefault(group,[]).append((m,c))

def tube(a,b,r,c,facets=24):
    put(tm.creation.cylinder(radius=r,segment=[a,b],sections=facets),c)

def slab(center,size,c,b=2):
    e=np.array(size)/2
    pts=[(e-np.eye(3)[i]*b)*sign+center for i in range(3)
         for sign in np.array(list(itertools.product([-1,1],repeat=3)))]
    put(tm.convex.convex_hull(np.array(pts)),c)

def grip(x0,x1,r,c):
    m=tm.creation.cylinder(radius=r,segment=[[x0,0,0],[x1,0,0]],sections=40)
    m.vertices=m.vertices*[1,9.95,13.25]+[0,397.15,-20.75]
    put(m,c)

group='ArcStock_frame'
grip(-225,-120,.955,0)
for x in range(-222,-123,5):
    grip(x,x+2,1,0)
for x in [-228,-121]:
    grip(x-2,x+3,1.19,2)
    grip(x-4,x-2,1.13,1)
grip(-120,-79,.84,1)
grip(-116,-113,.94,4)
# Twin load paths from the lower receiver to a fixed transverse palm bar.
def shell(profiles,c,inside=None):
    # Axial lofts with tapered shoulders. Return around the bore for sliding parts.
    count=32
    def ring(y,x,z,w,h):
        return [[x+w*cos(a),y,z+h*sin(a)] for a in np.arange(count)*2*pi/count]
    loops=[ring(*p) for p in profiles]
    if inside:
        loops += [ring(p[0],-80,-21,*inside) for p in (profiles[-1],profiles[0])]
    faces=[]
    for j in range(len(loops) if inside else len(loops)-1):
        for k in range(count):
            a,b=j*count+k,j*count+(k+1)%count
            u,v=(a+count)%(len(loops)*count),(b+count)%(len(loops)*count)
            faces.extend([[a,u,v],[a,v,b]])
    if not inside:
        for i in range(1,count-1):
            end=(len(loops)-1)*count
            faces.extend([[0,i,i+1],[end,end+i+1,end+i]])
    m=tm.Trimesh(np.vstack(loops),faces)
    m.fix_normals()
    assert m.is_volume
    put(m,c)

for y in [196,234]:
    # Land on the fixed underside of the chassis, behind the travelling rings.
    a=np.array([-24,y,7])
    joint=np.array([-46,y+18,-31])
    end=np.array([-80,276 if y==196 else 316,-12])
    tube(a,joint,10,1,24)
    axis=(joint-a)/np.linalg.norm(joint-a)
    for dist,r,col in [(10,13,2),(14,13,1),(19,11,3)]:
        p=a+dist*axis
        tube(p,p+axis*5,r,col,24)
    tube(joint,end,10,1,24)
    tube(joint+[-8,0,0],end+[-8,0,0],3,2,12)
    tube(joint+[0,0,-8],end+[0,0,-8],2.4,4,10)
    put(tm.creation.icosphere(subdivisions=2,radius=12).apply_translation(joint),1)
    y=end[1]
    tube([-65,y,-12],[-92,y,-12],17,2,12)
    tube([-92,y,-12],[-95,y,-12],10,0,12)
    tube([-95,y,-12],[-97,y,-12],6,3,6)
shell([(256,-78,0,5,6),(269,-79,-7,14,14),(286,-80,-10,16,18),
       (303,-80,-12,15,17),(321,-80,-15,16,19),(332,-80,-21,14,15)],1)
slab([-80,360,-21],[17,99,18],0,3)
shell([(375,-80,-21,16,18),(392,-80,-21,20,19),(404,-80,-21,17,17),(412,-80,-21,9,10)],1)
tube([-98,397.15,-20.75],[-61,397.15,-20.75],14,2)
tube([-61,397.15,-20.75],[-58,397.15,-20.75],9,4)
for z in [-11,-32]:
    tube([-80,327,z],[-80,383,z],5,3)
for y in [331,378]:
    shell([(y-3,-80,-21,18,20),(y,-80,-21,22,24),(y+3,-80,-21,18,20)],2)
for y in [271,281,291,301,311]:
    slab([-91,y,-11],[9,4,15],0,.6)
    slab([-95.5,y,-11],[1,2,10],4,.3)
group='Conduit_Damper'
shell([(339,-80,-21,19,21),(345,-80,-21,22,24),(353,-80,-21,22,24),
       (363,-80,-21,19,21)],1,(17,19))
for y in [342,360]:
    shell([(y-1,-80,-21,21,23),(y,-80,-21,22,24),(y+1,-80,-21,21,23)],2,(18,20))
tube([-100,351,-21],[-102,351,-21],8,0,8)
tube([-102,351,-21],[-103,351,-21],5,4,6)
tube([-103,351,-21],[-104,351,-21],2.5,7,6)

def review(groups,filename):
    scene=tm.Scene()
    for key in groups:
        for c in sorted(set(i for m,i in parts[key])):
            obj=tm.util.concatenate([m for m,i in parts[key] if i==c])
            obj.vertices=obj.vertices[:,[0,2,1]]*[1,1,-1]/1000
            obj.visual.face_colors=list(bytes.fromhex(colors[c]))+[255]
            scene.add_geometry(obj,node_name=key+'_'+str(c),geom_name=key+'_'+str(c))
    scene.export(D/filename)
review(['ArcStock_frame','Conduit_Damper'],'Yoke_v3.glb')

# Child geometry is local to each existing moving part. No second animation driver.
for j in range(3):
    group=f'ArcKit_smg_Ring{j}'
    for k in range(6):
        a=pi*k/3+pi*j/12
        def pt(r):return [r*sin(a),12*(j-1),r*cos(a)]
        tube(pt(34),pt(37),2,2,8)
        tube(pt(37),pt(37.7),1.3,4,8)
for suffix in ['','_001']:
    group='ArcKit_bow_Cam'+suffix
    for sign in [-1,1]:
        def axle(x):return [sign*x,0,0]
        tube(axle(56),axle(60),16,2,12)
        tube(axle(60),axle(61),13,0,12)
        tube(axle(61),axle(63),6,4,6)
        for k in range(3):
            a=k*2*pi/3
            tube([sign*61,9*cos(a),9*sin(a)],[sign*62,9*cos(a),9*sin(a)],1.8,3,6)
for side,sgn in [('L',-1),('R',1)]:
    for j in range(4):
        group=f'ArcKit_forearm_Fin{side}{j}'
        for z in [-40,-14]:
            tube([sgn*6,0,z],[sgn*10,0,z],3.6,2,8)
            tube([sgn*10,0,z],[sgn*11,0,z],2,3,6)
group='ArcKit_launcher_Drum_index'
for k in range(8):
    a=k*pi/4
    def rim(r):return [r*sin(a),-96,r*cos(a)]
    tube(rim(101),rim(105),5,2,8)
    tube(rim(105),rim(106),3,7 if k==0 else 4,6)

def save(rel,data):
    p=OUT/rel
    p.parent.mkdir(exist_ok=True,parents=True)
    p.write_bytes(data)

def finish():
    # Cell-local atlas. The existing exporter assigns corners inside each strip.
    for lit in [False,True]:
        key='orrery'+('_flux' if lit else '')
        label='studio'+('_flux' if lit else '')
        base=json.loads(Path('Data/Materials/ArcaneConduit',key+'.mat').read_text())
        doc=co.tint.make_material(base,label,(1,1,1))
        save('Materials/ArcaneConduit/'+label+'.mat',json.dumps(doc,indent=2).replace(
            co.tint.tint_mat_name(label),label).replace('orrery_', 'studio_').encode())
    y,x=np.indices((512,1024))
    cell=x//128
    rng=np.random.default_rng(731)
    grain=rng.normal(size=x.shape)
    brush=grain*1.6+np.sin(.8*x)+2*np.sin(x*.23)+rng.normal(size=(512,1))
    knurl=(np.sin((x+y)*pi/9)*np.sin((x-y)*pi/9))
    detail=np.where(cell==0,knurl*6+grain,brush)
    ramp=np.exp(-((x%128-64)/22)**2)
    base=np.array([list(bytes.fromhex(c)) for c in colors])[cell]
    albedo=base*(1+.28*((cell>=4)*ramp))[...,None]+detail[...,None]
    rough=np.array([195,125,88,124,55,50,46,40])[cell]+detail*2
    dy,dx=np.gradient(detail)
    normal=np.stack([128-dx*3,128-dy*3,255+x*0],axis=-1)
    folder=OUT/'Textures/ArcaneConduit'
    folder.mkdir(parents=True,exist_ok=True)
    for kind,img,fmt in [('color',albedo,'BC7_UNORM_SRGB'),('normal',normal,'BC5_UNORM'),('rough',rough,'BC4_UNORM')]:
        p=D/f'studio_{kind}.png'
        Image.fromarray(img.clip(0,255).astype('uint8')).save(p)
        subprocess.run([str(co.cs.sfpaths.location('texconv')),'-nologo','-y','-dx10','-nogpu','-f',fmt,
                        '-o',str(folder),str(p)],check=True,capture_output=True)

def attach():
    rel='Meshes/ArcaneConduit/weap_conduit.nif'
    f=NifFile((Path('Data')/rel).read_bytes())
    def ids(f):
        return {f.strings[struct.unpack_from('<I',b)[0]]:i for i,(t,b) in enumerate(f.blocks) if t=='NiNode'}
    root=ids(f)
    assert 'Conduit_Damper' not in root
    frame=root['ArcStock_frame']
    co.add_node(f,'Conduit_Damper',[0.,0.,0.])
    damper=len(f.blocks)-1
    def edit(i,child,remove=False):
        node=Node.parse(f.blocks[i][1])
        if remove:node.children.remove(child)
        else:node.children.append(child)
        f.blocks[i]=('NiNode',node.encode())
    edit(0,damper,True)
    edit(frame,damper)
    template=next(b for t,b in f.blocks if t=='BSGeometry' and f.strings[struct.unpack_from('<I',b)[0]]=='Chassis_solid')
    shader=f.blocks[struct.unpack_from('<i',template,120)[0]][1]
    assert len(template)==189 and template[4]==1
    for key,meshes in parts.items():
        for lit in [False,True]:
            chunk=[(m.triangles/1000,c) for m,c in meshes if (c>=4)==lit]
            if not chunk:continue
            path,data,v=co.bake(chunk,np.zeros(3))
            save('Geometries/'+path+'.mesh',data)
            idx=len(f.blocks)
            g=bytearray(template)
            label='Inlay_'+key.replace('Conduit_','').replace('ArcKit_','')+('_light' if lit else '')
            struct.pack_into('<I',g,0,f.string(label))
            struct.pack_into('<I',g,8,idx)
            g[16]&=254
            struct.pack_into('<13f',g,20,0,0,0,1,0,0,0,1,0,0,0,1,1)
            mid=(v.min(0)+v.max(0))/2
            half=v.max(0)-mid+.00001
            struct.pack_into('<10f',g,76,*mid,np.linalg.norm(half),*mid,*half)
            struct.pack_into('<I',g,120,idx+1)
            struct.pack_into('<II',g,129,len(v),len(v))
            g[145:186]=path.encode()
            mat=co.tint.MAT_DIR+('studio_flux' if lit else 'studio')+'.mat'
            sh=bytearray(shader)
            struct.pack_into('<i',sh,0,f.string(mat))
            extra=bytearray(struct.pack('<iI',f.string('MaterialID'),co.tint.material_id(mat)))
            f.blocks.extend([('NiIntegerExtraData',extra),('BSLightingShaderProperty',sh),('BSGeometry',g)])
            edit(ids(f)[key],idx+2)
    raw=f.encode()
    check=NifFile(raw)
    assert ids(check)==ids(f)
    assert damper in Node.parse(check.blocks[frame][1]).children
    save(rel,raw)

if __name__=='__main__':
    finish()
    attach()
