"""Validate ModBot poses in local joint space. Actor motion alone cannot pass."""
import sys,json,math
from pathlib import Path
d=Path(__file__).resolve().parent
required={s['name']:s['ref'] for s in json.loads((d/('pact_probe.json' if '--pact' in sys.argv else 'motion_probe.json')).read_text())['steps'] if s['do']=='probe'}
bones={'Head','Spine','Pelvis'}|{s+'_'+b for s in 'LR' for b in ('Arm','Forearm','Hand','Thigh','Shin','Foot')}
def valid(a,n):
    return isinstance(a,list) and len(a)==n and all(isinstance(v,(float,int)) and math.isfinite(v) for v in a)
def check(result):
    errors=[]
    if result.get('status') not in ('pass','passed') or result.get('failed') or result.get('aborted'):errors.append('ModBot run failed')
    seen=set()
    refs={}
    samples={}
    for step in result.get('steps',[]):
        label=step.get('name')
        if label not in required:continue
        name=required[label]
        if label in seen:errors.append(label+' repeated')
        seen.add(label)
        p=step.get('data',{}).get('probe',{})
        if step.get('status')!='pass' or not p.get('found') or not p.get('has_3d') or any(p.get(k) for k in ('dead','deleted','disabled')):
            errors.append(label+' missing or inactive')
        if p.get('base_edid')!='Arc_NPC_'+name or not p.get('form') or refs.setdefault(name,p['form'])!=p['form']:
            errors.append(label+' changed actor')
        def visible(l):
            r=l.get('bound_r') or 0
            return l.get('name','').lower().startswith((name+'_Body').lower()) and not l.get('hidden',True) and not l.get('hidden_path',True) and math.isfinite(r) and r>0 and valid(l.get('bound_c'),3) and valid(p.get('pos'),3) and math.dist(l['bound_c'],p['pos'])<=r+2.5
        if not any(visible(l) for l in p.get('leaves',[])):errors.append(label+' body missing, detached or hidden')
        nodes={b['name']:b for b in p.get('bones',[]) if b.get('name') in bones}
        if set(nodes)!=bones:errors.append(label+' missing '+str(sorted(bones-set(nodes))))
        for key,b in nodes.items():
            if not valid(b.get('lr'),9) or not valid(b.get('t'),3) or not 0.001<(b.get('s') or 0)<100:
                errors.append(label+' invalid transform '+key)
                continue
            axes=[b['lr'][i:i+3] for i in (0,3,6)]
            if any(abs(sum(x*y for x,y in zip(a,c))-(i==j))>.01 for i,a in enumerate(axes) for j,c in enumerate(axes)):
                errors.append(label+' distorted rotation '+key)
            samples.setdefault((name,key),[]).append(b['lr'])
    errors.extend('Missing '+k for k in sorted(required.keys()-seen))
    if len(set(refs.values()))!=len(set(required.values())):errors.append('Actor reference count mismatch')
    for name in sorted(set(required.values())):
        moved=[]
        for key in bones:
            rows=samples.get((name,key),[])
            if len(rows)==4 and max(math.dist(rows[0],r) for r in rows)>.0025:moved.append(key)
        if len(moved)<2:errors.append(name+' insufficient local motion across four samples')
    return errors
if __name__=='__main__':
    failures=check(json.loads(Path(sys.argv[1]).read_text(encoding='utf-8-sig')))
    if failures:raise SystemExit('\n'.join(failures))
    print('All bodies visible with moving joints')

