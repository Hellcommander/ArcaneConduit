"""Original articulated low-poly miniatures for the remaining CRCC tile keys."""
from pathlib import Path
from math import sin,cos,pi,tau
import hashlib,json,numpy as np,trimesh as tm
D=Path(__file__).resolve().parent
out=D.parents[2]/'Build/FluxConstruct'
dest=out/'Bestiary'
dest.mkdir(exist_ok=True)
source=json.loads((D.parent/'ImportedSpellSources/UnityBases/actors.json').read_text())
covered={str(np.load(p)['key']) for p in (out/'Samples').glob('*.npz') if p.stem[4:] not in ('ClayGolem','CrystalSkeleton','DreamGuardian','StoneWraith','BloodThrall','Ghoul','LesserDemon')}
ball=tm.creation.icosphere(subdivisions=1)
smooth=tm.creation.icosphere(subdivisions=2)
def blob(c,p,r,m=ball):
    add(c,m.vertices*r+p,m.faces)
def add(c,v,f):
    global count
    if first:
        faces.append(f+count)
        colors.extend([palette[c]]*len(f))
    verts.append(v)
    count+=len(v)
ring=np.array([(cos(i*pi/4),sin(i*pi/4)) for i in range(8)])
sides=np.asarray([f for i in range(8) for j in [(i+1)%8] for f in [(i,j,i+8),(i+8,j,j+8),(16,j,i),(17,i+8,j+8)]])
def rod(c,a,b,r,t):
    axis=np.subtract(b,a)
    axis/=np.linalg.norm(axis)
    x=np.cross(axis,[0.,1,0] if abs(axis[1])<.9 else [1.,0,0])
    x/=np.linalg.norm(x)
    rim=ring@np.stack((x,np.cross(axis,x)))
    add(c,np.vstack((a+r*rim,b+t*rim,a,b)),sides)
def chain(c,pts,rs):
    for a,b,r,t in zip(pts,pts[1:],rs,rs[1:]):rod(c,a,b,r,t)
def has(names):return any(name==x or name.startswith(x+'-') for x in names.split())
def head(x,y,z,r):
    blob(0,(x,y,z),(r,r*.91,r),smooth)
    for s in (-1,1):
        blob(2,(x+s*r*.42,y-.81*r,z+.08*r),(.29*r,.176*r,.228*r))
        blob(4,(x+s*r*.43,y-.94*r,z+.08*r),(.14*r,.082*r,.142*r))
        rod(1,(x+s*r*.12,y-.91*r,z+.22*r),(x+s*r*.84,y-.55*r,z+.43*r),r*.102,r*.16)
        if beast or has('bat imp goblin fairy nymph yeek'):
            if bear:blob(1,(x+s*r*.72,y,z+.73*r),(.32*r,.152*r,.34*r))
            else:rod(0,(x+s*r*.58,y,z+.59*r),(x+s*r*.97,y+.14*r,z+r*(1.05+ear)),.33*r,.012)
        if has('minotaur imp dragon drake cerberus troll shub'):
            chain(3,[(x+s*r*.69,y,z+.46*r),(x+s*1.32*r,y+.14*r,z+.91*r),(x+s*1.47*r,y+.36*r,z+1.55*r)],[.24*r,.146*r,.005])
    if (beast and not has('griffin mammoth')) or has('minotaur lizardman'):
        length=1.32 if has('dog hound silverwolf cerberus dragon drake') else 1.04
        blob(3,(x,y-r*length,z-.25*r),(.51*r,.47*r,(.31+.16*attack)*r))
        blob(2,(x,y-r*(length+.4),z-.09*r),(.26*r,.145*r,.17*r))
    elif has('duck chicken shamo griffin harpy'):
        rod(5,(x,y-.72*r,z-.12*r),(x,y-1.69*r,z-.28*r),.31*r,.01)
    else:blob(2,(x,y-r*.857,z-r*.39),(.34*r,.092*r,r*(.061+.16*attack)))
"""Additional articulated anatomy for the bestiary, used by bestiary.draw."""
def mantle(z,y):
    blob(1,(0,y+.047,z+.23),(.392,.331,.445),smooth)
    blob(2,(0,y-.215,z+.204),(.294,.124,.321),smooth)
    for s in (-1,1):
        blob(4,(s*.108,y-.329,z+.233),(.051,.031,.064))
        a=(s*.241,y,z+.072)
        b=(s*.462,y-.16,z-.134+.34*cast)
        c=(s*(.416+.19*cast),y-.429-.27*attack,z-.275+.69*cast+.143*attack)
        chain(0,[a,b,c],[.141,.114,.082])
        for i in range(3):rod(6,(c[0]+.05*i*s,c[1],c[2]),(c[0]+s*.087*i,c[1]-.146,c[2]-.162+.066*i),.046,.003)
        if has('shade phantom'):rod(5,(s*.212,y,z+.424),(s*.446,y+.106,z+.773),.126,.003)
    rod(0,(0,y,z+.144),(0,y+.108,z-.336),.321,.387)
    for j in range(12):
        u=tau*j/12
        chain(0 if j%3 else 1,[(.233*cos(u),y+.246*sin(u),z),(.31*cos(u),y+.124+.31*sin(u),z-.323),(.412*cos(u)+.088*sin(phase+j),y+.221+.416*sin(u),z-.583+.128*sin(j*2+phase))],[.129,.116,.004])
    blob(4,(0,y-.315,z-.071),(.063,.048,.092))

def pinion(s,y,z,span,membrane):
    a=np.array([s*.124,y,z])
    b=np.array([s*.57*span,y-.17,z+.291+flap])
    tip=np.array([s*span,y+.127,z+.181+1.94*flap])
    prev=a
    for j in range(10):
        t=j/9
        edge=(1-t)*a+t*tip+sin(t*pi)*(b-(a+tip)*.5)
        end=edge+[s*.119*sin(pi*t),(.64-.33*t)*sin(pi*(.05+.93*t)),(-.37+.056*cos(4*pi*t))*sin(pi*(.05+.93*t))]
        if j:
            rod(1,prev,edge,.046,.031)
            add(0 if membrane else 3,np.stack([prev,edge,end,last]),np.array([[0,1,2],[2,3,0]]))
        if membrane:
            if j%2:rod(1,edge,end,.027,.003)
        else:
            rod(3 if j%3 else 1,edge,end+[s*.055,.138,-.091],.069,.007)
        prev,last=edge,end

def avian(z,y):
    bat=has('bat')
    z-=.29 if not bat else .12
    blob(0,(0,y,z),(.347,.446,.356),smooth)
    blob(3 if not bat else 1,(0,y-.211,z-.032),(.254,.287,.268),smooth)
    for s in (-1,1):
        pinion(s,y,z+.12,1.18 if bat else .741,bat)
        a=(s*.126,y+.055,z-.201)
        b=(s*.145,.113*s*walk,.078+.142*max(0,s*passing)+(.341+.08*flap if bat else 0))
        rod(1 if bat else 5,a,b,.071,.031)
        for j in (-1,0,1):rod(5,b,(b[0]+.082*j,b[1]-.178,b[2]-.052),.032,.004)
        if not bat:
            for j in range(3):
                rod(1 if j%2 else 0,(0,y+.19,z),(s*(.073+j*.042),y+.737-.075*j,z+.376-.081*j+.09*walk),.098,.024)
    top=z+.291+.103*cast-.112*attack
    head(.05*walk,y-.318,top,.248)
    if has('chicken shamo'):
        for i in range(3):blob(6,(0,y-.429+.119*i,top+.218),(.058,.087,.119-i*.016))
        blob(6,(0,y-.561,top-.16),(.059,.059,.099))
    if has('bat-vampire'):
        for s in (-1,1):rod(3,(s*.079,y-.539,top-.07),(s*.091,y-.583,top-.221),.037,.002)

def orbiter(z,y):
    # An enchanted brass lens and rotating outer cage.
    blob(1,(0,y,z),(.242,.438,.232),smooth)
    rod(5,(0,y-.186,z),(0,y-.53+.16*attack,z),.213,.165)
    blob(4,(0,y-.53+.16*attack,z),(.14,.069,.14))
    for j in range(8):
        u=j*pi/4+phase*.37
        v=u+pi/4
        r=.314+.141*cast
        a=(r*cos(u),y,r*sin(u)+z)
        b=(r*cos(v),y,r*sin(v)+z)
        rod(5,a,b,.029,.028)
        if j%2:rod(0,a,(a[0]*1.3,y-.37,z+1.3*r*sin(u)),.083,.009)


def leg(s,y,z,phase,back=False):
    a=(s*.218,y,z)
    b=(s*.255,y+(.134 if back else -.112)+.126*phase,z*.56+.061*lift)
    c=(s*.238,y+.228*phase,.097+.178*lift)
    chain(0,[a,b,c],[.149*mass,.113*mass,.073])
    blob(1,b,(.115,.121,.13))
    blob(1,(c[0],c[1]-.057,c[2]),(.115,.18,.094))
    for u in (-.046,.046):rod(3,(c[0]+u,c[1]-.13,c[2]),(c[0]+u,c[1]-.269,c[2]-.066),.038,.003)
def wyrm(z,y):
    global lift
    sea=has('dragon-sea')
    young=has('drake')
    crest=6 if sea else 5
    z+=.085*cast
    blob(0,(0,.01,z),(.364,.633,.349),smooth)
    blob(1,(0,-.153,z-.093),(.32,.482,.284))
    # The neck extends during the bite. Keep the jaw hinge with the skull.
    height=z+(.44 if young else .711)+.238*cast-.356*attack
    nose=-.792+1.43*y
    skull=np.array([.071*walk,nose,height])
    path=[(0,-.23,z),(.035*walk,-.438+y*.4,z+.293),skull+[0,.115,-.13],skull]
    chain(0,path,[.313,.232,.168,.152])
    blob(0,skull,[.262,.308,.247],smooth)
    blob(0,skull+[0,-.264,-.049],[.195,.264,.128])
    gape=.09+.132*max(attack,0)+.052*cast
    rod(1,skull+[0,-.046,-.121],skull+[0,-.44,-.116-gape],.107,.069)
    for side in (-1,1):
        for pair in (-1,1):
            lift=max(0,pair*side*passing)
            leg(side,.38*pair,z,walk*side*pair,pair>0)
        if not sea and not young:pinion(side,.044,z+.196,1.353,True)
        blob(4,skull+[.174*side,-.223,.036],[.052,.048,.049])
        rod(1,skull+[.083*side,-.281,.051],skull+[.266*side,-.116,.161],.023,.066)
        rod(3,skull+[.153*side,-.373,-.111],skull+[.137*side,-.404,-.221],.028,.002)
        chain(3,[skull+[.14*side,.018,.147],skull+[.238*side,.223,.273],skull+[.269*side,.479,.337]],[.081,.054,.004])
        if sea or young:
            for k in range(5):
                rod(crest,skull+[side*.173,.016,-.115+.062*k],skull+[side*(.492-.042*k),.229,.12*k-.184],.057,.006)
    tail=[(0,.39,z)]+[(.39*sin(phase+.74*k),.567+.155*k,z-.24+.135*cos(phase+.66*k)) for k in range(7)]
    chain(0,tail,[.235,.187,.156,.121,.09,.068,.039,.006])
    for i in range(7):
        a=(0,.127*i-.39,z+.247-.015*i)
        rod(crest,a,(0,a[1]+.126,a[2]+.357-.026*i),.087,.004)
    if sea:
        for side in (-1,1):
            for i in range(4):
                rod(6,tail[-3],np.array(tail[-1])+[side*(.12+.055*i),.17-.08*i,.021],.053,.003)

def swarm(z,y):
    wasp=has('wasp')
    z+=.19*attack
    head(0,y-.333,z,.193)
    blob(1,(0,0,z),(.223,.282,.219))
    for j in range(6):
        r=(.185 if wasp else .266)*sin(.29+.494*j)
        blob(5 if j%2 else 1,(0,.227+.093*j,z+.066*sin(j*.65)-.046*j*attack),(r,.119,r))
    rod(2,(0,.683,z-.235*attack),(0,.912,z-.11-.328*attack),.053,.002)
    for side in (-1,1):
        chain(1,[(side*.076,y-.418,z+.121),(side*.168,y-.516,z+.262),(side*.238,y-.59,z+.26+.049*walk)],[.026,.021,.003])
        for j in range(3):
            step=.076*walk*side*(-1)**j
            chain(1,[(side*.107,.097*j-.083,z),(side*.293,.19*j-.16+step,z-.162),(side*.187,.247*j-.119+step,z-.361+.08*cast)],[.031,.024,.006])
        for j in range(2):
            hub=np.array([side*.094,.087*j,z+.115])
            tip=hub+[side*(.86-.302*j),.073+.546*j,flap*1.77+.19]
            for k in range(7):
                u=(k-3)*.048
                rod(4 if k%3 else 3,hub,tip+[-side*.126*(k-3)**2/9,u,.027*k],.033,.023)

def mammal(z,y):
    cat=has('cat lion carbuncle')
    wolf=has('silverwolf')
    small=name in ('cat','bearCub')
    # Hip, waist and shoulder girdle. Lower the neck and lead with the
    # forequarters on contact. The hind hock folds opposite the knee.
    L=.43 if bear else .475 if not small else .351
    z+=.043*cast-.115*attack-.157*small
    radius=.418 if bear else .235 if cat else .258
    hip=np.array([-.044*walk,L,z-.064])
    chest=np.array([.054*walk,-L+.41*y,z+.069+.059*cast])
    blob(0,hip,(radius,.327,radius),smooth)
    blob(0,chest,(radius*1.04,.371,radius*1.18),smooth)
    blob(0,(hip+chest)/2,(radius*.984,L+.183,radius*.974),smooth)
    rod(0,hip,chest,radius*.83,radius)
    for sign in (-1,1):
        for rear in (False,True):
            shift=sign*(-1 if rear else 1)
            step=shift*walk
            raiseFoot=max(0,shift*passing)
            joint=(hip if rear else chest)+[sign*radius*.7,0,-.044]
            paw=np.array([sign*radius*.784,(L if rear else -L)+step*.257,.084+raiseFoot*.203])
            knee=joint+[sign*.017,(-.167 if rear else .104)+step*.091,.427*(-joint[2])+.09*raiseFoot]
            ankle=paw+[0,.136 if rear else .041,.156+.041*raiseFoot]
            if not rear and sign==1:
                # Swipe with the near forepaw and plant the other three.
                reach=max(0,attack)
                paw += [.122*reach,-.627*reach,.446*reach]
                ankle += [.105*reach,-.534*reach,.368*reach]
                knee += [.07*reach,-.248*reach,.172*reach]
            thick=(.177 if bear else .107)*(1.18 if rear else 1)
            chain(0,[joint,knee,ankle],[thick,thick*.818,thick*.466])
            blob(0,joint,[thick,thick*1.26,thick*1.27])
            blob(0,knee,[thick*.83,thick*.85,thick*.872])
            rod(1 if bear or wolf else 0,ankle,paw,thick*.52,thick*.53)
            blob(1 if bear else 3,paw+[0,-.043,0],[thick*.76,thick*.97,.078])
            for j in (-1,0,1):
                blob(1 if bear else 3,paw+[j*thick*.39,-thick*.96,.002],[thick*.297,.062,.052])
        # Follow the coat instead of repeating a hard row of ridges.
        for j in range(27 if bear else 13):
            f=.05+.91*((j*.618+seed[1]*.003)%1)
            a=hip*(1-f)+chest*f
            theta=.47+1.67*((j*.297+seed[j%32]*.042)%1)
            start=a+[sign*radius*.874*sin(theta),0,radius*.865*cos(theta)]
            end=a+[sign*radius*1.019*sin(theta+.19),.054+.021*sin(j),radius*1.023*cos(theta+.215)]
            rod(0,start,end,.031 if cat else .049,.004)
    H=chest+[.024*walk,-.32+.69*y,(-.034 if bear else .222)+.135*cast-.122*attack+.093*hit]
    R=.333 if small else .298 if bear else .263 if cat else .248
    rod(0,chest,H,radius*.835,R*.81)
    blob(0,H,[R*1.025,R*.943,R*.952],smooth)
    if name=='lion' or wolf or bear:
        for k in range(18):
            u=k*tau/18
            p=H+[.245*cos(u),.143,.25*sin(u)]
            q=H+[.43*cos(u),.246,.438*sin(u)-.123]
            rod(1 if name=='lion' else 0,p,q,.102,.012)
    muzzle=.255 if bear else .182 if cat else .348
    nose=H+[0,-muzzle-.117,-.052]
    blob(2,H+[0,-muzzle,-.132-.058*attack],[.136,.114,.036+.038*attack])
    blob(3,H+[0,-muzzle+.013,-.152-.092*attack],[.114,.126,.052])
    for sign in (-1,1):
        ear=H+[sign*R*.679,.013,R*.594]
        if bear or name=='lion':
            blob(0,ear,[.118,.074,.122])
            blob(1,ear+[0,-.056,.013],[.072,.038,.084])
        elif name=='dog-hound':
            rod(1,ear,ear+[sign*.109,.083,-.361+.062*walk],.089,.051)
        else:
            tip=ear+[sign*.079,.032+.035*sign*walk,.209 if cat else .253]
            rod(0,ear,tip,.117,.009)
            rod(6,ear+[0,-.077,.018],tip+[0,-.017,-.036],.061,.002)
        eye=H+[sign*R*.465,-R*.816,.023]
        blob(1,eye+[0,.017,.028],[.086,.051,.057])
        blob(2,eye,[.056,.044,.052])
        blob(4,eye+[0,-.031,-.005],[.037,.02,.033])
        blob(2,eye+[0,-.046,0],[.014,.011,.032])
        blob(3,eye+[-.015,-.055,.017],[.011,.009,.009])
        blob(3,H+[sign*.067,-muzzle,-.079],[.098,.134,.076])
        if not cat:rod(0,H+[0,-.12,.002],nose+[0,.046,0],.136,.069)
        if name=='cat-sabre':rod(3,nose+[sign*.097,.011,-.051],nose+[sign*.084,-.016,-.271],.037,.004)
        for i in range(4):
            rod(0 if i<2 else 3,H+[sign*.144,-.077,.018-.042*i],H+[sign*(.298-.013*i),.025,-.066-.048*i],.054,.006)
    blob(2,nose,[.065 if cat else .093,.055,.049])
    if name=='carbuncle':rod(4,H+[0,-.163,.143],H+[0,-.202,.349],.068,.006)
    if bear:blob(0,hip+[0,.32,.047],[.096,.102,.088])
    else:
        tail=[hip+[0,.202,.066]]
        for i in range(1,10):
            f=i/9
            tail.append(hip+[.295*f*sin(phase-3*f),.203+.95*f-.321*f*f,
                .067+(.531*f-.09*sin(6*f) if small else .206*sin(5.2*f+.216*walk)-.166*f)])
        for i,(a,b) in enumerate(zip(tail,tail[1:])):
            thick=.057 if cat else .118-.007*i
            rod(1 if i>=7 or (cat and i in (2,5)) else 0,a,b,thick,thick*.965)
            blob(1 if i>=7 else 0,b,[thick]*3)

def dress(z,y,top):
    priest=has('bishop lich')
    court=has('queen handmaiden nymph fairy')
    fighter=has('goblin merc yeek trooper minotaur knight lizardman')
    heavy=has('giant cyclops troll')
    if not (priest or court or fighter or heavy or has('mummy rook pawn zombie')):return
    face=np.array([.059*walk,y-.131,top])
    # Sewn panels keep the same folds in all poses. The hem trails the stride.
    if court or priest or has('pawn rook'):
        last=None
        for j in range(17):
            u=j*pi/8
            wave=sin(u*5+walk)
            reach=.44+.052*wave+.086*cast
            hem=(reach*sin(u)+.057*walk,.05-reach*cos(u),(.26 if priest else .37)+.08*wave+.096*cast)
            if has('fairy nymph'):hem=(hem[0],hem[1],hem[2]+.256)
            ring=[(.29*sin(u),y*.41-.244*cos(u),z+.236),(.32*sin(u),-.281*cos(u),z-.046),hem]
            if last is not None:
                for k in (0,1):
                    add(1 if j%4 else 6,np.array([last[k],ring[k],ring[k+1],last[k+1]]),np.array([[0,1,2],[0,2,3]]))
                rod(5,last[-1],ring[-1],.027,.028)
            last=ring
    if priest:
        rod(1,face+[0,.012,.177],face+[.08,.079,.758],.332,.061)
        rod(5,face+[0,-.052,.155],face+[0,-.049,.228],.337,.334)
        blob(4,face+[0,-.362,.198],[.078,.035,.091])
        if has('lich'):
            for side in (-1,1):
                rod(3,face+[side*.272,0,.133],face+[side*.426,.119,.539],.089,.009)
                blob(2,face+[side*.121,-.251,.007],[.086,.048,.093])
                blob(4,face+[side*.121,-.294,.007],[.039,.02,.041])
    if has('rook'):
        rod(1,face+[0,0,.096],face+[0,0,.286],.341,.381)
        for j in range(8):
            u=tau*j/8
            p=face+[.309*sin(u),.309*cos(u),.247]
            rod(5,p,p+[0,0,.15],.081,.083)
    if has('pawn'):blob(5,face+[0,0,.277],[.113,.113,.132])
    if court:
        blob(1,face+[0,.102,.119],(.358,.281,.278))
        for side in (-1,1):
            for i in range(4):
                chain(6 if i==1 else 1,[face+[side*.191,.017,.214],face+[side*(.267+.022*i),-.11+.066*i,-.026],face+[side*.318+.067*walk,.136*i,-.476-.067*i+.146*cast]],[.098,.102,.009])
            if has('nymph fairy'):
                for j in range(4):
                    rod(6,face+[side*.135,0,.213],face+[side*(.222+.088*j),.044,.566-.093*j],.071,.004)
    if fighter or heavy:
        # Asymmetric leather harness, buckle and hanging lamellae.
        for j in range(9):
            f=j/8
            x=(f-.5)*.684*mass
            blob(1,(x,y*.422-.276+.142*abs(2*f-1)**2,z+.104+.519*f),(.098,.051,.079))
        if heavy:
            for j in range(8):
                u=j*pi/4
                rod(1,face+[.167*sin(u),-.147+.09*cos(u),-.12],face+[.273*sin(u),-.178+.163*cos(u),-.581+.033*cos(u*3)],.083,.004)
        for s in (-1,1):
            if has('troll goblin'):
                rod(3,face+[s*.134,-.236,-.15],face+[s*.211,-.337,.009],.045,.003)
            if has('minotaur-fighter trooper knight') or s==1:
                blob(6,(s*.407*mass,y*.39,z+.516),(.231,.233,.163))
                for j in range(3):
                    blob(5,(s*.48*mass,y*.39-.145+j*.131,z+.544),(.078,.065,.128))
            for j in range(3):
                pod=(s*(.059+.105*j),-.218+.033*j,z+.013)
                rod(6 if j==1 else 1,pod,(pod[0]*1.19,-.291+.041*j-.081*s*walk,z-.214+.031*j),.102,.066)
        if has('merc yeek goblin'):
            blob(1,face+[0,.024,.174],(.337,.317,.19))
            rod(6,face+[0,.019,.284],face+[.082,.282,.601],.093,.028)
    if has('mummy'):
        for j in range(6):
            a=face+[0,0,.092+.034*j]
            rod(3 if j%2 else 5,a,a+[0,0,.033],.321-.016*j,.306-.016*j)
    rod(1,(0,y*.42,z+.023),(0,y*.42,z+.092),.339*mass,.331*mass)
    blob(5,(0,y*.42-.338*mass,z+.047),(.079,.048,.071))

def limb(start,length,side,pitch,spread):
    # Forward kinematics. Positive pitch swings forward from hanging at rest.
    axis=np.array([side*sin(spread),-sin(pitch)*cos(spread),-cos(pitch)*cos(spread)])
    end=np.asarray(start)+length*axis
    assert abs(np.linalg.norm(end-start)-length)<1e-7
    return end,axis

def arms(s,z,y):
    arm_keys.add(name)
    plate=has('armor living mech titan trooper knight golem')
    heavy=has('giant cyclops troll minotaur')
    caster=has('fairy nymph queen bishop pawn rook lich handmaiden')
    bone=has('skeleton lich')
    dead=has('zombie mummy')
    claw=has('imp lizardman shub harpy yith troll')
    size=1.21 if heavy else 1.08 if plate else .84 if caster else 1.
    shoulder=np.array([s*.378*mass,y*.39,z+.498])
    lead=attack if s<0 else 0
    guard=attack if s>0 else 0
    stride=-s*walk
    rest=.71+.19*s if dead else -.25 if heavy else -.12
    pitch=rest+(.23 if dead else .54)*stride+(1.34-rest)*lead-.21*guard+(.83-rest)*cast-.31*hit
    flex=.46 if dead else .86 if caster else .62
    bend=flex+(.35-flex)*lead+.18*stride+.72*guard+(1.74-flex)*cast+.27*hit
    length=.425 if heavy else .343 if caster else .385
    elbow,u=limb(shoulder,length,s,pitch,(.49 if heavy else .415)+.24*cast-.30*lead)
    wrist,v=limb(elbow,length*.93,s,pitch+bend,.253*cast-.16*guard-.066)
    # The wrist defines a local frame for both the hinge and the fingers.
    across=np.cross(v,[s,0.,0.])
    across/=np.linalg.norm(across)
    inward=np.cross(v,across)
    palm=wrist+.091*size*v
    if plate:
        blob(1,shoulder,(.212,.19,.183))
        rod(0,shoulder,elbow,.146,.103)
        pin=np.array([s*.139,0.,0.])
        rod(1,elbow-pin,elbow+pin,.119,.119)
        rod(5,elbow+.93*pin,elbow+1.12*pin,.072,.072)
        rod(1,elbow,wrist,.118,.086)
        for j in range(3):
            start=elbow+(.06+.088*j)*v
            rod(0 if j!=1 else 5,start,start+.081*v,.172-.018*j,.152-.018*j)
        if has('mech titan'):blob(4,elbow+1.14*pin,(.041,.062,.062))
    elif bone:
        blob(3,shoulder,(.107,.11,.101))
        rod(3,shoulder,elbow,.069,.053)
        blob(3,elbow,(.074,.079,.071))
        for k in (-1,1):
            rod(3,elbow+k*.038*across,wrist+k*.046*across,.036,.026)
        if caster:rod(1,shoulder,elbow,.157,.185)
    elif caster:
        blob(1,shoulder,(.138,.14,.137))
        rod(1,shoulder,elbow,.122,.093)
        blob(1,elbow,(.103,.109,.101))
        rod(1,elbow,wrist,.103,.142)
        rod(5,wrist-.069*v,wrist-.027*v,.15,.15)
    else:
        mid=shoulder+.53*length*u
        blob(0,shoulder,np.array([.155,.167,.157])*size)
        chain(0,[shoulder,mid,elbow],[.141*size,.148*size,.083*size])
        blob(0,mid+[0,-.032,0],np.array([.135,.136,.138])*size)
        blob(1,elbow,np.array([.098,.104,.097])*size)
        chain(0,[elbow,elbow+.119*v,wrist],[.091*size,.126*size,.065*size])
        if has('mummy'):
            for k in range(4):
                r=.129-.013*k
                rod(3 if k%2 else 5,elbow+(.084+.065*k)*v,elbow+(.139+.065*k)*v,r,r-.008)
        elif not (dead or claw):
            rod(1,elbow+.134*v,wrist,.132*size,.078*size)
            rod(5,wrist-.069*v,wrist-.037*v,.098*size,.095*size)
    color=3 if bone else 1 if plate else 0
    blob(color,palm,np.array([.096,.102,.105])*size)
    opened=1 if dead or claw or bone else .88 if caster else cast
    for j in range(4):
        k=j-1.5
        root=palm+size*(.051*v+.048*k*across)
        joint=root+size*((.072+.034*opened-.008*k*k)*v+.023*opened*k*across)
        tip=joint+size*((.102*opened-.043)*v+(.098-.054*opened)*inward)
        rod(color,root,joint,.038*size,.033*size)
        rod(3 if claw else color,joint,tip,.034*size,(.004 if claw else .018)*size)
    rod(color,palm+.066*size*inward,palm+size*(.123*inward+.084*v),.053*size,.034*size)
    return shoulder

def orc(z,y):
    # Crouched gait with an overhanging chest, high traps and an underbite.
    x=.085*passing
    z-=.14
    blob(7,(x,y*.4,z),(.445,.32,.31))
    blob(0,(x,y,z+.34),(.56,.35,.45))
    blob(0,(x,y+.01,z+.58),(.71,.42,.37))
    blob(1,(x,y+.15,z+.72),(.46,.34,.32))
    for side in (-1,1):
        a=side*walk
        foot=(side*.4,.33*a-.08,.12+.16*max(0,side*passing))
        knee=(side*.42,.17*a-.17,z-.25)
        chain(0,[(x+.24*side,y*.4,z),knee,foot],[.222,.181,.12])
        rod(7,foot,knee,.136,.19)
        blob(7,foot,(.191,.27,.125))
        blob(8,(foot[0],foot[1]-.128,foot[2]),(.196,.204,.114))
        blob(0,(x+side*.24,y-.245,z+.553),(.316,.179,.21))
        shoulder=(x+side*.618,y,z+.615)
        # Lead with the upper arm. The free hand guards during a strike.
        punch=attack if side<0 else 0
        guard=attack if side>0 else 0
        pitch=-.23+.57*a+1.56*punch+.79*cast-.42*hit-.19*guard
        elbow,upper=limb(shoulder,.464,side,pitch,.51-.32*punch+.21*cast)
        flex=.96+.18*a-.59*punch+1.02*cast+.77*guard+.29*hit
        wrist,axis=limb(elbow,.415,side,pitch+flex,-.10-.16*guard+.36*cast)
        fist=wrist+.137*axis
        blob(0,shoulder,(.247,.268,.254))
        belly=elbow-.197*upper
        chain(0,[shoulder,belly,elbow],[.201,.213,.128])
        blob(0,belly+[0,-.044,0],(.179,.192,.184))
        blob(1,elbow,(.145,.147,.144))
        chain(0,[elbow,elbow+.108*axis,wrist],[.132,.176,.102])
        rod(7,elbow+.116*axis,wrist,.177,.112)
        for t in (.129,.353):
            r=.187-(t-.129)*.236
            rod(5,elbow+t*axis,elbow+(t+.038)*axis,r,r-.008)
        # Rotate the knuckles and curled thumb with the forearm.
        across=np.cross(axis,[side,0.,0.])
        across/=np.linalg.norm(across)
        thumb=np.cross(axis,across)
        blob(0,fist,(.146,.153,.144))
        for j in range(4):
            k=j-1.5
            m=fist+axis*(.117-.014*k*k)+across*(.068*k)
            rod(0,m-.058*thumb,m+.071*thumb,.05,.042)
            blob(0,m-.049*thumb,(.052,.05,.055))
        blob(10,fist+.11*thumb+.041*axis,(.073,.078,.083))
        if side<0:
            for c,dz,r in [(5,.043,.384),(8,.104,.374),(9,.179,.308)]:
                blob(c,(shoulder[0]-.046,y,z+.61+dz),(r,r,.176))
            for j in range(3):
                u=-.49-.193*j
                rod(3,(x+u,y,z+.926),(x+u-.128*j,y+.02,z+1.151-.059*j),.091,.006)
        else:
            # Asymmetric scarlet shoulder wrap.
            blob(6,shoulder,(.27,.279,.238))
            rod(5,belly-.069*upper,belly-.026*upper,.222,.219)
    for side in [-1,1]:
        chain(7,[(x-.26,y-.29*side,z+.18),(x+.105,y-.441*side,z+.53),(x+.48,y-.301*side,z+.825)],[.082,.087,.108])
    rod(7,(x,y*.4,z-.06),(x,y*.4,z+.127),.461,.448)
    blob(5,(x,y*.4-.448,z+.04),(.139,.051,.104))
    rod(6,(x,y*.4-.354,z),(x+.078*walk,y*.4-.391,z-.344),.186,.098)
    Y=y-.394-.096*attack
    Z=z+.905+.046*cast-.053*hit
    blob(0,(x,Y,Z),(.378,.318,.372),smooth)
    blob(1,(x,Y-.195,Z-.129),(.348,.266,.227))
    blob(10,(x,Y-.331,Z-.163),(.307,.185,.156))
    blob(2,(x,Y-.477,Z-.115),(.254,.048,.041))
    blob(0,(x,Y-.329,Z-.056),(.281,.154,.112))
    blob(10,(x,Y-.38,Z+.026),(.137,.119,.095))
    for a in (-1,1):
        rod(0,(x+a*.275,Y,Z+.053),(x+a*.625,Y+.147,Z+.266),.147,.006)
        rod(1,(x+a*.327,Y-.084,Z+.073),(x+a*.561,Y+.056,Z+.209),.079,.002)
        blob(5,(x+a*.431,Y-.042,Z-.008),(.048,.044,.068))
        blob(2,(x+a*.163,Y-.272,Z+.087),(.127,.073,.091))
        blob(4,(x+a*.163,Y-.336,Z+.081),(.066,.037,.041))
        rod(1,(x+a*.035,Y-.318,Z+.123),(x+a*.283,Y-.236,Z+.2),.075,.06)
        blob(2,(x+a*.061,Y-.485,Z+.008),(.029,.016,.022))
        chain(3,[(x+a*.192,Y-.452,Z-.18),(x+a*.237,Y-.512,Z-.074),(x+a*.257,Y-.508,Z+.062)],[.068,.048,.004])
    for j in range(6):
        rod(6 if j<4 else 2,(x,Y-.17+j*.083,Z+.286-.01*j*j),
            (x,Y-.135+j*.116,Z+.47-.016*j*j),.096,.057)

def treant(z,y):
    # Trunk, root fans, split boughs and overlapping tiers of foliage.
    drift=.097*passing+.062*sin(phase)*cast
    top=z+1.1
    for s in (-1,1):
        foot=(s*.36,.3*s*walk,.135+.195*max(0,s*passing))
        chain(0,[(drift,y,z+.29),(s*.328,y*.65,z-.144),foot],[.427,.267,.18])
        for j in range(6):
            a=tau*j/6+.26*s
            tip=np.array(foot)+[.38*cos(a),.49*sin(a),-.102]
            chain(1 if j%2 else 0,[foot,np.array(foot)+[.226*cos(a),.27*sin(a),-.038],tip],[.157,.09,.014])
    chain(0,[(drift,y,z-.22),(drift,y,z+.4),(drift,y,top),(drift-.121,y+.08,top+.55)],[.53,.411,.52,.251])
    for j in range(17):
        a=tau*j/17
        pts=[(drift+r*cos(a+u),y+r*sin(a+u),z+h) for r,u,h in
             [(.63,.2,-.43+.17*sin(j)),(.443,.05,-.1),(.41,.15,.37),(.483,0,.93),(.534,.13,1.42+.14*cos(j))]]
        chain([1,0,5,0][j%4],pts,[.01,.107,.053,.068,.008])
    for s in (-1,1):
        # Forked shoulders slope down from the trunk. Keep the elbow clear
        # of the crown and rotate branch tips with the wrist.
        shoulder=np.array([drift+s*.574,y+.021,top-.262])
        pitch=-.24+.41*s*walk+1.38*attack+.81*cast-.33*hit
        elbow,u=limb(shoulder,.625,s,pitch,.686+.21*cast-.27*attack)
        wrist,v=limb(elbow,.606,s,pitch+.84-.30*attack+1.23*cast,.143+.16*cast)
        palm=wrist+.123*v
        knot=shoulder+.32*u+[s*.048,.063,.034]
        chain(0,[(drift,y,top-.12),shoulder,knot,elbow],[.30,.248,.185,.135])
        blob(1,elbow,(.156,.159,.163))
        mid=elbow+.238*v+[s*.068,0,0]
        chain(0,[elbow,mid,wrist,palm],[.137,.192,.102,.146])
        for n,c in [(-1,1),(1,5)]:
            offset=np.array([s*n*.077,-.104,.014])
            chain(c,[shoulder+offset,knot+offset,elbow+offset*.57,mid+offset,wrist+offset*.48],
                  [.081,.069,.041,.061,.022])
        fork=elbow+[s*.19,.117,.17]
        chain(1,[mid,fork,fork+[s*.077,.12,.238]],[.103,.064,.004])
        rod(0,fork,fork+[s*.184,.03,.095],.047,.005)
        blob(0,palm,(.152,.15,.152))
        bend=np.cross(v,[s,0.,0.])
        bend/=np.linalg.norm(bend)
        inward=np.cross(v,bend)
        for j in range(4):
            k=j-1.5
            knuckle=palm+.095*v+k*.068*bend
            split=knuckle+(.173-.024*k*k)*v+k*.048*bend+.031*inward
            chain(0,[palm,knuckle,split,split+.103*v+.112*inward+k*.021*bend],[.08,.061,.041,.006])
        chain(1,[wrist,palm+.218*inward,palm+.21*inward+.176*v],[.086,.055,.009])
        # A carved brow and recessed ember or frost eyes in the trunk itself.
        blob(2,(drift+s*.203,y-.463,top-.159),(.174,.089,.133))
        blob(4,(drift+s*.203,y-.539,top-.162),(.106,.043,.067))
        blob(3,(drift+s*.201,y-.581,top-.165),(.041,.021,.05))
        chain(0,[(drift,y-.531,top-.115),(drift+s*.28,y-.519,top+.03),(drift+s*.648,y-.38,top+.176)],[.078,.119,.007])
    rod(5,(drift,y-.482,top-.08),(drift,y-.688,top-.389),.113,.061)
    blob(2,(drift,y-.446,top-.507),(.299,.082,.099))
    for j in range(7):
        u=(j-3)*.09
        rod(0 if j%2 else 1,(drift+u,y-.464,top-.566),(drift+1.33*u,y-.561,top-.985+.088*abs(j-3)),.067,.008)
    for j in range(9):
        a=j*2.4
        r=[1.01,.835,.62][j%3] if j<8 else .12
        H=top+.669+.119*(j%3)+.118*sin(3*a)+(.527 if j==8 else 0)
        crown=(drift*1.58+r*cos(a)+.074*flap,y+r*sin(a),H)
        joint=(drift+.63*r*cos(a),y+.63*r*sin(a),H-.414)
        chain(0,[(drift,y,top-.17),joint,crown],[.174,.12,.066])
        for k in range(4):
            b=a+k*1.57
            tip=np.array(crown)+[.356*cos(b),.318*sin(b),.091*sin(3*b)]
            rod(1,joint,tip,.074,.028)
            blob(6,tip,(.359,.317,.218))
            for u in range(5):
                az=b+1.257*u
                leaf=tip+[.217*cos(az),.194*sin(az),.074*sin(az*3)]
                end=leaf+[.137*cos(az),.136*sin(az),-.154-.122*sin(az*4)**2]
                rod(6+(u+j)%3,leaf,end,.128,.002)
            for l in range(3):
                m=tip+[.148*cos(b+2*l),.127*sin(b+2*l),.089+.062*l]
                blob(7+l%2,m,(.217,.206,.182))
                if has('ent-fire'):
                    rod(9 if l==1 else 8,m,m+[.071*flap+.047*sin(b),.027,.23+.14*sin(b+l)**2],.107,.002)
                else:
                    blob(9,m+[0,0,.107],(.194,.185,.095))
            if has('ent-cold'):
                rod(8,tip,tip+[0,0,-.372-.196*cos(b)**2],.069,.003)

def berserker(z,y):
    # Open spaces between ribs, pelvis and spine survive at paperdoll scale.
    hip=np.array([0.,.32*y,z])
    neck=np.array([.056*walk,y-.08,z+.764])
    for j in range(9):
        t=j/9
        a=hip*(1-t)+neck*t+[0,.092*sin(pi*t),0]
        blob(0,a,(.084,.093,.059))
    rod(3,hip,neck,.052,.059)
    for s in (-1,1):
        socket=hip+[s*.191,0,0]
        blob(0,socket,(.135,.139,.117))
        rod(3,hip,socket,.071,.094)
        knee=np.array([s*.255,-.103-.134*s*walk,.56*z+.083*max(0,s*passing)])
        foot=np.array([s*.251,-.231*s*walk,.093+.17*max(0,s*passing)])
        rod(3,socket,knee,.07,.049)
        blob(0,knee,(.091,.095,.091))
        for dx in [-.042,.042]:
            rod(3,knee+[dx,0,0],foot+[dx*.73,0,0],.032,.026)
        blob(0,foot,(.079,.091,.077))
        for k in range(4):
            rod(3,foot+[(k-1.5)*.029,0,0],foot+[(k-1.5)*.057,-.187,-.058],.031,.022)
        shoulder=arms(s,z,y)
        rod(3,neck-[0,0,.14],shoulder,.059,.078)
        for i in range(4):
            h=z+.226+i*.109
            r=[.218,.273,.311,.282][i]
            pts=[(s*r*sin(a),y*.57+.213*cos(a),h+.043*cos(a)) for a in np.linspace(0,pi,8)]
            chain(3,pts,[.036]*8)
        if s<0:
            blob(1,shoulder,(.227,.207,.139))
            for k in range(3):
                root=shoulder+[-.124+.102*k,0,.092]
                rod(3,root,root+[-.122+.043*k,0,.155+.058*k],.051,.003)
        for k in range(3):
            root=hip+[s*(.051+.094*k),-.144+.028*k,0]
            rod(6,root,root+[.02*s,-.042,-.262+.068*k+.045*s*walk],.074,.042)
    rod(0,(0,y*.57-.201,z+.201),(0,y*.57-.201,z+.57),.042,.054)
    rod(1,hip-[0,0,.033],hip+[0,0,.064],.296,.291)
    blob(5,hip+[0,-.281,.016],(.083,.044,.065))
    skull=neck+[0,-.113,.142-.077*attack]
    blob(0,skull,(.294,.253,.275),smooth)
    blob(3,skull+[0,-.123,-.101],(.222,.168,.108))
    blob(2,skull+[0,-.186,-.181],(.178,.083,.067+.04*attack))
    blob(0,skull+[0,-.141,-.234-.063*attack],(.182,.126,.063))
    for s in (-1,1):
        blob(2,skull+[s*.119,-.22,.018],(.106,.075,.097))
        blob(4,skull+[s*.114,-.29,.011],(.044,.022,.036))
        rod(3,skull+[s*.022,-.238,.073],skull+[s*.222,-.177,.141],.044,.046)
        rod(2,skull+[s*.026,-.291,-.122],skull+[0,-.269,-.046],.031,.014)
        for k in range(3):
            t=skull+[s*(.023+.042*k),-.274,-.137]
            rod(3,t,t-[0,0,.046],.02,.016)
    # A knotted red headband trails the motion.
    rod(6,skull+[0,0,.129],skull+[0,0,.211],.274,.206)
    for s in (-1,1):
        chain(6,[skull+[.174,.135,.155],skull+[.292,.29,.031*s],
            skull+[.346+.085*walk,.381+.103*s,-.336+.114*s+.076*flap]],[.072,.061,.011])

def draw():
    global lift
    h=.073*cast+.052*abs(walk)-.078*hit
    z=.82+h
    y=-.226*attack+.136*hit
    if floating:z+=.116+.094*sin(phase+.48)+.21*cast
    if has("skeleton-berserker"):berserker(z,y)
    elif has("ent"):treant(z,y)
    elif has("orc"):orc(z,y)
    elif has("dragon drake"):wyrm(z,y)
    elif has("bee wasp"):swarm(z,y)
    elif beast and not has("griffin mammoth cerberus"):mammal(z,y)
    elif beast:
        z+=.082*(mass-1)
        if has('cat-sabre'):
            for s in (-1,1):rod(3,(s*.122,y-1.146,z+.204),(s*.157,y-1.21,z-.116),.052,.004)
        if has('carbuncle'):
            rod(4,(0,y-1,z+.36),(0,y-1.037,z+.72),.103,.007)
        if has('dog hound'):
            for s in (-1,1):blob(1,(s*.31,y-.711,z+.294),(.105,.156,.221))
        if has('bearCub'):blob(3,(0,y-.55,z+.015),(.316,.231,.208))
        blob(0,(0,y*.31,z),(.367*mass,.686,.384*mass),smooth)
        blob(1,(0,y*.61-.33,z+.063),(.4*mass,.384,.392*mass))
        for s in (-1,1):
            for pair in (-1,1):
                lift=max(0,pair*s*passing)
                leg(s,.416*pair,z,walk*s*pair,pair>0)
            for i in range(4):
                rod(1,(s*.25,y*.31-.19+i*.181,z+.249),(s*.357*mass,y*.31-.11+i*.181,z-.024),.069,.008)
            if winged:pinion(s,-.169,z+.25,1.24,not has('griffin'))
            if has('mammoth'):
                chain(3,[(s*.19,y-.83,z+.012),(s*.28,y-1.16,z-.18),(s*.29,y-1.51,z+.075)],[.088,.061,.004])
                blob(0,(s*.367,y-.696,z+.23),(.263,.119,.322))
        if has('mammoth'):chain(0,[(0,y-1,z+.19),(0,y-1.246,z-.25),(.123*walk,y-1.39,z-.58),(.16,y-1.52,z-.49)],[.15,.109,.082,.048])
        if has('lion'):blob(1,(0,y-.598,z+.205),(.464,.344,.475),smooth)

        for s in ([-1,0,1] if has('cerberus') else [0]):
            head(s*.43,y-.733+abs(s)*.157,z+.24+cast*.18-attack*.19-abs(s)*.075,.273 if has('cerberus') else .347)
        L=.34 if bear else .89+ear*.4
        if bear:blob(1,(0,.659,z+.104),(.103,.142,.122))
        else:chain(0,[(0,.44,z),(.113*walk,.65+.28*L,z+.11),(.236*sin(phase+.72),.64+.65*L,z+.31),(.263*sin(phase+1.21),.61+L,z+.43+cast*.134)],[.132,.095,.055,.009])

    elif has('spider'):
        z+=.148*attack
        blob(0,(0,.253,z-.207),(.374,.456,.358),smooth)
        head(0,y-.28,z-.197,.281)
        for i in range(3):blob(1,(0,.17+i*.149,z-.203),(.389-i*.019,.062,.37-i*.019))
        for s in (-1,1):
            if winged:pinion(s,.086,z,1.024,True)
            for i in range(4 if not winged else 3):
                u=i-1.5
                p=s*(-1)**i
                chain(1,[(s*.19,.135*u,z-.25),(s*(.81-.067*abs(u)),.36*u+walk*p*.092,z-.03+.18*attack),(s*.96,.51*u+.146*p*walk,.028+.142*max(0,p*passing)+.27*cast)],[.065,.043,.009])
            rod(3,(s*.13,y-.46,z-.27),(s*.098,y-.635,z-.405-.16*attack),.073,.006)
    elif has('ghost geist shade phantom'):mantle(z,y)
    elif has('gun'):orbiter(z,y)
    elif has('bat chicken duck shamo'):avian(z,y)
    elif has('hand'):
        blob(0,(.078*walk,y,z),(.351,.224,.432),smooth)
        for i in range(5):
            x=(i-2)*.16
            chain(0,[(x*.83,y,z+.131),(x*1.22,y-.029,z+.55-.056*abs(i-2)),(x*(1+cast*.6),y-.18-.39*attack,z+.82-.082*abs(i-2)+.081*sin(phase+i)),(x,y-.352-.42*attack,z+.797-.067*abs(i-2))],[.095,.079,.052,.005])
        blob(4,(.07*walk,y-.219,z),(.116,.036,.127))
        rod(1,(0,y,z-.19),(.093*walk,.25,z-.72),.228,.004)
    elif has('cloud ghost geist shade phantom deformed impure drone bit2 candle mass'):
        blob(0,(0,y,z),(.41,.36,.38),smooth)
        blob(3,(0,y-.329,z),(.245,.133,.208))
        blob(2,(.045*walk,y-.433,z),(.119,.062,.15))
        blob(4,(.051*walk,y-.486,z),(.061,.024,.09))
        for i in range(8):
            t=i*pi/4+.16*walk
            x,b=cos(t),sin(t)
            if has('cloud'):blob(6,(.39*x,y+.26*b,z+.08*sin(i+phase)),(.255,.195,.226))
            if has('drone bit2 mass'):rod(1,(x*.31,y+.24*b,z),(x*.653,y+.55*b,z+.143+flap),.128,.028)
            else:chain(6,[(x*.22,y+.25*b,z-.11),(x*.37,y+.36*b,z-.41),(.54*x+.12*sin(i+phase),y+.47*b-.29*attack,z-.67+.115*sin(i+phase))],[.107,.064,.006])
        if has('candle'):rod(5,(0,y,z+.26),(.14*walk,y,z+.881),.213,.006)
    else:
        bird=has('duck chicken shamo bat')
        if bird:z-=.18
        reach=.69 if bird else 1
        blob(0,(0,y*.4,z+.28*reach),(.357*mass,.253,.431*reach),smooth)
        blob(1,(0,y*.47,z+.493*reach),(.411*mass,.279,.281*reach))
        if has('pawn queen bishop rook knight armor living golem titan mech trooper'):
            for i in range(4):blob(5 if i==0 else 1,(0,y*.44,z+.092*i),(.331*mass,.257,.059))
        if has('pawn queen bishop rook'):
            rod(0,(0,0,.092),(0,y*.41,z+.265),.407,.144)
            blob(5,(0,0,.137),(.456,.46,.095))
        for s in (-1,1):
            lift=max(0,s*passing)
            leg(s,0,z,-s*walk)
            if winged:pinion(s,.04,z+.445*reach,1.17,not has('harpy'))
            if bird:continue
            a=arms(s,z,y)
            if has('mech titan'):
                if name=='mech-golem-b':
                    rod(5,(s*.214,.1,z+.5),(s*.345,.223,z+1.355),.12,.022)
                if name=='mech-golem-a':
                    blob(1,(s*.371,.12,z+.715),(.181,.293,.178))
            if has('shub yith'):chain(6,[a,(s*.72,.18,z+.833),(s*.991,-.11,z+.9+flap),(s*.83,y-.518,z+.616)],[.135,.097,.061,.009])
        top=z+.919*reach+cast*.067-attack*.118
        head(.059*walk,y-.131,top,.31 if not bird else .262)
        dress(z,y,top)
        if has('minotaur lizardman'):
            chain(1,[(0,.17,z),(.12*walk,.49,z-.21),(.21*sin(phase),.67,z-.43),(.21*cos(phase),.85,z-.35)],[.087,.071,.053,.01])
        if has('knight armor trooper mech titan living golem'):
            blob(1,(.059*walk,y-.09,top+.131),(.349,.327,.247))
            for side in (-1,1):
                rod(5,(side*.239,y-.203,top+.112),(side*.309,y-.303,top-.194),.087,.038)
            rod(5,(0,y-.381,top+.206),(0,y-.432,top-.119),.044,.021)
        if has('skeleton mummy zombie lich'):
            for side in (-1,1):
                for i in range(4):
                    rod(3,(side*.252,y*.42-.174,z+.149+i*.089),(side*.027,y*.42-.264,z+.119+i*.089),.039,.025)
        if has('cyclops'):
            blob(3,(0,y-.432,top+.027),(.246,.087,.137))
            blob(2,(0,y-.514,top+.027),(.072,.032,.099))
        for i in range(5):
            u=(i-2)*.113
            if has('queen rook bishop knight armor living trooper mech titan chicken shamo'):
                rod(5,(u,y-.128,top+.19),(u*1.26,y-.081,top+.346+(.193 if i==2 and not has('rook') else 0)),.063,.054 if has('rook') else .004)
            elif not bird:
                rod(1,(u,y-.014,top+.154),(1.33*u,y+.212,top-.261-.151*ear),.101,.032)
        blob(4,(0,y*.47-.275,z+.493*reach),(.074,.041,.091))
        if has('duck chicken shamo'):rod(1,(0,.132,z+.135),(0,.662,z+.466),.211,.041)

arm_keys=set()
for key in sorted(set(source)-covered):
    name=key.split('-objs')[0]
    seed=hashlib.sha256(key.encode()).digest()
    bear=has('bear bearCub grizzlyBear whiteBear kumatan')
    beast=bear or has('dog cat hound silverwolf cerberus lion mammoth dragon drake griffin carbuncle')
    winged=has('bat bee wasp dragon drake griffin fairy harpy imp duck chicken shamo')
    floating=has('gun bat bee wasp fairy hand drone bit2 cloud phantom ghost geist shade candle deformed impure mass')
    ear=.09+.37*seed[0]/255
    mass=(1.22 if bear or has('mammoth minotaur golem titan giant troll') else .91)+seed[1]*.00054
    base,trim='986345','4a2a2c'
    if has('cat lion griffin bee wasp'):base,trim='de9c47','6b3926'
    if has('ghost geist shade phantom yith shub hand cloud'):base,trim='6d83b7','342751'
    if has('whiteBear silverwolf skeleton mummy duck chicken'):base,trim='e2dbce','7b829b'
    if has('bat imp cerberus dragon shamo'):base,trim='b43c44','482238'
    if has('dragon-sea'):base,trim='55b6bb','344576'
    if has('goblin lizardman troll drake'):base,trim='83a854','334031'
    if has('mech titan armor living drone knight bit2 mass gun trooper'):base,trim='8395ae','27374c'
    if has('spider bat-vampire'):base,trim='463458','aa355e'
    if has('golem-gold armor-gold'):base,trim='eeb956','90572c'
    if has('fairy nymph harpy queen bishop'):base,trim='a572ae','583974'
    palette=np.array([list(bytes.fromhex(c)) for c in [base,trim,'17142a','ffe2ae','80fff5','efae46','8cdedc' if floating else 'e98156']],float)
    palette[:2]*=.76+np.array(list(seed[2:5]))*.00165
    if has('bee wasp'):palette[1]=[45,28,34];palette[4]=[148,220,241]
    if has('dragon-sea'):palette[6]=[135,249,237]
    if has('mech-golem-b'):palette[0]=[133,63,48]
    if has('mech-golem-a'):palette[0]=[48,138,134]
    if has('bat bat-vampire'):palette[0]=[96,61,121] if name=='bat' else [114,31,54]
    if has('chicken shamo duck'):
        palette[6]=[201,48,30]
        palette[0]=[231,193,122] if seed[0]%2 else [226,220,195]
    if has('ghost'):palette[0]=[168,215,237]
    if has('shade'):palette[0]=[76,52,116]
    if has('phantom'):palette[0]=[55,163,166]
    if has('cat cat-wild cat-sabre'):
        palette[0]=[(217,162,87),(211,202,182),(134,141,165),(82,72,83)][seed[4]%4]
        palette[1]=palette[0]*.52
    if beast and not has('cerberus dragon drake'):
        palette[4]=[255,190,64]
    if has('imp-chaos'):palette[0]=[178,87,189]
    if has('imp-nether'):palette[0]=[69,101,178]
    if has('hand-killer'):palette[0]=[181,62,86]
    if has('hand-magic'):palette[0]=[132,83,195]
    if has('hand-drown'):palette[0]=[44,145,147]
    if bear:
        palette[0]=[153,121,86] if not has('whiteBear grizzlyBear') else ([219,212,193] if has('whiteBear') else [122,84,55])
        palette[1]=palette[0]*.509
        palette[3]=palette[0]*1.181
    if has('cat dog hound silverwolf'):
        palette[6]=[191,112,106]
        palette[4]=[128,209,158] if seed[0]%2 else [250,182,66]
    if has('bishop queen handmaiden nymph fairy lich'):
        palette[0]=[208,181,156] if name!='lich' else [190,195,159]
        palette[1],palette[6]={
            'bishop':([100,46,66],[223,202,164]),'queen':([59,41,96],[212,99,134]),
            'handmaiden':([44,65,87],[180,202,215]),'nymph':([45,100,78],[171,211,115]),
            'fairy':([67,93,141],[255,164,168]),'lich':([52,43,74],[92,141,148])}[name]
    if has('giant cyclops troll'):palette[6]=[112,81,56]
    if has('merc knight minotaur-fighter trooper'):palette[6]=[89,111,135]
    if has('skeleton-berserker'):palette=np.array([[211,196,159],[68,53,59],[34,23,35],[244,224,182],[255,78,24],[192,128,54],[159,36,35]],float)
    if has('orc'):swatches='719747 385633 241921 ffedbf ffc33c b37436 a82f29 56312b 485065 919a9c a3bc58'
    if has('ent-cold'):swatches='8d644d 513a39 221f33 e4f7ef 91ffff c69969 224358 37717a 78afb3 d5e9e7'
    if has('ent-fire'):swatches='874331 4e2928 281821 ffe091 ffad1b ce7540 711e26 b33520 e5651d ffb52e'
    if has('orc ent'):palette=np.array([list(bytes.fromhex(c)) for c in swatches.split()],float)
    poses=[];faces=[];colors=[]
    for i in range(15):
        first=i==0
        phase=[0,pi/2,pi,3*pi/2,.21,1.42,2.37,3.46,.23,1.15,2.19,3.35,2.01,3.12,.062][i]
        walk=sin(phase) if i<4 else 0
        passing=cos(phase) if i<4 else 0
        attack=[-.24,.44,1,.19][i-4] if 4<=i<8 else 0
        cast=[.12,.56,1,.32][i-8] if 8<=i<12 else 0
        hit=[1,.22][i-12] if 12<=i<14 else 0
        flap=.262*sin(phase+.48)+.34*cast
        count=0;verts=[]
        draw()
        poses.append(np.concatenate(verts))
    if beast and not has("dragon drake griffin mammoth cerberus"):
        # Vertex-local colours stay attached to each moving triangle over the cycle.
        center=poses[0][np.concatenate(faces)].mean(axis=1)
        X,Y,Z=center.T
        colors=np.array(colors)
        coat=(colors==palette[0]).all(axis=1)
        dark=.11*np.sin(X*24+Y*13+Z*19)+.054*np.cos(Z*59-Y*11)
        if has("cat") and seed[0]%3!=0:
            stripe=np.cos(23*Y+Z*5+2*np.sin(6*Z+X))>.53
            dark-=.365*stripe*(Z>.61)
        if has("silverwolf dog"):dark-=.27*np.clip(3*(Z-.68),0,1)
        dark-=.28*np.clip((.57-Z)*2,0,1)
        colors[coat]*=1+dark[coat,None]
    np.savez(dest/(key+'.npz'),xyz=np.float32(poses),tri=np.int32(np.concatenate(faces)),rgb=np.float32(colors),key=key)
print('Additional monsters',len(set(source)-covered))



(out/'arm_keys.txt').write_text(' '.join(sorted(arm_keys)))
