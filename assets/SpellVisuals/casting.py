"""Short, non-looping actor effects. Keep form numbers independent of catalog order."""
from routes import src,out,root
from particles import author,template,tune
from sfplugin import Record,Sub
import json,struct,csv,hashlib,random
import psfx_decode as pd,psfx_encode as pe

def cast_path(tag):
    return fr'particles\arcaneconduit\runes\{tag}_cast.psfx'

def jobs():
    return [j for j in json.loads((out/'jobs.json').read_text()) if not j.get('hazard')]

def release(j):
    p=tune(j,0)
    rng=random.Random(j['seed']^0x91ad)
    spread=rng.uniform(.38,.83)
    guard=j['group'] in ('shield','mend','gate','clock','cage','orbit')
    if guard:
        low=[-spread,-spread,.38]
        high=[spread,spread,1.34]
        offset=[0.,0.,.28]
    else:
        low=[-spread*.44,.44,-.12]
        high=[spread*.44,1.37,.55]
        offset=[.18,.37,.83]
    p.update(duration=rng.uniform(.105,.165),rate=rng.uniform(34,47),life=rng.uniform(.21,.34),
             gravity=.35 if guard else -.58,scale=rng.uniform(.052,.115),offset=offset,
             low=low,high=high,limit=8,loop=False,stretch=not guard)
    p['start'][3]=.43 if guard else .35
    return p

def build():
    table=src/'cast_ids.json'
    ids=json.loads(table.read_text()) if table.exists() else {}
    specs=jobs()
    for key in sorted(j['id'] for j in specs):
        if key not in ids:ids[key]=max(ids.values(),default=0xbff)+1
    assert len(set(ids.values()))==len(ids) and min(ids.values())>=0xc00 and max(ids.values())<=0xffe
    table.write_text(json.dumps(ids,indent=2))
    tree,decoder=pd.decode_blob(template.read_bytes())
    rows=[];seen=set()
    for j in specs:
        key=j['id']
        path=cast_path(j['tag'])
        p=release(j)
        blob=author(tree,decoder,j['tag']+'_cast',p)
        digest=hashlib.sha256(blob).hexdigest()
        assert digest not in seen
        seen.add(digest)
        (out/path).parent.mkdir(parents=True,exist_ok=True)
        (out/path).write_bytes(blob)
        rows.append([key,path,p['theme'],p['loop'],round(p['rate'],2),round(p['life'],3),p['limit'],digest])
    with (out/'cast-audit.csv').open('w',newline='') as f:
        writer=csv.writer(f)
        writer.writerow(['Spell','System','Motion','Loop','Rate','Max life','Cap','SHA256'])
        writer.writerows(rows)
    print(len(rows),'cast systems')

def shaders(records):
    ids=json.loads((src/'cast_ids.json').read_text())
    base=records['Arc_EFSH_MatFrost']
    component=records['Arc_Hazd_HorrorEye']
    assert base.signature==b'EFSH' and base.flags==0
    for j in sorted(jobs(),key=lambda j:ids[j['id']]):
        key=j['id']
        path=cast_path(j['tag'])
        assert (out/path).exists()
        tree,decoder=pd.decode_blob(component.sub(b'PTCL'))
        item,=tree['Data']['Defines']['Data']
        att=item['Data']['Attachment']['Data']
        att.update(ParticleSystemPath=path,AttachType='AttachPositionAndRotationFromNode',
                   PrewarmTime=0.,ForceStopOnDetach=False)
        ptcl=pe.encode_tree(tree,decoder)
        check,_=pd.decode_blob(ptcl)
        assert pe.ptcl_paths(check)==[path] and not check['_meta']['errors']
        rec=Record(b'EFSH',0xfe000000+ids[key],0,base.version,base.payload)
        rec.set_sub(b'EDID',('Arc_EFSH_Cast_'+key).encode()+b'\0')
        rec.subs[1:1]=[Sub(b'BFCB',component.sub(b'BFCB')),Sub(b'PTCL',ptcl),Sub(b'BFCE',b'')]
        rec.sync()
        yield rec

if __name__=='__main__':build()
