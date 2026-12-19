"""Exercise actual compiled-selection source, including first-epoch fallback and rejected aliases."""
from pathlib import Path
import subprocess,sys,tempfile
here=Path(__file__).resolve().parent
staged=Path(sys.argv[1]).read_text()
a=(here.parent/'ui-k450-completion/test-active.py').read_text()
prefix=a.split("harness=r'''")[1].split("'''")[0]
main=a.split("main=r'''")[1].split('    content_commit=')[0]
def between(a,b):return staged[staged.index(a):staged.index(b,staged.index(a))]
code=prefix+between('static bool\nk445_writes','static void\nk445_name')+between('static bool k448_xr','/* Five bounded')+between('struct k450_chain {','static bool k450_chain_op')
code+=main+r'''
    assert(!find452(&cb));
    ops[3].name="variable_blur_clamp_downsample_frag_lph";
    assert(!k450_find_chain(&cb,&found));
    assert(find452(&cb)&&base452==3&&mip452==4&&glass452==9&&slot452==34);
    alt452=1234;content_commit=1234;
    assert(selected452(3)&&!selected452(2));
    content_commit++;assert(!selected452(3));
    draws[9].texs[34]=&small;assert(!find452(&cb));
    draws[9].texs[34]=&chain;draws[4].levels[0]=0;assert(!find452(&cb));
    draws[4].levels[0]=1;draws[9].target=&big;assert(!find452(&cb));
    draws[9].target=&xr;draws[5].levels[0]=0;assert(!find452(&cb));
    puts("PASS exact and clamp paths, missing input, stale command, wrong mip, non-XR, overwritten source");
}
'''
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp)/'check.c';p.write_text(code)
    subprocess.run(['cc','-std=c11',str(p),'-o',tmp+'/check'],check=True)
    subprocess.run([tmp+'/check'],check=True)
