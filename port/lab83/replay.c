/* Lab79 USB Taier 52 run, 18:53:36–18:54:15. Replay exogenous inputs,
 * not the network response. The trace stores post-decision rates, so only
 * seed the first one. The first 44 columns retain their Lab79 meanings. */
#include <assert.h>
#include <stdio.h>
#ifdef OLD
#include "../lab79/control.h"
#else
#include "control.h"
#endif
static uint64_t inc(int rate,int dt) {
    assert(rate>=0);
    return ((uint64_t)rate*dt+7)/8;
}
int main(void) {
    struct control c={.base={40,40,40},.samples={3,3,3}};
    struct link_stat n[DIRS]={0};
    int prev=0,rows=0,dl=0,ul=0,mismatch=0;
    for(int row=-1;row<78;row++) {
        int a[44];
        for(int j=0;j<44;j++) assert(scanf("%d",&a[j])==1);
        int dt=a[0]-prev;
        prev=a[0];
        struct link_stat old[]={n[0],n[1]};
        for(int i=0;i<DIRS;i++) {
            c.cap[i]=a[1+i];
            n[i].backlog=a[21+i];
            n[i].drops=a[26+i];
            if(row<0) {
                n[i].rate=a[4+i];
                c.lane[i].speed=a[6+i];
            }
        }
        n[DOWN].valid=1;
        n[UP].has_mix=1;
        if(row<0) continue;
        assert(dt>=500 && dt<530);
        /* Old trace lacks DL queue bytes. Approximate using mean packet
         * length. UL delay was already measured. No Wi-Fi load. */
        n[0].queued_bytes=a[21]*a[23];
        n[1].queued_bytes=(a[41]*n[1].rate+7)/8;
        n[0].mobile+=inc(a[25],dt);
        n[1].mix.incoming+=inc(a[30],dt);
        n[1].mix.payload+=inc(a[31],dt);
        n[1].mix.ack_bytes+=inc(a[32],dt);
        n[1].mix.acks+=a[33];
        n[1].mix.memdrops+=a[34];
        n[1].mix.wire_drops+=a[42];
        for(int i=0;i<2;i++) n[i].bytes+=inc(a[6+i],dt);
        int busy=traffic(&c,n,old,dt);
        for(int i=0;i<2;i++) c.lane[i].avg_size=a[23+i];
        int ms[]={40+a[12],40+a[12],40+a[12]};
        decide(&c,n,old,busy,ms,a[13]>=2);
        if(row>=48) {
            rows++;
            dl+=c.lane[0].desired<n[0].rate;
            ul+=c.lane[1].desired<n[1].rate;
        }
        for(int i=0;i<2;i++) {
            n[i].rate=c.lane[i].desired;
            n[i].memory=memory_budget(&c,i,n[i].rate);
            if(n[i].rate!=a[4+i]) mismatch++;
        }
        if(row==15 || row==39 || row==77)
            printf("epoch %d limits %d/%d\n",row+1,n[0].rate,n[1].rate);
    }
    printf("duplex %d samples cuts=%d/%d changes vs recorded=%d\n",rows,dl,ul,mismatch);
    assert(rows==30);
#ifdef OLD
    assert(mismatch==0 && dl==7 && ul==6);
    puts("PASS Lab79 original replay");
#else
    assert(dl<7 && ul<6 && n[DOWN].rate>155918 && n[UP].rate>=60401);
    puts("PASS Lab83 fewer cuts on Lab79 inputs");
#endif
}
