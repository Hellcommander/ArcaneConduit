"""Arcane Conduit. Parametric spell sculptures in metres, projectile axis +Y."""
import math,random,re,hashlib,colorsys
from math import sin,cos,pi,sqrt
import numpy as np
tau=2*pi
palette=dict(Vitalics=145,Gravitics=266,Entropy=318,Phasics=205,Bindings=43,Voltaics=219,Photonics=56,Atmospherics=178,Pyrolysis=17,Clockwork=31,Kinetics=9,Synthetics=169,Cryonics=194,Runics=278,Abyssal=250,Tactics=37,Illumination=49,Osmotics=160,Hydromancy=200,Celestial=232)
themes='leaf orbit thorn gate cage arc prism gale flame gear dart drone frost rune eclipse compass sun helix tide star'.split()
defaults=dict(zip(palette,themes))
def identify(sp):
    label=sp['id'].lower()
    for pattern,group in [
        ('shield|ward|aegis|bulwark|bastion|barrier|buckler|armou?r|shell|veil','shield'),
        ('time|tempor|chrono|clock|hour|haste|overclock','clock'),
        ('portal|fold|teleport|warp|blink|rift|dimension|phase','gate'),
        ('thorn|vine|root|grove|forest|tree|leaf|briar|spore|seed|bloom','leaf'),
        ('heal|mend|repair|cure|regen|resur|vital|restore|revive','mend'),
        ('lightning|thunder|shock|volt|electr|static|spark|storm|empbloom','arc'),
        ('frost|blizzard|ice|snow|cryo|freeze|absolutezero|glaci','frost'),
        ('fire|flam|burn|magma|inferno|lava|ember|scorch|pyro|solar','flame'),
        ('mist|steam|cloud|wind|gust|twister|tornado|air|vortex','gale'),
        ('wave|tide|water|ocean|rain|pool|splash|geyser|brine|whirlpool','tide'),
        ('gravity|grav|mass|singularity|well|orbit|magnet','orbit'),
        ('drone|turret|construct|scanner|automaton|mech|golem','drone'),
        ('blade|razor|disk|disc|saw|scythe|glaive|spin|slash','blade'),
        ('venom|toxin|poison|acid|corros|rot|decay|plague','helix'),
        ('void|abyss|dark|shadow|eclipse|black','eclipse'),
        ('chain|bind|cage|prison|anchor|snare|trap','cage'),
        ('death|blood|wraith|bone|soul|curse|necrot|skull','thorn'),
        ('rune|seal|sigil|ritual|enchant|glyph','rune'),
        ('prism|beam|light|laser|flare|radiant|ray|photon','prism'),
        ('star|astral|comet|celest|meteor|nova','star'),
        ('bolt|spear|shard|needle|lance|arrow|pierc|dart|spike','dart')]:
        if re.search(pattern,label):return group
    return defaults[sp['school']]
def design(sp):
    name=sp['id']
    seed=int(hashlib.sha256(name.encode()).hexdigest()[:12],16)
    rng=random.Random(seed)
    group=identify(sp)
    hue=dict(flame=17,frost=195,arc=220,tide=199,mend=151,leaf=116,orbit=264,eclipse=255,clock=35).get(group,palette[sp['school']])
    color=colorsys.hsv_to_rgb(((hue+rng.uniform(-13,13))%360)/360,rng.uniform(.57,.91),1.)
    return dict(id=name,group=group,seed=seed,color=color,school=sp['school'],name=sp['name'],style=sp['archetype'])
def build(job):
    rng=random.Random(job['seed'])
    rnd=rng.uniform
    g=job['group']
    count=rng.randint(3,7)
    phase=rnd(0,tau)
    twist=rnd(.7,2.4)*rng.choice([-1,1])
    length=rnd(.78,1.25)
    width=rnd(.79,1.22)
    verts=[];faces=[];uv=[]
    def sweep(points,radius,layer=0,sides=6,flat=1.):
        pts=np.array(points,dtype=float)
        tangent=np.gradient(pts,axis=0)
        tangent/=np.linalg.norm(tangent,axis=1)[:,None]
        ref=np.eye(3)[np.argmin(np.max(abs(tangent),axis=0))]
        u=np.cross(tangent,ref)
        u/=np.linalg.norm(u,axis=1)[:,None]
        v=np.cross(tangent,u)
        start=len(verts);N=len(pts)
        for i,p in enumerate(pts):
            t=i/(N-1)
            r=radius(t) if callable(radius) else radius
            for j in range(sides):
                a=tau*j/sides
                verts.append(tuple(p+r*(cos(a)*u[i]+sin(a)*flat*v[i])))
                uv.append((.025+.95*t,(.5+layer+.36*cos(a))/4))
                if i:
                    a0=start+(i-1)*sides+j
                    b0=start+(i-1)*sides+(j+1)%sides
                    faces.extend([(a0,b0,b0+sides),(a0,b0+sides,a0+sides)])
        last=start+(N-1)*sides
        for j in range(1,sides-1):
            faces.extend([(start,start+j+1,start+j),(last,last+j,last+j+1)])
    def path(fn,r,layer=0,n=15,sides=6,flat=1):
        sweep([fn(i/n) for i in range(n+1)],r,layer,sides,flat)
    def pol(a,r,y):return (cos(a)*r,y,sin(a)*r)
    def bead(p,r,layer=2,stretch=1,ns=8):
        path(lambda t:(p[0],p[1]+r*stretch*(2*t-1),p[2]),lambda t:r*sqrt(max(.008,1-(2*t-1)**2)),layer,6,ns)
    def hoop(r,y,a=0,tilt=0,amount=1,thick=.026,layer=1,n=30):
        path(lambda t:pol(a+tau*t*amount,r,y+tilt*sin(tau*t*amount)),thick,layer,n)
    def petal(t):return .006+.073*sin(pi*t)**.8
    def crystal(p,q,r,layer=2):
        path(lambda t:tuple(x+(y-x)*t for x,y in zip(p,q)),lambda t:.006+r*(1-abs(t-.4)*1.62),layer,5,5)
    if job.get('hazard'):
        # Grounded meter-scale effects. Z is up, XY is the surface.
        k=job['id'].lower()
        def radial(a,r,z):return (r*cos(a),r*sin(a),z)
        body=job.get('body')
        if body=='HorrorEye':
            # Open almond frame and iris with a hollow slit, readable from either side.
            for sign in (-1,1):
                path(lambda t:(.92*t-.46,.04*sin(t*pi),sign*.205*sin(pi*t)),
                     lambda t:.012+.025*sin(t*pi),0,26,7)
                path(lambda t:(sign*.062*sin(pi*t),-.025,.286*t-.143),.013,3,18)
                for i in range(5):
                    t=.13+.185*i
                    point=(.92*t-.46,.04*sin(t*pi),sign*.205*sin(pi*t))
                    crystal(point,(point[0]*1.26,.026,point[2]*1.6),.019,1)
            for i in range(16):
                a=tau*i/16
                r=.079+.063*abs(sin(a))
                sweep([pol(a,r,-.018),pol(a+.12,.166,0)],.012,2,5)
            hoop(.174,0,0,.01,.999,.014,3)
        elif body in ('Warp','Well','Sink','Swirl'):
            vertical=body=='Warp'
            radius=rnd(.42,.78)
            for i in range(count):
                a=phase+tau*i/count
                def strand(t):
                    angle=a+twist*t*1.8
                    r=radius*(.75+.23*t if vertical else .12+.88*t)
                    z=.07+.13*sin(pi*t) if body=='Sink' else .08+.62*t*t
                    if vertical:return (r*cos(angle),.09*sin(5*t+a),radius+r*sin(angle))
                    return radial(angle,r,z)
                path(strand,lambda t:.008+.035*sin(pi*t),i%3,26)
                bead(strand(.95),.037,3)
            if not vertical:bead((0,0,.11),.105,2)
        elif body in ('Mine','ChargedRunes','Turret'):
            high=body=='Turret'
            radius=rnd(.23,.41)
            z=.58 if high else .11
            for i in range(count+2):
                a=phase+tau*i/(count+2)
                path(lambda t:radial(a+.87*t*tau/(count+2),radius,.045),.019,i%3,8)
                crystal(radial(a,radius,.04),radial(a+.21,radius*.48,z),.042,i%3)
                if body=='ChargedRunes':
                    sweep([radial(a,radius,.05),radial(a+.17,radius*1.34,.055),radial(a+.33,radius,.05)],.012,2)
            bead((0,0,z),.096,3,1.45)
            if high:
                for i in range(3):hoop(.16+i*.025,z*.1,phase+i,.032,.83,.018,i)
        elif body in ('Flail','HostOfChains'):
            for i in range(count):
                a=phase+tau*i/count
                for n in range(8):
                    def link(t):
                        r=.09+.085*n+.064*cos(t*tau)
                        return radial(a+.042*(n%2)*sin(t*tau),r,.1+.28*(n/7)**2+(.036 if n%2==0 else .012)*sin(t*tau))
                    path(link,.012,i%3,12,5)
                crystal(radial(a,.69,.38),radial(a,.8,.57),.049,2)
        elif body in ('Motes','RepairSphere','LightningOrb','Wildmagic','Flame','ClusterBomb','LobbingGrenade'):
            radius=rnd(.10,.16) if body in ('ClusterBomb','LobbingGrenade') else rnd(.19,.36)
            bead((0,0,0),radius*.39,2,1.2)
            for i in range(count):
                a=phase+tau*i/count
                if body=='LightningOrb':
                    sweep([radial(a+rnd(-.23,.23),radius*(.3+.12*n),rnd(-.09,.09)) for n in range(7)],.014,i%3,4)
                elif body in ('Flame','Wildmagic'):
                    path(lambda t:radial(a+twist*t,radius*(.33+.25*sin(t*pi)),radius*(2*t-.55)),petal,i%3,14,5,.48)
                else:
                    path(lambda t:radial(a+twist*t,radius*(.36+.49*sin(pi*t)),radius*(1.45*t-.72)),radius*.074,i%3)
                    bead(radial(a,radius,.06*sin(a)),radius*.155,3)
        elif any(s in k for s in ('wave','waterfall','deluge','riptide','icefall')):
            for i in range(9):
                x=(i-4)*.215
                height=.8+.45*cos(x*2)+rnd(-.15,.12)
                if 'fall' in k or 'deluge' in k:
                    path(lambda t:(x+.055*sin(7*t+i),.09*cos(5*t+i),.04+height*t),lambda t:.015+.084*sin(pi*t),i%3)
                else:
                    path(lambda t:(x+.05*sin(6*t),.42*sin(4.8*t-1),.04+height*sin(t*2.1)),lambda t:.018+.113*sin(pi*t)**.7,i%3,19)
        elif any(s in k for s in ('twister','vortex','whirlpool','undertow','echo','step','brine','fog','mist','steam')):
            for i in range(count):
                a=tau*i/count
                path(lambda t:radial(a+twist*4*t,.13+.68*t,.055+(.13 if 'whirl' in k or 'step' in k else 1.15)*t*t),lambda t:.008+.045*sin(pi*t),i%3,32)
        elif 'lance' in k or 'flashfreeze' in k:
            for i in range(7):
                a=tau*i/7
                crystal(radial(a,.14,0),radial(a,.58,rnd(.51,1.45)),.105,i%3)
        elif 'bolt' in k or 'capsule' in k:
            bead((0,0,.35),.25,2,1.32)
            for j in range(count):
                path(lambda t:radial(t*tau+phase,.29+.04*j,.35+.2*sin(tau*t+j)),.022,j%3,24)
        elif 'jet' in k:
            for i in range(count):
                path(lambda t:(.095*cos(i*tau/count+6*t),t*1.3-.65,.18+.095*sin(i*tau/count+6*t)),petal,i%3)
        else:
            for i in range(10):
                a=tau*i/10
                height=rnd(.46,1.36)
                path(lambda t:radial(a+.4*t,.09+t*.69,.025+height*sin(t*2.36)),petal,i%3)
                bead(radial(a+.48,.82,height*.82),rnd(.028,.062))
    else:
        # The centre and silhouette have separate colour bands in the texture.
        if g in ('dart','frost','thorn','prism','star'):
            crystal((0,-.69,0),(0,1,0),.185,2)
        elif g not in ('gate','eclipse','clock','rune','shield'):
            bead((0,0,0),rnd(.165,.247),2,rnd(.9,1.48),12)
        if g in ('flame','gale','tide','helix','leaf','mend','thorn'):
            for i in range(count):
                a=phase+tau*i/count
                tail=rnd(.55,1.14)
                if g=='thorn':crystal(pol(a,.13,-.23),pol(a+.3,rnd(.29,.58),tail*.69),.085,i%3)
                elif g in ('leaf','mend'):
                    path(lambda t:pol(a+twist*.31*t,.084+(.31 if g=='leaf' else .22)*sin(t*pi),-.5+t*tail),petal,i%3,14,6,.38)
                    if g=='mend':bead(pol(a,.43,0),.046,2)
                elif g=='tide':
                    path(lambda t:pol(a+twist*t,.09+.35*sin(t*2.8),.41-.87*t+.14*sin(7*t)),petal,i%3,20)
                    bead(pol(a+twist,.45,-tail*.64),.048,2,1.7)
                elif g=='flame':
                    path(lambda t:pol(a+twist*t,.09+.18*sin(4*t)+.12*t,.39-tail*1.3*t),lambda t:.009+.098*(1-t)*sin(pi*t)**.45,i%3)
                else:
                    path(lambda t:pol(a+twist*t*3,.13+(.25*t if g=='gale' else .15*sin(pi*t)),.58-tail*1.46*t),lambda t:.008+.039*sin(pi*t),i%3,25)
        elif g=='arc':
            for i in range(count):
                a=phase+tau*i/count
                pts=[pol(a+rnd(-.32,.32),rnd(.075,.44),.63-j*.17) for j in range(9)]
                sweep(pts,.019,i%3,5)
                sweep([pts[3],pol(a+.41,.46,.12),pol(a+.53,.52,-.14)],.012,2,4)
        elif g in ('gate','orbit','eclipse','shield','clock','sun','rune'):
            if g=='orbit':
                for i in range(3):hoop(.4-i*.046,0,phase+tau*i/3,.36,.95,.024,i)
                bead(pol(phase,.42,0),.078)
            elif g=='shield':
                for i in range(3):hoop(.19+.14*i,.33-.092*i*i,phase,.01,.994,.029,i)
                for i in range(count):
                    a=phase+tau*i/count
                    path(lambda t:pol(a,.018+.47*t,.39-.44*t*t),.023,i%3)
            else:
                hoop(.41,.02,phase,.02,.982,.039)
                hoop(.29,-.04,-phase,.07,.83,.022,2)
                for i in range(count+3):
                    a=phase+tau*i/(count+3)
                    if g=='clock':crystal(pol(a,.325,0),pol(a,.474,0),.022,i%3)
                    elif g=='rune':sweep([pol(a,.42,0),pol(a+.14,.53,.06),pol(a+.33,.45,0)],.021,i%3)
                    elif g=='eclipse':bead(pol(a,.32,.04),.04,i%3)
                    elif g=='sun':crystal(pol(a,.37,0),pol(a,.6,.12),.055,i%3)
                    else:hoop(.5,.04,a,.054,.075,.023,i%3,6)
                if g=='clock':
                    for a in (phase,phase+2.21):sweep([(0,.06,0),pol(a,.31,.06)],.023,2)
                if g=='eclipse':bead((0,0,0),.23,3)
        elif g in ('blade','gear','drone','compass','cage'):
            hoop(.26,0,phase,0,.998,.036,1)
            for i in range(count+(4 if g=='gear' else 0)):
                a=phase+tau*i/(count+(4 if g=='gear' else 0))
                if g=='cage':path(lambda t:pol(a+.32*t,.08+.25*sin(pi*t),t-.5),.036,i%3)
                elif g=='drone':
                    sweep([pol(a,.1,0),pol(a,.39,-.15)],.042,1)
                    bead(pol(a,.39,-.15),.099,i%3,1.45,6)
                elif g=='blade':path(lambda t:pol(a+twist*.53*t,.19+.4*t,.1*sin(t*pi)),petal,i%3,12,5,.34)
                elif g=='gear':sweep([pol(a,.23,0),pol(a,.398,0)],.057,i%3,4)
                else:crystal(pol(a,.2,0),pol(a,.6,.16),.064,i%3)
        else:
            for i in range(count):
                a=phase+tau*i/count
                reach=rnd(.37,.73)
                if g=='frost':
                    crystal(pol(a,.10,0),pol(a,.51,reach*.55),.078,i%3)
                    for s in [-1,1]:crystal(pol(a,.28,.13),pol(a+.26*s,.38,.27),.035,2)
                elif g=='star':crystal(pol(a,.075,0),pol(a,reach,0),.077,i%3)
                else:crystal(pol(a,.29,-reach),pol(a+.26,.075 if g=='dart' else .25,reach*.69),.08,i%3)
        # A broken orbit carries an individual rune cadence and makes the trailing side legible.
        for j in range(3):
            hoop(.23+.027*j,-.33-.063*j,phase+j*twist,rnd(.02,.07),rnd(.14,.43),.014,2,9)
    v=np.array(verts)
    if job.get('hazard'):
        v*=np.array([.91+.08*width,.92+.07*length,.93+.065*width])
    else:
        v*=np.array([width,length,width])*.205
    return v.tolist(),faces,uv

