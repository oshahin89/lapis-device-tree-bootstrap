/* Record exact compiled allocation length, including disk-cache hits. CPU mapping only. */
extern void lapis_k446_bytes(const char *,unsigned long long,const char *,const void *,size_t);
struct k447_code_record { uint64_t address; size_t handle,size; uint32_t generation; };
static pthread_mutex_t k447_code_lock=PTHREAD_MUTEX_INITIALIZER;
static struct k447_code_record k447_codes[4096];
static unsigned k447_code_next;
static void k447_record_code(const struct panfrost_compiled_shader *state,size_t size)
{
    if (!state->bin.bo || !size) return;
    pthread_mutex_lock(&k447_code_lock);
    k447_codes[k447_code_next++%4096]=(struct k447_code_record){
        state->bin.gpu,panfrost_bo_handle(state->bin.bo),size,state->bin.bo->seqno};
    pthread_mutex_unlock(&k447_code_lock);
}
void lapis_k447_dump_code(const struct panfrost_compiled_shader *,uint64_t,unsigned,unsigned);
void lapis_k447_dump_code(const struct panfrost_compiled_shader *state,uint64_t commit,unsigned op,unsigned stage)
{
    if (!state || !state->bin.bo) return;
    struct panfrost_bo *bo=state->bin.bo;
    size_t size=0;
    pthread_mutex_lock(&k447_code_lock);
    for(unsigned i=0;i<4096;++i)
        if(k447_codes[i].address==state->bin.gpu && k447_codes[i].handle==panfrost_bo_handle(bo) && k447_codes[i].generation==bo->seqno)
            size=k447_codes[i].size;
    pthread_mutex_unlock(&k447_code_lock);
    const uint64_t off=state->bin.gpu>=bo->ptr.gpu ? state->bin.gpu-bo->ptr.gpu : UINT64_MAX;
    if (!size || size>32768 || !bo->ptr.cpu || off>panfrost_bo_size(bo) || size>panfrost_bo_size(bo)-off) {
        fprintf(stderr,"K447 ISA MISS c=%llu op=%u stage=%u address=%llx size=%zu\n",
                (unsigned long long)commit,op,stage,(unsigned long long)state->bin.gpu,size);
        return;
    }
    char label[48];snprintf(label,sizeof(label),"op%u-stage%u",op,stage);
    lapis_k446_bytes("ISA",state->bin.gpu,label,(const uint8_t*)bo->ptr.cpu+off,size);
}
