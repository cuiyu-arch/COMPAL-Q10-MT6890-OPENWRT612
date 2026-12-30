/* Deterministic timing regression. No real sockets or external traffic. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <time.h>
#include "control.h"
static int64_t now;
static int fake_clock(clockid_t id, struct timespec *ts)
{
    assert(id==CLOCK_MONOTONIC);
    *ts=(struct timespec){.tv_sec=now/1000,.tv_nsec=(now%1000)*1000000};
    return 0;
}
static ssize_t fake_send(int fd,const void *buf,size_t n,int flags)
{
    assert(buf && !flags);
    now+=3;
    return fd==5 ? -1 : (ssize_t)n;
}
#define clock_gettime fake_clock
#define send fake_send
#include "probe.h"
int main(void)
{
    struct probes p={.nonce=7};
    for(int i=0;i<PEERS;i++) p.peer[i].fd=i+3;
    for(int i=0;i<100;i++) {
        int64_t tick=1000+i*500;
        now=tick+45; /* simulated work between sampling and issuing echoes */
#ifdef OLD_CLOCK
        query(&p,tick);
        assert(p.peer[0].sent[(i+1)%8]==tick);
        assert(p.peer[1].sent[(i+1)%8]==tick);
#else
        query(&p);
        assert(p.peer[0].sent[(i+1)%8]==tick+45);
        assert(p.peer[1].sent[(i+1)%8]==tick+48);
#endif
        assert(!p.peer[2].sent[(i+1)%8]);
    }
    puts("PASS 100 cycles including timestamp ring reuse and failed sends");
}
