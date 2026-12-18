/* Diagnostic-only, lossless zlib records with byte offsets and raw/compressed FNV. */
#include <zlib.h>
static uint32_t fnv(const void *bytes,size_t n)
{
    const uint8_t *p=bytes;uint32_t t=2166136261u;
    for(size_t i=0;i<n;++i)t=(t^p[i])*16777619u;
    return t;
}
static void emit_map(unsigned variant,const char *kind,const void *bytes,size_t size,size_t limit)
{
    uLongf n=compressBound(size);
    uint8_t *compressed=malloc(n);
    if(!compressed)return;
    int r=compress2(compressed,&n,bytes,size,6);
    if(r!=Z_OK||n>limit){
        printf("K448 MAP OMIT case=%u kind=%s raw=%zu compressed=%lu rc=%d\n",variant,kind,size,(unsigned long)n,r);
        free(compressed);return;
    }
    char line[300];
    int len=snprintf(line,sizeof(line),"K448 MAP case=%u kind=%s raw=%zu compressed=%lu rawtag=%08x tag=%08x\n",variant,kind,size,(unsigned long)n,fnv(bytes,size),fnv(compressed,n));
    if(len>0&&(size_t)len<sizeof(line))(void)!write(2,line,len);
    for(size_t off=0;off<n;off+=64){
        char hex[129];size_t chunk=n-off<64?n-off:64;
        for(size_t i=0;i<chunk;++i)snprintf(hex+2*i,3,"%02x",compressed[off+i]);
        len=snprintf(line,sizeof(line),"K448 CHUNK case=%u kind=%s offset=%zu %s\n",variant,kind,off,hex);
        if(len>0&&(size_t)len<sizeof(line))(void)!write(2,line,len);
    }
    free(compressed);
}
static int inspect(unsigned variant,const struct scenario *p,const uint16_t *v)
{
    uint8_t *map=malloc(dw*dh);if(!map)return 4;
    unsigned bad=0,changed=0,seed=0,oldseed=0,nf=0;
    unsigned rb[4]={0},rs[4]={0},rc[4]={0};
    unsigned tb[12][12]={{0}},ts[12][12]={{0}};
    const uint16_t sentinel=p->clear?0x3600:0x3000;
    for(unsigned y=0;y<dh;++y)for(unsigned x=0;x<dw;++x){
        unsigned region=x/48,q=input_band(p,region),mask=0;
        bool same=true,old=true,nonfinite=false;
        const uint16_t *want=oracle(p->mode,q),*actual=&v[(y*dw+x)*4];
        for(unsigned k=0;k<4;++k){
            if(!equal_half(actual[k],want[k])){
                mask|=1u<<k;++bad;
                if(bad<=12)printf("K448 BAD case=%u xy=%u,%u k=%u got=%04x want=%04x region=%u input=%u\n",variant,x,y,k,actual[k],want[k],region,q);
            }
            same&=actual[k]==sentinel;old&=actual[k]==0x3000;
            nonfinite|=(actual[k]&0x7c00)==0x7c00;
            nf+=(actual[k]&0x7c00)==0x7c00;
        }
        seed+=same;oldseed+=old;changed+=!same;
        rb[region]+=mask!=0;rs[region]+=same;rc[region]+=!same;
        tb[y/16][x/16]+=mask!=0;ts[y/16][x/16]+=same;
        map[y*dw+x]=(uint8_t)(mask|(same?16:0)|(old?32:0)|(nonfinite?64:0));
    }
    for(unsigned r=0;r<4;++r){
        const uint16_t *a=&v[(24+r*48)*4],*w=oracle(p->mode,input_band(p,r));
        printf("K448 REGION case=%u stripe=%u input=%u bad_pixels=%u seed=%u changed=%u actual=%04x/%04x/%04x/%04x expect=%04x/%04x/%04x/%04x\n",
               variant,r,input_band(p,r),rb[r],rs[r],rc[r],a[0],a[1],a[2],a[3],w[0],w[1],w[2],w[3]);
    }
    for(unsigned y=0;y<12;++y){
        char line[240];unsigned at=snprintf(line,sizeof(line),"K448 TILE case=%u y=%u",variant,y);
        for(unsigned x=0;x<12;++x)at+=snprintf(line+at,sizeof(line)-at," %u/%u",tb[y][x],ts[y][x]);
        if(at+1<sizeof(line)){line[at++]='\n';(void)!write(2,line,at);}
    }
    // Full mismatch/seed classification is always bounded by compressBound(36864).
    emit_map(variant,"mask",map,dw*dh,compressBound(dw*dh));
    // Most intended images compress to a few hundred bytes; preserve the exact
    // output when feasible and state an omission on unexpectedly noisy data.
    emit_map(variant,"pixels",v,lanes*2,32768);
    free(map);
    printf("K448 RESULT case=%u bad=%u changed=%u seed=%u oldseed=%u nf=%u lanes=%u\n",
           variant,bad,changed,seed,oldseed,nf,lanes);
    printf("K439R %02u nfcase=%u bad=%u change=%u seed=%u old=%u nf=%u lanes=%u\n",
           8+variant,variant,bad,changed,seed,oldseed,nf,lanes);
    return bad?1:0;
}
