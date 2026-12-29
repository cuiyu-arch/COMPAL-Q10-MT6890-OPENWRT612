#include <assert.h>
#include <stdio.h>
#include "control.h"
static struct control c;
static struct link_stat s[2];
static void tick(int down,int up,int a,int b,int d)
{
    struct link_stat prev[]={s[0],s[1]};
    s[0].bytes+=(uint64_t)down*125;
    s[1].bytes+=(uint64_t)up*125;
    int ms[]={a,b,d};
    int busy=traffic(&c,s,prev,1000);
    decide(&c,s,prev,busy,ms,1);
    for(int i=0;i<2;i++){
        s[i].rate=c.lane[i].desired;
        assert(s[i].rate>=floor_rate[i] && s[i].rate<=ceiling[i]);
    }
}
static void reset(void)
{
    c=(struct control){0};
    for(int i=0;i<2;i++) s[i]=(struct link_stat){.rate=initial[i]};
    for(int i=0;i<4;i++) tick(0,0,15,32,81);
    assert(c.votes==3);
}
int main(void)
{
    reset();
    tick(0,0,130,160,240);
    assert(s[0].rate==160000 && s[1].rate==28000);
    tick(140000,1600,15,32,2000);
    tick(140000,1600,15,32,2000);
    assert(s[0].rate==160000);
    tick(140000,1600,45,62,120);
    assert(s[0].rate==160000);
    tick(140000,1600,49,65,112);
    assert(s[0].rate==136000 && s[1].rate==28000);
    puts("PASS idle, one bad path, sustained download and ACK isolation");
    reset();
    tick(50,23000,145,0,250);
    assert(s[0].rate==160000 && s[1].rate==19600);
    reset();
    tick(28000,6000,200,250,300);
    assert(s[0].rate==112000 && s[1].rate==19600);
    for(int i=0;i<100;i++) tick(30000,20000,190,230,280);
    assert(s[0].rate==4000 && s[1].rate==1000);
    for(int i=0;i<300;i++) tick(s[0].rate,s[1].rate,15,32,81);
    assert(s[0].rate==1000000 && s[1].rate==200000);
    puts("PASS upload, bidirectional collapse, recovery and bounds");
    for(int i=0;i<19;i++) tick(120000,24000,15,0,0);
    assert(s[0].rate==1000000 && s[1].rate==200000 && c.lane[0].action==MISSING);
    tick(120000,24000,0,0,0);
    assert(s[0].rate==160000 && s[1].rate==28000 && c.lane[0].action==FALLBACK);
    tick(20000,7000,150,210,290);
    for(int i=0;i<22;i++) tick(20000,7000,0,0,0);
    assert(s[0].rate==112000 && s[1].rate==19600);
    puts("PASS missing probes stop exploration without opening a slow link");
}
