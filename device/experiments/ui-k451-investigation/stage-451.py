"""Build in fresh private directories only. No device access."""
from pathlib import Path
import subprocess,sys,shutil,hashlib,json
here=Path(__file__).resolve().parent
prior=here.parent/'ui-k450-completion'
cache=here.parent/'shader-cache'
def edit(s,a,b):
    assert s.count(a)==1,a
    return s.replace(a,b)
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def launch(code,args):
    sys.argv=[str(prior/args[0]),*map(str,args[1:])]
    exec(compile(code,sys.argv[0],'exec'),{'__file__':sys.argv[0],'__name__':'__main__'})
if __name__=='__main__':
    job,name,root=sys.argv[1:]
    root=Path(root).resolve()
    common=root/('live' if name=='l' else 'common')
    out=root/name
    variant={'c':'passive','warm':'passive','l':'active','i':'isolated'}[name]
    baseline=Path('artifacts')/('.gpu-k450-'+{'active':'active.iIendI','passive':'passive.Pbikll','isolated':'isolated.XIK2LJ'}[variant])
    if job=='gallium':
        subprocess.run([sys.executable,here/'stage-cache.py',common],check=True)
        subprocess.run([sys.executable,prior/'stage-fbd.py',common],check=True)
        if name=='l':
            subprocess.run([sys.executable,here/'live.py',common,'mesa'],check=True)
        launch((prior/'build-gallium.py').read_text(),['build-gallium.py',common])
    elif job=='stage':
        out.mkdir(mode=0o700)
        assert sha(baseline/'root/bin/var_store.real')=='7149fd79adfc2d87f5acea4b1a693093fa639305f6d4816089ce1e40922604f8'
        for rel,h in json.loads((baseline/'VALIDATED').read_text())['components'].items():assert sha(baseline/rel)==h
        for p in baseline.iterdir():
            if p.suffix in ('.c','.h','.m','.sh'):shutil.copyfile(p,out/p.name)
        shutil.copyfile(common/'liblapis_gallium.dylib',out/'liblapis_gallium.dylib')
        shutil.copyfile(root/'meter/count',out/'lapis_count')
        shutil.copyfile((root/'kernel' if name=='i' else baseline)/'kernel.macho',out/'kernel.macho')
        if name=='l':subprocess.run([sys.executable,here/'live.py',out,'core'],check=True)
        if name=='i':subprocess.run([sys.executable,here/'isolated.py',out,'test'],check=True)
        if name in ('warm','c'):shutil.copytree(baseline/'out',out/'out')
        if name=='warm':shutil.copyfile(root/'c/cache-init',out/'cache-init')
        else:subprocess.run(['bash',cache/'build-helper.sh',out/'cache-init',out/'liblapis_gallium.dylib','K451-'+name],check=True)
    elif job=='validate':
        assert sha(out/'lapis_count')==sha(root/'meter/count')
        if name=='warm':
            for rel,h in json.loads((root/'c/VALIDATED').read_text())['components'].items():assert sha(out/rel)==h
        if name=='i':assert sha(out/'out/HakiosMetal.bundle/HakiosMetal')==sha(baseline/'out/HakiosMetal.bundle/HakiosMetal')
        if name=='l':assert sha(out/'out/lapis_content_test')==sha(baseline/'out/lapis_content_test')
        gate=(prior/'validate.py').read_text()
        if name=='i':
            assert any((here/'fault.h').read_text() in p.read_text() for p in out.glob('*.m'))
            gate=edit(gate,'exact(new,"static void fullscreen","struct k450_resources")','exact(new,"static void fullscreen","#include <sys/ucontext.h>")')
        launch(gate,['validate.py',out,variant,common,'artifacts/.gpu-k450-native-regression.pli3gQ/retry2.log'])
    elif job=='pack':
        assert not (out/'root').exists()
        s=(prior/'package.py').read_text()
        s=edit(s,'    stage(new_root,out/"cache-init",a.mode,a.snapshot,a.pin)','''    stage(new_root,out/"cache-init",a.mode,a.snapshot,a.pin)
    meter=new_root/"bin/lapis_count"
    assert not meter.exists() and sha((out/"lapis_count").read_bytes())==sha((out.parent/"meter/count").read_bytes())
    shutil.copyfile(out/"lapis_count",meter)
    meter.chmod(0o755)
    rc=new_root/"etc/rc"
    rc.write_text("/hakios/bin/lapis_count\\n"+rc.read_text())''')
        s=edit(s,'=={"/bin/lapis_cache_init"}','=={"/bin/lapis_cache_init","/bin/lapis_count"}')
        s=edit(s,'stock=Path(','''assert new["/bin/lapis_count"][-1]==sha(meter.read_bytes())
assert new["/bin/lapis_count"][1]&0o777==0o755
old450=inventory(Path("'''+str(baseline)+'''/root.apfs"))
changes={n for n in new if new[n]!=old450.get(n)}
allowed={"/bin/lapis_count","/etc/rc","/bin/lapis_cache_init","/lib/liblapis_gallium.dylib"}
if variant=="active":allowed.add("/lib/HakiosMetal.bundle/HakiosMetal")
if variant=="isolated":allowed.add("/bin/lapis_content_test")
assert changes==allowed and set(old450)<=set(new),changes
print("K450 inventory delta",sorted(changes))
stock=Path(''')
        s=s.replace('k450-{variant}{suffix}',f'k451-{name}')
        launch(s,['package.py',out,variant,'--mode','WARM' if name=='warm' else 'COLD'])
    else:raise ValueError(job)
