"""Generate defined, host-only RT2 fetch references. No GPU execution implied."""
import struct
from hashlib import sha256
from pathlib import Path
import sys
def f32(x):return struct.pack('<f',x)
def half(x):return struct.pack('<e',x)
def fixture(mode):
    # RT1 has a zero write mask. RT2 quarter seed, half on the left half.
    # The first read, ordinary writer, overlapping read-modify-write and
    # restart use distinct expected contents even with the same attachments.
    for y in range(64):
        for x in range(64):
            seed=.5 if x<32 else .25
            v=seed
            if mode in ('mixed','restart','copy') and y<32:v=.75
            if mode in ('restart','copy'):v=struct.unpack('<f',f32(v))[0]
            if mode=='overlap':
                for left in (0,16):
                    if left<=x<left+32:v+=.125
            yield half(v)+half(0)+half(0)+half(1),half(.375)*4,f32(v)
def reference(mode):
    for p in range(4096):
        x,y=p%64,p//64
        n=(4 if x<32 else 2)
        if mode=='overlap':n+=(1,2,1,0)[x//16]
        elif mode!='first' and y<32:n=6
        yield struct.pack('<8ef',n/8,0,0,1,*([.375]*4),n/8)
def run(directory=None):
    result={}
    for mode in ('first','mixed','overlap','restart','copy'):
        rows=list(fixture(mode))
        raw=b''.join(b''.join(p) for p in rows)
        assert raw==b''.join(reference(mode))
        result[mode]=sha256(raw).hexdigest()
        if directory:
            # Future private replay output, tightly packed planes. Fail on any missing path.
            for k in range(3):
                assert (directory/f'{mode}-rt{k}').read_bytes()==b''.join(p[k] for p in rows)
            assert (directory/f'{mode}-post-store').read_bytes()==b''.join(p[2] for p in rows)
    assert len(set(result.values()))==3 and result['mixed']==result['restart']==result['copy']
    # Lapis UNORM16 versus true FP16. Preserve alpha even when RGB is almost black.
    rgba=(166,202,154,65535)
    decoded=tuple(u/65535 for u in rgba)
    assert max(decoded[:3])<.004 and min(decoded)>0 and decoded[3]==1
    assert half(decoded[3])==b'\x00\x3c' and all(half(c)!=half(0) for c in decoded)
    print('PASS defined attachment references',result)
if __name__=='__main__':run(Path(sys.argv[1]) if len(sys.argv)>1 else None)
