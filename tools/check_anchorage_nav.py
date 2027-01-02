"""Offline checks against installed game records. Does not launch Starfield."""
from pathlib import Path
import math
import re
import struct

from build_anchorage_nav import OUT, fid
from index import load_index, read_record
from sfplugin import iter_records

ROOT = Path(__file__).resolve().parents[2]
GAME = ROOT / 'Data/Starfield.esm'
ARC = ROOT / 'ArcaneConduit'


def records(path):
    return {r.editor_id: r for r in iter_records(path) if r.editor_id}


def main():
    nav = records(OUT)
    arc = records(GAME.with_name('ArcaneConduit.esm'))
    system = arc['Arc_Lctn_ChaosAnchorage']
    assert arc['ArcCELLChaosAnchorage'].flags & 4, 'Ship MoveTo requires a unique destination CELL'
    veil = arc['Arc_Lctn_VeilNursery']
    pad = arc['Arc_REFR_VeilNurseryMapMarker']
    assert system.sub(b'XNAM') == veil.sub(b'XNAM') == arc['Arc_Star_ChaosAnchorage'].sub(b'DNAM')
    assert veil.sub(b'PNAM') == struct.pack('<I', system.form_id)
    assert veil.sub(b'YNAM') == struct.pack('<I', 1)
    assert pad.form_id & 0xfff == 0x47b and pad.sub(b'XMRK') is not None
    assert pad.sub(b'XLCN') == struct.pack('<I', veil.form_id)
    assert arc['Arc_REFR_AnchorageWarp'].sub(b'XLCN') == struct.pack('<I', system.form_id)
    def buttons(name):
        return [s.data.rstrip(b'\0') for s in nav['Arc_Anchorage_' + name].subs if s.tag == b'ITXT']
    assert buttons('Route')[3] == b'Close'
    assert buttons('Sense')[3] == b'Gravitational rift (250 ship essence)'
    assert nav['Arc_Anchorage_Gravity'].form_id == fid(0x808)
    assert buttons('Gravity') == [b'Cancel', b'Open gravitational rift']
    assert nav['Arc_Power_RiftWarp'].sub(b'ETYP') == struct.pack('<I', 0x13f43)
    assert nav['Arc_Aid_AnchorageReceiver'].sub(b'EFID') == struct.pack('<I', fid(0x801))
    host = nav['Arc_Quest_AnchorageSignal']
    assert host.sub(b'DNAM')[0] & 1 and b'arc_anchorageguide' in host.sub(b'VMAD')
    assert all(b'arc_riftwarp' in nav[name].sub(b'VMAD') for name in
               ('Arc_MGEF_AnchoragePower', 'Arc_MGEF_AnchorageReceiver'))
    stars = {}
    required = {0x1b735: 'SSol_PMars', 0x219529: 'PlayerUnityTimesEntered',
                0x25e19c: 'ArtifactPower_AntiGravityField_Rank'}
    for e in load_index(GAME):
        if e.form_id in required:
            assert e.edid == required.pop(e.form_id), e.edid
        if e.sig == 'STDT':
            pos = read_record(GAME, e).sub(b'BNAM')
            if pos:
                stars[e.edid] = struct.unpack('<3f', pos[:12])
    assert not required and len(stars) >= 120
    source = (ARC / 'MadScience/plugins/ArcaneConduit/src/Anchorage.cpp').read_text(encoding='utf8')
    angles = re.search(r'bearings\[\]\{ (.*?) \}', source)[1].replace('f', '')
    angles = [math.radians(float(a)) for a in angles.split(',')]
    assert len(set(angles)) == 4
    # Shortest distance from every star to each entire configured radial
    # segment, including both endpoints. Covers all random radii.
    closest = math.inf
    for a in angles:
        for dim in (2, 3):
            d = (.894427191 * math.cos(a), .894427191 * math.sin(a), .4472135955)[:dim]
            for xyz in stars.values():
                pos = xyz[:dim]
                radius = sum(x*y for x, y in zip(pos, d)) / sum(x*x for x in d)
                point = [max(1.6, min(2.5, radius))*x for x in d]
                closest = min(closest, math.dist(pos, point))
                assert math.dist(stars['SolStar'][:dim], point)*3.26156 < 8.16
    assert closest > .5, closest
    print(f'Quest, power, beacon and return route OK. {len(stars)} stars, minimum clearance {closest:.3f} pc.')


if __name__ == '__main__':
    main()
