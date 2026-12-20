"""Six radial morphologies for the FogWisp bind pose. +Y forward, metres."""
import sys,json
from pathlib import Path
from math import sin,cos,pi,tau
import numpy as np,trimesh as tm
from scipy.interpolate import CubicSpline
root=Path(__file__).resolve().parents[3]
out=root/'Build/FluxMantles'
sys.path.insert(0,str(root/'ArcaneConduit/assets/ArcaneConstructs'))
from wisp_roster import wisp_names
bones={k:np.array(v) for k,v in json.loads((root/'Build/FluxConstruct/Wisps/wisp_bones.json').read_text()).items()}
R,H='Bell_Root','Bell_Dome'
Z=np.array([0.,0.,1.])
O=bones[R]
def radial(a):return np.array([cos(a),sin(a),0.])
def unit(v):return v/np.linalg.norm(v)
def make(i,name):
    def val(*params):return params[i]
    verts=[];faces=[];tiles=[];weights=[]
    def put(m,t,w):
        assert m.is_watertight and m.is_winding_consistent
        if m.volume<0:m.invert()
        assert m.volume>0
        faces.extend((m.faces+len(verts)).tolist())
        verts.extend(m.vertices.round(6).tolist())
        tiles.extend([t]*len(m.faces))
        weights.extend([{w:1.}]*len(m.vertices) if isinstance(w,str) else w)
    def oval(g,t,p,r,sub=2):
        m=tm.creation.icosphere(subdivisions=sub)
        m.vertices*=r
        put(m.apply_translation(p),t,g)
    def tube(g,t,path,width,flat=1.,axis=Z,n=8,steps=11):
        # Parallel transport the section to avoid flips on curled arms.
        params=np.linspace(0,1,len(path))
        s=CubicSpline(params,np.array(path))
        radii=CubicSpline(params,width)
        vertices=[];tri=[];skin=[]
        for j,f in enumerate(np.linspace(0,1,steps)):
            p=s(f);d=unit(s(f,1))
            if abs(axis@d)>.989:axis=np.eye(3)[np.argmin(abs(d))]
            b=unit(np.cross(d,axis));axis=unit(np.cross(b,d))
            r=max(.001,float(radii(f)))
            if isinstance(g,str):w={g:1.}
            else:
                k=min(len(g)-2,int(f*(len(g)-1)))
                u=f*(len(g)-1)-k
                u=u*u*(3-2*u)
                w={g[k]:1-u,g[k+1]:u} if g[k]!=g[k+1] else {g[k]:1.}
                w={k:float(v) for k,v in w.items() if v>1e-6}
            for h in range(n):
                a=tau*h/n
                vertices.append(p+r*(cos(a)*axis+flat*sin(a)*b))
                if not isinstance(g,str) and any(k.startswith('Tendril_') for k in g):
                    # Blend by distance along the actual limb, including the inside of the bend.
                    prefix=next(k for k in g if k.startswith('Tendril_')).rsplit('_',1)[0]+'_'
                    keys=[R,prefix+'Root',prefix+'Mid',prefix+'Tip']
                    axis2=unit(bones[keys[3]]-bones[keys[1]])
                    projected=np.array([bones[k]@axis2 for k in keys])
                    projected[0]=projected[1]-.18
                    depth=max(vertices[-1]@axis2,projected[-1]+.36*(f-.74))
                    k=int(np.clip(projected.searchsorted(depth)-1,0,2))
                    u=float(np.clip((depth-projected[k])/(projected[k+1]-projected[k]),0,1))
                    w={keys[k]:1-u,keys[k+1]:u}
                skin.append(w)
                if j:
                    x=n*j+h;y=n*j+(h+1)%n
                    tri.extend([[x-n,y-n,x],[x,y-n,y]])
        last=n*(steps-1)
        for h in range(1,n-1):tri.extend([[0,h+1,h],[last,last+h,last+h+1]])
        put(tm.Trimesh(vertices,tri,process=False),t,skin)
    radius=val(.354,.385,.361,.342,.315,.343)
    height=val(.348,.25,.303,.334,.278,.319)
    oval(R,0,O-Z*.039,[radius*.89,radius*.87,.188],3)
    bell=tm.creation.icosphere(subdivisions=4)
    bw=[]
    for k,(x,y,z) in enumerate(bell.vertices.copy()):
        a=np.arctan2(y,x)
        r=radius*(1+.056*cos(12*a+.67*z)*(1-z*z))*(1-.13*z)
        bell.vertices[k]=O+[x*r,y*r,.069+(height if z>0 else .186)*z]
        u=np.clip((z+.15)*1.34,0,1)
        bw.append({R:float(1-u),H:float(u)})
    put(bell,1,bw)
    # Ribs link the crown to its scalloped perimeter, with fine sensory canals.
    for j in range(12):
        a=j*tau/12
        u,l=radial(a),radial(a+pi/2)
        p=[O+u*(radius*r)+Z*(.069+height*z)-l*.018*z for r,z in
           [(0.07,.966),(.43,.917),(.784,.642),(.984,.308),(1.064,.015),(1.038,-.149)]]
        tube([H,H,H,H,R,R],val(2,2,2,[2,6,8][j%3],2,3),p,[.018,.061,.073,.066,.047,.012],.43,l,10,16)
        tube([H,H,H,H,R,R],6 if i!=3 else 4,[q+u*.014+Z*.017 for q in p],[.002,.006,.009,.008,.006,.001],.82,l,6,12)
        oval(R,4,O+u*(radius*1.045)+.04*Z,[.016,.016,.012],1)
    # Recessed lateral sensory pits replace the target-like front disc.
    for side in (-1,1):
        for j in range(3):
            a=pi/2+side*(.24+.199*j)
            u=radial(a);l=radial(a+pi/2)
            c=O+u*(radius*.997)-Z*(.012+j*.012)
            r=(.037 if i<4 else .046)-j*.007
            oval(R,0,c,[r*1.37,r*1.37,r*1.04])
            oval(R,4,c+.78*r*u,[r*.74,r*.74,r*.47])
            tube(R,3,[c+l*r*1.6,c+u*r*.74+Z*r,c-l*r*1.6],[.005,.014,.003],.62,Z,7,9)
    # Eight continuous muscular arms, each weighted through three moving links.
    for j in range(8):
        b='Tendril_%02d_'%j
        chain=[b+a for a in ['Root','Mid','Tip']]
        a,m,t=[bones[k] for k in chain]
        u=unit(a*[1,1,0]);l=np.cross(Z,u)
        side=(-1)**j
        length=val(.268,.166,.401,.248,.142,.216)*(1+.123*sin(5*j))
        p=[O+u*.212-.052*Z,O+u*.433-.078*Z+l*.048*side,a,m,t,
           t+u*.046-Z*length*.47+l*.04*side,t-u*.042-Z*length+l*.087*side]
        joints=[R,R,*chain,chain[-1],chain[-1]]
        tube(joints,1,p,[.073,.066,.043,.035,.026,.014,.002],.74,l,10,26)
        tube(joints,2,[v+Z*h for v,h in zip(p,[.047,.047,.031,.025,.018,.009,0])],[.018,.02,.012,.01,.005,.003,.001],.75,l,6,20)
        for k in range(3):
            oval(chain[k],4,[a,m,t][k]+Z*[.033,.026,.02][k],[.012-.002*k]*3,1)
        if i in (0,2,3):
            tube([R,chain[0],chain[1],chain[2]],6,[p[1]-.029*Z,a-.047*Z,t-.044*Z,t-.67*length*Z-l*.1*side],[.014,.011,.007,.001],.67,l,6,13)
    for j,L in enumerate('ABCD'):
        b='Vent_'+L+'_'
        mid=bones[b+'02'];u=unit((mid-O)*[1,1,0]);l=np.cross(Z,u)
        start=O+.193*u+.169*Z
        end=mid+Z*val(.236,.102,.193,.18,.047,.126)
        curve=[start,mid-.114*Z+.045*u,mid,end+.051*l+.033*u]
        w=[b+'01',b+'01',b+'02',b+'02']
        tube(w,2,curve,[.066,.054,.033,.002],.48,l,10,16)
        tube(w,4,[p+.018*u for p in curve],[.007,.01,.006,.001],.68,l,6,15)
    # Distinct silhouettes: cinders, lightning, veils, mineral fans, antennae.
    for j in range(12):
        a=tau*(j+.5)/12;u=radial(a);l=np.cross(Z,u)
        q=O+u*.27+.115*Z
        if i==0:
            tip=q+u*(.065+.037*cos(3*j))+Z*(.36+.128*sin(j*4))+l*.124
            p=[q,q+.102*u+.123*Z,q+.049*u+.24*Z+l*.078,tip]
            tube(H,2,p,[.061,.087,.042,.002],.39,l,9,15)
            tube(H,4,[v+off*u for v,off in zip(p,[.022,.022,.016,0])],[.017,.031,.012,.002],.45,l,7,15)
        elif i==1:
            p=[q,q+.155*u+.056*Z,q+.255*u+.155*Z-l*.078,q+.356*u+.241*Z-l*.196]
            tube(H,3,p,[.056,.041,.014,.001],.53,l,8,15)
            tube(H,4,[p[1],p[2]+l*.013,p[2]+.079*Z+l*.012],[.011,.006,.001],.8,l,6,8)
        elif i==2:
            if j in (2,3):continue
            p=[q,q+.129*u-.125*Z,q+.174*u-.297*Z+l*.075,q+.047*u-.544*Z+l*.181]
            tube(R,2,p,[.072,.123,.072,.002],.28,l,9,18)
            tube(R,6,[v+.024*u for v in p],[.022,.025,.013,.001],.43,l,6,16)
        elif i==3:
            p=[q,q+.086*u+.106*Z,q+.148*u+.244*Z+l*.084,q+.15*u+Z*(.324+.089*(j%3))+l*.182]
            tube(H,[2,6,8][j%3],p,[.032,.079,.059,.002],.31,l,6,10)
            tube(H,4,[v+off*u for v,off in zip(p,[.018,.018,.012,0])],[.009,.014,.006,.001],.62,l,5,10)
        elif j in (0,4,5,10):
            p=[q,q+.074*u+.094*Z,q+.18*u+.226*Z,q+.321*u+.275*Z-l*.062]
            tube(H,3,p,[.046,.025,.012,.003],.65,l,8,16)
            oval(H,4,p[-1],[.013]*3)
        elif i==5:
            tube(H,3,[q,q+.147*u+.058*Z,q+.257*u+l*.106+.076*Z],[.064,.042,.001],.37,l,8,11)
    assert len(weights)==len(verts) and all(abs(sum(w.values())-1)<1e-5 for w in weights)
    print(name,len(verts),len(faces),flush=True)
    (out/(name+'.json')).write_text(json.dumps([verts,faces,tiles,weights],separators=(',',':')))
for i,name in enumerate(wisp_names[:6]):make(i,name)

