/* Five bounded windows covering actual Lock Screen and owner gesture phases. */
static unsigned k449_phase(uint64_t time)
{
    if(time<75000000||time>=225000000)return 5;
    return (unsigned)((time-75000000)/30000000);
}
static bool k449_trigger(uint64_t time,uint64_t touch,unsigned phase)
{
    if(phase>=5)return false;
    return phase==0 || (touch&&time>=touch&&time-touch<=1500000) ||
           time>=75000000+(uint64_t)(phase+1)*30000000-5000000;
}
