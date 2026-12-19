"""Re-run the actual staged footprint helper with private K450 buffers and synthetic taps."""
import sys,tempfile,subprocess,hashlib
from pathlib import Path
from runpy import run_path
p=Path(__file__).resolve().parent
d=p.parent/'ui-k450-completion'
s=(Path(sys.argv[1])/'lapis_hakios_metal.c').read_text()
raw=Path(sys.argv[2]).read_bytes()
assert hashlib.sha256(raw).hexdigest()=='eeb1a78e07ec3a24c17a00b61513e2bf8356f6eac4618269e6d4048cb3a9cb25'
a=run_path(str(d/'audit-k450.py'))
log,_,_=a['decode'](Path(sys.argv[2]))
data={r['key']:r['data'] for r in a['blobs'](log)[1]}
src=(d/'test-active.py').read_text().split("harness=r'''")[1].split("'''")[0]
src+='#include <math.h>\nstatic struct {unsigned small[2];} k450_chain={{37,38}};\n'
src+=s[s.index('struct k450_probe {'):s.index('static bool k450_prepare_probes(')]
src+=s[s.index('static bool k451_quad('):s.index('static void k450_probe_pixels(')]
src+='int main(void){struct device dev={0};hakios_metal_texture t={.width=64,.height=192},xr={.width=1242,.height=2688,.levels=1,.device=&dev};\n'
for op,n,expected in [(37,48,4949),(38,12,7980)]:
    src+='{struct draw d={.target=&t,.has_scissor=1,.has_viewport=1,.viewport={0,0,64,192},.scissor={0,0,64,192}};d.texs[34]=&xr;d.args.index_size=2;d.args.count='+str(n)+';\n'
    for slot,key in [(1,'s0-b1'),(2,'s0-b2'),(3,'s0-b3'),(62,'indices')]:
        b=data['BUF',f'{161389881:x}',f'op{op}-{key}']
        src+=f'unsigned char a{slot}[]={{'+','.join(map(str,b))+f'}};hakios_metal_buffer b{slot}={{a{slot},sizeof(a{slot})}};d.bufs[{slot}]=&b{slot};\n'
    src+='''
unsigned total=0,hits=0;
for(unsigned y=0;y<192;y++)for(unsigned x=0;x<64;x++){
    k450_probe_count=0;
    for(unsigned k=0;k<d.args.count;k+=6)if(k451_quad(&d,OP,k,x,y)){
        total++;
        if((x==0&&y==0)||(x==60&&y==20)||(x==0&&y==185)||(x==32&&y==96)||(x==63&&y==191))hits++;
        if(OP==38&&!x&&!y)assert(k450_probes[0].sx==1160&&k450_probes[0].sy==2184);
    }
}
printf("op %u supported footprints %u probe hits %u\\n",OP,total,hits);
assert(total==EXPECTED&&hits>0);
d.bufs[62]->length=0;k450_probe_count=0;assert(!k451_quad(&d,OP,0,0,0));}
'''.replace('OP',str(op)).replace('EXPECTED',str(expected))
with tempfile.TemporaryDirectory() as tmp:
    path=Path(tmp)/'test.c'
    path.write_text(src+'return 0;}')
    subprocess.run(['cc','-std=c11',str(path),'-lm','-o',tmp+'/test'],check=True)
    subprocess.run(['stdbuf','-o0',tmp+'/test'],stderr=subprocess.DEVNULL,check=True)
