"""Articulated undead on the shared construct rest pose, in metres."""
from metal import plate,pipe,finish,put,tm,np,parts
def orb(b,c,p,r,tilt=0):
    m=tm.creation.icosphere(subdivisions=2)
    m.vertices*=r
    m.apply_transform(tm.transformations.rotation_matrix(tilt,[0,1,0]))
    put(b,c,m.apply_translation(p))
def prism(b,p,q,r):
    v=np.subtract(q,p)
    L=np.linalg.norm(v)
    m=tm.creation.revolve([(0,0),(.68*r,0),(r,L*.62),(0,L)],sections=5)
    m.apply_transform(tm.geometry.align_vectors([0,0,1],v))
    put(b,5,m.apply_translation(p))
def shaft(b,p,q,r):
    pipe(b,1,p,q,r,r*.84,8)
    for pt in [p,q]:
        orb(b,2,pt,(r*1.35,r*1.25,r*1.24))
def arc(b,c,pts,r):
    for p,q in zip(pts,pts[1:]):pipe(b,c,p,q,r,n=7)
def make(crystal):
    parts.clear()
    P,B,H='Pelvis','Spine','Head'
    orb(P,1,(0,.056,.989),(.241,.127,.098))
    for i in range(8):
        plate(B,2,(0,.089,1.079+i*.084),(.086,.073,.045),n=7)
        pipe(B,1,(0,.115,1.084+i*.084),(0,.207,1.063+i*.084),.034,.016,6)
    pipe(B,1,(0,-.225,1.235),(0,-.198,1.676),.038,.061)
    shaft(B,(0,.087,1.641),(0,-.174,1.869),.071)
    orb(H,2,(0,-.204,2.023),(.214,.181,.203))
    plate(H,1,(0,-.316,1.952),(.159,.113,.108))
    plate(H,0,(0,-.425,1.945),(.026,.017,.037),n=3)
    plate(H,1,(0,-.31,1.806),(.136,.105,.043))
    plate(H,0,(0,-.393,1.864),(.126,.023,.041))
    for j in range(-3,4):
        plate(H,2,(j*.032,-.42+.003*j*j,1.886),(.014,.019,.029))
        plate(H,1,(j*.032,-.42+.003*j*j,1.834),(.014,.018,.019))
    if not crystal:
        # The berserker's red cloth sits above the eye sockets, below the brow ridge.
        plate(H,4,(0,-.203,2.121),(.211,.189,.044),n=20)
        orb(H,4,(.122,-.06,2.106),(.059,.058,.053))
        for sign in (-1,1):
            arc(H,4,[(.118,-.062,2.106),(.21,.035,2.054),(.247+.048*sign,.114,1.914+.063*sign)],.033)
        for j in range(-2,3):
            pipe(P,4,(.076*j,-.102,.986),(.105*j,-.176,.731+.053*abs(j)),.055,.024,6)
        plate(P,7,(0,.017,1.018),(.335,.195,.046),n=16)
        plate(P,3,(0,-.177,1.017),(.077,.029,.058))
    for s,suf in [(-1,'.R'),(1,'.L')]:
        a,f,h,t,k,o=[v+suf for v in ('Arm','Forearm','Hand','Thigh','Shin','Foot')]
        orb(H,0,(s*.087,-.384,2.01),(.079,.054,.064),-s*.23)
        orb(H,5,(s*.085,-.435,2.01),(.027,.012,.016),-s*.23)
        orb(H,2,(s*.098,-.39,2.068),(.104,.043,.032),-s*.27)
        plate(H,2,(s*.14,-.37,1.937),(.051,.053,.028))
        pipe(H,1,(s*.132,-.295,1.924),(s*.11,-.331,1.81),.025)
        if crystal:
            for i in range(3):
                prism(H,(s*(.034+i*.056),-.244,2.139),(s*(.06+i*.111),-.174,2.439-i*.064),.063)
        for i in range(5):
            z=1.298+i*.078
            w=.282+.085*np.sin(i*.69)
            arc(B,2,[(0,.09,z+.038),(s*w*.74,.138,z+.057),(s*w,.005,z+.022),(s*w*.85,-.154,z-.031),(s*.103,-.242,z-.075),(0,-.22,z-.047)],.025)
        shaft(B,(s*.014,-.198,1.67),(s*.534,-.024,1.65),.038)
        plate(B,1,(s*.254,.129,1.548),(.137,.047,.162),s*.33)
        orb(P,1,(s*.207,.026,1.014),(.144,.145,.123),s*.6)
        arc(P,2,[(s*.27,-.069,1.028),(s*.193,-.123,.876),(0,-.113,.892)],.042)
        shaft(a,(s*.548,-.035,1.645),(s*.774,-.136,1.2),.063)
        orb(a,1,(s*.55,-.035,1.644),(.101,.094,.108))
        if crystal:
            for j in range(3):
                prism(a,(s*(.521+.061*j),-.03,1.605),(s*(.551+.176*j),-.048,1.992-.085*j),.094)
        elif s<0:
            for j in range(3):
                pipe(a,2,(s*(.505+.074*j),-.046,1.709),(s*(.55+.135*j),-.018,1.923-.051*j),.048,.004)
            for i in range(3):
                plate(a,7 if i!=1 else 3,(s*.561,-.038,1.574+i*.071),(.203-i*.024,.187-i*.017,.081),s*.27)
        for j in [-1,1]:
            shaft(f,(s*.774+j*.038,-.136,1.2),(s*.803+j*.049,-.39,.782),.029)
            shaft(k,(s*.325+j*.047,-.108,.572),(s*.352+j*.033,.038,.18),.038)
        for i in range(2):
            plate(f,3,(s*.8,-.338+.072*i,.858+.121*i),(.119,.102,.046),n=9)
        if crystal:
            prism(f,(s*.824,-.38,.81),(s*1.04,-.287,1.292),.099)
            prism(k,(s*.355,-.056,.213),(s*.41,-.217,.609),.086)
        # Separate metacarpals and curled phalanges around the hand pivot.
        wrist=np.array([s*.803,-.39,.782])
        orb(h,1,wrist,(.077,.057,.051))
        for j in range(4):
            offset=j-1.5
            knuckle=wrist+[s*offset*.048,-.074,-.103+.011*abs(offset)]
            pipe(h,1,wrist+[s*offset*.026,0,0],knuckle,.018,.021)
            orb(h,2,knuckle,(.026,)*3)
            mid=knuckle+[s*offset*.006,-.037,-.069+.01*abs(offset)]
            end=mid+[-s*.013,.039,-.046]
            arc(h,2,[knuckle,mid,end,end+[-s*.009,.043,.009]],.017)
        arc(h,1,[wrist+[-s*.041,-.017,-.013],wrist+[-s*.124,-.074,-.089],wrist+[-s*.091,-.117,-.143]],.024)
        shaft(t,(s*.235,.046,.973),(s*.325,-.108,.572),.069)
        orb(k,2,(s*.325,-.174,.572),(.081,.055,.082))
        orb(o,1,(s*.352,.021,.117),(.097,.123,.117))
        for j in range(-2,3):
            x=s*.352+j*.045
            arc(o,1,[(s*.352+j*.028,0,.136),(x,-.211,.048),(x,-.309+.013*abs(j),.028)],.028)
    if crystal:
        prism(B,(0,-.248,1.346),(0,-.29,1.723),.105)
        finish('ElinCrystalSkeleton','skeleton-warrior-objs-C-1664-2048','100b29 544595 9686dc 392873 619dff 42faff 877baf 333481 e7ffff','crystalskeleton.json')
    else:
        # Buckler carried on the left forearm.
        for z,y in [(.86,-.33),(.981,-.26)]:
            pipe('Forearm.L',7,(.8,y,z),(.79,-.466,z),.072)
        for i,(r,c) in enumerate([(.356,3),(.321,7),(.279,0),(.26,7),(.099,3),(.076,6)]):
            pipe('Forearm.L',c,(.79,-.45-i*.024,1.024),(.79,-.479-i*.024,1.024),r,n=20)
        for ang in np.arange(8)*np.pi/4:
            orb('Forearm.L',3,(.79+.298*np.cos(ang),-.509,1.024+.298*np.sin(ang)),(.021,)*3)
        finish('ElinSkeletonWarrior','skeleton-warrior-objs-C-1664-2048','201923 c6ad84 f1dbb4 b7894f a02425 ff7d36 99887a 484252 f4d89f','skeletonwarrior.json')
make(False)
make(True)
