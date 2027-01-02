"""Offline integration tests with no Aetherguard, workspace imports or site packages."""
from pathlib import Path
import json
import struct
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

import animation_patch as ap


def archive(path, entries):
    # Minimal GNRL test archive. A real archive is exercised separately below.
    index = 24 + len(entries)*36
    names = bytearray()
    records = bytearray()
    body = bytearray()
    for key, data in entries.items():
        names.extend(struct.pack('<H',len(key)) + key.encode())
        records.extend(bytes(16) + struct.pack('<QIII',index+len(body),0,len(data),0))
        body.extend(data)
    path.write_bytes(struct.pack('<4sI4sIQ',b'BTDX',1,b'GNRL',len(entries),index+len(body))
                     + records + body + names)


def u32(n):
    return struct.pack('<I', n)


def string(s):
    return bytes([len(s)+1])+s+b'\0'


def fixture(tag):
    graph = b'AnimTextData\\Tables\\Graphs\\fixture.agx'
    count = int(bool(tag))
    generator = b'V4\n'+string(graph)+u32(count)
    events = b'V2\n'+graph+b'\n\n'+str(count).encode()+b'\n'
    bank = b'V5\n'+string(graph)+u32(count)
    paths = b'3\n1\n123\n'+str(count).encode()+b'\n'
    table = ET.fromstring('<root><table><entry><name0>Base</name0></entry></table></root>')
    if tag:
        ET.SubElement(ET.SubElement(table.find('table'),'entry'),'name0').text = tag.decode()
        generator += string(tag)*2+struct.pack('<f',1.0)+bytes(14)
        events += b'Start'+tag+b'\n0\n1\n'+tag+b'\n'
        bank += string(tag)+string(tag)+u32(1)+string(tag)+struct.pack('<f',1.0)+bytes(20)
        paths += tag+b'.af\n'
    else:
        bank += u32(0)
    return {ap.PREFIX+'animeventinfo/123.txt':events,ap.PREFIX+'clipgeneratordata/123.txt':generator,
            ap.PREFIX+'animationoffsets/123.txt':bank,ap.PREFIX+'animationfiledata/123.txt':paths,
            ap.PREFIX+'tables/anim_events.xtbl':ET.tostring(table),
            ap.REGISTRY:b'123.txt\n'+({b'A':b'456.txt\n',b'B':b'789.txt\n'}.get(tag,b'')),
            ap.LIST:b'Meshes\\Base.af\n'+(b'Meshes\\'+tag+b'.af\n' if tag else b'')}


def isolated(script, game):
    data = game/'Data'
    data.mkdir()
    archive(data/ap.VANILLA, fixture(b''))
    archive(data/'A - Main.ba2', fixture(b'A'))
    archive(data/'B - Main.ba2', fixture(b'B'))
    request = dict(dirs=[], overwrite=str(game/'overwrite'),plugins=['A.esm','B.esm'])
    def run():
        result=subprocess.run([sys.executable,'-I','-S','-B',str(script),'--request'],
                              input=json.dumps(request),capture_output=True,text=True,cwd=game)
        assert result.returncode==0, result.stderr
        return json.loads(result.stdout)
    reply=run()
    assert not reply['conflicts'] and len(reply['outputs'])==7, reply
    out={k:Path(v).read_bytes() for k,v in reply['outputs'].items()}
    assert set(out[ap.REGISTRY].split())=={b'123.txt',b'456.txt',b'789.txt'}
    assert len(out[ap.LIST].splitlines())==3
    for events,first,second in [(True,'clipgeneratordata','animeventinfo'),
                                (False,'animationoffsets','animationfiledata')]:
        pair=tuple(out[ap.PREFIX+kind+'/123.txt'] for kind in (first,second))
        _,items,motions,paths=ap.parse_pair(pair,events)
        assert [x[0] for x in items]==([b'startb',b'starta'] if events else [b'b',b'a'])
        if not events:
            assert len(motions)==len(paths)==2
    assert len(ET.fromstring(out[ap.PREFIX+'tables/anim_events.xtbl']).findall('table/entry'))==3
    assert run()['outputs']==reply['outputs']
    bad=fixture(b'B')
    bad[ap.PREFIX+'animationfiledata/123.txt']=b'bad'
    archive(data/'B - Main.ba2',bad)
    rejected=run()
    assert len(rejected['conflicts'])==1 and len(rejected['outputs'])==5
    request['plugins']=[]
    assert not run()['outputs']
    print('Isolated standard-library build passed 7 outputs, malformed pair rejection and removal')


def real(game, instance):
    mods=instance/'mods'
    shift=mods/'SHiFT - Combat Reimagined'
    stride=mods/'Stride - Dynamic Movement and Camera'
    dual=game/'Data/MadScience_DualWield - Main.ba2'
    req=dict(plugins=['MadScience_DualWield.esm','SHiFT.esm'],overwrite=str(instance/'overwrite'))
    key=ap.PREFIX+'tables/graphs/player_gun.agx'
    for order in ([shift,stride],[stride,shift]):
        result=ap.build(game,dict(req,dirs=list(map(str,order))))
        assert len(result['outputs'])==4 and not result['conflicts'], result
        raw=Path(result['outputs'][key]).read_bytes()
        _,ids,decoded,live=ap.graph(raw)
        assert len(ids)==866 and len(live)==860 and b'Aetherguard_' not in raw
        baseline=ap.graph(ap.Source(game/'Data'/ap.VANILLA).read(key))[2]
        for src in [shift,stride,dual]:
            _,_,nodes,reach=ap.graph(ap.Source(src).read(key))
            assert reach<=live
            for guid,node in nodes.items():
                if guid not in baseline or ap.semantics(node)!=ap.semantics(baseline[guid]):
                    assert ap.semantics(node)==ap.semantics(decoded[guid])
    print('Verified both priorities of SHiFT + Stride + DualWield, 866 gun nodes and 860 reachable')
    starvival=mods/'Starvival - Immersive Survival Addon'
    req=dict(plugins=['Starvival - Immersive Survival Addon.esm'],dirs=[str(starvival),str(stride)],
             overwrite=str(instance/'overwrite'))
    result=ap.build(game,req)
    sneak=ap.PREFIX+'tables/graphs/1stperson_sneak.agx'
    assert 'competing edits' in result['conflicts'][sneak] and sneak not in result['outputs']
    print('Verified competing Starvival + Stride sneak setting falls back to profile priority')


if __name__=='__main__':
    game=Path.cwd()
    with tempfile.TemporaryDirectory(dir=game/'Build') as tmp:
        isolated(Path(ap.__file__).resolve(),Path(tmp))
    if len(sys.argv)>1:
        real(game,Path(sys.argv[1]))
