r"""Assemble an Flux creature from the summon_glb_actor.py outputs (generalised assets/ArcaneSummons/golem.py).

    python summon_creature_stage.py assemble FluxGraniteGolem [--head C_Head] [--glb-stem StoneGolem]

Reads  Build/FluxCreatures/<Name>/{Actor,Bank,Bake}
Writes Build/FluxCreatures/<Name>/Data/...  (a Data mirror for the FluxSummons archives):
  Meshes/Actors/<Name>/CharacterAssets/skeleton.{rig,nif}   (skeleton via creature_scaffold: COM sphere + QuadrupedC
                                                              capsules, then actor_hitboxes: per-bone hit hulls and
                                                              movement capsules sized from the mesh)
  Meshes/Actors/<Name>/Mesh/<Name>_Body/<Name>_Body.nif + geometries\*.mesh
  Meshes/Actors/<Name>/Animations/*.af/.afx                  (every vanilla QuadrupedC slot, from the 15-clip bank)
  Meshes/AnimTextData/{AnimationFileData,DynamicIdleData,AnimationOffsets}/<key>.txt, Tables/Graphs/<Name>_Root.agx,
  GeneratedSubgraphData/<race>.txt
  Materials/FluxCreatures/*.mat, Textures/FluxCreatures/*.dds (from unity2sf, Bake)
Same graph and mapping as the Stone Golem (proven in game): Creature_NonStrafing land graph, QuadrupedC slots.
"""
from __future__ import annotations
import argparse, json, re, sys, shutil
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import anim_textdata as at, anim_offsets_gen as offsets, creature_scaffold as scaffold  # noqa: E402
import actor_hitboxes as ah, nif_collision as nc  # noqa: E402

ROOT = next(p for p in HERE.parents if (p / 'sfpaths.py').is_file())
BUILD = ROOT / 'Build/FluxCreatures'
TEMPLATE = r'Actors\QuadrupedC\Animations'
GRAPH = r'AnimTextData\Tables\Graphs\Creature_NonStrafing.agx'


def action(stem: str) -> str:            # golem.py's slot -> bank clip mapping
    s = stem.lower()
    if 'death' in s or 'knockdown' in s: return 'Death'
    if 'getup' in s: return 'Rise'
    if 'melee' in s: return 'Cast' if 'power' in s else 'Attack'
    if 'firesingle' in s or 'intimidate' in s: return 'Cast'
    if 'turninplace' in s or 'departure' in s:
        return ('Left' if 'left' in s else 'Right') + ('180' if '180' in s else '30' if '30' in s else '')
    if any(x in s for x in ('crit', 'stagger', 'flinch', 'evade', 'dodge')): return 'Hit'
    if 'backward' in s: return 'Back'
    if 'run' in s or 'sprint' in s or 'jog' in s: return 'Run'
    if 'walk' in s: return 'Walk'
    return 'Idle'


def event_data(src: Path, key: str, n: int, old: int) -> bytes:   # golem.py's event retiming
    text = src.read_text(encoding='utf8')
    def time(m):
        tag, value = m.groups()
        f = int(value)
        if f >= 0: f = min(n, round(n * f / max(old, 1)))
        return f'<{tag}>{f}</{tag}>'
    text = re.sub(r'<(frame|start|end)>(-?\d+)</\1>', time, text)
    if key in ('Walk', 'Run', 'Back'):
        steps = [(0, 'SyncRightFoot'), (round(.25 * n), 'FootLeft'), (round(.75 * n), 'FootRight')]
        ev = ''.join(f'<event><frame>{i}</frame><name>{s}</name><payload></payload></event>' for i, s in steps)
        text = re.sub(r'<events>.*?</events>', '<events>' + ev + '</events>', text, flags=re.S)
        text = re.sub(r'<audios>.*?</audios>', '', text, flags=re.S)
    if key in ('Attack', 'Cast'):
        for event, t in [('HitFrame', .5), ('PreHitFrame', .33), ('WeaponSwing', .33)]:
            text = re.sub(r'<frame>\d+</frame>(?=<name>' + event + '</name>)', f'<frame>{round(n * t)}</frame>', text)
    return text.replace('\n', '\r\n').encode('utf8')


KEEP_NODES = {'Root', 'CharacterBumper', 'CharacterController', 'AlwaysOnCharacterBumper'}


def align_skeleton_to_rig(skel: bytes, rig: Path) -> tuple[bytes, dict]:
    """Rewrite the skeleton.nif bone nodes from skeleton.rig (the rig the clips and the skin were made from).

    For ChatGPT GLB rigs (bones not connected) the bridge's skeleton.nif export placed bones elsewhere than
    its skeleton.rig and skin data (C_Head 0.87 m off, 2026-12-14). In the Stone Golem build, which works in
    game, nif and rig agree: same world positions, nif world rows = rig rest rotation transposed. That relation
    is applied here to every rig bone except the root (<name>_mrRigRoot, Root) and the scaffold's controller nodes.
    """
    import struct
    import numpy as np
    import summon_gaits as eg
    import creature_collision as cc
    names, parents, bind, rest = eg.rig_frames(eg.api, rig)
    rigw = {n: np.array(rest[i]) for i, n in enumerate(names)}
    nif = nc.NifFile(skel)
    nodes = {i: nc.Node.parse(b) for i, (t, b) in enumerate(nif.blocks) if t == 'NiNode'}
    parent = {c: i for i, n in nodes.items() for c in n.children if c in nodes}
    idx = {cc._node_name(nif, nif.blocks[i][1]): i for i in nodes}
    world = cc._world(nif)
    target = {}
    for n, i in idx.items():
        if n in rigw and n not in KEEP_NODES and not n.endswith('_mrRigRoot'):
            m = rigw[n]
            target[i] = (m[:3, 3].copy(), m[:3, :3].T.copy())
    moved = 0
    # local = world relative to the parent's (possibly rewritten) world
    for i in nodes:
        if i not in parent:
            continue
        tw, rw = target.get(i, (None, None))
        if tw is None:
            continue
        pi = parent[i]
        pt, pr = target.get(pi, (world[cc._node_name(nif, nif.blocks[pi][1])][1], world[cc._node_name(nif, nif.blocks[pi][1])][2]))
        lr = rw @ pr.T
        lt = (tw - pt) @ pr.T
        node = nodes[i]
        mid = bytearray(node.middle)
        struct.pack_into('<3f', mid, 8, *lt)
        struct.pack_into('<9f', mid, 20, *lr.reshape(-1))
        node.middle = bytes(mid)
        nif.blocks[i] = ('NiNode', node.encode())
        moved += 1
    # children of rewritten nodes that are not rig bones keep their local transforms (they follow).
    out = nif.encode()
    w2 = cc._world(nc.NifFile(out))
    err = max(float(np.abs(w2[n][1] - rigw[n][:3, 3]).max()) for n in idx if n in rigw and n not in KEEP_NODES and not n.endswith('_mrRigRoot'))
    return out, {'rewritten': moved, 'max_pos_error_m': round(err, 6)}


def skin_from_skeleton(body: bytes, skel: bytes) -> tuple[bytes, dict]:
    """Rewrite every BSSkin::BoneData from the (rig-aligned) skeleton.nif bone frames.

    The bridge writes skin transforms from Blender bone axes; the rig and skeleton.nif use the bridge's own
    axis convention. On GLB rigs with arbitrary bone rolls the two disagree per bone (same positions, rotated
    frames), so clips would deform the mesh wrongly. The skin -> bone transform is set to the inverse of the
    bone's world transform (row vectors: local = v @ Ax.T - T @ Ax.T), the relation that holds exactly in the
    Stone Golem build (works in game); each bone's bound sphere centre is carried into the new frame.
    """
    import struct
    import numpy as np
    import creature_collision as cc
    W = cc._world(nc.NifFile(skel))
    nif = nc.NifFile(body)
    attaches = [i for i, (t, _b) in enumerate(nif.blocks) if t == 'SkinAttach']
    datas = [i for i, (t, _b) in enumerate(nif.blocks) if t == 'BSSkin::BoneData']
    assert len(attaches) == len(datas)
    for ai, di in zip(attaches, datas):
        names = ah._skin_names(bytes(nif.blocks[ai][1]))
        b = bytearray(nif.blocks[di][1])
        (n,) = struct.unpack_from('<I', b, 0)
        assert n == len(names)
        for k, nm in enumerate(names):
            o = 4 + k * 68
            cx, cy, cz, rad = struct.unpack_from('<4f', b, o)
            R = np.array(struct.unpack_from('<9f', b, o + 16)).reshape(3, 3)
            t = np.array(struct.unpack_from('<3f', b, o + 52))
            centre_mesh = (np.array([cx, cy, cz]) - t) @ np.linalg.inv(R)
            _i, T, Ax = W[nm]
            R2 = Ax.T
            t2 = -T @ Ax.T
            c2 = centre_mesh @ R2 + t2
            struct.pack_into('<4f', b, o, *c2, rad)
            struct.pack_into('<9f', b, o + 16, *R2.reshape(-1))
            struct.pack_into('<3f', b, o + 52, *t2)
        nif.blocks[di] = ('BSSkin::BoneData', b)
    return nif.encode(), {'shapes': len(datas)}


def assemble(name: str, head: str, glb_stem: str, race_id: str) -> dict:
    work = BUILD / name
    base, bank, bake, data = work / 'Actor', work / 'Bank', work / 'Bake', work / 'Data'
    if data.exists():
        shutil.rmtree(data)
    folder = 'Actors\\' + name
    path = folder + r'\Animations'
    rootgraph = rf'AnimTextData\Tables\Graphs\{name}_Root.agx'
    source = ROOT / 'Data/Meshes/Actors/Burrowback'
    dest = data / 'Meshes' / folder
    files: list[str] = []

    def put(p: Path, b: bytes):
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(b)
        files.append(str(p.relative_to(data)))

    rig = base / 'Meshes' / folder / 'CharacterAssets/skeleton.rig'
    put(dest / 'CharacterAssets/skeleton.rig', rig.read_bytes())
    skel, info = scaffold.build((base / 'skeleton_bones.nif').read_bytes(), head=head, van=scaffold.vanilla_skeleton())
    skel, aligned = align_skeleton_to_rig(skel, rig)
    info = {**info, 'aligned': aligned}
    rel = Path('Meshes') / folder / 'Mesh' / (name + '_Body') / (name + '_Body.nif')
    parts = sorted((base / rel.parent / 'parts').glob('*.nif'))
    assert parts, 'no exported body parts'
    import kitten_part_merge as kpm
    raw = parts[0].read_bytes()
    for p in parts[1:]:
        raw, _added = kpm.merge(raw, p.read_bytes())
    raw, _skin = skin_from_skeleton(raw, skel)
    put(data / rel, raw)
    geoms = re.findall(rb'[a-f0-9]{20}\\[a-f0-9]{20}', raw)
    assert geoms, 'body names no geometry'
    for g in geoms:
        r = Path('geometries') / (g.decode() + '.mesh')
        put(data / r, (base / r).read_bytes())
    # Hit hulls per bone + movement capsules sized from this mesh.
    skel, hit = ah.build(skel, [raw], ah.Assets([base]))
    put(dest / 'CharacterAssets/skeleton.nif', skel)
    mats = re.findall(rb'Materials\\[^\x00]+?\.mat', raw)
    for m in set(mats):
        src = bake / m.decode().replace('\\', '/')
        assert src.is_file(), f'missing material {src}'
        put(data / m.decode().replace('\\', '/'), src.read_bytes())
    for p in (bake / 'Textures').rglob('*.dds'):
        if p.name.lower().startswith(glb_stem.lower() + '_'):
            put(data / p.relative_to(bake), p.read_bytes())
    van = at.Vanilla()
    old, = van.keys_for(TEMPLATE)
    key = at.data_key(path, GRAPH)
    def table(k): return van.read(f'{at.ATD}{k}/{old}.txt')
    def write_table(k, b): put(data / 'Meshes/AnimTextData' / at.KEYED_OUT[k] / f'{key}.txt', b)
    rootblob = van.read(at.ROOT_GRAPH)
    assert rootblob.count(TEMPLATE.encode()) == 2
    put(data / 'Meshes' / rootgraph, rootblob.replace(TEMPLATE.encode(), path.encode()).replace(b'Creature_Root', (name + '_Root').encode()))
    frames = {p.stem: offsets.root_track(rig, p)[0] for p in bank.glob('*.af')}
    mapping = {}
    rows = table('animationfiledata').decode('latin1').splitlines()
    assert int(rows[3]) == len(rows) - 4
    for line in rows[4:]:
        rel = Path(line).relative_to(TEMPLATE)
        src = source / 'Animations' / rel
        if 'Additive' in src.with_suffix('.afx').read_text():
            continue
        move = action(src.stem)
        old_n = offsets.root_track(source / 'CharacterAssets/skeleton.rig', src)[0]
        dst = dest / 'Animations' / rel
        put(dst, (bank / (move + '.af')).read_bytes())
        put(dst.with_suffix('.afx'), event_data(src.with_suffix('.afx'), move, frames[move], old_n))
        mapping[str(rel)] = move
    for k in ['animationfiledata', 'dynamicidledata']:
        blob = at.rewrite_text(table(k), TEMPLATE, path, old, key)
        if k == 'animationfiledata':
            valid = [path + '\\' + r for r in mapping]
            blob = ('\n'.join([*rows[:2], str(key), str(len(valid)), *valid]) + '\n').encode('latin1')
        write_table(k, blob)
    blob, stats = offsets.build_from_template(table('animationoffsets'), GRAPH, [(TEMPLATE, path)], offsets.LooseResolver(data / 'Meshes'))
    assert not stats['dropped'], stats
    write_table('animationoffsets', blob)
    put(data / 'Meshes/AnimTextData/GeneratedSubgraphData' / (race_id + '.txt'), at.SUBGRAPH_HEADER)
    rep = {'name': name, 'slots': len(mapping), 'files': len(files), 'offsets': stats, 'scaffold': info,
           'hitboxes': hit.get('bodies'), 'movement': hit.get('movement'), 'mesh': hit.get('mesh'),
           'anim_path': path, 'root_graph': rootgraph, 'graph': GRAPH, 'key': key}
    (work / 'assemble.json').write_text(json.dumps({**rep, 'mapping': mapping, 'files': files}, indent=1))
    return rep


SPEC = ROOT / 'ArcaneConduit/assets/SummonCreatures/creatures.json'


def _fid(x: str) -> int:
    return int(x, 16)


def _rename_subs(rec, old: str, new: str) -> None:
    pairs = [(old.encode(), new.encode()), (old.lower().encode(), new.lower().encode())]
    for sub in rec.subs:
        for a, b in pairs:
            if a in sub.data:
                sub.data = sub.data.replace(a, b)
    rec.sync()


def _set_ref(rec, tag: bytes, fid: int) -> None:
    import struct
    rec.set_sub(tag, struct.pack('<I', fid))


def _zs(text: str) -> bytes:
    return text.encode('latin1') + b'\0'


def build_records(doc, spec: dict) -> tuple[list, list[str]]:
    """New records (to inject) and in-place edits (done on doc) for every creature in the spec."""
    import copy, struct
    e = doc.by_edid()
    tpl = spec['template']
    new, notes = [], []

    def clone(edid_src: str, edid_new: str, fid: int, old_name: str, new_name: str):
        r = copy.deepcopy(e[edid_src])
        r._raw = None
        r._raw_payload = None
        r.form_id = fid
        _rename_subs(r, old_name, new_name)
        r.set_sub(b'EDID', _zs(edid_new))
        return r

    for name, c in spec['creatures'].items():
        ids = {k: _fid(v) for k, v in c['ids'].items()}
        race = clone(tpl['race'], 'Arc_Race_' + name, ids['race'], tpl['actor'], name)
        race.set_sub(b'FULL', _zs(c['title']))
        if c['mode'] == 'new':
            arma = clone(tpl['arma'], 'Arc_ARMA_' + name, ids['arma'], tpl['actor'], name)
            _set_ref(arma, b'RNAM', ids['race'])
            armo = clone(tpl['armo'], 'Arc_ARMO_' + name, ids['armo'], tpl['actor'], name)
            _set_ref(armo, b'RNAM', ids['race']); _set_ref(armo, b'MODL', ids['arma'])
            armo.set_sub(b'FULL', _zs(c['title']))
            npc = clone(tpl['npc'], 'Arc_NPC_' + name, ids['npc'], tpl['actor'], name)
            _set_ref(npc, b'RNAM', ids['race'])
            npc.set_sub(b'FULL', _zs(c['title']))
            _set_ref(race, b'WNAM', ids['armo'])
            new += [race, arma, armo, npc]
            notes.append(f'{name}: new race/skin/npc {c["ids"]}')
        else:
            rp = c['replace']
            old = {k: e[v] for k, v in rp.items()}
            keep = c.get('keep_old_as')
            if keep:                                          # copy the originals before they are repointed
                kid = {k: _fid(v) for k, v in keep['ids'].items()}
                ka = copy.deepcopy(old['arma']); ka._raw = ka._raw_payload = None; ka.form_id = kid['arma']
                ka.set_sub(b'EDID', _zs('Arc_ARMA_' + keep['edid']))
                ko = copy.deepcopy(old['armo']); ko._raw = ko._raw_payload = None; ko.form_id = kid['armo']
                ko.set_sub(b'EDID', _zs('Arc_ARMO_' + keep['edid'])); _set_ref(ko, b'MODL', kid['arma'])
                ko.set_sub(b'FULL', _zs(keep['title']))
                kn = copy.deepcopy(old['npc']); kn._raw = kn._raw_payload = None; kn.form_id = kid['npc']
                kn.set_sub(b'EDID', _zs('Arc_NPC_' + keep['edid'])); _set_ref(kn, b'WNAM', kid['armo'])
                kn.set_sub(b'FULL', _zs(keep['title']))
                new += [ka, ko, kn]
                notes.append(f'{keep["edid"]}: copy of {rp["npc"]} with its original race and skin {keep["ids"]}')
            old['arma'].set_sub(b'MOD2', _zs(rf'Actors\{name}\Mesh\{name}_Body\{name}_Body.nif'))
            _set_ref(old['arma'], b'RNAM', ids['race'])
            _set_ref(old['armo'], b'RNAM', ids['race'])
            _set_ref(old['npc'], b'RNAM', ids['race'])
            old['npc'].set_sub(b'FULL', _zs(c['title']))
            old['armo'].set_sub(b'FULL', _zs(c['title']))
            _set_ref(race, b'WNAM', old['armo'].form_id)
            new.append(race)
            notes.append(f'{name}: new race {c["ids"]["race"]}; {rp["npc"]} / skin repointed to it')
    return new, notes


def spectre_records(doc, spec: dict) -> tuple[list, list[str]]:
    """Own race for the ghost-like NPCs that share the stone golem race (same graph, copied skeleton)."""
    import copy, struct
    sp = spec.get('spectre')
    if not sp:
        return [], []
    e = doc.by_edid()
    fid = _fid(sp['race_id'])
    race = copy.deepcopy(e[sp['from_race']])
    race._raw = race._raw_payload = None
    race.form_id = fid
    old, new = rf"Actors\{sp['from_rig']}\CharacterAssets", rf"Actors\{sp['rig']}\CharacterAssets"
    hit = 0
    for sub in race.subs:
        for a, b in [(old.encode(), new.encode()), (old.lower().encode(), new.lower().encode())]:
            if a in sub.data:
                sub.data = sub.data.replace(a, b)
                hit += 1
    race.sync()
    assert hit, 'race names no skeleton path'
    race.set_sub(b'EDID', _zs(sp['race_edid']))
    race.set_sub(b'FULL', _zs(sp['title']))
    for name in sp['npcs']:
        npc = e['Arc_NPC_' + name]
        _set_ref(npc, b'RNAM', fid)
        armo = e['Arc_ARMO_' + name]
        arma = e['Arc_ARMA_' + name]
        _set_ref(armo, b'RNAM', fid)
        _set_ref(arma, b'RNAM', fid)
    return [race], [f"{sp['race_edid']} {sp['race_id']}: {', '.join(sp['npcs'])} moved off {sp['from_race']}"]


def rig_collision(main: dict, spec: dict, assets_src: list[Path]) -> dict:
    """Hit bodies / ghost pass over every rig in the merged Main archive (spec['rigs'], spec['spectre'])."""
    import actor_hitboxes as ah
    assets = ah.Assets(assets_src)
    rep = {}

    def key(rig):
        return rf'meshes\actors\{rig}\characterassets\skeleton.nif'.lower()

    def body(rel):
        k = ('meshes\\actors\\' + rel).lower()
        return main[k][1]

    jobs = {k: v for k, v in spec.get('rigs', {}).items() if not k.startswith('_')}
    sp = spec.get('spectre')
    if sp:
        for kind in ['nif', 'rig']:
            src = key(sp['from_rig'])[:-3] + kind
            dst = key(sp['rig'])[:-3] + kind
            main[dst] = (rf"Meshes\Actors\{sp['rig']}\CharacterAssets\skeleton.{kind}", main[src][1])
        main[key(sp['rig'])] = (main[key(sp['rig'])][0], ah.strip_hitboxes(main[key(sp['rig'])][1]))
        sub = rf"meshes\animtextdata\generatedsubgraphdata\{sp['from_race']}.txt".lower()
        if sub in main:
            main[sub.replace(sp['from_race'].lower(), sp['race_edid'].lower())] = (
                rf"Meshes\AnimTextData\GeneratedSubgraphData\{sp['race_edid']}.txt", main[sub][1])
        jobs[sp['rig']] = {'bodies': [rf"{sp['from_rig']}\Mesh\{n}_Body\{n}_Body.nif" for n in sp['npcs']],
                           'hulls': True, 'ghost': True}
    for rig, job in jobs.items():
        k = key(rig)
        name, raw = main[k]
        r = {}
        if job.get('hulls'):
            raw = ah.strip_hitboxes(raw)
            raw, info = ah.build(raw, [body(b) for b in job['bodies']], assets)
            r['bodies'] = info['bodies']
            r['movement'] = info.get('movement')
        if job.get('ghost'):
            raw, g = ah.ghost(raw)
            r['ghost'] = {n: v for n, v in g.items() if n in ah.MOVEMENT or n == 'COM'}
            r['ghost_hits'] = sum(1 for n in g if n not in ah.MOVEMENT and n != 'COM')
        main[k] = (name, raw)
        rep[rig] = r
    return rep


def merge(names: list[str], base_dir: Path, out_dir: Path, archive2: Path, tex_extract: Path) -> dict:
    """FluxSummons.esm + both archives = base build + the assembled creatures."""
    import subprocess, ba2_pack
    from plugin_doc import PluginDocument
    spec = json.loads(SPEC.read_text())
    spec['creatures'] = {k: v for k, v in spec['creatures'].items() if k in names}
    out_dir = out_dir.resolve()                       # Archive2 needs absolute paths
    base_dir, tex_extract = base_dir.resolve(), tex_extract.resolve()
    out_dir.mkdir(parents=True, exist_ok=True)
    doc = PluginDocument.load(base_dir / 'FluxSummons.esm')
    new, notes = build_records(doc, spec)
    sn, snotes = spectre_records(doc, spec)
    new += sn
    notes += snotes
    added = doc.inject_records(new)
    doc.sync_hedr()
    # Keep the next-FormID counter below the claimed FE000E00 block, so the Codex chain (which allocates from
    # it) keeps adding records under 0xE00 instead of after this block.
    import plugin_doc as pd
    below = [i & 0xFFF for i in doc.object_ids() if (i & 0xFFF) < 0xE00]
    pd._patch_hedr(doc.tes4_rec, doc.tes4.record_count, (0xFE << 24) | (max(below) + 1))
    esm = out_dir / 'FluxSummons.esm'
    doc.save(esm)
    from pforge_gate import finish
    finish(esm)
    main = {n.replace('/', '\\').lower(): (n, d) for n, d in ba2_pack.read(base_dir / 'FluxSummons - Main.ba2')}
    texroot = out_dir.parent / 'tex'
    if texroot.exists():
        shutil.rmtree(texroot)
    shutil.copytree(tex_extract, texroot)
    counts = {}
    for name in names:
        data = BUILD / name / 'Data'
        k = 0
        for p in data.rglob('*'):
            if not p.is_file():
                continue
            rel = p.relative_to(data).as_posix()
            if rel.lower().startswith('textures/'):
                dst = texroot / rel
                dst.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(p, dst)
            else:
                key = rel.replace('/', '\\').lower()
                main[key] = (main[key][0] if key in main else rel.replace('/', '\\'), p.read_bytes())
            k += 1
        counts[name] = k
    counts['rigs'] = rig_collision(main, spec, [base_dir / 'FluxSummons - Main.ba2', *(BUILD / n / 'Data' for n in names)])
    ba2_pack.write(sorted(main.values(), key=lambda e: e[0].lower()), out_dir / 'FluxSummons - Main.ba2')
    folders = [d for d in texroot.iterdir() if d.is_dir()]
    r = subprocess.run([str(archive2), ','.join(str(f) for f in folders), f'-c={out_dir / "FluxSummons - Textures.ba2"}',
                        f'-r={texroot}', '-f=DDS', '-q'], capture_output=True, text=True)
    assert r.returncode == 0, r.stdout + r.stderr
    return {'records_added': added, 'notes': notes, 'files': counts, 'main_files': len(main)}


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = ap.add_subparsers(dest='cmd', required=True)
    a = sub.add_parser('assemble')
    a.add_argument('name')
    a.add_argument('--head', default='C_Head')
    a.add_argument('--glb-stem', required=True)
    a.add_argument('--race', required=True, help='race EditorID (GeneratedSubgraphData file name)')
    m = sub.add_parser('merge', help='ESM + archives = base build + the named assembled creatures')
    m.add_argument('names', nargs='+')
    m.add_argument('--base', type=Path, required=True, help='folder with the base FluxSummons.esm and both BA2s')
    m.add_argument('--tex', type=Path, required=True, help='Archive2 extract of the base textures BA2')
    m.add_argument('--out', type=Path, required=True)
    args = ap.parse_args(argv)
    if args.cmd == 'assemble':
        rep = assemble(args.name, args.head, args.glb_stem, args.race)
    else:
        rep = merge(args.names, args.base, args.out, ROOT / 'Tools/Archive2/Archive2.exe', args.tex)
    print(json.dumps(rep, indent=1, default=str))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
