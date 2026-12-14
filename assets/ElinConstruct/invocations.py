"""Three grounded spell companions. The bind axes match the existing movement bank."""
from metal import bones,plate,pipe,finish,put,tm,np,parts
from math import sin,cos,pi

def gem(group,color,at,r,tilt=0,sides=1):
    m=tm.creation.icosphere(subdivisions=sides)
    m.vertices*=r
    m.apply_transform(tm.transformations.rotation_matrix(tilt,[0,1,0]))
    put(group,color,m.apply_translation(at))

def taper(group,color,pts,radii):
    for a,b,r,t in zip(pts,pts[1:],radii,radii[1:]):
        pipe(group,color,a,b,r,t,8)

def tongue(group,p,scale,sign):
    q=np.array(p)
    for c,f in [(4,1.),(5,.69),(8,.39)]:
        o=q+[0,-(1-f)*scale*.21,0]
        taper(group,c,[o,o+scale*np.array([.12*sign,0,.31*f]),o+scale*np.array([-.08*sign,.07*f,.68*f]),o+scale*np.array([.11*sign,.12*f,1.05*f])],np.array([.195,.165,.088,.005])*scale*f)

def make(stem,ref,palette):
    parts.clear()
    flame=stem=='FireElemental'
    guide=stem=='SpiritGuide'
    P,B,H='Pelvis','Spine','Head'
    w=1.13 if flame else .83 if guide else .94
    gem(P,1,(0,.035,1.003),(.31*w,.206,.173))
    gem(B,4 if flame else 0,(0,.028,1.32),(.26*w,.189,.41),sides=2)
    gem(B,1,(0,0,1.558),(.427*w,.244,.258))
    pipe(B,0,(0,.032,1.562),(0,-.163,1.891),.162,.127)
    gem(H,1,(0,-.157,1.972),(.229,.206,.262),sides=2)
    gem(H,0,(0,-.29,1.945),(.184,.132,.191))
    gem(B,3,(0,-.238,1.52),(.148,.06,.206))
    gem(B,5,(0,-.291,1.523),(.107,.054,.152))
    gem(B,8,(0,-.337,1.54),(.041,.021,.076))
    for j in range(3):plate(B,3 if j==0 else 1,(0,.018,1.084+.089*j),(.327*w-.019*j,.211,.052),n=10)
    for s,suffix in [(-1,'.R'),(1,'.L')]:
        a,f,h,t,k,o=[v+suffix for v in ('Arm','Forearm','Hand','Thigh','Shin','Foot')]
        gem(H,5,(s*.083,-.393,1.986),(.068,.036,.027),-s*.31)
        gem(H,8,(s*.085,-.422,1.986),(.022,.011,.021))
        pipe(B,1,(s*.198,0,1.581),bones[a][0],.161,.118)
        for b,n,r in [(a,f,.127),(f,h,.119),(t,k,.149),(k,o,.119)]:
            p,q=[np.array(bones[g][0]) for g in (b,n)]
            v=q-p
            gem(b,6,p,(r*w,r*w,r*w))
            pipe(b,4 if flame else 0,p,q,r*w*.79,r*w*.54)
            for j in range(3):
                u=.12+j*.254
                radius=r*w*(1.26-.138*j)
                pipe(b,1 if j!=1 else 2,p+v*u,p+v*(u+.207),radius,radius*.83,6 if flame else 10)
            pipe(b,3,p+v*.853,p+v*.934,.72*r*w,.75*r*w)
        palm=np.array(bones[h][0])+[0,-.043,-.08]
        gem(h,1,palm,(.126*w,.107,.139))
        for j in range(4):
            u=(j-1.5)*.058*w
            base=palm+[s*u,-.044,-.063]
            taper(h,2,[base,base+[s*u*.32,-.068,-.109],base+[s*u*.35,-.056,-.166],base+[0,.018,-.21]],[.034,.027,.018,.004])
        pipe(h,3,palm+[-s*.069,0,0],palm+[-s*.164,-.046,-.137],.046,.014)
        plate(o,0,(s*.352,-.066,.098),(.157*w,.238,.098))
        plate(o,2,(s*.352,-.175,.106),(.154*w,.182,.086))
        gem(o,3,(s*.352,.039,.168),(.13,.136,.098))
        if flame:
            for j in range(3):
                gem(B,2,(s*(.196+.036*j),-.162,1.339+.114*j),(.195,.119,.082),-s*.33)
                tongue(a,(s*(.45+.103*j),-.012,1.748-.04*j),.33+.069*j,s)
                tongue(H,(s*(.044+.058*j),-.147+.047*j,2.125),.525-.104*j,s)
            gem(a,1,bones[a][0],(.239,.21,.208))
            for j in range(2):
                tongue(f,(s*(.879+.042*j),-.259,1.021),.34-.081*j,s)
            taper(H,2,[(s*.032,-.391,2.047),(s*.172,-.317,2.093),(s*.291,-.184,2.248)],[.036,.073,.007])
        elif guide:
            # An antlered woodland spirit with an ivory mask and hanging seed bells.
            gem(H,2,(s*.105,-.312,2.078),(.139,.088,.091),-s*.49)
            gem(H,2,(s*.083,-.339,1.877),(.091,.091,.127),-s*.36)
            taper(H,3,[(s*.113,-.16,2.1),(s*.262,-.08,2.266),(s*.411,-.145,2.338),(s*.527,-.124,2.522)],[.062,.046,.03,.004])
            for j in range(2):
                p=np.array([s*(.252+.145*j),-.092,2.255+.073*j])
                pipe(H,3,p,p+[s*.018,-.04,.224-.051*j],.037,.003)
            pipe(H,2,(s*.156,-.157,2.018),(s*.414,-.022,2.136),.082,.003)
            pipe(H,3,(s*.27,-.11,2.235),(s*.282,-.119,1.932),.009)
            gem(H,5,(s*.282,-.119,1.924),(.034,.037,.068))
            for j in range(5):
                gem(a,2 if j%2 else 7,(s*(.378+.075*j),-.037,1.68-.024*j),(.079,.163,.201-.017*j),s*.87)
                gem(P,7 if j%2 else 1,(s*(.094+.06*j),-.165+.073*j,.89-.028*j),(.091,.117,.266),s*.31)
        else:
            # Shadowed cowl and split, trailing mantle.
            gem(H,7,(0,-.094,2.009),(.257,.232,.308),sides=2)
            taper(H,2,[(0,-.347,2.191),(s*.174,-.351,2.112),(s*.217,-.322,1.935),(s*.142,-.29,1.738)],[.048,.056,.037,.006])
            for j in range(5):
                x=s*(.09+.085*j)
                taper(B,7 if j%2 else 2,[(x,.127,1.674),(x*1.37,.255,1.26),(x*1.51,.357,.87),(x*1.69,.433,.35+.103*j)],[.129,.113,.081,.004])
            for j in range(3):
                gem(a,3 if j==1 else 7,(s*.54,-.04,1.563+j*.092),(.211-.024*j,.201-.024*j,.089),s*.27)
            for j in range(12):
                u=pi*j/12
                pipe(B,3,(s*.397*sin(u),.131,2.066+.397*cos(u)),(s*.397*sin(u+pi/12),.131,2.066+.397*cos(u+pi/12)),.018)
    finish('Elin'+stem,ref,palette,stem.lower()+'.json')

make('FireElemental','ent-fire-objs-CL-2944-3840','220f20 382432 683631 9b4531 e23910 ff9614 7c180e 451020 fff598')
make('SpiritGuide','fairy-objs-C-3584-2048','10253d 19605f ece0bf dba85f 486861 75ffe6 183d46 48a191 eaffef')
make('EchoSpirit','geist-objs-C-384-640','100d27 302055 6d64ad b2a0e4 6f88ab 8bdffe 241338 423085 eaffff')
