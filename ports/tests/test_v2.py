import pathlib, sys, tempfile, unittest, json, struct
from types import SimpleNamespace
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]))
from assets.contract import normalize_json, glb_report
from assets.pipeline import asset_jobs, run_jobs
from shared.incremental import inventory, reuse

class V2(unittest.TestCase):
    def test_plugin_plan(self):
        from shared.plugin_plan import plan
        records={"version":1,"game":"starfield","records":[{"plugin":"Arcane.esm","formKey":"123:Arcane.esm","type":"SPEL","editorId":"Arc_Spell"},{"plugin":"Arcane.esm","formKey":"124:Arcane.esm","type":"WEAP","editorId":"Arc_Weapon"}]}
        p=plan(records,"skyrim",budget=0)
        self.assertFalse(p["withinBudget"])
        self.assertEqual(p["counts"]["virtual-handler-candidate"],1)
        self.assertTrue(all(r["numericId"] is None for r in p["records"].values()))
    def test_cache(self):
        with tempfile.TemporaryDirectory() as w:
            r=pathlib.Path(w); a=r/"a"; b=r/"b"; a.mkdir(); b.mkdir()
            (a/"x").write_text("test")
            expected=inventory(a)
            self.assertTrue(reuse(a,b,expected))
            (a/"x").write_text("different")
            self.assertFalse(reuse(a,b,expected))
    def test_physics(self):
        with tempfile.TemporaryDirectory() as w:
            p=pathlib.Path(w)/"body.json"
            d={"version":1,"kind":"physics","units":"meters","bodies":[{"name":"root","shape":"box","mass":1}],"joints":[]}
            p.write_text(json.dumps(d))
            self.assertEqual(normalize_json(p,"physics")["source"],d)
            d["bodies"][0]["mass"]=-1
            p.write_text(json.dumps(d))
            with self.assertRaises(ValueError): normalize_json(p,"physics")
    def test_material_jobs_incremental(self):
        with tempfile.TemporaryDirectory() as w:
            r=pathlib.Path(w); p=r/"material.json"
            p.write_text(json.dumps({"version":1,"kind":"material","textures":{"albedo":"a.png"},"roughness":0.5}))
            m={"version":1,"assets":[{"id":"test","source":"material.json","kind":"material","rights":"original","skyrim":{"path":"materials/test.json"}}]}
            args=SimpleNamespace(blender="blender")
            for i in (1,2):
                out=r/str(i); out.mkdir()
                jobs=asset_jobs(m,r,out,("skyrim",),args)
                result=run_jobs(jobs,out,r/"1" if i==2 else None)
                self.assertEqual(result["assets"][0]["reused"],i==2)
                self.assertEqual(result["assets"][0]["status"],"needs-target-material-adapter")
    def test_decoder_both(self):
        with tempfile.TemporaryDirectory() as w:
            r=pathlib.Path(w); (r/"a.hkx").write_bytes(b"placeholder")
            m={"version":1,"assets":[{"id":"a","source":"a.hkx","kind":"animation","rights":"original","skyrim":{"path":"meshes/a.hkx"},"cyberpunk":{"path":"base/a.anims"}}]}
            args=SimpleNamespace(blender="blender",starfield_decoder="decoder")
            jobs=asset_jobs(m,r,r/"out",("skyrim","cyberpunk"),args)
            self.assertEqual(len(jobs),2)
            for job in jobs:self.assertEqual(job["steps"][0]["command"][0],"decoder")
    def test_glb(self):
        with tempfile.TemporaryDirectory() as w:
            p=pathlib.Path(w)/"test.glb"
            raw=json.dumps({"nodes":[{"name":"root","children":[1]},{"name":"tip"}],"skins":[{"joints":[0,1]}]}).encode()
            raw+=b" " * (-len(raw)%4)
            p.write_bytes(struct.pack("<4sIIII",b"glTF",2,len(raw)+20,len(raw),0x4E4F534A)+raw)
            self.assertEqual(glb_report(p)["skins"],[["root","tip"]])
if __name__=="__main__": unittest.main()
