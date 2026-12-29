/* Recorded Lab81 RNDIS input. No packet injection or throughput prediction.
 * Feed measured delay, arrivals, backlog and drops to the actual control loop.
 * First four samples are idle. Wi-Fi was unused. Preserve measured queue
 * delay when trying a different ceiling. Timestamps are monotonic ms. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifdef LAB83
#include "../lab83/control.h"
#elif defined(LAB82)
#include "../lab82/control.h"
#elif defined(LAB81)
#include "../lab81/control.h"
#else
#include "control.h"
#endif

static uint64_t added(int rate,int dt)
{
    assert(rate>=0 && rate<=10000000);
    return ((uint64_t)rate*dt+7)/8;
}
int main(int argc,char **argv)
{
    assert(argc==3);
    int smart=!strncmp(argv[1],"smart",5),wifi=smart || !strncmp(argv[1],"wifi-",5);
    int ul_diff=0,burst_seen=0;
    int hot=!strcmp(argv[1],"hot"),cold=!strcmp(argv[2],"seed");
    int x[46],last=0,row=0,diff=0,cuts=0,first65=0;
    struct control c={.samples={3,3,3}};
    struct link_stat n[2]={{.valid=1},{.has_mix=1}};
    while(scanf("%d",&x[0])==1) {
        for(int j=1;j<46;j++) assert(scanf("%d",&x[j])==1);
        int dt=x[0]-last;last=x[0];
        struct link_stat old[]={n[0],n[1]};
        for(int i=0;i<2;i++) {
            c.cap[i]=x[1+i];
            n[i].backlog=x[21+i];
            n[i].drops=x[26+i];
            if(!row) {
                n[i].rate=cold ? start_rate(i,c.cap[i]) : x[4+i];
                c.lane[i].speed=x[6+i];
            }
        }
        if(!row++) continue;
        assert(dt>=500 && dt<545 && (wifi || x[13]>=2) && (smart || !x[39]));
        for(int i=0;i<2;i++) {
            n[i].bytes+=added(x[6+i],dt);
            n[i].queued_bytes=added(x[i?41:44],n[i].rate);
        }
        if(wifi && x[36]>=0) {
            n[0].wifi.ifindex=old[0].wifi.ifindex=8;
            n[0].wifi.bytes+=added(x[36],dt);
            n[0].wifi.qlen=x[38];
            /* Lab83 exports qlen but not qdisc bytes or TX packets.
             * Approximate packet count for the overflow threshold. The
             * two consecutive overflow samples both have qlen zero. */
            if(smart) n[0].wifi.packets+=added(x[36],dt)/1400;
            n[0].wifi.over+=x[37];
        }
        n[0].mobile+=added(x[25],dt);
        n[1].mix.incoming+=added(x[30],dt);
        n[1].mix.payload+=added(x[31],dt);
        n[1].mix.ack_bytes+=added(x[32],dt);
        n[1].mix.acks+=x[33];
        n[1].mix.memdrops+=x[34];
        n[1].mix.wire_drops+=x[42];
        int busy=traffic(&c,n,old,dt);
        for(int i=0;i<2;i++) c.lane[i].avg_size=x[23+i];
        int ms[]={x[10],x[10],x[10]};
        for(int i=0;i<3;i++) c.base[i]=x[11];
        decide(&c,n,old,busy,ms,1);
        if(row>4) {
            cuts+=c.lane[UP].desired<n[UP].rate;
            if(!first65 && c.lane[UP].desired>=65000) first65=row-4;
        }
        for(int i=0;i<2;i++) {
            n[i].rate=c.lane[i].desired;
            n[i].memory=memory_budget(&c,i,n[i].rate);
            diff+=n[i].rate!=x[4+i];
            if(i==UP) ul_diff+=n[i].rate!=x[4+i];
            if(smart && !i && x[0]==374624) {
                printf("burst DL %d recorded %d busy=%d\n",n[i].rate,x[4],c.wifi_busy);
                assert(c.wifi_busy==2 && x[38]==0);
#ifdef LAB83
                assert(n[i].rate==188160);
#else
                assert(n[i].rate==224000);
#endif
                burst_seen++;
            }
            assert(n[i].rate>=floor_rate[i] && n[i].rate<=c.cap[i]);
        }
    }
    printf("trace %s %s rows=%d ending_limits=%d/%d ul_cuts=%d first65_tick=%d changes=%d\n",
           argv[1],argv[2],row-4,n[0].rate,n[1].rate,cuts,first65,diff);
    fflush(stdout);
    if(smart) {
        printf("UL difference %d\n",ul_diff);
        fflush(stdout);
        assert(row==42 && burst_seen==(!strcmp(argv[1],"smart2")) && !ul_diff);
        return 0;
    }
    if(wifi) {
        assert(row==(!strcmp(argv[1],"wifi-1")?35:34));
#ifdef LAB82
        assert(!diff);
#else
        assert(!cuts && n[UP].rate>=80000);
#endif
        return 0;
    }
    assert(row==(hot ? 16 : 22));
#ifdef LAB81
    if(!strcmp(argv[1],"b") || hot) assert(diff==0);
    if(hot)assert(cuts==1 && n[UP].rate==40000);
#else
    assert(!cuts && (!hot || n[UP].rate>=80000));
    if(!hot && !cold)assert(first65 && first65<=(!strcmp(argv[1],"a")?10:14));
    if(cold)assert(n[UP].rate>=80000);
#endif
    return 0;
}
