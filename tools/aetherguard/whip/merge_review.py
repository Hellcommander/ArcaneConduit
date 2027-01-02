"""Combine Blender per-object tracks into one synchronous GLB animation."""
import json,struct
from pathlib import Path
path=Path(__file__).resolve().parents[4]/'Build/Aetherguard-Whip/Whip.glb'
raw=path.read_bytes()
magic,v,n,length,kind=struct.unpack_from('<4sIIII',raw)
assert magic==b'glTF' and n==len(raw) and kind==0x4e4f534a
doc=json.loads(raw[20:20+length])
tracks=[]
samples=[]
targets=set()
for anim in doc['animations']:
    for channel in anim['channels']:
        target=channel['target']
        key=(target['node'],target['path'])
        assert key not in targets
        targets.add(key)
        channel['sampler']+=len(samples)
        tracks.append(channel)
    samples.extend(anim['samplers'])
assert len(targets)>=60 and all(t['sampler']<len(samples) for t in tracks)
doc['animations']=[dict(name='Adaptive Whip',channels=tracks,samplers=samples)]
blob=json.dumps(doc,separators=(',',':')).encode()
blob+=b' '*(-len(blob)%4)
result=struct.pack('<4sIIII',magic,v,n+len(blob)-length,len(blob),kind)+blob+raw[20+length:]
assert result[20+len(blob):]==raw[20+length:]
path.write_bytes(result)
print(len(targets),'synchronized channels')
