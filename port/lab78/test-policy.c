#include <stdio.h>
#include <assert.h>
#include "control.h"

static struct control c;
static struct link_stat n[2];
static void reset(int d,int u)
{
    c=(struct control){.base={40,40,40},.samples={3,3,3},.cap={1000000,300000}};
    n[0]=(struct link_stat){.rate=d,.valid=1};
    n[1]=(struct link_stat){.rate=u};
}
static void tick(int dl,int ul,int in,int dq,int uq,int extra)
{
    struct link_stat old[2]={n[0],n[1]};
    int speed[]={dl,ul}, delay=extra<0 ? 0 : extra+40;
    int ms[]={delay,delay,delay};
    for(int i=0;i<2;i++) {
        int b=speed[i]*125/2;
        n[i].bytes+=b;
        if(b) n[i].packets+=larger(1,b/(speed[i]*12<speed[1-i]?82:1320));
        n[i].backlog=i?uq:dq;
    }
    n[0].valid=in>=0;
    if(in>0)n[0].mobile+=in*125/2;
    int busy=traffic(&c,n,old,500);
    decide(&c,n,old,busy,ms,1);
    for(int i=0;i<2;i++){
        n[i].rate=c.lane[i].desired;
        assert(n[i].rate>=smaller(c.cap[i],floor_rate[i]) && n[i].rate<=c.cap[i]);
    }
}
int main(void)
{
    setbuf(stdout,NULL);
    assert(start_rate(DOWN,1000000)==170000 && start_rate(UP,300000)==20000);
    assert(start_rate(UP,11000)==11000 && start_rate(DOWN,53000)==53000);
    assert(window_bytes(DOWN,170000)==1190000 && window_bytes(UP,18000)==126000);
    /* 16:34:52 Lab77: 3484 packets queued. Use the observed 1s instant
     * and its previous sample as a fixed decision, not a speed forecast. */
    reset(147149,18252);
    c.lane[0].speed=93906;c.lane[0].high=4;
    tick(77938,2308,153900,3484,0,69);
    printf("PASS 147149 -> %d guard=%d action=%d\n",n[0].rate,c.lane[0].guard,c.lane[0].action);
    assert(n[0].rate==147149 && n[1].rate==18252 && c.lane[0].action==QUEUE_GUARD);
    reset(147149,18252);
    c.lane[0].speed=93906;c.lane[0].high=4;
    tick(77938,2308,-1,3484,0,69);
    assert(n[0].rate>=144000 && c.lane[0].action!=ALIGN && c.cell_rx<0);
    reset(84106,4900);
    tick(72562,1584,84100,885,7,32);
    tick(77400,1829,84100,715,4,30);
    assert(n[1].rate==4900 && n[0].rate==82423);
    puts("PASS no wrong-direction ACK cut");
    reset(153487,100000);
    tick(167274,1859,227000,4408,0,463);
    int before=n[0].rate;
    tick(86982,17345,129100,2165,0,371);
    assert(n[0].rate==before && c.lane[0].action==SWITCH);
    tick(30787,17068,34900,0,0,333);
    assert(n[0].rate==before && n[1].rate<100000);
    puts("PASS switch DL -> UL protects previous direction");
    reset(95784,13689);
    for(int j=0;j<16;j++) tick(6400,320,6500,0,0,5);
    assert(n[0].rate>=160000 && n[1].rate>=18000);
    printf("PASS light interactive traffic recovery: %d/%d\n",n[0].rate,n[1].rate);
    reset(95784,13689);
    for(int j=0;j<20;j++) tick(12300,380,12600,0,0,5);
    assert(n[0].rate==170000 && n[1].rate==20000);
    reset(40000,4500);
    for(int j=0;j<50;j++) tick(n[0].rate,300,n[0].rate,20,0,-1);
    assert(n[0].rate==170000 && n[1].rate==4500);
    puts("PASS active desktop and filtered probes");
    reset(170000,18000);
    tick(165000,17000,165000,4,4,200);
    assert(n[0].rate==170000 && n[1].rate==18000);
    for(int j=0;j<10;j++) tick(145000,500,160000,300,0,280);
    assert(n[0].rate<130000 && n[1].rate==18000);
    puts("PASS single spike ignored, sustained latency protected");
    reset(170000,18000);
    for(int j=0;j<20;j++) tick(164000,400,164000,3,0,-1);
    assert(n[0].rate==170000 && n[1].rate==18000);
    for(int j=0;j<8;j++) tick(n[0].rate,1600,n[0].rate,40,0,4);
    assert(n[0].rate>300000);
    printf("PASS missing probes and ramp to %d\n",n[0].rate);
    c.cap[0]=47000;c.cap[1]=900;
    tick(42000,400,42000,0,0,10);
    assert(n[0].rate==47000 && n[1].rate==900);
    /* Regressing RX counters must not wrap into a fictitious Gbit/s. */
    struct link_stat prev[]={n[0],n[1]};
    n[0].mobile=0;
    traffic(&c,n,prev,500);
    assert(c.cell_rx==-1);
    puts("PASS AMBR clamp and reset");
    srand(78);
    for(int j=0;j<50000;j++) {
        if(j%100==0) {reset(170000,18000);c.cap[0]=1+rand()%10000000;c.cap[1]=1+rand()%10000000;}
        tick(rand()%1800000,rand()%300000,rand()%2000000,rand()%4096,rand()%70,rand()%250-10);
    }
    puts("PASS 50000 rate-bound checks");
}
