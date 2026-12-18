/* Free ranges in the verified 4 MiB GPU control pool. All callers retain
 * existing lg_mtx serialization and existing firmware retirement rules.
 * A page below high water is available only after explicit lg_free. */
#define K449_PAGES (LG_POOL_SIZE / 4096u)
static unsigned char k449_free[K449_PAGES];
static unsigned k449_reuse, k449_largest;

static unsigned k449_high(void)
{
    return (unsigned)((lg_pool_next - LG_POOL_PA) >> 12);
}

static unsigned k449_run(unsigned pages)
{
    unsigned high=k449_high(), best=K449_PAGES, best_len=K449_PAGES+1;
    k449_largest=0;
    for(unsigned i=0;i<K449_PAGES;){
        if(i<high && !k449_free[i]){++i;continue;}
        unsigned start=i;
        do{++i;}while(i<K449_PAGES&&(i>=high||k449_free[i]));
        unsigned length=i-start;
        if(length>k449_largest)k449_largest=length;
        /* Smallest adequate range preserves larger runs for later groups. */
        if(length>=pages && length<best_len){best=start;best_len=length;}
    }
    return best;
}

static uint64_t lg_alloc(uint32_t pages)
{
    if(!pages||pages>K449_PAGES)return 0;
    unsigned start=k449_run(pages), high=k449_high();
    if(start==K449_PAGES)return 0;
    for(unsigned i=start;i<start+pages;++i){
        if(i<high){k449_free[i]=0;--k439_free_pages;++k449_reuse;}
    }
    if(start+pages>high)lg_pool_next=LG_POOL_PA+(uint64_t)(start+pages)*4096;
    uint64_t pa=LG_POOL_PA+(uint64_t)start*4096;
    volatile uint64_t *q=lg_pool_va(pa);
    for(uint32_t i=0;i<pages*512u;++i)q[i]=0;
    return pa;
}

static void lg_free(uint64_t pa,uint32_t pages)
{
    /* Refuse invalid or repeated frees as a unit; never turn live pages free. */
    if(pa<LG_POOL_PA||pa>=lg_pool_next||((pa-LG_POOL_PA)&4095)||!pages)return;
    unsigned start=(unsigned)((pa-LG_POOL_PA)>>12),high=k449_high();
    if(pages>high-start)return;
    for(unsigned i=start;i<start+pages;++i)if(k449_free[i])return;
    for(unsigned i=start;i<start+pages;++i)k449_free[i]=1;
    k439_free_pages+=pages;
}
