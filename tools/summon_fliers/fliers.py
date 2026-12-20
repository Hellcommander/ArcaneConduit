"""Six radial morphologies for the FogWisp bind pose. +Y forward, metres."""
import sys,json
from pathlib import Path
from math import sin,cos,pi,tau
import numpy as np,trimesh as tm
from scipy.interpolate import CubicSpline
root=Path(__file__).resolve().parents[3]
out=root/'Build/FluxFliers'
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
                    depth=vertices[-1]@axis2
                    projected[0]=projected[1]-.27
                    projected[1]-=.046
                    projected[3]+=.018
                    k=int(np.clip(projected.searchsorted(depth)-1,0,2))
                    u=float(np.clip((depth-projected[k])/(projected[k+1]-projected[k]),0,1))
                    w={keys[k]:1-u,keys[k+1]:u}
                if not isinstance(g,str) and any(k.startswith('Vent_') for k in g) and i:
                    prefix=next(k for k in g if k.startswith('Vent_'))[:-2]
                    x=abs(vertices[-1][0])
                    u=min(.84,max(0,(x-.124)/.7))
                    w={R:1-u,prefix+'01':u*.71,prefix+'02':u*.29}
                skin.append(w)
                if j:
                    x=n*j+h;y=n*j+(h+1)%n
                    tri.extend([[x-n,y-n,x],[x,y-n,y]])
        last=n*(steps-1)
        for h in range(1,n-1):tri.extend([[0,h+1,h],[last,last+h,last+h+1]])
        put(tm.Trimesh(vertices,tri,process=False),t,skin)
    def ring(g,t,p,r,w,vertical=False):
        m=tm.creation.torus(major_radius=r,minor_radius=w,major_sections=40,minor_sections=8)
        if vertical:m.apply_transform(tm.transformations.rotation_matrix(pi/2,[1,0,0]))
        put(m.apply_translation(p),t,g)
    def casing(g,t,p,r,h,stretch=1,vertical=False):
        m=tm.creation.revolve([[0,-h],[r*.89,-h],[r,-h*.66],[r,h*.64],[r*.88,h],[0,h]],sections=28)
        m.vertices[:,1]*=stretch
        if vertical:m.apply_transform(tm.transformations.rotation_matrix(pi/2,[1,0,0]))
        put(m.apply_translation(p),t,g)
    if not i:
        # Ceramic pressure shell with separate inset optical carriage.
        for c,z,r,depth in [(7,-.109,.269,.071),(1,-.046,.356,.065),(0,.023,.355,.017),(2,.079,.337,.054)]:
            casing(R,c,O+z*Z,r,depth,.837)
        oval(H,6,O+.102*Z,[.289,.236,.093],3)
        casing(H,1,O+.179*Z,.159,.025)
        ring(H,3,O+.2*Z,.134,.009)
        for k in range(18):
            a=k*tau/18
            u=radial(a)
            tube(H,0,[O+.069*u+.2*Z,O+.115*u+.205*Z],[.006,.009],.56,Z,6,3)
        camera=O+[.064,.262,-.041]
        oval(R,0,camera,[.173,.144,.139])
        for t,dy,r,h in [(1,.093,.132,.057),(3,.144,.113,.015),(0,.161,.101,.016),(6,.176,.083,.01)]:
            casing(R,t,camera+[0,dy,0],r,h,vertical=True)
        for j in range(3):ring(R,7,camera+[0,.191-j*.002,0],.081-.009*j,.004,True)
        oval(R,4,camera+[0,.19,0],[.059,.018,.059])
        oval(R,7,camera+[0,.199,0],[.051,.019,.051])
        oval(R,5,camera+[.018,.216,.022],[.007,.002,.005],1)
        for k in range(3):
            c=O+[-.176,.227,.037-.046*k]
            casing(R,0,c,.033,.031,vertical=True)
            casing(R,4 if k==1 else 3,c+[0,.033,0],.018,.006,vertical=True)
        for side in [-1,1]:
            center=O+[side*.559,-.033,.013]
            tube(R,6,[O+[side*.2,0,0],O+[side*.316,-.023,.037],center-[side*.206,0,0]],[.074,.048,.034],1.31,Z,12,8)
            for r,h,c,w in [(.206,0,1,.029),(.211,.018,2,.012),(.173,.006,3,.008),(.163,.009,4,.003)]:
                ring(R,c,center+h*Z,r,w)
            # Swept turbine vanes with hubs and fasteners.
            for k in range(12):
                a=k*tau/12
                tube(R,6,[center+radial(a)*.025,center+radial(a+.19*side)*.088,center+radial(a+.39*side)*.164],[.01,.026,.017],.21,radial(a+pi/2)+Z*.37,6,7)
                if k%3==0:casing(R,0,center+.207*radial(a)+.027*Z,.009,.006)
            casing(R,2,center,.052,.034)
            casing(R,3,center+.034*Z,.024,.009)
        for j,letter in enumerate('ABCD'):
            b='Vent_'+letter+'_'
            v=bones[b+'02'];u=unit((v-O)*[1,1,0])
            start=O+.21*u+.098*Z
            end=v+u*.075-Z*(.007 if j<2 else .067)
            tube([b+'01',b+'02'],1,[start,end],[.028,.009],.69,Z,8,9)
            tube(b+'02',3,[end,end+Z*.031],[.014,.011],1,radial(0),8,3)
            oval(b+'02',4,end+Z*.031,[.009]*3,1)
    else:
        # A continuous flying body with forelegs flexed toward the chest.
        from skimage.measure import marching_cubes
        from scipy.ndimage import gaussian_filter
        step=.014
        low=np.array([-.329,-.533,.083])
        grid=np.mgrid[-.329:.34:step,-.533:.565:step,.083:1.095:step].transpose(1,2,3,0)
        field=np.full(grid.shape[:-1],-1.)
        def muscle(p,r,ang=0):
            mat=tm.transformations.rotation_matrix(ang,[1,0,0])[:3,:3]
            dist=(1-np.linalg.norm((grid-p)@(mat/np.array(r)),axis=-1))*min(r)
            k=min(.039,min(r)*.45)
            field[:]=np.maximum(field,dist)+np.maximum(0,k-abs(field-dist))**2/(4*k)
        muscle([0,-.129,.571],[.142,.338,.132],.15)
        muscle([0,.088,.61],[.174,.213,.198],.31)
        muscle([0,.186,.725],[.129,.155,.17],-.47)
        muscle([0,.287,.8],[.172,.158,.149])
        muscle([0,.402,.771],[.085,.094,.064],-.24)
        muscle([0,.397,.727],[.076,.075,.041])
        for sign in (-1,1):
            muscle([sign*.095,.319,.771],[.081,.115,.088])
            muscle([sign*.045,.441,.751],[.054,.059,.043])
            muscle([sign*.114,.094,.515],[.065,.093,.157],.28)
            muscle([sign*.106,.158,.394],[.05,.124,.048],-.12)
            muscle([sign*.1,.26,.378],[.057,.068,.04])
            muscle([sign*.098,-.287,.536],[.086,.128,.138],-.3)
            muscle([sign*.119,-.275,.403],[.047,.115,.051],.46)
            muscle([sign*.115,-.383,.349],[.047,.08,.036])
        xyz,tri,_,_=marching_cubes(gaussian_filter(field,.55),0,spacing=[step]*3,allow_degenerate=False)
        m=tm.Trimesh(xyz+low,tri,process=False)
        assert m.body_count==1
        skin=[]
        for x,y,z in m.vertices:
            u=float(np.clip((z+.42*y-.661)/.174,0,1))
            skin.append({R:1-u,H:u})
        put(m,1,skin)
        p=np.asarray(verts)[tri].mean(1)
        for k,(x,y,z) in enumerate(p):
            if z<.39:tiles[k]=2
        oval(H,0,[0,.489,.779],[.032,.017,.016])
        tube(H,0,[[0,.499,.779],[0,.497,.747],[0,.479,.737]],[.005,.002,.001],n=6,steps=5)
        for s in (-1,1):
            def pt(x,y,z):return np.array([s*x,y,z])
            # Almond eyes, nose bridge, ear cups and whisker pads.
            oval(H,0,pt(.082,.414,.815),[.04,.025,.024])
            oval(H,4,pt(.081,.433,.814),[.029,.012,.021])
            oval(H,0,pt(.08,.444,.815),[.007,.004,.018])
            oval(H,5,pt(.069,.446,.825),[.003]*3,1)
            tube(H,1,[pt(.036,.426,.83),pt(.077,.407,.84),pt(.121,.385,.845),pt(.147,.336,.829)],[.006,.013,.02,.018],.83,Z,8,8)
            tube(H,1,[pt(.092,.27,.86),pt(.117,.257,.925),pt(.147,.236,1.009),pt(.171,.218,1.075)],[.082,.069,.032,.002],.52,radial(0),14,12)
            tube(H,7,[pt(.099,.31,.892),pt(.12,.299,.933),pt(.147,.255,1.008),pt(.162,.23,1.04)],[.04,.045,.016,.001],.24,radial(0),10,10)
            for j in range(4):
                tube(H,2,[pt(.06,.483,.755-j*.007),pt(.151,.499,.769-j*.017),pt(.258-j*.012,.47,.797-j*.039)],[.0017,.001,.00035],n=5,steps=6)
                tube(H,1,[pt(.11,.326,.79-j*.018),pt(.154,.305,.782-j*.02),pt(.205-j*.005,.247,.751-j*.025)],[.028,.029,.002],.6,Z,7,7)
            for j in range(3):
                oval(R,2,pt(.072+.028*j,.308-.009*abs(1-j),.37),[.017,.028,.021],1)
            for upper in (True,False):
                b='Vent_'+(('A' if s<0 else 'B') if upper else ('D' if s<0 else 'C'))+'_'
                # Curved feather vanes overlap from wrist to the trailing edge.
                start=pt(.093,-.022 if upper else -.212,.673 if upper else .565)
                wrist=pt(.443,-.092 if upper else -.31,.914 if upper else .51)
                tube([R,b+'01',b+'02'],1,[start,(start+wrist)*.5+Z*.08,wrist],[.062,.055,.031],.63,Z,9,11)
                count=12 if upper else 8
                for j in range(count):
                    u=j/(count-1)
                    tip=pt(.956-.367*u**1.75,-.28-.189*u,1.26-.692*u) if upper else pt(.825-.449*u,-.46-.068*u,.546-.357*u)
                    a=start+(wrist-start)*(.48-.23*u)
                    a[1]-=.05*u
                    middle=.42*a+.58*tip+Z*(.08 if upper else .023)
                    paths=[a,.61*a+.39*middle+Z*.022,middle,tip]
                    keys=[R,b+'01',b+'01',b+'02']
                    tube(keys,6 if j%3 else 8,paths,[.022,.057,.05,.001],.145,Z,8,12)
                    tube(keys,3,[x+radial(pi/2)*.009 for x in paths],[.004,.004,.003,.001],.6,Z,5,8)
                for j in range(7):
                    t=j/7
                    a=start+Z*.014
                    tip=pt(.593-.24*t,-.088-.12*t,.994-.39*t) if upper else pt(.587-.271*t,-.236,.567-.24*t)
                    tube([R,b+'01',b+'01'],1 if j%2 else 6,[a,.5*(a+tip)+Z*.06,tip],[.033,.061,.002],.24,Z,8,10)
        tube(R,1,[[0,-.316,.58],[.027,-.526,.574],[.136,-.68,.48],[.254,-.764,.617],[.219,-.78,.836],[.094,-.738,.909]],[.054,.053,.047,.056,.044,.003],1,radial(0),10,23)
        ring(R,3,[0,.136,.655],.147,.008)
        oval(R,4,[0,.286,.635],[.018,.018,.032])
    for j in range(8):
        b='Tendril_%02d_'%j
        joints=[b+x for x in ['Root','Mid','Tip']]
        a,m,t=[bones[k] for k in joints]
        u=unit(a*[1,1,0])
        if not i:
            start=O+.21*u-Z*.082
            tube([R,R,*joints],7,[start,.5*(start+a)-Z*.032,a,m,t],[.035,.023,.018,.013,.009],.77,Z,8,16)
            for k,point in enumerate([a,m,t]):
                oval(joints[k],3 if k==1 else 6,point,[.024-.004*k]*3,1)
            tube(joints[-1],1,[t,t+u*.024-Z*.052],[.012,.005],n=7,steps=5)
        else:
            # Eight light trails keep the original independently animated tip links.
            start=O+.109*u
            tube([R,R,*joints],3,[start,.52*(start+a)+Z*.073,a,m,t],[.003,.003,.002,.0015,.001],.71,Z,5,15)
            oval(joints[-1],4,t,[.006,.006,.014],1)
    assert len(weights)==len(verts)
    print(name,len(verts),len(faces),flush=True)
    (out/(name+'.json')).write_text(json.dumps([verts,faces,tiles,weights],separators=(',',':')))
for i,name in enumerate(wisp_names[6:]):make(i,name)
