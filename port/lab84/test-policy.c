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
static int enabled,payload,acks,service,overflow,memdrops,aqm;
static void mix(int data,int ack,int wifi,int over,int drops)
{
    payload=data;acks=ack;service=wifi;overflow=over;memdrops=drops;
    n[UP].has_mix=enabled=1;
    n[DOWN].wifi.ifindex=8;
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
    if(enabled) {
        struct mix_stat *m=&n[UP].mix;
        struct wifi_stat *w=&n[DOWN].wifi;
        m->incoming+=(payload+acks)*125/2;
        m->payload+=payload*125/2;
        m->ack_bytes+=acks*125/2;
        m->acks+=acks;
        m->memdrops+=memdrops;
        n[UP].drops+=memdrops+aqm;
        w->bytes+=service*125/2;
        w->packets+=service*125/2/1400;
        w->over+=overflow;
        if(ul) n[UP].packets=old[UP].packets+ul*125/2/77;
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
    assert(start_rate(DOWN,1000000)==200000 && start_rate(UP,300000)==80000);
    assert(start_rate(UP,11000)==11000 && start_rate(DOWN,53000)==53000);
    assert(window_bytes(DOWN,170000)==4080000 && window_bytes(UP,18000)==(2<<20));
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
    for(int j=0;j<30;j++) tick(12300,380,12600,0,0,5);
    assert(n[0].rate==200000 && n[1].rate==80000);
    reset(40000,4500);
    for(int j=0;j<50;j++) tick(n[0].rate,300,n[0].rate,20,0,-1);
    assert(n[0].rate==200000 && n[1].rate==4500);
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
    /* Lab78 17:01:57: 77 byte departures hide upload demand.
     * Lab78 had no arrival counters. These are explicit test inputs. */
    reset(148718,20000);
    mix(4600,4000,139000,0,600);
    tick(144000,4900,156000,1,0,26);
    assert(c.lane[UP].score>0 && c.duplex && n[1].rate==20000);
    assert(memory_budget(&c,UP,20000)==(4<<20));
    assert(memory_budget(&c,DOWN,148718)==window_bytes(DOWN,148718));
    mix(14500,4000,139000,0,600);
    int probed=0;
    for(int j=0;j<2;j++) {
        tick(144000,7900,156000,0,0,5);
        if(c.lane[UP].action==MIX_PROBE) probed++;
    }
    assert(n[1].rate>20000 && probed==1);
    n[UP].queued_bytes=100000;
    for(int j=0;j<2;j++) tick(144000,7900,156000,0,20,25);
    assert(!c.headroom && c.delay>=25);
    puts("PASS wire backlog revokes ACK allowance");
    printf("PASS ACK-rich upload recognized; demand probe %d\n",n[1].rate);
    assert(window_bytes(DOWN,4000)==(2<<20) && window_bytes(DOWN,10000000)==(12<<20));
    reset(224000,140504);
    mix(33846,2366,103544,505,0);
    tick(114978,37372,116228,43,0,17);
    mix(20692,798,33096,53,0);
    tick(34614,22051,32533,0,5,8);
    assert(c.wifi_busy==2 && c.wifi_fading && n[DOWN].rate==224000);
    tick(34614,22051,32533,0,5,8);
    assert(n[DOWN].rate<224000 && c.lane[DOWN].action==WIFI_EASE);
    reset(224000,140504);
    mix(20692,798,33096,0,0);
    n[0].wifi.backlog=100000;
    for(int j=0;j<3;j++) tick(34614,22051,32533,0,5,8);
    assert(c.wifi_delay==24 && n[DOWN].rate<224000);
    puts("PASS drained Wi-Fi burst, sustained overflow and byte backlog");
    reset(233534,49556);
    mix(1900,4200,92000,830,30);
    tick(128600,5500,128600,0,0,12);
    assert(n[0].rate==233534);
    for(int j=0;j<16;j++) tick(128600,5500,128600,0,0,12);
    int shaped=n[0].rate;
    assert(shaped>=120000 && shaped<=133000 && n[1].rate==49556);
    mix(0,4300,124000,0,0);
    for(int j=0;j<12;j++) tick(n[0].rate,4300,n[0].rate,3,0,5);
    assert(n[0].rate>shaped && !c.duplex && !c.headroom && !c.lane[UP].score);
    assert(memory_budget(&c,UP,49556)==(2<<20));
    printf("PASS Wi-Fi relief %d -> %d, normal memory restored\n",shaped,n[0].rate);
    reset(233534,49556);
    mix(0,5000,91000,1100,50);
    for(int j=0;j<8;j++) tick(128600,5000,128600,0,0,10);
    assert(!c.duplex && c.headroom==(8<<20) && n[0].rate==233534 && n[UP].rate==49556 && !c.lane[UP].score);
    mix(2200,4000,8000,600,0);
    for(int j=0;j<5;j++) tick(128600,5500,128600,0,0,12);
    assert(!c.wifi_busy && n[0].rate==233534);
    mix(1900,4200,92000,830,30);
    for(int j=0;j<8;j++) tick(128600,5500,128600,0,0,-1);
    assert(n[0].rate==233534);
    struct link_stat restart[]={n[0],n[1]};
    restart[0].wifi=(struct wifi_stat){.ifindex=8};
    restart[1].mix=(struct mix_stat){0};
    traffic(&c,restart,n,500);
    assert(c.wifi_over==-1 && c.payload==-1 && !c.wifi_busy);
    puts("PASS ACK-only, unrelated Wi-Fi, missing RTT and counter resets");
    reset(148718,20000);
    mix(1900,4000,129000,0,60);
    int budgets[]={4194304,8388608,8388608,8388608,8388608,8388608,8388608};
    for(unsigned j=0;j<sizeof(budgets)/sizeof(*budgets);j++) {
        tick(133000,5200,133000,0,0,10);
        n[UP].memory=memory_budget(&c,UP,n[UP].rate);
        assert((int)n[UP].memory==budgets[j]);
    }
    tick(133000,5200,133000,0,0,105);
    assert(!c.headroom);
    mix(1900,4000,129000,0,0);
    for(int j=0;j<6;j++) tick(133000,5200,133000,0,0,12);
    assert(!c.headroom);
    n[UP].memory=140000;
    mix(1900,4000,129000,0,20);
    tick(133000,5200,133000,0,0,10);
    mix(1900,4000,129000,0,0);
    for(int j=0;j<16;j++) tick(133000,5200,133000,0,0,10);
    assert(c.headroom==(2<<20));
    puts("PASS upload memory grows on measured pressure, stop when sufficient, cap 8 MiB");
    /* NR jitter should not alternate DL/UL cuts every 500 ms. */
    reset(200000,60000);
    mix(49000,2500,0,0,0);
    /* Start with an established transfer (no direction switch). */
    c.lane[DOWN].speed=161000; c.lane[UP].speed=51500;
    for(int j=0;j<12;j++) {
        tick(161000,51500,162000,65,28,30);
        assert(n[0].rate>=200000 && n[1].rate>=60000);
    }
    puts("PASS spare duplex bandwidth, no cuts on shallow 30 ms queue");
    reset(200000,60000);
    mix(49000,2500,0,0,0);
    c.lane[DOWN].speed=161000; c.lane[UP].speed=51500;
    n[UP].queued_bytes=90000; /* 12 ms, ordinary jitter filter still applies */
    for(int j=0;j<4;j++) tick(161000,51500,162000,65,28,30);
    assert(n[0].rate==200000 && n[1].rate==60000);
    tick(161000,51500,162000,65,28,30);
    assert((n[0].rate==198000 && n[1].rate==60000) ||
           (n[0].rate==200000 && n[1].rate==59400));
    int dr=n[0].rate,ur=n[1].rate;
    for(int j=0;j<3;j++) tick(161000,51500,162000,65,28,32);
    assert(n[0].rate==dr && n[1].rate==ur);
    for(int j=0;j<5;j++) tick(161000,51500,162000,65,28,32);
    assert(n[0].rate<dr || n[1].rate<ur);
    puts("PASS shared holdoff, persistent inflation still cuts");
    /* Both lanes must respond to severe congestion within the mild holdoff. */
    reset(200000,60000);
    mix(53000,2500,0,0,0);
    c.lane[DOWN].speed=180000; c.lane[UP].speed=55500;
    n[UP].queued_bytes=90000;
    for(int j=0;j<3;j++) tick(180000,55500,182000,40,7,40);
    assert(c.settle==4);
    dr=n[0].rate;ur=n[1].rate;
    for(int j=0;j<2;j++) tick(180000,55500,182000,40,7,160);
    assert(n[0].rate<=dr*88/100 && n[1].rate<=ur*88/100);
    puts("PASS severe joint queue overrides mild holdoff");
    enabled=0;
    reset(100000,40000);
    n[0].queued_bytes=300000;
    for(int j=0;j<2;j++) tick(93000,1200,95000,210,0,29);
    assert(c.down_delay==24 && n[0].rate==98000);
    puts("PASS byte backlog bypasses jitter filter");
    reset(100000,40000);
    for(int j=0;j<4;j++) tick(93000,1200,95000,15,0,23);
    assert(n[0].rate==104000 && n[1].rate==40000);
    reset(100000,40000);
    for(int j=0;j<8;j++) tick(32000,1200,32000,0,0,23);
    assert(n[0].rate==100000);
    reset(100000,40000);
    c.lane[0].bad=120000;c.lane[0].ttl=7;
    for(int j=0;j<2;j++) tick(93000,1200,95000,15,0,14);
    assert(n[0].rate==115000);
    reset(100000,40000);
    for(int j=0;j<5;j++) tick(6400,320,6500,0,0,5);
    assert(n[0].rate==150001 && n[1].rate==40000);
    puts("PASS bounded DL probe, low demand, quick recovery");
    /* The 21..24 ms trial must not compete with a busy uplink. */
    reset(100000,40000);
    mix(32800,1500,0,0,0);
    n[1].queued_bytes=80000;
    for(int j=0;j<6;j++) tick(93000,34300,95000,15,40,23);
    assert(n[0].rate==100000 && n[1].rate==40000);
    puts("PASS queued upload blocks extra DL probe");
    /* Cold uplink, only 45 percent admitted after losses, still gets
     * another chance. Quiet demand and ACK-only must not inflate it. */
    reset(170000,37360);
    mix(15800,1400,0,0,1);
    for(int j=0;j<3;j++) tick(120000,16500,121000,10,0,10);
    assert(n[UP].rate>37360 && c.lane[UP].action==MIX_PROBE);
    assert(n[UP].rate<=43000 && c.ul_probe_wait==3);
    reset(170000,37360);
    mix(15800,1400,0,0,0);
    for(int j=0;j<6;j++) tick(120000,16500,121000,10,0,10);
    assert(n[UP].rate==37360);
    reset(170000,40000);
    mix(34000,0,0,0,1);
    for(int j=0;j<2;j++) tick(350,34000,350,0,0,5);
    assert(!c.duplex && c.headroom==(8<<20) && n[UP].rate>=48000);
    for(int j=0;j<2;j++) tick(350,34000,350,0,0,200);
    assert(!c.headroom);
    assert(window_bytes(UP,10000000)==(8<<20));
    puts("PASS single and duplex UL pressure recovery, bounded probing");
    reset(170000,85000);
    mix(32000,1500,0,0,0);
    for(int j=0;j<4;j++) tick(130000,33500,131000,0,0,135);
    assert(n[UP].rate<85000 && n[UP].rate>=33500);
    reset(170000,85000);
    mix(0,1500,0,0,0);
    for(int j=0;j<5;j++) tick(130000,1500,131000,0,0,135);
    assert(n[UP].rate==85000);
    reset(170000,40000);
    mix(36000,1200,0,0,0);
    for(int j=0;j<8;j++) tick(130000,37200,131000,0,0,-1);
    assert(n[UP].rate==40000);
    puts("PASS excessive radio delay guard, ACK-only and missing probes");
    enabled=0;
    reset(200000,80000);
    mix(17500,2500,0,0,0);
    int spike[]={0,6,27,87,43,32,8,22,5};
    for(unsigned j=0;j<sizeof(spike)/sizeof(*spike);j++) {
        tick(145000,20000,145500,0,0,spike[j]);
        assert(n[UP].rate==80000 && !c.lane[UP].bad);
    }
    for(int j=0;j<3;j++)tick(145000,20000,145500,0,0,135);
    assert(n[UP].rate==72000);
    tick(145000,20000,145500,0,0,325);
    assert(n[UP].rate<=46800 && c.lane[UP].action==EMERGENCY);
    puts("PASS no halving on startup, persistent congestion and urgent RTT");
    reset(200000,80000);
    mix(56000,3200,0,0,0);
    for(int j=0;j<2;j++)tick(158000,59000,160000,4,1,19);
    assert(n[UP].rate>=99000 && n[UP].rate<=106000);
    reset(200000,80000);
    mix(56000,3200,0,0,0);
    for(int j=0;j<2;j++)tick(158000,59000,160000,4,1,34);
    assert(n[UP].rate>80000);
    reset(200000,80000);
    mix(0,3000,0,0,0);
    for(int j=0;j<10;j++)tick(158000,3000,160000,4,0,320);
    assert(n[UP].rate==80000);
    reset(200000,80000);
    mix(65000,3200,0,0,0);
    for(int j=0;j<2;j++)tick(158000,68000,160000,4,0,316);
    assert(n[UP].rate<80000);
    puts("PASS Lab84 ramp, urgent brake and ACK isolation");
    enabled=0;
    reset(200000,80000);
    mix(23000,1800,147000,0,0);
    for(int j=0;j<4;j++) {
        aqm=1;
        tick(148000,24500,148000,4,2,38);
    }
    assert(n[UP].rate>80000 && n[UP].rate<=99200);
    aqm=0;
    int recovered=n[UP].rate;
    for(int j=0;j<6;j++) tick(148000,24500,148000,4,2,38);
    assert(n[UP].rate>=recovered && n[UP].rate<=99200);
    reset(200000,80000);
    mix(56000,3000,147000,0,0);
    for(int j=0;j<2;j++)tick(148000,59000,148000,4,1,55);
    assert(n[UP].rate==92800);
    for(int j=0;j<3;j++)tick(148000,59000,148000,4,1,370);
    assert(n[UP].rate<92800);
    puts("PASS duplex loss recovery, high RTT brake");
    enabled=0;
    srand(79);
    for(int j=0;j<50000;j++) {
        if(j%100==0) {reset(170000,18000);c.cap[0]=1+rand()%10000000;c.cap[1]=1+rand()%10000000;}
        tick(rand()%1800000,rand()%300000,rand()%2000000,rand()%4096,rand()%70,rand()%250-10);
    }
    puts("PASS 50000 rate-bound checks");
}
