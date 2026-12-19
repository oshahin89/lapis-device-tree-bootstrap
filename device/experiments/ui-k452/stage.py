"""Build K452 only in a new private stage. Retain the K451 validation and image gates."""
from pathlib import Path
import sys,shutil,json,hashlib,subprocess
here=Path(__file__).resolve().parent
p=here.parent/'ui-k451-investigation'
old=Path('artifacts/.gpu-k451-hardware.AWeBpB').resolve()
job,name,folder=sys.argv[1:]
root=Path(folder).resolve()
out=root/name
source=old/({'o':'i','g':'c','l':'l','i':'i'}[name])
common=old/'live' if name in ('l','o') else root/'common'
def sha(path):return hashlib.sha256(path.read_bytes()).hexdigest()
for rel,digest in json.loads((source/'VALIDATED').read_text())['components'].items():assert sha(source/rel)==digest
if job=='stage':
    out.mkdir(mode=0o700)
    for f in source.iterdir():
        if f.suffix in ('.m','.h','.sh','.c') or f.name in ('kernel.macho','lapis_count'):shutil.copyfile(f,out/f.name)
    shutil.copyfile(common/'liblapis_gallium.dylib',out/'liblapis_gallium.dylib')
    if name=='l':
        subprocess.run([sys.executable,here/'select-live.py',out],check=True)
    elif name=='o':subprocess.run([sys.executable,here/'observer.py',out],check=True)
    else:shutil.copytree(source/'out',out/'out')
    subprocess.run(['bash',p.parent/'shader-cache/build-helper.sh',out/'cache-init',out/'liblapis_gallium.dylib','K452-'+name],check=True)
    sys.exit(0)
assert sha(out/'kernel.macho')==sha(source/'kernel.macho')
assert (sha(out/'out/lapis_content_test')==sha(source/'out/lapis_content_test'))==(name!='o')
assert (sha(out/'out/HakiosMetal.bundle/HakiosMetal')==sha(source/'out/HakiosMetal.bundle/HakiosMetal'))==(name not in ('l','o'))
assert (sha(out/'liblapis_gallium.dylib')==sha(source/'liblapis_gallium.dylib'))==(name=='l')
s=(p/'stage-451.py').read_text()
def change(a,b):
    global s
    assert s.count(a)==1,a
    s=s.replace(a,b)
change("'c':'passive'","'o':'isolated','g':'passive','c':'passive'")
change("common=root/('live' if name=='l' else 'common')",f"common=Path('{common}')")
if name=='o':
    change('if variant=="active":allowed.add','if variant=="active" or out.name=="o":allowed.add')
    change("        if name=='i':\n","        if name in ('i','o'):\n")
change('k451-{name}','k452-{name}')
change('stock=Path(\'\'\')',"""previous=inventory(Path("'''+str(source)+'''/root.apfs"))
assert set(previous)==set(new)
delta={n for n in new if previous[n]!=new[n]}
assert delta==({"/bin/lapis_cache_init","/lib/liblapis_gallium.dylib","/lib/HakiosMetal.bundle/HakiosMetal","/bin/lapis_content_test"} if out.name=="o" else {"/bin/lapis_cache_init","/lib/HakiosMetal.bundle/HakiosMetal" if variant=="active" else "/lib/liblapis_gallium.dylib"}),delta
print("K451 APFS delta",sorted(delta))
stock=Path(''')""")
exec(compile(s,str(p/'stage-451.py'),'exec'),{'source':source,'name':name,'__name__':'__main__','__file__':str(p/'stage-451.py')})
