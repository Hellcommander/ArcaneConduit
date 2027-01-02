"""Independent ARC-7 weapon bench adapters. Keep source unlocks, costs and effects."""
import mmap
import struct
from contextlib import closing
from pathlib import Path

from arc7_firemode import (root, out, gun, base, u, Plugin, Forge, new_plugin, Record,
                           Sub, zstr, OmodData, validate)
from index import load_index, read_record

stage = root / "Build/ARC7/Standalone/Adapters/Data"
pu = "ProjectilesUnbound_Main.esm"
black = "avontechblacksiteblueprints.esm"
pu_path = Path("D:/ModOrganizer/Starfield/mods/Projectiles Unbound") / pu


def read_one(buf, name, sig):
    # Blacksite has hundreds of thousands of records. Only decode the selected entries.
    needle = b"EDID" + struct.pack("<H",len(name)+1) + zstr(name)
    start = buf.find(needle)
    assert start >= 24, name
    tag,size,flags,fid = struct.unpack_from("<4sIII",buf,start-24)
    assert tag==sig and not flags & 0x40000, name
    subs = []
    pos = start
    while pos < start+size:
        key,n = struct.unpack_from("<4sH",buf,pos)
        subs.append(Sub(key,buf[pos+6:pos+6+n]))
        pos += 6+n
    assert pos==start+size
    return Record(sig,fid,subs=subs)


def blacksite_rows():
    lines = [
        ("UrbanEagle_Grip_Tactical_Ironpulse",220), ("Kraken_Grip_Standard_Skullbore",220),
        ("UrbanEagle_Internal_None_Crashtact",150), ("Rattler_Internal_None_Wardenlock",150),
    ]
    with (root/"Data"/black).open("rb") as f, closing(mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ)) as buf:
        for line,start in lines:
            for level in range(start,start+121,20):
                key = f"mod_{line}_{level}"
                donor = read_one(buf,"atbb_omod_"+key,b"OMOD")
                recipe = read_one(buf,"atbb_co_"+key,b"COBJ")
                unlock = read_one(buf,"atbb_g_"+key,b"GLOB")
                assert any(s.tag==b"CTDA" and s.data[12:16]==u(unlock.formid) for s in recipe.subs)
                assert donor.formid>>24==1
                yield key,donor.get(b"FULL"),donor.get(b"DESC"),donor,recipe,None


def projectile_rows(plugin):
    src = Plugin.load(pu_path)
    vanilla = root/"Data/Starfield.esm"
    names = {x.edid:x for x in load_index(vanilla) if x.sig in ("COBJ","OMOD")}
    socket = src.by_edid("PU_ap_gun_projectile")
    category = src.by_edid("PU_RecipeGunModProjectile")
    for key,label in [("Rattler_Mag_ArmorPiercing","Armor piercing"),
                      ("Razorback_Mag_Whitehot_Standard","Whitehot"),
                      ("Novalight_Mag_EM","Electromagnetic")]:
        donor = src.by_edid("mod_"+key)
        data = OmodData.parse(donor.get(b"DATA"))
        assert data.attach_point==socket.formid and donor.formid<0x1000000
        # Exclude replacements that change the bomb body or the projectile count.
        for ref,*_ in data.includes:
            entry = next(x for x in names.values() if x.form_id==ref and x.sig=="OMOD")
            included = OmodData.parse(read_record(vanilla,entry).sub(b"DATA"))
            assert not included.includes and not any(p.code in ("WOPR","WNPR") for p in included.properties)
        recipe = read_record(vanilla,names["co_gun_mod_"+key])
        recipe = Record(b"COBJ",recipe.form_id,subs=[Sub(s.tag,s.data) for s in recipe.subs])
        recipe.set(b"FNAM",u(plugin.join(pu,category.formid & 0xfff)))
        desc = zstr(label+" effect for the selected ARC-7 bomb.")
        yield key,zstr(label),desc,donor,recipe,plugin.join(pu,socket.formid & 0xfff)


def build(label,source,kind):
    path = stage / ("ARC7_"+label+".esm")
    masters = ["Starfield.esm",source,base]
    kinds = {base:"small",source:kind}
    p = new_plugin(masters=masters,kind="full",author="MadScience",description="Optional ARC-7 / "+label)
    p.set_master_kinds(kinds)
    forge = Forge(p,plugin_name=path.name)
    family = p.join(base,gun.object_id(gun.by_edid("ma_ARC7").formid))
    expected = []
    rows = projectile_rows(p) if source==pu else blacksite_rows()
    for key,title,desc,donor,recipe,socket in rows:
        ed = "ARC7_"+label+"_"+key
        d = OmodData.parse(donor.get(b"DATA"))
        assert d.target=="TESObjectWEAP_InstanceData" and all(x.code not in ("WOPR","WNPR") for x in d.properties)
        if not socket:
            assert not d.includes and all(u(d.attach_point) in w.get(b"APPR") for w in gun.records() if w.sig==b"WEAP")
        assert recipe.get(b"CNAM")==u(donor.formid) and recipe.get(b"BNAM")==u(0x2ce1c0)
        assert recipe.get(b"FVPA") and recipe.get(b"CTDA")
        data = OmodData(target=d.target,attach_point=socket or d.attach_point,includes=[(donor.formid,0,0,1)])
        mod = Record(b"OMOD",forge.alloc(),version=forge.version(),subs=[
            Sub(b"EDID",zstr(ed)),Sub(b"FULL",b"ARC-7 / "+title),Sub(b"DESC",desc),
            Sub(b"FLLD",u(1)),Sub(b"DATA",data.pack()),Sub(b"MNAM",u(family))])
        forge.add(mod)
        co = Record(b"COBJ",forge.alloc(),version=forge.version(),subs=[Sub(s.tag,s.data) for s in recipe.subs])
        co.set(b"CNAM",u(mod.formid))
        co.set(b"EDID",zstr("co_"+ed))
        co.set(b"DESC",desc)
        forge.add(co)
        expected.append((ed,donor.formid,recipe,data.attach_point))
    stage.mkdir(parents=True,exist_ok=True)
    p.save(path)
    check = Plugin.load(path)
    check.set_master_kinds(kinds)
    assert check.masters==masters
    for ed,ref,recipe,point in expected:
        mod = check.by_edid(ed)
        co = check.by_edid("co_"+ed)
        d = OmodData.parse(mod.get(b"DATA"))
        assert d.includes==[(ref,0,0,1)] and d.attach_point==point and mod.get(b"MNAM")==u(family)
        assert co.get(b"CNAM")==u(mod.formid)
        for tag in (b"CTDA",b"FVPA",b"FNAM",b"BNAM"):
            assert [s.data for s in co.subs if s.tag==tag]==[s.data for s in recipe.subs if s.tag==tag]
    errors,warnings = validate(path)
    print(path.name,len(expected),errors[:4],warnings[:4])
    assert not errors


if __name__=="__main__":
    build("ProjectilesUnbound",pu,"small")
    build("Blacksite",black,"full")
