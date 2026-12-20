"""Generate transparent, eight-frame CRCC sprites in the game's original 64px cells."""
from pathlib import Path
from PIL import Image,ImageDraw
import math,random,json,re,hashlib,sys,colorsys
from math import sin,cos,pi,tau
D=Path(__file__).resolve().parent
E=Path(sys.argv[1])
root=D.parents[2]/'Build/FluxConstruct/Backport'
source=json.loads((D.parent/'ImportedSpellSources/UnityBases/clips.json').read_text())
spells=(E/'MagicPlus/Schools/SummoningSchool.cs').read_text(encoding='utf-8-sig')
ids={int(n):s for n,s in re.findall(r'Add(?:Summon|Pact|Bind)?\((6213\d\d),\s*"([^"]+)"',spells)}
assert set(ids)==set(range(621300,621357))
ids[621429]='blood_servant'
types={
'flame':('ff6334','fire infernal demon dragon detonate imp eruption'),
'frost':('8bdfff','frost ice weather'),
'roots':('7fe578','vine druid familiar wild primal pack alpha wolf wolves bear cat beast'),
'bolt':('fff287','lightning storm electro command combat attack'),
'fang':('fa375c','blood sacrifice chomp offering'),
'void':('b26bfd','shadow wraith ether banish dismiss dream horror release shroud spirit phantom spectre'),
'water':('44e0ef','river mend renew heal'),
'toxin':('a4ed44','acid poison pollution mutation swarm'),
'rock':('d99c60','geo stone terrain golem'),
'gear':('ffbd55','clockwork techno turret science ai chess slot'),
'web':('66edcf','bind web wrap guard ward shield anchor pact circle'),
'soul':('7fffe4','necromancy skeleton ancestral host hand'),
'music':('ff95dd','bard quest wisp'),
'cross':('f5b9ff','cross fusion fuse transmute element evolve convergence')}
def generate(key,label):
    seed=int(hashlib.sha256(key.encode()).hexdigest()[:10],16)
    rng=random.Random(seed)
    style=next((k for k,(col,words) in types.items() if any(w in label.lower() for w in words.split())),'sigil')
    color=types.get(style,('a58aff',''))[0]
    h,s,v=colorsys.rgb_to_hsv(*(i/255 for i in bytes.fromhex(color)))
    h+=rng.uniform(-.037,.037)
    def ink(offset=0,sat=1):
        return tuple(round(x*255) for x in colorsys.hsv_to_rgb((h+offset)%1,s*sat,1))
    base,light,accent=ink(),ink(0,.23),ink(.098)
    sides=3+seed%6
    offset=rng.random()*tau
    dr=-1 if seed%2 else 1
    particles=[(rng.random()*tau,rng.uniform(.57,1),rng.random()) for _ in range(15)]
    strip=Image.new('RGBA',(512,64))
    frames=set()
    for i in range(8):
        t=i/7
        pulse=sin(pi*(.081+.882*t))**.72
        a=offset+dr*t*2.39
        r=7+17*t
        im=Image.new('RGBA',(256,256))
        pen=ImageDraw.Draw(im)
        def point(angle,radius,cy=32,ratio=1):return 32+radius*cos(angle),cy+radius*sin(angle)*ratio
        def line(pts,c=base,w=1.4,f=1):
            pts=[(int(x*4),int(y*4)) for x,y in pts]
            pen.line(pts,c+(int(255*pulse*f),),width=max(1,round(4*w)),joint='curve')
        def orb(x,y,r,c=light,f=1):
            pen.ellipse(((x-r)*4,(y-r)*4,(x+r)*4,(y+r)*4),c+(int(255*f*pulse),))
        def arc(angle,radius,length=tau,cy=32,ratio=1,c=base,w=1.25):
            line([point(angle+length*j/36,radius,cy,ratio) for j in range(37)],c,w)
        if key.startswith('crcc_') or style in ('sigil','gear','web'):
            arc(a,r+3,tau,48,.3,accent,1.1)
            for j in range(sides):
                u=a+tau*j/sides
                line([point(u,r+1,48,.3),point(u,r+6,48,.3)],light,.94)
        if style in ('flame','toxin','soul','music'):
            for j in range(6):
                u=tau*j/6+offset
                x=32+cos(u)*17
                y=50-((t*.85+j*.153)%1)*37
                if style=='music':
                    orb(x,y,2.23,accent)
                    line([(x+1,y),(x+1,y-8),(x+5,y-6)],light)
                elif style=='toxin':
                    line([(x,y+3),(x,y-3)],base,4.2)
                    orb(x-1,y-2,.96)
                else:
                    tail=[(x+sin(u+t*8+k*.24)*3,y+9-k*.95) for k in range(16)]
                    line(tail,base,3.39)
                    line(tail[:9],light,1.22)
        elif style in ('gear','sigil','web','cross'):
            for k in range(2):
                pts=[point(a*(-1)**k+j*tau/sides,r-5*k) for j in range(sides+1)]
                line(pts,accent if k else base)
                for j,p in enumerate(pts[:-1]):
                    if style=='web':line([p,(32,32)],light,.72)
                    if style=='gear':line([p,point(a*(-1)**k+j*tau/sides,r+4-5*k)],light,2.7)
                    orb(*p,1.33)
            arc(a,4+pulse*3,c=light)
        elif style in ('frost','rock','fang'):
            for j in range(sides):
                u=a+j*tau/sides
                length=9+16*pulse
                x,y=point(u,r*.51)
                tip=point(u,length)
                line([(x,y),point(u+.36,r*.67),tip,point(u-.36,r*.67),(x,y)],base,1.74)
                line([(x,y),tip],light,.94)
                if style=='frost':
                    line([point(u+.23,length*.83),point(u,length*.64),point(u-.23,length*.83)],accent)
                if style=='fang':orb(*point(u,r*.32),2,accent)
        elif style=='roots':
            for j in range(5):
                x=32+(j-2)*7
                length=13+31*t
                pts=[(x+4*sin(u*.23+a+j),55-u) for u in range(int(length))]
                line(pts,base,1.92)
                for u in range(6,len(pts),9):
                    x0,y0=pts[u]
                    line([(x0,y0),(x0+(-1)**u*4,y0-4)],accent,2.88)
                orb(*pts[-1],1.5)
        elif style=='bolt':
            for j in range(4):
                pts=[point(a+j*pi/2+sin(i*3+u*5+j)*.276,2+u*3.24) for u in range(9)]
                line(pts,accent,3.1)
                line(pts,light,.94)
        else:
            for j in range(3):
                u=a+tau*j/3
                pts=[point(u+k*.127,4+(r-1)*k/29,32,.62 if style=='water' else 1) for k in range(30)]
                line(pts,base,2.63)
                line(pts[18:],light,1.18)
                orb(*pts[-1],1.92,accent)
        for u,m,q in particles:
            x,y=point(u+t*dr*.57,m*(9+19*t))
            orb(x,y,.54+q*.93,light if q>.41 else accent,.87)
        orb(32,32,2.9*pulse,light)
        frame=im.resize((64,64),Image.Resampling.BOX)
        l,top,right,bottom=frame.getbbox()
        assert l>0 and top>0 and right<64 and bottom<64,(key,i,frame.getbbox())
        frames.add(frame.tobytes())
        strip.paste(frame,(64*i,0))
    assert len(frames)==8
    p=root/'Overlay/Texture'/(key+'.png')
    p.parent.mkdir(exist_ok=True,parents=True)
    strip.save(p)
    copy=root/'Overlay/Assets/WorkshopFX/Sprites'/p.name
    copy.parent.mkdir(exist_ok=True,parents=True)
    copy.write_bytes(p.read_bytes())
    p.with_suffix('.alpha').write_text('RGBA')
    return dict(label=label,style=style,sha256=hashlib.sha256(p.read_bytes()).hexdigest())
manifest={k:generate(k,k) for k in source}
manifest.update({'crcc_'+str(k):generate('crcc_'+str(k),v) for k,v in ids.items()})
assert len(set(v['sha256'] for v in manifest.values()))==len(manifest)
(root/'effects.json').write_text(json.dumps(manifest,indent=2))
print(len(manifest),'independent strips')
