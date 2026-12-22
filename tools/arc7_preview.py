"""CPU contact sheet of the exported mesh in game axes."""
from pathlib import Path
import numpy as np
import trimesh as tm
from PIL import Image,ImageFilter,ImageChops

base=Path(__file__).resolve().parents[1]
scene=tm.load(base/'docs/ARC-7.glb',force='scene',process=False)
facets=[]
for m in scene.dump():
    if m.visual.kind=='texture':
        texture=m.visual.material.baseColorTexture.convert('RGB')
        uv=m.visual.uv[m.faces].mean(axis=1)
        body_uv=m.visual.uv[m.faces]
        body_start=sum(len(x[0]) for x in facets)
        rgb=tm.visual.color.uv_to_color(uv,texture)[:,:3]
    else:
        rgb=m.visual.face_colors[:,:3]
    facets.append((m.triangles,m.vertex_normals[m.faces].mean(1) if m.visual.kind=="texture" else m.face_normals,rgb))
tri,n,c=[np.concatenate(x) for x in zip(*facets)]
def unit(v): return v/np.linalg.norm(v)
def draw(camera,h):
    cam=unit(np.array(camera,float))
    right=unit(np.cross([0.,0.,1.],cam))
    up=np.cross(cam,right)
    p=tri@np.stack([right,-up,cam]).T
    light=unit(cam+.9*up-.45*right)
    diffuse=np.maximum(n@light,0)
    spec=np.maximum(n@unit(cam+light),0)**38
    bright=(c[:,2]>186)&(c[:,0]<150)&(c[:,1]>173)
    rgb=np.clip(c*(.52+.57*diffuse+.31*bright)[:,None]+(55*spec)[:,None],0,255).astype('uint8')
    size=np.array([3000,h])
    lo,hi=p[:,:,:2].min((0,1)),p[:,:,:2].max((0,1))
    xy=((p[:,:,:2]-(lo+hi)/2)*min((size-200)/(hi-lo))+size/2).astype(int)
    # Rasterize with a depth buffer so large panels cannot hide fasteners.
    w,h=size
    pixels=np.full((h*w,3),[24,30,40],dtype=np.uint8)
    mask=np.zeros(h*w,dtype=np.uint8)
    depth=np.full(h*w,-np.inf)
    tex=np.asarray(texture)
    bounds=xy.min(1)
    span=xy.max(1)-bounds+1
    areas=span.prod(1)
    for batch in np.unique(areas.cumsum()//350000):
        ids=np.where(areas.cumsum()//350000==batch)[0]
        i=np.repeat(ids,areas[ids])
        j=np.arange(len(i))-np.repeat(np.cumsum(areas[ids])-areas[ids],areas[ids])
        x,y=(bounds[i,0]+j%span[i,0],bounds[i,1]+j//span[i,0])
        a,b,d=xy[i].transpose(1,2,0)
        bx,by=b-a
        dx,dy=d-a
        X,Y=x-a[0],y-a[1]
        det=bx*dy-by*dx
        with np.errstate(divide='ignore',invalid='ignore'):
            u=(X*dy-Y*dx)/det
            v=(Y*bx-X*by)/det
            keep=(det!=0)&(u>=0)&(v>=0)&(u+v<=1.000001)
        pos=(y*w+x)[keep]
        i=i[keep]
        weight=np.stack([1-u[keep]-v[keep],u[keep],v[keep]],axis=1)
        z=(p[i,:,2]*weight).sum(1)
        np.maximum.at(depth,pos,z)
        front=z==depth[pos]
        pos,i,weight=pos[front],i[front],weight[front]
        pixels[pos]=rgb[i]
        mask[pos]=bright[i]*170
        pick=(i>=body_start)&(i<body_start+len(body_uv))
        uv=(body_uv[i[pick]-body_start]*weight[pick,:,None]).sum(1).clip(0,1)
        tx=(uv[:,0]*(tex.shape[1]-1)).astype(int)
        ty=((1-uv[:,1])*(tex.shape[0]-1)).astype(int)
        pixels[pos[pick]]=np.clip(tex[ty,tx]*(.63+.53*diffuse[i[pick],None]),0,255)
    im=Image.fromarray(pixels.reshape(h,w,3))
    mask=Image.fromarray(mask.reshape(h,w))
    return ImageChops.screen(im,Image.composite(Image.new('RGB',im.size,(0,158,245)),Image.new('RGB',im.size),mask.filter(ImageFilter.GaussianBlur(35))))
sheet=Image.new('RGB',(3000,3200))
sheet.paste(draw([1,-.24,.22],2000))
sheet.paste(draw([.19,0,1],1200),(0,2000))
sheet.resize((1500,1600),Image.Resampling.LANCZOS).save(base/'docs/ARC-7 model.png')
