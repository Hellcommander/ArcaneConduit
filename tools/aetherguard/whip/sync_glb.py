"""Group Blender's per-object tracks so viewers play the complete rig."""
import json,struct
from pathlib import Path

def sync(path,title):
    raw=path.read_bytes()
    magic,version,size,n,kind=struct.unpack_from('<4sIII4s',raw)
    assert magic==b'glTF' and version==2 and size==len(raw) and kind==b'JSON'
    g=json.loads(raw[20:20+n])
    channels,samplers,targets=[],[],set()
    for clip in g['animations']:
        for c in clip['channels']:
            t=c['target']
            key=(g['nodes'][t['node']]['name'],t['path'])
            assert key not in targets
            targets.add(key)
            c['sampler']+=len(samplers)
            channels.append(c)
        samplers.extend(clip['samplers'])
    assert ('ProjectileNode','translation') in targets
    # Blender can omit the constant-length grip connection.
    assert all(('AW_Link_%02d'%i,'scale') in targets for i in range(2,12))
    g['animations']=[dict(name=title,channels=channels,samplers=samplers)]
    blob=json.dumps(g,separators=(',',':')).encode()
    blob+=b' '*(-len(blob)%4)
    path.write_bytes(struct.pack('<4sIII4s',magic,version,size-n+len(blob),len(blob),kind)+blob+raw[20+n:])
    print(path,len(channels),'synchronized tracks')

if __name__=='__main__':
    out=Path(__file__).resolve().parents[4]/'Build/Aetherguard-Whip'
    sync(out/'Whip.glb','Adaptive Whip')
    sync(out/'Trellis2/Hook.glb','Surface latch and pull')
