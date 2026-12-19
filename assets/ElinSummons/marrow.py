"""Build rigid phalanges on the extended shared rig in imported bind space."""
from pathlib import Path
import numpy as np,json,trimesh as tm
from scipy.spatial.transform import Rotation
root=Path(__file__).resolve().parents[3]
out=root/'Build/ElinMotion/Digits'
bind={k:np.array(v) for k,v in json.loads((out/'bind.json').read_text()).items()}
def unit(v):return v/np.linalg.norm(v)
for model in ['ElinSkeletonWarrior','ElinCrystalSkeleton']:
    crystal='Crystal' in model
    v,f,t,w=json.loads((root/'Build/ElinOssuary'/(model+'.json')).read_text())
    keep=np.array([not any(k.endswith('_Hand') for k in row) for row in w])
    use=keep[np.array(f)]
    assert (use.all(1)==use.any(1)).all()
    faces=(keep.cumsum()-1)[np.array(f)[use.all(1)]].tolist()
    tiles=np.array(t)[use.all(1)].tolist()
    verts=np.array(v)[keep].tolist()
    weights=[row for row,k in zip(w,keep) if k]
    def put(g,c,m):
        if m.volume<0:m.invert()
        assert m.is_watertight and m.is_winding_consistent and m.volume>0
        faces.extend((m.faces+len(verts)).tolist())
        verts.extend(m.vertices.tolist())
        tiles.extend([c]*len(m.faces));weights.extend([{g:1.}]*len(m.vertices))
    for side,s in [('R_',-1),('L_',1)]:
        hand=side+'Hand'
        origin=bind[hand]
        z=unit(origin-bind[side+'Forearm'])
        x=unit(np.array([-s,0.,0.])+s*z*z[0])
        F=Rotation.from_rotvec(-s*.42*z).as_matrix()@np.column_stack([x,s*np.cross(z,x),z])
        X,Y,Z=F.T
        def pt(x,y,z):return origin+F@[x,y,z]
        def carpal(p,size,c):
            m=tm.creation.icosphere(subdivisions=1)
            m.vertices=(m.vertices*size)@F.T+p
            put(hand,c,m)
        def shaft(g,a,b,r,c=2,bend=.003,tip=False):
            d=unit(b-a)
            u=unit(np.cross(d,Y if abs(d@Y)<.94 else X))
            v=np.cross(d,u)
            profile=[(-.51,.44),(-.22,.85),(.12,1),(.51,.89)]
            rows=[(h*r,k) for h,k in profile]
            L=np.linalg.norm(b-a)
            rows.extend([(L*.32,.67),(L*.58,.61),(L*.76,.7),(L-.36*r,.94),(L,.96),(L+.37*r,.72),(L+.55*r,.35)])
            if tip:rows=rows[:6]+[(L*.77,.62),(L*.92,.49),(L,.27)]
            assert all(a[0]<b[0] for a,b in zip(rows,rows[1:]))
            vs=[];fs=[];n=9 if crystal else 11
            for i,(h,k) in enumerate(rows):
                for j in range(n):
                    angle=2*np.pi*j/n
                    lobe=1+.09*np.cos(2*angle)*k**4
                    p=a+d*h+Y*bend*np.sin(np.pi*h/L)
                    vs.append(p+r*k*lobe*(u*np.cos(angle)+.86*v*np.sin(angle)))
                    if i:
                        m=(i-1)*n+j;q=(i-1)*n+(j+1)%n
                        fs.extend([(m,q,q+n),(m,q+n,m+n)])
            last=len(vs)-n
            for j in range(1,n-1):fs.extend([(0,j+1,j),(last,last+j,last+j+1)])
            put(g,c,tm.Trimesh(vs,fs,process=False))
        for j in [-1,0,1]:
            carpal(pt(j*.044,.005,.009+.007*abs(j)),[.037,.036,.039],1)
        for j in range(4):
            carpal(pt((j-1.5)*.043,.009,.054-.004*abs(j-1)),[.032,.036,.034],2)
        for j,label in enumerate(['Index','Middle','Ring','Little']):
            g=side+label
            a,b=bind[g+'1'],bind[g+'2']
            inset=(1.5-j)*.010*X
            a=a+inset
            b=b+inset
            r=[.030,.031,.028,.024][j]
            shaft(hand,pt((j-1.5)*.046,.013,.053),a,r*1.09,2,.009)
            shaft(g+'1',a,b,r,2,.004)
            c=b+.009*Y-.077*Z-.003*(j-1.5)*X
            shaft(g+'2',b,c,r*.84,1,.003)
            shaft(g+'2',c,c+.068*Y-.026*Z,r*.72,5 if crystal else 2,.001,True)
        g=side+'Thumb'
        a,b=bind[g+'1'],bind[g+'2']
        b=b+.014*Y
        shaft(hand,pt(-.042,0,.009),a,.032,1)
        shaft(g+'1',a,b,.031,2,-.008)
        shaft(g+'2',b,pt(-.016,-.094,.161),.026,5 if crystal else 2,-.01,True)
    print(model,len(verts),len(faces))
    (out/(model+'.json')).write_text(json.dumps([verts,faces,tiles,weights]))
