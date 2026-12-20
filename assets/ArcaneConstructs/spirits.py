from metal import plate,pipe,finish,put,tm,np,parts
def oval(b,c,p,r,tilt=0):
    m=tm.creation.icosphere(subdivisions=2)
    m.vertices*=r
    m.apply_transform(tm.transformations.rotation_matrix(tilt,(0,1,0)))
    put(b,c,m.apply_translation(p))
def curve(b,c,points,widths,n=8):
    # Parallel-transport ring axes so tapering pieces join without exposed caps.
    pts=np.asarray(points,float)
    direction=np.gradient(pts,axis=0)
    direction/=np.linalg.norm(direction,axis=1)[:,None]
    axis=np.eye(3)[np.argmin(abs(direction[0]))]
    verts=[];faces=[]
    for j,(p,v,r) in enumerate(zip(pts,direction,widths,strict=True)):
        axis-=np.dot(axis,v)*v
        axis/=np.linalg.norm(axis)
        cross=np.cross(v,axis)
        for i in range(n):
            theta=i*2*np.pi/n
            verts.append(p+r*(axis*np.cos(theta)+cross*np.sin(theta)))
            if j:
                a=(j-1)*n+i
                d=(j-1)*n+(i+1)%n
                faces.extend([(a,d,d+n),(a,d+n,a+n)])
    k=len(verts)-n
    for i in range(1,n-1):
        faces.extend([(0,i+1,i),(k,k+i,k+i+1)])
    m=tm.Trimesh(vertices=verts,faces=faces,process=False)
    assert m.is_volume
    put(b,c,m)
def build(stem,ref,palette):
    parts.clear()
    dream,shade,rock,blood=[stem==v for v in ('DreamGuardian','ShadowWraith','StoneWraith','BloodThrall')]
    P,B,H='Pelvis','Spine','Head'
    shape=plate if rock else oval
    w=1.23 if rock else .81 if shade else 1
    shape(P,6,(0,.04,.976),(.32*w,.223,.207))
    shape(B,0,(0,.02,1.328),(.298*w,.21,.413))
    shape(B,1,(0,0,1.55),(.42*w,.264,.263))
    pipe(B,6,(0,0,1.62),(0,-.17,1.91),.132)
    shape(H,6 if shade else 1,(0,-.162,1.956),(.215,.189,.269))
    shape(H,0 if shade else 2,(0,-.301,1.921),(.168,.086,.185))
    for i in range(3):
        shape(B,3 if dream else 6,(0,-.011,1.105+i*.101),(.29*w+i*.013,.221,.057))
    for s,suf in [(-1,'.R'),(1,'.L')]:
        a,f,h,t,k,o=[v+suf for v in ('Arm','Forearm','Hand','Thigh','Shin','Foot')]
        oval(H,5,(s*.074,-.38,1.956),(.054,.021,.018),-s*.28)
        for b,p,q,r in [(a,(.51,-.03,1.65),(.774,-.136,1.2),.136),(f,(.774,-.136,1.2),(.803,-.39,.782),.137),(t,(.235,.046,.973),(.325,-.108,.572),.154),(k,(.325,-.108,.572),(.352,.038,.18),.123)]:
            p,q=np.array(p)*[s,1,1],np.array(q)*[s,1,1]
            pipe(b,5 if rock else 6,p,q,r*.79,r*.61)
            shape(b,3 if dream else 0,p,(r,r,r))
            for i in range(3 if rock else 1):
                u=.18+.31*i if rock else .4
                shape(b,1 if b in (a,t) else 7,p+(q-p)*u,(r*w*1.14,r*w,.087 if rock else .208),-s*.39 if b==a else -s*.09)
        shape(a,7,(s*.536,-.03,1.64),(.21*w,.245,.185))
        shape(h,1,(s*.803,-.4,.728),(.13,.127,.148))
        for j in range(4):
            x=s*(.701+j*.065)
            z=.397+.04*abs(1-j)-.021*shade
            curve(h,2 if not shade else 4,[(x,-.43,.71),(x+s*.034,-.49,.598),(x,-.536,z+.068),(x-s*.025,-.595,z)],[.039,.036,.021,.002])
        if dream:
            ang=np.linspace(0,2.67,23)
            curve(B,3,[(s*.551*np.sin(u),.208,2.015+.55*np.cos(u)) for u in ang],np.linspace(.014,.05,len(ang)))
            for j in range(5):
                curve(a,2 if j%2 else 1,[(s*(.39+.055*j),.01,1.66),(s*(.56+.08*j),.12,1.96-.061*j),(s*(.68+.114*j),.235,2.27-.095*j)],[.088,.069,.001])
            pipe(H,3,(s*.146,-.33,1.896),(s*.214,-.239,2.328),.038,.002)
        if shade:
            curve(H,4,[(0,-.29,2.174),(s*.151,-.284,2.086),(s*.203,-.252,1.922),(s*.263,-.221,1.758)],[.082,.078,.061,.009])
            for j in range(5):
                x=s*(.109+j*.093)
                curve(B,4 if j%2 else 7,[(x,.07,1.702),(x*1.2,.303,1.38),(x*1.33,.306,.941+.062*j),(x*1.49,.287,.543+.127*j)],[.134,.102,.061,.003])
        if rock:
            for j in range(4):
                pipe(a,8 if j%2 else 4,(s*(.415+.077*j),.012,1.716),(s*(.521+.169*j),.108,2.181-.071*j),.103,.004,5)
            for j in range(3):
                plate(B,7,(s*(.134+.028*j),-.208,1.391+.122*j),(.163,.092,.072),-s*.27,6)
        if blood:
            curve(H,2,[(s*.145,-.155,2.032),(s*.285,-.078,2.152),(s*.307,.078,2.315),(s*.215,.185,2.364)],[.095,.072,.035,.002])
            pipe(H,2,(s*.093,-.36,1.88),(s*.073,-.39,1.744),.036,.001)
            for j in range(5):
                z=1.691-.089*j
                curve(B,2,[(s*(.346-j*.022),.04,z),(s*(.324-j*.022),-.147,z),(s*.186,-.244,z-.036),(s*.056,-.251,z-.091)],[.033,.036,.025,.006])
        plate(o,6,(s*.352,-.064,.114),(.165,.219,.114))
        for i in [-1,0,1]:
            x=s*.352+.103*i
            plate(o,1,(x,-.198,.083),(.062,.157,.083))
            pipe(o,2,(x,-.299,.085),(x,-.419+.036*abs(i),.019),.048,.004,7)
    plate(B,3,(0,-.272,1.545),(.136,.067,.171),0,6)
    oval(B,5,(0,-.322,1.545),(.086,.054,.122))
    finish('Flux'+stem,ref,palette,stem.lower()+'.json')

build('DreamGuardian','knight-objs-C-384-1920','243c5c e8ddc7 fff8e0 da9e49 427a85 5effed 436380 8abed5 ffe795')
build('ShadowWraith','stalker-shadow-objs-C-0-768','090619 2b1c49 9564d3 6740bb 543184 d490ff 18132a 32245e 95aeff')
build('StoneWraith','golem-stone-objs-CL-128-3584','253333 63757d a5dacc 305556 44818c 64ffed 334046 495762 93e4f6')
build('BloodThrall','lich-objs-C-256-2048','340d21 9e273e e8c091 65242f b5834d ff454f 511121 82203b ffb6aa')

