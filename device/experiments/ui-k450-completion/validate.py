#!/usr/bin/env python3
"""Offline validation gate for a staged K450 variant; no device operations."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile

HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[2]

def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()

def check_sources(out, variant):
    root=Path("artifacts/.gpu-k449-allocator.J2L2bB")
    if variant=="isolated":
        old=(root/"lapis_content_test.m").read_text()
        new=(out/"lapis_content_test.m").read_text()
        def exact(s,a,b):return s[s.index(a):s.index(b,s.index(a))]
        assert exact(old,"static const struct scenario scenarios[]","static const unsigned k449_order[]")==exact(new,"static const struct scenario scenarios[]","static const unsigned k450_order[]")
        assert exact(old,"static void fullscreen","static int run_case")==exact(new,"static void fullscreen","struct k450_resources")
        assert "static const unsigned k450_order[]={2,16,2,16,16,2,2,16,2,16};" in new
        assert "indexCount:24 indexType:MTLIndexTypeUInt16" in old and "indexCount:24 indexType:MTLIndexTypeUInt16" in new
        assert "plan->clear?MTLLoadActionClear:MTLLoadActionLoad" in new
        assert "MTLClearColorMake(.375,.375,.375,.375)" in new
        assert "v[i]=0x3000" in new
        assert "reuse=record==8?&resources:NULL" in new
        for name in ("replay_data.h","k448_private.h","lapis_test_air.h","k444_spatial.h","r32-oracle.h"):
            assert sha(root/name)==sha(out/name)
    else:
        s=(out/"lapis_hakios_metal.c").read_text()
        assert "k450_live_epoch" in s
        assert ("#define K448_ACTIVE 1" in s)==(variant=="active")
    assert "lapis_k450_cache_graphics();" in (out/"HakiosMetalCA.m").read_text()

def run(args):
    print("$"," ".join(map(str,args)),flush=True)
    r=subprocess.run(args,check=True,capture_output=True,text=True)
    print(r.stdout[-1600:],end="")
    return r.stdout

def main():
    p=argparse.ArgumentParser()
    p.add_argument("out",type=Path)
    p.add_argument("variant",choices=("isolated","passive","active"))
    p.add_argument("common",type=Path)
    p.add_argument("native_log",type=Path)
    args=p.parse_args()
    out=args.out;common=args.common
    assert not (out/"VALIDATED").exists()
    assert sha(out/"liblapis_gallium.dylib")==sha(common/"liblapis_gallium.dylib")
    log=(common/"build.log").read_text()
    assert "K448 exact raw Gallium relink verified" in log
    assert "Exact archived CSF source object verified" in log
    assert "K450 signed Gallium "+sha(common/"liblapis_gallium.dylib") in log
    assert "PASS native v11 table 7" in args.native_log.read_text()
    check_sources(out,args.variant)
    run(["python3","device/experiments/shader-cache/test-cache.py"])
    run(["python3","device/experiments/shader-cache/test-order.py"])
    run(["python3",str(HERE/"test-native-completion.py")])
    run(["python3",str(HERE/"test-audit.py")])
    if args.variant!="isolated":run(["python3",str(HERE/"test-phase.py")])
    if args.variant=="active":run(["python3",str(HERE/"test-active.py")])
    run(["python3","device/experiments/ui-k443-native-views/test-view-contract.py",str(common)])
    run(["python3","device/experiments/ui-k444-spatial/spatial-oracle.py"])
    run(["python3","device/experiments/mobile-lab/test-flash.py"])
    with tempfile.TemporaryDirectory() as tmp:
        mesa=Path("build/mesa26-linux/mesa-26.3.1")
        b=Path("build/mesa26-linux/build")
        exe=Path(tmp)/"fbd"
        run(["cc","-std=gnu11","-Wno-shift-count-overflow","-DUTIL_ARCH_LITTLE_ENDIAN=1","-DUTIL_ARCH_BIG_ENDIAN=0",
             *["-I"+str(x) for x in (mesa/"src",mesa/"src/panfrost",mesa/"include",b/"src",b/"src/panfrost",b/"include")],
             str(HERE/"test-fbd.c"),"-lm","-o",str(exe)])
        run([str(exe)])
        # Existing fixed-record parser + bounds tests, not a new storage layout.
        exe=Path(tmp)/"retained"
        run(["cc","-std=c11","-Wall","-Wextra","-Werror","device/experiments/ui-k439-display/test-retention.c","-o",str(exe)])
        run([str(exe)])
    captures=Path(".codex-attachments/3e7d0eba-ccee-417a-a477-b1abc73b1e01")
    files=[next(captures.rglob(f"K449-{name}*.bin")) for name in ("LATE","ACTIVE","ALLOCATOR")]
    assert "PASS Allocator" in run(["python3","device/experiments/ui-k449-provenance/audit-k449.py",*map(str,files)])
    previous=Path(".codex-attachments/f20c965c-e2b4-42c8-86a5-cf1d7c039b2f")
    files=[next(previous.rglob(f"{name}*.bin")) for name in ("K429-BASELINE","K448-NONFINITE","K448-EARLY-READBACK")]
    assert "PASS 32 maps" in run(["python3","device/experiments/ui-k449-provenance/audit-k448.py",*map(str,files)])
    components=("kernel.macho","cache-init","liblapis_gallium.dylib","out/lapis_content_test","out/HakiosMetal.bundle/HakiosMetal")
    for name in components:assert (out/name).stat().st_size>0
    manifest={"variant":args.variant,"components":{name:sha(out/name) for name in components},
              "source_commit":subprocess.check_output(["git","rev-parse","HEAD"],text=True).strip(),
              "native_regression":sha(args.native_log),"scope":"host/static, no hardware validation"}
    (out/"VALIDATED").write_text(json.dumps(manifest,indent=2)+"\n")
    print("PASS validation gate",args.variant)

if __name__=="__main__":main()
