"""Hunched wrapped ghoul and ground-bound imp, in the construct bind pose."""
from metal import plate,pipe,finish,put,tm,np,parts,bones
def ball(b,c,p,r,tilt=0):
    m=tm.creation.icosphere(subdivisions=2)
    m.vertices*=r
    m.apply_transform(tm.transformations.rotation_matrix(tilt,[0,1,0]))
    put(b,c,m.apply_translation(p))
def strand(b,c,points,radii,n=8):
    for p,q,r,t in zip(points,points[1:],radii,radii[1:]):pipe(b,c,p,q,r,t,n)
def panel(b,c,pts):
    a=np.asarray(pts)
    put(b,c,tm.convex.convex_hull(np.vstack([a,a+[0,.018,0]])))
def make(imp):
    parts.clear()
    P,B,H='Pelvis','Spine','Head'
    ball(P,1,(0,.035,.995),(.34,.197,.164))
    ball(B,1,(0,.034,1.235),(.235,.185,.28))
    ball(B,1,(0,-.021,1.536),(.438,.254,.317))
    ball(B,2,(0,.051,1.695),(.346,.224,.176))
    pipe(B,1,(0,.023,1.623),(0,-.302,1.862),.201,.139)
    for i in range(3):
        plate(P,7 if i!=1 else 3,(0,.023,1.111-.056*i),(.306+.029*i,.207+.013*i,.055),.07*(-1)**i,16)
    if imp:
        strand(P,1,[(0,.137,.99),(.19,.464,.73),(.565,.612,.572),(.934,.615,.683),(1.06,.567,.942)],[.068,.049,.038,.03,.024])
        panel(P,3,[(1.06,.567,.906),(.946,.567,.944),(1.119,.567,1.14),(1.15,.567,.985)])
    else:
        for j in range(-3,4):
            x=j*.092
            panel(P,7 if j%2 else 4,[(x-.073,-.154,1.014),(x+.079,-.154,1.014),(x+.023,-.241,.626+.063*abs(j)+.05*(j%2))])
        for i in range(4):
            plate(B,4 if i%2 else 8,(0,-.021,1.341+.077*i),(.392+.024*i,.274+.009*i,.05),.11*(-1)**i,18)
    ball(H,1,(0,-.314,1.938),(.227,.226,.249))
    ball(H,2,(0,-.448,1.87),(.174,.122,.105))
    ball(H,0,(0,-.507,1.808),(.137,.081,.069))
    ball(H,1,(0,-.476,1.764),(.142,.106,.057))
    for i in range(-2,3):
        pipe(H,8,(i*.038,-.571+.006*i*i,1.859),(i*.038,-.59+.006*i*i,1.813-.018*abs(i)),.018,.003,6)
    for s,suf in [(-1,'.R'),(1,'.L')]:
        a,f,h,t,k,o=[v+suf for v in ('Arm','Forearm','Hand','Thigh','Shin','Foot')]
        ball(H,0,(s*.095,-.503,1.969),(.086,.042,.064),-s*.24)
        ball(H,5,(s*.095,-.541,1.966),(.054,.018,.025 if imp else .034),-s*.31)
        ball(H,2,(s*.101,-.507,2.023),(.117,.041,.036),-s*.33)
        pipe(H,1,(s*.178,-.32,1.971),(s*.395,-.212,2.136 if imp else 2.021),.079,.006,7)
        if imp:
            strand(H,3,[(s*.126,-.299,2.064),(s*.244,-.223,2.19),(s*.258,-.211,2.323),(s*.184,-.238,2.429)],[.084,.061,.035,.002])
            root=(s*.18,.145,1.528)
            tip=(s*.742,.358,2.207)
            edge=[(s*.3,.321,1.767),(s*.48,.476,1.602),(s*.712,.558,1.83),(s*.92,.52,1.674),(s*1.052,.446,1.981),(s*1.181,.434,1.928)]
            for j,(v,w) in enumerate(zip(edge,edge[1:])):panel(B,4 if j%2 else 7,[tip,v,w])
            elbow=(s*.431,.286,2.019)
            panel(B,4,[root,elbow,edge[1]])
            panel(B,4,[elbow,tip,edge[1]])
            ball(B,1,elbow,(.062,)*3)
            ball(B,1,tip,(.05,)*3)
            strand(B,1,[root,(s*.431,.286,2.019),tip,edge[-1]],[.074,.059,.045,.009])
            for pt in edge[1::2]:pipe(B,2,tip,pt,.026,.007)
            ball(B,2,(s*.178,-.215,1.578),(.212,.098,.134),s*.18)
        else:
            ball(H,7,(0,-.293,2.064),(.235,.221,.143))
            for i in range(5):
                x=s*(.02+i*.04)
                strand(H,7,[(x,-.32,2.163-.017*i),(x*1.12,-.455+.011*i,2.123-.021*i),(x*1.27,-.503+.011*i,2.063-.051*i)],[.045,.044,.005],6)
            for i in range(3):
                ball(B,6,(s*(.36+i*.045),-.121,1.702-.033*i),(.043,.055,.044))
        # Use the game pivots for the shoulder cap, elbow and carpal joint.
        shoulder,elbow,wrist=[np.asarray(bones[group][0]) for group in (a,f,h)]
        def along(group,color,start,end,width,depth):
            v=end-start
            m=tm.creation.icosphere(subdivisions=2)
            m.vertices*=(width,depth,np.linalg.norm(v)*.55)
            m.apply_transform(tm.geometry.align_vectors([0,0,1],v))
            put(group,color,m.apply_translation((start+end)*.5))
        upper=elbow-shoulder
        lower=wrist-elbow
        across=np.array([s,0.,0.])
        ball(a,1,shoulder,(.178,.173,.16))
        pipe(a,1,shoulder,elbow,.118,.076)
        along(a,2,shoulder+.12*upper+[0,-.058,0],elbow-.1*upper+[0,-.046,0],.108,.089)
        along(a,1,shoulder+.07*upper+[0,.063,0],elbow+[0,.048,0],.106,.082)
        ball(f,1,elbow,(.096,.107,.1))
        pipe(f,1,elbow,wrist,.103,.065)
        along(f,2,elbow+.037*across,wrist-.21*lower+.021*across,.104,.091)
        along(f,1,elbow-.045*across,wrist-.09*lower,.081,.09)
        for side in [-1,1]:
            pipe(f,2,elbow+.39*lower+side*.067*across,wrist+side*.039*across,.024,.013)
        if imp:
            for j in range(2):
                anchor=elbow+(.19+.24*j)*lower+.102*across
                pipe(f,3,anchor,anchor+[s*(.174-.04*j),.074,.168-.064*j],.052,.003,7)
        else:
            for i in range(4 if s<0 else 2):
                r=.088+.014*i
                pt=wrist-(.081+.157*i)*lower
                pipe(f,8 if i%2 else 4,pt,pt-.131*lower,r,r+.013,12)
        ball(h,1,wrist,(.077,.069,.077))
        palm=wrist+[0,-.055,-.085]
        ball(h,1,palm,(.125,.083,.108))
        for j in range(4):
            d=j-1.5
            joint=palm+.056*d*across+[0,-.039,-.048+.009*abs(d)]
            mid=joint+.018*d*across+[0,-.05,-.101+.014*abs(d)]
            end=mid+[-s*.009,.028,-.062]
            pipe(h,2,wrist+.024*d*across,joint,.019,.031)
            ball(h,2,joint,(.034,.036,.035))
            strand(h,1,[joint,mid,end],[.034,.028,.021])
            pipe(h,3,end,end+[-s*.014,.085 if imp else .054,-.033],.022,.002,7)
        thumb=palm-.138*across+[0,-.071,-.017]
        strand(h,2,[palm-.055*across,thumb,thumb+.028*across+[0,-.036,-.079]],[.058,.036,.019])
        pipe(t,1,(s*.235,.046,.973),(s*.325,-.108,.572),.15,.093)
        ball(t,2,(s*.296,-.067,.805),(.133,.147,.225),-s*.194)
        ball(k,1,(s*.325,-.108,.572),(.109,.112,.114))
        pipe(k,1,(s*.325,-.108,.572),(s*.352,.038,.18),.097,.072)
        ball(k,1,(s*.344,.022,.397),(.104,.123,.163))
        if not imp:
            for i in range(3 if s>0 else 1):plate(k,8 if i%2 else 4,(s*.352,.025,.226+.056*i),(.107,.132,.038),.082,12)
        ball(o,1,(s*.352,-.064,.113),(.138,.229,.113))
        for j in range(-1,2):
            x=s*.352+.087*j
            ball(o,2,(x,-.242,.067),(.053,.128,.067))
            pipe(o,3,(x,-.329,.057),(x,-.408,.024),.039,.003,6)
    if imp:finish('ElinLesserDemon','imp-objs-C-1280-2176','1b0b1f 983554 d25960 351730 5b143e ffea58 f09959 701e49 f9e5b5','lesserdemon.json')
    else:finish('ElinGhoul','zombie-objs-C-2432-2176','151625 61736c 8a9780 443738 9b7850 c3ff70 9b5248 423539 c3af84','ghoul.json')
make(False)
make(True)
