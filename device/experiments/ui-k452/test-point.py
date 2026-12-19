"""Run the archived Darwin shim's actual signal/transfer/wait paths with an unfinished GPU."""
import subprocess,tempfile,hashlib
from pathlib import Path
s=Path('artifacts/.gpu-k442-live-views.59XDav/lapis_drm.c').read_text()
assert hashlib.sha256(s.encode()).hexdigest()=='9d9a7c32819b11ec3fa80d48aa642e5d14a9ad1356e6fd8d37e1489f6eaf1053'
def cut(a,b):return s[s.index(a):s.index(b,s.index(a))]
body=cut('#define SYNCOBJS','\nint\ndrmSyncobjTimelineSignal')+cut('static int\ntimeline_wait(', '\nint\ndrmSyncobjWait')+cut('int\ndrmSyncobjTransfer','/* --- the requests')+cut('static void\nsync_ops_signal','\n}\n')+'\n}\n'
prefix=r'''
#include <stdint.h>
#include <errno.h>
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <time.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <drm.h>
#include <panthor_drm.h>
static atomic_uint hw,other;
static bool fence_done(unsigned group,unsigned seq,int64_t timeout){assert(group==2||group==3);return seq<=(group==2?hw:other);}
static int64_t now_ns(void){struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1000000000ll+t.tv_nsec;}
static void probe_count(unsigned n){}
static void sync_after_wait(void){}
'''
main=r'''
static void *delayed(void *arg){
   unsigned a=*(unsigned*)arg;
   struct timespec t={0,2000000};nanosleep(&t,NULL);
   struct drm_panthor_sync_op op={.handle=a,.flags=DRM_PANTHOR_SYNC_OP_SIGNAL};
   struct drm_panthor_obj_array ops={.array=(uintptr_t)&op,.count=1,.stride=sizeof(op)};
   sync_ops_signal(&ops,(struct fence){2,2});
   nanosleep(&t,NULL);hw=2;return NULL;
}
int main(void){
 unsigned a,b;
 assert(!drmSyncobjCreate(0,0,&a)&&!drmSyncobjCreate(0,0,&b));
 assert(timeline_wait(0,&a,NULL,1,0,0,NULL)==-EINVAL);
 assert(timeline_wait(0,&a,NULL,1,0,DRM_SYNCOBJ_WAIT_FLAGS_WAIT_FOR_SUBMIT,NULL)==-ETIME);
 struct drm_panthor_sync_op signal={.handle=a,.flags=DRM_PANTHOR_SYNC_OP_SIGNAL};
 struct drm_panthor_obj_array ops={.array=(uintptr_t)&signal,.count=1,.stride=sizeof(signal)};
 sync_ops_signal(&ops,(struct fence){2,1});
 signal.handle=b;sync_ops_signal(&ops,(struct fence){3,1});
 other=1;
 assert(!timeline_wait(0,&b,NULL,1,0,0,NULL));
 assert(timeline_wait(0,&a,NULL,1,0,0,NULL)==-ETIME);
 hw=1;
 assert(!timeline_wait(0,&a,NULL,1,0,0,NULL));
 assert(!drmSyncobjReset(0,&a,1));
 assert(timeline_wait(0,&a,NULL,1,0,DRM_SYNCOBJ_WAIT_FLAGS_WAIT_FOR_SUBMIT,NULL)==-ETIME);
 pthread_t t;
 assert(!pthread_create(&t,NULL,delayed,&a));
 assert(!timeline_wait(0,&a,NULL,1,now_ns()+1000000000ll,DRM_SYNCOBJ_WAIT_FLAGS_WAIT_FOR_SUBMIT,NULL));
 assert(hw==2);pthread_join(t,NULL);
 assert(!drmSyncobjDestroy(0,a));
 assert(timeline_wait(0,&a,NULL,1,0,0,NULL)==-EINVAL);
 for(unsigned base=0;base<=1;base++){
    unsigned vm,bin;
    assert(!drmSyncobjCreate(0,DRM_SYNCOBJ_CREATE_SIGNALED,&vm));
    assert(!drmSyncobjCreate(0,0,&bin));
    hw=1;
    for(unsigned i=1;i<=3;i++){
       uint64_t point=base+i;
       struct drm_panthor_sync_op op={.handle=vm,.timeline_value=point,
          .flags=DRM_PANTHOR_SYNC_OP_SIGNAL|DRM_PANTHOR_SYNC_OP_HANDLE_TYPE_TIMELINE_SYNCOBJ};
       struct drm_panthor_obj_array arr={.array=(uintptr_t)&op,.count=1,.stride=sizeof(op)};
       sync_ops_signal(&arr,(struct fence){2,i+1});
       assert(!drmSyncobjTransfer(0,bin,0,vm,point,0));
       int bo=timeline_wait(0,&vm,&point,1,0,0,NULL);
       int cb=timeline_wait(0,&bin,NULL,1,0,0,NULL);
       printf("base=%u draw=%u before completion BO=%d cb=%d\n",base,i,bo,cb);
       assert(bo==cb && bo==(!base&&i==1?0:-ETIME));
       if(base==1 && i==1){
          unsigned separate;
          assert(!drmSyncobjCreate(0,DRM_SYNCOBJ_CREATE_SIGNALED,&separate));
          assert(!drmSyncobjTransfer(0,separate,1,vm,point,0));
          uint64_t one=1;
          assert(!timeline_wait(0,&separate,&one,1,0,0,NULL));
          puts("Residual separate signaled timeline accepts point 1, independent of VM fix");
       }
       hw++;
       assert(!timeline_wait(0,&vm,&point,1,0,0,NULL));
       assert(!timeline_wait(0,&bin,NULL,1,0,0,NULL));
    }
 }
}
'''
with tempfile.TemporaryDirectory() as d:
    src=Path(d)/'test.c';src.write_text(prefix+body+main)
    subprocess.run(['cc','-pthread','-Ibuild/mesa26-linux/mesa-26.3.1/include/drm-uapi',str(src),'-o',d+'/test'],check=True)
    subprocess.run([d+'/test'],check=True)
