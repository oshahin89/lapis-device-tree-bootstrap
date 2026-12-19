/* Native Lapis cache evidence, emitted before screen/first disk lookup.
 * Counts are process-local; BackBoard's summary survives ring wrap.
 * No GPU waits or runtime filesystem mutations are added here. */
#include <fcntl.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <stdlib.h>

void lapis_k450_cache_before(unsigned kind);
void lapis_k450_cache_after(unsigned kind,bool hit);
PUBLIC void lapis_k450_cache_graphics(void);

static unsigned k450_cache_graphics, k450_cache_first[2];
static unsigned k450_cache_hits[2], k450_cache_misses[2], k450_mem_hits, k450_air_compiles;
static uint64_t k450_cache_start[2];
static bool k450_is_backboard(void)
{
    const char *name=getprogname();
    return name && !strcmp(name,"backboardd");
}
static uint64_t k450_cache_clock(void)
{
    struct timespec t;
    if(clock_gettime(CLOCK_MONOTONIC,&t))return 0;
    return (uint64_t)t.tv_sec*1000000+(uint64_t)t.tv_nsec/1000;
}
static void k450_cache_marker(char *line,size_t size)
{
    int fd=open("/private/var/run/lapis-cache-init",O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
    ssize_t n=fd>=0?read(fd,line,size-1):-1;
    int error=n<0?errno:0;
    if(fd>=0)close(fd);
    if(n<=0){snprintf(line,size,"NOT_VERIFIED_COLD missing_marker stage=%s errno=%d",fd<0?"open":n<0?"read":"empty",error);return;}
    line[n]=0;
    char *lf=strchr(line,'\n');
    if(lf)*lf=0;
}
static void k450_graphics_start(void)
{
    if(__atomic_exchange_n(&k450_cache_graphics,1,__ATOMIC_RELAXED))return;
    char marker[120];k450_cache_marker(marker,sizeof(marker));
    uint64_t at=k450_cache_clock();
    fprintf(stderr,"K450 CACHE graphics pid=%d at=%llu %s\n",getpid(),(unsigned long long)at,marker);
    if(k450_is_backboard()){
        char state[32]="NOT_VERIFIED_COLD",mode[16]="unknown";
        unsigned long long start=0,end=0;
        if(sscanf(marker,"%31s mode=%15s start=%llu end=%llu",state,mode,&start,&end)!=4||!end||end>at)
            strcpy(state,"NOT_VERIFIED_COLD");
        fprintf(stderr,"K439R 22 graphics at=%llu init_end=%llu %s mode=%s\n",(unsigned long long)at,end,state,mode);
    }
}
PUBLIC void lapis_k450_cache_graphics(void) {k450_graphics_start();}

/* kind=0 AIR/NIR persistent specialization; kind=1 native machine cache. */
void lapis_k450_cache_before(unsigned kind)
{
    if(kind>1)return;
    k450_graphics_start();
    if(__atomic_exchange_n(&k450_cache_first[kind],1,__ATOMIC_RELAXED))return;
    uint64_t at=k450_cache_clock();
    __atomic_store_n(&k450_cache_start[kind],at,__ATOMIC_RELAXED);
    fprintf(stderr,"K450 CACHE first_lookup pid=%d kind=%u at=%llu\n",getpid(),kind,(unsigned long long)at);
}
static void k450_cache_report(unsigned kind)
{
    unsigned h=__atomic_load_n(&k450_cache_hits[kind],__ATOMIC_RELAXED);
    unsigned m=__atomic_load_n(&k450_cache_misses[kind],__ATOMIC_RELAXED);
    unsigned mem=__atomic_load_n(&k450_mem_hits,__ATOMIC_RELAXED);
    unsigned air=__atomic_load_n(&k450_air_compiles,__ATOMIC_RELAXED);
    unsigned event=h+m+(kind?0:mem+air);
    if(event>4&&event%32)return;
    uint64_t first=__atomic_load_n(&k450_cache_start[kind],__ATOMIC_RELAXED);
    fprintf(stderr,"K450 CACHE counts pid=%d kind=%u first=%llu hit=%u miss=%u mem=%u air=%u\n",
            getpid(),kind,(unsigned long long)first,h,m,mem,air);
    if(k450_is_backboard())
        fprintf(stderr,"K439R %02u cache kind=%u first=%llu hit=%u miss=%u mem=%u air=%u\n",
                23+kind,kind,(unsigned long long)first,h,m,mem,air);
}
void lapis_k450_cache_after(unsigned kind,bool hit)
{
    if(kind>1)return;
    unsigned *count=hit?&k450_cache_hits[kind]:&k450_cache_misses[kind];
    __atomic_add_fetch(count,1,__ATOMIC_RELAXED);
    k450_cache_report(kind);
}
static void k450_air_event(bool memory)
{
    __atomic_add_fetch(memory?&k450_mem_hits:&k450_air_compiles,1,__ATOMIC_RELAXED);
    k450_cache_report(0);
}
