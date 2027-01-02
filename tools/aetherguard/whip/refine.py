"""Denoise the two usable TRELLIS.2 drafts while preserving texture seams."""
import sys
from pathlib import Path
import numpy as np
import trimesh as tm
import scipy.sparse as sp
from scipy.spatial import cKDTree
from sections import root

def refine(name):
    src=tm.load(root/(name+'-clean.glb'),force='mesh',process=False)
    if name=='long':
        src.apply_transform(tm.transformations.rotation_matrix(-np.pi/2,[0,1,0]))
    weld=src.copy()
    weld.merge_vertices(merge_tex=True,merge_norm=True)
    distances,remap=cKDTree(weld.vertices).query(src.vertices)
    assert distances.max()<1e-6
    # Filter light specks separately from the disconnected crystal and halos.
    _,labels=sp.csgraph.connected_components(weld.edges_sparse,directed=False)
    ids=labels[weld.faces[:,0]]
    keep=np.bincount(ids)[ids]>=150
    before=len(src.faces)
    # Taubin passes on the welded surface. Protect creases and open boundaries,
    # including the thin cutting edge. Copy displacements back across UV splits.
    op=tm.smoothing.laplacian_calculation(weld)
    v=weld.vertices.copy()
    weights=np.ones((len(v),1))
    weights[weld.face_adjacency_edges[weld.face_adjacency_angles>1.05].ravel()]=.22
    weights[weld.edges_unique[np.bincount(weld.edges_unique_inverse.ravel())!=2].ravel()]=0
    for amount in [.48,-.5]*4:
        v+=amount*weights*(op@v-v)
    assert np.isfinite(v).all()
    src.vertices=v[remap]
    src.update_faces(keep & src.nondegenerate_faces(height=1e-7))
    src.remove_unreferenced_vertices()
    if not src.is_winding_consistent: tm.repair.fix_winding(src)
    dest=root/(name+'-refined.glb')
    src.export(dest)
    read=tm.load(dest,force='mesh')
    assert read.visual.kind=='texture' and len(read.faces)==len(src.faces)
    assert min(read.extents)>.06 and np.isfinite(read.vertices).all()
    print(name,before,len(src.faces),read.extents)
    if '--inspect' in sys.argv:
        sys.path.insert(0,'D:/games/Ai assisted toolkit/Tools/Shared')
        import mesh_edit
        mesh_edit.preview(read,root/(name+'-refined.png'),size=360)

if __name__=='__main__':
    for name in ('long','blade'): refine(name)
