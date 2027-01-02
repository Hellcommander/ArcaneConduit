"""Local MO2 overlay. Keep the installed DualWield plugin and gun graphs."""
import argparse
import hashlib
import sys
import zipfile
from pathlib import Path
from xml.etree import ElementTree as ET

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import rig
import graphs
import check_graphs


def build(dll=None, expected=None):
    base = rig.GAME / 'Build/AdaptiveSegments'
    archive = 'ArcaneConduit-Aetherguard - Main.ba2'
    runtime = 'SFSE/Plugins/MadScience.dll'
    with zipfile.ZipFile(base / 'AdaptiveSegments-LongWhip-MO2.zip') as whip:
        files = {name: whip.read(name) for name in whip.namelist()}
    with zipfile.ZipFile(base.parent / 'GravityPoleaxe/Gyre.zip') as gyre:
        for name in gyre.namelist():
            if not name.startswith('Data/') or name.endswith('/'):
                continue
            key = name[5:]
            if key == runtime:
                continue
            if key.lower() in {k.lower() for k in files}:
                raise ValueError('Unexpected overlapping asset ' + key)
            files[key] = gyre.read(name)
    files[runtime] = (dll or base.parent / 'Data' / runtime).read_bytes()
    digest = hashlib.sha256(files[runtime]).hexdigest()
    if expected and digest != expected.lower():
        raise ValueError('Runtime changed since staging ' + digest)
    print('MadScience.dll SHA256', digest)
    if not all(marker in files[runtime] for marker in (b'mesh-only stroke', b'GravityPoleaxe', b'stroke={} grip=')):
        raise ValueError('Shared runtime needs both weapons')
    # Build against the current DualWield roots, retaining their existing layers.
    # Loose winners keep both views independent of plugin archive order.
    dw = rig.melee.dw
    dual = dw.Archive(rig.GAME / 'Data' / dw.ARCHIVE)
    stage = base / 'Combined'
    stage.mkdir(exist_ok=True)
    (stage / archive).write_bytes(files[archive])
    reduced = dw.Archive(stage / archive)
    prefix = rig.melee.GRAPHS
    for view in ('player', '1stperson'):
        graph = view + '_melee.agx'
        key = prefix + graph
        nodes = ET.fromstring(reduced.read(key)).findall('node')
        ref, layer = nodes[-2:]
        if ref.findtext('property_sheet/row/prop[2]/value') != graphs.MELEE:
            raise ValueError('Expected the reduced whip archive')
        original = dual.read(key)
        if b'Aetherguard_Melee' in original:
            raise ValueError('DualWield input already patched')
        previous = graphs.roots[graph]
        try:
            graphs.roots[graph] = [graphs.MELEE]
            merged = graphs.patch(original, graph, ref, layer)
        finally:
            graphs.roots[graph] = previous
        result = ET.fromstring(merged).findall('node')
        if len(result) != len(ET.fromstring(original).findall('node')) + 2 or not {
                len(result), len(result)-1} <= check_graphs.reachable(result):
            raise ValueError('Disconnected graph ' + graph)
        files[key] = merged
    for key in (prefix + 'aetherguard_melee.agx', rig.melee.g.TABLE):
        files[key] = reduced.read(key)
    dest = base / 'Aetherguard-Gyre-MO2.zip'
    with zipfile.ZipFile(dest, 'w', zipfile.ZIP_DEFLATED) as output:
        for name, data in files.items():
            output.writestr(name, data)
    with zipfile.ZipFile(dest) as output:
        if output.testzip() or any(output.read(k) != v for k, v in files.items()):
            raise ValueError('Combined output verification failed')
    print(dest, len(files), 'verified files')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--dll', type=Path)
    parser.add_argument('--sha256')
    args = parser.parse_args()
    build(args.dll, args.sha256)
