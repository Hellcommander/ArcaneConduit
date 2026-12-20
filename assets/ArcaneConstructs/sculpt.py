"""Smooth implicit anatomy, palette regions and blended armature weights."""
import os
os.environ['OPENBLAS_NUM_THREADS']='1'
import json,numpy as np,trimesh as tm
from skimage.measure import marching_cubes
from scipy.ndimage import gaussian_filter
from scipy.spatial.transform import Rotation
from pathlib import Path
from beast_roster import beast_names
D=Path(__file__).resolve().parent
W=D.parents[2]/'Build/FluxConstruct/Wisps'
bones={k:np.array(v) for k,v in json.loads((W/'Burrowback.json').read_text()).items()}
def make(i,name):
    wolf,bear,drake=i==0,i==1,i==2
    def val(*a):return a[i]
    step=val(.052,.062,.061)
    origin=np.array([-2.,-3.6,-.18])
    grid=np.mgrid[-2:2:step,-3.6:4.4:step,-.18:4.55:step].transpose(1,2,3,0).astype('f')
    field=np.full(grid.shape[:-1],-10.,'f')
    shapes=[]
    def ell(g,c,p,r,ang=0):
        p=np.array(p)
        r=np.array(r)
        rot=Rotation.from_euler('x',ang).as_matrix() if np.isscalar(ang) else ang
        transform=(rot/r).astype('f')
        scale=float(min(r))
        def dist(v):
            return (1-np.linalg.norm((v-p)@transform,axis=-1))*scale
        shapes.append((g,c,dist))
        size=abs(rot)@r+.26
        ix=tuple(slice(max(0,int(x)),int(y)+1) for x,y in zip((p-size-origin)/step,(p+size-origin)/step))
        a=field[ix];b=dist(grid[ix])
        k=min(.177,scale*.48)
        a[:]=np.maximum(a,b)+np.maximum(k-abs(a-b),0)**2/(4*k)
    def muscle(g,c,a,b,r,t=.1):
        v=b-a
        ell(g,c,(a+b)/2,[r,r,np.linalg.norm(v)*.5+t],tm.geometry.align_vectors([0,0,1],v)[:3,:3])
    # Linked rib cage, tucked abdomen and high haunches.
    w=val(.66,1.20,.98)
    ell('Spine_01',1,[0,-.41,1.64],[w,1.06,w*1.03],.06)
    ell('Spine_02',1,[0,.67,1.86],[w*.91,1.59,w*.89],.12)
    ell('Spine_03',1,[0,1.77,1.87],[w*1.12,1.14,w*1.19],.15)
    if wolf:ell('Spine_01',1,[0,-.51,1.97],[.71,1.04,.52])
    if bear:ell('Spine_03',1,[0,1.32,2.47],[1.04,1.21,.73])
    z=val(2.83,2.26,3.18)
    ell('Neck',1,[0,2.11,(z+1.91)/2],[w*.94,.81,val(1.04,1,1.39)],-.38)
    ell('Neck',2,[0,2.47,(z+1.61)/2],[w*.74,.55,val(.84,.85,1.17)],-.35)
    face=val(.62,.89,.72)
    ell('Head',1,[0,2.66,z],[face,.71,face*.93])
    ell('Head',1 if drake else 2,[0,3.27,z-.1],[face*(.71 if drake else .59),val(.66,.49,.72),.284],-.11)
    for sign in [-1,1]:
        for front in [True,False]:
            g='Leg_'+('F' if front else 'B')+('L' if sign<0 else 'R')+'_'
            a,m,t=[bones[g+str(k).zfill(2)] for k in range(1,4)]
            r=val(.224,.429,.343)
            shoulder=a+[-sign*.19,-.32 if front else .04,.09 if wolf and not front else .23]
            knee=m+[0,-.19 if front else .22,.18]
            hock=t+[0,-.12 if front else -.24,.34]
            ell(g+'01',1,shoulder,[r*1.56,r*1.93,.79],.18 if front else -.29)
            muscle(g+'01',1,shoulder,knee,r*1.31,.26)
            muscle(g+'02',1,knee,hock,r*.83,.19)
            muscle(g+'02',2 if wolf else 1,hock,t+[0,.04,.105],r*.72,.118)
            paw=t+[0,.135,r*.56-.01]
            ell(g+'03',2 if wolf else 1,paw,[r*1.04,r*1.43,r*.56])
            for j in [-1,0,1]:
                ell(g+'03',2 if wolf else 1,paw+[j*r*.61,r*.94,-r*.151],[r*.427,r*.715,r*.41])
    if bear:ell('Tail_01',1,[0,-1.41,1.68],[.24,.32,.24])
    else:
        path=np.array([[0,-.91,1.68],[0,-1.51,1.41],[0,-2.12,1.1],[0,-2.7,1.18],[0,-3.14,1.44]] if wolf else [[0,-.75,1.64],[0,-1.51,1.57],[0,-2.12,1.94],[0,-2.45,2.69],[0,-3.06,3.26]])
        for j,r in enumerate([.24,.332,.29,.157] if wolf else [.555,.41,.285,.17]):
            muscle('Tail_0'+str(j+1),2 if wolf and j==3 else 1,path[j],path[j+1],r,r*.82)
    v,f,_,_=marching_cubes(gaussian_filter(field,.68),0,spacing=(step,)*3,allow_degenerate=False)
    m=tm.Trimesh(v+origin,f,process=False)
    if m.volume<0:m.invert()
    assert m.is_watertight and m.body_count==1,(name,m.body_count)
    v=m.vertices.copy();f=m.faces.copy()
    v[:,2]=np.maximum(v[:,2],0)
    dist=np.array([fn(v) for _,_,fn in shapes]).T
    keys=list(dict.fromkeys(g for g,c,fn in shapes))
    values=np.array([dist[:,[j for j,(k,_,_) in enumerate(shapes) if k==g]].max(1) for g in keys]).T
    idx=values.argsort(axis=1)[:,-4:]
    weights=np.take_along_axis(values,idx,axis=1)
    weights=np.exp((weights-weights.max(1,keepdims=True))/.061)
    weights[weights<.038]=0
    weights/=weights.sum(1,keepdims=True)
    color=np.array([c for _,c,_ in shapes])[dist[f].mean(1).argmax(1)]
    center=v[f].mean(1)
    x,y,h=center.T
    color[(h<1.49+.08*y)&(abs(x)<w*.69)&(y>-.85)&(y<2.4)]=2
    if wolf:color[(h>2.14+.08*y)&(y<2.3)&(y>-1.55)]=3
    details=[]
    for g,c,pts,faces in json.loads((W/(name+'.json')).read_text()):
        p=np.mean(pts,axis=0)
        if g.startswith('Leg_') and c not in [0,6]:continue
        if g.startswith('Tail') and c!=7:continue
        if g.startswith('Spine') and not (drake and c in [3,7]):continue
        if g=='Neck' and not (drake and c==2 or wolf and c==3):continue
        if g=='Head':
            if bear and abs(p[0])>.55 and p[2]>2.7:
                pts=(np.array(pts)+[0,.112,.154]).tolist()
            elif c==1 and len(pts)>100:continue
            if bear and c==3 and p[2]<2.2:continue
            if c==2 and abs(p[0])<.01:continue
            if c in [0,4,5] and 3.13<p[1]<3.4:
                pts=((np.array(pts)-p)*.76+p+[0,-.022,0]).tolist()
        details.append([g,c,pts,faces])
    print(name,len(v),len(f),len(details),len(keys),int((weights[:,-1]<.999).sum()),flush=True)
    (W/(name+'_skin.json')).write_text(json.dumps([v.round(6).tolist(),f.tolist(),color.tolist(),keys,idx.tolist(),weights.round(6).tolist(),details],separators=(',',':')))
for i,n in enumerate(beast_names):make(i,n)
