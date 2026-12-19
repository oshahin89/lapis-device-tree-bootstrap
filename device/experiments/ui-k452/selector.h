/* Additional live observer only. One bounded chain per family. */
static struct {
    unsigned scanned,short_cb,no_xr,truncated,ccl,clamp,no_edge,exact,alternate,complete;
} stat452;
static uint64_t alt452;
static unsigned base452,mip452,glass452,slot452;
static void report452(const char *why)
{
    fprintf(stderr,"K439R 31 K452 %s n=%u short=%u xr0=%u trunc=%u ccl=%u clamp=%u miss=%u pair=%u alt=%u end=%u\n",
      why,stat452.scanned,stat452.short_cb,stat452.no_xr,stat452.truncated,
      stat452.ccl,stat452.clamp,stat452.no_edge,stat452.exact,stat452.alternate,stat452.complete);
}
static bool find452(const hakios_metal_cb *cb)
{
    unsigned n=cb->num_ops<256?cb->num_ops:256;
    for(unsigned i=0;i<n;i++){
        const struct draw *d=cb->ops[i].draw;
        if(!d||!d->target||d->levels[0]||d->target->format!=115||d->target->levels<2)continue;
        char name[128];k445_name(&cb->ops[i],name);
        if(!strstr(name,"variable_blur_clamp_downsample"))continue;
        ++stat452.clamp;
        const void *r=k445_res(d->target);
        if(!r)continue;
        unsigned first=UINT_MAX;
        for(unsigned j=i+1;j<n;j++){
            const struct op *o=&cb->ops[j];
            const struct draw *w=o->draw;
            if(k445_writes(o,r,true))break;
            if(!w||!w->target)continue;
            k445_name(o,name);
            if(first==UINT_MAX&&strstr(name,"variable_blur_downsample")&&
               w->levels[0]==1&&k450_same_level(d->target,0,w->target)&&k445_reads(o,r))first=j;
            if(first==UINT_MAX||!strstr(name,"glass_background")||!k448_xr(w->target))continue;
            for(unsigned k=31;k<62;k++){
                if(!k450_same_level(d->target,0,w->texs[k]))continue;
                base452=i;mip452=first;glass452=j;slot452=k;
                return true;
            }
        }
    }
    return false;
}
static bool selected452(unsigned op)
{
    return alt452&&alt452==content_commit&&(op==base452||op==mip452||op==glass452);
}
static void follow452(const hakios_metal_cb *cb,unsigned glass)
{
    const void *r=k445_res(cb->ops[glass].draw->target);
    unsigned edges=0;
    for(unsigned i=glass+1;i<cb->num_ops&&i<512&&edges<16;i++){
        const struct op *o=&cb->ops[i];
        bool wr=k445_writes(o,r,false),rd=k445_reads(o,r);
        if(!wr&&!rd)continue;
        const hakios_metal_texture *dst=o->draw?o->draw->target:o->kind==OP_BLIT?o->tb:NULL;
        fprintf(stderr,"K452 FOLLOW c=%llu glass=%u op=%u read=%u write=%u dst=%p sid=%u\n",
          (unsigned long long)cb->target_commit_us,glass,i,rd,wr,k445_res(dst),dst?dst->surface:0);
        if(i<256)k448_mark[i]=true;
        edges++;
    }
    fprintf(stderr,"K452 FOLLOW END glass=%u edges=%u ops=%u\n",glass,edges,cb->num_ops);
}
