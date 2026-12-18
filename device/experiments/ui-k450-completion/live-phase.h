/* Six relative windows; no GPU transfers or additional synchronization.
 * Reemit completed phase summaries when advancing so old view-witness
 * fixed slots cannot silently erase the first incident. */
struct k450_phase_stats {
    uint64_t last_gen[2],first_stale,first_gen;
    uint32_t last_tag[2],samples,matched,stable,first_tag;
    unsigned first_sid;
};
static struct k450_phase_stats k450_phase_records[6];
static unsigned k450_phase_high;
static pthread_mutex_t k450_phase_lock=PTHREAD_MUTEX_INITIALIZER;
static unsigned k450_phase_dropped;
static void k450_phase_summary(unsigned p)
{
    const struct k450_phase_stats *s=&k450_phase_records[p];
    fprintf(stderr,"K439R %02u p=%u n=%u match=%u stable=%u first=%llu sid=%u gen=%llu tag=%08x drop=%u\n",
            p,p,s->samples,s->matched,s->stable,(unsigned long long)s->first_stale,s->first_sid,
            (unsigned long long)s->first_gen,s->first_tag,__atomic_load_n(&k450_phase_dropped,__ATOMIC_RELAXED));
}
static void k450_brightness(uint64_t at,unsigned phase)
{
    const char *keys[]={"level","auto","power","shown","raw","lux","cap","offset"};
    int values[8];
    unsigned ok=0;
    for(unsigned i=0;i<8;i++){
        char key[80];size_t len=sizeof(values[i]);values[i]=0;
        snprintf(key,sizeof(key),"hw.backlight.%s",keys[i]);
        if(!sysctlbyname(key,&values[i],&len,NULL,0)&&len==sizeof(values[i]))ok|=1u<<i;
    }
    fprintf(stderr,"K450 PANEL at=%llu phase=%u ok=%x level=%d auto=%d power=%d shown=%d raw=%d lux=%d cap=%d offset=%d\n",
            (unsigned long long)at,phase,ok,values[0],values[1],values[2],values[3],values[4],values[5],values[6],values[7]);
}
static void k450_phase_observe(unsigned phase,unsigned sid,uint64_t at,uint64_t writer,
                               uint64_t sample,uint64_t newest,uint32_t tag)
{
    if(phase>=6||(sid!=1&&sid!=4))return;
    if(pthread_mutex_trylock(&k450_phase_lock)){__atomic_add_fetch(&k450_phase_dropped,1,__ATOMIC_RELAXED);return;}
    unsigned slot=sid==1?0:1;
    struct k450_phase_stats *s=&k450_phase_records[phase];
    ++s->samples;
    bool match=writer==sample&&sample==newest;
    if(match)++s->matched;
    bool repeated=s->last_gen[slot]&&s->last_gen[slot]!=sample&&s->last_tag[slot]==tag;
    if(repeated){
        ++s->stable;
        if(!s->first_stale){
            s->first_stale=at;s->first_sid=sid;s->first_gen=sample;s->first_tag=tag;
            fprintf(stderr,"K450 FIRST phase=%u sid=%u at=%llu g=%llu/%llu/%llu tag=%08x match=%u\n",
                    phase,sid,(unsigned long long)at,(unsigned long long)writer,
                    (unsigned long long)sample,(unsigned long long)newest,tag,match);
            k450_phase_summary(phase);
        }
    }
    s->last_gen[slot]=sample;s->last_tag[slot]=tag;
    if(phase>k450_phase_high){
        k450_phase_high=phase;
        for(unsigned i=0;i<phase;++i)if(k450_phase_records[i].samples)k450_phase_summary(i);
    }
    bool report=s->samples==1||s->samples%16==0;
    if(report)k450_phase_summary(phase);
    pthread_mutex_unlock(&k450_phase_lock);
    if(report)k450_brightness(at,phase);
}
