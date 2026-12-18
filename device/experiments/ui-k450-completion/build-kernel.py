#!/usr/bin/env python3
"""Reproduce exact K449 kernel link, then replace only the observed GPU object."""
import json,shlex,struct,subprocess,sys
from pathlib import Path
repo=Path.cwd(); out=Path(sys.argv[1]).resolve(); mode=sys.argv[2]
base=repo/('artifacts/.gpu-k449-allocator.J2L2bB' if mode=='isolated' else 'artifacts/.gpu-k449-late.4wcD6I')
objdir=repo/'artifacts/.gpu-content-audit/xnu-build-src/BUILD/obj/DEVELOPMENT_ARM64_BCM2837'
deps=repo/'reference/xnu-12377-hakios-deps'
name='lapis_gpu'; obj=name+'.o'
job=json.JSONDecoder().raw_decode((objdir/'bsd/DEVELOPMENT'/ (obj+'.json')).read_text())[0]
mapping={job['file']:str(out/(name+'.c')),obj:str(out/obj),name+'.d':str(out/(name+'.d'))}
args=[mapping.get(a,a) for a in job['arguments']]
subprocess.run(args+['-I'+str(Path(job['file']).parent)],cwd=job['directory'],check=True)
original=base/obj if mode=='isolated' else repo/'artifacts/.gpu-k439-display.4V7UOy'/obj
link=shlex.split((objdir/'.LDFLAGS').read_text().strip('\n\x00'));link[0]=str(Path(args[0]).with_name('clang++'))
link+=['--target=arm64-apple-darwin','-isysroot',str(deps/'sdk/iPhoneOS16.5.xnu.sdk'),'--ld-path='+str(deps/'host/bin/ld64')]
archives=shlex.split((objdir/'mach.development.bcm2837.link/mach.development.bcm2837.linkarchives').read_text())
def normalized(data):
    off=32
    for _ in range(struct.unpack_from('<I',data,16)[0]):
        cmd,size=struct.unpack_from('<II',data,off)
        if cmd==0x1b:return data[:off+8]+bytes(16)+data[off+24:]
        off+=size
    raise ValueError('no UUID')
def relink(filelist,stem):
    raw=out/(stem+'.unstripped'); result=out/(stem+'.macho')
    subprocess.run(link+['-filelist',str(filelist),'lastkerneldataconst.o','lastkernelconstructor.o','nonlto.o','version.o','-o',str(raw)]+archives,cwd=objdir,check=True)
    subprocess.run([deps/'host/bin/strip','-S','-x',raw,'-o',result],check=True)
    return result
assert normalized(relink(base/'link.filelist','baseline').read_bytes())==normalized((base/'kernel.macho').read_bytes())
lines=(base/'link.filelist').read_text().splitlines();assert lines.count(str(original))==1
filelist=out/'link.filelist';filelist.write_text('\n'.join(str(out/obj) if line==str(original) else line for line in lines)+'\n')
relink(filelist,'kernel')
print('Verified archived K449 kernel relink except UUID; replaced',obj)
