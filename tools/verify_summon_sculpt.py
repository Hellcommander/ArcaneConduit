"""Audit the Sculpt MO2 and source zips against Rebound without modifying any build."""
import json
from pathlib import Path
import re
import struct
import sys
from tempfile import TemporaryDirectory
from zipfile import ZipFile

import numpy as np

root = Path(__file__).resolve().parents[2]
work = root / 'Build/FluxConstruct'
sys.path.extend(str(root / p) for p in ('SFMAG/tools', 'SFMAG/tools/blender'))
import ba2_pack
import sf_mesh_weights
import anim_offsets_gen
import kitten_gaits


def read_zip(name):
    with ZipFile(work / name) as z:
        assert len(set(s.lower() for s in z.namelist())) == len(z.namelist())
        return {k: z.read(k) for k in z.namelist()}


def geometry(nif):
    ref, = re.findall(rb'[a-f0-9]{20}\\[a-f0-9]{20}', nif)
    return 'geometries\\' + ref.decode() + '.mesh'


def verify(tmp):
    src = read_zip('FluxSculpt-Source.zip')
    report = json.loads(src['Build/FluxConstruct/Sculpt/sculpt_qa.json'])
    base = read_zip('FluxRebound-MO2.zip')
    release = read_zip('FluxSculpt-MO2.zip')

    def unpack(files):
        path = tmp / 'main.ba2'
        path.write_bytes(files.pop('FluxSummons - Main.ba2'))
        entries = list(ba2_pack.read(path))
        bank = {k.lower(): v for k, v in entries}
        assert len(entries) == len(bank)
        return bank

    old, new = unpack(base), unpack(release)
    assert base == release
    expected = set()
    assert set(report['meshes']) == {'FluxSilverWolf', 'FluxGrizzlyBear', 'FluxEmberDrake'}
    for name, stats in report['meshes'].items():
        for ext in ('.blend', '.glb'):
            path = work / 'Sculpt' / (name + ext)
            assert src[path.relative_to(root).as_posix()] == path.read_bytes()
        key, = [k for k in new if k.endswith('\\' + name.lower() + '_body.nif')]
        nif = new[key]
        mesh_key = geometry(nif)
        expected.update((key, geometry(old[key]), mesh_key))
        mesh = new[mesh_key]
        layout = sf_mesh_weights.check(mesh)
        count = layout['n_verts']
        ni, = struct.unpack_from('<I', mesh, 4)
        assert ni % 3 == 0 and np.frombuffer(mesh, '<u2', ni, 8).max() < count
        pairs = np.frombuffer(mesh, '<u2', 2 * layout['n_weights'],
                              layout['weights_at'] + 4).reshape(count, -1, 2)
        ids, weights = pairs.transpose(2, 0, 1)
        bones = set(re.findall(rb'Leg_[FB][LR]_0[123]|Spine_0[123]|Tail_0[1234]|Head|Neck|Jaw', nif))
        assert b'BSSkin::Instance' in nif and ids[weights > 0].max() < len(bones)
        assert np.max(abs(weights.sum(1, dtype=int) - 65535)) <= 3
        blended = int(((weights > 0).sum(1) > 1).sum())
        assert stats == dict(vertices=count, triangles=ni // 3, blended=blended)
        print(name, stats)

    api = anim_offsets_gen.api()
    rig = tmp / 'skeleton.rig'
    rig.write_bytes(next(v for k, v in new.items() if k.endswith('skeleton.rig')))
    allowed = {b'Head', b'Spine'} | {s + b for s in (b'L_', b'R_')
                                     for b in (b'Arm', b'Forearm', b'Hand')}
    assert len(report['clips_last_frame']) == 41
    for stem, last in report['clips_last_frame'].items():
        key, = [k for k in new if k.endswith('\\' + stem + '.af')]
        expected.add(key)
        path = tmp / (stem + '.af')
        def decode(bank):
            path.write_bytes(bank[key])
            title, tracks, n = kitten_gaits.read_clip(api, rig, path)
            assert n == last
            return tracks
        changed = False
        for (bone, idx, a), (other, j, b) in zip(decode(old), decode(new), strict=True):
            assert (bone, idx, a.keys()) == (other, j, b.keys())
            for channel in a:
                for (f, x), (g, y) in zip(a[channel], b[channel], strict=True):
                    assert f == g and np.isfinite(y).all()
                    if channel != 'Rotation':
                        assert np.max(np.abs(np.subtract(x, y))) < .0001
                    elif abs(np.dot(x, y)) <= .99998:
                        assert bone in allowed and 0 < f < last, (stem, bone, f)
                        changed = True
        assert changed, stem
    assert expected == {k for k in old.keys() | new.keys() if old.get(k) != new.get(k)}
    print('Verified 41 gestures and 3 body replacements. All other entries match Rebound.')


if __name__ == '__main__':
    if not __debug__:
        raise RuntimeError('Run without -O to enable verification')
    with TemporaryDirectory() as directory:
        verify(Path(directory))
