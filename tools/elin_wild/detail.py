"""Species detail layer applied to the connected weighted Sculpt bodies."""
import numpy as np, trimesh as tm
import json
from pathlib import Path
root=Path(__file__).resolve().parents[3]
src=root/'Build/ElinConstruct/Wisps'
out=root/'Build/ElinWild'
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
    # Defined cheekbones, nasal bridge and hollow above the orbit.
    def patch(cy,ch,sy,sh):return np.exp(-((y-cy)/sy)**2-((h-ch)/sh)**2)
    x*=1-.105*patch(3.13,z+.16,.27,.21)+.075*patch(2.93,z-.048,.24,.128)
    h+=.083*patch(3.43,z+.112,.32,.146)*np.exp(-(x/.27)**2)
    h-=val(.089,.085,.098)*patch(2.72,z+val(.56,.78,.68),.55,.285)
    # Tuck the abdomen and taper the neck, keeping paw contacts unchanged.
    belly=np.exp(-((y-.24)/.73)**2)*np.exp(-(x/val(.59,.92,.73))**4)
    h+=val(.18,.065,.11)*belly*np.exp(-((h-1.05)/.57)**2)
    x*=1-val(.106,.061,.087)*patch(.21,1.47,.72,.69)
    x*=1-.095*patch(2.41,z-.46,.27,.36)
    if drake:
        x*=1-.105*patch(3.65,z-.05,.3,.35)
        h+=.095*patch(3.09,z+.48,.41,.212)*np.exp(-(x/.194)**2)
    data[0]=v.round(6).tolist()
    # Remove the stray belly colour on the outside of the bear's shoulder.
    centers=v[np.asarray(faces)].mean(1)
    if bear:
        for j,(xx,yy,zz) in enumerate(centers):
            if colors[j]==2 and abs(xx)>.78 and yy>1.75 and zz>1.35:colors[j]=1
    for g,c,pts,fs in old:
        px,py,pz=np.mean(pts,axis=0)
        if g.startswith('Leg_') or g.startswith('Tail'):details.append([g,c,pts,fs])
        if drake and g==H and (c==6 and abs(px)<.1):details.append([g,c,pts,fs])
        if drake and g.startswith('Spine') and abs(px)<.35:details.append([g,c,pts,fs])
    width=val(.334,.464,.462)
    end=val(3.86,3.71,3.95)
    # The lip, mouth floor, chin, gums and teeth move as one mandible.
    sweep(J,2,[(0,2.83,z-.31),(0,3.04,z-.377),(0,3.4,z-.402),(0,end-.1,z-.398),(0,end-.04,z-.402)],
          [.17,width,width*.93,width*.62,.055],.34,n=16)
    oval(J,0,[0,(2.88+end)/2,z-.326],[width*1.025,(end-2.87)/2,.068])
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
            x=width*(.76 if drake else .54)
            length=(.197 if drake else .141) if j==0 else (.127 if drake else .075)
            sweep(H,6,[p(x,y,-.24),p(x*1.04,y,-.30),p(x*.97,y-.041,-.262-length)],[.055,.042,.004],n=8)
        sweep(J,6,[p(width*.46,end-.15,-.389),p(width*.48,end-.14,-.295),p(width*.48,end-.158,-.228)],[.052,.035,.005],n=8)
        # Dark sockets, recessed iris, upper lid and an angled supraorbital ridge.
        # Fit a small corneal cap and both lids to the actual sculpt.
        from scipy.interpolate import LinearNDInterpolator
        px,py,pz=v.T
        mask=(s*px>0)&(py>2.94)&(pz>z-.24)
        surface=LinearNDInterpolator(np.c_[abs(px[mask]),pz[mask]],py[mask])
        ex=val(.355,.479,.399);ez=val(.103,.123,.108)
        def skin(dx,dz,depth):
            yy=float(surface(ex+dx,z+ez+dz))
            assert np.isfinite(yy)
            return [s*(ex+dx),yy+depth,z+ez+dz]
        def cap(c,rx,rz,depth,bulge):
            m=tm.creation.icosphere(subdivisions=2)
            for j,(a,b,d) in enumerate(m.vertices.copy()):
                m.vertices[j]=skin(rx*a,rz*d+.18*a*rx,depth+bulge*b)
            m.fix_normals()
            put(H,c,m)
        scale=val(.94,.79,.94)
        cap(0,.102*scale,.049*scale,.008,.029)
        cap(4,.046*scale,.041*scale,.033,.013)
        cap(0,(.012 if drake else .026)*scale,.038*scale,.046,.007)
        oval(H,5,skin(-.012,.018,.053),[.006]*3,sub=1)
        for top in (1,-1):
            arc=[]
            for a in np.linspace(-1,1,9):
                arc.append(skin(.106*a*scale,scale*(.018*a+top*.052*(1-a*a)),.015))
            sweep(H,0,arc,[.009,.013,.016,.017,.017,.017,.016,.013,.008],.82,axis=(0,0,1),n=8)
        ridge=[skin(.121*a,.055+.024*a+.019*(1-a*a),-.006) for a in np.linspace(-1,1,7)]
        sweep(H,1,ridge,[.024,.042,.051,.059,.066,.064,.048],1,axis=(0,0,1))
        if drake:
            nostril_y=float(surface(.188,z-.08))
            oval(H,1,p(.188,nostril_y-.044,-.08),[.097,.073,.077],(.29,0,-.24*s))
            oval(H,0,p(.188,nostril_y+.008,-.068),[.052,.032,.037],(.26,0,-.24*s))
        if wolf:
            for inner in (False,True):
                dy=.092 if inner else 0
                sweep(H,0 if inner else 1,[p(.32,2.55+dy,.29),p(.397,2.54+dy,.531),p(.469,2.49+dy,.768),p(.513,2.449+dy,.877 if inner else 1.048)],
                      [.128,.154,.064,.01] if inner else [.231,.242,.141,.009],.39 if inner else .592,n=14)
        if bear:
            oval(H,1,p(.65,2.595,.657),[.237,.161,.249],(.18,.17*s,0))
            oval(H,0,p(.67,2.718,.655),[.135,.045,.124])

        if not drake:
            for j in range(5):
                x0=val(.411,.659,0);h0=.20-j*.128
                sweep(H,1 if bear else (3 if j<2 else 2),[p(x0,2.89,h0),p(x0+.116,2.73,h0-.02),p(x0+.23,2.55,h0-.094),p(x0+.33-.023*j,2.28,h0-.22-.023*j)],
                      [.125,.177,.133,.008],.72,axis=(0,0,1))
        else:
            for j in range(3):
                sweep(H,6 if j==0 else 7,[p(.38,2.72,.37-.24*j),p(.555,2.489,.593-.309*j),p(.728,2.14,.799-.385*j),p(.853,1.643,1.103-.508*j)],[.198,.169,.093,.006])
            x,y,h=v.T
            for j in range(8):
                for row in range(4):
                    if row==3 and (j<2 or j>5): continue
                    y0=1.97-j*.39-.17*(row%2)+.055*np.cos(j*1.7+row)
                    h0=2.63-.223*row-.061*j+.08*np.sin(j*.91+row*.4)
                    # Fit shingled plates to the actual flank surface.
                    mask=(abs(y-y0)<.137)&(abs(h-h0)<.122)&(s*x>0)
                    if not mask.any():continue
                    xx=(s*x[mask]).max()
                    g='Spine_03' if j<2 else 'Spine_02' if j<5 else 'Spine_01'
                    sweep(g,1,[(s*(xx-.145),y0+.16,h0),(s*(xx-.028),y0,h0),(s*(xx+.071),y0-.2,h0-.036),(s*(xx+.132),y0-.412,h0-.135)],np.array([.11,.208,.145,.009])*(1-.09*row-.015*j),.51,axis=(0,0,1))
    if drake:
        for j,(cy,cz,r) in enumerate([(-1.23,2.05,.19),(-1.61,2.09,.166),(-1.94,2.2,.15),(-2.18,2.45,.144),(-2.36,2.78,.119),(-2.61,3.08,.094),(-2.89,3.23,.077)]):
            sweep('Tail_0'+str(min(4,1+(j+1)//2)),7,[(0,cy,cz-.07),(0,cy-.07,cz+.08),(0,cy-.29,cz+.21)],[r,r*.68,.004],.78)
    # Tapered guard hair clumps along the ruff and shoulder silhouette.
    if not drake:
        rng=np.random.default_rng(592+i)
        for side in [-1,1]:
            for j in range(104 if wolf else 76):
                yy=rng.uniform(1.31,2.81)
                hh=rng.uniform(1.81,2.98)
                xx,yy0,zz=v.T
                sel=(abs(yy0-yy)<.073)&(abs(zz-hh)<.076)&(side*xx>0)
                if not np.any(sel):continue
                anchor=np.max(xx[sel]*side)
                if anchor<.25:continue
                g=H if yy>2.56 and hh>z-.34 else 'Neck' if yy>2.16 and hh>2.1 else 'Spine_03'
                start=np.array([side*(anchor-.085),yy,hh])
                length=rng.uniform(.12,.31) * (1 if wolf else .72)
                vec=np.array([side*.52,-.86,-rng.uniform(.46,1.09)])*length
                sweep(g,1,[start,start+.4*vec,start+.71*vec+[side*.041,0,0],start+vec+[side*.056,0,0]],[.061,.066,.042,.003],.46,axis=(0,0,1),n=6)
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
    # Smoothly varying pelage replaces polygon-level banding.
    for j in range(len(centers)):colors[j]=1
    data[-1]=[[g,1 if (c in (1,2,3) and g!='Jaw' or g=='Jaw' and c==2) and not (drake and g.startswith('Spine')) else c,pts,f] for g,c,pts,f in details]
    (out/(name+'_skin.json')).write_text(json.dumps(data,separators=(',',':')))
    print(name,len(details),len(v)+sum(len(q[2]) for q in details))
for i,n in enumerate(['ElinSilverWolf','ElinGrizzlyBear','ElinEmberDrake']):make(i,n)


