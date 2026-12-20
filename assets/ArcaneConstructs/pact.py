from pathlib import Path
import sys,zipfile
root=Path(__file__).resolve().parents[3]
sys.path.insert(0,str(root/'ArcaneConduit/tools'))
import ba2_pack as ba
w=root/'Build/FluxTraversal'
stage=root/'Build/FluxConstruct/Combined/Data'
main='FluxSummons - Main.ba2'
def key(k):return k.lower().replace(chr(92),'/')
with zipfile.ZipFile(w/'FluxTraversal-MO2.zip') as z:
    (w/'pact-motion.ba2').write_bytes(z.read(main))
old={key(k):v for k,v in ba.read(w/'pact-motion.ba2')}
base=ba.read(stage/main)
assert old.keys()<={key(k) for k,v in base}
def motion(k):return k.endswith(('.af','.afx')) or '/animationoffsets/' in k
assert sum(k.endswith('.af') for k in old)==102
merged=[(k,old[key(k)] if motion(key(k)) else v) for k,v in base]
path=w/'pact.ba2'
ba.write(merged,path)
assert dict(ba.read(path))==dict(merged)
with zipfile.ZipFile(w/'FluxPact-MO2.zip','w',zipfile.ZIP_DEFLATED) as z:
    z.write(path,main)
    for file in ['FluxSummons.esm','FluxSummons - Textures.ba2']:z.write(stage/file,file)
print('Merged',len(merged),'files')
