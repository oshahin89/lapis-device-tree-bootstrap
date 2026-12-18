#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define LG_POOL_PA 0x58000000UL
#define LG_POOL_SIZE 0x400000UL
static uint64_t lg_pool_next=LG_POOL_PA;
static unsigned k439_free_pages;
static uint64_t pool[LG_POOL_SIZE/8];
static volatile void *lg_pool_va(uint64_t pa){return &pool[(pa-LG_POOL_PA)/8];}
#include "pool.h"
static void reset(void){memset(k449_free,0,sizeof(k449_free));lg_pool_next=LG_POOL_PA;k439_free_pages=k449_reuse=0;}
int main(void){
    reset();uint64_t live=lg_alloc(512);assert(live==LG_POOL_PA);
    uint64_t blocks[16];for(unsigned i=0;i<16;++i){blocks[i]=lg_alloc(31);assert(blocks[i]);}
    assert(lg_alloc(16));assert(!lg_alloc(1));
    for(unsigned i=0;i<16;++i)lg_free(blocks[i],31);
    assert(k439_free_pages==496);
    for(unsigned repeat=0;repeat<100;++repeat){
       uint64_t p[6];unsigned n[]={16,1,1,1,7,7};
       for(unsigned j=0;j<6;++j){p[j]=lg_alloc(n[j]);assert(p[j]>=LG_POOL_PA+512*4096);memset((void*)lg_pool_va(p[j]),0xa5,n[j]*4096);}
       for(unsigned j=0;j<6;++j)lg_free(p[j],n[j]);
       assert(k439_free_pages==496);
    }
    assert(k449_reuse==3300);assert(lg_alloc(0)==0&&lg_alloc(1025)==0);
    reset();uint64_t a=lg_alloc(1023);assert(a);lg_free(a+1022*4096,1);
    assert(lg_alloc(2)==a+1022*4096); /* free tail neighbor joins unused tail */
    lg_free(a+1022*4096,2);lg_free(a+1022*4096,2);assert(k439_free_pages==2);
    uint64_t b=lg_alloc(2);assert(b==a+1022*4096);for(unsigned i=0;i<1024;++i)assert(((volatile uint64_t*)lg_pool_va(b))[i]==0);
    reset();for(unsigned i=0;i<1024;++i)assert(lg_alloc(1));
    for(unsigned i=0;i<1024;i+=2)lg_free(LG_POOL_PA+i*4096,1);
    assert(!lg_alloc(2)&&k449_largest==1&&k439_free_pages==512);
    puts("PASS contiguous recycle, 100 group lifetimes, genuine fragmentation, tail merge, zeroing and double free rejection");
}
