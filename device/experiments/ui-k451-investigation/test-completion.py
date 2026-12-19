"""Opt-in K451 isolated experiment on the exact staged native wait path. No tree edits."""
from pathlib import Path
from runpy import run_path
import subprocess
import tempfile

prior=Path(__file__).resolve().parents[1]/'ui-k450-completion'


def candidate(source):
    """Keep both the fast path and mutex recheck scoped to the current incarnation."""
    lo=source.index('\nlg_done_seen(int n, uint32_t seq)')
    hi=source.index('\nint\nlapis_gpu_group_wait',lo)
    body=source[lo:hi]
    test='if ((int32_t)(seq - cleaned) > 0 ||'
    if body.count(test)!=2:
        raise ValueError('unexpected native wait path')
    body=body.replace(test,'if (previous_inc != __atomic_load_n(&k450_incarnation[n],__ATOMIC_ACQUIRE) || (int32_t)(seq - cleaned) > 0 ||')
    return source[:lo]+body+source[hi:]


if __name__=='__main__':
    baseline=run_path(str(prior/'test-native-completion.py'))
    staged=baseline['source']
    assert staged==Path('artifacts/.gpu-k450-isolated-kernel.8bFioQ/lapis_gpu.c').read_text()
    body=candidate(staged)
    body=body[body.index('#define LG_FLUSH_CLEAN_INV'):body.index('\nint\nlapis_gpu_group_fatal')]
    main=baseline['main'].replace('k450_cross_skip==1&&k450_cleaned_incarnation[1]==first',
        'k450_cross_skip==0&&k450_cleaned_incarnation[1]!=first&&k450_confirmed==2')
    main=main.replace('k450_confirmed==4','k450_confirmed==5').replace('PASS actual','PASS candidate')
    main=main.replace('syncs[1]=3;confirmed_irq=0;', '''
    assert(lapis_gpu_group_wait(1,2,100)==0 && k450_confirmed==2);
    syncs[1]=3;confirmed_irq=0;''')
    main=main.replace('int main(void){', """
static void *recycle(void *arg){
    int n=(int)(uintptr_t)arg;
    for(int i=0;i<100;i++){
        pthread_mutex_lock(&lg_mtx);
        lg_slots[n].active=0;
        setup(n,1);
        pthread_mutex_unlock(&lg_mtx);
        assert(lapis_gpu_group_wait(n,1,100)==0);
        assert(k450_cleaned_incarnation[n]==k450_incarnation[n]);
        assert(lapis_gpu_group_wait(n,1,100)==0);
    }
    return NULL;
}
int main(void){""").replace('    puts("PASS candidate', """
    assert(!pthread_create(&a,NULL,recycle,(void*)2));
    assert(!pthread_create(&b,NULL,recycle,(void*)3));
    pthread_join(a,NULL); pthread_join(b,NULL);
    assert(k450_confirmed==205&&k450_unconfirmed==1&&k450_cross_skip==0);
    puts("PASS 200 concurrent group lifetimes and deduplicated repeats");
    puts("PASS candidate""")
    with tempfile.TemporaryDirectory() as tmp:
        p=Path(tmp)/'wait.c'
        p.write_text(baseline['prefix']+(prior/'completion-witness.h').read_text()+body+main)
        subprocess.run(['cc','-std=c11','-pthread','-Wall','-Werror','-Wno-unused-variable',str(p),'-o',tmp+'/wait'],check=True)
        subprocess.run([tmp+'/wait'],check=True)
