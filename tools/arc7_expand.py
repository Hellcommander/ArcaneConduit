"""Build the ARC-7 donor and crafting material index. Run from the game root.
Only the runtime allocates forms, after checking inventory and loaded plugins.
"""
import collections
import mmap
import struct
from pathlib import Path

from arc7_adapters import black, pu, pu_path
from arc7_firemode import root, gc, base, u, Plugin, Record, Sub, OmodData

from index import load_index, read_record

data = root / "Data"
materials=collections.defaultdict(list)
needed=set()
vanilla = data / "Starfield.esm"
modular = "qog-modularammo.esm"
pistols = set("Eon UrbanEagle Sidestar Kraken Razorback Rattler InflictorPistol Novalight XM2311 Regulator MagShot Solstice M1919".split())
# WOPR replaces the live bomb, WNPR changes its projectile count.
excluded = {"WOPR","WNPR"}
base_plugin = Plugin.load(data/base)
points = set.intersection(*({i for i, in struct.iter_unpack("<I",w.get(b"APPR"))}
                            for w in base_plugin.records() if w.sig==b"WEAP"))
vanilla_mods = {}
vanilla_recipes = {}

def num(b):
    return int.from_bytes(b,"little")

def material(fid,b):
    if b and len(b)==12 and b[4:]==u(1)+u(0):
        materials[num(b[:4])].append(fid)

def prepare():
    ids={r.formid for r in Plugin.load(pu_path).records() if r.sig==b"OMOD"}
    for x in load_index(vanilla):
        if x.sig=="MISC":material(x.form_id,read_record(vanilla,x).sub(b"CVPA"))
        if x.sig=="OMOD":
            d=read_record(vanilla,x).sub(b"DATA")
            if d and b"TESObjectWEAP" in d:
                vanilla_mods[x.form_id]=OmodData.parse(d)
        if x.sig=="COBJ" and "gun_mod_" in x.edid.lower():
            r=read_record(vanilla,x)
            fid=num(r.sub(b"CNAM") or b"")
            if fid in ids and r.sub(b"BNAM")==u(0x2ce1c0) and r.sub(b"FVPA"):
                vanilla_recipes[fid]=Record(b"COBJ",x.form_id,subs=[Sub(s.tag,s.data) for s in r.subs])

def compatible(d,depth=0):
    return (depth<6 and d.target=="TESObjectWEAP_InstanceData" and
            not any(p.code in excluded for p in d.properties) and
            all(fid in vanilla_mods and compatible(vanilla_mods[fid],depth+1) for fid,*_ in d.includes))

def filtered(d,lookup,depth=0):
    assert depth<6
    result=[]
    # These are player-selected variants. Resolve their chosen effect even
    # when a random loot roll could omit it. Never flatten a level gate.
    for fid,level,_,_ in d.includes:
        if level: return []
        result.extend(filtered(lookup[fid],lookup,depth+1))
    result.extend(p for p in d.properties if p.code not in excluded)
    return result

# No plugin records. A sorted index maps an actual donor attachment to its
# own recipe. Local IDs stay independent of the player's load order.
rows=[]
class Adapter:
    def __init__(self,label,source):
        self.source=source
        self.keys=set()
        self.stats=collections.Counter()
        self.lookup=vanilla_mods
    def add(self,donor,recipe,point):
        assert recipe.get(b"CNAM")==u(donor.formid) and recipe.get(b"BNAM")==u(0x2ce1c0)
        assert recipe.get(b"FVPA")
        for fid,count,extra in struct.iter_unpack("<III",recipe.get(b"FVPA")):
            assert count and not extra
            needed.add(fid)
        source=[gc,pu,modular,black].index(self.source)
        d=OmodData.parse(donor.get(b"DATA"))
        def flatten(d,depth=0):
            assert depth<6
            for fid,level,*_ in d.includes:
                if level:raise ValueError("level")
                yield from flatten(self.lookup[fid],depth+1)
            yield from d.properties
        try:fields=list(flatten(d))
        except ValueError:
            self.stats["level gated"]+=1
            return
        skip=sum(1<<i for i,f in enumerate(fields) if f.code in excluded)
        if not fields or len(fields)>64 or skip==(1<<len(fields))-1:return
        gate=equal=research=perk=rank=0
        for t in recipe.all(b"CTDA"):
            fn=num(t[8:10])
            ref=num(t[12:16])
            value,=struct.unpack("<f",t[4:8])
            if fn==874:
                assert not research and t[0]==0 and value==1 and ref
                research=ref
            elif fn==74:
                assert not gate and ref>>24==1
                gate=ref&0xffffff
                if self.source==black:
                    assert t[0]==64 and value==0
                else:
                    assert self.source==modular and t[0]==0 and value in (1,42)
                    equal=int(value)
            else:raise ValueError((recipe.edid,fn))
        if self.source==black:assert gate
        for t in recipe.all(b"RQPK"):
            assert not perk
            perk,rank,extra=struct.unpack("<III",t)
            assert 0<perk<0x1000000 and 1<=rank<=4 and not extra
        rows.append((source,donor.formid&0xffffff,recipe.formid&0xffffff,point&0xffffff,gate,len(fields),skip,research,perk,rank,equal))
        self.stats["indexed"]+=1
    def save(self):
        print(self.source,self.stats,flush=True)

def receiver():
    a=Adapter("FireMode",gc)
    src=Plugin.load(data/gc)
    recipes={num(r.get(b"CNAM")):r for r in src.records() if r.sig==b"COBJ"}
    for r in src.records():
        if r.sig!=b"OMOD":continue
        d=OmodData.parse(r.get(b"DATA"))
        assert compatible(d) and d.attach_point==0x24004
        co=recipes[r.formid]
        a.add(r,co,d.attach_point)
    a.save()

def projectiles():
    a=Adapter("ProjectilesUnbound",pu)
    src=Plugin.load(pu_path)
    socket=0xfe000000 | (src.by_edid("PU_ap_gun_projectile").formid&0xfff)
    mods=[r for r in src.records() if r.sig==b"OMOD"]
    mods.sort(key=lambda r:(r.formid not in a.keys,r.edid.split("_")[1] not in pistols,r.edid))
    for r in mods:
        d=OmodData.parse(r.get(b"DATA"))
        if d.attach_point!=src.by_edid("PU_ap_gun_projectile").formid or r.formid>=0x1000000:continue
        co=vanilla_recipes.get(r.formid)
        if not co:
            print("no recipe",r.edid)
            continue
        if all(p.code in excluded for p in d.properties) and not d.includes:continue
        if not compatible(d):
            props=filtered(d,vanilla_mods)
            if not any(p.code in {"WDTV","WENC","WDMG","WCDM","WMXR","WMNR","WCO1","WCO2","WCO3","WCO4","WCO6"} for p in props):
                continue
        a.add(r,co,socket)
    a.save()

def arsenal():
    a=Adapter("ModularArsenal",modular)
    src=Plugin.load(data/modular)
    records={r.formid:r for r in src.records()}
    templates={i:OmodData.parse(r.get(b"DATA")) for i,r in records.items() if r.sig==b"OMOD"}
    a.lookup=templates
    for r in records.values():
        if r.sig==b"MISC":material(r.formid,r.get(b"CVPA"))
    recipes={num(r.get(b"CNAM")):r for r in records.values() if r.sig==b"COBJ"}
    mods=sorted((r for r in records.values() if r.sig==b"OMOD"),
        key=lambda r:(not r.edid.startswith("mod_Eon_"),r.edid.split("_")[1] not in pistols,r.edid))
    for r in mods:
        d=templates[r.formid]
        if not d.attach_point:continue
        assert d.attach_point==0x5d4d7
        props=filtered(d,templates)
        if not any(p.code in ("WENC","WDTV") for p in props):continue

        if r.formid not in recipes:
            print("missing Modular Arsenal recipe",r.edid)
            continue
        a.add(r,recipes[r.formid],d.attach_point)
    a.save()

def entry(buf,start,sig):
    tag,size,flags,fid=struct.unpack_from("<4sIII",buf,start-30)
    assert tag==sig and not flags&0x40000 and fid>>24==1
    subs=[]
    i=start-6
    end=i+size
    while i<end:
        t,n=struct.unpack_from("<4sH",buf,i)
        subs.append(Sub(t,buf[i+6:i+6+n]))
        i+=6+n
    assert i==end
    return Record(sig,fid,subs=subs)

def blacksite():
    a=Adapter("Blacksite",black)
    stats=collections.Counter()
    with (data/black).open("rb") as f,mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as buf:
        # Index once. Loading the entire two-million-record source consumes
        # several GB and scanning the file again for every recipe is quadratic.
        def rows(prefix,tag):
            i=0
            while (i:=buf.find(prefix,i))>=0:
                pos=i
                i+=len(prefix)
                if buf[pos-6:pos-2]!=b"EDID" or buf[pos-30:pos-26]!=tag:continue
                model=buf[i:buf.find(b"_",i)].decode("ascii")
                if model not in pistols or model=="Eon":continue
                yield buf[i:buf.find(b"\0",i)],pos
        recipes=dict(rows(b"atbb_co_mod_",b"COBJ"))
        unlocks={key:buf[pos-18:pos-14] for key,pos in rows(b"atbb_g_mod_",b"GLOB")}
        for key,pos in rows(b"atbb_omod_mod_",b"OMOD"):
            r=entry(buf,pos,b"OMOD")
            if r.formid in a.keys:continue
            d=OmodData.parse(r.get(b"DATA"))
            if d.attach_point not in points:
                stats["no corresponding socket"]+=1
                continue
            if not compatible(d):
                stats["projectile or pellet replacement"]+=1
                continue
            if key not in recipes or key not in unlocks:
                stats["no blueprint pair"]+=1
                continue
            co=entry(buf,recipes[key],b"COBJ")
            assert any(c[12:16]==unlocks[key] for c in co.all(b"CTDA")),key
            a.add(r,co,d.attach_point)
        print("Blacksite excluded",stats,flush=True)
    a.save()

if __name__=="__main__":
    prepare()
    receiver()
    projectiles()
    arsenal()
    blacksite()
    assert len({r[:2] for r in rows})==len(rows)
    path=root/"Build/ARC7/Dynamic/Data/SFSE/Plugins/MadScience/Arc7Parts.bin"
    path.parent.mkdir(parents=True,exist_ok=True)
    # Standard commodity stacks, excluding alternate flora and fauna items.
    canonical={0x77823:0x55cb,0x77826:0x55a6,0x77827:0x55ce,0x77828:0x55b1,
               0x7782d:0x55cc,0x777f9:0x55ba}
    pairs=[]
    for i in sorted(needed):
        if 0x1000d8e<=i<=0x1000d91:continue  # already a MISC ore
        if i in canonical:
            item=canonical[i]
            assert item in materials[i]
        else:
            item,=materials[i]
        # Prefer the standard resource, then any other one-unit source
        # with exactly the same single CVPA component and no curve.
        pairs.append((i,item))
        pairs.extend((i,alt) for alt in sorted(materials[i]) if alt!=item)
    assert len({b for _,b in pairs})==len(pairs)
    print("materials",len(pairs))
    head=b"ARC7IDX4"+u(len(pairs))+b"".join(struct.pack("<II",*p) for p in pairs)
    path.write_bytes(head+b"".join(struct.pack("<6IQ4I",*r) for r in sorted(rows)))
    assert list(struct.iter_unpack("<6IQ4I",path.read_bytes()[len(head):]))==sorted(rows)
    projects={r[7] for r in rows if r[7]}
    assert len(projects)<=30
    print("projects",len(projects),"perk requirements",sum(bool(r[8]) for r in rows))
    print(path,len(rows))
