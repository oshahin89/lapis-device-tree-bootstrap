#include <sys/ucontext.h>
#include <mach-o/dyld.h>
#include <pthread.h>
static volatile sig_atomic_t mark451,run451;
static uintptr_t low451,high451;
static void step451(int m){
    mark451=m;
    printf("K451 STEP run=%d step=%d\n",(int)run451,m);
}
static char *hex451(char *p,uintptr_t v){
    for(int i=60;i>=0;i-=4)*p++="0123456789abcdef"[(v>>i)&15];
    return p;
}
static void fault451(int sig,siginfo_t *info,void *opaque){
    ucontext_t *ctx=opaque;
    char line[512],*p=line;
#define FIELD451(key,value) do{const char *q=key;while(*q)*p++=*q++;p=hex451(p,(uintptr_t)(value));}while(0)
#define SEND451() do{*p++='\n';(void)write(2,line,(size_t)(p-line));p=line;}while(0)
    FIELD451("K451 FAULT run=",run451);FIELD451(" step=",mark451);
    FIELD451(" sig=",sig);FIELD451(" addr=",info?info->si_addr:0);
    if(ctx&&ctx->uc_mcontext){
        mcontext_t m=ctx->uc_mcontext;
        uintptr_t fp=__darwin_arm_thread_state64_get_fp(m->__ss);
        FIELD451(" pc=",__darwin_arm_thread_state64_get_pc(m->__ss));
        FIELD451(" lr=",__darwin_arm_thread_state64_get_lr(m->__ss));
        FIELD451(" sp=",__darwin_arm_thread_state64_get_sp(m->__ss));
        FIELD451(" fp=",fp);FIELD451(" far=",m->__es.__far);SEND451();
        for(unsigned j=0;j<29;j+=8){
            FIELD451("K451 REGS first=",j);
            for(unsigned i=j;i<j+8&&i<29;i++)FIELD451(" ",m->__ss.__x[i]);
            SEND451();
        }
        /* Bounded frame-record walk only in the registered main stack.
           No symbolization, allocations or unwinding APIs on signal path. */
        for(unsigned i=0;i<8&&low451&&fp>=low451&&fp<=high451-16&&!(fp&15);i++){
            const volatile uintptr_t *record=(const volatile uintptr_t *)fp;
            uintptr_t next=record[0],lr=record[1];
            FIELD451("K451 FRAME fp=",fp);FIELD451(" return=",lr);SEND451();
            if(next<=fp)break;
            fp=next;
        }
    }else SEND451();
    if(!info||info->si_code<=0)(void)kill(getpid(),sig);
#undef FIELD451
#undef SEND451
}
static int install451(void){
    high451=(uintptr_t)pthread_get_stackaddr_np(pthread_self());
    size_t size=pthread_get_stacksize_np(pthread_self());
    if(size>16384&&high451>=size)low451=high451-size+16384;
    struct sigaction sa={0};sa.sa_sigaction=fault451;sa.sa_flags=SA_SIGINFO|SA_RESETHAND;
    sigemptyset(&sa.sa_mask);
    return sigaction(SIGSEGV,&sa,NULL)||sigaction(SIGBUS,&sa,NULL);
}
static void slides451(void){
    for(uint32_t i=0;i<_dyld_image_count();i++){
        const char *n=_dyld_get_image_name(i);
        if(n&&(!i||strstr(n,"HakiosMetal")||strstr(n,"liblapis_gallium")||strstr(n,"libobjc.")))
            printf("K451 SLIDE name=%s base=%p slide=%llx\n",strrchr(n,'/')?strrchr(n,'/')+1:n,
                   _dyld_get_image_header(i),(unsigned long long)_dyld_get_image_vmaddr_slide(i));
    }
}
