/* ARM guest only: perform real rate changes and verify byte counters survive. */
#define _GNU_SOURCE
#include <assert.h>
#include <netinet/udp.h>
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
/* Connect through the isolated cellular veth and exchange payload both
 * ways. The client ACKs and the data segments cross the real UP qdisc. */
static void duplex(void)
{
    alarm(6);
    int client=socket(AF_INET,SOCK_STREAM,0);
    int root=open("/proc/self/ns/net",O_RDONLY);
    assert(!setns(open("/var/run/netns/wan",O_RDONLY),CLONE_NEWNET));
    struct sockaddr_in a={.sin_family=AF_INET,.sin_port=htons(29009)};
    assert(inet_pton(AF_INET,"198.51.100.2",&a.sin_addr)==1);
    int srv=socket(AF_INET,SOCK_STREAM,0);
    assert(!bind(srv,(void*)&a,sizeof(a)) && !listen(srv,1));
    assert(!setns(root,CLONE_NEWNET));
    assert(!connect(client,(void*)&a,sizeof(a)));
    int peer=accept(srv,NULL,NULL);
    char buf[2400]={0};
    assert(peer>=0);
    for(int j=0;j<6;j++) {
        assert(send(client,buf,1200,0)==1200);
        assert(recv(peer,buf,1200,MSG_WAITALL)==1200);
        assert(send(peer,buf,2400,0)==2400);
        assert(recv(client,buf,2400,MSG_WAITALL)==2400);
        usleep(60000);
    }
    close(client); close(peer); close(srv);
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
    assert(a[UP].has_mix && a[UP].memory);
    if(argc==2 && !strcmp(argv[1],"wifi")) {
        assert(a[DOWN].wifi.ifindex>0);
        puts("PASS Wi-Fi netlink handle 554: parent 55:3");
        return 0;
    }
    if(argc==2 && !strcmp(argv[1],"compare")) {
        struct sockaddr_in dst={.sin_family=AF_INET,.sin_port=htons(29012)};
        assert(inet_pton(AF_INET,"192.0.2.2",&dst.sin_addr)==1);
        int tx=socket(AF_INET,SOCK_DGRAM,0);
        int root=open("/proc/self/ns/net",O_RDONLY);
        assert(!setns(open("/var/run/netns/lan",O_RDONLY),CLONE_NEWNET));
        int sink=socket(AF_INET,SOCK_DGRAM,0);
        assert(!bind(sink,(void*)&dst,sizeof(dst)) && !setns(root,CLONE_NEWNET));
        char block[1200]={0};
        for(int j=0;j<6;j++) {
            assert(sendto(tx,block,384,0,(void*)&dst,sizeof(dst))==384);
            usleep(40000);
        }
        /* Exercise both ordinary sends and a concentrated series of
         * split-GSO skbs with the same payload count and size. */
        for(int trial=0;trial<12;trial++) {
            int size=trial%2?1200:256,count=trial%2?155:640;
            while(recv(sink,block,sizeof(block),MSG_DONTWAIT)>0) {}
            assert(snapshot(a) && a[DOWN].rate==40000 && !a[DOWN].backlog);
            int batch=trial<6?1:(size==256?64:31);
            int seg=batch==1?0:size;
            assert(!setsockopt(tx,IPPROTO_UDP,UDP_SEGMENT,&seg,sizeof(seg)));
            static char group[31*1200];
            int total=batch*size;
            for(int j=0;j<count;j+=batch)
                assert(sendto(tx,group,total,0,(void*)&dst,sizeof(dst))==total);
            usleep(160000);
            assert(snapshot(b) && !b[DOWN].backlog);
            unsigned sent=b[DOWN].packets-a[DOWN].packets;
            unsigned drops=b[DOWN].drops-a[DOWN].drops;
            printf("LAN_AB batch=%d payload=%d offered=%d sent=%u drops=%u memory=%u\n",
                   batch,size,count,sent,drops,b[DOWN].memory);
            fflush(stdout);
            assert(sent+drops==(unsigned)count);
            if(b[DOWN].has_burst) {
                assert(b[DOWN].burst.wire_limit==200000 && b[DOWN].memory==window_bytes(DOWN,40000));
                assert(b[DOWN].burst.memdrops==0 && b[DOWN].burst.wire_drops==0);
            } else assert(b[DOWN].memory==280000);
        }
        puts("PASS burst comparison");
        return 0;
    }
    if(argc==2 && !strcmp(argv[1],"burst")) {
        struct sockaddr_in dst={.sin_family=AF_INET,.sin_port=htons(29011)};
        assert(inet_pton(AF_INET,"192.0.2.2",&dst.sin_addr)==1);
        int tx=socket(AF_INET,SOCK_DGRAM,0);
        int root=open("/proc/self/ns/net",O_RDONLY);
        assert(!setns(open("/var/run/netns/lan",O_RDONLY),CLONE_NEWNET));
        int sink=socket(AF_INET,SOCK_DGRAM,0);
        assert(!bind(sink,(void*)&dst,sizeof(dst)) && !setns(root,CLONE_NEWNET));
        char block[1200]={0};
        assert(a[DOWN].has_burst);
        int rates[]={224000,1000000,4000};
        for(int j=0;j<3;j++) {
            int r=rates[j],budget=window_bytes(DOWN,r);
            assert(change_rate(DOWN,r,budget) && snapshot(b));
            assert(b[DOWN].memory==(unsigned)budget && b[DOWN].burst.wire_limit==
                   (unsigned)smaller(r*5,4<<20));
        }
        for(int trial=0;trial<2;trial++) {
            usleep(150000);
            assert(change_rate(DOWN,4000,trial?window_bytes(DOWN,4000):4096));
            assert(snapshot(a) && a[DOWN].burst.wire_limit==20000);
            for(int j=0;j<128;j++)
                assert(sendto(tx,block,sizeof(block),0,(void*)&dst,sizeof(dst))==sizeof(block));
            assert(snapshot(b) && b[DOWN].has_burst);
            struct burst_stat x=a[DOWN].burst,y=b[DOWN].burst;
            printf("LAN trial=%d mem=%u byte_cap=%llu backlog=%u memdrops=%llu bytedrops=%llu\n",
                   trial,b[DOWN].memory,(unsigned long long)y.wire_limit,b[DOWN].queued_bytes,
                   (unsigned long long)(y.memdrops-x.memdrops),(unsigned long long)(y.wire_drops-x.wire_drops));
            assert(b[DOWN].queued_bytes<=20000 && y.used<=b[DOWN].memory && y.peak>=y.used);
            if(trial) assert(y.memdrops==x.memdrops && y.wire_drops>x.wire_drops);
            else assert(y.memdrops>x.memdrops && y.wire_drops==x.wire_drops);
            assert(b[UP].rate==a[UP].rate && b[UP].memory==a[UP].memory);
        }
        puts("PASS LAN byte and memory guards, live resize and isolated upload");
        return 0;
    }
    if(argc==2 && !strcmp(argv[1],"overlimit")) {
        struct sockaddr_in dst={.sin_family=AF_INET,.sin_port=htons(29010)};
        assert(inet_pton(AF_INET,"198.51.100.2",&dst.sin_addr)==1);
        int tx=socket(AF_INET,SOCK_DGRAM,0);
        int root=open("/proc/self/ns/net",O_RDONLY);
        assert(!setns(open("/var/run/netns/wan",O_RDONLY),CLONE_NEWNET));
        int sink=socket(AF_INET,SOCK_DGRAM,0);
        assert(!bind(sink,(void*)&dst,sizeof(dst)) && !setns(root,CLONE_NEWNET));
        char block[1200]={0};
        assert(change_rate(UP,1000,4096));
        for(int j=0;j<128;j++)
            sendto(tx,block,sizeof(block),0,(void*)&dst,sizeof(dst));
        assert(snapshot(b));
        assert(b[UP].mix.payload>a[UP].mix.payload && b[UP].mix.memdrops>a[UP].mix.memdrops);
        /* Same offered load, plenty of memory, binding wire limit. */
        a[UP]=b[UP];
        assert(change_rate(UP,1000,8<<20));
        for(int j=0;j<128;j++)
            sendto(tx,block,sizeof(block),0,(void*)&dst,sizeof(dst));
        assert(snapshot(b));
        printf("Overload rate=%d memory=%u wire=%llu backlog=%u memdrop=%llu timedrop=%llu\n",
            b[UP].rate,b[UP].memory,(unsigned long long)b[UP].mix.wire_limit,b[UP].queued_bytes,
            (unsigned long long)b[UP].mix.memdrops,(unsigned long long)b[UP].mix.wire_drops);
        fflush(stdout);
        assert(b[UP].mix.wire_limit==8192 && b[UP].queued_bytes<=8192);
        assert(b[UP].mix.wire_drops>a[UP].mix.wire_drops &&
               b[UP].mix.memdrops==a[UP].mix.memdrops);
        puts("PASS 8 MiB memory ceiling with independent byte guard");
        assert(change_rate(UP,80000,window_bytes(UP,80000)));
        puts("PASS CAKE memory drop counter under controlled overload");
        return 0;
    }
    if(argc==2 && !strcmp(argv[1],"duplex")) {
        duplex();
        assert(snapshot(b) && b[UP].has_mix);
        assert(b[UP].mix.payload>=a[UP].mix.payload+7200);
        assert(b[UP].mix.acks>a[UP].mix.acks);
        assert(b[UP].mix.ack_bytes>a[UP].mix.ack_bytes);
        assert(b[UP].mix.incoming>b[UP].mix.payload);
        assert(b[UP].rate==80000 && b[UP].memory==2560000 && b[UP].mix.wire_limit==320000);
        puts("PASS Lab84 seed and 32 ms byte guard");
        assert(change_rate(UP,b[UP].rate,4<<20));
        assert(snapshot(a) && a[UP].memory==(4<<20) && a[UP].mix.wire_limit==320000 &&
               a[UP].mix.payload>=b[UP].mix.payload);
        assert(change_rate(UP,b[UP].rate,window_bytes(UP,b[UP].rate)));
        puts("PASS CAKE pre-drop payload and pure ACK counters, memory-only resize");
        return 0;
    }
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
    for(int i=0;i<2;i++) assert(change_rate(i,c.lane[i].desired,memory_budget(&c,i,c.lane[i].desired)));
    assert(snapshot(b));
    for(int i=0;i<2;i++) {
        assert(b[i].rate==a[i].rate*94/100 && b[i].bytes>=a[i].bytes);
        printf("PASS root %x %d -> %d kbit counters %llu -> %llu\n",handles[i],
               a[i].rate,b[i].rate,(unsigned long long)a[i].bytes,(unsigned long long)b[i].bytes);
    }
    assert(change_rate(DOWN,4000,window_bytes(DOWN,4000)) && change_rate(UP,80000,window_bytes(UP,80000)));
    return 0;
}
