"""Two ossuary constructs. Bone plates follow the existing fifteen deform joints."""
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
def skull(b,center,scale):
    def form(c,p,r,angle=0):
        oval(b,c,np.array(center)+np.array(p)*scale,np.array(r)*scale,angle)
    form(1,(0,0,.042),(.245,.217,.228))
    form(2,(0,-.096,.098),(.236,.177,.164))
    form(1,(0,-.199,-.065),(.159,.098,.101))
    form(0,(0,-.293,-.053),(.03,.018,.047))
    form(0,(0,-.219,-.171),(.136,.069,.054))
    form(6,(0,-.194,-.223),(.153,.092,.046))
    for s in [-1,1]:
        form(0,(s*.103,-.241,.026),(.094,.066,.076),-s*.36)
        form(5,(s*.103,-.305,.018),(.045,.016,.025),-s*.34)
        form(2,(s*.121,-.246,.099),(.135,.049,.048),-s*.32)
        form(2,(s*.174,-.191,-.058),(.05,.079,.059))
        form(1,(s*.141,-.152,-.159),(.044,.052,.107),-s*.22)
    for i in range(-3,4):
        form(2,(.037*i,-.284+.002*i*i,-.146),(.017,.024,.042 if abs(i)==3 else .028))
def build(ghost):
    parts.clear()
    P,B,H='Pelvis','Spine','Head'
    plate(P,0,(0,.04,.989),(.37,.218,.156))
    for j in range(7):
        plate(B,6 if j%2 else 1,(0,.11,1.106+j*.105),(.155,.143,.06),n=7)
        pipe(B,1,(0,.164,1.1+j*.105),(0,.354,1.154+j*.105),.073,.007,7)
    oval(B,4,(0,-.044,1.471),(.364,.232,.358))
    oval(B,5,(0,-.269,1.499),(.132,.101,.208))
    plate(B,7,(0,-.278,1.251),(.134,.074,.081))
    pipe(B,0,(0,.018,1.64),(0,-.135,1.926),.22,.145)
    skull(H,(0,-.194,1.971),.86 if ghost else 1.05)
    if ghost:
        # Broken halo behind the face, carried with the head.
        for i in range(9):
            angle=(i-4)*.382
            x,z=np.sin(angle),np.cos(angle)
            plate(H,3,(x*.416,.065,1.924+z*.416),(.072,.055,.097),angle,6)
            plate(H,5,(x*.419,.009,1.924+z*.419),(.028,.015,.052),angle,5)
    for s,suf in [(-1,'.R'),(1,'.L')]:
        a,f,h,t,k,o=[v+suf for v in ('Arm','Forearm','Hand','Thigh','Shin','Foot')]
        for j in range(4):
            z=1.214+j*.137
            w=.345+j*.054
            curve(B,1 if j%2==0 else 2,[(s*.02,.159,z+.074),(s*w*.72,.167,z+.094),(s*w,.001,z+.067),(s*w*.88,-.204,z+.038),(s*w*.46,-.322,z-.031),(s*(.092 if ghost else .058),-.346,z+.008)],[.058,.081,.074,.063,.045,.009])
        oval(P,1,(s*.269,.026,.992),(.173,.194,.133),-s*.46)
        curve(P,2,[(s*.347,.038,1.043),(s*.288,-.141,.942),(s*.098,-.178,.865),(0,-.179,.885)],[.091,.066,.045,.031])
        if ghost:
            curve(H,2,[(s*.134,-.13,2.088),(s*.233,-.155,2.219),(s*.19,-.176,2.344),(s*.103,-.214,2.429)],[.075,.051,.022,.003])
            oval(a,4,(s*.616,-.038,1.658),(.207,.196,.197))
            for i in range(3):
                x=s*(.53+.133*i)
                curve(a,2,[(x,-.18,1.531),(x+s*.062,-.19,1.721),(x+s*.097,-.165,1.863),(x+s*.137,-.065,2.053-.086*i)],[.021,.082,.058,.003])
            pipe(a,5,(s*.621,-.035,1.63),(s*.771,-.139,1.204),.082,.046)
        else:
            curve(H,1,[(s*.184,-.076,2.044),(s*.327,-.118,2.147),(s*.424,-.237,2.133),(s*.43,-.356,2.056),(s*.364,-.392,2.014)],[.095,.086,.069,.042,.003])
            curve(H,2,[(s*.127,-.372,1.746),(s*.182,-.501,1.728),(s*.207,-.547,1.835),(s*.218,-.553,1.926)],[.057,.044,.027,.003])
            oval(a,6,(s*.623,-.012,1.665),(.291,.27,.25))
            skull(a,(s*.653,-.178,1.686),.66)
            pipe(a,0,(s*.612,-.035,1.63),(s*.771,-.139,1.204),.13,.104)
        for j in [-1,1]:
            pipe(a,1,(s*.62+j*.096,-.108,1.618),(s*.773+j*.082,-.159,1.211),.055,.043,8)
            pipe(f,1,(s*.774+j*.096,-.136,1.2),(s*.801+j*.091,-.39,.79),.074,.062,8)
        oval(f,6,(s*.774,-.136,1.2),(.184,.157,.164))
        for i in range(3):
            plate(f,3 if i==0 else 1,(s*.802,-.357+i*.083,.858+i*.129),(.195+i*.011,.164,.084),s*.075,9)
        oval(h,4 if ghost else 6,(s*.803,-.434,.704),(.17,.155,.141))
        for i in range(4):
            x=s*(.663+.094*i)
            curve(h,2,[(x,-.486,.774),(x,-.554,.668),(x,-.577,.536),(x,-.504,.439),(x,-.438,.445)],[.048,.052,.043,.024,.004])
        curve(h,1,[(s*.694,-.418,.735),(s*.587,-.485,.636),(s*.637,-.56,.567)],[.059,.046,.006])
        pipe(t,0,(s*.235,.046,.973),(s*.325,-.108,.572),.129,.086)
        oval(t,6,(s*.308,-.088,.777),(.172,.165,.197),-s*.22)
        pipe(k,4,(s*.325,-.108,.572),(s*.352,.038,.18),.107,.08)
        for j in [-1,1]:
            pipe(k,1,(s*.325+j*.087,-.111,.572),(s*.352+j*.071,.018,.185),.069,.041)
        oval(k,1,(s*.325,-.163,.573),(.156,.113,.119))
        if ghost:plate(k,5,(s*.325,-.27,.581),(.048,.02,.063))
        else:plate(k,3,(s*.35,.01,.251),(.159,.146,.043))
        plate(o,6,(s*.352,-.064,.114),(.165,.219,.114))
        for i in [-1,0,1]:
            x=s*.352+.103*i
            plate(o,1,(x,-.198,.083),(.062,.157,.083))
            pipe(o,2,(x,-.299,.085),(x,-.419+.036*abs(i),.019),.048,.004,7)
    if ghost:finish('FluxBoneSpecterGolem','skeleton-spartoi-objs-C-1152-1024','110e25 827da6 e1e2fa b78246 3c216e 63fff5 585378 39457d 94c7fa','bonespectergolem.json')
    else:finish('FluxBoneGolem','ancient-golem-objs-CLL-512-1792','211914 c5a573 f3dbab 78492c 571a0c ff982e 8d7054 603626 c69868','bonegolem.json')
build(False)
build(True)

