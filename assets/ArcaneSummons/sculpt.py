"""Metre scale, forward -Y. Each piece has one rigid bone and a palette tile."""
import numpy as np, trimesh as tm, json, math
from pathlib import Path
from PIL import Image
D=Path(__file__).resolve().parent
rng=np.random.default_rng(162)
models={}
def start(name,ref):
    global bones,parts
    bones={};parts=[]
    source=D.parent/'ImportedSpellSources/UnityBases/actors.json'
    rows=json.loads((source if source.exists() else D/'references.json').read_text())
    ref=next(k for k in rows if k.startswith(ref+'-objs-'))
    models[name]=dict(bones=bones,parts=parts,reference=ref,clips=rows[ref]['clips'])
def joint(name,p,parent='Root'):
    bones[name]=[p,parent]
def put(mesh,b,c):
    parts.append([b,c,mesh.vertices.round(6).tolist(),mesh.faces.tolist()])
def oval(b,c,p,r,rough=0,tilt=0):
    m=tm.creation.icosphere(subdivisions=1 if rough else 3)
    if rough:
        m.vertices*=rng.uniform(1-rough,1+rough,(len(m.vertices),1))
        m=m.convex_hull
    m.vertices*=r
    m.apply_transform(tm.transformations.rotation_matrix(tilt,(0,1,0)))
    put(m.apply_translation(p),b,c)
def link(b,c,p,q,r,end=None,n=24):
    h=np.linalg.norm(np.subtract(p,q))
    t=r if end is None else end
    k=min(h*.2,r*.13,t*.13)
    m=tm.creation.revolve([(0,0),(r-k,0),(r,k),(t,h-k),(t-k,h),(0,h)],sections=n)
    m.apply_transform(tm.geometry.align_vectors([0,0,1],np.subtract(q,p)))
    put(m.apply_translation(p),b,c)
def band(b,c,p,r,t):
    put(tm.creation.torus(major_radius=r,minor_radius=t,major_sections=40,minor_sections=8).apply_translation(p),b,c)
def rock(b,c,p,r,tilt=0):
    oval(b,c,p,r,.16,tilt)
start('FluxTurret','turret')
joint('Root',(0,0,0),None)
joint('Crown',(0,0,.35))
joint('Lens',(0,-.13,.59),'Crown')
link('Root',0,(0,0,.055),(0,0,.245),.32,.255,12)
for z,r,c in [(.08,.31,1),(.22,.26,2),(.31,.195,3),(.36,.207,2)]:
    band('Root',c,(0,0,z),r,.022)
link('Root',0,(0,0,.22),(0,0,.38),.19)
for side in [-1,1]:
    b='Runner'+str(side)
    x=.288*side
    joint(b,(x,0,.14))
    for y in [-.23,0,.23]:
        link(b,0,(x-.088,y,.115),(x+.088,y,.115),.107)
        link(b,2,(x+.088*side,y,.115),(x+.107*side,y,.115),.078,.069,12)
        link(b,3,(x+.107*side,y,.115),(x+.116*side,y,.115),.034,n=8)
    for z in [.024,.202]:
        for y in np.linspace(-.24,.24,10):
            link(b,1,(x-.1,y,z),(x+.1,y,z),.024,n=8)
    oval(b,4,(x,0,.23),(.114,.341,.089))
    for y in [-.18,0,.18]:
        link(b,3,(x-.09,y,.253),(x+.09,y,.253),.025)
    link('Crown',1,(0,0,.4),(side*.24,0,.56),.105,.09)
    link('Crown',2,(side*.21,0,.56),(side*.275,0,.56),.127,.11)
    link('Crown',3,(side*.275,0,.56),(side*.288,0,.56),.058,n=8)
    for i in range(4):
        y=.08+i*.04
        link('Crown',3,(side*.17,y,.48),(side*.17,y,.674-i*.018),.014)
oval('Crown',1,(0,.036,.575),(.25,.284,.241))
oval('Crown',4,(0,.055,.66),(.253,.265,.182))
for x in [-.125,0,.125]:
    oval('Crown',2,(x,.04,.78-(x!=0)*.025),(.025,.19,.066))
for y,r,c,h in [(-.11,.19,0,.18),(-.25,.161,2,.05),(-.30,.141,1,.078),(-.37,.154,3,.038),(-.405,.124,0,.03)]:
    link('Lens',c,(0,y,.59),(0,y-h,.59),r)
oval('Lens',5,(0,-.435,.59),(.093,.041,.093))
for a in np.arange(8)*np.pi/4:
    x,z=.131*np.cos(a),.59+.131*np.sin(a)
    link('Lens',2,(x,-.402,z),(x,-.42,z),.011,n=6)
start('FluxStoneGolem','golem-stone')
joint('Root',(0,0,0),None)
joint('Pelvis',(0,.04,.96))
joint('Spine',(0,0,1.09),'Pelvis')
joint('Head',(0,-.19,1.77),'Spine')
rock('Pelvis',6,(0,.06,1),(.415,.30,.255))
rock('Spine',7,(0,.015,1.325),(.38,.305,.46))
rock('Spine',6,(0,-.04,1.61),(.595,.34,.319))
for j in range(3):
    rock('Spine',8,(0,-.257,1.15+j*.136),(.21+j*.035,.09,.097))
rock('Head',6,(0,-.235,1.946),(.25,.241,.285))
rock('Head',7,(0,-.413,1.902),(.192,.096,.141))
rock('Head',8,(0,-.407,1.799),(.145,.103,.077))
rock('Spine',3,(0,-.398,1.56),(.128,.061,.15))
rock('Spine',5,(0,-.448,1.56),(.079,.042,.105))
for s,suffix in [(-1,'.R'),(1,'.L')]:
    thigh,shin,foot,arm,fore,hand=[k+suffix for k in ('Thigh','Shin','Foot','Arm','Forearm','Hand')]
    joint(thigh,(s*.235,.046,.973),'Pelvis')
    joint(shin,(s*.325,-.108,.572),thigh)
    joint(foot,(s*.352,.038,.18),shin)
    joint(arm,(s*.548,-.035,1.645),'Spine')
    joint(fore,(s*.774,-.136,1.20),arm)
    joint(hand,(s*.803,-.39,.782),fore)
    rock(thigh,6,(s*.292,-.024,.784),(.206,.221,.322),-s*.19)
    rock(shin,7,(s*.331,-.126,.572),(.19,.2,.19))
    rock(shin,6,(s*.352,.01,.369),(.173,.208,.257))
    rock(shin,8,(s*.338,-.198,.556),(.151,.129,.152))
    rock(foot,7,(s*.352,-.098,.131),(.209,.315,.14))
    for j in [-1,0,1]:
        rock(foot,6,(s*.352+j*.116,-.312+.024*abs(j),.092),(.079,.143,.084))
    rock(arm,7,(s*.59,0,1.654),(.316,.333,.324))
    rock(arm,8,(s*.647,-.075,1.79),(.267,.28,.223),s*.37)
    rock(arm,6,(s*.71,-.078,1.412),(.195,.224,.295),-s*.34)
    rock(fore,7,(s*.774,-.136,1.20),(.184,.181,.18))
    rock(fore,6,(s*.811,-.259,.995),(.231,.236,.309))
    rock(fore,8,(s*.949,-.32,1.038),(.13,.194,.235))
    rock(hand,7,(s*.812,-.405,.697),(.217,.20,.216))
    for j in range(4):
        rock(hand,6,(s*(.68+j*.087),-.54,.619+.02*abs(j-1)),(.058,.105,.133))
    rock(hand,8,(s*.646,-.475,.741),(.088,.12,.102))
    rock('Head',5,(s*.082,-.507,1.94),(.053,.025,.022),-s*.21)
    rock('Head',8,(s*.103,-.46,1.999),(.134,.105,.063),-s*.21)
    rock('Spine',8,(s*.265,-.286,1.612),(.237,.147,.159),-s*.25)
    for j in range(4):
        rock('Spine',6,(s*(.16+.099*j),.15,1.77),(.124,.16,.27-.024*j),s*.39)
for b,c,v,f in parts:
    if b.startswith('Foot'):
        for pt in v: pt[2]=max(0.,pt[2])
(D/'geometry.json').write_text(json.dumps(models,separators=(',',':')))
# Shared UV tiles with irregular veins, mineral grains and tarnished metal.
palette=['20232a','3c4144','827354','c39c60','646344','ffd371','867f71','494744','b7afa1']
img=np.zeros((768,768,3))
for i,col in enumerate(palette):
    rgb=np.array(list(bytes.fromhex(col)))
    noise=np.zeros((256,256))
    for n,a in [(7,1),(23,.43),(90,.24),(256,.24)]:
        noise+=np.array(Image.fromarray(rng.normal(size=(n,n)).astype('f')).resize((256,256),Image.Resampling.BICUBIC))*a
    value=1+noise*(.155 if i>5 else .058)
    if i>5:value-=.24*np.exp(-100*(noise-.38)**2)
    img[i//3*256:i//3*256+256,i%3*256:i%3*256+256]=value[:,:,None]*rgb
Image.fromarray(img.clip(0,255).astype('uint8')).save(D/'Minerals.png')
