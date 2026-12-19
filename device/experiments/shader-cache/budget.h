/* Byte accounting only. Never grant permission based on a log/boot argument. */
enum budget_reason {
    INVALID_FS=1, ACTIVE_LIMIT=2, COPY_LIMIT=4, STORE_PROXY=8, RAM_RESERVE=16
};
struct budget {
    uint64_t blocks, bfree, bavail, bsize, active, extra;
    uint64_t used, available;
};
#define STORE_LIMIT (1792*MIB)
#define RAM_RESERVE_BYTES (256*MIB)
static unsigned check_budget(struct budget *b)
{
    unsigned flags=0;
    if (b->active>MAX_BYTES) flags|=ACTIVE_LIMIT;
    if (b->extra>MAX_BYTES) flags|=COPY_LIMIT;
    if (!b->blocks || !b->bsize || b->blocks>UINT64_MAX/b->bsize ||
        b->bfree>b->blocks || b->bavail>b->bfree) return flags|INVALID_FS;
    b->used=(b->blocks-b->bfree)*b->bsize;
    b->available=b->bavail*b->bsize;
    if (b->used>STORE_LIMIT || b->extra>STORE_LIMIT-b->used) flags|=STORE_PROXY;
    if (b->available<RAM_RESERVE_BYTES || b->extra>b->available-RAM_RESERVE_BYTES)
        flags|=RAM_RESERVE;
    return flags;
}
