"""Check compressed WEAP discovery, exclusions, and every staged mod pattern."""
import hashlib,json,re,struct,tempfile,zlib
from pathlib import Path
import mod_knife_patterns as mod

def record(kind,editor,path):
    def field(tag,s):
        value=s.encode()+b'\0'
        return struct.pack('<4sH',tag,len(value))+value
    data=field(b'EDID',editor)+field(b'MODL',path)
    compressed=struct.pack('<I',len(data))+zlib.compress(data)
    return struct.pack('<4sII12x',kind,len(compressed),0x40000)+compressed

def test_categories():
    with tempfile.TemporaryDirectory() as folder:
        plugin=Path(folder)/'Knives.esm'
        group=record(b'WEAP','ThrowingKnives',r'Meshes\Weapons\ModA\Blade.NIF')
        group+=record(b'WEAP','ThrownKnife',r'Weapons\ModB\Blade.nif')
        group+=record(b'WEAP','Dagger',r'Weapons\ModC\Blade.nif')
        group+=record(b'WEAP','KnifeLauncher','Weapons/launcher.nif')
        group+=record(b'WEAP','LongSword','Weapons/default.nif')
        group+=record(b'PROJ','Knife','Projectiles/knife.nif')
        plugin.write_bytes(struct.pack('<4sI4s12x',b'GRUP',len(group)+24,b'WEAP')+group)
        assert [p for _,p in mod.weapons(plugin)]==['weapons/mod'+i+'/blade.nif' for i in 'abc']
    for name in ('ThrowingAxe','KnifeGun','DaggerSword','Rifle','Shuriken','Wakizashi','Katana','Grenade','DaggerDisplay'):
        assert not mod.allowed(name,'weapons/test.nif')
    assert mod.allowed('CustomWeapon','weapons/throwingknife.nif')
    for path in ('../knife.nif','D:/test/knife.nif','/weapon.nif','x/../knife.nif'):
        try: mod.normalized(path)
        except ValueError: continue
        raise AssertionError(path)

def test_staged():
    root=mod.vk.OUT
    rows=json.loads((root/mod.REGISTRY).read_text(encoding='utf8'))
    assert rows and len({r['weapon'] for r in rows})==len(rows)
    for row in rows:
        assert mod.allowed(row['editor'],row['path'])
        assert row['weapon']=='mod_'+hashlib.sha256(row['path'].encode()).hexdigest()[:24]
        assert row['cavity']>50 and row['wall']>0
        stem='voxel_'+row['weapon']
        raw=(root/'Meshes/ArcaneConduit'/(stem+'.nif')).read_bytes()
        assert hashlib.sha256(raw).hexdigest()==row['sha256']
        links=re.findall(rb'[0-9a-f]{20}\\[0-9a-f]{20}',raw)
        assert len(links)==7
        assert all((root/'Geometries'/(link.decode()+'.mesh')).is_file() for link in links)
        segments=json.loads((root/mod.vk.m.SEG/(stem+'.flp.json')).read_text())['segments']
        assert [s['node'] for s in segments]==row['nodes']
        assert all(s['node'].encode() in raw for s in segments)
    print(len(rows),'patterns and',len(rows)*7,'geometry/segment pairs verified')

if __name__=='__main__':
    test_categories()
    test_staged()
