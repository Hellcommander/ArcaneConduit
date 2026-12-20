"""Inspect a ModBot actor_probe result, including the visible skinned body."""
import json,math,sys
from pathlib import Path
def verify(result):
    scenario=json.loads(Path(__file__).with_name('actor_probe.json').read_text())
    required={s['name']:s['ref'] for s in scenario['steps'] if s['do']=='probe'}
    issues=[]
    if result.get('aborted') or result.get('failed') or result.get('status') not in ('pass','passed'):
        issues.append('Scenario did not pass')
    forms={}
    seen=set()
    for step in result['steps']:
        label=step.get('name')
        if label not in required:continue
        name=required[label]
        probe=step.get('data',{}).get('probe',{})
        form=probe.get('form')
        if not form or forms.setdefault(name,form)!=form:
            issues.append(label+' missing or changed reference')
        if label in seen or step.get('status')!='pass' or not probe.get('has_3d') or not probe.get('found'):
            issues.append(label+' failed 3D probe')
        seen.add(label)
        if any(probe.get(k) for k in ('dead','deleted','disabled')):
            issues.append(label+' actor unavailable')
        if probe.get('base_edid')!='Arc_NPC_'+name:
            issues.append(label+' wrong NPC')
        def visible(leaf):
            radius=leaf.get('bound_r') or 0
            if (not leaf.get('name','').lower().startswith((name+'_Body').lower()) or
                leaf.get('hidden',True) or leaf.get('hidden_path',True) or not math.isfinite(radius) or radius<=0):
                return False
            if leaf.get('bound_c') and probe.get('pos'):
                dist=math.dist(leaf['bound_c'],probe['pos'])
                if not math.isfinite(dist) or dist>radius+2.5:return False
            return True
        if not any(visible(leaf) for leaf in probe.get('leaves',[])):
            issues.append(label+' no visible body with valid bounds')
    issues.extend('Missing '+k for k in required.keys()-seen)
    if len(set(forms.values()))!=len(required)//2:issues.append('Unexpected reference count')
    return issues
if __name__=='__main__':
    errors=verify(json.loads(Path(sys.argv[1]).read_text(encoding='utf-8-sig')))
    if errors:raise SystemExit('\n'.join(errors))
    print('All summon bodies attached and visible in both probes')
