/* Observational counters. Do not feed any of these into submit/wait policy. */
static uint32_t k450_incarnation[8],k450_cleaned_incarnation[8],k450_inc_next;
static uint32_t k450_events[8],k450_inc_events[8],k450_submits[8];
static uint32_t k450_requested,k450_confirmed,k450_unconfirmed,k450_skipped,k450_cross_skip,k450_wait_errors;
static uint32_t k450_first_anomaly;
struct k450_clean_result { uint32_t raw,confirmed; uint64_t elapsed; };
static void k450_summary(void)
{
    printf("K439R 25 completion req=%u ok=%u noirq=%u skip=%u stale=%u waiterr=%u\n",
        __atomic_load_n(&k450_requested,__ATOMIC_RELAXED),__atomic_load_n(&k450_confirmed,__ATOMIC_RELAXED),
        __atomic_load_n(&k450_unconfirmed,__ATOMIC_RELAXED),__atomic_load_n(&k450_skipped,__ATOMIC_RELAXED),
        __atomic_load_n(&k450_cross_skip,__ATOMIC_RELAXED),__atomic_load_n(&k450_wait_errors,__ATOMIC_RELAXED));
}
static void k450_group_start(int n)
{
    uint32_t inc=++k450_inc_next;
    __atomic_store_n(&k450_incarnation[n],inc,__ATOMIC_RELEASE);
    __atomic_store_n(&k450_inc_events[n],0,__ATOMIC_RELAXED);
    __atomic_store_n(&k450_submits[n],0,__ATOMIC_RELAXED);
}
static void k450_observe_done(int n,uint32_t seq,uint32_t done,uint32_t previous,uint32_t previous_inc,
                              bool requested,struct k450_clean_result result)
{
    uint32_t inc=__atomic_load_n(&k450_incarnation[n],__ATOMIC_ACQUIRE);
    bool stale=!requested && previous_inc!=inc;
    uint32_t count=__atomic_add_fetch(&k450_events[n],1,__ATOMIC_RELAXED);
    uint32_t local=__atomic_add_fetch(&k450_inc_events[n],1,__ATOMIC_RELAXED);
    if(requested){
        __atomic_add_fetch(&k450_requested,1,__ATOMIC_RELAXED);
        __atomic_add_fetch(result.confirmed?&k450_confirmed:&k450_unconfirmed,1,__ATOMIC_RELAXED);
    }else{
        __atomic_add_fetch(&k450_skipped,1,__ATOMIC_RELAXED);
        if(stale)__atomic_add_fetch(&k450_cross_skip,1,__ATOMIC_RELAXED);
    }
    bool anomaly=stale||(requested&&!result.confirmed);
    if(anomaly&&!__atomic_exchange_n(&k450_first_anomaly,1,__ATOMIC_RELAXED))
        printf("K439R 26 completion anomaly g=%d i=%u seq=%u prev=%u/%u done=%u req=%u irq=%x\n",
            n,inc,seq,previous_inc,previous,done,requested,result.raw);
    if(local<=8||(anomaly&&count<=64)||(count%1024)==0){
        printf("K450 DONE g=%d inc=%u seq=%u done=%u cleaned=%u/%u req=%u ok=%u irq=%x us=%llu fatal=%u advance=%u\n",
            n,inc,seq,done,previous_inc,previous,requested,result.confirmed,result.raw,
            (unsigned long long)result.elapsed,lg_slots[n].fatal,requested);
        k450_summary();
    }
}
static void k450_wait_error(int n,uint32_t seq,int status,uint64_t elapsed)
{
    unsigned count=__atomic_add_fetch(&k450_wait_errors,1,__ATOMIC_RELAXED);
    if(count<=32){
        uint32_t inc=n>=1&&n<8?__atomic_load_n(&k450_incarnation[n],__ATOMIC_ACQUIRE):0;
        printf("K450 WAIT g=%d inc=%u seq=%u status=%d us=%llu\n",n,inc,seq,status,(unsigned long long)elapsed);
        k450_summary();
    }
}
