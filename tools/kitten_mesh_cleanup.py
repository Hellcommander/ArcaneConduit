"""Clean skinned triangles at the precision of Starfield's packed position stream."""
from collections import defaultdict

import numpy as np


def clean_skin(positions, faces, uv, weights, palette_size):
    p = np.asarray(positions, dtype=np.float64)
    f = np.asarray(faces)
    uv = np.asarray(uv, dtype=np.float64)
    skin = np.asarray(weights)
    if p.ndim != 2 or p.shape[1] != 3 or not np.isfinite(p).all():
        raise ValueError("Invalid mesh positions")
    if (f.ndim != 2 or f.shape[1] != 3 or not f.size or f.dtype.kind not in "iu"
            or f.min() < 0 or f.max() >= len(p)):
        raise ValueError("Invalid triangle indices")
    if uv.shape != (*f.shape, 2) or not np.isfinite(uv).all() or abs(uv).max() > 65504:
        raise ValueError("Invalid UV corners for half-float export")
    if skin.shape != (len(p), 8, 2) or skin.dtype.kind not in "iu":
        raise ValueError("Expected eight packed bone-weight pairs per vertex")

    # Canonicalize weights before welding. Two coincident vertices animated by
    # different bones must stay separate at a mechanical joint.
    normalized = np.zeros(skin.shape, dtype="<u2")
    for i, row in enumerate(skin):
        influences = defaultdict(int)
        for bone, amount in row:
            if amount:
                if not 0 <= bone < palette_size or not 0 < amount <= 65535:
                    raise ValueError(f"Invalid bone or weight at vertex {i}")
                influences[int(bone)] += int(amount)
        if not influences:
            raise ValueError(f"Unweighted vertex {i}")
        values = sorted(influences.items(), key=lambda item: (-item[1], item[0]))
        total = sum(amount for _, amount in values)
        packed = np.rint([amount * 65535 / total for _, amount in values]).astype(int)
        packed[0] += 65535 - packed.sum()
        normalized[i, :len(values), 0] = [bone for bone, _ in values]
        normalized[i, :len(values), 1] = packed

    scale = max(float(np.abs(p[f]).max()), 0.001)
    quantum = scale / 32767
    xyz = np.rint(p / quantum).astype(np.int64)
    key = np.column_stack((xyz, normalized.reshape(len(p), -1)))
    _, first, remap = np.unique(key, axis=0, return_index=True, return_inverse=True)
    f = remap.ravel()[f]
    xyz, normalized = xyz[first], normalized[first]
    tri = xyz[f]
    cross = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
    good = np.any(cross != 0, axis=1)
    degenerate = int((~good).sum())
    f, uv = f[good], uv[good]
    if not f.size:
        raise ValueError("No triangles survive position packing")
    # Coincident triangles cause z-fighting. Choose the first authored face,
    # keeping its corner UVs together even when its winding changes below.
    _, keep = np.unique(np.sort(f, axis=1), axis=0, return_index=True)
    duplicate = len(f) - len(keep)
    keep.sort()
    f, uv = f[keep].copy(), uv[keep].copy()

    edges = defaultdict(list)
    for i, (a, b, c) in enumerate(f):
        for x, y in ((a,b), (b,c), (c,a)):
            edges[(min(x,y), max(x,y))].append((i, x < y))
    adjacent = defaultdict(list)
    open_faces = set()
    for uses in edges.values():
        if len(uses) == 2:
            (a, forward), (b, other) = uses
            adjacent[a].append((b, forward == other))
            adjacent[b].append((a, forward == other))
        else:
            open_faces.update(i for i, _ in uses)

    visited = set()
    reversed_faces = []
    ambiguous = 0
    for seed in range(len(f)):
        if seed in visited:
            continue
        flips = {seed: False}
        queue = [seed]
        consistent = True
        while queue:
            a = queue.pop()
            for b, change in adjacent[a]:
                expected = flips[a] ^ change
                if b in flips:
                    consistent &= flips[b] == expected
                else:
                    flips[b] = expected
                    queue.append(b)
        visited.update(flips)
        if not consistent:
            ambiguous += 1
            continue
        # Minimize edits on open armor plates. Closed shells also have a
        # measurable inside/outside from their signed enclosed volume.
        invert = sum(flips.values()) > len(flips)/2
        if open_faces.isdisjoint(flips):
            ids = list(flips)
            shell = xyz[f[ids]].astype(float)
            vol = np.einsum("ij,ij->i", shell[:,0], np.cross(shell[:,1], shell[:,2]))
            invert = np.dot(vol, [(-1 if flips[i] else 1) for i in ids]) < 0
        reversed_faces.extend(i for i, flip in flips.items() if flip != invert)
    if reversed_faces:
        f[reversed_faces] = f[reversed_faces][:, [0,2,1]]
        uv[reversed_faces] = uv[reversed_faces][:, [0,2,1]]
    # A game vertex can belong to multiple disconnected sheets at a contact.
    # Split its incident face fans before normal/tangent generation, retaining
    # identical positions and bind weights on every copy.
    incident = defaultdict(list)
    neighbors = defaultdict(list)
    for i, face in enumerate(f):
        for v in face:
            incident[v].append(i)
    for (a, b), uses in edges.items():
        if len(uses) == 2:
            i, j = uses[0][0], uses[1][0]
            for v in (a, b):
                neighbors[v, i].append(j)
                neighbors[v, j].append(i)
    sources = list(range(len(xyz)))
    fan_splits = 0
    for v, faces_at_v in incident.items():
        remaining = set(faces_at_v)
        for seed in faces_at_v:
            if seed not in remaining:
                continue
            dest = v
            if seed != faces_at_v[0]:
                dest = len(sources)
                sources.append(v)
                fan_splits += 1
            stack = [seed]
            remaining.remove(seed)
            while stack:
                face = stack.pop()
                f[face, f[face] == v] = dest
                for other in neighbors.get((v, face), ()):
                    if other in remaining:
                        stack.append(other)
                        remaining.remove(other)
    # A sheet can reconnect elsewhere around both endpoints of a junction.
    # Give excess faces their own shading vertices only at the ambiguous edge.
    uses_after_split = defaultdict(list)
    for i, (a, b, c) in enumerate(f):
        for x, y in ((a,b), (b,c), (c,a)):
            uses_after_split[min(x,y), max(x,y)].append(i)
    for (a, b), ids in uses_after_split.items():
        for i in ids[2:]:
            if a in f[i] and b in f[i]:
                for v in (a, b):
                    f[i, f[i] == v] = len(sources)
                    sources.append(sources[v])
    used, compact = np.unique(f, return_inverse=True)
    original = np.asarray(sources)[used]
    stats = dict(degenerate_faces_removed=degenerate, duplicate_faces_removed=duplicate,
                 welded_vertices=len(p)-len(first), unused_vertices_removed=len(first)-len(np.unique(original)),
                 reoriented_faces=len(reversed_faces), input_boundary_edges=sum(len(v)==1 for v in edges.values()),
                 input_nonmanifold_edges=sum(len(v)>2 for v in edges.values()), ambiguous_components=ambiguous,
                 split_fans=fan_splits, junction_vertex_copies=len(sources)-len(xyz)-fan_splits)
    return xyz[original]*quantum, compact.reshape(f.shape), uv.astype("<f2"), normalized[original], scale, stats
