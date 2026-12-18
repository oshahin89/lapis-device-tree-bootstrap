#!/usr/bin/env python3
"""Instrument exact K449 kernel policy with group-lifetime/completion witnesses."""
import argparse
from pathlib import Path

HERE=Path(__file__).resolve().parent

def edit(s,a,b):
    assert s.count(a)==1,a
    return s.replace(a,b)

def stage(source):
    s=source
    s=edit(s,"/* a group with one queue on the VM; its CSG slot (1..7), or < 0 */",
           (HERE/"completion-witness.h").read_text()+"\n/* a group with one queue on the VM; its CSG slot (1..7), or < 0 */")
    s=edit(s,"\tsl->active = 1;\n\tk439_created++;","""    k450_group_start(n);
    printf("K450 GROUP g=%d inc=%u vm=%d ring=%llx/%u sync=%llx in=%llx out=%llx susp=%llx/%u psusp=%llx/%u\\n",
        n,k450_incarnation[n],vm,(unsigned long long)gr->ring_pa,gr->ring_size,
        (unsigned long long)gr->sync_pa,(unsigned long long)gr->uin_pa,(unsigned long long)gr->uout_pa,
        (unsigned long long)gr->susp_pa,gr->susp_pages,(unsigned long long)gr->psusp_pa,gr->psusp_pages);
\tsl->active = 1;
\tk439_created++;""")
    s=edit(s,"\t\tstruct lg_slot *sl = &lg_slots[n];\n\t\tsl->csgin[0]","""        printf("K450 GROUP END g=%d inc=%u seq=%u observed=%u fatal=%u\\n",n,k450_incarnation[n],
            lg_groups[n].seq,k450_inc_events[n],lg_slots[n].fatal);
        k450_summary();
\t\tstruct lg_slot *sl = &lg_slots[n];
\t\tsl->csgin[0]""")
    s=edit(s,"\t\t\tseq = ++gr->seq;","""\t\t\tseq = ++gr->seq;
            unsigned count=__atomic_add_fetch(&k450_submits[n],1,__ATOMIC_RELAXED);
            if(count<=16||(count%1024)==0)
                printf("K450 SUB g=%d inc=%u vm=%d seq=%u stream=%llx bytes=%u\\n",
                    n,k450_incarnation[n],gr->vm,seq,(unsigned long long)stream,size);""")
    s=edit(s,"static void\nlg_l2_clean_locked(void)","static struct k450_clean_result\nlg_l2_clean_locked(void)")
    s=edit(s,"\tgw(GPU_INT_CLEAR, LG_IRQ_CLEAN_DONE);\n\tif (lg_cleans++ < 5) {","""    uint32_t raw=g(GPU_INT_RAWSTAT);
    struct k450_clean_result observed={raw,i<20000,lg_now_us()-t0};
\tgw(GPU_INT_CLEAR, LG_IRQ_CLEAN_DONE);
\tif (lg_cleans++ < 5) {""")
    s=edit(s,'\t\t    i >= 20000 ? " -- NOT confirmed (20 ms)" : "");\n\t}\n}', '\t\t    i >= 20000 ? " -- NOT confirmed (20 ms)" : "");\n\t}\n    return observed;\n}')
    s=edit(s,"\tuint32_t done = *lg_groups[n].sync, cleaned = __atomic_load_n(&lg_cleaned_seq[n], __ATOMIC_ACQUIRE);",
"""\tuint32_t done = *lg_groups[n].sync, cleaned = __atomic_load_n(&lg_cleaned_seq[n], __ATOMIC_ACQUIRE);
    uint32_t previous_inc=__atomic_load_n(&k450_cleaned_incarnation[n],__ATOMIC_ACQUIRE);
    bool requested=false;
    struct k450_clean_result observed={0};""")
    s=edit(s,"\t\tcleaned = lg_cleaned_seq[n];\n\t\tif","""\t\tcleaned = lg_cleaned_seq[n];
        previous_inc=__atomic_load_n(&k450_cleaned_incarnation[n],__ATOMIC_ACQUIRE);
\t\tif""")
    s=edit(s,"\t\t\tlg_l2_clean_locked();\n\t\t\t__atomic_store_n(&lg_cleaned_seq[n], *lg_groups[n].sync, __ATOMIC_RELEASE);",
"""            requested=true;
            observed=lg_l2_clean_locked();
\t\t\t__atomic_store_n(&lg_cleaned_seq[n], *lg_groups[n].sync, __ATOMIC_RELEASE);
            __atomic_store_n(&k450_cleaned_incarnation[n],k450_incarnation[n],__ATOMIC_RELEASE);""")
    s=edit(s,"\t\tlck_mtx_unlock(&lg_mtx);\n\t}\n}\n\n/* 0 when submission seq is done",
"""\t\tlck_mtx_unlock(&lg_mtx);
\t}
    k450_observe_done(n,seq,done,cleaned,previous_inc,requested,observed);
}

/* 0 when submission seq is done""")
    a=s.index("int\nlapis_gpu_group_wait(")
    b=s.index("\nint\nlapis_gpu_group_fatal",a)
    wait=s[a:b]
    wait=edit(wait,"\t\treturn -3;\n\t}\n\tuint64_t t0","        k450_wait_error(n,seq,-3,0);\n\t\treturn -3;\n\t}\n\tuint64_t t0")
    wait=edit(wait,"\t\t\treturn -2;","            k450_wait_error(n,seq,-2,lg_now_us()-t0);\n\t\t\treturn -2;")
    wait=edit(wait,"\t\t\treturn -1;","            k450_wait_error(n,seq,-1,t);\n\t\t\treturn -1;")
    wait=edit(wait,"\t\t\treturn -3;","            k450_wait_error(n,seq,-3,lg_now_us()-t0);\n\t\t\treturn -3;")
    return s[:a]+wait+s[b:]

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("out",type=Path)
    p.add_argument("mode",choices=("isolated","passive","active"))
    a=p.parse_args()
    original=Path("artifacts/.gpu-k449-allocator.J2L2bB/lapis_gpu.c" if a.mode=="isolated" else "artifacts/.gpu-k439-display.4V7UOy/lapis_gpu.c")
    (a.out/"lapis_gpu.c").write_text(stage(original.read_text()))
