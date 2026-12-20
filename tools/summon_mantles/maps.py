"""Procedural cuticle, mineral and photophore maps in a padded 3x3 atlas."""
from pathlib import Path
import sys,subprocess
import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter
root=Path(__file__).resolve().parents[3]
out=root/'Build/FluxMantles'
sys.path[:0]=[str(root),str(root/'ArcaneConduit/assets/ArcaneConstructs'),str(root/'Tools/unity2sf')]
from wisp_roster import wisp_names
from sf_textures import FORMATS
import sfpaths
dest=out/'Textures/FluxWisps'
dest.mkdir(exist_ok=True,parents=True)
palettes=[
'201418 462621 83341e 4f342c f59c42 fce29e c25325 2d2020 e6ad73',
'151b26 253648 405773 687480 74d9eb cceafa 4276a2 1a2533 91aabc',
'130f1a 252232 372d4a 484457 a578cf dbbef2 68548b 211a2f 786987',
'191e29 2a3944 437274 806b65 8bddd4 d1f2e7 74608c 263044 c69c69',
'121d1e 20362e 45594b 867256 77cfb8 b8e7c9 786a42 202b2b a19769',
'10181d 1c2a30 334451 97794c 79ced4 d5efee 527475 1a232d cab084']
cmds=[]
for i,name in enumerate(wisp_names[:6]):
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
    variation=3*grain+5*med+7*cloud+6*ridges
    color=pal[tile]+variation[:,:,None]
    color+=(veins*cuticle*(.15+.15*(tile==2)))[:,:,None]*pal[4]
    color+=metal[:,:,None]*(np.sin(u*.025+v*.081)*7)[:,:,None]*np.array([1,.5,-1])
    height=(.067*grain+.145*med+.26*ridges+.43*veins*cuticle)*np.where(light,.15,1)
    dy,dx=np.gradient(height)
    normal=np.dstack((-dx,dy,np.ones_like(dy)))
    normal/=np.linalg.norm(normal,axis=2,keepdims=True)
    rough=255*np.clip(.53-.21*metal-.35*light+.04*grain+.065*cloud,.11,.91)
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
