#define _GNU_SOURCE
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
static const char *getprogname(void) {return "backboardd";}
static int state;
static int mock_open(const char *p,int flags)
{
    assert(!strcmp(p,"/private/var/run/lapis-cache-init") && flags&O_NOFOLLOW);
    if(!state){errno=EACCES;return -1;}
    return 99;
}
static ssize_t mock_read(int fd,void *b,size_t n)
{
    assert(fd==99 && n>=64);
    if(state==1){errno=EIO;return -1;}
    if(state==2)return 0;
    strcpy(b,"COLD_READY mode=COLD start=10 end=20\n");
    return strlen(b);
}
static int mock_close(int fd){assert(fd==99);errno=EBADF;return 0;}
#define PUBLIC
#define open mock_open
#define read mock_read
#define close mock_close
#include "../shader-cache/witness.h"
int main(void)
{
    char line[120];
    for(state=0;state<4;state++){
        k450_cache_marker(line,sizeof(line));
        assert(strstr(line,((const char*[]){"open errno=13","read errno=5","empty errno=0","COLD_READY"})[state]));
    }
    k450_graphics_start();
    k450_air_event(false);
}
