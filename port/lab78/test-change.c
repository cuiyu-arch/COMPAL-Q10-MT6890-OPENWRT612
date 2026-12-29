/* ARM guest only: perform real rate changes and verify byte counters survive. */
#define _GNU_SOURCE
#include <assert.h>
#include <stdlib.h>
#include <fcntl.h>
#include <sched.h>
#include <arpa/inet.h>
#include <time.h>
#include <stdio.h>
#include "cake.h"
/* Traffic stays inside the no-NIC QEMU guest. Bind the receiver so it
 * cannot return ICMP port unreachable on the simulated cellular path. */
static void load(void)
{
    struct sockaddr_in a={.sin_family=AF_INET,.sin_port=htons(29007)};
    assert(inet_pton(AF_INET,"192.0.2.2",&a.sin_addr)==1);
    int tx=socket(AF_INET,SOCK_DGRAM,0);
    assert(!setns(open("/var/run/netns/lan",O_RDONLY),CLONE_NEWNET));
    int sink=socket(AF_INET,SOCK_DGRAM,0);
    assert(!bind(sink,(void*)&a,sizeof(a)));
    char buf[1200]={0};
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    long end=t.tv_sec+12;
    while(t.tv_sec<end) {
        for(int n=0;n<24;n++) sendto(tx,buf,sizeof(buf),0,(void*)&a,sizeof(a));
        usleep(12000);
        clock_gettime(CLOCK_MONOTONIC,&t);
    }
}
int main(int argc,char **argv)
{
    if(argc==2 && !strcmp(argv[1],"load")) { load();return 0; }
    if(argc==2 && !strcmp(argv[1],"delay")) {
        assert(!setns(open("/var/run/netns/wan",O_RDONLY),CLONE_NEWNET));
        execl("/usr/libexec/q10-tc","tc","qdisc","add","dev","server","root",
              "cake","bandwidth","4kbit","besteffort",NULL);
        return 1;
    }
    struct link_stat a[2]={0}, b[2]={0};
    index_of[UP]=if_nametoindex("ccmni2");
    index_of[DOWN]=if_nametoindex("br-lan");
    assert(!open_netlink() && snapshot(a));
    struct control c={.cap={a[0].rate,a[1].rate}};
    int base[]={15,21,34}, loaded[]={131,150,125};
    for(int i=0;i<3;i++) latency(&c,base,1);
    assert(c.votes==3);
    for(int i=0;i<2;i++) {
        b[i].bytes=a[i].bytes+(uint64_t)a[i].rate*125;
        c.lane[i].since=3;
    }
    assert(traffic(&c,b,a,1000));
    decide(&c,a,a,1,loaded,1);
    assert(traffic(&c,b,a,1000));
    decide(&c,a,a,1,loaded,1);
    for(int i=0;i<2;i++) assert(change_rate(i,c.lane[i].desired));
    assert(snapshot(b));
    for(int i=0;i<2;i++) {
        assert(b[i].rate==a[i].rate*94/100 && b[i].bytes>=a[i].bytes);
        printf("PASS root %x %d -> %d kbit counters %llu -> %llu\n",handles[i],
               a[i].rate,b[i].rate,(unsigned long long)a[i].bytes,(unsigned long long)b[i].bytes);
    }
    assert(change_rate(DOWN,4000) && change_rate(UP,20000));
    return 0;
}
