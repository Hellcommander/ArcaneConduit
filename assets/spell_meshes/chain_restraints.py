"""Build wearable restraint visuals from the fitted TRELLIS link and its installed material."""
import math
import build_native as b
import mesh_edit, build_spellart

tm, np = b.tm, b.np
source = b.P / 'chain_link/chain_link.glb'
out = b.G / 'Build/ChainGrid'
b.stage = out / 'Data'
link = mesh_edit.load(source)
link.update_faces(link.nondegenerate_faces() & link.unique_faces())
link.remove_unreferenced_vertices()
assert np.isfinite(link.vertices).all() and link.visual.uv is not None
b.P = out

def strand(points):
    pieces = []
    for i, pos in enumerate(points):
        axis = points[min(i+1,len(points)-1)] - points[max(0,i-1)]
        if abs(axis[1]) < 1e-6 and abs(axis[0])+abs(axis[2]) > 0:
            axis = np.array([-pos[2],0,pos[0]])
        orient = tm.geometry.align_vectors([0,1,0],axis)
        roll = tm.transformations.rotation_matrix(i%2*math.pi/2,[0,1,0])
        piece = link.copy()
        piece.apply_transform(orient @ roll)
        piece.apply_translation(pos)
        pieces.append(piece)
    mesh = tm.Trimesh(vertices=np.vstack([p.vertices for p in pieces]),
        faces=np.vstack([p.faces+i*len(link.vertices) for i,p in enumerate(pieces)]),
        visual=tm.visual.TextureVisuals(uv=np.tile(link.visual.uv,(len(points),1)),material=link.visual.material),process=False)
    return mesh

def build(name,n,levels):
    folder=out/name
    folder.mkdir(exist_ok=True)
    scene=tm.Scene()
    angles=np.arange(n)*2*math.pi/n
    radius=.094/(2*math.sin(math.pi/n))
    for i,h in enumerate(levels):
        points=np.column_stack((radius*np.cos(angles),np.full(n,h),radius*np.sin(angles)))
        scene.add_geometry(strand(points),node_name='Hoop'+str(i))
    if name.endswith('gaol'):
        for i,a in enumerate(angles[::n//4]):
            points=np.array([[radius*math.cos(a),.094*j,radius*math.sin(a)] for j in range(-7,8)])
            scene.add_geometry(strand(points),node_name='Bar'+str(i))
    path=folder/(name+'.glb')
    scene.export(str(path))
    print(name,mesh_edit.info(path)['tris'],flush=True)
    mesh_edit.preview(path,folder/'preview.png',256)
    # Reuse the fitted link's UVs, texture maps and material ID.
    raw,_=b.model(name,'fx_chain_link')
    (b.stage/'Meshes/ArcaneConduit/fx_chain_link.nif').replace(b.stage/'Meshes/ArcaneConduit'/(name+'.nif'))

if __name__=='__main__':
    build('fx_chain_cuff',24,[0])
    build('fx_chain_bind',26,[-.188,0,.188])
    build('fx_chain_gaol',32,[-.752,0,.752])
    build_spellart.build(b.stage/build_spellart.plugin,b.stage/'Meshes')

