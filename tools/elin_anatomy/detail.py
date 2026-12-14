"""Species detail layer applied to the connected weighted Sculpt bodies."""
import numpy as np, trimesh as tm
import json
from pathlib import Path
root=Path(__file__).resolve().parents[3]
src=root/'Build/ElinConstruct/Wisps'
out=root/'Build/ElinAnatomy'
out.mkdir(exist_ok=True)
def make(i,name):
    def val(*a):return a[i]
    z=val(2.83,2.26,3.18)
    wolf,bear,drake=i==0,i==1,i==2
    data=json.loads((src/(name+'_skin.json')).read_text())
    verts,faces,colors,keys,ids,weights,old=data
    details=[]
    def put(g,c,m):
        assert m.is_watertight and m.is_winding_consistent
        if m.volume<0:m.invert()
        details.append([g,c,m.vertices.round(6).tolist(),m.faces.tolist()])
    def oval(g,c,p,r,angles=(0,0,0),sub=2):
        m=tm.creation.icosphere(subdivisions=sub)
        m.vertices*=r
        m.apply_transform(tm.transformations.euler_matrix(*angles))
        put(g,c,m.apply_translation(p))
    def sweep(g,c,points,radii,flat=1,axis=(1,0,0),n=10):
        pts=np.asarray(points,float)
        v=[];f=[]
        for j,p in enumerate(pts):
            tangent=pts[min(j+1,len(pts)-1)]-pts[max(j-1,0)]
            tangent/=np.linalg.norm(tangent)
            b=np.cross(tangent,axis);b/=np.linalg.norm(b)
            a=np.cross(b,tangent)
            for k in range(n):
                t=k*np.pi*2/n
                v.append(p+radii[j]*(np.cos(t)*a+flat*np.sin(t)*b))
                if j:
                    x=j*n+k;y=j*n+(k+1)%n
                    f.extend([[x-n,y-n,x],[x,y-n,y]])
        j=len(v)-n
        for k in range(1,n-1):f.extend([[0,k+1,k],[j,j+k,j+k+1]])
        put(g,c,tm.Trimesh(v,f,process=False))
    H,J='Head','Jaw'
    # Seat the lips against a flatter upper palate. Keep cheek fur anchored to the skull.
    v=np.asarray(verts)
    x,y,h=v.T
    a=np.clip((y-2.96)/.35,0,1)*(h>z-.63)*(abs(x)<.59)
    h+=a*np.maximum(0,z-.304-h)*.85
    # Subtle paired muscle creases in the shoulder and flank.
    for cy,cz,angle,width in [(1.67,1.79,.31,.16),(-.34,1.47,-.4,.14)]:
        crease=np.exp(-((y-cy-angle*(h-cz))/width)**2-((h-cz)/.61)**2)
        x*=1-.043*crease
    assert np.max(abs(v[h<.5,2]-np.asarray(verts)[h<.5,2]))<1e-6
    data[0]=v.round(6).tolist()
    # Remove the stray belly colour on the outside of the bear's shoulder.
    centers=v[np.asarray(faces)].mean(1)
    if bear:
        for j,(xx,yy,zz) in enumerate(centers):
            if colors[j]==2 and abs(xx)>.78 and yy>1.75 and zz>1.35:colors[j]=1
    for g,c,pts,fs in old:
        px,py,pz=np.mean(pts,axis=0)
        if g.startswith('Leg_') or g.startswith('Tail'):details.append([g,c,pts,fs])
        if drake and g==H and (c==3 and py>3.5 or c==0 and py>3.8 or c==6 and abs(px)<.1):details.append([g,c,pts,fs])
        if drake and g.startswith('Spine') and abs(px)<.35:details.append([g,c,pts,fs])
    width=val(.334,.464,.462)
    end=val(3.86,3.71,3.95)
    # The lip, mouth floor, chin, gums and teeth move as one mandible.
    sweep(J,2,[(0,2.83,z-.31),(0,3.04,z-.395),(0,3.4,z-.434),(0,end-.1,z-.421),(0,end-.04,z-.402)],
          [.17,width,width*.93,width*.62,.055],.34,n=16)
    oval(J,0,[0,(2.88+end)/2,z-.343],[width*1.025,(end-2.87)/2,.068])
    oval(J,3,[0,(2.97+end)/2,z-.306],[width*.68,(end-3.11)/2,.051])
    oval(H,0,[0,(2.95+end)/2,z-.292],[width*1.02,(end-2.89)/2,.043])
    if not drake:
        oval(H,0,[0,end+.006,z-.124],[width*.78,.15,.142],(.14,0,0))
        sweep(H,0,[(0,end+.14,z-.13),(0,end+.103,z-.216),(0,end-.016,z-.266)],[.022,.019,.012])
    for s in [-1,1]:
        def p(x,y,d):return [s*x,y,z+d]
        if not drake:
            oval(H,0,p(width*.36,end+.125,-.11),[.057,.021,.034],(.05,.27*s,0),1)
            for row in range(2):
                for col in range(3):
                    oval(H,0,p(width*(.91-.07*col),end-.37+.074*col,-.12-.052*row),[.013,.018,.012],sub=1)
        for j in range(5 if drake else 3):
            y=end-.205-j*.123
            x=width*(.76 if j==0 else .78)
            length=(.215 if drake else .139) if j==0 else (.127 if drake else .075)
            sweep(H,6,[p(x,y,-.24),p(x*1.04,y,-.30),p(x*.97,y-.041,-.262-length)],[.055,.042,.004],n=8)
        sweep(J,6,[p(width*.62,end-.15,-.389),p(width*.67,end-.14,-.318),p(width*.63,end-.158,-.272)],[.052,.035,.005],n=8)
        # Dark sockets, recessed iris, upper lid and an angled supraorbital ridge.
        ex=val(.37,.514,.445); ey=val(3.183,3.206,3.158)
        oval(H,0,p(ex,ey,.106),[.151,.103,.112],(0,-s*.16,-s*.32))
        oval(H,4,p(ex+.009,ey+.066,.105),[.096,.061,.081],(0,-s*.16,-s*.32))
        oval(H,0,p(ex+.004,ey+.121,.102),[.018 if drake else .041,.022,.061])
        oval(H,5,p(ex-.018,ey+.142,.136),[.016]*3,sub=1)
        sweep(H,3 if not bear else 1,[p(ex-.159,ey-.044,.143),p(ex-.06,ey+.012,.179),p(ex+.069,ey-.053,.207),p(ex+.155,ey-.26,.201)],[.027,.074,.096,.045],.89,axis=(0,0,1))
        if wolf:
            for inner in (False,True):
                dy=.092 if inner else 0
                sweep(H,0 if inner else 1,[p(.32,2.55+dy,.29),p(.397,2.54+dy,.531),p(.476,2.49+dy,.775),p(.534,2.45+dy,.88 if inner else 1.036)],
                      [.128,.154,.064,.01] if inner else [.231,.242,.141,.009],.39 if inner else .592,n=14)
        if bear:
            oval(H,1,p(.669,2.596,.71),[.291,.173,.303],(.18,.17*s,0))
            oval(H,0,p(.684,2.716,.713),[.195,.095,.197])

        if not drake:
            for j in range(5):
                x0=val(.411,.659,0);h0=.20-j*.128
                sweep(H,1 if bear else (3 if j<2 else 2),[p(x0,2.89,h0),p(x0+.116,2.73,h0-.02),p(x0+.23,2.55,h0-.094),p(x0+.33-.023*j,2.28,h0-.22-.023*j)],
                      [.125,.177,.133,.008],.72,axis=(0,0,1))
            for j in range(5 if wolf else 0):
                x0=val(.426,.82,0)
                y0=2.21-.06*j;h0=val(2.728,2.541,0)-j*.153
                sweep('Neck' if j<3 else 'Spine_03',1 if bear else 3,[(s*x0,y0,h0),(s*(x0+.184),y0-.13,h0-.034),(s*(x0+.29),y0-.32,h0-.125),(s*(x0+.35-.026*j),y0-.56+.04*j,h0-.24)],[.158,.205,.151,.01],.72,axis=(0,0,1))
        else:
            for j in range(3):
                sweep(H,6 if j==0 else 7,[p(.38,2.72,.37-.24*j),p(.555,2.489,.593-.309*j),p(.728,2.14,.799-.385*j),p(.853,1.643,1.103-.508*j)],[.198,.169,.093,.006])
            x,y,h=v.T
            for j in range(8):
                for row in range(3):
                    y0=1.97-j*.39-.14*(row%2)
                    h0=2.615-.225*row-.066*j
                    # Fit shingled plates to the actual flank surface.
                    mask=(abs(y-y0)<.137)&(abs(h-h0)<.122)&(s*x>0)
                    if not mask.any():continue
                    xx=(s*x[mask]).max()
                    g='Spine_03' if j<2 else 'Spine_02' if j<5 else 'Spine_01'
                    sweep(g,3 if (j+row)%3 else 7,[(s*(xx-.145),y0+.16,h0),(s*(xx-.028),y0,h0),(s*(xx+.071),y0-.2,h0-.036),(s*(xx+.132),y0-.412,h0-.135)],[.111,.209,.176,.013],.53,axis=(0,0,1))
    # A closed, folded mouth lining bound to both sides of the hinge.
    # The front edge is concave so the mouth opens without exposing the neck.
    if J not in keys: keys.append(J)
    vlist=data[0]
    for sign in [-1,1]:
        start=len(vlist)
        rows,cols=9,8
        for layer in range(2):
            for row in range(rows):
                u=row/(rows-1)
                for col in range(cols):
                    t=col/(cols-1)
                    y=2.77+t*(.55-.165*np.sin(np.pi*u))
                    x=sign*width*(.46+.36*t-.09*layer-.15*np.sin(np.pi*u))
                    vlist.append([float(x),float(y),z-.214-.215*u])
                    ids.append([keys.index(H),keys.index(J),0,0])
                    weights.append([1-u,u,0,0])
        fs=[]
        def quad(a,b,c,d):fs.extend([[a,b,c],[c,d,a]])
        side=rows*cols
        for a in range(side):
            if a%cols<cols-1 and a<side-cols:
                quad(a,a+1,a+cols+1,a+cols)
                b=a+side
                quad(b,b+cols,b+cols+1,b+1)
            if a%cols<cols-1 and (a<cols or a>=side-cols):
                quad(a,a+side,a+side+1,a+1)
            if a%cols in (0,cols-1) and a<side-cols:
                quad(a,a+cols,a+cols+side,a+side)
        mesh=tm.Trimesh(vlist[start:],fs,process=False)
        mesh.fix_normals()
        assert mesh.is_volume
        faces.extend((mesh.faces+start).tolist())
        colors.extend([0]*len(fs))
    data[-1]=details
    (out/(name+'_skin.json')).write_text(json.dumps(data,separators=(',',':')))
    print(name,len(details),len(v)+sum(len(q[2]) for q in details))
for i,n in enumerate(['ElinSilverWolf','ElinGrizzlyBear','ElinEmberDrake']):make(i,n)


