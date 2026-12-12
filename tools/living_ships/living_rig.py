"""Build living ship interchange assets from the unchanged SFMAG sources."""
import json, struct, sys, math, zipfile
from pathlib import Path
import numpy as np
from scipy.spatial import cKDTree
from scipy.ndimage import minimum_filter, maximum_filter
from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
sys.path.insert(0,str(next(p for p in HERE.parents if (p/'sfpaths.py').is_file())))
import sfpaths
sys.path.insert(0,str(sfpaths.GAME_ROOT/'SFMAG/tools'))
import hull_edits as he
from ship_fitout import _tris

SPEC = json.loads((HERE.parents[1]/'docs/living_ships/living_ships_rig_spec.json').read_text())['hulls']
OUT = HERE/'output'
YUP = np.array([[1,0,0],[0,0,1],[0,-1,0]])
STEP = .1

def floors(tri,deck):
    # Rasterize vertical ray hits by expanding each triangle's XY bounds.
    start=np.ceil(tri[:,:,:2].min(1)/STEP).astype(int)
    span=np.maximum(0,np.floor(tri[:,:,:2].max(1)/STEP).astype(int)-start+1)
    n=span.prod(1)
    idx=np.repeat(np.arange(len(n)),n)
    k=np.arange(len(idx))-(n.cumsum()-n)[idx]
    x,y=(start[idx]+np.c_[k%span[idx,0],k//span[idx,0]]).T
    a,b,c=tri[idx].astype(float).transpose(1,0,2)
    b-=a;c-=a
    dx,dy=x*STEP-a[:,0],y*STEP-a[:,1]
    with np.errstate(divide='ignore',invalid='ignore'):
        det=b[:,0]*c[:,1]-c[:,0]*b[:,1]
        u=(dx*c[:,1]-dy*c[:,0])/det
        v=(dy*b[:,0]-dx*b[:,1])/det
        valid=(u>=0)&(v>=0)&(u+v<=1)
        z=(a[:,2]+u*b[:,2]+v*c[:,2])[valid]
    x,y=x[valid],y[valid]
    order=np.lexsort((z,y,x))
    x,y,z=x[order],y[order],z[order]
    new=np.r_[True,(np.diff(x)!=0)|(np.diff(y)!=0)]
    depth=np.arange(len(x))-np.maximum.accumulate(np.where(new,np.arange(len(x)),0))
    gap=np.r_[np.diff(z),0]
    good=(depth%2==1)&(gap>=2.2)&~np.roll(new,-1)
    origin=np.array([x.min(),y.min()])-1
    base=np.full((np.ptp(x)+3,np.ptp(y)+3),np.nan)
    roof=base.copy()
    ids=np.flatnonzero(good)
    near=np.full(len(ids),deck['floor_z'])
    ids=ids[np.argsort(abs(z[ids]-near))[::-1]]
    key=(x[ids]-origin[0],y[ids]-origin[1])
    base[key]=z[ids]
    roof[key]=z[ids]+gap[ids]
    return base,roof,origin

def interior(job,s,tri):
    deck=s['interior']['main_deck']
    base,roof,origin=floors(tri,deck)
    X,Y=(np.indices(base.shape)+origin[:,None,None])*STEP
    lo=np.nan_to_num(base,nan=1000)
    hi=np.nan_to_num(base,nan=-1000)
    busy=np.zeros(base.shape,bool)
    placed={}
    missing=[]
    req=s['required_sockets']
    def place(name,w,d,score,tol=.15,front=0,light=False):
        shape=(2*math.ceil(w/2/STEP)+1,2*math.ceil(d/2/STEP)+1)
        low=minimum_filter(lo,shape)
        high=maximum_filter(hi,shape)
        relief=maximum_filter(lo,shape)-minimum_filter(hi,shape)
        valid=(relief<=(.25 if light else .65)) & (minimum_filter(np.nan_to_num(roof,nan=-1000),shape)-high>2)
        if job=='scSpaceShark':
            valid &= (X>=-3.8)&(X<=1.2)&(Y>=-7.3)&(Y<=6.7)
        if not light:
            valid &= ~maximum_filter(busy,shape)
        if front:
            for j in range(1,round(front/STEP)+1):
                path=np.roll(lo,-j,axis=1)
                valid &= (abs(path-base)<(.45 if early else .23))&~np.roll(busy,-j,axis=1)
        if not valid.any() and 'Bunk' in name and d>w:
            return place(name,d,w,score,tol)
        if not valid.any():
            missing.append(name)
            return
        quality=score+4*(high-low)+3*(relief>tol)
        i=np.unravel_index(np.argmin(np.where(valid,quality,np.inf)),base.shape)
        x,y=X[i],Y[i]
        if not light:
            busy[:] |= (abs(X-x)<=w/2+.07)&(Y>=y-d/2-.07)&(Y<=y+max(front,d/2)+.07)
        placed[name]=dict(pos=[x,y,roof[i]-.12 if light else high[i]+.012],support_depth_m=0 if light else high[i]-low[i]+.045,pad_m=[w,d],
            floor_check=dict(level=True,relief_m=high[i]-low[i],headroom_m=roof[i]-high[i]-.012))
    cx=np.mean(deck['x_range'])
    cy=np.mean(deck['y_range'])
    early=job in ('scFaunaAssault','scFaunaSpectre')
    if early:
        dockscore=abs(X+3)+abs(Y-2)+abs(lo+9) if job=='scBiometalDragon' else -abs(X-cx)+.08*abs(Y-cy)
        place('Mount_KittenDock',.8,.8,dockscore,front=1.7)
    if req.get('Mount_PilotSeat'):
        score=abs(X-cx)*.4-Y
        if job=='scSpaceSharkScout': score=.55*abs(X-cx)+abs(Y-3)
        if job=='scBiometalDragon': score=abs(X)+abs(Y-21)
        place('Mount_PilotSeat',.7,.7,score)
    if 'Mount_PilotSeat' in placed and req.get('Mount_KittenPerch_Cockpit'):
        x,y,z=placed['Mount_PilotSeat']['pos']
        dist=np.sqrt((X-x)**2+(Y-y)**2+(base-z)**2)
        place('Mount_KittenPerch_Cockpit',.4,.3,np.where(dist<=1.5,dist-.1*Y,1e6),.07)
        if 'Mount_KittenPerch_Cockpit' in placed and np.linalg.norm(np.array(placed['Mount_KittenPerch_Cockpit']['pos'])-[x,y,z])>1.5:
            del placed['Mount_KittenPerch_Cockpit']
    if req.get('Mount_KittenDock') and not early:
        dockscore=abs(X+3)+abs(Y-2)+abs(lo+9) if job=='scBiometalDragon' else -abs(X-cx)+.08*abs(Y-cy)
        place('Mount_KittenDock',.8,.8,dockscore,front=1.7)
    if job in ('scFaunaResearch','scFaunaSentinel'):
        main=base,roof,lo,hi,busy
        base,roof,_=floors(tri,s['interior']['other_decks'][0])
        lo=np.nan_to_num(base,nan=1000)
        hi=np.nan_to_num(base,nan=-1000)
        busy=np.zeros_like(busy)
        for j in range(req['Mount_Bunk_NN']):
            place(f'Mount_Bunk_{j+1:02}',1,2.2,abs(Y-cy)-.4*abs(X-cx))
        base,roof,lo,hi,busy=main
    if req.get('Mount_Hatch_Main'):
        span=.4 if job=='scFaunaSpectre' else .6
        arrival=abs(X-2.5)+abs(Y-3.5)+abs(lo+9) if job=='scBiometalDragon' else abs(X-cx)+abs(Y-cy)
        place('Mount_Hatch_Main',span,span,arrival)
    for key,w,d in [('Mount_Bunk',1,2.2),('Mount_CrewSeat',.7,.7),('Mount_Workbench',.8,.6),
                    ('Mount_KittenPerch',.4,.3),('Light_Interior',.3,.3)]:
        count=req.get(key+'_NN',0)
        for j in range(count):
            if f'{key}_{j+1:02}' in placed: continue
            goal=np.interp((j+.5)/count,[0,1],deck['y_range'])
            place(f'{key}_{j+1:02}',w,d,abs(Y-goal)+(-1)**j*.35*(X-cx),
                  .07 if 'Perch' in key else .15,1 if 'Crew' in key else 0,key.startswith('Light'))
    missing=sorted(set(missing)-placed.keys())
    return placed,missing


def anatomy(job,s,V):
    plan,role=s['body_plan'],s['role']
    bones={}
    lo,hi=V.min(0),V.max(0)
    size=(hi-lo)/2
    x,y,z=size
    def axis(t):
        # Follow offset organic centre lines, especially at narrow module joints.
        band=V[abs(V[:,1]-y*t)<.045*y]
        if not len(band): band=V
        a=np.median(band,0)
        a[1]=y*t
        return a
    def point(a,b,c):
        return axis(b)+size*[a,0,c]
    def bone(name,parent,p,q,kind='deform'):
        bones[name]=dict(name=name,parent=parent,head=list(p),tail=list(q),kind=kind,roll_deg=0)
        return name
    def chain(key,n,parent,p,q,kind='deform'):
        pts=np.linspace(p,q,n+1)
        for i in range(n):
            parent=bone(key+(f'_{i+1:02}' if n>1 else ''),parent,pts[i],pts[i+1],kind)
        return parent
    bone('Root',None,[0,0,0],[0,.5,0],'root')
    center=V.mean(0)
    bone('COM','Root',center,center+[0,.4,0],'control')
    walk=s['interior']['walkable']
    radial=plan.startswith('radial')
    n=2 if radial else (3 if role!='head' else dict(fish=6,fish_lamprey=6,whale=6,dragon=6,eel_ray=8,hexapod_beetle=3).get(plan,4))
    parent='COM'
    for i in range(n):
        # Stationary centre chain. Free appendages cannot move its children upstream.
        parent=bone(('Core' if walk or radial else 'Spine')+f'_{i+1:02}',parent,
                    axis(.64-1.28*i/n),axis(.64-1.28*(i+1)/n),'core' if walk or radial else 'deform')
    mid=list(bones)[2+n//2]
    first=list(bones)[2]
    if role in ('head','drone') and not radial:
        neck=first
        if plan in ('dragon','serpent_head'):
            neck=chain('Neck',3,first,axis(.46),axis(.78))
        bone('Head',neck,axis(.73),axis(.99))
        if plan in ('fish','fish_lamprey','whale','dragon','serpent_head'):
            bone('Jaw','Head',point(0,.69,-.16),point(0,.94,-.24))
    if role in ('tail','drone') or plan in ('fish','fish_lamprey','ray','moth_ray','dragon','whale'):
        tail=chain('Tail',2 if role=='drone' else 6 if 'ray' in plan or role=='tail' else 4,
                   parent,axis(.88 if role=='tail' else -.54),axis(-.99))
    if plan.startswith('fish') and role=='head':
        chain('Fin_Dorsal',2,mid,point(0,0,.31),point(0,-.25,.97))
        for sign,label in [(1,'Upper'),(-1,'Lower')]:
            bone('Fin_Caudal_'+label,tail,axis(-.86),point(0,-.97,.42*sign))
    if plan=='whale': chain('Throat',2,first,point(0,.4,-.3),point(0,.73,-.5))
    if plan=='hexapod_beetle': bone('Horn','Head',axis(.78),point(0,.98,.34))
    if plan=='cuttle': chain('Mantle',3,mid,axis(.1),axis(-.95))
    if radial: chain('Bell' if plan=='radial_jelly' else 'Dome',2,mid,center,point(0,0,.96))
    for i in range(8):
        a=i*math.pi/4
        r=np.array([math.cos(a),math.sin(a),0])*size
        num=f'{i+1:02}'
        if radial:
            tree=plan=='radial_tree'
            chain(('Branch_' if tree else 'Ring_')+num,3 if tree else 4,mid,center+.22*r,
                  .92*r+[0,0,z*(.55 if tree else -.65 if plan=='radial_jelly' else .1)])
        if plan=='cuttle':
            chain('Arm_'+num,3,'Head',axis(.55),point(.65*math.cos(a),.94,.5*math.sin(a)))
            bone('Organ_Plate_'+num,mid,center+.43*r,center+.63*r)
        if plan=='raft_brood': bone('Pouch_'+num,mid,center+.5*r,center+.75*r-[0,0,.4*z])
        if plan=='serpent_head':
            t=.6-i*.17
            bone('Fin_Spike_'+num,mid,point(0,t,.24),point(0,t-.08,.8))
    if plan=='fish_lamprey':
        for i in range(6):
            a=math.pi*i/3
            bone(f'Maw_{i+1:02}','Head',axis(.79),point(.35*math.cos(a),.96,.35*math.sin(a)))
    for sign,side in [(-1,'L'),(1,'R')]:
        def limb(key,n,p,q,base=mid):
            return chain(key.replace('@',side),n,base,point(sign*p[0],*p[1:]),point(sign*q[0],*q[1:]))
        if role=='head':
            limb('Organ_Lung_@',1,(.18,.21,0),(.42,.28,.08))
        if role in ('segment','drone') or plan in ('raft_brood','eel_ray','cuttle'):
            limb('Fin_Skirt_@' if plan=='cuttle' else 'Fin_@',5 if plan=='cuttle' else 4 if plan=='eel_ray' else 3 if role!='drone' else 1,(.23,.25,0),(.94,-.22,0))
        if plan in ('ray','moth_ray','dragon','ray_wing'):
            limb('Wing_@',5,(.2,.17,0),(.97,-.16,.08))
            if role=='head': limb('Cephalic_@',1,(.14,.5,0),(.4,.89,0),'Head')
            if 'Battery' in job: limb('Rib_@',5,(.2,-.12,0),(.89,-.43,0))
            if plan=='moth_ray':
                limb('Antenna_@',3,(.12,.56,.12),(.55,.98,.2),'Head')
                limb('Wing_Hind_@',3,(.15,-.24,0),(.76,-.64,0))
        if plan in ('fish','fish_lamprey'):
            limb('Gill_@',3,(.32,.53,.04),(.45,.24,.04),first)
            limb('Fin_Pectoral_@',2,(.32,.15,0),(.96,.08 if sign>0 else -.27,-.06))
            limb('Fin_Pelvic_@',1,(.22,-.27,-.1),(.52,-.46,-.26))
        if plan in ('fish_lamprey','eel_ray'):
            limb('Tentacle_@',4,(.18,.59,-.12),(.45,.97,-.36),'Head')
        if plan in ('whale','whale_fluke'):
            limb('Fluke_@',1,(.08,-.72,0),(.92,-.9,0),tail)
            if role=='head': limb('Flipper_@',2,(.24,.29,0),(.97,-.29,-.16))
        if plan=='hexapod_beetle':
            limb('Mandible_@',1,(.2,.52,0),(.4,.93,-.25),'Head')
            limb('Elytra_@',1,(.14,.25,.23),(.8,-.59,.54))
            for i,t in enumerate([.44,0,-.44]):
                limb(f'Leg_@_{i+1}',3,(.31,t,-.1),(.88,1.34*t,-.75))
    if role=='head': bone('Organ_Heart',mid,center,center+[0,0,.33*z])
    if job=='scSpaceShark':
        # Hand landmarks from the asymmetric in-game mesh. The tail curls upward.
        def trace(names,pts):
            for key,p,q in zip(names,pts,pts[1:]):
                bones[key].update(head=p,tail=q)
        def span(prefix,n,p,q):
            trace([prefix if n==1 else f'{prefix}_{i+1:02}' for i in range(n)],np.linspace(p,q,n+1).tolist())
        trace([f'Core_{i:02}' for i in range(1,7)],
              [[-1.6,7.8,.1],[-1.5,5,.6],[-1.45,2.4,.8],[-1.4,0,.9],
               [-1.5,-2.5,1],[-1.6,-5,1.2],[-1.8,-7.5,1.45]])
        span('Tail',4,[-1.8,-7.5,1.45],[-2.1,-11.65,1.65])
        trace(['Fin_Caudal_Upper'],[[-2.1,-11.65,1.65],[-1,-9.55,5.22]])
        trace(['Fin_Caudal_Lower'],[[-2.1,-11.65,1.65],[-2.9,-9,-2.8]])
        span('Fin_Dorsal',2,[-1.5,1.9,3.3],[-1.85,-2.25,4.65])
        span('Fin_Pectoral_L',2,[-3.5,-.5,-2],[-5.95,-3.5,-2.9])
        span('Fin_Pectoral_R',2,[1.1,.4,-.9],[5.95,1.35,-2.05])
        span('Fin_Pelvic_L',1,[-2.4,-4,-1.5],[-2.55,-6.8,-1.95])
        span('Fin_Pelvic_R',1,[-1,-4,-1.5],[-.85,-6.8,-1.85])
        span('Gill_L',3,[-3.1,5.8,.25],[-4.25,2,.15])
        span('Gill_R',3,[.2,5.8,.55],[1.15,2,.55])
        trace(['Head'],[[-1.6,7.8,.1],[-1.7,11.95,-.6]])
        trace(['Jaw'],[[-1.65,7.9,-1.6],[-1.85,10.2,-3.2]])
    return bones,mid

def weights(V,bones,s):
    # Sample along bones rather than weighting only to joint origins.
    keys=list(bones)
    ids=[];samples=[]
    for i,b in enumerate(bones.values()):
        if i<2: continue
        samples.extend(np.linspace(b['head'],b['tail'],5))
        ids.extend([i]*5)
    dist,idx=cKDTree(samples).query(V,k=20)
    candidates=np.array(ids)[idx]
    core=[i for i,k in enumerate(keys) if bones[k]['kind']=='core']
    mask=np.zeros(len(V),bool)
    a=s['interior']
    if a['walkable']:
        for d in [a['main_deck'],*a['other_decks']]:
            if not d: continue
            bounds=np.array([d['x_range'],d['y_range'],[d['floor_z']-1.5,d['floor_z']+d.get('headroom_m',4)+1]])
            mask |= ((V>=bounds[:,0]-.45)&(V<=bounds[:,1]+.45)).all(1)
    J=np.zeros((len(V),4),np.uint8)
    W=np.zeros(J.shape,float)
    for j in range(4):
        nearest=dist.argmin(1)
        I=np.arange(len(V))
        J[:,j]=candidates[I,nearest]
        W[:,j]=(dist[I,nearest]+s['size_m_widest']*.012)**-4
        dist[candidates==J[:,j,None]]=np.inf
    # Segment projection as in the toolkit whale rig, with normalized inverse
    # distance blending so even off-axis vertices retain valid influences.
    heads=np.array([b['head'] for b in bones.values()])
    vec=np.array([b['tail'] for b in bones.values()])-heads
    for j in range(4):
        delta=V-heads[J[:,j]]
        line=vec[J[:,j]]
        t=np.clip((delta*line).sum(1)/np.maximum((line*line).sum(1),1e-12),0,1)
        W[:,j]=(np.linalg.norm(delta-t[:,None]*line,axis=1)+s['size_m_widest']*.012)**-4
    if mask.any():
        centers=[np.mean([bones[keys[i]]['head'],bones[keys[i]]['tail']],0) for i in core]
        J[mask,0]=np.array(core)[cKDTree(centers).query(V[mask])[1]]
        W[mask]=[1,0,0,0]
    W=(W/W.sum(1)[:,None]).astype('<f4')
    assert np.allclose(W.sum(1),1) and np.all(np.isin(J[mask,0],core))
    return J,W,int(mask.sum())


def read_glb(path):
    with open(path,'rb') as f:
        f.seek(12)
        doc=json.loads(f.read(struct.unpack('<II',f.read(8))[0]))
        data=bytearray(f.read(struct.unpack('<II',f.read(8))[0]))
    return doc,data

def save(path,d,data):
    d['buffers'][0]['byteLength']=len(data)
    raw=json.dumps(d,separators=(',',':'),allow_nan=False).encode()
    raw+=b' '*(-len(raw)%4)
    data.extend(bytes(-len(data)%4))
    path.write_bytes(struct.pack('<4sIIII',b'glTF',2,28+len(raw)+len(data),len(raw),0x4e4f534a)+raw+
                     struct.pack('<II',len(data),0x004e4942)+data)

def accessor(d,data,i):
    a=d['accessors'][i]
    v=d['bufferViews'][a['bufferView']]
    dtype={5126:'<f4',5121:'u1',5123:'<u2',5125:'<u4'}[a['componentType']]
    width=dict(VEC2=2,VEC3=3,VEC4=4,MAT4=16,SCALAR=1)[a['type']]
    assert 'byteStride' not in v
    return np.frombuffer(data,dtype,a['count']*width,v.get('byteOffset',0)+a.get('byteOffset',0)).reshape(-1,width)

def add(d,data,values,kind,byte=False):
    a=np.asarray(values,dtype='u1' if byte else '<f4').reshape(len(values),-1)
    data.extend(bytes(-len(data)%4))
    desc=dict(bufferView=len(d['bufferViews']),componentType=5121 if byte else 5126,count=len(a),type=kind)
    if kind=='SCALAR':
        desc.update(min=a.min(0).tolist(),max=a.max(0).tolist())
    d['bufferViews'].append(dict(buffer=0,byteOffset=len(data),byteLength=a.nbytes))
    data.extend(a.tobytes())
    d['accessors'].append(desc)
    return len(d['accessors'])-1

def clips(d,data,bones):
    d['animations']=[]
    for name,sec in [('idle_breathe',4),('cruise_swim',3),('turn_L',2),('turn_R',2),
                     ('boost',1.4),('hit_head',.8),('land_deploy',2.4),('disabled',5)]:
        samplers=[];channels=[]
        t=np.linspace(0,1,61)
        time=add(d,data,t*sec,'SCALAR')
        for idx,(k,b) in enumerate(bones.items(),1):
            if b['kind']!='deform': continue
            angle=None
            axis=1
            side=-1 if '_L_' in k else 1
            wave=np.sin(2*np.pi*t)
            pulse=np.sin(np.pi*t)**2
            if name=='idle_breathe' and k.startswith(('Gill','Organ','Jaw')):
                angle=side*.45*wave
                axis=0 if k=='Jaw' else 1
            if name in ('cruise_swim','boost'):
                if k.startswith('Tail_'):
                    angle=(6 if name=='boost' else 4)*np.sin((4 if name=='boost' else 2)*np.pi*t-int(k[-2:])*.55)
                if k.startswith('Fin_Pectoral'):
                    axis=2
                    angle=side*(4*wave if name=='cruise_swim' else 12*pulse)
            if name.startswith('turn') and k.startswith(('Head','Tail_','Fin_Dorsal')):
                angle=(1 if name=='turn_L' else -1)*(9 if k=='Head' else -4)*pulse
            if name=='hit_head' and k in ('Head','Jaw'):
                axis=0
                angle=(12 if k=='Head' else -15)*np.sin(3*np.pi*t)*(1-t)**2
            if name=='land_deploy' and k.startswith(('Fin_Pectoral','Fin_Pelvic','Jaw')):
                axis=0 if k=='Jaw' else 2
                angle=(10 if k=='Jaw' else 14*side)*t*t*(3-2*t)
            if name=='disabled' and k.startswith(('Gill','Fin_Pectoral','Tail_')):
                axis=2 if 'Fin' in k else 1
                angle=side*((-10 if 'Fin' in k else 0)+1.4*wave)
            if angle is None: continue
            q=np.zeros((len(t),4))
            q[:,axis]=np.sin(np.radians(angle)/2)
            q[:,3]=np.cos(np.radians(angle)/2)
            channels.append(dict(sampler=len(samplers),target=dict(node=idx,path='rotation')))
            samplers.append(dict(input=time,output=add(d,data,q,'VEC4'),interpolation='LINEAR'))
        assert channels
        d['animations'].append(dict(name=name,channels=channels,samplers=samplers))

def supports(path,sockets):
    import trimesh
    scene=trimesh.Scene()
    for a in sockets:
        h=a.get('support_depth_m',0)
        if not h: continue
        w,d=a['pad_m']
        # Rounded lip and taper under a flat, full-width seating surface.
        verts=[];faces=[]
        for r,z in [(1,-h), (1.045,-.04),(1.04,-.012),(1,0)]:
            for j in range(4):
                x,y=[(1,1),(-1,1),(-1,-1),(1,-1)][j]
                for t in np.linspace(0,np.pi/2,7)+j*np.pi/2:
                    verts.append([r*(x*(w/2-.025)+.025*np.cos(t)),r*(y*(d/2-.025)+.025*np.sin(t)),z])
        for i in range(84):
            j=i+1 if i%28!=27 else i-27
            faces.extend([[i,j,j+28],[i,j+28,i+28]])
        for i in range(1,27): faces.extend([[0,i+1,i],[84,84+i,85+i]])
        m=trimesh.Trimesh((np.array(verts)+a['pos'])@YUP.T,faces,process=False)
        assert m.is_volume
        m.visual.vertex_colors=[56,106,110,255]
        scene.add_geometry(m,node_name='Pad_'+a['name'])
    if len(scene.geometry): scene.export(path)

def build(job,task):
    s=SPEC[job]
    dest=OUT/f'livingships_task{task}'
    dest.mkdir(exist_ok=True,parents=True)
    src=he.JOBS/job/'input/model.glb'
    d,data=read_glb(src)
    attr=d['meshes'][0]['primitives'][0]['attributes']
    P=accessor(d,data,attr['POSITION'])
    mesh=he.trimesh.load(src,process=False).to_geometry()
    R,scale,c,g=he.fit_frame(job,mesh)
    V=(P.astype(float)-c)@R.T*scale+g
    P[:]=V@YUP.T
    d['accessors'][attr['POSITION']].update(min=P.min(0).tolist(),max=P.max(0).tolist())
    del P
    if 'NORMAL' in attr:
        normals=accessor(d,data,attr['NORMAL'])
        normals[:]=normals@R.T@YUP.T
        del normals
    tri=_tris('Meshes/ArcaneConduit/hull_'+job+'.nif')
    bones,mid=anatomy(job,s,V)
    placed={}
    if s['interior']['walkable']:
        placed,_=interior(job,s,tri)
    for name,axis,direction in [('Link_Rear',1,-1),('Link_Front',1,1),('Mount_DockingPort',2,1),('Mount_LandingRamp',2,-1),('Sensor_Window',1,1)]:
        if not s['required_sockets'].get(name) and not (name=='Sensor_Window' and 'Mount_PilotSeat' in placed): continue
        pool=V
        if name=='Mount_LandingRamp' and 'Mount_Hatch_Main' in placed:
            hatch=placed['Mount_Hatch_Main']['pos']
            pool=V[np.linalg.norm(V[:,:2]-hatch[:2],axis=1)<.6]
            if not len(pool): pool=V
        if name=='Mount_DockingPort':
            pool=pool[np.abs(pool[:,1])<s['size_m_widest']*.15]
            if not len(pool): pool=V
        pt=pool[(direction*pool[:,axis]).argmax()]
        if job.startswith('scBiometalDragon') and name.startswith('Link_'):
            # Ignore decorative spikes and the dorsal crescent at the aft extremity.
            extent=direction*pool[:,1]
            band=pool[extent>extent.max()*.83]
            if job=='scBiometalDragon':
                band=band[band[:,2]<8]
            target=np.median(band,axis=0)
            target[1]=direction*max(direction*band[:,1])
            pt=band[np.linalg.norm(band-target,axis=1).argmin()]
        placed[name]=dict(pos=list(pt))
    sockets=[dict(name=k,parent=mid,yaw_deg=0,connect_point='P-'+k,**val) for k,val in placed.items()]
    required=[k.replace('_NN',f'_{i+1:02}') for k,n in s['required_sockets'].items() for i in range(n)]
    deferred=[] if s['interior']['walkable'] else [k for k in required if k in ('Mount_PilotSeat','Mount_Hatch_Main')]
    missing=sorted(set(required)-placed.keys()-set(deferred))
    J,W,protected=weights(V,bones,s)
    attr['JOINTS_0']=add(d,data,J,'VEC4',True)
    attr['WEIGHTS_0']=add(d,data,W,'VEC4')
    inv=[]
    ids={}
    for k,b in bones.items():
        p=YUP@b['head']
        parent=b['parent']
        ids[k]=len(d['nodes'])
        if parent:
            d['nodes'][ids[parent]].setdefault('children',[]).append(ids[k])
        rel=p-YUP@bones[parent]['head'] if parent else p
        d['nodes'].append(dict(name=k,translation=rel.tolist()))
        mat=np.eye(4)
        mat[:3,3]=-p
        inv.append(mat.T)
    for sock in sockets:
        k=sock['parent']
        d['nodes'][ids[k]].setdefault('children',[]).append(len(d['nodes']))
        d['nodes'].append(dict(name=sock['name'],translation=(YUP@(np.array(sock['pos'])-bones[k]['head'])).tolist(),
                               extras=dict(connect_point=sock['connect_point'])))
    d['skins']=[dict(name=job,skeleton=ids['Root'],joints=list(ids.values()),inverseBindMatrices=add(d,data,inv,'MAT4'))]
    d['nodes'][0]['skin']=0
    d['scenes'][0]['nodes'].append(ids['Root'])
    save(dest/(job+'_rigged.glb'),d,data)
    if job=='scSpaceShark':
        clipdir=OUT/'livingships_task2'
        clipdir.mkdir(exist_ok=True)
        clips(d,data,bones)
        save(clipdir/(job+'_clips.glb'),d,data)
    supports(dest/(job+'_supports.glb'),sockets)
    info=dict(hull=job,body_plan=s['body_plan'],units='metres',frame='JSON game XYZ, +Y nose +Z up. GLB Y-up (x,z,-y)',
              bones=list(bones.values()),sockets=sockets,core_bones=[k for k,b in bones.items() if b['kind']=='core'],
              protected_vertices=protected,vertices=len(V),unplaced=missing,deferred_until_deck=deferred,
              notes='Interchange preview. Use supports for level surfaces. Hatch is arrival marker. Ramp and port are anchors only. '+s.get('note',''))
    (dest/(job+'.skeleton.json')).write_text(json.dumps(info,indent=2))
    print(job,len(V),protected,missing,flush=True)
    render(dest,job,tri,bones,sockets)


def render(dest,job,tri,bones,sockets):
    for label,up,depth in [('top',0,2),('side',2,0)]:
        img=Image.new('RGB',(1680,1050),'#091522')
        draw=ImageDraw.Draw(img)
        font=ImageFont.truetype('arial.ttf',20)
        title=ImageFont.truetype('arialbd.ttf',34)
        scale=min(1180/np.ptp(tri[:,:,1]),805/np.ptp(tri[:,:,up]))
        def project(p):
            return (round(640+p[1]*scale),round(534-p[up]*scale))
        for i in range(-30,31):
            x=640+i*scale
            y=534+i*scale
            if 35<x<1245: draw.line((x,110,x,958),'#132536')
            if 110<y<958: draw.line((35,y,1245,y),'#132536')
        norm=np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0])
        norm/=np.maximum(np.linalg.norm(norm,axis=1,keepdims=True),1e-9)
        shade=np.clip(.42+.42*abs(norm[:,depth])+.26*norm[:,up]-.18*norm[:,1],0,1)
        points=np.stack([640+tri[:,:,1]*scale,534-tri[:,:,up]*scale],axis=2).astype(int).reshape(-1,6).tolist()
        colors=(shade[:,None]*[79,125,151]+[8,22,36]).astype(int).tolist()
        for i in np.argsort(tri[:,:,depth].mean(1)):
            draw.polygon(points[i],tuple(colors[i]))
        for b in list(bones.values())[2:]:
            p,q=map(project,[b['head'],b['tail']])
            color='#ffbe67' if b['kind']=='core' else '#63ecdd'
            draw.line((p,q),'#0d1927',8)
            draw.line((p,q),color,4)
            draw.circle(p,5,color,'#091522',2)
        draw.text((40,32),job+'   /   '+label.upper(),font=title,fill='white')
        draw.text((1270,40),'SOCKETS   /   +Y FORWARD',font=font,fill='#94bcd3')
        for i,a in enumerate(sockets):
            p=project(a['pos'])
            color='#ff92af' if 'Kitten' in a['name'] else '#faf8de'
            draw.circle(p,6,color,'#091522',2)
            draw.text((1270,106+i*min(34,820//len(sockets))),f"{i+1:02}   {a['name']}",font=font,fill=color)
            off=(i%4)*math.pi/2+.55
            q=(p[0]+int(27*math.cos(off)),p[1]+int(27*math.sin(off)))
            draw.line((p,q),color,1)
            draw.text(q,str(i+1),font=font,anchor='mm',fill=color,stroke_width=2,stroke_fill='#091522')
        for x,c,txt in [(40,'#ffbe67','Stationary core'),(270,'#63ecdd','Deform chain'),(490,'#ff92af','Robo-Kitten'),(690,'#faf8de','Ship sockets'),(925,'#94bcd3','1 m grid   /   Nose right')]:
            draw.text((x,986),txt,font=font,fill=c)
        img.save(dest/(job+'_'+label+'.png'))

def group(job):
    if job=='scSpaceShark': return 1
    if job in ('scBiometalDragon','scBiometalDragonSegment','scBiometalDragonTail'): return 3
    return 4 if SPEC[job]['role']=='head' else 5

if __name__=='__main__':
    for job in sys.argv[1:] or ['scSpaceShark']:
        build(job,group(job))

