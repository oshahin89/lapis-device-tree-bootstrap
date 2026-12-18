#!/usr/bin/env python3
"""Derive the K450 A/B fixture without altering the two original cases."""
from pathlib import Path
import sys
base=Path("artifacts/.gpu-k449-allocator.J2L2bB")
out=Path(sys.argv[1])
s=(base/"lapis_content_test.m").read_text()

def edit(a,b):
    global s
    assert s.count(a)==1,a
    s=s.replace(a,b)

edit("static const unsigned k449_order[]={16,17,18,1,6,5,14,0,8,13,15,19,20,21,22,2,9,4,7};\nstatic unsigned k449_slot(unsigned variant){for(unsigned i=0;i<sizeof(k449_order)/sizeof(k449_order[0]);++i)if(k449_order[i]==variant)return 8+i;return 8;}",
"""static const unsigned k450_order[]={2,16,2,16,16,2,2,16,2,16};
static unsigned k450_record;
static unsigned k449_slot(unsigned variant){(void)variant;return 8+k450_record;}""")
# Unique record IDs even for repeated identical case parameters.
edit("emit_map(variant,\"mask\",map,dw*dh,compressBound(dw*dh));","emit_map(k450_record,\"mask\",map,dw*dh,compressBound(dw*dh));")
edit("emit_map(variant,\"pixels\",v,lanes*2,32768);","emit_map(k450_record,\"pixels\",v,lanes*2,32768);")
edit('printf("K448 RESULT case=%u bad=%u changed=%u seed=%u oldseed=%u nf=%u lanes=%u\\n",\n           variant,','printf("K448 RESULT case=%u bad=%u changed=%u seed=%u oldseed=%u nf=%u lanes=%u\\n",\n           k450_record,')
edit('printf("K439R %02u nfcase=%u bad=%u change=%u seed=%u old=%u nf=%u lanes=%u\\n",\n           k449_slot(variant),variant,','printf("K439R %02u run=%u case=%u bad=%u change=%u seed=%u old=%u nf=%u\\n",\n           k449_slot(variant),k450_record,variant,')
# Previous format also had lanes; remove extra argument only for retained line.
edit("k449_slot(variant),k450_record,variant,bad,changed,seed,oldseed,nf,lanes);","k449_slot(variant),k450_record,variant,bad,changed,seed,oldseed,nf);")
start=s.index("static int run_case(unsigned variant)")
end=s.index("        const struct scenario *plan=",start)
s=s[:start]+'''struct k450_resources {
    id<MTLTexture> src,dst,aux;
    id<MTLBuffer> arena;
};
static id<MTLDevice> k450_device(void)
{
    void *bundle=dlopen("/hakios/lib/HakiosMetal.bundle/HakiosMetal",RTLD_NOW);
    Class cls=NSClassFromString(@"HakiosMetalDevice");
    if(!bundle||!cls)return nil;
    io_service_t port=IOServiceGetMatchingService(0,IOServiceMatching("IOAcceleratorES"));
    if(!port)return nil;
    return [((id(*)(id,SEL,unsigned))objc_msgSend)([cls alloc],sel_registerName("initWithAcceleratorPort:"),port) autorelease];
}
static int run_case(id<MTLDevice> dev,unsigned record,struct k450_resources *reuse)
{
    @autoreleasepool {
        unsigned variant=k450_order[record];k450_record=record;
        char case_id[8];snprintf(case_id,sizeof(case_id),"%u",record);setenv("LAPIS_K447_CASE",case_id,1);
        printf("K450 RUN id=%u case=%u reuse=%u prior=%u\\n",record,variant,reuse!=NULL,reuse&&reuse->src!=nil);
''' +s[end:]
edit("id<MTLTexture> src=[[dev newTextureWithDescriptor:sd]autorelease];",
"""id<MTLTexture> src=reuse&&reuse->src?reuse->src:[[dev newTextureWithDescriptor:sd]autorelease];
        if(reuse&&!reuse->src)reuse->src=[src retain];""")
edit("id<MTLBuffer> arena=[[dev newBufferWithLength:arena_size options:MTLResourceStorageModeShared]autorelease];",
"""id<MTLBuffer> arena=reuse&&reuse->arena?reuse->arena:[[dev newBufferWithLength:arena_size options:MTLResourceStorageModeShared]autorelease];
        if(reuse&&!reuse->arena)reuse->arena=[arena retain];""")
edit("id<MTLTexture> dst=[[dev newTextureWithDescriptor:td]autorelease],aux=single?nil:[[dev newTextureWithDescriptor:td]autorelease];",
"""id<MTLTexture> dst=reuse&&reuse->dst?reuse->dst:[[dev newTextureWithDescriptor:td]autorelease];
        id<MTLTexture> aux=reuse&&reuse->aux?reuse->aux:(single?nil:[[dev newTextureWithDescriptor:td]autorelease]);
        if(reuse&&!reuse->dst)reuse->dst=[dst retain];
        if(reuse&&!reuse->aux)reuse->aux=[aux retain];
        printf("K450 OBJECT id=%u src=%p dst=%p aux=%p arena=%p\\n",record,src,dst,aux,arena);""")
start=s.index("extern char **environ;")
s=s[:start]+'''extern char **environ;
static int supervisor(void)
{
    unsigned left=80;while(left)left=sleep(left);
    unsigned done=0,pass=0,spawn_fail=0,wait_mask=0,time_mask=0,signal_mask=0,setup=0,init=0;
    puts("K439R 31 K450 A six independent groups B two same-group pairs");
    for(unsigned child=0;child<8;++child){
        unsigned record=child<6?child:child==6?6:8;
        char number[8];snprintf(number,sizeof(number),"%u",record);
        char *const args[]={"/hakios/bin/lapis_content_test",child<6?"--replay":"--pair",number,NULL};
        pid_t pid=0,got=-1;int status=0,timed=0,err=posix_spawn(&pid,args[0],NULL,NULL,args,environ);
        if(!err){
            unsigned limit=child<6?360:720;
            for(unsigned j=0;j<limit;++j){got=waitpid(pid,&status,WNOHANG);if(got==pid||(got<0&&errno!=EINTR))break;usleep(250000);}
            if(got==0||(got<0&&errno==EINTR)){kill(pid,SIGKILL);do{got=waitpid(pid,&status,0);}while(got<0&&errno==EINTR);timed=1;}
        }
        unsigned bit=1u<<child;done|=bit;
        if(err)spawn_fail|=bit;if(got==pid)wait_mask|=bit;if(timed)time_mask|=bit;
        if(got==pid&&WIFSIGNALED(status))signal_mask|=bit;
        if(got==pid&&WIFEXITED(status)){
            if(WEXITSTATUS(status)==3)init|=bit;
            if(WEXITSTATUS(status)==4)setup|=bit;
            if(!err&&!timed&&!WEXITSTATUS(status))pass|=bit;
        }
        printf("K450 EXIT child=%u first=%u spawn=%d wait=%u status=%d timeout=%u\\n",child,record,err,got==pid,status,timed);
        printf("K439R 29 K450 spawn=%02x wait=%02x time=%02x signal=%02x init=%02x setup=%02x\\n",spawn_fail,wait_mask,time_mask,signal_mask,init,setup);
        printf("K439R 30 K450 done=%02x pass=%02x\\n",done,pass);
    }
    return pass==0xff?0:1;
}
int main(int argc,char **argv)
{
    setvbuf(stdout,NULL,_IOLBF,0);
    if(argc==2&&!strcmp(argv[1],"--boot-run"))return supervisor();
    if(argc!=3)return 2;
    char *end;unsigned long record=strtoul(argv[2],&end,10);if(*end)return 2;
    bool pair=!strcmp(argv[1],"--pair");
    if((pair&&(record!=6&&record!=8))||(!pair&&(strcmp(argv[1],"--replay")||record>=6)))return 2;
    @autoreleasepool {
        char case_id[8];snprintf(case_id,sizeof(case_id),"%lu",record);setenv("LAPIS_K447_CASE",case_id,1);
        id<MTLDevice> device=k450_device();
        if(!device)return 3;
        struct k450_resources resources={0};
        struct k450_resources *reuse=record==8?&resources:NULL;
        int first=run_case(device,(unsigned)record,reuse);
        int second=pair?run_case(device,(unsigned)record+1,reuse):0;
        [resources.src release];[resources.dst release];[resources.aux release];[resources.arena release];
        printf("K450 CHILD first=%lu results=%d/%d\\n",record,first,second);
        return first>second?first:second;
    }
}
'''
(out/"lapis_content_test.m").write_text(s)
