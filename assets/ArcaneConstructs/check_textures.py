"""Read back each DX10 chunk and compare the complete mip payload to the exported DDS."""
from pathlib import Path
import struct,zlib,sys
source=Path(__file__).resolve().parents[3]/'Build/FluxConstruct/Combined/Data'
def verify(data=source):
    b=(data/'FluxSummons - Textures.ba2').read_bytes()
    magic,v,kind,n,names=struct.unpack_from('<4sI4sIQ',b)
    assert (magic,v,kind)==(b'BTDX',2,b'DX10')
    p=32
    chunks=0
    files=set()
    for i in range(n):
        size,=struct.unpack_from('<H',b,names)
        path=b[names+2:names+2+size].decode()
        names+=2+size
        assert path.lower() not in files
        files.add(path.lower())
        d=(source/path).read_bytes()
        num,span,h,w,mips,fmt=struct.unpack_from('<BHHHBB',b,p+13)
        p+=24
        assert span==24 and d[:4]==b'DDS ' and struct.unpack_from('<II',d,12)==(h,w)
        assert struct.unpack_from('<I',d,28)[0] in (mips,0) and d[84:88]==b'DX10'
        assert struct.unpack_from('<I',d,128)[0]==fmt
        blocks=[]
        for j in range(num):
            off,packed,raw,lo,hi,marker=struct.unpack_from('<QIIHHI',b,p)
            p+=span
            assert marker==0xbaadf00d and lo<=hi<mips
            chunk=b[off:off+(packed or raw)]
            payload=zlib.decompress(chunk) if packed else chunk
            assert len(payload)==raw
            blocks.append((lo,hi,payload))
            chunks+=1
        blocks.sort()
        assert [m for lo,hi,_ in blocks for m in range(lo,hi+1)]==list(range(mips))
        assert b''.join(block[-1] for block in blocks)==d[148:],path
    assert names==len(b)
    print('Verified',n,'DDS payloads from',chunks,'archive chunks')

if __name__=='__main__':verify(Path(sys.argv[1]) if len(sys.argv)>1 else source)
