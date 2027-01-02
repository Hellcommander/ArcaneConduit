"""Generate a loose local compatibility overlay above Aetherguard and animation mods."""
from pathlib import Path
from xml.etree import ElementTree as ET
import argparse
import re
import graphs as g
import check_graphs
from rig import GAME, WORK, melee

PREFIX='meshes/animtextdata/'
BANKS=('animeventinfo','clipgeneratordata','animationoffsets','animationfiledata')
ARCHIVE='ArcaneConduit-Aetherguard - Main.ba2'

class Sources:
    """Resolve same-path conflicts in explicit low-to-high priority order."""
    def __init__(self,base,paths):
        self.base=base
        self.mods={}
        for source in paths:
            if not source.exists():
                raise FileNotFoundError(source)
            if source.is_dir():
                entries={p.relative_to(source).as_posix().lower():p for p in
                         (source/PREFIX).rglob('*') if p.is_file()}
            else:
                archive=g.dw.Archive(source)
                entries={k:archive for k in archive.files if k.startswith(PREFIX)}
            if not entries:
                print('No AnimTextData changes in',source.name)
            for k,value in entries.items():
                if '..' in k.split('/') or ':' in k:
                    raise ValueError('Invalid animation path '+k)
                if k in self.mods:
                    print('Winning override',k,source.name)
                self.mods[k]=value
        self.files=dict.fromkeys([*base.files,*self.mods])

    def read(self,k):
        if k not in self.mods:
            return self.base.read(k)
        src=self.mods[k]
        return src.read_bytes() if isinstance(src,Path) else src.read(k)

def with_mirror(raw,graph):
    if graph.startswith('npc'):
        return raw
    tree=ET.fromstring(raw)
    nodes=tree.findall('node')
    if any(n.findtext('property_sheet/row/prop[2]/value')=='DW_OffhandMirror' for n in nodes):
        return raw
    # Some overhauls replace a graph reference with a named embedded state
    # machine. Wrap its output, retaining the mod's machine and transitions.
    ref=next(name for file,name,_ in g.dw.PATCHES if file.lower()==graph)
    matches=[]
    for i,node in enumerate(nodes,1):
        name=node.findtext('property_sheet/row/prop[2]/value') or ''
        if ((node.findtext('node_type')=='NT_GRAPH_REF' and name.lower()==ref.lower()) or
            (node.findtext('node_type')=='NT_STATE_MACHINE_EMBEDDED' and
             name.lower().split()[-1:]==[ref.lower()])):
            matches.append(i)
    if len(matches)!=1:
        raise ValueError(f'{graph} requires a unique {ref} output, found {matches}')
    index=matches[0]
    links=[link for n in nodes for link in n.findall('input/link')
           if link.findtext('node')==str(index) and link.findtext('output')=='0']
    if not links:
        raise ValueError('Unconnected weapon action in '+graph)
    for link in links:
        link.find('node').text=str(len(nodes)+2)
    at=list(tree).index(nodes[-1])+1
    tree.insert(at,ET.fromstring(g.dw.mirror_node('\n',index,580,310)))
    tree.insert(at+1,ET.fromstring(g.dw.switch_node('\n',index,len(nodes)+1,810,310)))
    return ET.tostring(tree,short_empty_elements=False)

def merge_graph(raw,graph,templates):
    if b'Aetherguard_' in raw:
        raise ValueError('Select the original mod graph before Aetherguard for '+graph)
    root=ET.fromstring(raw)
    original=root.findall('node')
    result=g.patch(with_mirror(raw,graph),graph,*templates)
    nodes=ET.fromstring(result).findall('node')
    live=check_graphs.reachable(nodes)
    assert check_graphs.reachable(original)<=live
    assert set(range(len(original)+1,len(nodes)+1))<=live
    # Only outgoing node references may change in mod-owned nodes.
    for before,after in zip(original,nodes):
        for link in after.findall('input/link'):
            destination=int(link.findtext('node'))
            while destination>len(original):
                destination=int(nodes[destination-1].findtext('input/link/node'))
            link.find('node').text=str(destination)
        assert ET.tostring(before)==ET.tostring(after),(graph,before.findtext('guid'))
    return result

def merge_events(raw,stage):
    tree=ET.fromstring(raw)
    table=tree.find('table')
    names={r.findtext('name0').lower():r for r in table.findall('entry')}
    for row in ET.fromstring(stage.read(melee.g.TABLE)).iter('entry'):
        name=row.findtext('name0').lower()
        if name not in names:
            table.append(row)
        elif name.startswith('aetherguard_'):
            raise ValueError('Remove previous Aetherguard event overlay before merging')
    return ET.tostring(tree,short_empty_elements=False)

def compose(paths,*,sources=None,stage=None):
    if stage is None:
        stage=g.dw.Archive(WORK/'Stage/Data'/ARCHIVE)
    installed={r.findtext('name0') for r in ET.fromstring(stage.read(melee.g.TABLE)).iter('entry')}
    if not set(g.events())<=installed:
        raise ValueError('Rebuild the base Aetherguard package before merging')
    if sources is None:
        sources=Sources(g.dw.Archive(GAME/'Data/Starfield - Animations.ba2'),paths)
    # Use the actual staged graph reference and layer as templates.
    nodes=ET.fromstring(stage.read(melee.GRAPHS+'player_melee.agx')).findall('node')
    templates=nodes[-2:]
    out={}
    for graph in g.roots:
        key=melee.GRAPHS+graph
        if key in sources.mods:
            out[key]=merge_graph(sources.read(key),graph,templates)
    if melee.g.TABLE in sources.mods:
        out[melee.g.TABLE]=merge_events(sources.read(melee.g.TABLE),stage)
    for group in g.groups:
        if melee.GRAPHS+group.lower()+'.agx' in sources.mods:
            raise ValueError('Conflicting Aetherguard subgraph '+group)
    touched={k for k in sources.mods if any(k.startswith(PREFIX+d+'/') for d in BANKS)}
    if touched:
        # Rebuild using the winning original data, including extra banks added
        # by a mod. Keep every existing record before Aetherguard's additions.
        delta={}
        g.extra_banks(delta,sources,g.dw.Archive(GAME/'Data'/g.dw.ARCHIVE),g.groups[g.REACTION])
        class Combined:
            files=stage.files
            def read(self,k):
                return delta[k] if k in delta else stage.read(k)
        check_graphs.verify(Combined(),sources)
        # A changed offset bank may also change its list, even when the
        # provider supplied only one half. Publish both from the same build.
        pairs={'animationoffsets':'animationfiledata','animeventinfo':'clipgeneratordata'}
        for left,right in pairs.items():
            for key in list(touched):
                for a,b in ((left,right),(right,left)):
                    if '/'+a+'/' in key:
                        other=key.replace('/'+a+'/','/'+b+'/')
                        if other in delta:
                            touched.add(other)
        for k in touched:
            if k in delta:
                out[k]=delta[k]
            elif k in stage.files:
                raise ValueError('Cannot identify graph for '+k)
            elif '/animationfiledata/' in k and k.replace('animationfiledata','animationoffsets') not in sources.files:
                raise ValueError('Missing offset bank for '+k)
        for key in out:
            if '/animationoffsets/' in key:
                before=melee.offsets.parse(sources.read(key))
                after=melee.offsets.parse(out[key])
                assert before['tags']==after['tags'][:len(before['tags'])]
                listing=key.replace('animationoffsets','animationfiledata')
                assert listing in out or listing in stage.files,'Missing animation file list for '+key
    return out

def write(label,paths):
    if not re.fullmatch('[A-Za-z0-9_-]+',label):
        raise ValueError('Supply an alphanumeric patch name')
    out=compose(paths)
    dest=WORK/'Compatibility'/label
    if not out:
        print('No shared graph, event or bank files require a patch')
        return
    if dest.exists():
        raise FileExistsError('Choose an unused output name to avoid stale files: '+str(dest))
    for k,v in out.items():
        path=dest/k
        path.parent.mkdir(parents=True,exist_ok=True)
        path.write_bytes(v)
        assert path.read_bytes()==v
    print('Verified',len(out),'loose overrides in',dest)

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('label')
    parser.add_argument('sources',nargs='+',type=Path,help='Mod roots or general BA2 archives, winning provider last')
    args=parser.parse_args()
    write(args.label,args.sources)
