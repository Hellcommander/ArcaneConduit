"""Procedural cuticle, mineral and photophore maps in a padded 3x3 atlas."""
from pathlib import Path
import sys,subprocess
import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter
root=Path(__file__).resolve().parents[3]
out=root/'Build/FluxMotion'
sys.path[:0]=[str(root),str(root/'ArcaneConduit/assets/ArcaneConstructs'),str(root/'Tools/unity2sf')]
wisp_names=['FluxStoneGolem']
from sf_textures import FORMATS
import sfpaths
dest=out/'Textures/FluxGolemBake'
dest.mkdir(exist_ok=True,parents=True)
palettes=['353339 72685a 495155 805438 514b44 d98839 595858 333538 776f62']
cmds=[]
for i,name in enumerate(wisp_names):
    pal=np.array([list(bytes.fromhex(x)) for x in palettes[i].split()],dtype='f')
    rng=np.random.default_rng(1592)
    y,x=np.indices((2048,2048),dtype='f')
    tile=(y*3//2048*3+x*3//2048).astype(int)
    def noise(n):
        a=np.array(Image.fromarray(rng.standard_normal((n,n),dtype='f')).resize((2048,2048),Image.Resampling.BICUBIC))
        return a/a.std()
    cloud,mid,dust,grain=noise(26),noise(95),noise(540),noise(2048)
    foliation=.026*x+.085*y+1.5*cloud+.25*mid+.06*dust
    beds=np.sin(foliation)+.33*np.sin(3.2*foliation+.4*mid)
    vein=np.exp(-12*np.abs(np.sin(.021*x-.013*y+cloud+.19*mid+.031*dust)))
    fault=np.exp(-19*np.abs(np.sin(.014*x+.012*y+.69*cloud+.08*mid+.018*dust)))
    pores=np.maximum(0,dust+.53*grain-1.34)
    iron=np.clip(mid*.48+cloud*.4-.27,0,1)
    value=10*cloud+7*mid+6*dust+5*grain+5*beds+29*vein-45*fault-32*pores
    color=pal[tile]+value[:,:,None]+iron[:,:,None]*[22,3,-10]
    height=.33*mid+.12*dust+.068*grain+.23*beds+.12*vein-.69*fault-.22*pores
    dy,dx=np.gradient(height)
    normal=np.dstack((-dx,dy,np.ones_like(dy)))
    normal/=np.linalg.norm(normal,axis=2,keepdims=True)
    rough=255*np.clip(.76+.044*grain+.06*cloud-.16*vein-.35*(tile==5),.21,.98)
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
