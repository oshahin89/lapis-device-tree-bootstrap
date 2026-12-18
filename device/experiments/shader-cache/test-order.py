#!/usr/bin/env python3
"""Check exact archived init/rc ordering and stage all requested modes."""
from pathlib import Path
import tempfile
from runpy import run_path

here=Path(__file__).resolve().parent
root=here.parents[2]
archive=root/"artifacts/.gpu-k449-allocator.J2L2bB/root"
init=(root/"reference/hakios-xnu-kernel/init/init.c").read_text()
entry=init[init.index('/* Not process 1:'):]
assert entry.index('mount_writable();')<entry.index('restore_var();')<entry.index('run_rc(in_image("/etc/rc"));')
restore=init[init.index('static void\nrestore_var(void)'):init.index('/*\n * The wall clock')]
assert 'wait4(pid, &status, 0, NULL)' in restore
runner=init[init.index('/* "exec program args"'):init.index('static void\nrun_rc')]
assert 'if (background && pid > 0)' in runner and 'wait4(pid, &status, 0, NULL)' in runner
assert not (archive/"share/hakios-metal-cache").exists()
stage=run_path(str(here/"stage.py"))["stage"]
with tempfile.TemporaryDirectory() as tmp:
    for mode in ("COLD","WARM","RESTORE"):
        tree=Path(tmp)/mode
        for sub in ("etc","bin","share"):
            (tree/sub).mkdir(parents=True)
        (tree/"etc/rc").write_bytes((archive/"etc/rc").read_bytes())
        helper=Path(tmp)/"helper"
        helper.write_text("fake host stage")
        snapshot="snap-"+"a"*32 if mode=="RESTORE" else None
        stage(tree,helper,mode,snapshot)
        lines=[line for line in (tree/"etc/rc").read_text().splitlines() if not line.startswith("#")]
        assert len(lines)==2 and lines[0].startswith("/hakios/bin/lapis_cache_init "+mode)
        assert "&" not in lines[0] and lines[1]=="exec /sbin/launchd.darwin"
        assert (tree/"bin/lapis_cache_init").stat().st_mode&0o777==0o755
print("PASS source ordering mount -> restored var -> synchronous cache command -> exec launchd")
