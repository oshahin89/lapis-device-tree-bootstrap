#!/usr/bin/env python3
"""Reproduce the archived K448 raw binary, replace only staged objects."""
import hashlib
import os
from pathlib import Path
import shlex
import shutil
import struct
import subprocess
import sys

repo=Path.cwd()
out=Path(sys.argv[1]).resolve()
base=repo/"artifacts/.gpu-k448-nonfinite.8jSfiU"
prior=repo/"artifacts/.gpu-k447-replay.HJIGoR"
build=repo/"build/mesa26-linux/build"
host=Path(os.environ.get("MESA_HOST",Path.home()/".local/opt/mesa-host"))
ninja=Path(os.environ.get("MESA_NINJA",Path.home()/".local/opt/mesa-venv/bin/ninja"))
env=os.environ|{"LD_LIBRARY_PATH":f"{host}/usr/lib/x86_64-linux-gnu:{host}/usr/lib/llvm-20/lib","ZERO_AR_DATE":"1"}
target="src/gallium/targets/lapis/liblapis_gallium.dylib"
obj=target+".p/lapis_target.c.o"
driver="src/gallium/drivers/panfrost"

def run(args,**kwargs):
    return subprocess.run(args,cwd=build,env=env,check=True,**kwargs)

outputs={}
for line in run([ninja,"-t","commands",target],capture_output=True,text=True).stdout.splitlines():
    args=shlex.split(line)
    if "-o" in args:
        outputs[args[args.index("-o")+1]]=args

replacements={
    obj:base/"lapis_target.o",
    driver+"/libpanfrost.a":prior/"libpanfrost.a",
    driver+"/libpanfrost-v11.a":prior/"libpanfrost-v11.a",
    "liblapis_drm.a":repo/"artifacts/.gpu-k442-live-views.59XDav/liblapis_drm.a",
}
def link(path):
    run([path if arg==target else replacements.get(arg,arg) for arg in outputs[target]])

def compile_object(object_path,name,source=None,dest=None):
    dest=dest or out/(name+".o")
    source=source or out/name
    run([dest if a==object_path else str(dest)+".d" if a==object_path+".d"
         else source if a.endswith("/"+name) else a for a in outputs[object_path]])
    return dest

link(out/"baseline.dylib")
assert (out/"baseline.dylib").read_bytes()==(base/"k448-raw.dylib").read_bytes()
print("K448 exact raw Gallium relink verified",flush=True)
replacements[obj]=compile_object(obj,"lapis_target.c")
common=driver+"/libpanfrost.a"
dest=compile_object(common+".p/pan_shader.c.o","pan_shader.c")
archive=out/"libpanfrost.a"
shutil.copyfile(prior/"libpanfrost.a",archive)
run([host/"usr/lib/llvm-20/bin/llvm-ar","rD",archive,dest])
replacements[common]=archive
if (out/"pan_csf.c").exists():
    csf=driver+"/libpanfrost-v11.a"
    original=compile_object(csf+".p/pan_csf.c.o","pan_csf.c",
        repo/"artifacts/.gpu-k441-txf.jJJhyL/mesa/src/gallium/drivers/panfrost/pan_csf.c",
        out/"baseline-pan_csf.c.o")
    old=run([host/"usr/lib/llvm-20/bin/llvm-ar","p",prior/"libpanfrost-v11.a","pan_csf.c.o"],capture_output=True).stdout
    assert original.read_bytes()==old,"Archived CSF source does not reproduce the deployed object"
    print("Exact archived CSF source object verified",flush=True)
    dest=compile_object(csf+".p/pan_csf.c.o","pan_csf.c")
    archive=out/"libpanfrost-v11.a"
    shutil.copyfile(prior/"libpanfrost-v11.a",archive)
    run([host/"usr/lib/llvm-20/bin/llvm-ar","rD",archive,dest])
    replacements[csf]=archive
link(out/"k450-raw.dylib")
signed=out/"liblapis_gallium.dylib"
shutil.copyfile(out/"k450-raw.dylib",signed)
theos=Path(os.environ.get("THEOS",Path.home()/"theos"))
run([theos/"toolchain/linux/iphone/bin/install_name_tool","-id","/hakios/lib/liblapis_gallium.dylib",signed])
with signed.open("r+b") as f:
    f.seek(8)
    f.write(struct.pack("<I",0x80000002))
run([repo/"reference/ldid/ldid","-Cadhoc","-S",signed])
print("K450 signed Gallium",hashlib.sha256(signed.read_bytes()).hexdigest())
