"""Optional receiver adapter. Uses GC's original OMODs and recipe requirements."""
import struct
import sys
from pathlib import Path

root = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(root / "PluginForge"))
from pforge.container import Plugin, Record, Sub
from pforge.forge import Forge, new_plugin, zstr
from pforge.omod import OmodData
from pforge.validate import validate

out = root / "Build/ARC7/Standalone/Data"
gc = "gc's_firemodeaddon.esm"
base = "ARC7.esm"
name = "ARC7_FireMode.esm"
source = Plugin.load(root / "Data" / gc)
gun = Plugin.load(out / base)
masters = ["Starfield.esm", gc, base]
kinds = {gc: "small", base: "small"}


def u(i):
    return struct.pack("<I", i)


def build():
    plugin = new_plugin(masters=masters,kind="full",author="MadScience",description="ARC-7 optional GC receivers")
    plugin.set_master_kinds(kinds)
    forge = Forge(plugin,plugin_name=name)
    family = plugin.join(base,gun.object_id(gun.by_edid("ma_ARC7").formid))
    expected = []
    for mode,receiver in (("Burst","UrbanEagle_Receiver_BurstFire_GC"),("Automatic","InflictorPistol_Receiver_FullAuto_GC")):
        donor = source.by_edid("mod_"+receiver)
        recipe = source.by_edid("co_gun_mod_"+receiver)
        d = OmodData.parse(donor.get(b"DATA"))
        assert d.target=="TESObjectWEAP_InstanceData" and d.attach_point==0x24004
        assert recipe.get(b"CNAM")==u(donor.formid) and recipe.get(b"FVPA")
        assert all(u(d.attach_point) in r.get(b"APPR") for r in gun.records() if r.sig==b"WEAP")
        ref = plugin.join(gc,source.object_id(donor.formid))
        assert ref==donor.formid and source.masters==["Starfield.esm"]
        indirect = OmodData(target=d.target,attach_point=d.attach_point,
                            attach_parent_slots=d.attach_parent_slots,includes=[(ref,0,0,1)])
        ed = "ARC7_GC_"+mode
        mod = Record(b"OMOD",forge.alloc(),version=forge.version(),subs=[
            Sub(b"EDID",zstr(ed)),Sub(b"FULL",zstr("ARC-7 / "+mode)),
            Sub(b"DESC",recipe.get(b"DESC")),Sub(b"FLLD",u(1)),
            Sub(b"DATA",indirect.pack()),Sub(b"MNAM",u(family))])
        forge.add(mod)
        co = Record(b"COBJ",forge.alloc(),version=forge.version(),subs=[Sub(s.tag,s.data) for s in recipe.subs])
        co.set(b"EDID",zstr("co_"+ed))
        co.set(b"CNAM",u(mod.formid))
        forge.add(co)
        expected.append((ed,ref,recipe))
    plugin.save(out/name)
    check = Plugin.load(out/name)
    check.set_master_kinds(kinds)
    for ed,ref,recipe in expected:
        mod = check.by_edid(ed)
        co = check.by_edid("co_"+ed)
        assert mod.get(b"MNAM")==u(family) and OmodData.parse(mod.get(b"DATA")).includes==[(ref,0,0,1)]
        assert co.get(b"CNAM")==u(mod.formid)
        assert all(co.get(k)==recipe.get(k) for k in (b"BNAM",b"FVPA",b"CTDA"))
    errors,warnings=validate(out/name)
    print(name,check.masters,errors[:3],warnings[:3])
    assert not errors


if __name__=="__main__":
    build()
