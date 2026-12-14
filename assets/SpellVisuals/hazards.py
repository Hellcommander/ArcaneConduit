"""Build a standalone light plugin. No existing plugin records are overridden."""
import hashlib,json,collections,copy,struct
from routes import root,src,out,inputs,entries,ini,PluginDocument
from sfplugin import Record,write_flat_plugin
from particles import paths as particle_paths
import psfx_encode as pe,psfx_decode as pd
def layers(blob,tag):
    tree,decoder=pd.decode_blob(blob)
    defines=tree['Data']['Defines']
    first,=defines['Data']
    defs=[]
    for path in particle_paths(tag):
        assert (out/path).is_file(),path
        item=copy.deepcopy(first)
        att=item['Data']['Attachment']['Data']
        att.update(ParticleSystemPath=path,ForceStopOnDetach=False,PrewarmTime=0.)
        defs.append(item)
    defines.update(count=2,Data=defs)
    # The PSFX encoder retains the source count when adding attachment lists.
    # Count the actual chunks including the BETH header for a PTCL component.
    encoded=pe.encode_tree(tree,decoder)
    pos,count=0,0
    while pos<len(encoded):
        pos+=8+struct.unpack_from('<I',encoded,pos+4)[0]
        count+=1
    assert pos==len(encoded)
    data=encoded[:12]+struct.pack('<I',count)+encoded[16:]
    check,_=pd.decode_blob(data)
    assert not check['_meta']['errors'] and not check['_meta']['leftover_chunks']
    assert pe.ptcl_paths(check)==particle_paths(tag)
    return data
records,lines,shared=inputs()
all_routes={k:h for _,k,h in entries(lines)}
ids=json.loads((src/'ids.json').read_text())
tags={j['id']:j['tag'] for j in json.loads((out/'jobs.json').read_text()) if j.get('hazard')}
assert shared.keys()==tags.keys()
spell_tags={j['id']:j['tag'] for j in json.loads((out/'jobs.json').read_text()) if not j.get('hazard')}
assert len(set(ids.values()))==len(ids) and min(ids.values())>=2048 and max(ids.values())<=3071
dest=out/'World'
target=dest/'ArcaneConduit_SpellVisuals.esm'
config=dest/ini.relative_to(root/'Data')
config.parent.mkdir(exist_ok=True,parents=True)
new=[]
lookup={}
for key in sorted(all_routes,key=ids.get):
    old=records[all_routes[key]]
    assert old.signature==b'HAZD' and old.flags==0 and old.sub(b'PTCL')
    assert [s.tag for s in old.subs]==b'EDID OBND ODTY BFCB PTCL BFCE FULL MODL FLLD DNAM'.split()
    tag=tags.get(key,spell_tags[key])
    edid='Arc_Hazd_SV_'+all_routes[key][9:]+'_'+tag
    path=fr'ArcaneConduit\Runes\{tag}.nif'
    assert edid not in records
    clone=Record(b'HAZD',0xfe000000+ids[key],old.flags,old.version,old.payload)
    clone.set_sub(b'EDID',edid.encode()+b'\0')
    if key in tags:
        assert (out/'Data/Meshes'/path).is_file()
        clone.set_sub(b'MODL',path.encode()+b'\0')
    clone.set_sub(b'PTCL',layers(old.sub(b'PTCL'),spell_tags[key]))
    new.append(clone)
    lookup[key]=edid
from casting import shaders
new.extend(shaders(records))
write_flat_plugin(target,masters=['Starfield.esm'],records=new,author='Arendeth',
    description='Cast and world visuals for Arcane Conduit',next_object_id=max(r.form_id&4095 for r in new)+1,is_esm=True,small=True)
doc=PluginDocument.load(target)
built=doc.by_edid()
assert doc.tes4.small and len(built)==len(all_routes)+len(spell_tags)
for clone in new:
    actual=built[clone.editor_id]
    assert actual.form_id==clone.form_id and actual.payload==clone.payload
paths=set()
original=lines.copy()
for i,key,old in entries(original):
    if key in lookup:
        new_id=lookup[key]
        marker=b'|'+old.encode()+b'|'
        assert lines[i].count(marker)==1
        lines[i]=lines[i].replace(marker,b'|'+new_id.encode()+b'|')
        actual=built[new_id]
        for before,after in zip(records[old].subs,actual.subs,strict=True):
            assert before.tag==after.tag
            if before.tag==b'PTCL':
                assert pe.ptcl_paths(pd.decode_blob(after.data)[0])==particle_paths(spell_tags[key])
            elif before.tag!=b'EDID' and (before.tag!=b'MODL' or key not in tags):
                assert before.data==after.data
    else: actual=records[old]
    path=actual.sub(b'MODL').lower()
    assert path not in paths and b'fxemptynode' not in path
    paths.add(path)
config.write_bytes(b''.join(lines))
assert sum(a!=b for a,b in zip(original,lines,strict=True))==len(all_routes)
assert len(paths)==len(list(entries(lines)))
print(len(paths),'distinct world paths,',len(new),'standalone records')
sources={str(p.relative_to(root/'Data')):hashlib.sha256(p.read_bytes()).hexdigest()
         for p in (ini,root/'Data/ArcaneConduit.esm',root/'Data/MadScience_CatalogHazards.esm')}
(out/'inputs.json').write_text(json.dumps(sources,indent=2))
