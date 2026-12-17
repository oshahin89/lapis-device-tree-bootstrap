#!/bin/bash
# Run from the repository root with the verified K205 and K422 local artifacts.
set -euo pipefail
umask 077
export PYTHONDONTWRITEBYTECODE=1
o=artifacts/.gpu-k423-k205-gallium
mkdir -p "$o"/abi
python3 - "$o" <<'PY'
from pathlib import Path as P
import hashlib,os,struct,subprocess,sys
sys.path[:0]=['tools','tools/ios-sweet','reference/hakios-xnu-kernel/tools/apfs']
import apfs,lapis_boot_pack as boot,lapis_lz4 as lz4,mkpayload
o=P(sys.argv[1])
def sha(b): return hashlib.sha256(b).hexdigest()
def extract(image):
 stock=P('device/os4011_readback/boot.img').read_bytes()
 raw=lz4.decompress(boot.verify_layout(stock,image.read_bytes())['kernel'])
 i=raw.index(b'SWEETXNU\x01\0\0\0'); raw=raw[i:]
 n=struct.unpack_from('<I',raw,12)[0]
 off,len_=struct.unpack_from('<2Q',raw,mkpayload.SEG_TABLE + 32*(n-1)+16)
 fd=os.memfd_create('lapis-k205-root'); os.write(fd,raw[off:off+len_])
 c=apfs.Container('/proc/self/fd/'+str(fd)); v=apfs.pick_volume(c,None)
 files={}
 for path,_,fid,dt in apfs.walk(v,apfs.ROOT_DIR_INO_NUM):
  if path in ('/lib/liblapis_gallium.dylib', '/lib/HakiosMetal.bundle/HakiosMetal'): files[path]=v.inode(fid).contents()
 c.close(); os.close(fd)
 return files
old=extract(P('artifacts/.xnu27-k205/k205a.img'))
assert sha(old['/lib/HakiosMetal.bundle/HakiosMetal'])=='b1ecc359e790105a81fc735bc75fada7ccb299992a243a0c9db352ca598413f8'
g=old['/lib/liblapis_gallium.dylib']
assert sha(g)=='c2c6483d17469579d3238df06b77f9d3938bd5d474865c99906dada8cd4340b8'
assert struct.unpack_from('<4I',g,0)==(0xfeedfacf,0x100000c,0x80000002,6)
now=P('artifacts/.gpu-shader-cache-k422/root')
lib=o/'abi/liblapis_gallium.dylib'; lib.write_bytes(g)
def run(*argv): return subprocess.check_output(argv,text=True)
exports=lambda p:set(run('llvm-nm','-gjU',str(p)).split())
oldex=exports(lib)
newex=exports(now/'lib/liblapis_gallium.dylib')
debug={"_lapis_content_"+x for x in ('context','resource','fbfetch','batch','active_batch','attachment')}
assert oldex<=newex and newex-oldex==debug
for path in sorted((now/'lib').rglob('*'))+sorted((now/'bin').rglob('*')):
 if not path.is_file() or path.read_bytes()[:4]!=b'\xcf\xfa\xed\xfe':
  continue
 for ln in run('llvm-nm','-m',str(path)).splitlines():
  if '(undefined)' not in ln or '(from liblapis_gallium)' not in ln: continue
  name=ln.split(' (from liblapis_gallium)',1)[0].split()[-1]
  assert name in oldex or (name in debug and 'weak external' in ln),(str(path),ln)
for p in [lib,now/'lib/liblapis_gallium.dylib']:
 dep=run('llvm-objdump','--macho','--dylibs-used',str(p)).splitlines()[1:]
 if p==lib: deps0=dep
 else: assert dep==deps0
print('K205 dylib extracted from verified boot layout; existing consumers resolve, only weak tracing imports absent')
PY
cp -a artifacts/.gpu-shader-cache-k422/root "$o/root"
cat "$o/abi/liblapis_gallium.dylib" > "$o/root/lib/liblapis_gallium.dylib"
python3 reference/hakios-xnu-kernel/tools/apfs/mkapfs.py -z -o "$o/root.apfs" "root=$o/root"
python3 - <<'PY'
from pathlib import Path as P
import hashlib,struct,sys
sys.path[:0]=['tools','tools/ios-sweet','reference/hakios-xnu-kernel/tools/apfs']
import lapis_boot_pack as boot, lapis_lz4 as lz4, mkpayload, apfs
a=P('artifacts/.gpu-content-audit'); b=P('artifacts/.gpu-present-cache-live'); prev=P('artifacts/.gpu-shader-cache-k422'); o=P('artifacts/.gpu-k423-k205-gallium')
sha=lambda x:hashlib.sha256(x).hexdigest()
def fs(path):
 c=apfs.Container(str(path)); v=apfs.pick_volume(c,'root'); r={}
 for name,_,fid,dt in apfs.walk(v,apfs.ROOT_DIR_INO_NUM):
  i=v.inode(fid); r[name]=(dt,i.mode,i.owner,i.group,sha(i.contents()) if i.is_reg or i.is_link else '')
 c.close()
 return r
f,g=fs(prev/'root.apfs'),fs(o/'root.apfs')
assert f.keys()==g.keys()
diff=[k for k in f if f[k]!=g[k]]
assert diff==['/lib/liblapis_gallium.dylib'] and f[diff[0]][:-1]==g[diff[0]][:-1],diff
assert g[diff[0]][-1]=='c2c6483d17469579d3238df06b77f9d3938bd5d474865c99906dada8cd4340b8'
print('APFS inventory verified: only K205 Gallium replaces K422 Gallium across',len(f),'entries',flush=True)
stock=P('device/os4011_readback/boot.img').read_bytes()
old=(prev/'k422-shader-cachea.img').read_bytes()
assert sha(old)=='5a4959325ba1c5e0594397732df36a7cbd7754e7f35df4fe5178908548fa59f5'
assert sha(stock)=='93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90'
args=(a/'package/k416.cmdline.txt').read_text().strip()
assert {'metal=1','lapisgpu=1','metal_diag=1','lapismodem_state=45'} <= set(args.split())
def pack(rd):
 return mkpayload.build(str(b/'kernel.macho'),str(a/'k414-adt-repack.bin'),args,str(a/'k414-ramdisk0.apfs'),str(rd))[0]
base=pack(prev/'root.apfs')
new=pack(o/'root.apfs')
raw=lz4.decompress(boot.verify_layout(stock,old)['kernel'])
idx=raw.index(base)
android=struct.unpack_from('<Q',raw,0x20)[0]
assert raw.count(base)==1 and idx+len(base)<=android and not any(raw[idx+len(base):android])
assert idx+len(new)<=android
newraw=raw[:idx]+new+bytes(android-idx-len(new))+raw[android:]
assert newraw[:idx]==raw[:idx] and newraw[android:]==raw[android:]
img=boot.assemble(old,lz4.compress(newraw))
assert len(img)==len(old)==67108864 and lz4.decompress(boot.verify_layout(stock,img)['kernel'])==newraw
name='k423-k205-galliuma.img'
(o/name).write_bytes(img)
(o/'SHA256SUMS').write_text(f'{sha(img)}  {name}\n')
print('Verified boot image, unchanged current kernel, ADT, boot arguments and Android tail:',sha(img))
PY
(cd "$o"; sha256sum -c SHA256SUMS)
