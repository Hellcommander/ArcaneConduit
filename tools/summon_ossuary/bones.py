"""Articulated bone anatomy in FluxStoneGolem bind space. Source faces -Y."""
from release import root,out,base,species,ba,main,np,json,zipfile
from scipy.interpolate import CubicSpline
from skimage.measure import marching_cubes
from scipy.ndimage import gaussian_filter
from math import sin,cos,tau,pi
import trimesh as tm
with zipfile.ZipFile(base/'FluxFliers-MO2.zip') as z:(out/'original.ba2').write_bytes(z.read(main))
bank=dict(ba.read(out/'original.ba2'))
prefix='meshes\\actors\\fluxstonegolem\\'
(out/'skeleton.rig').write_bytes(bank[prefix+'characterassets\\skeleton.rig'])
(out/'clips').mkdir(exist_ok=True)
for k in ['idle','walkforward','runforward','meleeattack_claw01','ready_idle']:
    (out/'clips'/(k+'.af')).write_bytes(bank[prefix+'animations\\'+k+'.af'])
P,B,H='Pelvis','Spine','Head'
def unit(x):return x/np.linalg.norm(x)
def skull():
    step=.0082
    low=np.array([-.255,-.53,1.805])
    grid=np.mgrid[-.255:.26:step,-.53:.065:step,1.805:2.3:step].transpose(1,2,3,0)
    field=np.full(grid.shape[:-1],-1.)
    def shape(p,r,slant=0,cut=False):
        mat=tm.transformations.rotation_matrix(slant,[0,1,0])[:3,:3]
        d=(1-np.linalg.norm((grid-p)@(mat/r),axis=-1))*min(r)
        if cut:field[:]=np.minimum(field,-d)
        else:field[:]=np.maximum(field,d)+np.maximum(.021-abs(field-d),0)**2/.084
    shape([0,-.188,2.047],[.176,.193,.176])
    shape([0,-.28,2.047],[.158,.112,.119])
    shape([0,-.35,1.947],[.093,.07,.079])
    shape([0,-.392,1.991],[.024,.046,.065])
    for s in [-1,1]:
        shape([s*.112,-.325,1.96],[.056,.068,.041],-.29*s)
        shape([s*.143,-.263,1.964],[.029,.095,.024])
        shape([s*.073,-.367,2.073],[.089,.043,.033],-.14*s)
        shape([s*.073,-.391,2.016],[.057,.083,.055],-.18*s,True)
        shape([s*.014,-.418,1.95],[.016,.061,.041],-.22*s,True)
        shape([s*.17,-.32,2.015],[.033,.067,.042],0,True)
    v,f,_,_=marching_cubes(gaussian_filter(field,.36),0,spacing=[step]*3,allow_degenerate=False)
    m=tm.Trimesh(v+low,f,process=False)
    assert m.is_watertight and m.body_count==1
    if m.volume<0:m.invert()
    return m
def make(name,crystal,head):
    verts=[];tri=[];weights=[];tiles=[]
    def put(g,c,m):
        if m.volume<0:m.invert()
        assert m.is_watertight and m.is_winding_consistent
        tri.extend((m.faces+len(verts)).tolist())
        verts.extend(m.vertices.round(6).tolist())
        weights.extend([{g:1}]*len(m.vertices))
        tiles.extend([c]*len(m.faces))
    def oval(g,c,p,r,tilt=0,n=1):
        m=tm.creation.icosphere(subdivisions=n)
        m.vertices*=r
        m.apply_transform(tm.transformations.rotation_matrix(tilt,[0,1,0]))
        put(g,c,m.apply_translation(p))
    def tube(g,c,path,radii,flat=1,steps=11,sides=8):
        curve=CubicSpline(np.linspace(0,1,len(path)),path)
        profile=CubicSpline(np.linspace(0,1,len(radii)),radii)
        vs=[];fs=[]
        axis=np.eye(3)[np.argmin(abs(curve(0,1)))]
        for j,t in enumerate(np.linspace(0,1,steps)):
            tangent=unit(curve(t,1));b=unit(np.cross(tangent,axis));axis=unit(np.cross(b,tangent))
            w=max(float(profile(t)),.001)
            for k in range(sides):
                a=tau*k/sides
                vs.append(curve(t)+w*(cos(a)*axis+flat*sin(a)*b))
                x=j*sides+k;y=j*sides+(k+1)%sides
                if j:fs.extend([[x-sides,y-sides,x],[x,y-sides,y]])
        last=len(vs)-sides
        for k in range(1,sides-1):fs.extend([[0,k+1,k],[last,last+k,last+k+1]])
        put(g,c,tm.Trimesh(vs,fs,process=False))
    def longbone(g,p,q,w,bow):
        p=np.array(p);q=np.array(q)
        tube(g,1,[p,p*.53+q*.47+bow,q],w*np.array([1.12,1.34,.87,.72,.74,.83,1.31,1.15]),.91,16,10)
    put(H,2,head.copy())
    # Recess the iris behind the cutout rim. Bridge each jaw ramus to the hinge.
    for s in [-1,1]:
        oval(H,0,[s*.073,-.337,2.016],[.053,.013,.049],-.12*s,2)
        oval(H,5,[s*.073,-.352,2.017],[.011,.005,.008])
        oval(H,0,[s*.014,-.38,1.95],[.013,.008,.029],-.23*s)
        tube(H,1,[[s*.136,-.266,1.947],[s*.129,-.292,1.875],[s*.087,-.362,1.822],[s*.041,-.397,1.812],[0,-.403,1.812]],[.021,.026,.022,.023,.021],.83,14)
        for k in range(6):
            x=s*(k+.5)*.015
            y=-.404+.044*(k/5)**2
            for z,d in [(1.878,-1),(1.835,1)]:
                length=.021+(.006 if k==2 else 0)
                tube(H,2,[[x,y,z-d*.014],[x,y-.003,z],[x,y-.004,z+d*length]],[.006,.008,.005],1.22,4,6)
    # Retain equipment and articulated hands and feet from the original models.
    original=json.loads((root/'ArcaneConduit/assets/ArcaneConstructs'/(name[4:].lower()+'.json')).read_text())[name]
    for g,c,v,f in original['parts']:
        if '.' in g:
            limb,side=g.split('.');g=side+'_'+limb
        if g.endswith(('_Hand','_Foot')) or c in (3,7) or (crystal and c==5 and len(v)<50):
            put(g,c,tm.Trimesh(v,f,process=False))
    # Stacked vertebrae with posterior processes and a curved neck.
    for j in range(16):
        u=j/15
        p=np.array([0,.089-.251*max(0,(u-.67)/.33)**1.45,1.062+.827*u])
        r=.056-.022*u
        oval(B,1,p,[r,r,.041])
        tube(B,2,[p,p+[0,.049,0],p+[0,.106-.032*u,-.023]],[r*.65,r*.5,.01],steps=5,sides=6)
    tube(B,1,[[0,-.191,1.29],[0,-.224,1.44],[0,-.215,1.578],[0,-.195,1.664]],[.016,.036,.039,.058],.56)
    oval(P,1,[0,.065,.985],[.116,.087,.109],n=2)
    for s in (-1,1):
        side='L_' if s>0 else 'R_'
        def p(x,y,z):return np.array([s*x,y,z])
        for j in range(10):
            u=j/9;w=.25+.082*sin(pi*u)-.042*u;z=1.218+.402*u
            path=[p(.016,.088,z+.013),p(w*.61,.154,z+.054),p(w,.005,z+.011),p(w*.86,-.131,z-.041),p(w*.43,-.206,z-.077),p(.018,-.212,z-.043)]
            if j<3:path=path[:4]+[p(.155,-.187,z-.085)]
            tube(B,2,path,[.016,.019,.017,.015,.009 if j<3 else .015],.72,19,7)
        tube(B,2,[p(.003,-.19,1.65),p(.199,-.165,1.682),p(.38,-.028,1.657),p(.55,-.035,1.645)],[.034,.024,.026,.041])
        oval(B,1,p(.278,.114,1.546),[.134,.043,.142],s*.64,2)
        tube(B,1,[p(.247,.109,1.54),p(.399,.08,1.62),p(.535,-.014,1.641)],[.051,.041,.057])
        oval(P,1,p(.18,.043,1.027),[.14,.09,.103],-.58*s,2)
        tube(P,2,[p(.245,.04,.984),p(.203,-.049,.887),p(.105,-.108,.913),p(0,-.111,.94)],[.05,.037,.025,.034])
        longbone(side+'Arm',p(.548,-.035,1.645),p(.774,-.136,1.2),.051,p(.014,.019,0))
        oval(side+'Arm',2,p(.548,-.035,1.645),[.075,.073,.079],n=2)
        longbone(side+'Thigh',p(.235,.046,.973),p(.325,-.108,.572),.057,p(.033,-.014,0))
        oval(side+'Shin',2,p(.325,-.163,.572),[.058,.039,.061],n=2)
        for j in [-1,1]:
            longbone(side+'Forearm',p(.774+j*.033,-.136,1.2),p(.803+j*.04,-.39,.782),.025,p(j*.013,.006*j,0))
            longbone(side+'Shin',p(.325+j*.041,-.108,.572),p(.352+j*.035,.038,.18),.036 if j<0 else .022,p(j*.013,-.014,0))
    if not crystal:
        # Folded head binding and tapered torn panels below the belt.
        arc=np.linspace(0,tau,39)
        tube(H,4,[[.166*cos(a),-.202+.175*sin(a),2.123+.013*cos(a+.3)] for a in arc],[.024]*3,1.36,49,8)
        for j in range(-3,4):
            x=j*.067;z=.688+.055*abs(j)+.031*sin(j*4)
            tube(P,4,[[x,-.125,1.006],[1.04*x,-.16,.894],[1.17*x,-.19,z+.033],[1.23*x-.015,-.19,z]],[.046,.044,.035,.005],.19,11,8)
    else:
        for s in (-1,1):
            for j in range(6):
                x=.048+.031*j
                tube(H,3,[[s*x,-.183,2.117-j*.012],[s*x*1.11,-.19,2.19-j*.014],[s*x*1.49,-.222,2.324-j*.021]],[.024,.029,.002],.8,4,5)
    verts=[[-x,-y,z] for x,y,z in verts]  # positive Y actor bind space
    print(name,len(verts),len(tri),len(set(next(iter(row)) for row in weights)),flush=True)
    (out/(name+'.json')).write_text(json.dumps([verts,tri,tiles,weights],separators=(',',':')))
mesh=skull()
for i,n in enumerate(species):make(n,i,mesh)

