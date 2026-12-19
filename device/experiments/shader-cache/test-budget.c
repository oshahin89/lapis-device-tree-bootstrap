#include <stdint.h>
#include <assert.h>
#define MIB (UINT64_C(1)<<20)
#define MAX_BYTES (384*MIB)
#include "budget.h"
int main(void)
{
    struct budget b={.blocks=2048,.bfree=256,.bavail=256,.bsize=MIB};
    assert(check_budget(&b)==0);
    b.extra=1;
    assert(check_budget(&b)==(STORE_PROXY|RAM_RESERVE));
    b.extra=0;b.blocks=3072;b.bavail=b.bfree=1024;
    assert(check_budget(&b)==STORE_PROXY);
    b.blocks=1024;b.bfree=b.bavail=255;
    assert(check_budget(&b)==RAM_RESERVE);
    b.bfree=b.bavail=1024;b.active=MAX_BYTES+1;b.extra=MAX_BYTES+1;
    assert(check_budget(&b)==(ACTIVE_LIMIT|COPY_LIMIT));
    b.active=b.extra=0;b.blocks=UINT64_MAX;
    assert(check_budget(&b)==INVALID_FS);
    b.blocks=1024;b.bsize=0;
    assert(check_budget(&b)==INVALID_FS);
    b.bsize=16384;b.bfree=1023;
    assert(check_budget(&b)==INVALID_FS);
}
