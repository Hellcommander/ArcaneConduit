import copy
import json
import pathlib
import sys
import tempfile
import unittest
from types import SimpleNamespace

PORTS=pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0,str(PORTS))
import port
from bridge import PLAYER_API, declarations, generate
from assets.pipeline import asset_jobs, relative, run_jobs


def fixture():
    form={"rune":"form:Spark","name":"Spark","cost":12,"school":"Voltaics","material":"plasma",
          "order":0,"legacyIndex":0,"delivery":"aimed","effects":[{"mgef":"Arc_MGEF_Contact","magnitude":2,"area":0,"duration":0}]}
    db={"schema":"arcane-conduit-spelldb","version":1,"forms":[form],
        "archetypes":[{"key":"contact","edid":"Arc_MGEF_Contact"}],"behaviors":[{"key":"field","keyword":"Arc_Field"}],
        "elements":[],"modifiers":[],"triggers":[],"legacyForms":[form["rune"]],
        "dynamicPresets":{"d2:sample":["Demo",[],{"effects":[["Arc_MGEF_Contact",3,2]],"field":"TestField","target":"actor",
                        "record":["Arc_Proj",1,1,1,"Arc_Expl",1,1,"",0,0]}]}}
    parts={"version":1,"pack":port.hash_json(db),"payloads":{"p":[["contact",7,2,3]]},"patterns":{"f":["field"]},
           "presets":{form["rune"]:{"school":"Voltaics","material":"plasma","payload":"p","pattern":"f"}}}
    comp={"version":1,"projectiles":{"Arc_Proj":"Projectile"},"explosions":{"Arc_Expl":"Explosion"}}
    return db,parts,comp


class TestPort(unittest.TestCase):
    def test_hash(self):
        d,p,c=fixture()
        port.validate(d,p,c)
        d["forms"][0]["cost"]=1
        with self.assertRaises(ValueError): port.validate(d,p,c)

    def test_duplicate(self):
        d,p,c=fixture()
        d["forms"].append(d["forms"][0])
        p["pack"]=port.hash_json(d)
        with self.assertRaises(ValueError): port.validate(d,p,c)

    def test_overrides_and_ids(self):
        d,p,c=fixture()
        a=port.binding_plan(d,p,c,"skyrim")
        b=port.binding_plan(d,p,c,"cyberpunk")
        self.assertEqual(a["forms"]["form:Spark"]["payload"],"p")
        self.assertEqual(a["forms"]["form:Spark"]["pattern"],"f")
        self.assertEqual(a["forms"]["form:Spark"]["sourceDelivery"]["legacyIndex"],0)
        self.assertIn("Behavior:field",a["forms"]["form:Spark"]["requiredBindings"])
        self.assertIn("Explosion:Arc_Expl",a["dynamicPresets"]["d2:sample"]["requiredBindings"])
        self.assertNotEqual(a["forms"]["form:Spark"]["id"],b["forms"]["form:Spark"]["id"])
        self.assertEqual(a,port.binding_plan(d,p,c,"skyrim"))
        self.assertEqual(d["forms"][0]["effects"][0]["magnitude"],2)
        self.assertEqual(p["payloads"]["p"][0][1],7)

    def test_invalid_pattern(self):
        d,p,c=fixture(); p["patterns"]["f"].append("field")
        with self.assertRaises(ValueError):port.validate(d,p,c)

    def test_unknown_donor(self):
        d,p,c=fixture(); c["projectiles"].clear()
        with self.assertRaises(ValueError):port.binding_plan(d,p,c,"skyrim")

    def test_bad_magnitude(self):
        d,p,c=fixture(); p["payloads"]["p"][0][1]=float("nan")
        with self.assertRaises(ValueError):port.validate(d,p,c)

    def test_bridge(self):
        s="Scriptname arc_conduitbridge Native Hidden\n; Float Function Fake() Global Native\n"
        for ret,name,_,args in PLAYER_API:
            s+=f"{'' if ret=='Void' else ret+' '}Function {name}("+", ".join(f"{t} {n}" for t,n in args)+") Global Native\n"
        s+="Bool Function Missing(Actor akActor = None) Global Native\n"
        self.assertEqual(len(declarations(s)),9)
        with tempfile.TemporaryDirectory() as w:
            for target,ext in [("skyrim",".psc"),("cyberpunk",".reds")]:
                out=pathlib.Path(w)/target
                audit=generate(s,out,target)
                self.assertEqual(sum(x["status"]=="adapter-source" for x in audit), 8 if target=="cyberpunk" else 0)
                script=next(out.rglob("*"+ext)).read_text()
                cpp=(out/"native/Plugin.cpp").read_text()
                self.assertNotIn("Missing",script)
                self.assertIn("PortCompileWeapon",script)
                if target=="skyrim":
                    self.assertNotIn("GetEssence",script)
                    self.assertNotIn("essence.",cpp)
                    self.assertEqual(sum(x["status"]=="uses-engine-magicka" for x in audit),8)
                else:
                    self.assertIn("BeginCharge",script)
                    self.assertIn("essence.Reset()",cpp)
                    self.assertIn("essence.Spend(",cpp)
            with self.assertRaises(ValueError):generate(s.replace("Float Function GetEssence()","Int Function GetEssence()"),pathlib.Path(w)/"bad","cyberpunk")

    def test_atomic_output(self):
        with tempfile.TemporaryDirectory() as w:
            p=pathlib.Path(w)/"out"
            def fail(out):
                (out/"test").touch()
                raise ValueError("not ready")
            with self.assertRaises(ValueError):port.atomic_output(p,fail)
            self.assertFalse(p.exists())
            port.atomic_output(p,lambda x:(x/"test").touch())
            self.assertTrue((p/"test").is_file())
            with self.assertRaises(FileExistsError):port.atomic_output(p,lambda x:None)

    def test_asset_plan(self):
        with tempfile.TemporaryDirectory() as w:
            base=pathlib.Path(w)
            (base/"sample.blend").write_bytes(b"test plan only")
            m={"version":1,"assets":[{"id":"a","kind":"model","source":"sample.blend","rights":"original",
                        "skyrim":{"path":"meshes/ac/a.nif"},"cyberpunk":{"path":"base/ac/a.mesh"}}]}
            args=SimpleNamespace(blender="blender",texconv="texconv",wolvenkit="wkit")
            jobs=asset_jobs(m,base,base/"out",("skyrim","cyberpunk"),args)
            self.assertEqual(len(jobs),2)
            self.assertEqual(jobs[1]["status"],"needs-authored-redengine-resource")
            self.assertFalse((base/"out").exists())
            m["assets"][0]["rights"]="unknown"
            with self.assertRaises(ValueError):asset_jobs(m,base,base/"out",("skyrim",),args)
            for path in ["../bad","C:/bad","/bad","a/../bad","a\\bad"]:
                with self.assertRaises(ValueError):relative(path)


if __name__=="__main__": unittest.main()
