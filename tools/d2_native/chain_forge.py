"""Starfield fittings for Arendeth's Chain Magic LOD0 meshes. Coordinates in mm."""
import numpy as np

X, Y, Z = np.eye(3)


def components(source):
    # Coincident indices identify UV seams only for connectivity. Do not
    # weld the actual vertices, UVs, split normals or tangent handedness.
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    p, f = source[0], source[4]
    _, inv = np.unique(p.round(6), axis=0, return_inverse=True)
    a, b, c = inv.ravel()[f].T
    graph = coo_matrix((np.ones(2*len(a)), (np.r_[a,b], np.r_[b,c])),
                       shape=(inv.size,inv.size))
    labels = connected_components(graph, directed=False)[1][inv.ravel()][f[:,0]]
    return [f[labels==label] for label in dict.fromkeys(labels)]


# Piece indices in the original Granny streams. Core, ring, outer plate,
# then named fittings. Each trailing range is a contiguous run of links.
LAYOUT = {
    'anchor': ([0,5,10],[4],[1,2,3],{'Flukes':[6,7,8,9]},11,21,2),
    'cage': ([14],[15],[16],{f'Rail_{i:02}':[2*i,2*i+1] for i in range(7)},17,17,1),
    'coil': ([46,47],[48],[49,50],{},0,46,6),
    'cuffs': ([0],[3],[1,2],{'Far_Lock':[4,5]},6,14,2),
    'whirlarc': ([9],[17],range(10,17),{'Far_Spikes':range(18,25)},0,9,3),
    'lash': ([0],[11],range(1,11),{},12,19,2),
    'hook': ([0,2],[1],[9],{'Barbs':range(3,9)},10,17,2),
    'pin': ([0],[2],[1],{},3,6,1),
    'shackle': ([0],[9],[1,2],{'Stake':[7,8]},3,7,2),
    'shards': ([0],[1],[2],{f'Splinter_{i-3:02}':[i] for i in range(3,9)},9,9,1),
    'sickle': ([0],[1],[3],{'Blade':[2]},4,11,2),
}
LAYOUT['ghostlash'] = LAYOUT['lash']
LAYOUT['ghostarc'] = LAYOUT['whirlarc']


def segment(name, pieces):
    core, ring, shell, fittings, first, stop, step = LAYOUT[name]
    layout = dict(Core=core, Swell_Ring=ring, Shell_00=shell, **fittings)
    # Real joints need one independent FLP record per source link.
    step = 1
    for i in range(first, stop, step):
        layout[f'Links_{i-first:02}'] = range(i,min(stop,i+step))
    if sorted(i for ids in layout.values() for i in ids) != list(range(len(pieces))):
        raise ValueError(f'{name}: original piece layout changed')
    return [(node,np.vstack([pieces[i] for i in ids])) for node,ids in layout.items()]


def tune(record):
    node = record['node']
    if node.startswith('Links_'):
        hp = 17 - int(node[6:])*.23
    elif node.startswith('Rail_'):
        hp = 12 + int(node[5:])%3
    elif node.startswith('Splinter_'):
        hp = 4 + int(node[9:])
    else:
        hp = {'Core':24, 'Blade':20, 'Stake':19, 'Swell_Ring':18,
              'Shell_00':9,'Internal_Iron':12}.get(node,8)
    record.update(hp=round(hp,2),impulse=round(1.25+12/hp,2))
    if node not in ('Core','Internal_Iron'):
        record.update(crack=.46)
    # With swell enabled by the player, limit drift of off-axis links.
    if 'swell' in record:
        record['swell'] = .035 if node=='Swell_Ring' else .015


def inner_core(arrays, faces):
    # A smaller forged copy of the structural core, in the same socket.
    v, uv, n, t = [a[np.unique(faces)] for a in arrays[:4]]
    center = (v.max(0)+v.min(0))*.5
    return center+(v-center)*.86, uv, n, t, np.searchsorted(np.unique(faces),faces)


def detail(name, source):
    pieces = components(source)
    sections = segment(name, pieces)
    if name == 'sickle':
        # Sweep the blade wider and give its spine thickness, fixed at the tang.
        sel = np.unique(pieces[2])
        v, uv, n, t, f = (a.copy() for a in source)
        base = np.array([-.053,-.253,0])
        scale = np.array([1.27,1.0,1.58])
        v[sel] = (v[sel]-base)*scale + base
        for attr, factor in ((n,1/scale),(t,scale)):
            a = attr[sel,:3]*factor
            attr[sel,:3] = a / np.linalg.norm(a,axis=1)[:,None]
        source = v, uv, n, t, f

    # Retain source UV islands. Bind each fitting as a unit to the nearest
    # existing destruction section, keeping FLP names and the hidden vessel.
    rows = [source[:4]]
    groups = [[faces] for _, faces in sections]
    centers = [source[0][faces].mean(1) * 1000 for _, faces in sections]
    start = len(source[0])

    bind = None
    def attach(pos, uv, norm, tangent, faces):
        nonlocal start
        point = pos.mean(0)
        target = np.argmin([np.sum((c-point)**2, axis=1).min() for c in centers])
        if bind:
            target = [key for key,_ in sections].index(bind)
        groups[target].append(faces + start)
        rows.append((pos*.001, uv, norm, np.c_[tangent, np.full(len(pos), 3)]))
        start += len(pos)

    turn, band, orbit = fittings(attach)
    if name == 'anchor':
        band([-1,126,217], Z, 46, 94, 12)
        band([-1,126,-292], Z, 38, 62)
        for side in [-1,1]:
            band([-1+side*118,126,221], X, 23, 38)
            turn([-1,126,0],Z,[(side*158-9,22),(side*158-5,30),
                                (side*158+5,30),(side*158+9,22)],16)
    elif name == 'cage':
        # Seven keyed ferrules at each rail/hoop junction, flared crown.
        for i,theta in enumerate(np.arange(7)*2*np.pi/7):
            bind = f'Rail_{i:02}'
            ray = np.array([np.cos(theta),np.sin(theta),0])
            for h,w in [(-379,32),(-41,27),(269,33)]:
                band(ray*194+Z*h,Z,w,52,12)
            turn(194*ray+Z*304,Z,[(-10,17),(2,26),(12,24),(39,13),
                                   (43,10),(43,6),(-10,6)],12)
        bind = 'Core'
        orbit([0,0,-363],Z,198,6)
        bind = 'Shell_00'
        orbit([0,0,285],Z,193,5)
    elif name == 'coil':
        band([270,53,-163],Z,29,46,12)
        turn([269,52,-250],Z,[(-72,3),(-16,18),(-10,19),(-6,14),(53,18),
                               (61,22),(68,16),(68,7),(-72,1)],16)
    elif name == 'cuffs':
        for sign in [-1,1]:
            band([1,sign*338,sign*62],X,24,53,16)
            band([1,sign*337,-sign*63],Z,33,27,12)
    elif name in ('ghostarc','whirlarc','lash','ghostlash'):
        heads = {'lash':[(3,-302,-5)],'ghostlash':[(12,-307,6)]}.get(
            name,[(-342,87,1),(359,47,1)])
        for x,y,z in heads:
            o = np.array([x,y,z])
            size = 68 if 'lash' in name else 42
            if name.startswith('ghost'):
                # Suspended counter-tilted rings break up the spectral silhouette.
                orbit(o,[1,.35,.55],size+12,5)
                orbit(o,[-.5,.2,1],size+29,3)
            else:
                band(o, Y if name=='lash' else X, size*1.16,size*.76,32)
                for side in [-1,1]:
                    orbit(o+Z*side*size*.36,Z,size*.94,4)
    elif name == 'hook':
        band([0,-193,-28],Y,24,52,16)
        turn([0,-330,-28],Y,[(-55,10),(-27,27),(-19,29),(-13,21),
                              (15,18),(28,14),(28,8),(-55,6)],12)
    elif name == 'pin':
        band([0,110,246],Z,42,54,16)
        turn([1,111,0],Z,[(-320,4),(-87,21),(-72,26),(-59,22),
                          (174,32),(192,40),(207,31),(207,12),(-320,2)],8)
    elif name == 'shackle':
        band([-142,-253,-99],Z,39,83,16)
        band([146,-264,-98],X,48,73,12)
        band([79,366,102],Z,32,39,16)
        for s in [-1,1]:
            orbit([-4,-253,-99+s*24],Z,136,7)
    elif name == 'sickle':
        band([-53,-225,0],Y,21,43,16)
        band([-53,-118,0],Y,17,24)
        band([-53,-253,0],Z,25,31,12)
        turn([-53,-253,0],Z,[(-10,20),(-5,35),(0,37),(5,35),(10,20)],12)
    elif name == 'shards':
        # Add a faceted fracture collar to each of the six crystal tips.
        p = source[0]
        count = 0
        for fs in pieces[3:]:
            bind = f'Splinter_{count:02}'
            assert len(fs)==24
            xyz = np.unique(p[fs].reshape(-1,3),axis=0)*1000
            center = xyz.mean(0)
            axis = np.linalg.svd(xyz-center,full_matrices=False)[2][0]
            height = np.ptp((xyz-center)@axis)
            w = np.max(np.linalg.norm(np.cross(xyz-center,axis),axis=1))
            turn(center,axis,[(z*height,r*w) for z,r in [
                (-.36,.2),(-.11,1.03),(-.04,1.13),(.06,1.13),
                (.11,1.03),(.36,.2)]],8)
            count += 1
        assert count==6
    else:
        raise ValueError(name)
    out = [(key,np.vstack(g)) for (key,_),g in zip(sections,groups)]
    return (*[np.vstack(c) for c in zip(*rows)],np.vstack([f for _,f in out])),out


def fittings(attach):
    def turn(origin, axis, profile, sides=32):
        # Closed radial profile with separate normals on each turned shoulder.
        axis = np.asarray(axis, float) / np.linalg.norm(axis)
        a = np.cross(axis, np.eye(3)[np.argmin(abs(axis))])
        a /= np.linalg.norm(a)
        b = np.cross(axis, a)
        u = np.linspace(0, 1, sides+1)
        angles = (2*np.pi*u)[:, None]
        r = np.cos(angles)*a + np.sin(angles)*b
        t = np.cos(angles)*b - np.sin(angles)*a
        i = np.arange(sides)
        j = i+sides+1
        faces = np.vstack((np.c_[i,i+1,j], np.c_[i+1,j+1,j]))
        patches = []
        for k, (h, w) in enumerate(profile):
            z, radius = profile[(k+1)%len(profile)]
            normal = (z-h)*r - (radius-w)*axis
            normal /= np.hypot(z-h,radius-w)
            pos = origin + np.vstack((h*axis+w*r, z*axis+radius*r))
            uv = np.c_[np.tile(u,2), np.repeat([k,k+1], sides+1)/len(profile)]
            patches.append((pos,uv,np.tile(normal,(2,1)),np.tile(t,(2,1)),faces+k*2*(sides+1)))
        attach(*(np.vstack(col) for col in zip(*patches)))

    def band(o, axis, radius, length, sides=24):
        # Rolled lips, inset waist and a recessed central groove.
        turn(o, axis, [(z*length,r*radius) for z,r in [
            (-.5,.75),(-.42,.95),(-.33,1),(-.26,.9),(-.09,.9),
            (-.055,.79),(.055,.79),(.09,.9),(.26,.9),(.33,1),
            (.42,.95),(.5,.75),(.5,.48),(-.5,.48)]],sides)

    def orbit(o, axis, radius, width):
        turn(o, axis, [(-width, radius-2),(-width*.45,radius+2),
                       (0,radius+4),(width*.45,radius+2),(width,radius-2),
                       (width*.7,radius-4),(-width*.7,radius-4)],48)

    return turn, band, orbit

