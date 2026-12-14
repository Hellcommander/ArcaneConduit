"""Concept-guided retopology. Coordinates in millimetres, Y forward."""
from pathlib import Path
from collections import defaultdict
import sys,json,math
import numpy as np
import trimesh as tm
from PIL import Image
D=Path(__file__).resolve().parent
sys.path.insert(0,str(D.parents[1]/'tools'))
import conduit_body as body
from math import sin,cos,pi
A=np.asarray(Image.open(D/'Aster.png').convert('RGB'))
H,W=A.shape[:2]
assert (W,H)==(1942,809)
# Pad the concept atlas with a material strip for the cage and gold mouldings.
atlas=np.zeros((1024,2048,3),np.uint8)
atlas[:H,:W]=A
rough=np.full((1024,2048),95,np.uint8)
rough[:H,:W]=np.clip(155.-A.max(2)*.38,46,146)
paints=[[75,37,14],[195,119,49],[255,224,160],[255,246,201],[209,133,57],[119,64,28]]
for j,swatch in enumerate([paints,[[7,13,30],[38,58,99],[86,116,171],[19,28,54]],[[16,38,126],[45,185,255],[186,254,255],[29,81,233]],[[51,21,99],[159,77,237],[246,210,255],[94,52,191]]]):
    colors=np.array(swatch)
    atlas[840+j*44:884+j*44]=np.stack([np.interp(np.linspace(0,len(colors)-1,2048),np.arange(len(colors)),v) for v in colors.T],1).astype('uint8')
    rough[840+j*44:884+j*44]=68 if not j else 105

def UV(x,y):
    return np.column_stack((np.array(x)/2048,1-np.array(y)/1024))
pieces=defaultdict(list)
piv={}
def add(name,tier,m,uv,slot='barrel',origin=None):
    assert len(m.vertices)==len(uv)
    if origin is not None:piv[name]=list(np.asarray(origin,dtype=float)/1000)
    pieces[slot,name,tier].append((np.array(m.vertices),np.array(m.faces),uv))

# Sweep a circular section along a rail. Continuous frames keep the trim
# from twisting at the apex of each arch.
def rail(name,path,r,paint=0,origin=None,ref=(1,0,0),tier='solid',segments=9):
    # Navy rails (paint 1) are frosted enamel glass like the shell; gold and the grip stay solid.
    if tier=='solid' and paint==1 and name not in ('Conduit_Grip','Conduit_Trigger'):tier='enamel'
    path=np.array(path)
    def unit(w):return w/np.maximum(np.linalg.norm(w,axis=-1,keepdims=True),1e-8)
    t=unit(np.gradient(path,axis=0))
    b=unit(np.cross(t,ref));a=np.cross(b,t)
    phi=np.arange(segments)*2*pi/segments
    vv=path[:,None,:]+np.broadcast_to(r,len(path))[:,None,None]*(a[:,None,:]*np.cos(phi)[None,:,None]+b[:,None,:]*np.sin(phi)[None,:,None])
    ix=np.arange(len(path)*segments).reshape(-1,segments)
    i=ix[:-1].flatten();j=np.roll(ix[:-1],-1,1).flatten()
    ff=np.vstack([np.c_[i,j,j+segments],np.c_[j+segments,i+segments,i]])
    m=tm.Trimesh(vv.reshape(-1,3),ff,process=False)
    tex=UV(np.tile(1024+965*np.cos(phi+.85),len(path)),np.full(len(m.vertices),861+paint*44))
    add(name,tier,m,tex,slot=body.SLOT.get(name,"barrel"),origin=origin)
def gem(name,center,scale,paint,origin,tier='crystal',detail=2):
    m=tm.creation.icosphere(subdivisions=detail)
    uv=UV(1024+960*m.vertices[:,2],np.full(len(m.vertices),861+paint*44))
    m.vertices=m.vertices*scale+center
    add(name,tier,m,uv,slot=body.SLOT.get(name,'barrel'),origin=origin)
# Paired cubic contours cross a shallow arched section. Each border has
# explicit control points so there are no angular joints at the shoulders.
def curve(ctrl,n=22):
    t=np.linspace(0.,1.,n)[:,None]
    a,b,c,d=np.array(ctrl,dtype=float)
    return (1-t)**3*a+3*t*(1-t)**2*b+3*t*t*(1-t)*c+t**3*d

def leaf(name,pivot,left,right,normal,depth,paint=1,edge=1.1,tier=None):
    # Navy enamel leaves are frosted enamel glass, blue inlays clear glass, gold stays solid.
    tier=tier or {1:'enamel',2:'glass'}.get(paint,'solid')
    normal=np.array(normal,dtype=float)
    n=len(left)
    wave=np.sin(np.linspace(0,pi,n))
    phi=np.arange(12)*pi/6
    mid=.5*(left+right)
    span=.5*(left-right)
    vv=mid[:,None]+span[:,None]*np.cos(phi)[None,:,None]+normal*depth*(.12+.88*wave[:,None,None])*np.sin(phi)[None,:,None]
    ii=np.arange(n*12).reshape(n,12)
    a=ii[:-1].flatten();b=np.roll(ii[:-1],-1,axis=1).flatten()
    m=tm.Trimesh(vv.reshape(-1,3),np.vstack([np.c_[a,b,a+12],np.c_[b,b+12,a+12]]),process=False)
    if m.volume<0:m.invert()
    if tier=='glass':
        # Place the blue enamel scroll from the reference at the leading edge.
        uv=UV(np.repeat(np.linspace(1198,1254,n),12),np.tile(228+15*np.cos(phi),n))
    else:
        uv=UV(np.tile(1024+940*np.cos(phi+.7),n),np.full(n*12,861+44*paint))
    add(name,tier,m,uv,slot=body.SLOT.get(name,'barrel'),origin=pivot)
    for path in (left,right):
        rail(name,path,edge*(.24+.76*wave**.5),0,pivot,ref=normal,segments=8)

# The painting describes a stack of solids. Dimensions are in millimetres.
# Preserve all attachment axes without building any part from a silhouette.
for label,centre in dict(Cell=(0,160,12),Grip=(0,224,-37),Lattice=(0,198,107),
                         Mag=(0,331,62),Trigger=(0,276,6),Weave=(0,166,65)).items():
    piv['Conduit_'+label]=list(np.array(centre)/1000)

from scipy.interpolate import PchipInterpolator
def section(name,points,uv,tier='solid'):
    rows,sides,_=points.shape
    ix=np.arange(rows*sides).reshape(rows,sides)
    a=ix[:-1].flatten();b=np.roll(ix[:-1],-1,1).flatten()
    ends=np.arange(1,sides-1)
    caps=np.c_[ends*0,ends+1,ends]
    faces=np.vstack([np.c_[a,b,a+sides],np.c_[b,b+sides,a+sides],caps,caps[:,::-1]+(rows-1)*sides])
    mesh=tm.Trimesh(points.reshape(-1,3),faces,process=False)
    if mesh.volume<0:mesh.invert()
    add(name,tier,mesh,uv,slot=body.SLOT.get(name,'barrel'))

def sections(ctrl,n):
    p=np.array(ctrl,dtype=float)
    dist=np.r_[0,np.cumsum(np.linalg.norm(np.diff(p[:,:2],axis=0),axis=1))]
    return PchipInterpolator(dist,p)(np.linspace(0,dist[-1],n))

def enamel(name,ctrl,paint=1,trim=True,n=48,facets=22):
    # Spine coordinates (Y,Z), transverse radius and radius in the bend.
    y,z,w,h=sections(ctrl,n).T
    az=np.unwrap(np.arctan2(np.gradient(z),np.gradient(y)))
    right=np.array([1.,0.,0.])
    up=np.c_[0*y,-np.sin(az),np.cos(az)]
    mid=np.c_[0*y,y,z]
    def surface(a):
        return mid+right*(w*np.cos(a))[:,None]+up*(h*np.sin(a))[:,None]
    phi=np.arange(facets)*2*pi/facets
    points=np.stack([surface(p) for p in phi],axis=1)
    section(name,points,UV(np.tile(1024+960*np.cos(2*phi+.6),n),np.full(n*facets,861+44*paint)),
            'smoked' if name=='Conduit_Lattice' else 'solid' if name in ('Conduit_Grip','Conduit_Trigger') else 'enamel')
    if trim:
        for sign in (-1,1):
            line=surface(.58 if sign>0 else pi-.58)
            rail(name,line,np.minimum(1.45,w*.22),0,ref=(1,0,0),segments=8)
            rail(name,surface(-.83 if sign>0 else pi+.83),np.minimum(.92,w*.17),0,ref=(1,0,0),segments=8)

C='Chassis'
# A returning horn: the broadest section sits behind the blue vessel.
enamel(C,[(124,108,2,1),(89,109,24,7),(54,101,32,13),(34,82,38,17),
          (32,54,41,15),(43,24,38,16),(64,-2,31,18),(87,-24,24,12),
          (112,-40,12,5),(134,-47,.65,.48)],n=92)
# Twin arches carry the load instead of a solid block across the windows.
enamel('Conduit_Lattice',[(42,90,19,5),(75,104,27,10),(150,103,23,7),(235,102,22,8),
                          (278,104,27,9),(335,104,18,5),(380,111,29,10),(431,114,32,9)])
enamel(C,[(36,43,11,4),(66,26,28,9),(132,29,21,5),(183,29,20,6),
          (224,29,22,6),(268,24,29,10),(316,20,19,5),(368,22,25,9),(409,17,31,8)])
# Aster glove silhouette. Horizontal loops avoid the folded faces that
# occurred when the old swept centreline doubled back at the heel.
def aether_grip():
    name='Conduit_Grip'
    profile=np.array([
        [25,251,15,23],[17,247,22,30],[9,241,21,28],
        [-2,232,17.5,23],[-14,224,16.2,20.5],[-27,218,17,19.2],
        [-44,213,18.4,18.5],[-58,210,17.6,17.2],[-70,209,17,16.3],
        [-77,210,18.4,17.7],[-82,212,17.5,17.6],[-86,215,12,14],
        [-88,218,5,7],[-88.6,219,.4,.6]])
    shape=PchipInterpolator(profile[::-1,0],profile[::-1,1:],axis=0)
    def surface(z,a,side=1,relief=0):
        y,w,h=np.moveaxis(shape(z),-1,0)
        return np.stack([side*(w+relief)*np.cos(a),y+(h+relief)*np.sin(a),z+0*a],axis=-1)
    z=np.linspace(25,-88.6,92)
    a=np.arange(44)*2*pi/44
    vv=surface(z[:,None],a[None,:])
    section(name,vv,UV(np.tile(1024+870*np.cos(2*a+.56),len(z)),np.full(len(z)*len(a),905)))
    # A sculpted enamel inset with a tapered gold perimeter. All points
    # follow the same profile so there are no free ends across the palm.
    for side in (-1,1):
        u=np.linspace(0,1,65)
        zz=14-93*u
        taper=np.sin(pi*u)**.73
        centre=-.04+.20*np.cos(1.62*pi*u+.15)
        width=.035+.96*taper
        pa=np.linspace(-1,1,25)
        angle=centre[:,None]+width[:,None]*pa
        skin=surface(zz[:,None],angle,side,.12+.49*taper[:,None]*(1-pa**2))
        ix=np.arange(len(u)*len(pa)).reshape(len(u),len(pa))
        i=ix[:-1,:-1].ravel();j=i+1;k=i+len(pa)
        faces=np.vstack([np.c_[i,j,k],np.c_[k,j,k+1]])
        if side>0:faces=faces[:,::-1]
        m=tm.Trimesh(skin.reshape(-1,3),faces,process=False)
        tex=UV(np.tile(460+330*np.cos(2.9*pa+.4),len(u)),np.full(len(m.vertices),905))
        add(name,'solid',m,tex,slot='grip')
        for sign in (-1,1):
            line=surface(zz,centre+sign*width,side,.38)
            rail(name,line,.26+.49*taper,0,ref=(1,0,0),segments=8)
        # Overlapping silk bands sit just above the panel.
        for row in range(7):
            t=np.linspace(-.93,.93,28)
            v=.243+row*.085+.037*t+.014*np.cos(t*pi)
            az=np.interp(v,u,centre)+t*np.interp(v,u,width)
            rail(name,surface(14-93*v,az,side,.21+.32*(1-t*t)),.16+.32*(1-t*t),1,ref=(1,0,0),segments=7)
        # Crystal lozenge, with a double leaf returning over the pommel.
        for sign in (-1,1):
            f=np.linspace(0,1,22)
            arc=np.sin(pi*f)
            rail(name,surface(9-18*f,.10+sign*.275*arc,side,.53),.4+.30*arc,0,ref=(1,0,0),segments=8)
            rail(name,surface(-58-25*f,-.76+1.61*f+sign*.32*arc,side,.29),
                 .22+.49*arc,0,ref=(1,0,0),segments=8)
        # Follow the inset at every facet, including where the section turns.
        f=np.linspace(.03,.97,11)
        phi=np.arange(12)*pi/6
        zz=(8-16*f)[:,None]
        angles=.10+.185*np.sin(pi*f[:,None])*np.cos(phi)
        inset=surface(zz,angles,side,.55+.89*np.sin(pi*f[:,None])*np.sin(phi))
        section(name,inset,UV(np.tile(1010+880*np.cos(phi+.9),len(f)),np.full(inset.shape[0]*inset.shape[1],949)),'energy')
        for t0 in (0,-1):
            point=surface(np.array([14. if t0==0 else -79.]),np.array([centre[t0]]),side,.23)[0]
            gem(name,point,[.9,1.45,1.5],0,None,'solid',1)
    for level,rad,paint in [(-79,.84,0),(-82,1.04,0),(-84,.58,2)]:
        a=np.linspace(0,2*pi,61)
        rail(name,surface(level+1.6*np.sin(a),a),rad,paint,ref=(0,0,1),segments=9)
aether_grip()
enamel('Conduit_Grip',[(215,-38,12,6),(250,-24,11,6),(302,-21,8,4),
                       (321,-9,9,5),(346,13,17,6),(372,23,17,8)],n=46)
enamel('Conduit_Trigger',[(281,20,6,3),(272,8,5,4),(271,-3,4,2.6),(277,-12,.6,.4)],0,False,25,12)
# Lathed optical reservoirs. Wrap the luminous strips round the perimeter,
# with a suspended inner conductor visible through the transparent shell.
def vessel(name,lo,hi,rx,rz,tx,ty,tw,th,paint):
    phi=np.arange(48)*2*pi/48
    t=np.linspace(0,1,37)
    y=lo+(hi-lo)*t
    r=np.interp(t,[0,.04,.12,.87,.96,1],[.71,.93,1,1,.93,.71])
    points=np.stack([np.c_[rx*r*cos(a),y,63+rz*r*sin(a)] for a in phi],axis=1)
    uv=UV(np.repeat(tx+tw*t,len(phi)),np.tile(ty-th*np.sin(phi),len(t)))
    section(name,points,uv,'glass' if paint==2 else 'crystal')
    for k in range(4):
        a=k*pi/2+.8*np.sin(t*pi)
        rail(name,np.c_[rx*.58*np.cos(a),y,63+rz*.58*np.sin(a)],2.8,paint,ref=(1,0,0),tier='energy',segments=8)
    for at in (lo+4,hi-4):
        for delta,radius,pigment in [(0,6,1),(-5,1.85,0),(5,1.85,0)]:
            a=np.linspace(0,2*pi,61)
            rail(name,np.c_[rx*.92*np.cos(a),at+delta+0*a,63+rz*.92*np.sin(a)],radius,pigment,ref=(0,1,0))
vessel('Conduit_Weave',44,293,40,33,275,335,334,58,2)
vessel('Conduit_Mag',282,387,34,27,753,339,112,47,3)
# Pendant with a cut pavilion, shoulder facets and separate crown.
for name,zs,rs in [('Conduit_Cell',[-17,7,16,25,30],[.25,21,18,10,6])]:
    phi=np.arange(10)*pi/5
    points=np.array([[[r*cos(a),160+r*sin(a),z] for a in phi] for z,r in zip(zs,rs)])
    section(name,points,UV(381+(points[:,:,1].ravel()-160)*2,345+(60-points[:,:,2].ravel())*2.36),'crystal')
    for k in range(0,10,2):
        rail(name,points[:,k,:],np.array([.2,.8,1.3,1.6,1.7]),0,ref=(0,1,0),segments=7)
# Cross-axis drum with recessed faces and raised, flared annular shoulders.
theta=np.arange(80)*2*pi/80
for sign in (-1,1):
    stations=[(0,57),(15,61),(27,61),(37,59),(44,55),(49,50),(52,44),(51,40),(49,35),(48,22),(47,.05)]
    points=np.array([np.c_[sign*x+0*theta,449+r*np.cos(theta),60+r*np.sin(theta)] for x,r in stations])
    side=points.reshape(-1,3)
    uv=UV(1074+(side[:,1]-449)*2.26,345-(side[:,2]-60)*2.26)
    # Close the housing across the centre only once by joining the sections.
    if sign<0: left=points[::-1]
    else:
        housing=np.concatenate((left,points[1:]))
        side=housing.reshape(-1,3)
        section(C,housing,UV(1074+(side[:,1]-449)*2.26,345-(side[:,2]-60)*2.26),'enamel')
    for offset,r,paint in [(16,61,0),(30,60,1),(36,59,0)]:
        a=np.linspace(0,2*pi,85)
        rail(C,np.c_[sign*offset+0*a,449+r*np.cos(a),60+r*np.sin(a)],1.65,paint,ref=(1,0,0))

# Crown the upper seam with overlapping enamel leaves. Use real sections
# normal to the top instead of stretching the side painting across it.
for y0,y1,z0,z1,lift,width in [(36,167,86,106,17,22),(123,273,105,106,5,18),
                              (265,369,105,107,3,12),(358,493,107,104,16,25)]:
    t=np.linspace(0,1,32)
    lobe=np.sin(pi*t)**1.2
    ridge=z0+(z1-z0)*t+lift*np.sin(pi*t)
    line=np.c_[0*t,y0+(y1-y0)*t,ridge]
    span=np.c_[width*lobe+.12,0*t,0*t]
    leaf('Chassis',None,line+span,line-span,[0,0,1],5.5,1,1.35)
    line[:,2]+=5.2*lobe
    rail('Chassis',line,.35+1.35*lobe,0,ref=(0,0,1),segments=8)
    for sign in (-1,1):
        q=line+sign*span*.53
        rail('Chassis',q,.15+1.45*lobe,2,ref=(0,0,1),tier='energy',segments=7)
# Curved ribs cradle the two cells on all sides.
for name,y0,rx,rz in [('Conduit_Weave',109,41,33),('Conduit_Weave',262,41,33),
                      ('Conduit_Mag',310,34,27),('Conduit_Mag',364,34,27)]:
    t=np.linspace(0,2*pi,53)
    for offset,thickness,paint in [(0,3.45,1),(-2.7,1.4,0),(2.7,1.4,0)]:
        path=np.c_[rx*np.cos(t),y0+offset+2*np.cos(2*t),63+rz*np.sin(t)]
        rail(name,path,thickness,paint,ref=(0,1,0),segments=8)
# Sculpt paired cheek sweeps around the crescent and socket shoulders.
for sign in (-1,1):
    def sweep(points):return curve([(sign*x,y,z) for x,y,z in points])
    leaf('Chassis',None,
         sweep([(6,21,78),(48,41,127),(51,96,105),(30,155,84)]),
         sweep([(6,21,77),(38,42,93),(45,82,92),(30,155,83.6)]),
         [sign,0,0],5.6,1,1.8)
    leaf('Chassis',None,
         sweep([(6,20,78),(45,20,49),(43,49,0),(9,116,-40)]),
         sweep([(6,20,77),(39,18,15),(40,48,-15),(9,116,-40.3)]),
         [sign,0,0],4,1,1.7)
    for lower in (-1,1):
        def socket(points):return sweep([(x,y,60+lower*z) for x,y,z in points])
        leaf('Chassis',None,
             socket([(28,333,17),(54,388,36),(52,384,51),(35,438,58)]),
             socket([(28,333,16.5),(37,376,16),(44,396,52),(35,438,57.5)]),
             [sign,0,0],4.2,1,1.35)
# Foundry details, modelled in relief on the sides and returning around
# the rear. The collar finials sit on the crown of each cylindrical band.
for side in (-1,1):
    def fillet(ctrl,r=1.45,paint=0,label=C):
        line=curve([(side*x,y,z) for x,y,z in ctrl],22)
        rail(label,line,.32+r*np.sin(np.linspace(0,pi,len(line)))**.64,paint,ref=(1,0,0),segments=9)
    def scroll(label,top,bottom,paint):
        def path(p):return curve([(side*x,y,z) for x,y,z in p])
        leaf(label,None,path(top),path(bottom),[side,0,0],2.2,paint,1.08)
    scroll(C,[(25,29,88),(51,40,62),(43,20,20),(25,68,-4)],
             [(25,29,88),(43,20,56),(35,11,22),(25,68,-4)],2)
    fillet([(22,27,89),(48,30,41),(47,30,2),(11,116,-43)],2.1)
    fillet([(32,37,46),(45,61,0),(29,75,-20),(12,107,-32)],1.6)
    scroll(C,[(32,44,50),(47,61,28),(25,61,10),(24,87,-14)],
             [(32,44,50),(43,36,35),(32,59,1),(24,87,-14)],0)
    # Shoulder rosette and branch running toward the upper spine.
    fillet([(28,33,92),(48,54,112),(30,87,101),(24,160,107)],1.8)
    fillet([(39,57,87),(47,77,117),(30,55,105),(24,66,112)],1.5)
    scroll('Conduit_Lattice',[(22,100,100),(27,128,119),(28,201,112),(22,239,102)],
             [(22,100,100),(28,142,98),(27,196,93),(22,239,102)],2)
    fillet([(20,136,99),(27,164,91),(29,208,110),(24,268,107)],1.1)
    fillet([(16,229,26),(29,253,32),(21,271,34),(15,318,20)],2.3)
    for name,yy,rx in [('Conduit_Weave',111,41),('Conduit_Weave',264,41),('Conduit_Mag',312,34),('Conduit_Mag',366,34)]:
        mid=np.array([side*(rx+3),yy,63])
        pts=[mid+[0,a,b] for a,b in [(0,15),(-7,0),(0,-15),(7,0)]]
        m=tm.convex.convex_hull(np.array(pts+[mid+[side*4,0,0],mid-[side*6,0,0]]))
        add(name,'solid',m,UV(1010+side*(m.vertices[:,0]-mid[0])*138,np.full(len(m.vertices),861)),slot=body.SLOT[name])
        gem(name,mid+[side*4,0,0],[2,3.1,5.5],2,None,'energy',1)
        fillet([(rx+3,yy,68),(rx+4,yy,88),(rx-9,yy-10,94),(21,yy-24,101)],1.35,label=name)
        fillet([(rx+3,yy,56),(rx,yy,37),(rx-9,yy+7,32),(20,yy+26,26)],1.3,label=name)
    fillet([(19,145,27),(29,157,34),(23,166,34),(19,179,26)],2)
    fillet([(20,156,27),(22,158,26),(22,164,22),(17,158,13)],1.85)
# Inlaid centreline can be seen when looking from behind.
leaf(C,None,curve([(0,26,84),(24,-6,54),(23,23,17),(0,57,-5)]),
     curve([(0,26,84),(-24,-6,54),(-23,23,17),(0,57,-5)]),[0,-1,0],3.6,2,1.75)
for sgn in (-1,1):
    line=curve([(0,22,79),(sgn*32,8,48),(sgn*36,37,10),(0,68,-15)])
    rail(C,line,1.35,0,ref=(0,1,0),segments=9)
# Raised gyroscope on both sides. The rims stand off the enamel.
theta=np.linspace(0,2*pi,97)
for sign in [-1,1]:
    dial='Conduit_Dial_'+('L' if sign<0 else 'R')
    pivot=[sign*44,449,60]
    for rad,x0,thick,paint in [(55,44,3.8,1),(56,46,1.9,0),(51,50,2,1),(36,55,3.2,0),(32,58,1.4,3)]:
        rail(dial,np.c_[np.full_like(theta,sign*x0),449+rad*np.cos(theta),60+rad*np.sin(theta)],thick,paint,pivot)
    m=tm.creation.icosphere(subdivisions=2)
    uv=UV(1072+m.vertices[:,1]*69,345-m.vertices[:,2]*65)
    m.vertices=m.vertices*[21,29,28]+[sign*54,449,60]
    add(dial,'crystal',m,uv,origin=pivot)
    for i in range(4):
        an=i*pi/2
        # Four compass points, with a high centre ridge and inset stones.
        axis=np.array([0,cos(an),sin(an)])
        across=np.array([0,-sin(an),cos(an)])
        base=np.array([sign*58,449,60])
        pts=[base+axis*r+across*w for r,w in [(30,0),(41,5.6),(56,0),(41,-5.6)]]
        pts.extend([base+axis*41+[sign*6,0,0],base+axis*41-[sign*5,0,0]])
        m=tm.convex.convex_hull(np.array(pts))
        add(dial,'solid',m,UV(1000+sign*(m.vertices[:,0]-sign*58)*151,np.full(len(m.vertices),861)),origin=pivot)
        gem(dial,base+axis*41+[sign*5,0,0],[2,2.35,2.35],2 if i%2 else 3,pivot,'energy',1)
    # Three travelling crystal sparks follow the dial-to-iris path.
    for k in range(3):
        q=[sign*23,510,60]
        gem('Conduit_Spark'+str(k+(3 if sign<0 else 0)),q,[2.35,6,2.35],2 if sign>0 else 3,q,'energy',1)

# Five free-standing curved ribs with inset gold flutes, independent of the core.
u=np.linspace(0,1,61)
Y=482+214*u
for j in range(5):
    name=f'Conduit_Rod_{j+1:02}'
    angle=2*pi*j/5+.15+.26*np.sin(pi*u)
    rad=31*(1-u)+13*u+15*np.sin(pi*u)**1.3
    for offset,r,paint in [(0,3.1,1),(-.075,1.05,0),(.075,1.05,0)]:
        q=angle+offset
        path=np.c_[rad*np.cos(q),Y,60+rad*np.sin(q)]
        rail(name,path,r*(1-.46*u),paint,[0,589,60],ref=(cos(j*2*pi/5),0,sin(j*2*pi/5)))
# Acanthus shoulders and long gold-edged lancets traced from the concept.
# Four mirrored arches frame the rotating ribs without filling the gaps.
for sign in (-1,1):
    for up in (-1,1):
        def trace(points):
            return curve([(sign*x,y,60+up*z) for x,y,z in points])
        pivot=[0,500,60]
        normal=[sign,0,0]
        outer=trace([(22,481,48),(28,517,68),(34,545,65),(32,576,48)])
        inner=trace([(22,481,47.7),(30,511,32),(33,529,73),(32,576,47.7)])
        leaf('Conduit_Barrel',pivot,outer,inner,normal,2.7,2,1.35,'glass')
        leaf('Conduit_Barrel',pivot,
             trace([(32,576,48),(28,605,56),(18,658,33),(12,694,12)]),
             trace([(32,576,47.7),(27,609,41),(19,651,33),(12,694,11.6)]),
             normal,2.55,1,1.5)
        leaf('Conduit_Barrel',pivot,
             trace([(43,487,36),(66,527,9),(49,622,17),(17,698,6)]),
             trace([(43,487,35),(58,506,2),(50,584,12),(17,698,5.7)]),
             normal,2.1,0,1.05)
        rail('Conduit_Barrel',trace([(42,477,50),(48,517,8),(41,536,58),(32,576,48)]),
             1.6,0,pivot,ref=normal)
for k,(y0,r) in enumerate([(523,49),(562,55)]):
    name=f'Conduit_Ring_0{k+1}'
    for offset,t,paint in [(0,3.3,0),(-5,1.5,1),(5,1.3,0)]:
        rail(name,np.c_[r*np.cos(theta),y0+offset+4*np.sin(theta*5),60+r*np.sin(theta)],t,paint,[0,y0,60],ref=(0,1,0))
    for j in range(5):
        a=j*2*pi/5
        gem(name,[r*cos(a),y0,60+r*sin(a)],[4,6,4],2,[0,y0,60],'energy',1)
for y0,r,paint in [(493,33,0),(499,29,1),(507,24,0),(543,19,0),(646,18,0),(673,16,1),(687,17,0),(696,17,0)]:
    name='Conduit_Barrel' if y0<560 else 'Conduit_Focus'
    rail(name,np.c_[r*np.cos(theta),np.full_like(theta,y0),60+r*np.sin(theta)],3.2,paint,[0,500 if y0<560 else 687,60],ref=(0,1,0))
# Transparent crystal chamber with a separate inner faceted spindle.
for center,span,radius,px,py,sx,sy,mat in [
    (572,99,14,1330,346,106,17,'glass'),
    (589,37,18,1437,343,27,20,'crystal')]:
    m=tm.creation.icosphere(subdivisions=3 if mat=='glass' else 2)
    uv=UV(px+m.vertices[:,1]*sx,py-m.vertices[:,2]*sy)
    m.vertices=m.vertices*[radius,span,radius]+[0,center,60]
    add('Conduit_RodRing',mat,m,uv,origin=[0,572,60])
for yy in (524,558,594,630):
    gem('Conduit_RodRing',[0,yy,60],[12,30,12],2,[0,572,60],'energy',1)
for j in range(3):
    a=2*pi*j/3+u*2*pi
    rail('Conduit_RodRing',np.c_[17*np.cos(a),495+176*u,60+17*np.sin(a)],1.5,2,[0,572,60],ref=(1,0,0),tier='energy')
gem('Conduit_FocusLens',[0,686,60],[15,28,15],3,[0,686,60],'crystal')
for name,y0,radius in [('Conduit_FocusLens',706,14),('Conduit_FluxCore',785,11)]:
    m=tm.creation.icosphere(subdivisions=3)
    uv=UV(1642+49*m.vertices[:,1],346-49*m.vertices[:,2])
    m.vertices=m.vertices*[radius,1.2*radius,radius]+[0,y0,60]
    add(name,'energy',m,uv,origin=[0,686 if name=='Conduit_FocusLens' else 785,60])


# Closed crystal bud. At rest (no charge, no cast) the eight blades curve
# in from the 16 mm hinge ring and meet in front of the iris; each blade
# spans a little more than its eighth of the bud so neighbours overlap edge
# to edge. Odd blades sit 1.3 mm further out (the outer bank). Opening turns
# each blade about its hinge by co.ASTER_TRAVEL (AsterMotion::kPetalTravel),
# which lays the bud out into the open flower. Blades are crystal-tier glass
# with no gold seams across them; only the calyx at the root is gold.
PETAL_LEN=60.
bud=PchipInterpolator([0,.18,.38,.58,.78,.92,1],[16,23.5,26.5,24.5,16.5,7.5,1.6])
petal_tips={}
for j in range(8):
    a=(j+.5)*pi/4
    radial=np.array([cos(a),0,sin(a)])
    origin=np.array([0,696,60])+16*radial
    name=f'Conduit_Petal{j}'
    bank=1.3 if j%2 else 0.
    T=np.linspace(0,1,29)
    R=bud(T)+bank*np.minimum(1,T*6)
    Y=696+PETAL_LEN*T
    # Angular half-width: 28% overlap, a slim neck at the hinge, pointed tip.
    half=(pi/8)*1.28*(.62+.38*np.minimum(1,T/.16))*np.minimum(1,(1-T)/.22)**.75+1e-4
    th=.45+2.1*np.sin(pi*T)**.8
    U=np.linspace(-1,1,13)
    lens=np.sqrt(1-U**2)
    rings=[];tex=[]
    for i in range(len(T)):
        outer=R[i]+.6*th[i]*lens
        inner=(R[i]-.4*th[i]*lens)[1:-1][::-1]
        ang=np.r_[a+U*half[i],(a+U*half[i])[1:-1][::-1]]
        rad=np.r_[outer,inner]
        rings.append(np.c_[rad*np.cos(ang),np.full(len(ang),Y[i]),60+rad*np.sin(ang)])
        uu=np.r_[U,U[1:-1][::-1]]
        # Blue swatch row (paint 2): deep blue at the hinge to cyan at the tip. The concept
        # strip used before (x 1712) was pale grey-lavender and read white in game (12-14).
        tex.append(np.c_[np.full(len(uu),40+560*T[i]),949+uu*8])
    k=len(rings[0])
    ix=np.arange(len(T)*k).reshape(len(T),k)
    i0=ix[:-1].ravel();i1=np.roll(ix[:-1],-1,1).ravel()
    faces=np.vstack([np.c_[i0,i1,i0+k],np.c_[i1,i1+k,i0+k]])
    ends=np.arange(1,k-1)
    faces=np.vstack([faces,np.c_[ends*0,ends+1,ends],np.c_[ends*0,ends,ends+1]+(len(T)-1)*k])
    m=tm.Trimesh(np.concatenate(rings),faces,process=False)
    if m.volume<0:m.invert()
    add(name,'crystal',m,UV(*np.concatenate(tex).T),origin=origin)
    petal_tips[name]=[0.,float(Y[-1]),60.]+radial*float(R[-1])
    petal_tips[name]=[round(float(v),4) for v in petal_tips[name]]
    # Gold calyx hugs the outside of each blade's root and follows its hinge.
    sv=np.linspace(0,22,22)
    off=bud(sv/PETAL_LEN)-16+bank*np.minimum(1,sv/PETAL_LEN*6)+.6*(.45+2.1*np.sin(pi*sv/PETAL_LEN)**.8)+.9
    spine=origin+radial*off[:,None]+np.c_[0*sv,sv,0*sv]
    side=np.cross([0,1,0],radial)
    w=(.06+3.35*np.sin(np.linspace(0,pi,len(spine)))**1.7)[:,None]*side
    leaf(name,origin,spine+w,spine-w,radial,1.3,0,.48)
    gem(name,spine[10]+radial*.8,[1.55,3.5,1.55],2,origin,'energy',1)
    gem(name,origin,[3.1,4,3.1],0,origin,'solid',1)

# Eight gold points around the blue flower eye.
for i in range(8):
    phi=i*pi/4
    n=np.array([cos(phi),0,sin(phi)])
    t=np.array([-sin(phi),0,cos(phi)])
    center=np.array([0,708,60])
    pts=[center+n*r+t*w+[0,y,0] for r,w,y in [(8,0,9),(13,4,4),(20,0,1),(13,-4,4),(13,0,9),(13,0,-2)]]
    m=tm.convex.convex_hull(np.array(pts))
    add('Conduit_Focus','solid',m,UV(200+170*(m.vertices[:,1]-706),np.full(len(m.vertices),861)),origin=[0,687,60])
# The grip stays where Aster.png has it (a quarter from the rear, under the blue chamber). With the
# extended-vertical rifle grip the rear body sat over the first-person camera (12-14); the weapon
# now uses the heavy grip (conduit_weapon.py grip), which holds it at the hip.
scene=tm.Scene()
meta=dict(source='model.glb + Aster.png',construction='swept sections v2, Aster.png atlas',sight_rise=.025,hand_y=-.228,pivots=piv,tiers=dict.fromkeys([*body.TIERS,'enamel'],0),petal_tips=petal_tips,faces=0)
for (slot,name,tier),parts in sorted(pieces.items()):
    points=[];indices=[];tex=[];count=0
    for vv,ff,uv in parts:
        points.append(vv);indices.append(ff+count);tex.append(uv);count+=len(vv)
    verts=np.concatenate(points)
    m=tm.Trimesh(verts[:,[0,2,1]]*[1,1,-1]/1000,np.concatenate(indices),process=False)
    m.visual=tm.visual.TextureVisuals(uv=np.concatenate(tex))
    key=f'{slot}__{name}__{tier}'
    assert np.isfinite(verts).all() and verts[:,2].max()<135,(key,verts[:,2].max())
    scene.add_geometry(m,node_name=key,geom_name=key)
    meta['tiers'][tier]+=len(m.faces)
    meta['faces']+=len(m.faces)
print('triangles',meta['faces'],meta['tiers'])
scene.export(D/'Body.glb')
Image.fromarray(atlas).save(D/'Body_color.png')
Image.fromarray(rough).save(D/'Body_rough.png')
(D/'Body.json').write_text(json.dumps(meta,indent=2))

