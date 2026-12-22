"""Sync the staged living actor models after building the animation archive."""
from pathlib import Path
import re
import sys
from designer_hulls import bodies
from growth import STAGE
from shark_actor_model import validate_actor

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import ba2_pack


def sync(archive):
    entries = dict(ba2_pack.read(archive))
    original = len(entries)
    keys = {name.replace('/', '\\').lower(): name for name in entries}
    assert len(keys) == original
    rigs = list(bodies())
    assert len(rigs) == 11
    for skeleton in rigs:
        actor = skeleton.parents[1]
        model = actor / 'Mesh' / (actor.name+'_Body') / (actor.name+'_Body.nif')
        if actor.name.lower() == 'livingshark':
            validate_actor(model.read_bytes())
        for asset in (skeleton, skeleton.with_suffix('.rig'), model):
            key = str(asset.relative_to(STAGE)).lower()
            entries[keys[key]] = asset.read_bytes()
        meshes = re.findall(rb'[0-9a-f]{20}\\[0-9a-f]{20}', model.read_bytes())
        assert meshes, model
        for ref in meshes:
            key = 'geometries\\' + ref.decode('ascii') + '.mesh'
            entries[keys.get(key, key.replace('\\', '/'))] = (STAGE/key).read_bytes()
    candidate = archive.with_suffix('.skins.ba2')
    ba2_pack.write(list(entries.items()), candidate)
    assert ba2_pack.read(candidate) == list(entries.items())
    candidate.replace(archive)
    print(len(rigs), 'actor rigs verified,', len(entries)-original, 'added resources')


if __name__ == '__main__':
    sync(STAGE/'ArcaneConduit_LivingShips - Main.ba2')
