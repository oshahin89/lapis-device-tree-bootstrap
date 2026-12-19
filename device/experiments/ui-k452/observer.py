from pathlib import Path
import sys
out=Path(sys.argv[1])
p=out/'lapis_content_test.m'
s=p.read_text()
block=s[s.index('        const struct replay_module mod='):s.index('        MTLTextureDescriptor *sd=')]
block=block.replace('plan->mode','mode').replace('plan->single','false').replace('return 4;', 'return nil;').replace('",variant);','",mode);')
prefix='static id<MTLRenderPipelineState> observer_pipeline(id<MTLDevice> dev,enum mode mode){\n'+block+'return ps;\n}\n'
s=s.replace('static int run_case(',prefix+Path(__file__).with_name('observer.inc').read_text()+'\nstatic int run_case(')
a='step451(15);int result=inspect(variant,plan,v);step451(16);'
assert s.count(a)==1
p.write_text(s.replace(a,a+'''
        int obs=observe452(dev,queue,dst,aux,src,arena,samp,td,v,plan,record);
        printf("K452 OBS END run=%u first=%d observer=%d\\n",record,result,obs);
        if(obs==4)result=4;'''))
p=out/'lapis_hakios_metal.c'
s=p.read_text()
a='fail("panfrost could not map the texture");\n\t\treturn -1;\n\t}'
i=s.index(a,s.index('hakios_metal_texture_read_level(hakios_metal_texture *t'))+len(a)
p.write_text(s[:i]+r'''
    if(!level&&!x&&!y&&w==192&&h==192&&bytes_per_row==1536&&getenv("LAPIS_K447_CASE")){
        extern int lapis_k451_probe(struct lapis_gpu *,struct lapis_gpu_tex *,unsigned,unsigned,void *);
        unsigned diff=0,n=0;int rc=0;
        for(unsigned row=0;row<192&&!rc;row+=3)for(unsigned col=0;col<192;col+=8){
            uint16_t v[4];
            rc=lapis_k451_probe(t->device->gpu,t->t,col,row,v);
            if(rc)break;
            n++;diff+=memcmp(v,(char*)bytes+1536*row+8*col,8)!=0;
        }
        fprintf(stderr,"K452 BACKING run=%s tex=%p n=%u diff=%u rc=%d\n",getenv("LAPIS_K447_CASE"),t->t,n,diff,rc);
    }
'''+s[i:])
