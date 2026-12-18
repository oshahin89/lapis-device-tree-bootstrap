enum mode { ORIGINAL,RAW,EXPONENT,SUM,PREDICATE,BRANCH,CONSTANT,STRICT };
struct scenario {
    enum mode mode;
    int uniform;
    unsigned rotate;
    bool single,clear,split;
};
static const struct scenario scenarios[]={
    {ORIGINAL,-1,0,0,0,0}, // reproduce failing spatial case
    {ORIGINAL,-1,0,0,0,0}, // independent repeat
    {ORIGINAL,0,0,0,0,0},  // +Inf RGB
    {ORIGINAL,1,0,0,0,0},  // NaN alpha
    {ORIGINAL,2,0,0,0,0},  // half overflow
    {ORIGINAL,3,0,0,0,0},  // finite
    {ORIGINAL,4,0,0,0,0},  // -Inf RGB
    {ORIGINAL,5,0,0,0,0},  // +Inf alpha
    {ORIGINAL,-1,1,0,0,0}, // rotate exception regions
    {RAW,-1,0,0,0,0},
    {EXPONENT,-1,0,0,0,0},
    {SUM,-1,0,0,0,0},
    {PREDICATE,-1,0,0,0,0},
    {BRANCH,-1,0,0,0,0},
    {CONSTANT,-1,0,0,0,0},
    {ORIGINAL,-1,0,1,0,0}, // one RT
    {ORIGINAL,-1,0,0,1,0}, // clear distinct seed
    {STRICT,-1,0,0,0,0},
    {ORIGINAL,-1,0,0,0,1}, // separate four draw calls in one pass
};
static unsigned input_band(const struct scenario *p,unsigned q)
{return p->uniform>=0?(unsigned)p->uniform:(q+p->rotate)%4;}
static const uint16_t *oracle(enum mode mode,unsigned q)
{
    switch(mode){
    case RAW:return expected_input[q];
    case EXPONENT:return expected_exponent[q];
    case SUM:return expected_sum[q];
    case PREDICATE:return expected_predicate[q];
    case CONSTANT:return expected_constant[q];
    default:return expected_sanitized[q];
    }
}
struct replay_module {const char *name;const uint8_t *bytes;size_t size;};
static struct replay_module select_module(enum mode mode)
{
#define MOD(n) (struct replay_module){#n,n,sizeof(n)}
    switch(mode){
    case RAW:return MOD(K447_IsrcRaw);
    case EXPONENT:return MOD(K448_Exponent);
    case SUM:return MOD(K448_Sum);
    case PREDICATE:return MOD(K448_Predicate);
    case BRANCH:return MOD(K448_Branch);
    case CONSTANT:return MOD(K448_Constant);
    case STRICT:return MOD(K448_Strict);
    default:return (struct replay_module){"TimgA2Xhfcu_Isrc",replay_fs,sizeof(replay_fs)};
    }
#undef MOD
}
