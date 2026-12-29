/* Three independent ICMP echo targets. No DNS lookups or user payload.
 * Bind strictly to the cellular data interface. Unreachable families never
 * spill onto a VPN or another WAN. Idle sampling is deliberately sparse. */
#pragma once
#include <arpa/inet.h>
#include <netinet/ip_icmp.h>
#include <netinet/icmp6.h>
#include <time.h>
#include <poll.h>
#include <errno.h>
#include <sys/random.h>

static const char *hosts[2][PEERS]={
    {"223.5.5.5","119.29.29.29","180.76.76.76"},
    {"2400:3200::1","2402:4e00::","2400:da00::6666"}
};
static int64_t millis(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC,&ts);
    return (int64_t)ts.tv_sec*1000+ts.tv_nsec/1000000;
}
struct echo {
    uint8_t type,code;
    uint16_t check,id,seq;
    uint64_t nonce;
};
struct target {
    int fd;
    uint16_t seq;
    int64_t sent[4];
};
struct probes {
    struct target peer[PEERS];
    uint64_t nonce;
    int v6,miss;
};
static void configure(struct probes *p,const char *wan,int v6)
{
    if(p->nonce) for(int i=0;i<PEERS;i++) if(p->peer[i].fd>=0) close(p->peer[i].fd);
    memset(p,0,sizeof(*p));
    p->v6=v6;
    if(getrandom(&p->nonce,sizeof(p->nonce),GRND_NONBLOCK)!=sizeof(p->nonce) || !p->nonce)
        p->nonce=((uint64_t)millis()<<16)|(unsigned)getpid();
    for(int i=0;i<PEERS;i++) {
        int family=v6?AF_INET6:AF_INET;
        struct sockaddr_storage addr={.ss_family=family};
        struct sockaddr_in *a4=(void*)&addr;
        struct sockaddr_in6 *a6=(void*)&addr;
        p->peer[i].fd=-1;
        int fd=socket(family,SOCK_RAW|SOCK_CLOEXEC|SOCK_NONBLOCK,
                      v6?(int)IPPROTO_ICMPV6:(int)IPPROTO_ICMP);
        if(fd<0) continue;
        if(setsockopt(fd,SOL_SOCKET,SO_BINDTODEVICE,wan,strlen(wan)+1) ||
           inet_pton(family,hosts[v6][i],v6?(void*)&a6->sin6_addr:(void*)&a4->sin_addr)!=1 ||
           connect(fd,(void*)&addr,v6?sizeof(*a6):sizeof(*a4))) {
            close(fd);
            continue;
        }
        p->peer[i].fd=fd;
    }
}
static void query(struct probes *p,int64_t start)
{
    for(int i=0;i<PEERS;i++) {
        struct target *t=&p->peer[i];
        if(t->fd<0) continue;
        struct echo e={.type=p->v6?ICMP6_ECHO_REQUEST:ICMP_ECHO,.id=htons(getpid()),
                      .seq=htons(++t->seq),.nonce=p->nonce};
        /* Linux computes the ICMPv6 pseudo-header checksum on raw sockets. */
        if(!p->v6) {
            unsigned sum=0;
            for(unsigned j=0;j<sizeof(e);j+=2) {
                uint16_t word;
                memcpy(&word,(char*)&e+j,2);
                sum+=word;
            }
            while(sum>>16) sum=(sum&65535)+(sum>>16);
            e.check=(uint16_t)~sum;
        }
        t->sent[t->seq%4]=send(t->fd,&e,sizeof(e),0)==sizeof(e) ? start : 0;
    }
}
static void collect(struct probes *p,int64_t until,int ms[])
{
    struct pollfd f[PEERS];
    for(int i=0;i<PEERS;i++) f[i]=(struct pollfd){p->peer[i].fd,POLLIN,0};
    for(;;) {
        int remaining=(int)(until-millis());
        if(remaining<=0 || poll(f,PEERS,remaining)<=0) return;
        for(int i=0;i<PEERS;i++) {
            struct target *t=&p->peer[i];
            if(f[i].revents & (POLLHUP|POLLNVAL)) { f[i].fd=-1; continue; }
            if(!(f[i].revents & (POLLIN|POLLERR))) continue;
            unsigned char data[128];
            int n=recv(t->fd,data,sizeof(data),0);
            if(n<0) { f[i].fd=-1; continue; }
            int off=p->v6 ? 0 : n>=20 ? (data[0]&15)*4 : 128;
            if(n!=off+(int)sizeof(struct echo)) continue;
            struct echo e;
            memcpy(&e,data+off,sizeof(e));
            unsigned seq=ntohs(e.seq);
            if(e.type!=(p->v6?ICMP6_ECHO_REPLY:ICMP_ECHOREPLY) || e.code ||
               e.id!=htons(getpid()) || e.nonce!=p->nonce ||
               (uint16_t)(t->seq-seq)>3 || !t->sent[seq%4]) continue;
            int rtt=(int)(millis()-t->sent[seq%4]);
            t->sent[seq%4]=0;
            if(rtt<=3000) ms[i]=larger(1,rtt);
        }
    }
}
