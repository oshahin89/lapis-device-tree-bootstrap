"""Reprove the exact deployed object and relink only the VM timeline candidate."""
from pathlib import Path
import sys,shutil,hashlib
here=Path(__file__).resolve().parent
old451=Path('artifacts/.gpu-k451-hardware.AWeBpB/common').resolve()
out=Path(sys.argv[1]).resolve()
out.mkdir(mode=0o700)
for f in ('lapis_target.c','pan_shader.c','pan_csf.c'):shutil.copyfile(old451/f,out/f)
s=(here.parent/'ui-k450-completion/build-gallium.py').read_text()
head,tail=s.split('replacements[obj]=compile_object',1)
exec(head)
for lib,filename in [(obj,'lapis_target.c.o'),(driver+'/libpanfrost.a','libpanfrost.a'),(driver+'/libpanfrost-v11.a','libpanfrost-v11.a')]:
    replacements[lib]=old451/filename
link(out/'k451.dylib')
assert (out/'k451.dylib').read_bytes()==(old451/'k450-raw.dylib').read_bytes()
print('Exact archived CSF source object verified via K451 byte-identical relink')
def verify(lib,member,path):
    targetobj=lib+'.p/'+member
    dest=out/('old-'+member)
    compile_object(targetobj,path.name,path,dest)
    assert dest.read_bytes()==run([host/'usr/lib/llvm-20/bin/llvm-ar','p',replacements.get(lib,lib),member],capture_output=True).stdout,lib
verify('liblapis_drm.a','src_lapis-drm_lapis_drm.c.o',repo/'artifacts/.gpu-k442-live-views.59XDav/lapis_drm.c')
lib='src/panfrost/lib/kmod/libpankmod_lib.a'
source=repo/'build/mesa26-linux/mesa-26.3.1/src/panfrost/lib/kmod/panthor_kmod.c'
verify(lib,'panthor_kmod.c.o',source)
assert hashlib.sha256(source.read_bytes()).hexdigest()=='af45af5bc1ad45ddcf06e1b1b3c9e7ee42975af18bfc5590fd407046e21aed7c'
s=source.read_text()
assert s.count('panthor_vm->sync.point = 0;')==1
(out/source.name).write_text(s.replace('panthor_vm->sync.point = 0;','panthor_vm->sync.point = 1;'))
changed=compile_object(lib+'.p/panthor_kmod.c.o',source.name)
assert changed.read_bytes()!=(out/'old-panthor_kmod.c.o').read_bytes()
archive=out/'libpankmod_lib.a'
shutil.copyfile(build/lib,archive)
run([host/'usr/lib/llvm-20/bin/llvm-ar','rD',archive,changed])
replacements[lib]=archive
exec(tail[tail.index('link(out/"k450-raw.dylib")'):])
