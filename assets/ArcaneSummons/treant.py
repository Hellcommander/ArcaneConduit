"""Create an articulated heartwood guardian on the shared construct skeleton."""
import sculpt as sc
from sculpt import D, np, Image, json, link, rock
name='FluxTreant'
refs=D/'references.json'
src=D.parent/'ImportedSpellSources/UnityBases/actors.json'
if src.exists():
    rows=json.loads(refs.read_text())
    rows.update({k:v for k,v in json.loads(src.read_text()).items() if k.startswith('golem-wood-objs-')})
    refs.write_text(json.dumps(rows,indent=2))
sc.start(name,'golem-wood')
sc.bones.update(sc.models['FluxStoneGolem']['bones'])
rng=np.random.default_rng(71)
atlas=sc.img.copy()
y,x=np.mgrid[:256,:256]
for i,col in enumerate('192625 472919 815033 b77b42 336446 9effc2 99bd52 56372a dec182'.split()):
    tile=atlas[i//3*256:i//3*256+256,i%3*256:i%3*256+256]
    phase=x*.48+2*np.sin(y*.047+i)+np.sin(.12*x+.028*y)
    tone=tile/tile.mean((0,1))
    if i in (1,2,3,7,8):
        tone*= (1+.12*np.sin(phase)-.34*np.maximum(0,np.cos(phase))**12)[:,:,None]
    tile[:]=tone*np.array(list(bytes.fromhex(col)))
Image.fromarray(atlas.clip(0,255).astype('uint8')).save(D/(name.replace('Flux','Arcane',1)+'Atlas.png'))
def limb(b,p,q,r,end,c=2):
    link(b,c,p,q,r,end,n=9)
def bud(b,p,r):
    for j in range(5):
        a=j*1.257
        rock(b,4 if j%2 else 6,np.array(p)+r*np.array([np.cos(a),np.sin(a),.3]),(r*.61,r*.51,r*1.17),a)
B='Spine'
H='Head'
rock('Pelvis',1,(0,.04,.99),(.36,.25,.22))
limb(B,(0,0,1),(0,0,1.74),.225,.395,1)
for a in np.arange(12)*np.pi/6:
    u,v=np.cos(a),np.sin(a)
    limb(B,(.26*u,.19*v,1.02),(.47*u,.31*v,1.71+.08*u),.057,.115,2 if v<0 else 7)
rock(B,0,(0,-.35,1.48),(.15,.07,.205))
rock(B,5,(0,-.406,1.48),(.074,.045,.142))
rock(H,1,(0,-.195,1.962),(.22,.205,.262))
for i in range(-2,3):
    limb(H,(i*.042,-.384,1.72+.05*abs(i)),(i*.064,-.355,1.974),.013,.048,3)
for s,suf in [(-1,'.R'),(1,'.L')]:
    a,f,h,t,k,o=[b+suf for b in ['Arm','Forearm','Hand','Thigh','Shin','Foot']]
    rock(H,5,(s*.088,-.393,2.005),(.061,.031,.024),-s*.37)
    limb(H,(0,-.383,2.043),(s*.227,-.298,2.152),.048,.066,3)
    limb(H,(s*.127,-.18,2.07),(s*.35,-.115,2.32),.102,.063)
    limb(H,(s*.32,-.115,2.28),(s*.54,-.14,2.39),.065,.023)
    limb(H,(s*.345,-.115,2.31),(s*.28,-.11,2.54),.051,.01,3)
    limb(H,(s*.45,-.13,2.34),(s*.49,-.06,2.51),.035,.011)
    bud(H,(s*.525,-.132,2.4),.051)
    limb(B,(s*.08,-.34,1.27),(s*.54,-.12,1.703),.055,.129,3)
    limb(a,(s*.55,0,1.68),(s*.78,-.14,1.18),.187,.112)
    rock(a,4,(s*.607,0,1.682),(.306,.28,.221))
    for j in range(3):
        limb(a,(s*.56,-.14+.14*j,1.59),(s*(.87-.043*j),-.22+.16*j,1.79+.057*j),.103,.032,7)
        bud(a,(s*(.75-.043*j),-.22+.16*j,1.77+.057*j),.085)
    rock(f,1,(s*.774,-.14,1.20),(.145,.148,.144))
    for u in np.arange(7)*2*np.pi/7:
        x=.12*np.cos(u)
        y=.105*np.sin(u)
        limb(f,(s*.77+x,-.14+y,1.21),(s*.81+1.24*x,-.39+y,.765),.046,.081,2 if x>0 else 3)
    rock(h,1,(s*.81,-.4,.716),(.185,.143,.146))
    for j in range(-2,3):
        q=(s*(.82+.084*j),-.52,.527+.03*abs(j))
        limb(h,(s*(.81+.06*j),-.42,.73),q,.057,.044)
        limb(h,q,(q[0]-.028*s,-.463,q[2]-.109),.045,.009,8)
    limb(t,(s*.226,.05,.975),(s*.325,-.108,.572),.168,.122,7)
    rock(k,4,(s*.333,-.132,.57),(.162,.185,.164))
    limb(k,(s*.33,-.1,.564),(s*.352,.035,.153),.123,.175)
    rock(o,1,(s*.35,.017,.133),(.186,.195,.116))
    for j in range(-2,3):
        limb(o,(s*.35+.047*j,.026,.158),(s*.35+.095*j,-.422+.062*abs(j),.042),.086,.04,3 if j%2 else 2)
(D/'tree.json').write_text(json.dumps({name:sc.models[name]},separators=(',',':')))
