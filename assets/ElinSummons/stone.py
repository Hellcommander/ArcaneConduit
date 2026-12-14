"""Weathered basalt guardian. Derive joint centres and proportions from the authored stone rig."""
from pathlib import Path
import numpy as np,trimesh as tm,json
from scipy.spatial.transform import Rotation
D=Path(__file__).resolve().parent
out=D.parents[2]/'Build/ElinMotion'
src=json.loads((D/'geometry.json').read_text())['ElinStoneGolem']
rng=np.random.default_rng(517)
verts=[];faces=[];tiles=[];weights=[]
def slab(b,c,p,r,tilt=0,depth=None):
    m=tm.creation.icosphere(subdivisions=depth or (3 if max(r)>.245 else 2))
    v=m.vertices.copy()
    axes=Rotation.from_euler('xyz',rng.uniform(-.24,.24,3)).as_matrix()
    q=v@axes
    d=np.sum(abs(q)**4.6,axis=1)**(1/4.6)
    for a in rng.normal(size=(13,3)):
        d=np.maximum(d,(q@a)/np.linalg.norm(a)/rng.uniform(.76,1.13))
    v/=d[:,None]
    plane=v[:,2]+v[:,0]*.27+v[:,1]*.13
    groove=np.exp(-((plane-rng.uniform(-.58,.58))/.097)**2)
    v*=(1-.105*groove+.024*np.sin(plane*15)+rng.normal(0,.022,len(v)))[:,None]
    v=(v*r)@Rotation.from_euler('y',tilt).as_matrix().T+p
    if 'Foot' in b:v[:,2]=np.maximum(.0,v[:,2])
    ob=tm.Trimesh(v,m.faces,process=True)
    ob.update_faces(ob.nondegenerate_faces())
    ob.remove_unreferenced_vertices()
    faces.extend((ob.faces+len(verts)).tolist())
    tiles.extend([int(c)]*len(ob.faces))
    weights.extend([{b:1.}]*len(ob.vertices))
    verts.extend((ob.vertices*[-1,-1,1]).round(6).tolist())
for b,c,v,f in src['parts']:
    if b in ('Head','Spine'):continue
    if '.' in b:b=b[-1]+'_'+b[:-2]
    lo,hi=np.percentile(v,[2,98],axis=0)
    p=(hi+lo)/2;r=(hi-lo)*.53
    if 'Foot' in b:p[2]=r[2]*.93
    if 'Arm' in b:r*=[.95,.93,.93]
    slab(b,c,p,r)
slab('Spine',7,[0,.035,1.33],[.374,.295,.454])
slab('Spine',6,[0,.015,1.6],[.56,.315,.282])
for j in range(4):
    slab('Spine',4 if j%2 else 6,[.015*(-1)**j,-.245,1.095+j*.105],[.235+.024*j,.097,.067],.09*(-1)**j)
for s in (-1,1):
    slab('Spine',2,[s*.25,-.254,1.62],[.268,.144,.165],-.32*s)
    for j in range(3):
        slab('Spine',6 if j!=1 else 8,[s*(.188+j*.095),.122,1.76+j*.021],[.089,.185,.177+j*.032],s*.45)
        slab('Spine',4,[s*.345,-.105,1.26+.098*j],[.112,.179,.065],-.42*s)
    for j in range(3):
        slab(('L' if s>0 else 'R')+'_Forearm',2,[s*.96,-.29+j*.055,.89+.095*j],[.106,.169,.074],s*.38)
slab('Head',7,[0,-.23,1.91],[.211,.222,.214])
slab('Head',4,[0,-.371,1.86],[.153,.105,.099])
slab('Head',6,[0,-.265,2.018],[.199,.176,.101],.08)
for s in (-1,1):
    slab('Head',5,[s*.071,-.457,1.942],[.062,.014,.009],-.18*s)
    slab('Head',2,[s*.096,-.399,1.99],[.118,.094,.041],-.21*s)
    slab('Head',6,[s*.131,-.392,1.887],[.041,.079,.064],s*.37)
slab('Head',2,[0,-.457,1.918],[.029,.036,.069])

# Preserve the random sequence above so the upper body keeps its existing facets.
keep=[not k.endswith(('_Foot','_Shin','_Thigh','_Hand')) for w in weights for k in w]
remap=np.cumsum(keep)-1
kept=[(remap[f].tolist(),tile) for f,tile in zip(faces,tiles) if keep[f[0]]]
faces,tiles=map(list,zip(*kept))
verts=[v for v,t in zip(verts,keep) if t]
weights=[w for w,t in zip(weights,keep) if t]
def column(b,c,sections,n=16):
    """Chisel a fluted column along offset cross sections, bottom to top."""
    start=len(verts)
    phase=rng.uniform(-.08,.08)
    chips=rng.uniform(.91,1.07,n)
    for i,(z,x,y,rx,ry) in enumerate(sections):
        for j in range(n):
            a=2*np.pi*j/n+phase+.043*np.sin(i*1.4)
            u,v=np.cos(a),np.sin(a)
            scale=chips[j]*rng.uniform(.965,1.035)/(abs(u)**3.6+abs(v)**3.6)**(1/3.6)
            h=z if z==0 else z+rng.uniform(-.006,.006)
            verts.append([-sign*x-rx*scale*u,-y-ry*scale*v,h])
            weights.append({b:1.})
            if i:
                a=start+n*(i-1)+j
                d=start+n*(i-1)+(j+1)%n
                faces.extend([[a,d,d+n],[a,d+n,a+n]])
                tiles.extend([c,c])
    end=start+n*(len(sections)-1)
    for j in range(1,n-1):
        faces.extend([[start,start+j+1,start+j],[end,end+j,end+j+1]])
        tiles.extend([c,c])
for sign,prefix in [(-1,'R_'),(1,'L_')]:
    thigh,shin,foot=[prefix+x for x in ('Thigh','Shin','Foot')]
    column(thigh,7,[(.51,.325,-.106,.068,.067),(.586,.323,-.098,.129,.127),(.73,.292,-.042,.17,.18),(.915,.246,.033,.19,.195),(1.039,.235,.043,.121,.128)])
    # Slanted outer quadriceps and overlapping inner lamella.
    column(thigh,6,[(.613,.4,-.148,.042,.059),(.688,.411,-.108,.089,.116),(.829,.392,-.05,.119,.171),(.947,.363,.008,.098,.139),(1.005,.345,.04,.044,.077)])
    column(thigh,2,[(.616,.28,-.184,.066,.04),(.663,.27,-.194,.092,.05),(.81,.238,-.152,.106,.082),(.921,.219,-.112,.078,.051)])
    column(shin,7,[(.119,.352,.04,.078,.07),(.216,.35,.032,.114,.113),(.421,.342,-.04,.158,.138),(.548,.325,-.096,.149,.135),(.635,.324,-.111,.092,.081)])
    column(shin,6,[(.226,.374,.091,.049,.056),(.376,.388,.079,.109,.11),(.46,.379,.033,.122,.128),(.524,.363,-.012,.088,.094)])
    column(shin,2,[(.161,.352,-.053,.058,.035),(.215,.35,-.078,.096,.055),(.391,.337,-.152,.125,.063),(.479,.328,-.193,.149,.066),(.504,.326,-.187,.117,.052)])
    column(shin,8,[(.45,.332,-.234,.047,.042),(.53,.325,-.233,.137,.086),(.601,.323,-.217,.153,.079),(.652,.319,-.198,.097,.045)],12)
    column(shin,4,[(.217,.456,.029,.034,.045),(.383,.481,-.031,.048,.105),(.519,.48,-.091,.05,.098),(.565,.469,-.095,.03,.058)],10)
    # Load-bearing heel and forefoot share a sole plane with a raised arch.
    column(foot,7,[(0,.352,.083,.141,.131),(.041,.352,.083,.168,.148),(.128,.352,.065,.164,.135),(.205,.352,.035,.126,.112),(.248,.352,.024,.091,.088)])
    column(foot,6,[(.013,.352,-.15,.177,.156),(.057,.352,-.122,.197,.21),(.139,.352,-.101,.179,.184),(.211,.352,-.045,.137,.112)])
    column(foot,2,[(.106,.352,-.186,.148,.112),(.151,.352,-.165,.166,.109),(.2,.352,-.097,.124,.077),(.218,.352,-.07,.085,.051)])
    # Three splayed basalt digits with dark sockets and ridged flint hooks.
    # Build in forefoot sections. The centre claw ends exactly on the push-off point.
    state=rng.bit_generator.state
    for j in (-1,0,1):
        x=.352+.134*j
        k=1-.13*abs(j)
        start=len(verts)
        column(foot,7,[(0,x,-.306,.063,.098),(.056,x,-.294,.077,.121),(.113,x,-.275,.069,.108),(.135,x,-.25,.048,.066)],12)
        column(foot,2,[(.071,x,-.335,.064,.068),(.115,x,-.312,.078,.088),(.161,x,-.296,.057,.071),(.18,x,-.263,.039,.042)],10)
        column(foot,6,[(.024,x,-.388,.066,.05),(.087,x,-.382,.077,.062),(.132,x,-.358,.063,.054),(.147,x,-.339,.045,.045)],12)
        for pt in verts[start:]:
            pt[0]-=sign*j*.29*(pt[1]-.25)
            pt[1]=.24+(pt[1]-.24)*k
        start=len(verts)
        # The spine of each talon is chipped, with a narrow polished cutting edge.
        rings=[(.358,.09,.048,.044),(.397,.097,.061,.057),(.434,.098,.058,.055),
               (.478,.087,.048,.046),(.513,.06,.031,.035),(.537,.029,.015,.022)]
        profile=[(1,0),(.75,.49),(.24,.83),(0,1.14),(-.32,.82),(-.84,.48),(-1,0),(-.68,-.64),(0,-1),(.72,-.58)]
        n=len(profile)
        for i,(d,h,rx,rz) in enumerate(rings):
            for l,(dx,dz) in enumerate(profile):
                verts.append([-sign*(x+j*.31*(d-.25))+dx*rx*k,.24+(d-.24)*k,h*k+dz*rz*k])
                weights.append({foot:1.})
                if i:
                    a=start+n*(i-1)+l
                    b=start+n*(i-1)+(l+1)%n
                    faces.extend([[a,b,b+n],[a,b+n,a+n]])
                    tiles.extend([8 if l in (2,3) else 4 if l in (7,8) else 6]*2)
        tip=len(verts)
        verts.append([-sign*(x+j*.093),.24+.31*k,0.])
        weights.append({foot:1.})
        for l in range(n):
            faces.append([tip-n+l,tip-n+(l+1)%n,tip])
            tiles.append(8 if l in (2,3) else 6)
        for l in range(1,n-1):
            faces.append([start,start+l+1,start+l]);tiles.append(7)
    # Advance the old toe draw count to leave the hands and opposite leg unchanged.
    rng.bit_generator.state=state
    for j in range(3):
        rng.uniform(-.08,.08);rng.uniform(.91,1.07,10);rng.uniform(-.006,.006,30)
# Hand frame: +X towards little finger, +Y dorsal, +Z towards the knuckles.
# Reuse the forearm axis so the hand is not bent in the bind pose.
for sign,prefix in [(-1,'R_'),(1,'L_')]:
    b=prefix+'Hand'
    wrist=np.array([sign*.803,-.390,.782])
    axis=wrist-np.array([sign*.774,-.136,1.20])
    axis/=np.linalg.norm(axis)
    across=np.array([sign,0.,0.])
    across-=np.dot(axis,across)*axis
    across/=np.linalg.norm(across)
    dorsal=np.cross(axis,across)*sign
    frame=Rotation.from_rotvec(-sign*.42*axis).as_matrix()@np.column_stack((across,dorsal,axis))
    def sweep(rows,tile,ref=(1.,0.,0.),power=2.7,n=14):
        pts=np.array([r[:3] for r in rows])
        start=len(verts)
        ref=np.array(ref)
        for i,((x,y,z,rx,ry),pt) in enumerate(zip(rows,pts)):
            tangent=pts[min(len(pts)-1,i+1)]-pts[max(i-1,0)]
            tangent/=np.linalg.norm(tangent)
            u=ref-tangent*np.dot(tangent,ref)
            u/=np.linalg.norm(u)
            v=np.cross(tangent,u)
            for j in range(n):
                a=2*np.pi*(j+.5)/n
                h,k=np.cos(a),np.sin(a)
                d=(abs(h)**power+abs(k)**power)**(-1/power)
                pos=pt+d*(h*rx*u+k*ry*v)
                verts.append(((wrist+frame@pos)*[-1,-1,1]).tolist())
                weights.append({b:1.})
                if i:
                    j0=start+n*(i-1)+j
                    j1=start+n*(i-1)+(j+1)%n
                    faces.extend([[j0,j1,j1+n],[j0,j1+n,j0+n]])
                    tiles.extend([tile,tile])
        end=len(verts)-n
        for j in range(1,n-1):
            faces.extend([[start,start+j+1,start+j],[end,end+j,end+j+1]])
            tiles.extend([tile,tile])
        if np.linalg.det(frame)<0:
            for tri in faces[-(2*n*len(rows)-4):]:tri.reverse()
    # Socket nests inside the forearm. The broad metacarpal arch tapers at the wrist.
    sweep([(0,0,-.092,.074,.068),(0,0,-.048,.104,.088),(0,0,.018,.098,.078),
           (0,0,.056,.107,.074),(0,0,.086,.113,.078)],7)
    sweep([(0,0,.004,.09,.068),(0,0,.034,.107,.076),(0,.002,.078,.132,.081),
           (0,.008,.124,.151,.077),(0,.015,.161,.151,.069),(-.007,.022,.19,.135,.05),
           (-.013,.024,.201,.112,.032)],6,n=20)
    # Individual bent digits. Section radii narrow at the creases.
    for j,(x,z,r) in enumerate([(-.114,.216,.041),(-.034,.222,.042),(.045,.211,.039),(.116,.187,.034)]):
        y=[.042,.05,.043,.027][j]
        sweep([(x*.66,.054,.074,r*.56,.017),(x*.81,.064,.119,r*.86,.023),
               (x*.94,y+.019,z-.043,r*.94,.03),(x,y,z-.009,r,.038),
               (x,y-.008,z+.007,r*.99,.039),(x,y-.032,z+.013,r*.88,.035),
               (x,y-.065,z+.011,r*.85,.033),(x*.99,y-.097,z+.006,r*.92,.035),
               (x*.98,y-.12,z-.008,r*.94,.033),(x*.96,y-.133,z-.034,r*.83,.031),
               (x*.93,y-.13,z-.063,r*.81,.029),(x*.87,y-.112,z-.085,r*.73,.024),
               (x*.83,y-.088,z-.093,r*.54,.017)],6,power=3.1,n=12)
    # Opposed thumb comes from the inner edge and rests over two curled fingers.
    sweep([(-.06,-.019,.033,.044,.045),(-.1,-.029,.065,.055,.056),
           (-.13,-.048,.094,.055,.06),(-.142,-.074,.119,.048,.053),
           (-.136,-.103,.14,.04,.045),(-.112,-.127,.153,.037,.042),
           (-.081,-.14,.158,.034,.038),(-.057,-.142,.16,.032,.036),
           (-.03,-.139,.161,.031,.032),(-.012,-.135,.161,.024,.026),
           (-.004,-.131,.16,.013,.014)],6,ref=(0,0,1),power=2.6,n=14)
print(len(verts),len(faces))
(out/'ElinStoneGolem.json').write_text(json.dumps([verts,faces,tiles,weights]))
