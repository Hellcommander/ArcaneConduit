"""Refresh only the generated inventory in the Elin checklist from installed Data."""
from pathlib import Path
from collections import Counter
import argparse, hashlib, re, sys, tempfile, zipfile

project = Path(__file__).resolve().parents[1]
root = project.parent
sys.path.append(str(root / 'SFMAG/tools'))
import ba2_pack
import anim_offsets_gen
from plugin_doc import PluginDocument

tracker = project / 'docs/TODO_ElinSummons.md'
start = '<!-- BEGIN ELIN INVENTORY -->'
end = '<!-- END ELIN INVENTORY -->'


def sub(record, tag):
    return next((s.data for s in record.subs if s.tag == tag), b'')


def value(record, tag):
    return sub(record, tag).rstrip(b'\0').decode().replace('/', '\\').lower()


def topology(raw):
    api = anim_offsets_gen.api()
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / 'skeleton.rig'
        path.write_bytes(raw)
        rig = api._LoadSFBGSSkeletonRigFromFileC(str(path), False)
        if not rig:
            raise ValueError('Cannot decode rig')
        names = []
        parents = []
        for idx in range(api._GetSkeletonRigBoneCountC(rig)):
            b = api._GetSkeletonBoneC(rig, idx, False)
            names.append(api._GetSkeletonBoneNameC(b).decode())
            parents.append(api._GetSkeletonBoneParentIndexC(b))
        if not names or len(set(names)) != len(names):
            raise ValueError('Empty rig or duplicate bone names')
        # Ignore model-specific root names and serialization order.
        labels = [name if 0 <= p < len(names) and p != i else '*' for i,(name,p) in enumerate(zip(names,parents))]
        return tuple(sorted((labels[i], labels[p] if 0 <= p < len(names) else '') for i,p in enumerate(parents)))


def inventory():
    esm = root / 'Data/ElinSummons.esm'
    main = root / 'Data/ElinSummons - Main.ba2'
    records = list(PluginDocument.load(esm).iter_records())
    by_id = {r.form_id:r for r in records}
    bank = {k.lower():v for k,v in ba2_pack.read(main)}
    package = root / 'Build/ElinMotion/ElinMotion-v9-MO2.zip'
    patch = {}
    if package.exists():
        with zipfile.ZipFile(package) as z:
            patch = {k.lower().replace('/', '\\'):z.read(k) for k in z.namelist()}
    def ref(r, tag):
        return by_id[int.from_bytes(sub(r, tag), 'little')]
    rows = []
    layouts = {}
    for npc in records:
        if npc.sig != 'NPC_':
            continue
        race = ref(npc, b'RNAM')
        skin = ref(npc if any(sub(npc,b'WNAM')) else race, b'WNAM')
        addon = ref(skin, b'MODL')
        sk = 'meshes\\' + value(race,b'ANAM')
        rig = sk.removesuffix('.nif') + '.rig'
        body = 'meshes\\' + value(addon,b'MOD2')
        directory = rig.split('\\')[2]
        name = npc.editor_id.removeprefix('Arc_NPC_Elin')
        if rig not in layouts:
            layouts[rig] = topology(bank[rig])
        prefix = 'meshes\\actors\\' + directory + '\\animations\\'
        clips = [k for k in bank if k.startswith(prefix) and k.endswith('.af')]
        refs = re.findall(rb'[0-9a-f]{20}\\[0-9a-f]{20}',bank[body].lower())
        geoms = ['geometries\\'+k.decode()+'.mesh' for k in refs]
        if not geoms or any(k not in bank for k in geoms) or sk not in bank:
            raise ValueError('Missing skeleton or geometry for '+name)
        targets = [k for k in patch if k.endswith('\\'+body.split('\\')[-1])]
        status = '—' if patch else 'No ZIP'
        if targets:
            keys = [sk,rig,body,*geoms,*clips]
            status = 'Alternate' if body not in targets else ('Match' if len(clips)==102 and all(patch.get(k)==bank[k] for k in keys) else 'Review')
        rows.append((name,race.editor_id.removeprefix('Arc_Race_Elin'),rig,directory,body.split('\\')[2],len(clips),status))
    counts = Counter(row[2] for row in rows)
    if not rows or len(set(row[0] for row in rows)) != len(rows):
        raise ValueError('Expected distinct actors')
    def digest(p):
        return hashlib.sha256(p.read_bytes()).hexdigest()[:12]
    lines = [start, '',f'{len(rows)} NPCs use {len(counts)} rig paths and {len(set(layouts.values()))} named bone hierarchies. '
             f'{sum(n==1 for n in counts.values())} NPCs have a rig path to themselves.',
             '',f'Installed file fingerprints (SHA-256 prefixes) are `{digest(esm)}` for the ESM and `{digest(main)}` for the main BA2.', '',
             '| NPC | Race | Rig folder | Users | Bones | Layout | AFs | Body folder | v9 |',
             '|---|---|---|---:|---:|---|---:|---|---|']
    for name,race,rig,directory,folder,n,status in sorted(rows):
        layout = layouts[rig]
        label = hashlib.sha256(repr(layout).encode()).hexdigest()[:6]
        lines.append(f'| {name} | {race} | {directory} | {counts[rig]} | {len(layout)} | {label} | {n} | {folder} | {status} |')
    return '\n'.join(lines+['',end])


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group()
    group.add_argument('--write',action='store_true')
    group.add_argument('--check',action='store_true')
    args = parser.parse_args()
    table = inventory()
    if not (args.write or args.check):
        print(table)
    else:
        text = tracker.read_text(encoding='utf-8')
        if text.count(start)!=1 or text.count(end)!=1 or text.index(start)>=text.index(end):
            raise ValueError('Tracker markers missing or ambiguous')
        updated = text[:text.index(start)]+table+text[text.index(end)+len(end):]
        if args.check and updated != text:
            sys.exit('Installed inventory changed. Review output and refresh with --write.')
        if args.write and updated != text:
            tracker.write_text(updated,encoding='utf-8')
        print(table.splitlines()[2])
