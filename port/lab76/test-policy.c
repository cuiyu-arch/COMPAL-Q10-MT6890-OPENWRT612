#include <assert.h>
#include <stdio.h>
#include "control.h"
static struct control c;
static struct link_stat s[DIRS];
static void tick(int rx,int tx,int delay)
{
    struct link_stat prev[]={s[0],s[1]};
    int rate[]={rx,tx};
    for(int i=0;i<DIRS;i++){
        int bytes=rate[i]*125;
        s[i].bytes+=bytes;
        if(bytes) s[i].packets+=larger(1,bytes/((int64_t)rate[i]*20<rate[1-i] ? 70 : 1200));
    }
    int ms[]={15+delay,32+delay,81+delay};
    if(delay<0) ms[0]=ms[1]=ms[2]=0;
    int busy=traffic(&c,s,prev,1000);
    decide(&c,s,prev,busy,ms,1);
    for(int i=0;i<DIRS;i++){
        s[i].rate=c.lane[i].desired;
        assert(s[i].rate>=smaller(c.cap[i],floor_rate[i]) && s[i].rate<=c.cap[i]);
    }
}
static void reset(int dl,int ul)
{
    c=(struct control){.cap={dl,ul}};
    for(int i=0;i<DIRS;i++) s[i]=(struct link_stat){.rate=c.cap[i]};
    for(int i=0;i<4;i++) tick(0,0,0);
    assert(c.votes==3);
}
int main(void)
{
    setbuf(stdout,NULL);
    reset(200000,35000);
    tick(180000,6000,300);
    assert(s[0].rate==200000 && s[1].rate==35000);
    tick(180000,6000,0);
    tick(185000,5800,40);
    tick(185000,5800,45);
    assert(s[0].rate==194000 && s[1].rate==35000);
    puts("PASS isolated spike, 3 percent cut, reverse ACK protection");
    reset(200000,35000);
    for(int i=0;i<2;i++) tick(0,34000,90);
    assert(s[0].rate==200000 && s[1].rate==32200);
    for(int i=0;i<7;i++) tick(0,0,1);
    assert(s[1].rate==35000);
    puts("PASS upload-only backoff and idle recovery");
    reset(fallback[0],fallback[1]);
    for(int i=0;i<3;i++) tick(190000,6000,41);
    assert(s[0].rate==193800 && s[1].rate==300000);
    printf("PASS non-binding AMBR -> %d near observed 190000, upload unchanged\n",s[0].rate);
    reset(1000000,100000);
    s[0].rate=160000;
    c.lane[DOWN].bad=220000;
    c.lane[DOWN].ttl=10;
    tick(155000,3000,2);
    tick(159000,4000,8);
    assert(s[0].rate==190000 && c.lane[0].action==BISECT);
    tick(180000,4000,1);tick(187000,4100,4);
    assert(s[0].rate==205000);
    printf("PASS bracket 160..220 -> 190 -> 205 in 4 seconds\n");
    reset(1000000,300000);
    s[0].rate=53835; s[1].rate=3824;
    for(int i=0;i<10;i++) tick(smaller(185000,s[0].rate),smaller(32000,s[1].rate),10);
    printf("recovery starting at 53835/3824 after 10 busy seconds: %d/%d\n",s[0].rate,s[1].rate);
    assert(s[0].rate>180000 && s[1].rate>30000);
    for(int i=0;i<6;i++) tick(smaller(185000,s[0].rate),smaller(32000,s[1].rate),10);
    assert(s[0].rate>180000 && s[1].rate>30000);
    reset(200000,35000);
    tick(178000,31000,0);tick(176000,30900,0);
    for(int i=0;i<45;i++) tick(s[0].rate,s[1].rate,36);
    assert(s[0].rate>=176000*85/100 && s[1].rate>=30900*85/100);
    printf("PASS ordinary jitter lower bounds %d/%d\n",s[0].rate,s[1].rate);
    for(int i=0;i<50;i++) tick(s[0].rate,s[1].rate,200);
    assert(s[0].rate==4000 && s[1].rate==1000);
    for(int i=0;i<24;i++) tick(3000,800,-1);
    assert(c.lane[UP].action==FALLBACK && s[1].rate==1000);
    reset(1200,490);
    for(int i=0;i<10;i++) tick(1100,470,120);
    assert(s[0].rate==1200 && s[1].rate==490);
    puts("PASS emergency, missing probes, low AMBR");
}
