"""Clay and Iron on the common 15-joint deform rig. Artist space is -Y forward."""
from pathlib import Path
import numpy as np,json
from math import sin,cos,pi
from scipy.spatial.transform import Rotation
D=Path(__file__).resolve().parent
out=D.parents[2]/'Build/FluxMotion'
v,f,t,w=json.loads((out/'FluxStoneGolem.json').read_text())
for iron in [False,True]:
    name='FluxIronGolem' if iron else 'FluxClayGolem'
    verts=[];faces=[];tiles=[];weights=[]
    # Keep the knuckle clearances and exact claw pivot. Refinish the grip surfaces.
    keep=np.array([next(iter(row)).endswith(('_Foot','_Hand')) for row in w])
    remap=keep.cumsum()-1
    for pt,row,ok in zip(v,w,keep):
        if ok:verts.append(pt);weights.append(row)
    for tri,c in zip(f,t):
        if keep[tri[0]]:
            faces.append(remap[tri].tolist());tiles.append({8:4,2:6,4:7}.get(c,c))
    def surface(b,c,rings):
        n=len(rings[0]);start=len(verts)
        for j,ring in enumerate(rings):
            for i,pt in enumerate(ring):
                verts.append([-pt[0],-pt[1],pt[2]]);weights.append({b:1.})
                if j:
                    a=start+n*(j-1)+i;d=start+n*(j-1)+(i+1)%n
                    faces.extend([[a,d,d+n],[a,d+n,a+n]]);tiles.extend([c,c])
        end=len(verts)-n
        for i in range(1,n-1):
            faces.extend([[start,start+i+1,start+i],[end,end+i,end+i+1]])
            tiles.extend([c,c])
    def shell(b,c,p,r,tilt=0,style=None,rx=0,n=None):
        style=style or ('plate' if iron else 'vessel')
        n=n or (12 if iron else 22)
        curves={'plate':[(-1,.79),(-.82,.98),(.64,1),(.93,.92),(1,.81)],
                'rim':[(-1,.95),(-.59,1),(.59,1),(1,.95)],
                'vessel':[(-1,.42),(-.86,.69),(-.55,.89),(-.09,1),(.35,.98),(.71,.83),(.93,.58),(1,.36)]}
        P=3.6 if iron else 2.25
        rot=Rotation.from_euler('xy',[rx,tilt]).as_matrix()
        rings=[]
        for z,k in curves[style]:
            ring=[]
            for j in range(n):
                a=(j+.5)*2*pi/n
                x,y=cos(a),sin(a)
                d=k/(abs(x)**P+abs(y)**P)**(1/P)
                if not iron:d*=1+.016*cos(3*a+z)+.008*sin(7*a-z)
                ring.append(p+rot@(np.array([d*x,d*y,z])*r))
            rings.append(ring)
        surface(b,c,rings)
    def line(b,c,points,r,n=8):
        path=np.array(points,dtype=float)
        rings=[]
        U=None
        for j,p in enumerate(path):
            axis=path[min(j+1,len(path)-1)]-path[max(j-1,0)]
            axis/=np.linalg.norm(axis)
            if U is None:U=np.eye(3)[np.argmin(abs(axis))]
            U=U-axis*np.dot(axis,U);U/=np.linalg.norm(U)
            V=np.cross(axis,U)
            rings.append([p+r*(U*cos(a*2*pi/n)+V*sin(a*2*pi/n)) for a in range(n)])
        surface(b,c,rings)
    B='Spine';H='Head'
    shell('Pelvis',7,[0,.045,.98],[.355,.259,.178])
    shell('Pelvis',2,[0,.036,1.035],[.386,.281,.063],style='rim')
    shell(B,7,[0,.035,1.32],[.293,.241,.404])
    for j in range(4):
        shell(B,6 if j%2 or iron else 1,[0,.01,1.134+.095*j],[.313+j*.022,.268+.016*j,.062],style='rim')
    shell(B,6,[0,.005,1.58],[.538,.322,.257 if iron else .313])
    shell(B,7,[0,-.086,1.788],[.287,.288,.095],style='rim')
    shell(B,2,[0,-.086,1.829],[.298,.296,.02],style='rim')
    # Reinforced ceramic seal or inset furnace with a segmented brass collar.
    for rad,y,c in [(.182,-.314,2),(.159,-.349,0),(.138,-.366,7 if iron else 3)]:
        line(B,c,[(0,y+.041,1.561),(0,y-.013,1.561)],rad,24)
    if iron:
        for i in range(-2,3):
            z=1.56+i*.046
            width=(.131**2-(i*.046)**2)**.5
            shell(B,5,[0,-.384,z],[width,.014,.012],style='rim',n=8)
        for i in range(10):
            a=i*pi/5
            line(B,4,[(.17*cos(a),y,1.56+.17*sin(a)) for y in [-.324,-.34]],.011,6)
    else:
        line(B,5,[(.011*a*cos(a),-.387,1.56+.011*a*sin(a)) for a in np.linspace(.42,11.4,76)],.010)
    shell(H,7,[0,-.237,1.966],[.196,.196,.211])
    shell(H,0,[0,-.4,1.97],[.173,.086,.104])
    shell(H,6,[0,-.267,2.062],[.221,.231,.108],style="plate",n=12)
    shell(H,2,[0,-.277,2.048],[.239,.251,.016],style="rim")
    shell(H,1,[0,-.374,1.875],[.143,.114,.072])
    if iron:
        for j in range(-2,3):
            shell(H,4,[j*.033,-.487,1.888],[.009,.009,.046-.005*abs(j)],n=8)
        shell(H,6,[0,-.477,1.991],[.025,.033,.102])
    else:
        # A tapered, fluted funerary mask with a split brow.
        for j in (-1,1):
            shell(H,1,[j*.126,-.408,1.917],[.074,.081,.117],-.29*j,'plate')
            shell(H,6,[j*.099,-.466,2.027],[.106,.051,.032],-.19*j,'plate')
            for k in range(3):
                line(H,4,[(j*(.072+.033*k),-.494,1.925),(j*(.048+.033*k),-.476,1.84)],.007)
            shell(H,1,[j*.075,-.278,2.149],[.094,.164,.073],j*.28,'plate')
        line(H,4,[(0,-.412,2.185),(0,-.522,2.046),(0,-.508,1.903)],.019)
    for sign,side in [(-1,'R_'),(1,'L_')]:
        for b in ['Arm','Forearm','Thigh','Shin']:
            assert side+b in {k for k in json.loads((out/'bind.json').read_text())}
        a=side+'Arm';l=side+'Forearm';th=side+'Thigh';sh=side+'Shin'
        def part(b,c,x,y,z,r,t=0,st=None,rx=0):shell(b,c,[sign*x,y,z],r,t*sign,st,rx)
        part(H,5,.078,-.477,1.984,[.064,.014,.013],-.17)
        part(H,6,.145,-.405,1.925,[.051,.061,.080],.32)
        part(B,6,.324,-.215,1.657,[.205,.136,.131],-.35)
        part(B,2,.329,-.309,1.695,[.18,.044,.028],-.35,'rim')
        for j in range(3):
            part(B,1,.316+j*.016,-.119,1.27+j*.085,[.075,.139,.051],-.38)
        # Variable-section plates track anatomical centre lines, leaving the inner
        # elbow and back of the knee open for deep bends.
        def loft(bone,tile,rows,n=16):
            rings=[]
            for i,(z,x,y,rx,ry) in enumerate(rows):
                ring=[]
                for j in range(n):
                    q=(j+.5)*2*pi/n
                    u,g=cos(q),sin(q)
                    power=3.15 if iron else 2.38
                    scale=(abs(u)**power+abs(g)**power)**(-1/power)
                    if not iron:scale*=1+.041*sin(3*q+i*.42)+.019*cos(7*q-i*.31)
                    ring.append([sign*x+u*rx*scale,y+g*ry*scale,z-.016*sign*u+.007*g])
                rings.append(ring)
            surface(bone,tile,rings)
        def hinge(bone,x,y,z,r):
            for c,d,t in [(7,.98,1),(2,1.12,.82),(0,1.17,.62),(4,1.22,.31)]:
                line(bone,c,[(sign*x,y,z),(sign*(x+d*r),y,z)],r*t,12 if iron else 18)
        # Shoulder socket and a stack of swept outer plates.
        part(a,7,.557,-.023,1.636,[.199,.205,.186],.11,'vessel')
        loft(a,7,[(1.154,.779,-.131,.075,.068),(1.236,.757,-.12,.104,.098),(1.445,.663,-.079,.137,.127),(1.631,.585,-.041,.139,.147)])
        loft(a,6,[(1.275,.742,-.147,.071,.066),(1.374,.728,-.132,.134,.119),(1.494,.683,-.085,.162,.158),(1.57,.642,-.046,.153,.14)])
        for j in range(3 if iron else 2):
            z=1.436+j*(.127 if iron else .161)
            x=.721-j*.046
            loft(a,6 if iron or not j else 2,[(z,x+.039,-.008,.108,.154),(z+.051,x+.023,-.021,.169,.247),(z+.119,x,-.034,.211,.263),(z+.18,x-.041,-.015,.203,.198),(z+.213,x-.059,.012,.139,.117)])
        for j in range(3):
            x=.568+j*.106
            z=1.723-.018*j
            line(a,4,[(sign*x,-.205,z),(sign*x,-.288,z)],.015,8)
        # Cables tuck into the upper arm instead of spanning the elbow.
        for d in [-1,1]:
            line(a,4 if iron else 1,[(sign*(.767+d*.046),-.183,1.25),(sign*(.735+d*.051),-.221,1.36),(sign*(.666+d*.055),-.205,1.53)],.017)
        part(l,7,.774,-.136,1.2,[.113,.114,.117],st='vessel')
        hinge(l,.775,-.136,1.20,.108)
        loft(l,7,[(.714,.804,-.413,.08,.082),(.80,.802,-.369,.11,.107),(1.022,.787,-.243,.119,.123),(1.20,.774,-.136,.09,.092)])
        loft(l,6,[(.817,.804,-.363,.109,.102),(.882,.819,-.334,.142,.135),(.999,.834,-.25,.166,.162),(1.089,.826,-.2,.142,.127),(1.133,.801,-.169,.103,.088)])
        loft(l,1 if iron else 2,[(.818,.895,-.359,.027,.064),(.938,.95,-.283,.065,.139),(1.078,.949,-.196,.075,.135),(1.169,.887,-.117,.033,.068)])
        part(l,2 if iron else 4,.806,-.345,.836,[.13,.12,.022],-.06,'rim',-.49)
        for j in [-1,0,1]:
            line(l,4 if iron else 1,[(sign*(.81+j*.053),-.454,.873),(sign*(.834+j*.06),-.411,.998),(sign*(.826+j*.05),-.315,1.082)],.013)
        loft(th,7,[(.518,.327,-.102,.08,.069),(.615,.315,-.091,.115,.127),(.89,.239,.026,.152,.168),(1.022,.232,.043,.104,.117)])
        loft(th,6,[(.643,.321,-.131,.107,.116),(.738,.316,-.094,.168,.175),(.871,.29,-.04,.197,.196),(.97,.261,.014,.147,.163)])
        loft(th,1 if iron else 2,[(.676,.405,-.152,.031,.069),(.808,.442,-.082,.069,.156),(.943,.399,-.021,.075,.157),(1.016,.34,.005,.042,.093)])
        hinge(sh,.325,-.108,.572,.111)
        loft(sh,7,[(.144,.353,.045,.083,.088),(.247,.352,.021,.106,.108),(.435,.337,-.063,.128,.143),(.589,.325,-.108,.098,.1)])
        loft(sh,6,[(.204,.354,.024,.112,.125),(.311,.356,-.007,.136,.154),(.409,.351,-.056,.155,.173),(.488,.337,-.101,.134,.127)])
        loft(sh,1 if iron else 2,[(.188,.354,-.09,.04,.03),(.318,.342,-.158,.084,.047),(.461,.324,-.213,.121,.05),(.505,.325,-.21,.099,.045)])
        loft(sh,6,[(.462,.328,-.233,.038,.034),(.535,.325,-.221,.124,.082),(.601,.319,-.203,.116,.078),(.651,.318,-.169,.071,.049)])
        part(sh,2,.351,.005,.227,[.14,.138,.025],0,'rim',.27)
        line(sh,4,[(sign*.35,-.122,.221),(sign*.342,-.203,.32),(sign*.324,-.261,.462)],.012)
        for j in range(3):
            x=.22+.064*j
            line(B,7 if iron else 4,[(sign*x,-.345,1.655+j*.024),(sign*(x+.044),-.341,1.587+j*.024)],.008)
    # Recess the face and taper the waist without moving any joint pivots.
    for pt,row in zip(verts,weights):
        if 'Head' in row:
            pt[0]*=.85;pt[1]=.19+.88*(pt[1]-.19);pt[2]=1.77+.90*(pt[2]-1.77)
        if 'Spine' in row and pt[2]<1.43:
            pt[0]*=.88+.12*max(0,(pt[2]-1.19)/.24)
    print(name,len(verts),len(faces))
    (out/(name+'.json')).write_text(json.dumps([verts,faces,tiles,weights]))
