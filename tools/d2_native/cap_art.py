"""Spell-only Death Caps. Reuse original D2R UVs and existing Starfield materials."""
import hashlib
import meshes as m
import build_spellart as art

def build():
    out=m.ROOT/"Build/CapGrid"
    stage=out/"Data"
    folder=stage/"Meshes"/m.ART
    for path in (folder,out/"reports"):
        path.mkdir(exist_ok=True,parents=True)
    original=m.STAGE
    m.STAGE=stage
    try:
        for name in ("deathcap","eternalcap"):
            stem="d2_body_vdm_"+name
            base=m.ROOT/"Data"/"Meshes"/m.ART/(stem+".nif")
            nif=m.NifFile(base.read_bytes())
            material=next(k for k in nif.strings if k.lower().endswith(".mat"))
            assert (m.ROOT/"Data"/material).is_file()
            source=m.D/"WarlockVoidMagic/hd/character/enemy"/("vdm_"+name)/"torso_lod2.model"
            arrays=m.load_model(source,"character")
            assert len(arrays[-1])<10000
            key,bounds,index_count,count=m.export_geo(arrays,arrays[-1])
            # Retain only one visible surface. No breakable nodes for a temporary static.
            node,bsx,geo,shader,extra=nif.blocks[:5]
            assert geo[0]=="BSGeometry" and len(key)==41
            root=bytearray(node[1][:76])+m.struct.pack("<II",1,2)
            surface=bytearray(geo[1])
            m.struct.pack_into("<10f",surface,76,*bounds)
            m.struct.pack_into("<II",surface,129,index_count,count)
            surface[145:186]=key.encode()
            nif.blocks=[(node[0],root),bsx,(geo[0],surface),shader,extra]
            raw=nif.encode()
            assert m.NifFile(raw).encode()==raw
            target=folder/("fx_vdm_"+name+"_swarm.nif")
            target.write_bytes(raw)
            m.dump(out/"reports"/(name+".json"),dict(source=str(source),vertices=count,
                triangles=index_count//3,mesh=key,material=material,sha256=hashlib.sha256(raw).hexdigest()))
            print(name,count,index_count//3)
    finally:
        m.STAGE=original
    (out/"parent.sha256").write_text(hashlib.sha256((m.ROOT/"Data"/art.plugin).read_bytes()).hexdigest())
    art.build(stage/art.plugin,stage/"Meshes",caps=True)

if __name__=="__main__":
    build()
