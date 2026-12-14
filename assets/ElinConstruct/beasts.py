"""Elin quadrupeds in Burrowback bind space. Forward +Y, ground Z=0."""
from metal import np,tm,parts,put,pipe,D,json,surface
from beast_roster import beast_names
out=D.parents[2]/'Build/ElinConstruct/Wisps'
bones={k:np.array(v) for k,v in json.loads((out/'Burrowback.json').read_text()).items()}
def oval(g,c,p,r,angle=0):
    m=tm.creation.icosphere(subdivisions=2)
    m.vertices*=r
    m.apply_transform(tm.transformations.rotation_matrix(angle,[1,0,0]))
    put(g,c,m.apply_translation(p))
def spike(g,c,p,q,w):
    pipe(g,c,p,q,w,.009,8)
def body(i,name):
    parts.clear()
    wolf,bear,drake=i==0,i==1,i==2
    def val(a,b,c):return (a,b,c)[i]
    H,N,J,S='Head','Neck','Jaw','Spine_03'
    width=val(.72,1.28,1.03)
    height=val(.71,1.18,.97)
    for g,y,z,l,m in [('Spine_01',-.32,1.63,1.25,.98),('Spine_02',.75,1.8,1.52,.94),(S,1.75,1.94,1.09,1.05)]:
        oval(g,1,[0,y,z],[width*m,l,height*m],.08)
        oval(g,2,[0,y,z-height*.43],[width*.84,l*.92,height*.59],.08)
    if bear:oval(S,3,[0,1.34,2.55],[1.04,1.1,.72])
    z=val(2.83,2.26,3.18)
    oval(N,1,[0,2.11,(z+1.91)/2],[width*.93,.84,val(.95,1,1.29)],-.38)
    oval(N,2,[0,2.53,(z+1.61)/2],[width*.72,.58,val(.85,.85,1.17)],-.35)
    face=val(.62,.89,.72)
    oval(H,1,[0,2.66,z],[face,.71,face*.93])
    nose=val(3.89,3.69,3.83)
    if drake:
        # Long scale ridges over a broad, blunt reptilian snout.
        oval(H,1,[0,3.26,z-.062],[.523,.734,.279],-.115)
        for sign in (-1,1):
            oval(H,3,[sign*.235,3.63,z-.069],[.284,.354,.218],-.061)
            oval(H,0,[sign*.283,3.91,z+.014],[.081,.069,.048],.46)
            spike(H,7,[sign*.397,3.002,z+.183],[sign*.727,2.58,z+.668],.195)
        spike(H,6,[0,3.72,z+.101],[0,3.605,z+.362],.093)
    else:
        oval(H,2,[0,3.29,z-.14],[face*.60,nose-3.25,.29],-.09)
        oval(H,0,[0,nose,z-.13],[face*.42,.154,.166])
    oval(J,0,[0,3.32,z-.349],[face*.58,.49,.11])
    oval(J,2,[0,3.28,z-.407],[face*.55,.5,.127])
    for side in [-1,1]:
        def p(x,y,z):return np.array([side*x,y,z])
        if wolf:
            for c,y,w,dz in [(1,2.51,.287,.999),(0,2.635,.17,.87)]:
                spike(H,c,p(.343,y,z+.245),p(.504,y-.102,z+dz),w)
            for j in range(4):
                spike(H,2 if j>1 else 3,p(.38,2.7,z-.11*j),p(.775-.055*j,2.23,z-.18*j),.204)
                spike(N,3,p(.46,2.04,2.63-.17*j),p(.73,1.43,2.51-.235*j),.25)
        if bear:
            oval(H,1,p(.625,2.45,z+.56),(.295,.182,.317))
            oval(H,0,p(.625,2.587,z+.56),(.189,.094,.196))
            oval(H,3,p(.48,2.91,z-.19),(.35,.345,.351))
        if drake:
            for j in range(3):
                spike(H,6,p(.43,2.65,z+.34-j*.238),p(.825,1.67+j*.11,z+1.04-j*.464),.205)
            for j in range(6):
                oval(N,2,[0,2.85-j*.07,2.91-j*.229],[.51+j*.028,.20,.18])
            for j in range(8):
                y=1.91-j*.411
                g=S if j<2 else 'Spine_02' if j<5 else 'Spine_01'
                for row in range(3):
                    spike(g,3 if (row+j)%3 else 7,p(.62+.15*row,y,2.61-.257*row-.071*j),p(.84+.13*row,y-.52,2.55-.257*row-.071*j),.266)
                spike(g,7,p(.18,y,2.85-.074*j),p(.19,y-.32,3.29-.084*j),.145)
            for j in range(3):
                spike(H,6,p(.274,3.69-j*.181,z-.26),p(.265,3.67-j*.181,z-.483),.065)
        x=face*.568
        for c,y,r in [(0,3.173,.15),(4,3.244,.104),(0,3.31,.056),(5,3.345,.022)]:
            oval(H,c,p(x,y,z+.105),[r,r*.77,r*.955])
        oval(H,3,p(x,3.084,z+.23),(.242,.173,.098),-.19)
        for front in [True,False]:
            b='Leg_'+('F' if front else 'B')+('L' if side<0 else 'R')+'_'
            a,m,t=[bones[b+k] for k in ('01','02','03')]
            w=val(.247,.468,.374)
            oval(b+'01',1,a+p(-.12,-.14 if front else .04,.04),(w*1.49,w*1.65,.72),.24)
            pipe(b+'01',1,a,m,w*1.22,w*.83)
            oval(b+'02',1,m,[w*.92]*3)
            pipe(b+'02',2 if wolf else 1,m,t+[0,0,.114],w*.82,w*.636)
            foot=t+[0,.122,w*.535-.01]
            oval(b+'03',2 if wolf else 1,foot,[w*1.02,w*1.32,w*.535])
            for j in [-1,0,1]:
                toe=foot+[j*w*.57,w*.88,-w*.159]
                oval(b+'03',2 if wolf else 1,toe,[w*.436,w*.69,w*.375])
                spike(b+'03',6 if drake else 0,toe+[0,w*.38,0],toe+[0,w*.96,-w*.26],w*.171)
    if bear:oval('Tail_01',1,[0,-1.51,1.71],[.256,.313,.26])
    else:
        path=([[0,-.92,1.66],[0,-1.56,1.45],[0,-2.12,1.21],[0,-2.69,1.31],[0,-3.3,1.54]] if wolf else
              [[0,-.73,1.64],[0,-1.54,1.57],[0,-2.13,1.96],[0,-2.47,2.72],[0,-3.06,3.26]])
        widths=[.265,.334,.321,.241,.018] if wolf else [.62,.469,.333,.202,.017]
        for k in range(4):
            g='Tail_0'+str(k+1)
            c=2 if wolf and k==3 else 1
            pipe(g,c,path[k],path[k+1],widths[k],widths[k+1],12)
            oval(g,c,path[k],[widths[k]]*3)
            if drake:spike(g,7,path[k],np.array(path[k])+[0,-widths[k]*1.43,widths[k]*1.32],widths[k]*.56)
    for leg in ['FL','FR','BL','BR']:
        foot=np.vstack([v for g,_,v,_ in parts if g=='Leg_'+leg+'_03'])
        assert abs(foot[:,2].min())<.001, (name,leg)
    assert all(g in bones for g,*_ in parts)
    surface(name,val('131b26 586b81 c8d6dc 859cb7 ffbe41 ffffff ede0bf 374253 788292','211614 87522d c9985f ae713a ffb43c ffffff e7cfaa 6b341b b57836','110f19 363443 c59b5e 595663 ff4919 fff2a5 ecd5b6 86818a 46383e'))
    (out/(name+'.json')).write_text(json.dumps(parts,separators=(',',':')))
for i,n in enumerate(beast_names):body(i,n)
