"""Aster alternate art. Fit once, edit Body.glb and Bloom.glb, then export."""
import os,sys,json,math
from pathlib import Path
from types import SimpleNamespace
import numpy as np
import trimesh as tm
import conduit_body as body
os.environ['ARC_BODY']='Aster'
import conduit_orrery as co
D=co.ART
co.STAGE=body.ROOT/'Build/ConduitAster/Data'
TRAVEL=co.ASTER_TRAVEL

def check_travel():
    # The hinge travel lives in two places: the native motion and this exporter.
    import re
    h=body.ROOT/'ArcaneConduit/MadScience/plugins/ArcaneConduit/src/AsterMotion.h'
    if h.exists():
        m=re.search(r'kPetalTravel\s*=\s*([0-9.]+)f',h.read_text())
        assert m and abs(float(m.group(1))-TRAVEL)<1e-6,('AsterMotion::kPetalTravel differs from',TRAVEL)

def fit():
    body.SRC=D
    body.VIEWS_DIR=D
    body.job_glb=lambda job:D/'model.glb'
    # Keep TRELLIS's flower as the inner bud. Compress its silhouette into
    # a collar so no frozen copy sticks out through the articulated blades.
    original=body.fit
    def wrap(v):
        p,info=original(v)
        t=(p[:,1]-body.Y0)/(body.Y1-body.Y0)
        k=np.clip((t-.745)/.077,0,1)
        r=np.hypot(p[:,0],p[:,2]-body.BORE)
        s=1-k+k*np.minimum(1,.018/np.maximum(r,.00001))
        p[:,0]*=s
        p[:,2]=body.BORE+(p[:,2]-body.BORE)*s
        p[:,1]-=.048*np.clip((t-.8)/.2,0,1)
        return p,info
    body.fit=wrap
    layout=dict(flip_length=True,ring=[.48,.637],cage=[.637,.779],crown=.779,
        grip=[.218,.317],trigger=[.317,.36],gem=[.145,.218],mag=[.36,.48],
        focus_len=.25,iris_r=.014)
    body.cmd_fit(SimpleNamespace(job='aster',layout=json.dumps(layout)))
    bloom()

def braces():
    """Removable Aster optic. Only the low crystal emitters stay visible at rest."""
    scene=tm.Scene()
    def put(label,col,parts):
        m=tm.util.concatenate(parts)
        m.vertices=m.vertices[:,[0,2,1]]*[1,1,-1]/1000
        key=f'sights__{label}__{col}'
        scene.add_geometry(m,node_name=key,geom_name=key)
    def crystal(center,r):
        m=tm.creation.icosphere(subdivisions=2)
        m.vertices=m.vertices*np.array(r)+center
        return m
    def stroke(path,radius):
        return [tm.creation.cylinder(radius=radius,segment=[a,b],sections=8) for a,b in zip(path,path[1:])]
    # Offset the emitter gems to the flanks, below the height of the dial.
    gold=[];stones=[]
    for sign in (-1,1):
        for x,y,z in [(12,274,110),(32,576,108)]:
            gold.append(crystal([sign*x,y,z],[4,9,3.6]))
            stones.append(crystal([sign*x,y,z+1.9],[3.2,7,2.7]))
    put('Prism',2,gold)
    put('Prism',4,stones)
    height=co.P_SCOPE_R[2]*1000+co.cs.U_BOTTOM*1000
    # Rear blue crescents. No lower bar, centre post or opaque lens.
    rear=[];front=[]
    for sign in (-1,1):
        a=np.linspace(-.73,.73,19)
        rear+=stroke([[sign*7.6*math.cos(t),274,height+7.6*math.sin(t)] for t in a],.275)
        # Broken white diamond leaves an empty centre.
        front+=stroke([[sign*6.4,600,height+2.5],[sign*3.9,600,height],
                       [sign*6.4,600,height-2.5]],.37)
        front+=stroke([[0,600,height+sign*4.3],[0,600,height+sign*6.2]],.33)
    put('Conduit_AimGlyphRear',4,rear)
    put('Conduit_AimGlyphFront',7,front)
    scene.export(D/'Braces.glb')

def bloom():
    braces()
    scene=tm.Scene()
    meta=json.loads((D/'Body.json').read_text())
    piv=meta['pivots']
    def put(name,col,mesh,pivot):
        piv[name]=list(np.array(pivot)/1000)
        key=f'barrel__{name}__{col}'
        mesh.vertices=mesh.vertices[:,[0,2,1]]*[1,1,-1]/1000
        mesh.visual=tm.visual.ColorVisuals(mesh,face_colors=list(bytes.fromhex(co.COLORS[col]))+[255])
        scene.add_geometry(mesh,geom_name=key,node_name=key)
    def jewel(center,scale):
        m=tm.creation.icosphere(subdivisions=2)
        m.vertices=m.vertices*np.array(scale)+center
        return m
    def tube(a,b,r):
        return tm.creation.cylinder(radius=r,segment=[a,b],sections=10)
    axis=np.array([0.,1.,0.])
    hub=np.array([0.,785.,60.])
    piv['Conduit_Ring_Iris']=[0,.722,.06]
    from scipy.spatial.transform import Rotation
    tips=meta.get('petal_tips',{})
    for i in range(8):
        a=(i+.5)*math.pi/4
        rad=np.array([math.cos(a),0.,math.sin(a)])
        side=np.cross(axis,rad)
        root=np.array([0.,696.,60.])+rad*16
        rows=[(0,0,3,2),(10,1,6,3),(25,1,8.8,4.4),(37,2,7,3.6),(47,4,4,2.6),(54,6,.45,.45)]
        points=[];edges=[[],[]]
        for y,r,w,h in rows:
            center=root+axis*y+rad*r
            points.extend([center+side*w,center+rad*h,center-side*w,center-rad*h])
            for j in range(2): edges[j].append(center+side*w*(1-2*j))
        blade=tm.convex.convex_hull(np.array(points))
        name=f'Conduit_Petal{i}'
        if meta.get('source') != 'model.glb + Aster.png':
            put(name,5 if i%2 else 4,blade,root)
            put(name,2,tm.util.concatenate([tube(a,b,.85) for line in edges for a,b in zip(line,line[1:])]+[jewel(root,[3,4,3])]),root)
        rest=np.array(tips.get(name,center))
        put(name,7,jewel(rest,[1.9,2.4,1.9]),root)
        # Flux only appears once the hinge reaches its full travel (TRAVEL rad
        # about the outward tangent), so each ray starts at that open tip.
        tip=root+Rotation.from_rotvec(np.array([math.sin(a),0.,-math.cos(a)])*TRAVEL).apply(rest-root)
        ray=f'Conduit_Flux{i}'
        put(ray,[4,5,6,7][i%4],tube(tip,hub,1.25),tip)
        put(ray,7,jewel(hub,[2.4]*3),tip)
    put('Conduit_FluxCore',7,jewel(hub,[8]*3),hub)
    if meta.get('source') != 'model.glb + Aster.png': put('Conduit_FluxCore',4,jewel(hub,[10,11,10]),hub)
    scene.export(D/'Bloom.glb')
    (D/'Body.json').write_text(json.dumps(meta,indent=2))

if __name__=='__main__':
    cmd=sys.argv[1]
    if cmd=='fit':
        import runpy
        runpy.run_path(str(D/'sculpt.py'))
        bloom()
    elif cmd=='raw-fit': fit()
    elif cmd=='bloom': bloom()
    elif cmd in ('check','export','files'):
        assert co.body_active() and (D/'Bloom.glb').exists()
        check_travel()
        co.stage(cmd)
    else: raise SystemExit('fit | bloom | export | check | files')
