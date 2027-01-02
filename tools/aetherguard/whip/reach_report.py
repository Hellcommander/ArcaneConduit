"""Check live Spacer damage independently of the ModBot input pass count."""
import json
import re
import sys
from pathlib import Path


def report(folder):
    if not (folder / 'result.json').is_file():
        raise SystemExit(f'Incomplete run {folder.name} has no result.json')
    result = json.loads((folder / 'result.json').read_text(encoding='utf-8-sig'))
    isolated = folder.name.startswith('aetherguard_adaptive_whip_isolated_')
    if result['aborted'] or result['failed'] or result['skipped'] or result['passed'] != (160 if isolated else 117):
        raise ValueError('Incomplete scenario')
    log = (folder / 'MadScience.log').read_text(encoding='utf-8-sig', errors='replace')
    starts = re.findall(r'weap_magitech_whip ag_whip:(\w+) sequence (\d+)', log)
    if len(starts) != 12:
        raise ValueError(f'Expected 12 whip strokes, got {len(starts)}')
    if 'mesh-only stroke' in log or 'Actor 00000014 rejected graph event' in log:
        raise ValueError('Player graph rejection or fallback')
    samples = re.findall(r'WhipProbe\] surfaces=[1-9]\d* bounds=([\d.,-]+) to ([\d.,-]+)', log)
    collapsed = sum(lo == hi for lo, hi in samples)
    print(f'{collapsed} of {len(samples)} logged mesh bounds collapsed at displayed precision')
    if len({seq for _, seq in starts}) != len(starts):
        raise ValueError('Duplicate stroke sequence')
    rows = {s.get('name'): s for s in result['steps']}
    hits = set()
    seen = set()
    lines = ['| View and trial | Attack | Measured before input (m) | HP before | HP after | Mesh event |',
             '|---|---|---:|---:|---:|---|']
    for i, (move, seq) in enumerate(starts):
        view = 'First' if i < 6 else 'Third'
        name = view + str(i)
        if move != ('wave' if i % 6 == 4 else 'crack'):
            raise ValueError(f'Unexpected attack {move} at {name}')
        probe = rows['Target ' + name]['data']['probe']
        if probe['dead'] or not probe['has_3d']:
            raise ValueError('Invalid target at ' + name)
        before, after = (float(rows[key + name]['data']['value']) for key in ('Before ', 'After '))
        distance = probe['distance_to_player']
        victim = int(probe['form'], 16)
        if isolated and (victim in seen or before <= 0):
            raise ValueError('Reused or dead target ' + name)
        seen.add(victim)
        contact = bool(re.search(rf'\[AdaptiveWhip\] {seq} phase=\d+ target={victim:08X} result=', log))
        if isolated:
            accepted = re.findall(rf'\[AdaptiveWhip\] {seq} phase=\d+ target={victim:08X} result=[34] seat=(\d+)', log)
            packets = re.findall(rf'\[WhipDamage\] sequence={seq} target={victim:08X} weapon=\w+ native=([\d.]+) blocked=false stun=false', log)
            contact = bool(accepted and any(float(x)>0 for x in packets))
            if accepted:
                print(name, 'link seats', accepted, 'native damage', packets)
        if contact and after < before:
            hits.add(view)
        lines.append(f'| {name} | {move} | {distance:.2f} | {before:.2f} | {after:.2f} | {contact} |')
    print('\n'.join(lines))
    if samples and collapsed == len(samples):
        raise SystemExit('All sampled surfaces collapsed')
    if hits != {'First', 'Third'}:
        raise SystemExit('Missing matched damage in one or both views')


if __name__ == '__main__':
    report(Path(sys.argv[1]))
