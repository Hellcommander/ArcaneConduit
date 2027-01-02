"""Resolve Starfield animation conflicts independently of any gameplay plugin."""
import argparse
from collections import Counter, defaultdict
from hashlib import sha256
import json
from pathlib import Path
import re
import struct
import sys
import tempfile
import xml.etree.ElementTree as ET
import zlib

PREFIX = 'meshes/animtextdata/'
REGISTRY = PREFIX + 'animationoffsets/persistantsubgraphinfoandoffsetdata.txt'
LIST = PREFIX + 'animationfiles.txt'
TABLES = {PREFIX + 'tables/anim_' + kind + '.xtbl' for kind in ('events', 'actions', 'states')}
PAIRS = {'animeventinfo': 'clipgeneratordata', 'animationoffsets': 'animationfiledata'}
VANILLA = 'Starfield - Animations.ba2'
AG = 'arcaneconduit-aetherguard.esm'


def require(ok, message):
    if not ok:
        raise ValueError(message)


def allowed(key):
    return bool(re.fullmatch(r'meshes/animtextdata/(?:[a-z0-9_ -]+/)*[a-z0-9_ -]+\.(?:agx|xtbl|txt)', key)
                and '/fragments/' not in key)


def profile(folder, mods, overwrite):
    def lines(name):
        return (folder / name).read_text(encoding='utf-8-sig').splitlines()
    dirs = []
    for row in reversed(lines('modlist.txt')):
        if row.startswith('+'):
            name = row[1:]
            require(name and Path(name).name == name and name not in ('.', '..'), 'Bad mod name')
            dirs.append(str(mods / name))
    return dict(dirs=dirs, plugins=[r[1:] for r in lines('plugins.txt') if r.startswith('*')],
                overwrite=str(overwrite))


def providers(game, request):
    roots = [game / 'Data', *map(Path, request['dirs']), Path(request['overwrite'])]
    archives, loose = {}, []
    for root in roots:
        if not root.is_dir():
            if root == roots[-1]:
                continue
            raise FileNotFoundError(root)
        if (root / PREFIX).is_dir():
            loose.append(root)
        for path in root.glob('*.ba2'):
            archives[path.name.lower()] = path
    active = []
    for plugin in request['plugins']:
        stem = Path(plugin).stem.lower()
        if stem == 'starfield' or plugin.lower() == AG:
            continue
        for name in sorted(archives):
            if re.fullmatch(re.escape(stem) + r' - (?:main|animations)\d*\.ba2', name):
                active.append(archives[name])
    return active + loose


class Source:
    """Only index AnimTextData. Keep compressed game records lazy."""
    def __init__(self, path):
        self.path = path
        self.files = {}
        if path.is_dir():
            for p in (path / PREFIX).rglob('*'):
                key = p.relative_to(path).as_posix().lower()
                if allowed(key) and p.is_file():
                    self.files[key] = p
            return
        with path.open('rb') as f:
            magic, ver, kind, count, index = struct.unpack('<4sI4sIQ', f.read(24))
            require(magic == b'BTDX', 'Bad BA2 header in ' + str(path))
            if kind != b'GNRL' or not count:
                return
            first = 24 + {2: 8, 3: 12}.get(ver, 0)
            require(first + 36 * count <= index <= path.stat().st_size, 'Bad BA2 index in ' + str(path))
            f.seek(index)
            raw = f.read()
            if b'animtextdata' not in raw.lower():
                return
            pos = 0
            for i in range(count):
                size, = struct.unpack_from('<H', raw, pos)
                pos += 2
                if raw[pos:pos+len(PREFIX)].lower().replace(b'\\', b'/') == PREFIX.encode():
                    key = raw[pos:pos+size].decode('latin1').lower().replace('\\', '/')
                    if allowed(key):
                        self.files[key] = first + 36 * i + 16
                pos += size

    def read(self, key):
        record = self.files[key]
        if isinstance(record, Path):
            return record.read_bytes()
        with self.path.open('rb') as f:
            f.seek(record)
            offset, packed, length = struct.unpack('<QII', f.read(16))
            f.seek(offset)
            data = f.read(packed or length)
        if packed:
            data = zlib.decompress(data)
        require(len(data) == length, 'Incomplete archive entry ' + key)
        return data


def xml(data):
    root = ET.fromstring(data)
    for e in root.iter():
        if not (e.text or '').strip():
            e.text = None
        e.tail = None
    return root


def encode(t):
    return ET.tostring(t, encoding='utf-8', short_empty_elements=False)


def graph(data):
    root = xml(data)
    nodes = root.findall('node')
    ids = [n.findtext('guid') for n in nodes]
    require(ids and all(ids) and len(ids) == len(set(ids)), 'missing or duplicate node GUID')
    # Links are one-based within each graph. Nested machines keep local indices.
    edges = {}
    for guid, node in zip(ids, nodes):
        edges[guid] = []
        for link in node.findall('input/link/node'):
            idx = int(link.text or '0')
            require(1 <= idx <= len(ids), 'invalid graph link')
            link.text = ids[idx-1]
            edges[guid].append(link.text)
    live = set()
    pending = [ids[0]]
    while pending:
        here = pending.pop()
        if here not in live:
            live.add(here)
            pending.extend(edges[here])
    # Independent rewires can form a cycle even when each source is acyclic.
    from graphlib import TopologicalSorter, CycleError
    try:
        TopologicalSorter(edges).prepare()
    except CycleError:
        raise ValueError('cyclic top-level graph links') from None
    return root, ids, dict(zip(ids, nodes)), live


def semantics(node):
    # Editor placement does not affect the runtime pose.
    return tuple(encode(e) for e in node if e.tag not in
                 ('pos_x', 'pos_y', 'expanded_pos_x', 'expanded_pos_y', 'collapsed', 'use_color_2'))


def merge_graph(base, variants):
    original, initial, old, required = graph(base)
    meta = [encode(e) for e in original if e.tag != 'node']
    baseline = {k: semantics(n) for k, n in old.items()}
    edits, selected = {}, {}
    order = []
    # Keep the priority winner's indices stable and append additional GUIDs.
    for raw in reversed(variants):
        root, keys, nodes, live = graph(raw)
        require(initial[0] == keys[0] and old.keys() <= nodes.keys(), 'removed or replaced base nodes')
        require([encode(e) for e in root if e.tag != 'node'] == meta, 'changed graph metadata')
        required.update(live)
        for key, node in nodes.items():
            if key not in selected:
                order.append(key)
                selected[key] = node
            change = semantics(node)
            if change == baseline.get(key):
                continue
            if key in edits:
                require(edits[key] == change, 'competing edits to node ' + key)
            else:
                edits[key] = change
                selected[key] = node
    at = list(original).index(original.find('node'))
    for node in original.findall('node'):
        original.remove(node)
    indices = {k: str(i) for i, k in enumerate(order, 1)}
    for i, key in enumerate(order):
        node = selected[key]
        for link in node.findall('input/link/node'):
            link.text = indices[link.text]
        original.insert(at+i, node)
    result = encode(original)
    _, _, decoded, live = graph(result)
    require(required <= live, 'merge would disconnect an active graph branch')
    require(all(semantics(decoded[k]) == edits.get(k, baseline.get(k)) for k in order),
            'graph round trip changed a connection')
    return result


def merge_table(base, variants):
    def rows(root):
        table = root.find('table')
        require(table is not None and all(e.tag == 'entry' for e in table), 'unknown table layout')
        return table
    def name(row):
        key = row.findtext('name0') or row.findtext('name')
        require(key, 'missing table key')
        return key.casefold()
    root = xml(variants[-1])
    out = rows(root)
    base_rows = list(rows(xml(base)))
    counts = Counter(map(encode, base_rows))
    existing = {name(e) for e in base_rows}
    additions = {}
    for raw in reversed(variants):
        seen = counts.copy()
        for row in rows(xml(raw)):
            data = encode(row)
            if seen[data]:
                seen[data] -= 1
                continue
            k = name(row)
            require(k not in existing and additions.get(k, data) == data, 'competing table row ' + k)
            additions[k] = data
        require(not +seen, 'removed or changed original table rows')
    included = {name(e) for e in out}
    for key, data in additions.items():
        if key not in included:
            out.append(ET.fromstring(data))
    require(Counter(map(encode, out)) == counts + Counter(additions.values()), 'ambiguous table duplicates')
    return encode(root)


def merge_list(key, base, variants):
    if key == REGISTRY:
        names = set().union(*(v.split() for v in [base, *variants]))
        require(all(re.fullmatch(rb'[0-9]+\.txt', n) for n in names), 'unknown offset registration')
        return b'\n'.join(sorted(names, key=lambda n: int(n[:-4]))) + b'\n'
    output = variants[-1].splitlines()
    known = set(x.lower() for x in output)
    initial = set(x.lower() for x in base.splitlines())
    for data in reversed(variants):
        lines = data.splitlines()
        require(initial <= {x.lower() for x in lines}, 'removed original file entries')
        for path in lines:
            if path.lower() not in known:
                known.add(path.lower())
                output.append(path)
    return b'\r\n'.join(output) + b'\r\n'

class Reader:
    def __init__(self, data, version):
        require(data.startswith(version), 'unsupported bank version')
        self.data = data
        self.pos = len(version)

    def take(self, n):
        start = self.pos
        self.pos += n
        require(self.pos <= len(self.data), 'truncated bank')
        return self.data[start:self.pos]

    def number(self):
        return int.from_bytes(self.take(4), 'little')

    def string(self):
        value = self.take(self.take(1)[0])
        require(value.endswith(b'\0'), 'unterminated bank string')
        return value[:-1]


def parse_pair(pair, events):
    binary, text = pair
    v = Reader(binary, b'V4\n' if events else b'V5\n')
    graph_name = v.string()
    header = binary[:v.pos]
    lines = text.splitlines()
    require(len(lines) >= 4, 'truncated file list')
    require(len(lines)-4 == int(lines[3])*(4 if events else 1), 'file list count mismatch')
    items, motions = [], []
    count = v.number()
    if events:
        require(lines[0] == b'V2' and lines[1].lower() == graph_name.lower()
                and count == int(lines[3]), 'event and generator mismatch')
    for i in range(count):
        start = v.pos
        name, target = v.string(), v.string()
        if events:
            v.take(14)
            for _ in range(v.number()):
                v.string()
                v.take(5)
            row = tuple(lines[4+i*4:8+i*4])
            require(row[-1].lower() == target.lower(), 'generator order mismatch')
            items.append((row[0].lower(), binary[start:v.pos], row))
        else:
            items.append((name.lower(), binary[start:v.pos], target.lower()))
    if not events:
        for _ in range(v.number()):
            start = v.pos
            path = v.string().lower()
            v.take(12)
            v.take(16 * v.number())
            v.take(20 * v.number())
            for _ in range(v.number()):
                v.take(4)
                v.string()
            motions.append((path, binary[start:v.pos]))
    require(v.pos == len(binary), 'extra binary bank data')
    return (header, lines[:3]), items, motions, lines[4:] if not events else []


def merge_pair(base, variants, events):
    meta, *original = parse_pair(base, events)
    combined = [list(x) for x in original]
    for pair in reversed(variants):
        header, *parts = parse_pair(pair, events)
        require(header == meta, 'changed bank header')
        for i, rows in enumerate(parts):
            unchanged = len(original[i])
            require(rows[:unchanged] == original[i], 'changed or removed existing bank records')
            key = (lambda row: row[0]) if i < 2 else bytes.lower
            occupied = {key(r): r for r in combined[i]}
            for row in rows[unchanged:]:
                ident = key(row)
                require(ident not in occupied or occupied[ident] == row, 'conflicting bank entry')
                if ident not in occupied:
                    combined[i].append(row)
                    occupied[ident] = row
    items, motions, paths = combined
    binary = meta[0] + struct.pack('<I', len(items)) + b''.join(r[1] for r in items)
    if events:
        lines = [field for _, _, row in items for field in row]
        count = len(items)
    else:
        binary += struct.pack('<I', len(motions)) + b''.join(r[1] for r in motions)
        lines = paths
        count = len(lines)
    text = b'\n'.join([*meta[1], str(count).encode(), *lines]) + b'\n'
    require(parse_pair((binary, text), events) == (meta, *combined), 'bank round trip mismatch')
    return binary, text


def pairs(grouped, vanilla, outputs, history, conflicts):
    for left, right in PAIRS.items():
        for key, sources in grouped.items():
            if key == REGISTRY or not key.startswith(PREFIX + left + '/'):
                continue
            other = key.replace('/'+left+'/', '/'+right+'/')
            if len(sources) < 2 and len(grouped.get(other, [])) < 2:
                continue
            try:
                if grouped.get(other) != sources:
                    if all(len({s.read(k) for s in grouped.get(k, [])}) <= 1 for k in (key,other)):
                        continue
                    raise ValueError('incomplete or split bank pair')
                events = left == 'animeventinfo'
                keys = (other, key) if events else (key, other)
                variants = [tuple(src.read(k) for k in keys) for src in sources]
                if len(set(variants)) == 1:
                    continue
                require(all(k in vanilla.files for k in keys), 'missing vanilla bank pair')
                result = merge_pair(tuple(vanilla.read(k) for k in keys), variants, events)
                if result != variants[-1]:
                    outputs.update(zip(keys, result))
            except (ValueError, struct.error) as exc:
                conflicts[key] = str(exc)
            for k in (key, other):
                if k in grouped:
                    history[k] = [str(s.path) for s in grouped[k]]


def cached_graph(cache, key, base, variants):
    if cache is None:
        return merge_graph(base, variants)
    # Include provider order, game data and merger changes, independent of file dates.
    signature = sha256(key.encode())
    for blob in [Path(__file__).read_bytes(), base, *variants]:
        signature.update(sha256(blob).digest())
    index = cache / 'Graphs' / signature.hexdigest()
    if index.exists():
        expected = index.read_text('ascii')
        if not re.fullmatch('[0-9a-f]{64}', expected):
            raise IOError('invalid graph cache index for ' + key)
        raw = (cache / expected / 'Data' / key).read_bytes()
        if sha256(raw).hexdigest() != expected:
            raise IOError('modified graph cache for ' + key)
        return raw
    data = merge_graph(base, variants)
    publish({key: data}, cache)
    index.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=cache) as tmp:
        pending = Path(tmp) / 'index'
        pending.write_text(sha256(data).hexdigest(), encoding='ascii')
        pending.replace(index)
    return data


def resolve(game, paths, cache=None):
    grouped = defaultdict(list)
    for path in dict.fromkeys(reversed(paths)):
        src = Source(path)
        for k in src.files:
            grouped[k].insert(0, src)
    vanilla = Source(game / 'Data' / VANILLA)
    outputs, history, conflicts = {}, {}, {}
    pairs(grouped, vanilla, outputs, history, conflicts)
    for key, sources in sorted(grouped.items()):
        if key in history:
            continue
        if len(sources) < 2 and key != REGISTRY:
            continue
        variants = [p.read(key) for p in sources]
        history[key] = [str(p.path) for p in sources]
        if len(set(variants)) == 1 and key != REGISTRY:
            continue
        try:
            require(key in vanilla.files, 'no vanilla baseline for this custom file')
            base = vanilla.read(key)
            if key.endswith('.agx'):
                merged = cached_graph(cache, key, base, variants)
            elif key in TABLES:
                merged = merge_table(base, variants)
            elif key in (REGISTRY, LIST):
                merged = merge_list(key, base, variants)
            else:
                raise ValueError('unsupported shared file type')
            if key == REGISTRY and set(merged.split()) == set(variants[-1].split()):
                continue
            if merged != variants[-1]:
                outputs[key] = merged
        except (ValueError, ET.ParseError, struct.error) as exc:
            conflicts[key] = str(exc)
    return outputs, history, conflicts


def publish(outputs, cache):
    # Store immutable per-file outputs. Only the current mapping list goes to MO2.
    result = {}
    for key, data in outputs.items():
        require(allowed(key), 'unexpected output path')
        target = cache / sha256(data).hexdigest() / 'Data' / key
        if not target.exists():
            target.parent.mkdir(parents=True, exist_ok=True)
            with tempfile.TemporaryDirectory(dir=cache) as tmp:
                pending = Path(tmp) / 'pending'
                pending.write_bytes(data)
                pending.replace(target)
        require(target.read_bytes() == data, 'modified cache entry ' + str(target))
        result[key] = str(target)
    return result


def build(game, request, extra=(), cache=None):
    paths = [*providers(game, request), *extra]
    cache = cache or game / 'Build/StarfieldAnimationPatcher/Cache'
    out, history, conflicts = resolve(game, paths, cache)
    outputs = publish(out, cache)
    return dict(status='merged' if outputs else 'unchanged', outputs=outputs,
                sources=history, conflicts=conflicts)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--game', type=Path, default=Path.cwd())
    parser.add_argument('--request', action='store_true')
    parser.add_argument('--profile', type=Path)
    parser.add_argument('--source', type=Path, action='append', default=[])
    parser.add_argument('--mods', type=Path)
    parser.add_argument('--overwrite', type=Path)
    parser.add_argument('--json', action='store_true')
    args = parser.parse_args()
    if args.request:
        req = json.load(sys.stdin)
    elif args.profile:
        instance = args.profile.parent.parent
        req = profile(args.profile, args.mods or instance/'mods', args.overwrite or instance/'overwrite')
    elif args.source:
        req = dict(dirs=[], plugins=[], overwrite=str(args.game/'Build/StarfieldAnimationPatcher/Empty'))
    else:
        parser.error('Supply --profile or --source')
    result = build(args.game, req, args.source)
    if args.request or args.json:
        print(json.dumps(result, indent=2))
    else:
        for key in result['outputs']:
            print('Merged', key)
        for key, reason in result['conflicts'].items():
            print('Kept', result['sources'][key][-1], key, reason)
        print(len(result['outputs']), 'overrides,', len(result['conflicts']), 'priority fallbacks')


if __name__ == '__main__':
    main()
