"""Procedural cuticle, mineral and photophore maps in a padded 3x3 atlas."""
from pathlib import Path
import sys,subprocess
import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter
root=Path(__file__).resolve().parents[3]
out=root/'Build/FluxFliers'
sys.path[:0]=[str(root),str(root/'ArcaneConduit/assets/ArcaneConstructs'),str(root/'Tools/unity2sf')]
from wisp_roster import wisp_names
from sf_textures import FORMATS
import sfpaths
dest=out/'Textures/FluxWisps'
dest.mkdir(exist_ok=True,parents=True)
palettes=['0a1016 243039 a1adae 72583e 369395 a1e8e4 42515a 141e26 d69745',
 '100f16 353947 9f9d98 a07a47 66bea8 d8e3cf 546674 202433 8a9ba1']
cmds=[]
for i,name in enumerate(wisp_names[6:]):
    pal=np.array([list(bytes.fromhex(x)) for x in palettes[i].split()],dtype='f')
    rng=np.random.default_rng(740+i)
    y,x=np.indices((1024,1024),dtype='f')
    tile=(x*3//1024+3*(y*3//1024)).astype(int)
    def noise(s):
        n=gaussian_filter(rng.standard_normal(x.shape,dtype='f'),s)
        return n/n.std()
    grain,med,cloud=noise(.65),noise(3),noise(13)
    u=x+.67*med+2.2*cloud
    v=y+2.3*cloud
    ridges=(.5+.5*np.cos(v*.43+1.9*np.sin(u*.061)))**4
    veins=np.exp(-np.abs(np.sin(u*.053+np.sin(v*.047)+cloud*.55))*10)
    light=(tile==4)|(tile==5)
    metal=(tile==3)|(tile==8)
    cuticle=(tile==1)|(tile==2)|(tile==6)
    hair=gaussian_filter(rng.standard_normal(x.shape,dtype='f'),(3.7,.52))
    hair=hair/hair.std()
    if i:
        texture=.58*hair+.27*med+.16*grain
        height=texture*.46*np.where(light,.05,1.)
        variation=21*texture+4*cloud+4*med
        # Continuous moon-grey bib, cheek marks and dark tear stripes.
        X=((x-512)/341.33)/.393
        Z=((512-y)/341.33)/.302
        def spot(cx,cz,sx,sz):return np.exp(-((abs(X)-cx)/sx)**2-((Z-cz)/sz)**2)
        # Tile 1 occupies the top middle of the atlas.
        Z-=1/.302
        variation+=((64*spot(.08,.565,.109,.21)+70*spot(.14,.821,.112,.071)-35*spot(.14,.9,.082,.042))*(tile==1))

    else:
        lines=np.sin(x*1.93+.17*med)
        height=.045*grain+.015*lines
        variation=2*grain+3*cloud+1.1*lines
    color=pal[tile]+variation[:,:,None]
    dy,dx=np.gradient(height)
    normal=np.dstack((-dx,dy,np.ones_like(dy)))
    normal/=np.linalg.norm(normal,axis=2,keepdims=True)
    rough=255*np.clip(.49+.27*i-.18*metal-(.31+.26*i)*light+.032*grain+.038*cloud,.11,.91)
    for tag,data in [('color',color),('rough',rough),('normal',(normal+1)*127.5)]:
        p=out/(name+'_'+name+'Surface_'+tag+'.png')
        a=np.clip(data,0,255).astype('uint8')
        Image.fromarray(a).save(p)
        if tag=='normal':
            p=out/'dx'/p.name;p.parent.mkdir(exist_ok=True)
            a[:,:,1]=255-a[:,:,1]
            Image.fromarray(a).save(p)
        fmt,srgb=FORMATS[tag]
        cmds.append([str(sfpaths.location('texconv')),'-nologo','-y','-nogpu','-dx10','-m','0','-o',str(dest),'-f',fmt]+(['-srgb','-bc','q'] if srgb else [])+[str(p)])
for cmd in cmds:subprocess.run(cmd,check=True,stdout=subprocess.DEVNULL)
