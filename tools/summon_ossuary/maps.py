"""Procedural cuticle, mineral and photophore maps in a padded 3x3 atlas."""
from pathlib import Path
import sys,subprocess
import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter
root=Path(__file__).resolve().parents[3]
out=root/'Build/FluxOssuary'
sys.path[:0]=[str(root),str(root/'ArcaneConduit/assets/ArcaneConstructs'),str(root/'Tools/unity2sf')]
wisp_names=['FluxSkeletonWarrior','FluxCrystalSkeleton']
from sf_textures import FORMATS
import sfpaths
dest=out/'Textures/FluxGolemBake'
dest.mkdir(exist_ok=True,parents=True)
palettes=['160f0e 9f876a c7b598 977447 642627 f0a255 82715c 3d3937 cbae7d',
 '100f1e 645f7e 9b96ad 635276 425887 62d9e4 67677c 2d2e46 a1d6dd']
cmds=[]
for i,name in enumerate(wisp_names):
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
    pores=np.maximum(grain-1.1,0)
    fissures=np.exp(-np.abs(np.sin(u*.026+v*.007+cloud*.7+med*.12))*21)
    stone=(tile==1)|(tile==2)|(tile==6)
    weave=np.cos(v*1.8)*np.cos(u*2.15)
    variation=6*grain+6*med+11*cloud-stone*(21*pores+38*fissures)
    variation+=(tile==4)*weave*12
    color=pal[tile]+variation[:,:,None]
    if i:color+=((tile==5)*(22*cloud+39*veins))[:,:,None]
    height=.056*grain+.085*med-stone*(.155*pores+.32*fissures)+.12*weave*(tile==4)
    dy,dx=np.gradient(height)
    normal=np.dstack((-dx,dy,np.ones_like(dy)))
    normal/=np.linalg.norm(normal,axis=2,keepdims=True)
    rough=255*np.clip(.69-.13*i-.29*metal-.32*(tile==5)+.032*grain+.038*cloud,.11,.91)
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
