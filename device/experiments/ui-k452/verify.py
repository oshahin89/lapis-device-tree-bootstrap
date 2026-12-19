"""Private-stage validation of ad hoc code pages and deployed diagnostic paths."""
from pathlib import Path
from struct import unpack_from as u
from hashlib import sha256,sha1
import sys,json

def pages(b):
    assert u('<I',b)[0]==0xfeedfacf
    pos=32
    for _ in range(u('<I',b,16)[0]):
        cmd,size=u('<II',b,pos)
        if cmd==0x1d:break
        pos+=size
    else:raise ValueError('no embedded signature')
    off,n=u('<II',b,pos+8)
    magic,size,count=u('>III',b,off)
    assert magic==0xfade0cc0 and size<=n<=len(b)-off
    verified=0
    for j in range(count):
        slot,d=u('>II',b,off+12+j*8)
        c=off+d
        if u('>I',b,c)[0]!=0xfade0c02:continue
        length,version,flags,start,ident,special,num,limit=u('>8I',b,c+4)
        width,kind,platform,shift=u('4B',b,c+36)
        step=1<<shift
        assert num and limit==off and num==(limit+step-1)//step and start+num*width<=length<=size-d
        digest={1:sha1,2:sha256}[kind]
        assert digest().digest_size==width
        for i in range(num):
            target=c+start+i*width
            assert digest(b[i*step:min(limit,(i+1)*step)]).digest()==b[target:target+width]
        verified+=num
    assert verified
    return verified

if __name__=='__main__':
    if not __debug__:raise RuntimeError('assertions required')
    root=Path(sys.argv[1])
    for v in 'iogl':
        out=root/v
        for file,digest in json.loads((out/'VALIDATED').read_text())['components'].items():
            data=(out/file).read_bytes()
            assert sha256(data).hexdigest()==digest
            if file!='kernel.macho':print(v,file,pages(data))
        plugin=(out/'out/HakiosMetal.bundle/HakiosMetal').read_bytes()
        test=(out/'out/lapis_content_test').read_bytes()
        lib=(out/'liblapis_gallium.dylib').read_bytes()
        assert (b'K452 BACKING' in plugin)==(v=='o')
        assert (b'K452 OBS END' in test)==(v=='o')
        assert (b'K452 SELECT' in plugin)==(v=='l')
        assert (b'K451 SAMPLES' in lib)==(v in 'ol')
        assert sha256((out/'lapis_count').read_bytes()).hexdigest()=='a813b36791d55102071d4633127158028e3ffac359cfbe20569074e042d9a372'
        assert (out/'root/bin/var_store.real').is_file()
    b=bytearray(test)
    b[512]^=1
    try:pages(b)
    except AssertionError:pass
    else:raise AssertionError('changed page accepted')
