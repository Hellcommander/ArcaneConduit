"""Generate an apply-ready patch, compile only inside a local snapshot."""
from pathlib import Path
import sys,re,shutil,difflib,json
D=Path(__file__).resolve().parent
E=Path(sys.argv[1]).resolve()
out=D.parents[2]/'Build/FluxConstruct'
work=out/'Compile'
dest=out/'Backport'
work.mkdir(exist_ok=True)
for p in E.rglob('*.cs'):
    rel=p.relative_to(E)
    if set(rel.parts)&{'Library','Tools','Logs','Temp','obj','bin','ProjectSettings','UserSettings','.git'}:continue
    f=work/rel
    f.parent.mkdir(exist_ok=True,parents=True)
    shutil.copyfile(p,f)
for x in ('Directory.Build.props','Directory.Build.targets'):shutil.copyfile(E/x,work/x)
proj='CustomRaceClassCreator.csproj'
s=(E/proj).read_text(encoding='utf-8-sig')
s=s.replace(r'$(MSBuildProjectDirectory)\..\..\..',str(E.parents[2])).replace(r'$(FluxGamePath)\BepInEx\plugins',r'$(MSBuildProjectDirectory)\bin')
s=re.sub(r'<Target Name="CopyToPlugins".*?</Target>','',s,flags=re.S)
s=s.replace('Exclude="',r'Exclude="**\Editor\**;')
(work/proj).write_text(s,encoding='utf-8')
# Stop if the school save keys or role numbers drift in a newer checkout.
for school,fields in {
    "SummoningSchool":["KeyTemplate = 772330","KeyStage = 772339","10 */ new Template { Name = \"shadow wraith\"","13 */ new Template { Name = \"phantasmal guardian\"","14 */ new Template { Name = \"stone golem\"","19 */ new Template { Name = \"lesser demon\"","22 */ new Template { Name = \"blood thrall\""],
    "NecromancySchool":["KeyRole = 772230","6 */ new Role { Name = \"bone golem\"","17 */ new Role { Name = \"skeleton mage\"","31 */ new Role { Name = \"risen dead\""],
    "BloodSchool":["KeyServantTick = 772441"]}.items():
    original=(E/'MagicPlus/Schools'/(school+'.cs')).read_text(encoding='utf-8-sig')
    for field in fields: assert field in original,(school,field)
patch=[]
def write(path,s):
    before=(E/path).read_text(encoding='utf-8-sig') if (E/path).exists() else ''
    assert before!=s
    patch.extend(difflib.unified_diff(before.splitlines(True),s.splitlines(True),'a/'+path if before else '/dev/null','b/'+path))
    (work/path).write_text(s,encoding='utf-8-sig')
write('Eight.cs',(D/'Eight.cs').read_text(encoding='utf-8-sig'))
file='CreaturePaperdolls.cs'
s=(work/file).read_text(encoding='utf-8-sig').replace('static class CreaturePaperdolls','static partial class CreaturePaperdolls')
reg=''.join('harmony.CreateClassProcessor(typeof('+x+'Patch)).Patch();\n                ' for x in ('Facing','Step','Stand','Turn','Flinch'))
s=s.replace('_patched = true;',reg+'_patched = true;')
s=s.replace('int dir = Mathf.Clamp(actor.provider.currentDir, 0, 3);','int dir = run.Frames.GetLength(0)==8 ? Facing(run.Owner.angle) : Mathf.Clamp(actor.provider.currentDir, 0, 3);')
s=s.replace('int cw = (int)meta["cell"]![0]!, ch = (int)meta["cell"]![1]!;', '''int cw = (int)meta["cell"]![0]!, ch = (int)meta["cell"]![1]!;
                    var eight = Eight(key,cw,ch);
                    if (eight != null) return _clips[key] = eight;''')
s=s.replace('_clips.Clear();','''foreach (var entry in _clips.Values)
                if (entry != null)
                {
                    foreach (var frames in entry.Frames.Values)
                        foreach (var sprite in frames) UnityEngine.Object.Destroy(sprite);
                    UnityEngine.Object.Destroy(entry.Texture);
                }
            _clips.Clear();''')
s=s.replace("var set = Clips(key);","var set = ActorClips(c,key);")
s=s.replace("            public void Start(CharaActorPCC actor,", """            public static void CurrentPose(CharaActorPCC actor, ref Sprite[,] frames, ref int i)
            {
                if (_instance == null) return;
                foreach (var run in _instance._runs)
                {
                    if (run.Actor != actor || run.Owner != actor.owner || run.Frames.GetLength(0)!=8) continue;
                    frames=run.Frames;
                    i=Math.Min(frames.GetLength(1)-1,run.Displayed);
                    return;
                }
            }

            public void Start(CharaActorPCC actor,""")
s=s.replace("public float Fps, Time;", "public float Fps, Time; public int Displayed;")
s=s.replace("Sprite sprite = run.Frames[dir, frame];","run.Displayed=frame; Sprite sprite = run.Frames[dir, frame];")

assert "ActorClips(c,key)" in s and "run.Displayed=frame" in s
write(file,s)
file='ModSpriteFx.cs' 
s=(work/file).read_text(encoding='utf-8-sig').replace('tex = KeyedOut(tex);','''if (!System.IO.File.Exists(System.IO.Path.Combine(CustomRaceClassCreator.ModDirectory,"Texture",id+".alpha")))
                        tex = KeyedOut(tex);''')
write(file,s)
file='MagicPlus/Schools/SchoolSpells.cs'
s=(work/file).read_text(encoding='utf-8-sig').replace('string? fx = spell.Fx ?? assets.fx;', '''string? fx = spell.Fx ?? assets.fx;
                if (spell.School == "summoning" || spell.Id == 621429)
                {
                    string unique = "crcc_" + spell.Id;
                    if (ModSpriteFx.Has(unique)) fx = unique;
                }''')
write(file,s)
(dest/'CRCC.patch').write_bytes(''.join(patch).encode())
print('Staged source patch',len(patch))





