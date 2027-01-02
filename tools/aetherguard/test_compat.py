"""Exercise animation merging and optionally inspect third-party WEAPs without loading a save."""
from pathlib import Path
import struct
import tempfile
import argparse
from collections import Counter
from xml.etree import ElementTree as ET
import compat
import graphs as g
from rig import melee, GAME, WORK, SOURCE
import sfform
from sfplugin import iter_records, read_tes4

def test_bank():
    base=g.dw.Archive(GAME/'Data/Starfield - Animations.ba2')
    key=next(k for k in base.files if '/animeventinfo/' in k and
             base.read(k).splitlines()[1].lower().endswith(b'player_melee.agx'))
    gen=key.replace('animeventinfo','clipgeneratordata')
    lines=base.read(key).decode().splitlines()
    lines[3]=str(int(lines[3])+1)
    tag='Fixture_Melee'
    lines.extend(['Fixture_Start','0','1',tag])
    blob=base.read(gen)
    pos=4+blob[3]
    binary=blob[:pos]+struct.pack('<I',int(lines[3]))+blob[pos+4:]
    binary+=melee.offsets._s(tag)*2+struct.pack('<f',1.)+bytes(14)
    bank=next(k for k in base.files if '/animationoffsets/' in k and b'player_melee.agx' in base.read(k)[:62].lower())
    files=bank.replace('animationoffsets','animationfiledata')
    old=melee.offsets.parse(base.read(bank))
    # A new event aliases an existing motion in the original weapon bank.
    old['tags'].append((tag,old['tags'][0][1]))
    data=melee.offsets.write(old['graph'],old['tags'],[r['raw'] for r in old['records']])
    fixture={key:('\n'.join(lines)+'\n').encode(),gen:binary,bank:data,files:base.read(files)}
    with tempfile.TemporaryDirectory(dir=WORK) as tmp:
        path=Path(tmp)/'Test - Main.ba2'
        g.dw.ba2_pack.write([(k.replace('/',chr(92)),v) for k,v in fixture.items()],path)
        out=compat.compose([path])
        assert set(out)==set(fixture)
        assert out[key].decode().splitlines()[4:len(lines)]==lines[4:]
        assert tag in melee.offsets.clipgen_tags(out[gen])
        assert old['tags']==melee.offsets.parse(out[bank])['tags'][:len(old['tags'])]
        print('Preserved the fixture event, V4 generator, V5 offset alias and file list')

def test_weapons(mods):
    mapping={}
    for row in (SOURCE/'Combat/Movesets/weapon-grips.aeg').read_text().splitlines():
        if row.startswith('loadout|'):
            _,_,_,_,plugin,local,_,_,grip,*_=row.split('|')
            mapping[plugin.lower(),int(local,16)]=grip.title()
    matched=set()
    families={1:'Sword',2:'Knife',3:'Impact',4:'Impact',5:'Long',6:'Long',8:'Long'}
    stage=g.dw.Archive(WORK/'Stage/Data'/compat.ARCHIVE)
    for mod in ['Melee Madness','Melee Weapons Pack RELOADED','theSword',
                'Starfield Revised - Melee Weapons','Scrap Metal Weapons AIO']:
        counts=Counter()
        for p in (mods/mod).glob('*.esm'):
            h=read_tes4(p)
            for rec in iter_records(p,{b'WEAP'}):
                if not rec.sub(b'WGEN') or not rec.sub(b'WMEL'):
                    continue
                code=sfform.WGEN.unpack(rec.sub(b'WGEN'))['type']
                if code not in families:
                    continue
                source=rec.form_id>>24
                plugin=h.masters[source] if source<len(h.masters) else p.name
                key=plugin.lower(), rec.form_id & 0xFFFFFF
                grip=mapping.get(key,families[code])
                if key in mapping:
                    matched.add(key)
                counts[grip]+=1
                name=rec.sub(b'EDID').decode('ascii').lower()
                if any(word in name for word in ['spear','polearm','staff','sledgehammer','claymore']):
                    assert grip=='Long',name
                if 'bowieknife' in name:
                    assert grip=='Knife'
        assert counts,mod
        print(mod,dict(counts))
    assert matched==set(mapping),set(mapping)-matched
    for grip in set(families.values()):
        for tag in g.groups[g.LINKS+grip]:
            for view in ('','_1stperson/'):
                path='meshes/actors/human/'+view+'animations/aetherguard/'+tag.lower()
                assert path+'.af' in stage.files and path+'.afx' in stage.files
    print(len(matched),'local FormID exceptions checked')

def test_layers(mods):
    # Compose from the original mods in both priority orders. The two
    # overhauls overlap on player_gun, while only SHiFT touches melee.
    shift=mods/'SHiFT - Combat Reimagined'
    stride=mods/'Stride - Dynamic Movement and Camera'
    phone=mods/'StarPhone Pro Max'
    expected={}
    for label,source in [('SHiFT',shift),('Stride',stride),('StarPhone',phone)]:
        patch=compat.compose([source])
        assert patch,label
        expected[label]=patch
        for graph,layers in g.roots.items():
            key=melee.GRAPHS+graph
            if key not in patch:
                continue
            nodes=ET.fromstring(patch[key]).findall('node')
            refs=[node.findtext('property_sheet/row/prop[2]/value') for node in nodes
                  if node.findtext('node_type')=='NT_GRAPH_REF']
            assert [name for name in refs if name in g.groups]==layers,(label,graph)
    for a,b in [('SHiFT','Stride'),('Stride','SHiFT')]:
        paths={'SHiFT':shift,'Stride':stride}
        assert compat.compose([paths[a],paths[b],phone])=={**expected[a],**expected[b],**expected['StarPhone']}
    print('Verified both graph priority orders with the StarPhone event table')

def test_tracks():
    stage=g.dw.Archive(WORK/'Stage/Data'/compat.ARCHIVE)
    api=melee.qc._api()
    legs={'COM','C_Hips'}|{s+'_'+b for s in 'LR' for b in ('Thigh','Calf','Foot')}
    count=0
    for view in ('player','1stperson'):
        for layer in (g.FREE,g.BOOTS,g.CHAIN,*g.link_groups):
            for tag in g.groups[layer]:
                clip=g.folder(view)/(tag.lower()+'.af')
                assert clip.read_bytes()==stage.read(clip.relative_to(g.DATA).as_posix())
                _,tracks,_=melee.af.read_clip(api,WORK/(view+'.rig'),clip)
                bones={n.decode() for n,_,_ in tracks}
                if layer==g.CHAIN:
                    lead=tag.removeprefix('Aetherguard_Chain_')[0]
                    kick=tag.replace('_Chain_','_Boot_') in g.groups[g.BOOTS]
                    required=({'COM'} if view=='1stperson' else legs) if kick else set()
                    assert bones & legs==required and lead+'_Wrist' in bones,tag
                    assert all(b.startswith(lead+'_') or b in required for b in bones),tag
                elif tag.startswith('Aetherguard_Boot_') or tag.endswith('_ag_thai_shin_check'):
                    assert bones==({'COM'} if view=='1stperson' else legs),tag
                else:
                    lead=tag.removeprefix('Aetherguard_').removeprefix('Free_')[0]
                    assert lead in 'LR' and lead+'_Wrist' in bones,tag
                    allowed=set() if layer==g.FREE else legs|{'C_Spine','C_Spine1','C_Spine2','C_Chest','C_Neck','C_Head'}
                    assert all(b.startswith(lead+'_') or b in allowed for b in bones),tag
                count+=1
    print('Decoded and verified masks on',count,'staged weapon-compatible clips')

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('--mods',type=Path)
    parser.add_argument('--banks',action='store_true')
    parser.add_argument('--layers',action='store_true',help='Check the local SHiFT, Stride and StarPhone mods')
    parser.add_argument('--tracks',action='store_true')
    args=parser.parse_args()
    if args.mods:
        test_weapons(args.mods)
    if args.layers:
        if not args.mods:
            parser.error('--layers requires --mods')
        test_layers(args.mods)
    if args.tracks:
        test_tracks()
    if args.banks or not (args.mods or args.tracks):
        test_bank()
