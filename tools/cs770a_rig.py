from pathlib import Path
import sys,struct
root=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(root/'SFCoreFixes/plugins/CombatShields'))
from records import OUT,MODEL
import shield_collision as sc
import ba2_pack
nc=sc.nc

def fix(data):
    n=nc.NifFile(data)
    if len(nc.Node.parse(n.blocks[0][1]).children)==1:
        sc.sockets(n)
    out=n.encode()
    body=sc.check(nc.NifFile(out))
    assert len(body.children)==13
    return out

def stage():
    rel=Path('Meshes')/MODEL
    data=fix((OUT/rel).read_bytes())
    assert fix(data)==data
    additions={rel.as_posix().lower():data}
    for k,g in nc.NifFile(data).blocks:
        if k!='BSGeometry':continue
        path=Path('geometries')/(g[145:186].decode()+'.mesh')
        raw=(OUT/path).read_bytes()
        assert len(raw)>128 and raw[:4]==bytes([2,0,0,0])
        additions[path.as_posix().lower()]=raw
    archive='ArcaneConduit - Main.ba2'
    build=root/'Build/Data'
    assert len(additions)==12
    original=ba2_pack.read(build/archive)
    key=lambda name:name.replace(chr(92),'/').lower()
    entries=[(name,additions.get(key(name),value)) for name,value in original]
    existing={key(name) for name,value in entries}
    entries.extend((name,b) for name,b in additions.items() if name not in existing)
    pending=root/'Build/CS770A-main.ba2'
    ba2_pack.write(entries,pending)
    assert ba2_pack.read(pending)==entries
    print(len(entries),'entries verified')
    for target in [OUT/rel,build/rel]:
        target.write_bytes(data)
    pending.replace(build/archive)
if __name__=='__main__':
    stage()
