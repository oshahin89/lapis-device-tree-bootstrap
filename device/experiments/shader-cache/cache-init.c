/* Lapis cache maintenance. This executable runs synchronously from PID1's rc
 * after var_store load, before launchd. Nothing here accesses a block device. */
#define _DARWIN_C_SOURCE
#define _GNU_SOURCE
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <fcntl.h>
#include <dirent.h>
#include <errno.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#ifdef CACHE_HOST_TEST
#include <sys/statvfs.h>
#include <openssl/sha.h>
#include <sys/xattr.h>
#define HASH_CTX SHA256_CTX
#define HASH_INIT SHA256_Init
#define HASH_UPDATE SHA256_Update
#define HASH_FINAL SHA256_Final
#else
#include <sys/mount.h>
#include <mach/mach.h>
#include <sys/sysctl.h>
#include <sys/proc.h>
#include <copyfile.h>
#include <CommonCrypto/CommonDigest.h>
#define HASH_CTX CC_SHA256_CTX
#define HASH_INIT CC_SHA256_Init
#define HASH_UPDATE CC_SHA256_Update
#define HASH_FINAL CC_SHA256_Final
#endif

#ifndef CACHE_ABI
#define CACHE_ABI "lapis-k450-v1"
#endif
#ifndef CACHE_BUILD
#define CACHE_BUILD "K450"
#endif
#define SNAPROOT "lapis-shader-snapshots"
#define MARKER "lapis-cache-init"
#define MIB (UINT64_C(1)<<20)
#define MAX_FILES 100000
#define MAX_BYTES (384*MIB)
#define MAX_SNAPSHOTS 2
#define MAX_DEPTH 24
#define BASE_FLAGS (O_RDONLY|O_CLOEXEC|O_NOFOLLOW)
static const char *parents[]={"mobile/Library","db"};
static const char *leaves[]={"LapisShaders","hakios-metal-cache"};
static const char *names[]={"lapis","hakios"};
static int root, db, run, archive, parent[2];
static dev_t volume;
static const char *mode="COLD";
static char selected[48], pin[48], id[48];
static int marker=-1;
static unsigned budget_failure;
static uint64_t budget_used,budget_available;
struct tree {
    uint64_t files, bytes;
    unsigned char digest[32];
    struct stat st;
    int present;
};
struct manifest {
    char abi[80], id[48];
    struct tree trees[2];
};
static int fail(const char *what)
{
    fprintf(stderr,"K450 CACHE error=%s errno=%d (%s)\n",what,errno,strerror(errno));
    return -1;
}
static uint64_t now(void)
{
    struct timespec t;
    if(clock_gettime(CLOCK_MONOTONIC,&t))return 0;
    return (uint64_t)t.tv_sec*1000000+(uint64_t)t.tv_nsec/1000;
}
static void hex(const unsigned char *bytes, size_t n, char *out)
{
    for(size_t i=0;i<n;i++)snprintf(out+2*i,3,"%02x",bytes[i]);
}
static int check_id(const char *s)
{
    return strlen(s)==37 && !strncmp(s,"snap-",5) && strspn(s+5,"0123456789abcdef")==32;
}
static int same_volume(int fd, struct stat *st)
{
    if(fstat(fd,st))return -1;
    if(st->st_dev!=volume){errno=EXDEV;return -1;}
    return 0;
}
static int dir(int fd,const char *name)
{
    int result=openat(fd,name,BASE_FLAGS|O_DIRECTORY);
    struct stat st;
    if(result>=0 && same_volume(result,&st)){close(result);return -1;}
    return result;
}
static int path_dir(int fd,const char *path)
{
    char copy[128];if(strlen(path)>=sizeof(copy)){errno=EINVAL;return -1;}
    strcpy(copy,path);
    int current=dup(fd);char *save=NULL;
    for(char *p=strtok_r(copy,"/",&save);p&&current>=0;p=strtok_r(NULL,"/",&save)){
        int next=dir(current,p);close(current);current=next;
    }
    return current;
}
static int safe_private_dir(int fd)
{
    struct stat st;
    return same_volume(fd,&st)==0 && S_ISDIR(st.st_mode) && st.st_uid==geteuid() && !(st.st_mode&077);
}
static int compare_names(const void *a,const void *b)
{
    return strcmp(*(char *const *)a,*(char *const *)b);
}
static void free_names(char **list,size_t count)
{
    for(size_t i=0;i<count;i++)free(list[i]);
    free(list);
}
static int list_dir(int fd,char ***list,size_t *count)
{
    *list=NULL;*count=0;
    int own=dir(fd,".");
    if(own<0)return -1;
    DIR *d=fdopendir(own);if(!d){close(own);return -1;}
    struct dirent *e;int ret=0;size_t cap=0;
    for(;;){
        errno=0;e=readdir(d);
        if(!e){if(errno)ret=-1;break;}
        if(!strcmp(e->d_name,".")||!strcmp(e->d_name,".."))continue;
        if(*count>=MAX_FILES){errno=EFBIG;ret=-1;break;}
        if(*count==cap){
            cap=cap?cap*2:32;char **next=realloc(*list,cap*sizeof(char*));
            if(!next){ret=-1;break;}*list=next;
        }
        char *name=strdup(e->d_name);if(!name){ret=-1;break;}
        (*list)[(*count)++]=name;
    }
    closedir(d);
    if(ret){free_names(*list,*count);*list=NULL;*count=0;return -1;}
    if(*count)qsort(*list,*count,sizeof(char*),compare_names);
    return 0;
}
static int digest_node(int fd,HASH_CTX *hash,struct tree *tree,unsigned depth)
{
    struct stat st;
    if(depth>MAX_DEPTH||same_volume(fd,&st))return -1;
    uint64_t metadata[]={st.st_mode,st.st_uid,st.st_gid,S_ISREG(st.st_mode)?(uint64_t)st.st_size:0};
    HASH_UPDATE(hash,metadata,sizeof(metadata));
    if(S_ISDIR(st.st_mode)){
        char **entries;size_t count;
        if(list_dir(fd,&entries,&count))return -1;
        uint64_t n=count;HASH_UPDATE(hash,&n,sizeof(n));
        int rc=0;
        for(size_t i=0;i<count&&!rc;i++){
            HASH_UPDATE(hash,entries[i],(unsigned)strlen(entries[i])+1);
            struct stat child;
            if(fstatat(fd,entries[i],&child,AT_SYMLINK_NOFOLLOW)||child.st_dev!=volume||
               (!S_ISREG(child.st_mode)&&!S_ISDIR(child.st_mode))){errno=EINVAL;rc=-1;break;}
            int next=openat(fd,entries[i],BASE_FLAGS|(S_ISDIR(child.st_mode)?O_DIRECTORY:O_NONBLOCK));
            if(next<0){rc=-1;break;}
            rc=digest_node(next,hash,tree,depth+1);close(next);
        }
        free_names(entries,count);return rc;
    }
    if(!S_ISREG(st.st_mode)||st.st_nlink!=1||st.st_size<0||
       ++tree->files>MAX_FILES||(uint64_t)st.st_size>MAX_BYTES-tree->bytes){errno=EINVAL;return -1;}
    tree->bytes+=(uint64_t)st.st_size;
    unsigned char buf[65536];uint64_t got=0;
    for(;;){
        ssize_t n=read(fd,buf,sizeof(buf));if(n<0)return -1;if(!n)break;
        got+=(uint64_t)n;if(got>(uint64_t)st.st_size){errno=EIO;return -1;}
        HASH_UPDATE(hash,buf,(unsigned)n);
    }
    if(got!=(uint64_t)st.st_size){errno=EIO;return -1;}
    return 0;
}
static int inventory(int fd,const char *name,struct tree *tree)
{
    memset(tree,0,sizeof(*tree));
    int d=dir(fd,name);
    if(d<0)return errno==ENOENT?0:-1;
    tree->present=1;
    HASH_CTX h;HASH_INIT(&h);
    int rc=same_volume(d,&tree->st)||digest_node(d,&h,tree,0);
    HASH_FINAL(tree->digest,&h);close(d);return rc?-1:0;
}
static int same_tree(const struct tree *a,const struct tree *b)
{
    return a->present==b->present&&a->files==b->files&&a->bytes==b->bytes&&
           !memcmp(a->digest,b->digest,32);
}
static int write_all(int fd,const void *buf,size_t size)
{
    const char *p=buf;
    while(size){ssize_t n=write(fd,p,size);if(n<=0)return -1;p+=n;size-=(size_t)n;}
    return 0;
}
static int write_file(int fd,const char *name,const char *value)
{
    int file=openat(fd,name,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
    if(file<0)return -1;
    int rc=write_all(file,value,strlen(value));if(!rc&&fsync(file))rc=-1;
    if(close(file)&&!rc)rc=-1;
    return rc;
}
static int read_file(int fd,const char *name,char *buf,size_t cap)
{
    int file=openat(fd,name,BASE_FLAGS|O_NONBLOCK);
    if(file<0)return -1;
    struct stat st;int rc=-1;
    if(!same_volume(file,&st)&&S_ISREG(st.st_mode)&&st.st_uid==geteuid()&&st.st_nlink==1&&
       !(st.st_mode&022)&&st.st_size>=0&&(uint64_t)st.st_size<cap){
        ssize_t n=read(file,buf,cap-1);
        if(n==st.st_size){buf[n]=0;rc=0;}
    }
    close(file);if(rc)errno=EINVAL;return rc;
}
static int read_active(char *abi,size_t cap)
{
    if(read_file(archive,"active",abi,cap)){
        if(errno!=ENOENT)return -1;
        strcpy(abi,"unknown");
    }
    if(!*abi||strspn(abi,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.")!=strlen(abi))
        return -1;
    return 0;
}
static int write_manifest(int fd,const struct manifest *m)
{
    char buf[512],a[65],b[65];hex(m->trees[0].digest,32,a);hex(m->trees[1].digest,32,b);
    int n=snprintf(buf,sizeof(buf),"LAPISCACHE1 %s %s\n%d %" PRIu64 " %" PRIu64 " %s\n%d %" PRIu64 " %" PRIu64 " %s\n",
                   m->id,m->abi,m->trees[0].present,m->trees[0].files,m->trees[0].bytes,a,
                   m->trees[1].present,m->trees[1].files,m->trees[1].bytes,b);
    if(n<0||(size_t)n>=sizeof(buf))return -1;
    return write_file(fd,"manifest",buf);
}
static int load_manifest(int fd,const char *name,struct manifest *m)
{
    char actual[512],expected[512];
    if(!safe_private_dir(fd)||read_file(fd,"manifest",actual,sizeof(actual)))return -1;
    if(sscanf(actual,"LAPISCACHE1 %47s %79s",m->id,m->abi)!=2||
       strcmp(m->id,name)||!check_id(m->id)||strspn(m->abi,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.")!=strlen(m->abi))return -1;
    for(unsigned i=0;i<2;i++)if(inventory(fd,names[i],&m->trees[i]))return -1;
    char a[65],b[65];hex(m->trees[0].digest,32,a);hex(m->trees[1].digest,32,b);
    snprintf(expected,sizeof(expected),"LAPISCACHE1 %s %s\n%d %" PRIu64 " %" PRIu64 " %s\n%d %" PRIu64 " %" PRIu64 " %s\n",
             m->id,m->abi,m->trees[0].present,m->trees[0].files,m->trees[0].bytes,a,
             m->trees[1].present,m->trees[1].files,m->trees[1].bytes,b);
    if(strcmp(actual,expected))return -1;
    char **entries;size_t count;if(list_dir(fd,&entries,&count))return -1;
    int ok=count==1u+(unsigned)m->trees[0].present+(unsigned)m->trees[1].present;
    free_names(entries,count);return ok?0:-1;
}
/* Only used for authenticated snapshots under our root-owned archive. */
static int remove_tree(int fd,const char *name,unsigned depth)
{
    struct stat st;
    if(depth>MAX_DEPTH||fstatat(fd,name,&st,AT_SYMLINK_NOFOLLOW)||st.st_dev!=volume)return -1;
    if(S_ISREG(st.st_mode)&&st.st_nlink==1)return unlinkat(fd,name,0);
    if(!S_ISDIR(st.st_mode))return -1;
    int child=dir(fd,name);if(child<0)return -1;
    char **list;size_t count;int rc=list_dir(child,&list,&count);
    if(!rc){
        for(size_t i=0;i<count&&!rc;i++)rc=remove_tree(child,list[i],depth+1);
        free_names(list,count);
    }
    close(child);return rc?rc:unlinkat(fd,name,AT_REMOVEDIR);
}
static int copy_node(int src,int dst,const char *name,unsigned depth)
{
    if(depth>MAX_DEPTH)return -1;
    struct stat st;if(fstatat(src,name,&st,AT_SYMLINK_NOFOLLOW)||st.st_dev!=volume)return -1;
    int a=-1,b=-1,rc=-1;
    if(S_ISDIR(st.st_mode)){
        a=dir(src,name);if(a<0||mkdirat(dst,name,0700))goto out;
        b=dir(dst,name);if(b<0)goto out;
        char **list;size_t count;if(list_dir(a,&list,&count))goto out;
        rc=0;for(size_t i=0;i<count&&!rc;i++)rc=copy_node(a,b,list[i],depth+1);
        free_names(list,count);if(rc)goto out;
    }else if(S_ISREG(st.st_mode)&&st.st_nlink==1){
        a=openat(src,name,BASE_FLAGS|O_NONBLOCK);
        b=openat(dst,name,O_WRONLY|O_NOFOLLOW|O_CREAT|O_EXCL|O_CLOEXEC,0600);
        if(a<0||b<0)goto out;
#ifdef CACHE_HOST_TEST
        char buf[65536];ssize_t n;while((n=read(a,buf,sizeof(buf)))>0)if(write_all(b,buf,(size_t)n))goto out;
        if(n<0)goto out;
#else
        if(fcopyfile(a,b,NULL,COPYFILE_ALL))goto out;
#endif
    }else goto out;
#ifdef CACHE_HOST_TEST
    /* Test filesystem metadata path; production uses Apple's copyfile metadata interface. */
    ssize_t len=flistxattr(a,NULL,0);
    if(len<0||len>65536)goto out;
    if(len){
        char attrs[65536];if(flistxattr(a,attrs,(size_t)len)!=len)goto out;
        for(char *p=attrs;p<attrs+len;p+=strlen(p)+1){
            ssize_t size=fgetxattr(a,p,NULL,0);if(size<0||size>65536)goto out;
            char value[65536];if(fgetxattr(a,p,value,(size_t)size)!=size||fsetxattr(b,p,value,(size_t)size,0))goto out;
        }
    }
    if(fchown(b,st.st_uid,st.st_gid)||fchmod(b,st.st_mode&07777))goto out;
    struct timespec times[]={st.st_atim,st.st_mtim};if(futimens(b,times))goto out;
#else
    if(S_ISDIR(st.st_mode)&&fcopyfile(a,b,NULL,COPYFILE_METADATA))goto out;
#endif
    rc=0;
out:
    if(a>=0)close(a);
    if(b>=0)close(b);
    return rc;
}
static int make_empty(int fd,const char *name,const struct tree *old)
{
    if(!old->present)return 0;
    if(mkdirat(fd,name,0700))return -1;
    int d=dir(fd,name);if(d<0)return -1;
    int rc=fchown(d,old->st.st_uid,old->st.st_gid)||fchmod(d,old->st.st_mode&07777);
    close(d);return rc?-1:0;
}
#include "budget.h"
static int capacity(uint64_t active,uint64_t extra)
{
    struct budget b={.active=active,.extra=extra};
#ifdef CACHE_HOST_TEST
    b.bsize=16384;b.blocks=196608;b.bfree=b.bavail=getenv("CACHE_TEST_LOW")?1:98304;
#else
    struct statfs s;
    if(fstatfs(root,&s))return fail("fstatfs ramfs");
    b.blocks=s.f_blocks;b.bfree=s.f_bfree;b.bavail=s.f_bavail;b.bsize=s.f_bsize;
#endif
    unsigned reason=check_budget(&b);
    fprintf(stderr,"K451 RAM blocks=%" PRIu64 " bfree=%" PRIu64 " bavail=%" PRIu64
        " bsize=%" PRIu64 " used=%" PRIu64 " avail=%" PRIu64 "\n",
        b.blocks,b.bfree,b.bavail,b.bsize,b.used,b.available);
    fprintf(stderr,"K451 BUDGET active=%" PRIu64 " extra=%" PRIu64 " max=%" PRIu64
        " proxy_limit=%" PRIu64 " reserve=%" PRIu64 " flags=%u\n",
        active,extra,MAX_BYTES,STORE_LIMIT,RAM_RESERVE_BYTES,reason);
    if(reason){
        budget_failure=reason;
        budget_used=b.used;
        budget_available=b.available;
        errno=(reason&INVALID_FS)?EINVAL:ENOSPC;
        return -1;
    }
    return 0;
}
static int tmp_empty(void)
{
    int tmp=dir(root,"tmp");
    if(tmp<0)return errno==ENOENT?0:-1;
    char **list;size_t count;int rc=list_dir(tmp,&list,&count);
    if(!rc){
        for(size_t i=0;i<count&&!rc;i++){
            const char *name=list[i],*prefix="hakios-metal-cache";
            size_t n=strlen(prefix);
            if(strncmp(name,prefix,n))continue;
            if(name[n]&&(name[n]!='-'||!name[n+1]||strspn(name+n+1,"0123456789")!=strlen(name+n+1)))continue;
            struct tree t;
            if(inventory(tmp,name,&t)||t.files){errno=EINVAL;rc=-1;}
        }
        free_names(list,count);
    }
    close(tmp);return rc;
}
static int cache_init(void)
{
    struct manifest previous={0},restore={0};
    for(unsigned i=0;i<2;i++){
        if(inventory(parent[i],leaves[i],&previous.trees[i]))return fail("unsafe active cache");
        fprintf(stderr,"K450 CACHE path=%s/%s present=%d files=%" PRIu64 " bytes=%" PRIu64 "\n",
                parents[i],leaves[i],previous.trees[i].present,previous.trees[i].files,previous.trees[i].bytes);
    }
    fprintf(stderr,"K439R 19 cache prev=%" PRIu64 "/%" PRIu64 " bytes=%" PRIu64 "/%" PRIu64 "\n",
            previous.trees[0].files,previous.trees[1].files,previous.trees[0].bytes,previous.trees[1].bytes);
    if(!strcmp(mode,"WARM")){
        /* Cache bytes stay untouched. Do not mislabel a future snapshot if
         * this warm boot mixes cache ABIs. The provenance file is separate. */
        archive=dir(db,SNAPROOT);
        if(archive<0)return errno==ENOENT?0:fail("warm archive identity");
        if(!safe_private_dir(archive)||read_active(previous.abi,sizeof(previous.abi)))return fail("warm archive identity");
        if(strcmp(previous.abi,CACHE_ABI)&&strcmp(previous.abi,"unknown")){
            char name[64];unsigned char nonce[16];arc4random_buf(nonce,sizeof(nonce));
            strcpy(name,"active-warm-");hex(nonce,sizeof(nonce),name+12);
            if(write_file(archive,name,"unknown")||renameat(archive,name,archive,"active"))return fail("warm ABI provenance");
        }
        return 0;
    }
    if(tmp_empty())return fail("unexpected temporary cache");
    if(mkdirat(db,SNAPROOT,0700)&&errno!=EEXIST)return fail("archive create");
    archive=dir(db,SNAPROOT);
    if(archive<0||!safe_private_dir(archive)||read_active(previous.abi,sizeof(previous.abi)))return fail("archive identity");
    char oldpin[48]={0};
    if(read_file(archive,"reference",oldpin,sizeof(oldpin))&&errno!=ENOENT)return fail("reference marker");
    if(*oldpin&&!check_id(oldpin))return fail("reference identity");
    if(*oldpin&&*pin&&strcmp(oldpin,pin))return fail("reference already pinned");
    if(!*pin)strcpy(pin,oldpin);
    if(!*pin&&*selected)strcpy(pin,selected);
    char **entries;size_t count;if(list_dir(archive,&entries,&count))return fail("list archive");
    unsigned snaps=0,nonempty=0;char oldest[48]={0};time_t oldtime=0;int old_nonempty=0,restore_fd=-1,pin_found=!*pin;
    for(size_t i=0;i<count;i++){
        if(!strcmp(entries[i],"active")||!strcmp(entries[i],"reference"))continue;
        int fd=dir(archive,entries[i]);struct manifest m={0};struct stat st;
        if(fd<0||load_manifest(fd,entries[i],&m)||fstat(fd,&st)){if(fd>=0)close(fd);free_names(entries,count);return fail("unknown or incomplete snapshot");}
        ++snaps;
        int populated=m.trees[0].files||m.trees[1].files;
        nonempty+=(unsigned)populated;
        if(!strcmp(entries[i],pin))pin_found=1;
        if(!strcmp(entries[i],selected)){restore=m;restore_fd=dup(fd);}
        if(strcmp(entries[i],pin)&&strcmp(entries[i],selected)&&(!*oldest||populated<old_nonempty||(populated==old_nonempty&&st.st_mtime<oldtime))){
            strcpy(oldest,entries[i]);oldtime=st.st_mtime;old_nonempty=populated;
        }
        close(fd);
    }
    free_names(entries,count);
    if(!pin_found||snaps>MAX_SNAPSHOTS||(snaps==MAX_SNAPSHOTS&&(!*oldest||
       (old_nonempty&&nonempty==1&&!previous.trees[0].files&&!previous.trees[1].files))))return fail("retention capacity");
    if(!strcmp(mode,"RESTORE")&&(restore_fd<0||strcmp(restore.abi,CACHE_ABI)))return fail("snapshot compatibility");
    uint64_t extra=restore_fd<0?0:restore.trees[0].bytes+restore.trees[1].bytes;
    if(capacity(previous.trees[0].bytes+previous.trees[1].bytes,extra))return fail("storage budget");
    /* Stage restoration copies before changing any active tree. */
    unsigned char nonce[16];arc4random_buf(nonce,sizeof(nonce));
    strcpy(id,"snap-");hex(nonce,sizeof(nonce),id+5);strcpy(previous.id,id);
    char pending[64],stage[64];snprintf(pending,sizeof(pending),"pending-%s",id);snprintf(stage,sizeof(stage),"restore-%s",id);
    if(mkdirat(archive,pending,0700))return fail("snapshot create");
    int snap=dir(archive,pending),copy=-1;unsigned moved=0,created=0;
    if(snap<0)goto rollback;
    if(restore_fd>=0){
        if(mkdirat(archive,stage,0700)||(copy=dir(archive,stage))<0)goto rollback;
        for(unsigned i=0;i<2;i++)if(restore.trees[i].present){
            struct tree check;
            if(copy_node(restore_fd,copy,names[i],0)||inventory(copy,names[i],&check)||!same_tree(&check,&restore.trees[i]))goto rollback;
        }
    }
    for(unsigned i=0;i<2;i++)if(previous.trees[i].present){
        if(renameat(parent[i],leaves[i],snap,names[i]))goto rollback;
        moved|=1u<<i;
#ifdef CACHE_HOST_TEST
        if(getenv("CACHE_TEST_INTERRUPT"))_exit(77);
#endif
    }
    for(unsigned i=0;i<2;i++){
        struct tree *target=copy>=0?&restore.trees[i]:&previous.trees[i];
        if(target->present){
            if(copy>=0){if(renameat(copy,names[i],parent[i],leaves[i]))goto rollback;}
            else if(make_empty(parent[i],leaves[i],target)){
                /* mkdir may have succeeded before metadata failed. */
                struct stat made;
                if(!fstatat(parent[i],leaves[i],&made,AT_SYMLINK_NOFOLLOW)&&S_ISDIR(made.st_mode))created|=1u<<i;
                goto rollback;
            }
            created|=1u<<i;
        }
        struct tree check;
        if(inventory(parent[i],leaves[i],&check)|| (copy>=0?!same_tree(&check,target):check.files!=0))goto rollback;
    }
    if(write_manifest(snap,&previous)||renameat(archive,pending,archive,id))goto rollback;
    /* From this point all old data is recoverable in the completed snapshot.
     * A metadata error leaves all snapshots in place and reports failure. */
    if(copy>=0&&unlinkat(archive,stage,AT_REMOVEDIR))return fail("restore staging");
    if(read_active(previous.abi,sizeof(previous.abi)))return fail("active marker");
    char marker_name[64];snprintf(marker_name,sizeof(marker_name),"active-%s",id);
    if(write_file(archive,marker_name,CACHE_ABI)||renameat(archive,marker_name,archive,"active"))return fail("active ABI marker");
    if(*pin&&!*oldpin&&write_file(archive,"reference",pin))return fail("pin reference");
    if(snaps==MAX_SNAPSHOTS){
        int prune=dir(archive,oldest);struct manifest m={0};
        if(prune<0||load_manifest(prune,oldest,&m))return fail("prune authentication");
        close(prune);if(remove_tree(archive,oldest,0))return fail("prune");
        fprintf(stderr,"K450 CACHE pruned=%s\n",oldest);
    }
    fprintf(stderr,"K439R 20 cache snapshot=%s restored=%s\n",id,*selected?selected:"none");
    return 0;
rollback:
    /* No graphics workload can run yet. Restore the old names where possible.
     * A partially moved tree remains in the private pending directory. */
    for(unsigned i=0;i<2;i++){
        if(created&(1u<<i)){
            if(copy>=0){if(renameat(parent[i],leaves[i],copy,names[i]))continue;}
            else if(unlinkat(parent[i],leaves[i],AT_REMOVEDIR))continue;
        }
        if(moved&(1u<<i))if(renameat(snap,names[i],parent[i],leaves[i]))fail("rollback archive retained");
    }
    if(snap>=0)close(snap);
    if(copy>=0)close(copy);
    (void)unlinkat(archive,pending,AT_REMOVEDIR);
    (void)unlinkat(archive,stage,AT_REMOVEDIR);
    return fail("transaction unfinished; any pending data preserved");
}
static int parse_mode(const char *s)
{
    if(!strcmp(s,"COLD")||!strcmp(s,"WARM")){mode=s;return 0;}
    if(!strcmp(s,"RESTORE")){mode=s;return 0;}return -1;
}
#ifndef CACHE_HOST_TEST
static int before_launchd(void)
{
    int query[]={CTL_KERN,KERN_PROC,KERN_PROC_PID,1};
    struct kinfo_proc p;size_t len=sizeof(p);
    return getppid()==1&&getuid()==0&&sysctl(query,4,&p,&len,NULL,0)==0&&len==sizeof(p)&&!strcmp(p.kp_proc.p_comm,"init");
}
#endif
int main(int argc,char **argv)
{
    setvbuf(stderr,NULL,_IONBF,0);
#ifdef CACHE_HOST_TEST
    if(argc<3)return 2;
    root=open(argv[1],BASE_FLAGS|O_DIRECTORY);--argc;++argv;
#else
    if(!before_launchd()){fprintf(stderr,"K439R 21 cache NOT_VERIFIED_COLD init_order\n");return 2;}
    root=open("/private/var",BASE_FLAGS|O_DIRECTORY);
    struct statfs fs,system;
    if(root<0||fstatfs(root,&fs)||statfs("/",&system)||strcmp(fs.f_fstypename,"ramfs")||
       strcmp(fs.f_mntonname,"/private/var")||strcmp(fs.f_mntfromname,"ramfs")||
       strcmp(system.f_fstypename,"apfs")||strcmp(system.f_mntfromname,"/dev/ufs_iosroot")||
       (fs.f_flags&MNT_RDONLY)){fprintf(stderr,"K439R 21 cache NOT_VERIFIED_COLD volume\n");return 2;}
#endif
    struct stat st;if(root<0||fstat(root,&st))return 2;volume=st.st_dev;
    if(argc<2||argc>4||parse_mode(argv[1]))return 2;
    if(!strcmp(mode,"RESTORE")){
        if(argc<3||!check_id(argv[2]))return 2;
        strcpy(selected,argv[2]);
        if(argc==4){if(!check_id(argv[3]))return 2;strcpy(pin,argv[3]);}
    }else if(argc==3&&!strcmp(mode,"COLD")){
        if(!check_id(argv[2]))return 2;
        strcpy(pin,argv[2]);
    }else if(argc!=2)return 2;
    run=dir(root,"run");db=dir(root,"db");
    if(run<0||db<0){fprintf(stderr,"K439R 21 cache NOT_VERIFIED_COLD dirs\n");return 2;}
    marker=openat(run,MARKER,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0644);
    if(marker<0){fprintf(stderr,"K450 CACHE duplicate or unsafe marker\n");return 2;}
    if(fchmod(marker,0644))return fail("marker mode");
    uint64_t start=now();
    fprintf(stderr,"K439R 18 cache build=%s mode=%s start=%" PRIu64 "\n",CACHE_BUILD,mode,start);
    for(unsigned i=0;i<2;i++)parent[i]=path_dir(root,parents[i]);
#ifndef CACHE_HOST_TEST
    vm_statistics64_data_t vm={0};
    mach_msg_type_number_t n=HOST_VM_INFO64_COUNT;
    mach_port_t host=mach_host_self();
    kern_return_t kr=host_statistics64(host,HOST_VM_INFO64,(host_info64_t)&vm,&n);
    fprintf(stderr,"K451 VM kr=%d page=%d free=%u speculative=%u inactive=%u wired=%u compressed=%u\n",
            kr,getpagesize(),vm.free_count,vm.speculative_count,vm.inactive_count,vm.wire_count,vm.compressor_page_count);
    mach_port_deallocate(mach_task_self(),host);
#endif
    int rc=parent[0]<0||parent[1]<0?-1:cache_init();
    struct tree after[2]={0};
    if(!rc && (inventory(parent[0],leaves[0],&after[0])||inventory(parent[1],leaves[1],&after[1])))rc=-1;
    uint64_t end=now();
    const char *result=rc?"NOT_VERIFIED_COLD":!strcmp(mode,"COLD")?"COLD_READY":!strcmp(mode,"WARM")?"WARM_READY":"RESTORE_READY";
    char line[120];snprintf(line,sizeof(line),"%s mode=%s start=%" PRIu64 " end=%" PRIu64 "\n",result,mode,start,end);
    if(write_all(marker,line,strlen(line))){result="NOT_VERIFIED_COLD";rc=-1;}
    if(close(marker)){result="NOT_VERIFIED_COLD";rc=-1;}
    fprintf(stderr,"K451 RECEIPT state=%s mode=%s start=%" PRIu64 " end=%" PRIu64 " rc=%d\n",result,mode,start,end,rc);
    if(budget_failure)
        fprintf(stderr,"K439R 21 cache NOT_VERIFIED_COLD end=%" PRIu64 " flags=%u used=%" PRIu64 " avail=%" PRIu64 "\n",
                end,budget_failure,budget_used,budget_available);
    else fprintf(stderr,"K439R 21 cache %s mode=%s end=%" PRIu64 " files=%" PRIu64 "/%" PRIu64 "\n",result,mode,end,after[0].files,after[1].files);
    return rc?1:0;
}
