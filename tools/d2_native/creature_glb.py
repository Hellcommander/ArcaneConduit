"""Convert a single-material D2RMM creature folder into rigged GLBs for Arcane Conduit."""
import argparse
import json
import os
from pathlib import Path
from tempfile import TemporaryDirectory

import numpy as np
from source import BODIES, BODY_PREFIXES, ROOT, gp, GrannyMesh
import GrannyAnim as anim
import Gltf


def matrix(local):
    result = np.eye(4)
    result[:3, :3] = local.scale @ anim.quat_matrix(local.rotation)
    result[3, :3] = local.position
    return result


def tracks(clip, rig):
    # Retain curve knots including the quill release and regrowth scale keys.
    result = {}
    defaults = (np.zeros(3), anim.IDENTITY_Q, np.eye(3).ravel())
    for name, curves in clip.tracks.items():
        if name not in rig.index:
            raise ValueError(f"{clip.name}: unmapped joint {name}")
        paths = result[rig.index[name]] = {}
        for key, (times, values), default in zip(('translation','rotation','scale'), curves, defaults):
            v = np.array([default] if values is None else values, dtype=float)
            t = clip._times(times, len(v))
            t = np.asarray([0] if t is None else t, dtype=np.float32)
            if len(t) != len(v) or not np.isfinite(v).all() or not np.isfinite(t).all():
                raise ValueError(f"Invalid curve {name}/{key}")
            if key == 'scale':
                if np.max(np.abs(v[:, [1,2,3,5,6,7]])) > 1e-5:
                    raise ValueError(f"{name}: glTF cannot store animated shear")
                v = v[:, [0,4,8]]
            if key == 'rotation':
                lengths = np.linalg.norm(v, axis=1)
                if min(lengths) < 1e-8:
                    raise ValueError(f"Invalid rotation {name}")
                v /= lengths[:, None]
                flips = np.sum(v[:-1]*v[1:], axis=1) < 0
                v[1:] *= np.cumprod(np.where(flips, -1, 1))[:, None]
            if np.any(np.diff(t) < 0) or t[0] < 0:
                raise ValueError(f"Invalid timestamps {name}/{key}")
            keep = np.r_[np.diff(t)>0, True]
            paths[key] = (t[keep], v[keep])
    # A constant track can still have a nonzero playback duration.
    if max(t[-1] for paths in result.values() for t,v in paths.values()) < np.float32(clip.duration):
        root = next(iter(result.values()))
        t,v = root['translation']
        root['translation'] = (np.append(t, clip.duration), np.vstack([v,v[-1]]))
    return result


def geometry(path, rig):
    parts = GrannyMesh.Model(str(path)).meshes
    groups = gp.load_meshes(str(path))
    if len(parts) != 1 or len(groups) != 1:
        raise ValueError(f"{path}: expected one torso mesh")
    m = parts[0]
    _, pos, faces = groups[0]
    uv = m._column("TextureCoordinates0",4,"<f2").astype(float)
    normals = m._column("Normal",4,np.int8)[:,:3].astype(float)
    lengths = np.linalg.norm(normals,axis=1)
    if not np.isfinite(np.column_stack((pos,uv))).all():
        raise ValueError(f"{path}: invalid vertex data")
    # Runestone LOD3/4 each have one zero packed normal. Reconstruct only
    # missing normals from incident faces, preserving all authored normals.
    for index in np.flatnonzero(lengths == 0):
        adjacent = faces[np.any(faces == index, axis=1)]
        a, b, c = pos[adjacent].astype(float).transpose(1,0,2)
        cross = np.cross(b-a, c-a)
        if not len(cross) or not np.any(np.linalg.norm(cross, axis=1)):
            raise ValueError(f"{path}: isolated normal at {index}")
        direction = cross.sum(axis=0)
        if np.linalg.norm(direction) < 1e-10:
            direction = cross[np.argmax(np.linalg.norm(cross, axis=1))]
        if direction @ normals[adjacent].sum(axis=(0,1)) < 0:
            direction *= -1
        normals[index] = direction
        lengths[index] = np.linalg.norm(direction)
    normals /= lengths[:,None]
    weights, indices = m.weights()
    if np.any(weights < 0) or not np.allclose(weights.sum(1),1):
        raise ValueError(f"{path}: invalid skin weights")
    joints = np.array([rig.index[n] for n in m.bones])[np.where(weights>0, indices, 0)]
    if faces.min()<0 or faces.max()>=len(pos):
        raise ValueError(f"{path}: invalid triangle indices")
    # Match winding to the authored normals.
    a,b,c = pos[faces].transpose(1,0,2)
    if np.median(np.sum(np.cross(b-a,c-a)*normals[faces[:,0]],axis=1))<0:
        faces = faces[:,::-1]
    return pos,normals,uv,faces,joints,weights


def verify(path, data, rig, clips, png):
    model = Gltf.load_model(str(path))
    pos,_,uv,faces,joints,weights = data
    for actual, expected in [(model.positions,pos),(model.uvs,uv),(model.triangles,faces),
                             (model.weights,weights),(model.joints,joints)]:
        np.testing.assert_allclose(actual,expected,atol=2e-6)
    if list(model.joint_names)!=rig.names or set(model.clips)!=set(clips):
        raise ValueError("Joint or clip mismatch")
    file = Gltf.File(str(path))
    if file.view(file.doc['images'][0]['bufferView'])[0] != png:
        raise ValueError("Embedded PNG changed")
    inverse = file.accessor(file.doc['skins'][0]['inverseBindMatrices']).reshape(-1,4,4)
    np.testing.assert_allclose(inverse,[rig.inverse_bind[n] for n in rig.names],atol=1e-6)
    for name,clip in clips.items():
        if abs(model.clips[name]-clip.duration)>1e-4:
            raise ValueError(f"{name}: duration mismatch")
        for t in (0, clip.duration/2, clip.duration):
            original = clip.pose(t)
            actual = model.pose(name,t)
            np.testing.assert_allclose([actual[n] for n in rig.names],
                [matrix(original.get(n,rig.rest[n])) for n in rig.names],atol=2e-4,err_msg=name)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder',type=Path)
    parser.add_argument('--png',type=Path,help='Matching UV albedo, embedded byte for byte')
    parser.add_argument('--out',type=Path,default=ROOT/'Build/Thornblight/Converted')
    parser.add_argument('--inspect',action='store_true',help='Check all source LODs and curves without exporting')
    parser.add_argument('--report',type=Path,help='Write a JSON inventory even during inspection')
    parser.add_argument('--bitknit',type=Path,help='Toolkit decoder directory')
    args = parser.parse_args(argv)
    decoder = args.bitknit or (Path.home()/'AppData/Local/D2RModAssets/thirdparty')
    if args.bitknit or (decoder/'bitknit.py').exists():
        os.environ['D2R_BITKNIT'] = str(args.bitknit or os.environ.get('D2R_BITKNIT',decoder))
    folder = args.folder.resolve()
    name = folder.name
    if not args.inspect:
        parts = {part.lower() for part in folder.parts}
        for prefix, mod in BODY_PREFIXES.items():
            if mod.lower() in parts or name.lower().startswith(prefix):
                if name.lower() not in BODIES[mod]:
                    raise ValueError(f"Unapproved {mod} body: {name}")
    from hd_references import rig_files
    skeleton, animations, machine = rig_files(folder)
    rig = anim.Skeleton(skeleton)
    bank = anim.Animations(animations)
    clips = {n:bank.clip(n) for n in bank.names()}
    bones = [(n,p,matrix(rig.rest[n]),rig.inverse_bind[n]) for n,p in zip(rig.names,rig.parents)]
    for n,w in anim.world(rig,{}).items():
        np.testing.assert_allclose(rig.inverse_bind[n]@w,np.eye(4),atol=1e-4)
    keys = {n:tracks(c,rig) for n,c in clips.items()}
    report = dict(creature=name,joints=len(bones),clips={n:c.duration for n,c in clips.items()},lods={})
    paths = sorted(folder.glob('torso_lod*.model'))
    if not paths:
        parser.error("No torso LODs found")
    if not args.inspect:
        if args.png:
            texture = args.png
            png = texture.read_bytes()
        else:
            from io import BytesIO
            from source import maps, decode
            hd = next(p for p in folder.parents if p.name.lower() == "hd")
            texture = maps(folder / "torso_lod0.model", hd.parent.name)[0]
            stream = BytesIO()
            decode(texture).convert("RGB").save(stream, format="PNG", compress_level=1)
            png = stream.getvalue()
        if not png.startswith(b'\x89PNG\r\n\x1a\n'):
            parser.error("Expected PNG albedo")
        report['albedo'] = texture.name
        args.out.mkdir(parents=True,exist_ok=True)
    with TemporaryDirectory(dir=None if args.inspect else args.out) as tmp:
        for path in paths:
            data = geometry(path,rig)
            stem = name+'_'+path.stem.split('_')[-1]
            report['lods'][stem] = dict(vertices=len(data[0]),triangles=len(data[3]))
            if not args.inspect:
                target = Path(tmp)/(stem+'.glb')
                Gltf.write_rigged(str(target),*data,bones,png,keys)
                verify(target,data,rig,clips,png)
        if not args.inspect:
            report['rigOwner'] = skeleton.parent.parent.name
            if machine.exists():
                report['stateMachine'] = json.loads(machine.read_text(encoding='utf-8-sig'))
            (Path(tmp)/f'{name}.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
            for output in Path(tmp).iterdir():
                output.replace(args.out/output.name)
    if args.report:
        report.pop('stateMachine', None)
        args.report.parent.mkdir(parents=True,exist_ok=True)
        args.report.write_text(json.dumps(report,indent=2),encoding='utf-8')
    print(name,len(bones),'joints',len(clips),'clips',report['lods'])


if __name__ == '__main__':
    main()


