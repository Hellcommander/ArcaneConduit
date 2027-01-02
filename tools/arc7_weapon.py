"""Stage ARC7.esm. Bomb slots are append-only so old weapons keep their ammunition."""
import json
from pathlib import Path
import struct
import re

import ba2_pack, arc7_capsule
from sfform import KYWD_ATTACH_POINT, omod, OMOD_WEAPON, cobj
from nif_collision import NifFile, Node
from sfplugin import Record, Sub
from sfform import kywd, KYWD_MOD_ASSOCIATION, WAM2, PROD
from sfplugin import write_flat_plugin, iter_records, validate_plugin, read_tes4

root = Path(__file__).resolve().parents[2]
data = root / "Data"
out = root / "Build/ARC7/Standalone/Data"
model = r"ArcaneConduit\ARC7.nif"
round_model = arc7_capsule.MODEL


def build_mesh():
    nif = NifFile((data / "Meshes/ArcaneConduit/weap_conduit.nif").read_bytes())
    def node(i):
        return Node.parse(nif.blocks[i][1])
    def label(i):
        return nif.strings[struct.unpack_from("<i", nif.blocks[i][1])[0]]
    def save(i, n):
        nif.blocks[i] = ("NiNode", n.encode())
    top = node(0)
    children = {label(i): i for i in top.children if i >= 0}
    frame, gun, marker = [children[k] for k in ("ArcStock_frame", "ArcKit_sling", "ProjectileNode")]
    top.children = [marker, frame, gun]
    save(0, top)
    anchor = node(frame)
    anchor.children = []
    save(frame, anchor)
    kit = node(gun)
    kit.middle = kit.middle[:4] + bytes([kit.middle[4] & 254]) + kit.middle[5:]
    save(gun, kit)
    tip_id = next(i for i in kit.children if i >= 0 and label(i) == "ArcKit_sling_ProjectileNode")
    tip = node(tip_id)
    gem = node(next(i for i in kit.children if i >= 0 and label(i) == "ArcKit_sling_Gem"))
    x,y,z = struct.unpack_from("<3f",gem.middle,8)
    # FireAt(0) holds the nocked gem 16 mm back from its node.
    tip.middle = tip.middle[:8] + struct.pack("<3f",x,y-.016,z) + tip.middle[20:]
    save(tip_id,tip)
    m = node(marker)
    m.middle = m.middle[:8] + tip.middle[8:20] + m.middle[20:]
    save(marker, m)
    raw = nif.encode()
    assert Node.parse(NifFile(raw).blocks[0][1]).children == top.children
    entries = {"meshes/" + model.replace("\\", "/").lower(): raw}
    # Reuse installed materials. Bundle all reachable geometry for the standalone model.
    def visit(i):
        kind, buf = nif.blocks[i]
        if kind == "NiNode":
            for j in node(i).children:
                if j >= 0:
                    visit(j)
        elif kind == "BSGeometry":
            assert label(i).startswith("ArcKit_sling")
            for a, b in re.findall(rb"([0-9a-f]{20})[\\/]([0-9a-f]{20})", buf):
                path = f"geometries/{a.decode()}/{b.decode()}.mesh"
                entries[path] = (data / path).read_bytes()
    visit(0)
    assert len(entries) > 5
    path = out / "ARC7 - Main.ba2"
    entries.update(arc7_capsule.build(data, out.parent/"ARC7-Capsule.glb"))
    arc7_capsule.crystal(data,nif,entries)
    ba2_pack.write(sorted(entries.items()), path)
    assert dict(ba2_pack.read(path)) == entries and not ba2_pack.check(path)
    print("ARC-7 geometry", len(entries)-1)


# Only engine keywords are resolved from Starfield. The record layouts in
# arc7_records.json are the invariant subrecords of the mod's own ARC7.esm.
# Preserve duplicate tags and their order (including the empty OBTS name).
PISTOL_TAGS = (
    "AnimGripPistol", "AnimStinger", "DisplayObjectTypePistol", "ma_CanHaveNullMuzzle",
    "ObjectTypeWeapon", "QuickkeyGun", "ReticleTypePistol", "s_IronSights_WeaponA_Pistol",
    "WeaponTypeBallistic", "WeaponTypeDisplay_Pistol", "WeaponTypePistol", "WeaponTypeRanged",
)
SOCKETS = (
    "ap_gun_receiver", "ap_Legendary_rank_1", "ap_gun_Mag", "ap_gun_ScopeDisplay",
    "ap_gun_Dot", "ap_gun_Cover", "ap_gun_Muzzle", "ap_gun_Barrel",
    "ap_gun_InternalMod", "ap_gun_Grip", "ap_gun_Stock", "ap_gun_Scope",
    "ap_Legendary_rank_4", "ap_Legendary_rank_2", "ap_Legendary_rank_3",
    "ap_gun_Battery", "ap_AVM_Weapon_Skin", "ap_gun_IronSight",
    "ap_weapon_gun_StatUpgrade", "ap_gun_LightLaser",
)


def native_keywords(master):
    required = set(PISTOL_TAGS + SOCKETS)
    found = {}
    for record in iter_records(master, {b"KYWD"}):
        key = (record.sub(b"EDID") or b"").rstrip(bytes(1)).decode("ascii", "replace")
        if key in required:
            found[key] = record.form_id
            if len(found) == len(required):
                return found
    raise ValueError(f"Missing ARC-7 engine keywords: {sorted(required - found.keys())}")


def make_record(schema, kind, fid, edid, name, description=None):
    layout = schema[kind]
    rec = Record(kind.encode(), fid, layout["flags"], bytes.fromhex(layout["version"]), b"")
    rec.subs.extend(Sub(tag.encode(), bytes.fromhex(raw)) for tag, raw in layout["fields"])
    rec.set_sub(b"EDID", edid.encode() + bytes(1))
    rec.set_sub(b"FULL", name.encode() + bytes(1))
    if description is not None:
        rec.set_sub(b"DESC", description.encode() + bytes(1))
    return rec


def build():
    slotfile = Path(__file__).with_name("arc7_slots.json")
    slots = json.loads(slotfile.read_text()) if slotfile.exists() else []
    bombs = json.loads((data / "SFSE/Plugins/ArcaneConduit/Brewing/BombIndex.json").read_text())["bombs"]
    bombs = {k:v for k,v in bombs.items() if "mine" not in k.lower()}
    assert all("mine" not in key.lower() for key in slots)
    slots.extend(sorted(set(bombs) - set(slots)))
    catalog = out / "SFSE/Plugins/ArcaneConduit/Brewing/BombIndex.json"
    catalog.parent.mkdir(parents=True,exist_ok=True)
    catalog.write_text(json.dumps({"bombs":bombs},indent=2)+"\n")
    assert len(slots) == len(set(slots)) <= 512
    assert all(re.fullmatch(r"\w+", k, re.ASCII) for k in slots)
    schema = json.loads(Path(__file__).with_name("arc7_records.json").read_text())
    native = native_keywords(data / "Starfield.esm")
    family = 0xfe000800
    records = [kywd("ma_ARC7", family, type=KYWD_MOD_ASSOCIATION)]
    socket = 0xfe000801
    records.append(kywd("ap_ARC7_Fuse", socket, type=KYWD_ATTACH_POINT, full="Capsule Fuse"))
    for i, ms in enumerate(range(100, 5001, 100)):
        edid = f"mod_ARC7_Fuse_{ms}"
        mid = 0xfe000810 + i
        desc = f"Opens the capsule on impact or after {ms/1000:.1f} seconds, whichever comes first."
        records.append(omod(edid, mid, full=f"Capsule Fuse / {ms/1000:.1f} s", desc=desc,
                            attach_point=socket, instance=OMOD_WEAPON, target_keywords=[family]))
        records.append(cobj("co_gun_"+edid, 0xfe000850+i, workbench=0x2ce1c0,
                            created=mid, components=[(0x5576,1),(0x557d,1)], desc=desc, menu_priority=float(i)))
    for i, key in enumerate(slots):
        wid, aid, pid = [0xfe000000 + base + i for base in (0x900, 0xb00, 0xd00)]
        name = "ARC-7 / " + key.replace("_", " ")
        w = make_record(schema, "WEAP", wid, "ARC7_Weapon_"+key, "ARC-7",
                        "Caelumite magitech bomb sling. Chambered for " + name)
        for tag in (b"MODL", b"MOD4"):
            w.set_sub(tag, model.encode()+b"\0")
        kw = struct.pack(f"<{len(PISTOL_TAGS)+1}I", *(native[t] for t in PISTOL_TAGS), family)
        w.set_sub(b"KSIZ", struct.pack("<I", len(kw)//4))
        w.set_sub(b"KWDA", kw)
        w.set_sub(b"WAM2", struct.pack("<IIII", aid, 6, 0, pid) + w.sub(b"WAM2")[16:])
        w.set_sub(b"APPR",struct.pack(f"<{len(SOCKETS)+1}I", *(native[t] for t in SOCKETS), socket))
        w.sync()
        a = make_record(schema, "AMMO", aid, "ARC7_Ammo_"+key, name, "Compressed bomb for the ARC-7.")
        a.set_sub(b"ONAM", name.encode()+b"\0")
        a.set_sub(b"DATA",struct.pack("<If",1,.25))
        a.set_sub(b"DNAM",struct.pack("<I",pid)+a.sub(b"DNAM")[4:])
        for tag in (b"MODL",b"NAM1"):
            a.set_sub(tag,round_model.encode()+b"\0")
        a.sync()
        missile = make_record(schema, "PROJ", pid, "ARC7_Projectile_"+key, name)
        missile.set_sub(b"MODL",arc7_capsule.CRYSTAL.encode()+b"\0")
        missile.set_sub(b"PROD",PROD.overlay(missile.sub(b"PROD"), flags=0, explosion=0, speed=120.,
                        muzzle_flash_light=0, muzzle_flash_duration=0.,
                        gravity=1., lifetime=6., range=600., collision_radius=.020))
        missile.sync()
        records += [w,a,missile]
    path = out / "ARC7.esm"
    write_flat_plugin(path, masters=["Starfield.esm"], records=records, is_esm=True, small=True,
                      author="MadScience", next_object_id=0xf00, group_order=["KYWD","PROJ","AMMO","WEAP","OMOD","COBJ"])
    assert len(validate_plugin(path)) == 1 and read_tes4(path).masters == ["Starfield.esm"]
    check = {r.form_id:r for r in iter_records(path, {b"WEAP",b"PROJ",b"AMMO"})}
    assert len(check) == len(slots)*3
    for i,key in enumerate(slots):
        w = check[0xfe000900+i]
        a = WAM2.unpack(w.sub(b"WAM2"))
        assert check[a["ammo"]].sub(b"EDID") == ("ARC7_Ammo_"+key).encode()+b"\0"
        assert check[a["projectile"]].sub(b"EDID") == ("ARC7_Projectile_"+key).encode()+b"\0"
        missile = check[a["projectile"]]
        prod = PROD.unpack(missile.sub(b"PROD"))
        assert prod["speed"] == 120. and not prod["muzzle_flash_light"] and not prod["muzzle_flash_duration"]
        assert missile.sub(b"NAM1")==bytes(1) and not missile.sub(b"PTCL")
    build_mesh()
    if len(slots)!=len(json.loads(slotfile.read_text()) if slotfile.exists() else []):
        slotfile.write_text(json.dumps(slots, indent=2)+"\n")
    print("Verified", len(slots), "weapon / ammo / projectile chains")


if __name__ == "__main__":
    build()
