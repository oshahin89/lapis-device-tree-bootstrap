"""Generate a count-only mini program privately, plus exercise the same sink on host archives."""
from pathlib import Path
from hashlib import sha256
import os,sys,subprocess
r=Path('reference/hakios-xnu-kernel').resolve()
out=Path(sys.argv[1]).resolve()
out.mkdir(mode=0o700)
s=(r/'init/var_store.c').read_text()
assert sha256(s.encode()).hexdigest()=='93e2eeb468e27b5cce25ba662067e23983a3236e3c38d1f968b560fef9f042bc'
sink=r'''
static int meter(uint64_t n) {
    if(stream_bytes>SLOT_BYTES-BLOCK || n>SLOT_BYTES-BLOCK-stream_bytes) return 0;
    stream_bytes+=n;
    return 1;
}
static uint64_t packed_disk(void){
    return BLOCK+((stream_bytes+BLOCK-1)/BLOCK)*BLOCK;
}
'''
a=s.index('static int\nout(const void *data')
b=s.index('static int\nout_pad',a)
# Host: shadow every write at the serializer boundary, independently count a
# second pass through the same pack_one and pack_dirtime with no archive IO.
host=s[:a]+sink+'static int measuring;\n'+s[a:].replace('const uint8_t *p = data;\n\n\tstream_crc','const uint8_t *p = data;\n    if(measuring)return meter(n);\n\n\tstream_crc',1)
assert 'if(measuring)' in host
(out/'host.c').write_text(host)
t=(r/'workbench/var_store_test.c').read_text().replace('../init/var_store.c','host.c')
for suffix,tail in [('many','50'),('hl_second','53')]:
    anchor='archive_end(0, '+tail+');'
    body='''strcpy(path,ROOT "/many"); CHECK(pack_one("many",&st),"count ACL/xattr");''' if suffix=='many' else '''
        strcpy(path,ROOT "/hl_first"); CHECK(t_lstat(path,&st)==0&&pack_one("hl_first",&st),"first");
        strcpy(path,ROOT "/hl_second"); CHECK(t_lstat(path,&st)==0&&pack_one("hl_second",&st),"link");'''
    t=t.replace(anchor,anchor+'''
        CHECK(read_head(0,&h)&&pass(&h,0),"archive CRC");
        archive_begin(0); measuring=1;
        '''+body+'''
        CHECK(stream_bytes==h.bytes&&entries==h.entries,"serialized bytes match");
        CHECK(packed_disk()==BLOCK+((h.bytes+BLOCK-1)/BLOCK)*BLOCK,"archive extent");
        measuring=0;''')
t=t.replace('/* erase: an archive',r'''
    links=(void *)link_space;stream_bytes=0;
    CHECK(meter(0)&&packed_disk()==BLOCK,"empty");
    CHECK(meter(BLOCK)&&packed_disk()==2*BLOCK,"aligned");
    CHECK(meter(1)&&packed_disk()==3*BLOCK,"padding");
    stream_bytes=SLOT_BYTES-BLOCK-1;
    CHECK(meter(1)&&packed_disk()==SLOT_BYTES&&!meter(1)&&!meter((uint64_t)-1),"slot boundary");
    CHECK(is_skipped("tmp")&&is_skipped("run")&&!is_skipped("mobile/Library/LapisShaders"),"exclusions");
    struct stat ts={0};
    archive_begin(0);
    CHECK(pack_dirtime("sample",&ts),"timestamp");
    archive_end(0,1);
    CHECK(read_head(0,&h)&&pass(&h,0),"time CRC");
    measuring=1; archive_begin(0);
    CHECK(pack_dirtime("sample",&ts)&&h.bytes==stream_bytes,"timestamp size");
    measuring=0;
    /* erase: an archive''')
(out/'test.c').write_text(t)
def run(args):subprocess.run(args,cwd=out,check=True)
inc='-I'+str(r/'lib/libmini')
run(['cc','-std=c11','-Wall','-Wextra','-Werror','-O2',inc,'test.c','-o','test'])
run(['./test'])
# Replace the byte sink, elide regular-file data reads, remove device entry
# points and all original program entry logic. Never authorize a snapshot.
native=s[:a]+sink+'static int out(const void *p,uint64_t n){(void)p;return meter(n);}\n'+s[b:]
i=native.index('static uint8_t piece[256 * 1024];',native.index('pack_one('))
j=native.index('\n\tif (!out_pad()',i)
native=native[:i]+'''close(in_fd);
        if(!meter(size))return 0;
    }'''+native[j:]
native=native[:native.index('static int pass(')]
native=native.replace('#include "mini.h"','#include "mini.h"\n#define printf(...) ((void)0)')
native+=r'''
#undef printf
int main(int argc,char **argv,char **envp){
    (void)argv;(void)envp;
    if(argc!=1||getuid()!=0||getppid()!=1)return 2;
    links=mmap(NULL,LINKS*sizeof(*links),PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANON,-1,0);
    if(links==MAP_FAILED)return 3;
    strcpy(path,ROOT);
    int ok=pack_tree("");
    printf("K451 COUNT reference=1 ok=%d payload=%llu disk=%llu entries=%llu skipped=%llu big=%llu changed=%u unsorted=%llu\n",
           ok,stream_bytes,packed_disk(),entries,skipped_kinds,skipped_big,changed_under,unsorted_dirs);
    return ok?0:4;
}
'''
(out/'count.c').write_text(native)
deps=Path('reference/xnu-12377-hakios-deps/host/bin').resolve()
os.environ.update(PATH=str(deps)+':'+os.environ['PATH'],XNU_CLANG_DIR='/usr/lib/llvm-21/bin',DARWIN_SDK=str(Path('reference/sdks/iPhoneOS16.5.sdk').resolve()),TOOLCHAIN='llvm')
cc=['xnu-clang','-arch','arm64','-Os','-static','-nostdlib','-ffreestanding','-fno-stack-protector','-fno-builtin',inc]
for src in ('mini.c','start.S'):run(cc+['-c',r/'lib/libmini'/src,'-o',src.split('.')[0]+'.o'])
run(cc+['-Wl,-e,_start','-Wl,-dead_strip','-Wl,-pagezero_size,0x100000000','-o','count','count.c','mini.o','start.o'])
assert b'/dev/rufs_darwin' not in (out/'count').read_bytes()
print('PASS reference count and archive test, diagnostic only')
