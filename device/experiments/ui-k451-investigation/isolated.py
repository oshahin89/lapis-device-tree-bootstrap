from pathlib import Path
from runpy import run_path
import sys,subprocess
here=Path(__file__).resolve().parent
out=Path(sys.argv[1])
if sys.argv[2]=='kernel':
    out.mkdir(mode=0o700)
    old=Path('artifacts/.gpu-k450-isolated-kernel.8bFioQ/lapis_gpu.c').read_text()
    new=run_path(str(here/'test-completion.py'))['candidate'](old)
    (out/'lapis_gpu.c').write_text(new)
    subprocess.run([sys.executable,here.parent/'ui-k450-completion/build-kernel.py',out,'isolated'],check=True)
else:
    p=out/'lapis_content_test.m'
    s=p.read_text()
    def edit(a,b):
        global s
        assert s.count(a)==1,a
        s=s.replace(a,b)
    edit('struct k450_resources {',(here/'fault.h').read_text()+'\nstruct k450_resources {')
    edit('id<MTLDevice> device=k450_device();','run451=record;if(install451())return 4;id<MTLDevice> device=k450_device();slides451();')
    edit('k450_record=record;','k450_record=record;run451=record;step451(1);')
    for n,a in enumerate(['id<MTLCommandQueue> queue=', 'MTLSamplerDescriptor *s=', 'id<MTLSamplerState> samp=', 'uint16_t *v=malloc(lanes*2);','[dst replaceRegion:', 'MTLRenderPassDescriptor *pass=', 'id<MTLCommandBuffer> cb=', '[e setRenderPipelineState:', 'if(plan->split)for', '[e endEncoding];','[cb commit];','[cb waitUntilCompleted];','memset(v,0xa5,lanes*2);','int result=inspect(', 'free(v);return result;', 'int second=pair?', '[resources.src release];'],2):
        edit(a,'step451('+str(n)+');'+a)
    p.write_text(s)
