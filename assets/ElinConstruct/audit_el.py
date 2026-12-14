from pathlib import Path
from PIL import Image
import json,collections,sys
E=Path(sys.argv[1])
D=Path(__file__).resolve().parent
out=D.parents[2]/'Build/ElinConstruct'
def check(p,n):
    im=Image.open(p).convert('RGBA')
    w,h=im.width//n,im.height//4
    assert im.size==(w*n,h*4)
    return [[im.crop((i*w,j*h,(i+1)*w,(j+1)*h)) for i in range(n)] for j in range(4)]
report={}
for p in sorted((E/'Paperdolls/Anim').glob('anim_*.json')):
    key=p.stem[5:]
    a=check(p.with_suffix('.png'),10)
    b=check(E/'Actor/PCC/crcc'/('pcc_body_'+key+'.png'),4)
    rows=[x+y for x,y in zip(b,a)]
    report[key]=[[len({im.tobytes() for im in row[i:j] if im.getbbox()}) for i,j in [(0,4),(4,8),(8,12),(12,14)]] for row in rows]
print(len(report),collections.Counter(tuple(r) for v in report.values() for r in v).most_common(12))
print([k for k,v in report.items() if any(r!=[4,4,4,2] for r in v)][:16])
(out/'motion-audit.json').write_text(json.dumps(report,indent=1))
