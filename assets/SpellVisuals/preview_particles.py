"""Build an offline motion preview from the packed PSFX parameter buffers."""
import json,struct,csv,hashlib
from routes import out,src
import psfx_decode,ba2_pack
index={name.lower().replace('/','\\'):data for name,data in ba2_pack.read(out/'Packed/ArcaneConduit_SpellVisuals - Main.ba2') if name.endswith('.psfx')}
jobs={v['id']:v for v in json.loads((out/'jobs.json').read_text()) if not v.get('hazard')}
def params(row):
    blob=index[row['System']]
    assert hashlib.sha256(blob).hexdigest()==row['SHA256']
    tree,_=psfx_decode.decode_blob(blob)
    e=tree['Data']['MinimalEmitterA']['Data'][0]['Data']
    m=e['MinimalInfo']['Data']
    buf={q['Key']:bytes(x%256 for x in q['Value']['Data']['Buffer']['Data']) for q in m['OperationUIDToParameterSetInfo']['Data']}
    def val(uid,fmt='f'):return [round(v,5) for v in struct.unpack_from('<'+fmt,buf[uid])]
    def vec(name):return [round(m[name]['Data'][k],5) for k in 'xyz']
    return dict(loop=tree['Data']['Looping'],rate=round(m['SpawnRate'],3),duration=round(e['EndTime'],4),
        cap=m['UsedMaxParticles'],life=[val(274)[0],val(275)[0]],stretch=bool(buf[281][0]),
        offset=vec('Position'),gravity=vec('Gravity'),size=val(278)[0],lead=val(284)[0],
        lo=val(282,'fff'),hi=val(283,'fff'),start=val(288,'4B'),end=val(289,'4B'))
data={}
for manifest in ('cast-audit.csv','particle-audit.csv'):
  with (out/manifest).open() as f:
    for row in csv.DictReader(f):
        key=row['Spell'];j=jobs[key]
        a=data.setdefault(key,dict(name=j['name'],school=j['school'],theme=row['Motion'],seed=j['seed']%4294967296,layers=[]))
        a['layers'].append(dict(params(row),cast=manifest=='cast-audit.csv'))
assert data.keys()==jobs.keys()
assert all([e['loop'] for e in d['layers']] in ([False],[False,False,True]) for d in data.values())
page=(src/'motion.html').read_text(encoding='utf-8-sig').replace('/*DATA*/{}',json.dumps(data,separators=(',',':')).replace('<','\\u003c'))
(out/'SpellMotion.html').write_text(page,encoding='utf-8')
print('Previewed',len(data),'spells')
