#!/usr/bin/env python3
"""Package an independently validated K450 variant from the exact K449 image."""
import argparse
import gzip
import hashlib
import json
import shutil
import struct
import subprocess
import sys
import zipfile
from pathlib import Path
from runpy import run_path

sys.path[:0]=["tools","tools/ios-sweet","reference/hakios-xnu-kernel/tools/apfs"]
import apfs
import lapis_boot_pack as boot
import lapis_lz4 as lz4
import mkpayload

p=argparse.ArgumentParser(description=__doc__)
p.add_argument("out",type=Path)
p.add_argument("variant",choices=("isolated","passive","active"))
p.add_argument("--mode",choices=("COLD","WARM","RESTORE"),default="COLD")
p.add_argument("--snapshot")
p.add_argument("--pin")
p.add_argument("--resume-root",action="store_true")
a=p.parse_args()
out=a.out.resolve()
variant=a.variant
base_name,old_stem,expected={
    "isolated":("allocator.J2L2bB","allocator","851f6f6a5473136ad3c241b1179c254420e23f58bbfb8aa738fb982cdec9c934"),
    "passive":("late.C0CHNF","late","4fdf20597ae022af626cebc6a46bc0e02958a98dd13ff64a988005437ddc4034"),
    "active":("active.LIIKeM","active","3e9a59a39f31fa5bd14202d67a2e6c541e1bccc5ac056cb6cc2de712e67d5064"),
}[variant]
base=Path("artifacts/.gpu-k449-"+base_name)
audit=Path("artifacts/.gpu-content-audit")
def sha(b):return hashlib.sha256(b).hexdigest()

def inventory(path):
    c=apfs.Container(str(path))
    try:
        v=apfs.pick_volume(c,"root")
        return {name:(kind,i.mode,i.owner,i.group,sha(i.contents()) if i.is_reg or i.is_link else "")
                for name,_,ident,kind in apfs.walk(v,apfs.ROOT_DIR_INO_NUM) for i in [v.inode(ident)]}
    finally:c.close()

assert (out/"VALIDATED").is_file(),"Run the offline validation gate first"
validated=json.loads((out/"VALIDATED").read_text())
assert validated["variant"]==variant
for name,digest in validated["components"].items():
    assert sha((out/name).read_bytes())==digest,name
paths={
    "/bin/lapis_content_test":out/"out/lapis_content_test",
    "/lib/HakiosMetal.bundle/HakiosMetal":out/"out/HakiosMetal.bundle/HakiosMetal",
    "/lib/liblapis_gallium.dylib":out/"liblapis_gallium.dylib",
}
new_root=out/"root"
if not a.resume_root:
    shutil.copytree(base/"root",new_root,symlinks=True)
    for path,candidate in paths.items():
        (new_root/path.lstrip("/")).write_bytes(candidate.read_bytes())
    stage=run_path("device/experiments/shader-cache/stage.py")["stage"]
    stage(new_root,out/"cache-init",a.mode,a.snapshot,a.pin)
    subprocess.run([sys.executable,"reference/hakios-xnu-kernel/tools/apfs/mkapfs.py","-z","-o",out/"root.apfs",f"root={new_root}"],check=True)
else:
    assert (out/"root.apfs").is_file()
    rc=(new_root/"etc/rc").read_text()
    command="/hakios/bin/lapis_cache_init "+" ".join(x for x in (a.mode,a.snapshot,a.pin) if x)
    assert command in rc.splitlines() and rc.splitlines()[-1]=="exec /sbin/launchd.darwin"
    assert not list(out.glob("k450-*-a.img"))
old,new=inventory(base/"root.apfs"),inventory(out/"root.apfs")
assert set(new)-set(old)=={"/bin/lapis_cache_init"} and set(old)<=set(new)
changed={name for name in old if old[name]!=new[name]}
expected_changed={path for path,candidate in paths.items() if old[path][-1]!=sha(candidate.read_bytes())}|{"/etc/rc"}
assert changed==expected_changed,changed
for path,candidate in paths.items():
    assert new[path][-1]==sha(candidate.read_bytes())
assert new["/bin/lapis_cache_init"][-1]==sha((out/"cache-init").read_bytes())
assert new["/etc/rc"][-1]==sha((new_root/"etc/rc").read_bytes())
assert new["/bin/lapis_cache_init"][1]&0o777==0o755
stock=Path("device/os4011_readback/boot.img").read_bytes()
assert sha(stock)=="93887bd142c3e272eed9678a93b79ec348582c0f661c90abb80c3b1d68831e90"
image=(base/f"k449-{old_stem}-a.img").read_bytes()
assert sha(image)==expected
raw=lz4.decompress(boot.verify_layout(stock,image)["kernel"])
off=raw.index(b"SWEETXNU\x01\0\0\0")
android,=struct.unpack_from("<Q",raw,0x20)
args=raw[off+mkpayload.CMDLINE:off+mkpayload.SEG_TABLE].split(b"\0",1)[0].decode()
assert {"lapisgpu=1","metal=1","metal_diag=1","lapismodem_state=45","var_store=1"}<=set(args.split())
def payload(rd,kernel):
    return mkpayload.build(str(kernel),str(audit/"k414-adt-repack.bin"),args,str(audit/"k414-ramdisk0.apfs"),str(rd))[0]
old_payload=payload(base/"root.apfs",base/"kernel.macho")
new_payload=payload(out/"root.apfs",out/"kernel.macho")
assert raw[off:off+len(old_payload)]==old_payload
assert off+max(len(old_payload),len(new_payload))<=android and not any(raw[off+len(old_payload):android])
combined=raw[:off]+new_payload+bytes(android-off-len(new_payload))+raw[android:]
result=boot.assemble(image,lz4.compress(combined))
assert len(result)==len(stock)==67108864
assert lz4.decompress(boot.verify_layout(stock,result)["kernel"])==combined
assert combined[android:]==raw[android:]
suffix="" if a.mode=="COLD" else "-"+a.mode.lower()
stem=f"k450-{variant}{suffix}-a.img"
(out/stem).write_bytes(result)
archive=gzip.compress(result,compresslevel=9,mtime=0)
(out/(stem+".gz")).write_bytes(archive)
step=(len(archive)+3)//4
chunks=[]
files=[out/stem,out/(stem+".gz")]
for i in range(4):
    path=out/f"k450-{variant}{suffix}-part-{i+1:02}.zip"
    entry=f"{stem}.gz.part-{i+1:02}"
    with zipfile.ZipFile(path,"w",zipfile.ZIP_STORED) as z:z.writestr(entry,archive[i*step:(i+1)*step])
    with zipfile.ZipFile(path) as z:
        assert z.testzip() is None
        chunks.append(z.read(entry))
    files.append(path)
assert b"".join(chunks)==archive and gzip.decompress(archive)==result
(out/"SHA256SUMS").write_text("".join(f"{sha(path.read_bytes())}  {path.name}\n" for path in files))
print("Verified exact K449 base, Android tail and boot args; intentional changes",sorted(changed),"+ /bin/lapis_cache_init")
for file in files:print(file.name,file.stat().st_size,sha(file.read_bytes()))
for file in (out/"kernel.macho",out/"root.apfs",out/"cache-init",*paths.values()):
    print("COMPONENT",file.name,file.stat().st_size,sha(file.read_bytes()))
