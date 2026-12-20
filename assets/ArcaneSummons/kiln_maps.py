"""Fired clay and oxidised steel maps in a padded 3x3 atlas."""
from pathlib import Path
import sys,subprocess
import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter
root=Path(__file__).resolve().parents[3]
out=root/'Build/FluxMotion'
sys.path[:0]=[str(root),str(root/'ArcaneConduit/assets/ArcaneConstructs'),str(root/'Tools/unity2sf')]
wisp_names=['FluxClayGolem','FluxIronGolem']
from sf_textures import FORMATS
import sfpaths
dest=out/'Textures/FluxGolemBake'
dest.mkdir(exist_ok=True,parents=True)
palettes=['231e22 542f25 285855 183b3e 996539 76cec2 77442e 382927 b97e51','101419 39444c 92704c 734e31 9ca4a3 ffad52 3e4954 202229 b38d59']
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
    if not i:
        # Firing clouds, burnished ridges, crackled slip and pitted inclusions.
        from scipy.spatial import cKDTree
        tree=cKDTree(rng.uniform(0,2048,(2700,2)))
        cracks=np.empty_like(x)
        for lo in range(0,2048,128):
            sl=slice(lo,lo+128)
            pt=np.stack([x[sl]+3*mid[sl]+.6*dust[sl],y[sl]+4*cloud[sl]+.48*dust[sl]],-1)
            d,_=tree.query(pt,k=2,workers=8)
            cracks[sl]=np.exp(-abs(d[:,:,1]-d[:,:,0])*1.15)
        ridge=np.sin(y*.72+cloud*1.7+.31*mid)
        pores=np.maximum(0,grain+.4*dust-1.41)
        glaze=(tile==2)|(tile==3)|(tile==5)
        value=13*cloud+8*mid+6*dust+5*grain+3*ridge-42*cracks-24*pores
        color=pal[tile]+value[:,:,None]+np.maximum(0,cloud-.37)[:,:,None]*[7,-3,-6]
        height=.16*mid+.09*dust+.05*grain+.07*ridge-.53*cracks-.17*pores
        rough=255*np.clip(.71-.40*glaze+.07*cloud+.036*grain+.13*cracks,.16,.96)
    else:
        streaks=np.array(Image.fromarray(rng.standard_normal((2048,72),dtype='f')).resize((2048,2048),Image.Resampling.BICUBIC))
        rust=np.clip((.75*cloud+.43*mid+.28*dust+.13*grain-1.03)*1.9,0,1)
        scratches=np.maximum(0,streaks-1.81)
        value=6*cloud+5*mid+4*grain+5*streaks+3*dust+29*scratches
        color=(pal[tile]+value[:,:,None])*(1-rust[:,:,None])+rust[:,:,None]*[85,48,29]
        height=.055*streaks+.044*grain+.054*dust+.16*rust-.19*scratches
        rough=255*np.clip(.38+.07*cloud+.04*grain+.37*rust+.19*(tile==7)-.17*scratches,.13,.94)
    dy,dx=np.gradient(height)
    normal=np.dstack((-dx,dy,np.ones_like(dy)))
    normal/=np.linalg.norm(normal,axis=2,keepdims=True)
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
