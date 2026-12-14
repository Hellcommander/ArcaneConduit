"""Read local archive metadata and selected record links. No vanilla assets are exported."""
from pathlib import Path
import sys,json,re,struct,mmap,zlib,collections
root=Path(__file__).resolve().parents[3]
out=root/'Build/SpellVisuals'
sys.path[:0]=[str(root/'SFMAG/tools'),str(root/'ArcaneConduit/tools')]
import ba2
from material_links import Nif
def scan():
    index={}
    for suffix in ['Meshes01','Meshes02','MeshesPatch','Particles','Animations']:
        p=root/'Data'/('Starfield - '+suffix+'.ba2')
        for _,name,*coords in ba2.iter_names(p,('/powers/','starbornpower','gravdash','supernova','gravitywell','solarflare','particlebeam','anti_gravity','antigravity','gravwave','starborn/power')):
            name=name.lower().replace('\\','/')
            index[name]=(suffix,*coords)
    (out/'reference-index.json').write_text(json.dumps(index,indent=1))
    print(collections.Counter(k.split('.')[-1] for k in index))
def records():
    result={}
    with (root/'Data/Starfield.esm').open('rb') as f,mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as b:
        i=24+struct.unpack_from('<I',b,4)[0]
        while i<len(b):
            assert b[i:i+4]==b'GRUP'
            end=i+struct.unpack_from('<I',b,i+4)[0]
            if b[i+8:i+12] in b'SPEL MGEF PROJ HAZD EXPL ARTO EFSH STAT ACTI IMAD IPDS IPCT LIGH MSTT WTHR'.split():
                i+=24
                while i<end:
                    sig,n,flags,fid=struct.unpack_from('<4sIII',b,i)
                    if sig==b'GRUP':i+=n;continue
                    i+=24
                    blob=b[i:i+n];i+=n
                    if flags&0x40000:blob=zlib.decompress(blob[4:])
                    if not blob.startswith(b'EDID'):continue
                    name=blob[6:blob.index(b'\0',6)].decode('latin1')
                    if not re.search('power|starborn|grav|supernova|solarflare|particlebeam|eternalharvest|sunless|lifeform|parallelself|elementalpull|phasedtime|voidform|reactive.?shield|personalatmosphere|sense.?star|precog|innerdemon|moonform|alienreanim|creatorspeace|earthbound|vacuum|timeslow|solar.?burst',name,re.I):continue
                    fields=[];pos=0
                    while pos+6<=len(blob):
                        t,l=struct.unpack_from('<4sH',blob,pos);pos+=6
                        fields.append((t.decode('latin1'),blob[pos:pos+l]));pos+=l
                    result[fid]=(sig.decode(),name,fields)
            i=end
    report={}
    for fid,(sig,name,fields) in result.items():
        links={}
        for tag,value in fields:
            if tag in ('EDID','PTCL','FULL','MODL','OBND'):continue
            for off in range(0,len(value)-3,4):
                ref=struct.unpack_from('<I',value,off)[0]
                if ref in result and ref!=fid:links[f'{tag}+{off}/{ref:X}']=result[ref][1]
        particles=[m.decode('latin1') for t,v in fields if t=='PTCL' for m in re.findall(rb'(?i)particles[^\x00]*?\.psfx',v)]
        report[name]=[sig,f'{fid:X}',[t for t,v in fields],[v.rstrip(b'\0').decode('latin1') for t,v in fields if t=='MODL'],links,particles]
    (out/'reference-records.json').write_text(json.dumps(report,indent=1))
    print(collections.Counter(v[0] for v in report.values()))
if __name__=='__main__':scan();records()
