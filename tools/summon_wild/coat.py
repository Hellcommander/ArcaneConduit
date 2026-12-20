"""Generate directional, mipped coat and scale materials in model space."""
import sys,subprocess
from pathlib import Path
import numpy as np
from scipy.ndimage import gaussian_filter as blur,map_coordinates
from PIL import Image
root=Path(__file__).resolve().parents[3]
sys.path[:0]=[str(root),str(root/'Tools/unity2sf')]
import sfpaths
from sf_textures import FORMATS
out=root/'Build/FluxWild'
dest=out/'Textures/FluxWisps'
dest.mkdir(parents=True,exist_ok=True)
def sat(v):return v.clip(0,1)
def smooth(v):
    u=sat(v)
    return u*u*(3-2*u)
def coat(i,name):
    rng=np.random.default_rng(341+i)
    size=2048
    rows=1440
    V,U=np.indices((rows,size),dtype=np.float32)
    y=U/240-3.65
    h=4.92-V/280
    def grain(s):
        a=blur(rng.standard_normal(y.shape,dtype='f'),s)
        return a/a.std()
    broad,medium,fine=grain(27),grain(6),grain(1.1)
    def spot(x,z,s,t):return np.exp(-((y-x)/s)**2-((h-z)/t)**2)
    def mix(a,b,f):return np.asarray(a,dtype='f')+(np.asarray(b,dtype='f')-a)*sat(f)[:,:,None]
    if i!=2:
        # Grow strands from the face over the back, and down each leg.
        angle=.24+.25*np.sin(y*3+h*2)+.11*broad+1.21*smooth((1.96-h)/1.2)*smooth((y+1.5)*3)+.68*spot(2.52,2.46,.8,.84)
        dy=np.cos(angle);dz=-np.sin(angle)
        def comb(width,length):
            a=grain(width)
            result=0
            for t in np.linspace(-length,length,15,dtype='f'):
                result+=map_coordinates(a,(V+t*dz,U+t*dy),order=1,mode='reflect')
            return result/result.std()
        fur=comb(.42,7)
        tufts=comb(1.6,18)
        grizzle=.04*broad+.025*medium+.055*tufts+.052*fur
        if i==0:
            flank=smooth((h-1.27-.15*np.cos(2*y)+grizzle)/1.28)
            base=mix([183,174,153],[66,71,77],flank)
            base=mix(base,[37,41,46],.79*spot(.05,2.46,1.87,.38)+grizzle)
            base=mix(base,[203,193,173],.94*spot(2.61,2.22,.52,.59)+.86*spot(3.56,2.69,.54,.23)+.68*spot(2.78,2.91,.36,.27))
            base=mix(base,[47,44,39],.92*spot(3.19,2.984,.258,.116)+.65*spot(3.04,3.22,.209,.25))
            base=mix(base,[141,118,91],.43*spot(1.03,1.64,1.22,.42)+.32*spot(-.51,.76,.72,.59))
        else:
            base=mix([47,34,28],[125,93,63],smooth((h-.87)/2.47+grizzle))
            base=mix(base,[182,151,114],.56*spot(1.48,2.93,1.02,.55)+.85*spot(3.57,2.22,.37,.28)+.25*grizzle)
            base=mix(base,[29,20,17],.97*spot(3.21,2.416,.32,.168)+.51*spot(2.34,1.76,.47,.68))
        color=base+(6*broad+4*medium+10*tufts+17*fur+10*np.maximum(fur-1,0))[:,:,None]
        height=.32*fur+.52*tufts+.21*medium
        rough=.79+.041*tufts+.04*fur
    else:
        # Warped cellular scutes with a narrow interlocking outer rim.
        from scipy.spatial import cKDTree
        X=U/13+.23*broad+.07*medium
        Y=V/9+.18*broad+.06*medium
        a,b=np.mgrid[-5:165,-5:166]
        pts=np.column_stack([(a+.5*(b%2)).ravel(),b.ravel()])+rng.uniform(-.25,.25,(a.size,2))
        dist,ids=cKDTree(pts).query(np.dstack([X,Y]),k=2,workers=3)
        border=(dist[:,:,1]-dist[:,:,0]).astype('f')
        scute=smooth(border*4.5)
        tint=rng.standard_normal(a.size,dtype='f')[ids[:,:,0]]
        base=mix([143,96,61],[49,54,59],smooth((h-1.01-.18*y+.054*broad)/.93))
        base=mix(base,[117,70,46],.66*spot(2.3,2.18,.81,.96)+.31*spot(-.7,1.8,1.13,.36))
        color=base+(6*broad+5*medium+7*tint+4*fine+25*(scute-.7))[:,:,None]
        height=1.05*scute+.42*border+.061*fine
        rough=.57+.13*(1-scute)+.044*tint
    rgb=np.zeros((size,size,3),dtype='f');rgb[:rows]=color
    relief=np.zeros((size,size),dtype='f');relief[:rows]=height
    gloss=np.zeros_like(relief);gloss[:rows]=rough
    palettes=[[24,21,20],[79,70,63],[127,109,86],[58,48,42],[142,91,33] if i<2 else [208,83,26],[174,177,158],[174,152,118],[68,64,56],[91,83,76]]
    for j,pal in enumerate(palettes):
        x0=j%3*682;z0=rows+j//3*202
        r=np.s_[z0:z0+202,x0:x0+682]
        noise=rng.standard_normal((202,682),dtype='f')
        detail=blur(noise,(.55,3.1) if j in (6,7) else .68)
        rgb[r]=np.array(pal)+(detail*25+blur(noise,4)*72)[:,:,None]
        relief[r]=detail*(.01 if j in (4,5) else .26)
        gloss[r]=[.39,.76,.72,.74,.21,.19,.51,.64,.65][j]+.065*detail
    dz,dy=np.gradient(relief)
    normal=np.dstack((-dy,dz,np.ones_like(dy)))
    normal/=np.linalg.norm(normal,axis=2,keepdims=True)
    for tag,ar in [('color',rgb),('rough',gloss*255),('normal',(normal+1)*127.5)]:
        path=out/(name+'_'+name+'Surface_'+tag+'.png')
        Image.fromarray(np.clip(ar,0,255).astype(np.uint8)).save(path)
        fmt,srgb=FORMATS[tag]
        if tag=='normal':
            ar=ar.copy();ar[:,:,1]=255-ar[:,:,1]
            path=out/'dx'/path.name;path.parent.mkdir(exist_ok=True)
            Image.fromarray(ar.astype(np.uint8)).save(path)
        commands.append([str(sfpaths.location('texconv')),'-y','-nologo','-nogpu','-f',fmt,'-dx10','-m','0','-o',str(dest)]+(['-srgb'] if srgb else [])+(["-bc","q"] if srgb else [])+[str(path)])
commands=[]
for i,name in enumerate(['FluxSilverWolf','FluxGrizzlyBear','FluxEmberDrake']):coat(i,name)

for cmd in commands:subprocess.run(cmd,check=True)
