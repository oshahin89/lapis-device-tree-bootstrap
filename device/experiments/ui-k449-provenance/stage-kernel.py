#!/usr/bin/env python3
"""Stage one bounded diagnostic or pool correction from exact K439 sources."""
from pathlib import Path
import sys
out=Path(sys.argv[1]); mode=sys.argv[2]; here=Path(__file__).parent
base=Path('artifacts/.gpu-k439-display.4V7UOy')
def replace(s,a,b):
    assert s.count(a)==1,a
    return s.replace(a,b)
if mode=='allocator':
    s=(base/'lapis_gpu.c').read_text()
    a=s.index('static uint64_t lg_free_list;'); b=s.index('static int\nlg_map_in',a)
    s=s[:a]+(here/'pool.h').read_text()+'\n'+s[b:]
    s=replace(s,'/* multi-page blocks go back page by page: the free list hands out single pages */','/* Return contiguous ranges only after existing unmap/termination path. */')
    s=replace(s,'k439_created, k439_destroyed, k439_retired,','k439_created, k439_destroyed, k439_retired,')
    a='(unsigned long long)((LG_POOL_PA + LG_POOL_SIZE - lg_pool_next) >> 12), k439_free_pages);\n\t}\n\tlck_mtx_unlock(&lg_mtx);'
    s=replace(s,a,a.replace('\n\t}', '''\n        (void)k449_run(1);
        printf("K439R 07 pool reuse=%u largest=%u free=%u high=%u\\n", k449_reuse,k449_largest,k439_free_pages,k449_high());
\t}'''))
    (out/'lapis_gpu.c').write_text(s)
else:
    source=Path('artifacts/.gpu-content-audit/xnu-build-src/bsd/dev/board/backlight.c')
    s=source.read_text()
    s=replace(s,'SYSCTL_NODE(_hw, OID_AUTO, backlight, CTLFLAG_RW | CTLFLAG_LOCKED, 0, "the panel\'s light");', '''SYSCTL_NODE(_hw, OID_AUTO, backlight, CTLFLAG_RW | CTLFLAG_LOCKED, 0, "the panel's light");
extern uint64_t hakios_touch_last;
SYSCTL_QUAD(_hw_backlight, OID_AUTO, lapis_touch_ticks, CTLFLAG_RD | CTLFLAG_LOCKED,
    &hakios_touch_last, "last physical touch, absolute ticks");''')
    s=replace(s,'if (done ? sent++ < 12 : failed++ < 12) {','if (done ? sent++ < 192 : failed++ < 24) {')
    s=replace(s,'printf("backlight: lapis: raw %u (0x51 %02x %02x) %s, INTSTA %#x MODE %#x\\n", raw,','printf("backlight: lapis: raw %u (0x51 %02x %02x) %s, INTSTA %#x MODE %#x\\n", raw,')
    s=replace(s,'behind = !apply((now + 512) >> 10);', '''behind = !apply((now + 512) >> 10);
            static unsigned samples;
            if(samples++<192 && lapis_mtk) {
                printf("K449 BL at=%llu auto=%u lux=%u offset=%d user=%u power=%u cap=%u want=%u target=%u goal=%u level=%u mapped=%u shown=%u raw=%u pending=%u\\n",
                    (unsigned long long)now_us(), !by_hand,lux,auto_offset,user_level,on,cap,want,target,goal,(now+512)>>10,
                    bl_level_to_raw((now+512)>>10,profile.raw_min,profile.raw_max),shown_level,shown_raw,behind);
            }''')
    (out/'backlight.c').write_text(s)
