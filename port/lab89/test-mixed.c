/* Closed-loop synthetic stress, in addition to replaying open-loop traces. */
#include <stdio.h>
#include <assert.h>
#include "control.h"
static struct control c;
static struct link_stat n[2];
static void reset(void)
{
    c=(struct control){.base={44,44,44},.samples={3,3,3},.cap={1000000,300000}};
    n[0]=(struct link_stat){.rate=200000,.valid=1,.wifi.ifindex=7};
    n[1]=(struct link_stat){.rate=80000,.has_mix=1};
}
static void tick(int dl,int ul,int up_data,int extra,int queue,int loss,int wifi)
{
    struct link_stat old[]={n[0],n[1]};
    int speed[]={dl,ul},ms[]={44+extra,44+extra,44+extra};
    for(int i=0;i<2;i++) {
        int b=speed[i]*125/2;
        n[i].bytes+=b;n[i].packets+=b/1200;
        n[i].queued_bytes=i?0:queue*n[0].rate/8;
        n[i].backlog=n[i].queued_bytes/1200;
    }
    n[0].drops+=loss;
    n[0].mobile+=(dl+loss*10)*125/2;
    n[1].mix.incoming+=ul*125/2;
    n[1].mix.payload+=up_data*125/2;
    n[1].mix.ack_bytes+=(ul-up_data)*125/2;
    n[1].mix.acks+=250;
    n[0].wifi.bytes+=wifi*125/2;n[0].wifi.packets+=wifi/22;
    n[0].wifi.drops+=wifi?60:0;n[0].wifi.backlog=wifi*3;
    int busy=traffic(&c,n,old,500);
    decide(&c,n,old,busy,ms,1);
    for(int i=0;i<2;i++) {
        n[i].rate=c.lane[i].desired;
        n[i].memory=memory_budget(&c,i,n[i].rate);
        assert(n[i].rate>=floor_rate[i] && n[i].rate<=c.cap[i]);
    }
}
int main(void)
{
    reset();
    for(int i=0;i<240;i++) {
        int u=smaller(n[1].rate,52000);
        tick(n[0].rate,u,u-2000,i%3==0?64:105,33,800,0);
    }
    printf("120s loaded target %d/%d\n",n[0].rate,n[1].rate);
    assert(n[0].rate>=120000 && n[1].rate>=35000 && n[1].rate<80000);
    int prev=n[0].rate;
    for(int i=0;i<12;i++) tick(n[0].rate,2500,0,6,0,0,0);
    assert(n[0].rate>prev && !c.mix_count);
    for(int rtt=90;rtt<=270;rtt+=45) {
        reset();
        for(int i=0;i<600;i++) {
            int u=smaller(n[1].rate,75000);
            tick(n[0].rate,u,u-2000,rtt,33,800,0);
        }
        printf("300s +%d ms target %d/%d\n",rtt,n[0].rate,n[1].rate);
        assert(n[0].rate>=80000 && n[1].rate>=30000);
        if(rtt>=150) assert(n[0].rate<180000 && n[1].rate<75000);
    }
    reset();
    for(int i=0;i<12;i++) tick(n[0].rate,48000,45000,330,30,200,0);
    assert(n[0].rate<170000 && n[1].rate<80000);
    reset();
    for(int i=0;i<12;i++) tick(n[0].rate,50000,48000,110,35,400,0);
    assert(n[0].rate<200000 && n[0].rate>100000);
    reset();
    for(int i=0;i<10;i++) tick(145000,3500,0,5,0,0,105000);
    assert(n[0].rate<160000 && n[1].rate==80000);
    puts("PASS mixed load, recovery, persistent and urgent delay, Wi-Fi queue");
}
