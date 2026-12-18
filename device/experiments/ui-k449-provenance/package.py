#!/usr/bin/env python3
"""Build private K449 payload with verified K448 base and exact component allowlist."""
import gzip,hashlib,shutil,struct,subprocess,sys,zipfile
from pathlib import Path
sys.path[:0]=['tools','tools/ios-sweet','reference/hakios-xnu-kernel/tools/apfs']
import apfs
import lapis_boot_pack as boot
import lapis_lz4 as lz4
import mkpayload
out=Path(sys.argv[1]).resolve();mode=sys.argv[2]
assert mode in ('late','active','allocator')
base=Path('artifacts/.gpu-k448-nonfinite.ArHXxo'); audit=Path('artifacts/.gpu-content-audit')
old_kernel=Path('artifacts/.gpu-k439-display.4V7UOy/kernel.macho'); new_kernel=out/'kernel.macho'
def sha(b):return hashlib.sha256(b).hexdigest()
def inventory(path):
    c=apfs.Container(str(path))
    try:
        v=apfs.pick_volume(c,'root')
        return {name:(kind,i.mode,i.owner,i.group,sha(i.contents()) if i.is_reg or i.is_link else '')
                for name,_,ident,kind in apfs.walk(v,apfs.ROOT_DIR_INO_NUM) for i in [v.inode(ident)]}
    finally:c.close()
paths={'/bin/lapis_content_test':out/'out/lapis_content_test'}
if mode!='allocator':paths['/lib/HakiosMetal.bundle/HakiosMetal']=out/'out/HakiosMetal.bundle/HakiosMetal'
new_root=out/'root';shutil.copytree(base/'root',new_root,symlinks=True)
for path,candidate in paths.items():(new_root/path.lstrip('/')).write_bytes(candidate.read_bytes())
subprocess.run([sys.executable,'reference/hakios-xnu-kernel/tools/apfs/mkapfs.py','-z','-o',out/'root.apfs',f'root={new_root}'],check=True)
a,b=inventory(base/'root.apfs'),inventory(out/'root.apfs');assert a.keys()==b.keys();assert {p for p in a if a[p]!=b[p]}==paths.keys()
stock=Path('device/os4011_readback/boot.img').read_bytes();assert sha(stock)=='93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90'
image=(base/'k448-nonfinite-a.img').read_bytes();assert sha(image)=='8e7c3b5cc5de655e5a7f1359fcc514578112e3f3312c6a8d8c114c021e35363b'
raw=lz4.decompress(boot.verify_layout(stock,image)['kernel']);off=raw.index(b'SWEETXNU\x01\0\0\0');android,=struct.unpack_from('<Q',raw,0x20)
args=raw[off+mkpayload.CMDLINE:off+mkpayload.SEG_TABLE].split(b'\0',1)[0].decode()
assert {'lapisgpu=1','metal=1','metal_diag=1','lapismodem_state=45'}<=set(args.split())
def payload(rd,kernel):return mkpayload.build(str(kernel),str(audit/'k414-adt-repack.bin'),args,str(audit/'k414-ramdisk0.apfs'),str(rd))[0]
old=payload(base/'root.apfs',old_kernel);new=payload(out/'root.apfs',new_kernel)
assert raw[off:off+len(old)]==old and off+max(len(old),len(new))<=android and not any(raw[off+len(old):android])
combined=raw[:off]+new+bytes(android-off-len(new))+raw[android:]
result=boot.assemble(image,lz4.compress(combined));assert len(result)==len(stock)==67108864
assert lz4.decompress(boot.verify_layout(stock,result)['kernel'])==combined
stem=f'k449-{mode}-a.img';(out/stem).write_bytes(result)
archive=gzip.compress(result,compresslevel=9,mtime=0);(out/(stem+'.gz')).write_bytes(archive)
step=(len(archive)+3)//4;chunks=[];files=[out/stem,out/(stem+'.gz')]
for i in range(4):
    p=out/f'k449-{mode}-part-{i+1:02}.zip';entry=f'{stem}.gz.part-{i+1:02}'
    with zipfile.ZipFile(p,'w',zipfile.ZIP_STORED) as z:z.writestr(entry,archive[i*step:(i+1)*step])
    with zipfile.ZipFile(p) as z:assert z.testzip() is None;chunks.append(z.read(entry))
    files.append(p)
assert b''.join(chunks)==archive and gzip.decompress(archive)==result
(out/'SHA256SUMS').write_text(''.join(f'{sha(p.read_bytes())}  {p.name}\n' for p in files))
print('Verified exact K448 base, embedded APFS replacements',list(paths),'kernel',sha(new_kernel.read_bytes()),'same Android tail and boot args')
for p in files:print(p.name,p.stat().st_size,sha(p.read_bytes()))
