/* Offline policy check. Input is the 54 numeric columns from Q10's trace.
 * Supply the recorded latency vote to the real policy, not synthetic pings.
 * There are no per-epoch WiFi packet counts in the export. Only one
 * epoch has a nonzero overlimit delta. Run both outcomes of its test. */
#include <stdio.h>
#include <assert.h>
#ifdef BASELINE
#include "../lab84/control.h"
#else
#include "control.h"
#endif
static uint64_t bytes(int kbit,int ms) {return ((uint64_t)kbit*ms+7)/8;}
int main(int argc, char **argv) {
    struct control c={0};
    struct link_stat n[2]={0};
    (void)argv;
    int a[54],total=0, mismatch=0,prev=0,cuts=0,floor=1000000;
    int both=0,hold=0,heldcuts=0;
    while (scanf("%d",a)==1) {
        for(int k=1;k<54;k++) if(scanf("%d",&a[k])!=1) return 2;
        int dt=a[0]-prev;
        prev=a[0];
        if(!total && a[0]<111500) continue;
        if(a[0]>184160) break;
        if(!total++){
            for(int i=0;i<2;i++) {n[i].rate=a[4+i];c.lane[i].speed=a[6+i];}
            n[0].valid=n[1].has_mix=n[0].has_burst=n[0].wifi.ifindex=1;
            continue;
        }
        struct link_stat old[2]={n[0],n[1]};
        for(int i=0;i<2;i++) {
            c.cap[i]=a[1+i];n[i].backlog=a[21+i];n[i].drops=a[26+i];
            n[i].bytes+=bytes(a[6+i],dt);
            n[i].queued_bytes=(unsigned)bytes(n[i].rate,a[i?41:44]);
        }
        n[0].mobile+=bytes(a[25],dt);
        n[0].burst.memdrops+=a[46];n[0].burst.wire_drops+=a[47];
        n[1].mix.incoming+=bytes(a[30],dt);n[1].mix.payload+=bytes(a[31],dt);
        n[1].mix.ack_bytes+=bytes(a[32],dt);n[1].mix.acks+=a[33];
        n[1].mix.memdrops+=a[34];n[1].mix.wire_drops+=a[42];n[1].memory=a[35];
        n[0].wifi.bytes+=bytes(a[36],dt);n[0].wifi.qlen=a[38];
        n[0].wifi.packets+=argc>1?1000000U:0U;
        n[0].wifi.over+=a[37];n[0].wifi.drops+=a[53];
        n[0].wifi.backlog=(unsigned)bytes(a[36],a[52]);
        int busy=traffic(&c,n,old,dt);
        for(int i=0;i<2;i++) c.lane[i].avg_size=a[23+i];
        int ms[3]={0};
        for(int j=0;j<3;j++) {c.base[j]=a[11];c.samples[j]=3;ms[j]=j<a[13]?a[10]:0;}
        decide(&c,n,old,busy,ms,a[13]>=2);
        if(a[0]>153420 && a[0]<176100) {
            int guarded=(c.duplex || c.ul_demand) && c.lane[1].load<70 &&
                         !c.lane[1].pressure && c.lane[1].action==HOLD;
            both++;
            hold+=guarded;
            heldcuts+=guarded && c.lane[0].desired<n[0].rate;
        }
        if(c.lane[0].desired<n[0].rate) cuts++;
        if(c.lane[0].desired<floor)floor=c.lane[0].desired;
        for (int i=0;i<2;i++) {
            if (c.lane[i].desired!=a[4+i] || c.lane[i].action!=a[8+i]) {
                mismatch++;
            }
            n[i].rate=c.lane[i].desired;
            n[i].memory=memory_budget(&c,i,n[i].rate);
            assert(n[i].rate>=floor_rate[i] && n[i].rate<=c.cap[i]);
        }
    }
    printf("decisions=%d cuts=%d min_kbit=%d mismatches=%d\n",total-1,cuts,floor,mismatch);
    printf("153.42<t<176.10: epochs=%d UL-low-load-hold=%d DL-cuts-during-hold=%d\n",both,hold,heldcuts);
#ifdef BASELINE
    return mismatch || total!=145 || cuts!=56 || floor!=10897;
#else
    printf("duplex final kbit/s down=%d up=%d\n",n[0].rate,n[1].rate);
    return total!=145 || cuts>=28 || floor<60000 || heldcuts>=10 ||
           n[UP].rate<35000 || n[UP].rate>=80000;
#endif
}
