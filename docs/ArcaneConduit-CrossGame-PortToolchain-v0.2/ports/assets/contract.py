"""Portable asset inspection and authoring contract. Does not claim engine compatibility."""
import json
import math
import struct
from pathlib import Path

def glb_report(path):
    with path.open("rb") as f:
        magic,version,size=struct.unpack("<4sII",f.read(12))
        if magic!=b"glTF" or version!=2 or size!=path.stat().st_size:
            raise ValueError("Invalid GLB container")
        length,typ=struct.unpack("<I4s",f.read(8))
        if typ!=b"JSON" or length>size-20 or length>64*1024*1024:
            raise ValueError("Invalid GLB JSON chunk")
        g=json.loads(f.read(length))
    nodes=g.get("nodes",[])
    def named(i):
        if not isinstance(i,int) or not 0<=i<len(nodes): raise ValueError("Invalid node reference")
        return nodes[i].get("name",str(i))
    skins=[]
    for s in g.get("skins",[]):
        joints=s["joints"]
        if len(set(joints))!=len(joints): raise ValueError("Duplicate skin joints")
        if "inverseBindMatrices" in s:
            a=g["accessors"][s["inverseBindMatrices"]]
            if a["type"]!="MAT4" or a["count"]!=len(joints): raise ValueError("Mismatched bind matrices")
        skins.append([named(i) for i in joints])
    animations=[]
    for a in g.get("animations",[]):
        channels=[]
        for c in a["channels"]:
            co=a["samplers"][c["sampler"]]
            times=g["accessors"][co["input"]]
            if times["type"]!="SCALAR" or times["count"]<1: raise ValueError("Invalid keyframes")
            channels.append({"node":named(c["target"]["node"]),"path":c["target"]["path"],"keys":times["count"]})
        animations.append({"name":a.get("name",""),"channels":channels})
    return {"nodes":[{"name":named(i),"children":[named(c) for c in n.get("children",[])],
                     "extras":n.get("extras",{})} for i,n in enumerate(nodes)],
            "skins":skins,"meshCount":len(g.get("meshes",[])),"animations":animations}

def normalize_json(source,kind):
    d=json.loads(source.read_text(encoding="utf-8"))
    if d.get("version")!=1 or d.get("kind")!=kind:
        raise ValueError("Expected explicit version 1 portable "+kind+" document")
    if kind=="material":
        if not isinstance(d.get("textures"),dict): raise ValueError("Material requires named texture slots")
        if any(not isinstance(v,str) or not v for v in d["textures"].values()):
            raise ValueError("Invalid texture reference")
        for k in ("roughness","metallic","opacity"):
            if k in d and (type(d[k]) not in (int,float) or not 0<=d[k]<=1): raise ValueError("Invalid "+k)
    elif kind=="physics":
        if d.get("units")!="meters": raise ValueError("Physics units must be explicit meters")
        if not isinstance(d.get("bodies"),list): raise ValueError("Missing bodies")
        seen=set()
        for b in d["bodies"]:
            if b["name"] in seen: raise ValueError("Duplicate physics body")
            seen.add(b["name"])
            if b["shape"] not in ("box","sphere","capsule","convex","mesh"): raise ValueError("Unsupported shape")
            if type(b["mass"]) not in (int,float) or not math.isfinite(b["mass"]) or b["mass"]<0: raise ValueError("Invalid mass")
        for j in d.get("joints",[]):
            if j["a"] not in seen or j["b"] not in seen: raise ValueError("Joint references missing body")
    return {"version":1,"kind":kind,"source":d,"status":"portable-description-not-engine-resource"}
