/* One epoch per second. Decimal kbit/s and monotonic milliseconds. */
#pragma once
#include <stdint.h>
enum { DOWN, UP, DIRS };
enum { LEARN, IDLE, HOLD, LOWER, RAISE, MISSING, FALLBACK, ERROR };
enum { TARGET=25, PEERS=3 };
static const int initial[] = {160000,28000};
static const int floor_rate[] = {4000,1000};
static const int ceiling[] = {1000000,200000};
struct link_stat { uint64_t bytes; unsigned drops,backlog; int rate; };
struct lane { int speed,peak,good,wait,action,desired; };
struct control {
    struct lane lane[DIRS];
    int base[PEERS],samples[PEERS],rtt,baseline,extra,votes,missing,high,idle;
};
static int smaller(int x,int y) { return x<y ? x : y; }
static int larger(int x,int y) { return x>y ? x : y; }

/* Per-path propagation time. With only two paths require agreement to cut.
 * An idle baseline may rise slowly after a radio or route change. */
static void latency(struct control *c,const int ms[],int quiet)
{
    int ids[PEERS],n=0;
    c->rtt=c->baseline=c->extra=-1;
    for(int i=0;i<PEERS;i++) {
        if(ms[i]<1 || ms[i]>3000) continue;
        if(!c->base[i] || ms[i]<c->base[i]) c->base[i]=ms[i];
        else if(quiet && c->idle>6 && ms[i]>c->base[i]+2)
            c->base[i]+=smaller(4,larger(1,(ms[i]-c->base[i])/8));
        if(c->samples[i]<3) c->samples[i]++;
        if(c->samples[i]<3) continue;
        int j=n++;
        while(j>0 && ms[ids[j-1]]-c->base[ids[j-1]] > ms[i]-c->base[i]) {
            ids[j]=ids[j-1]; j--;
        }
        ids[j]=i;
    }
    c->votes=n;
    if(n<2) return;
    int winner=ids[(n-1)/2];
    c->rtt=ms[winner];
    c->baseline=c->base[winner];
    c->extra=c->rtt-c->baseline;
}

/* Both offload paths cross the LAN shaper. Never add PPE counters twice. */
static int traffic(struct control *c,const struct link_stat now[],
                   const struct link_stat old[],int elapsed)
{
    int busy=0;
    for(int i=0;i<DIRS;i++) {
        struct lane *l=&c->lane[i];
        l->speed=(int)((now[i].bytes-old[i].bytes)*8/elapsed);
        l->peak=larger(l->speed,l->peak*4/5);
        l->desired=now[i].rate;
        if(l->wait) l->wait--;
        if(l->speed>=(i==DOWN ? 600 : 200) || now[i].backlog) busy=1;
    }
    c->idle=busy ? 0 : smaller(c->idle+1,1000000);
    return busy;
}
static void decide(struct control *c,const struct link_stat now[],
                   const struct link_stat old[],int busy,const int ms[],int probed)
{
    if(probed) {
        latency(c,ms,!busy);
        c->missing=c->votes>=2 ? 0 : smaller(c->missing+1,1000);
    }
    c->high=busy && probed && c->extra>=TARGET ? smaller(1000,c->high+1) : 0;
    for(int i=0;i<DIRS;i++) {
        struct lane *l=&c->lane[i];
        int r=now[i].rate,other=c->lane[1-i].speed;
        int queued=now[i].backlog>0 || now[i].drops>old[i].drops;
        int full=l->speed>=r*80/100 || (queued && l->speed>=r/2);
        /* Include a capacity collapse far below the shaper ceiling without
         * treating normal reverse ACK traffic as a saturated direction. */
        int load=full || (l->speed>=(i==DOWN ? 1200 : 350) &&
                          (l->speed*12>=other || queued || l->speed>=r/3));
        l->action=busy ? HOLD : IDLE;
        if(c->votes<2) {
            l->action=c->missing<4 ? LEARN : MISSING;
            if(c->missing>=20) {
                l->desired=smaller(initial[i],r);
                l->action=FALLBACK;
            }
            l->good=0;
        } else if(!busy || !probed || !load || l->wait) {
            l->good=0;
        } else if(c->high>=2 || c->extra>=100) {
            int severe=c->extra>=75;
            int next=r*(severe ? 70 : 85)/100;
            if(!full && c->high>=2)
                next=smaller(next,larger(r/2,l->peak*92/100));
            l->desired=larger(floor_rate[i],next);
            l->action=l->desired<r ? LOWER : HOLD;
            l->good=0;
            l->wait=severe ? 2 : 3;
        } else if(c->extra<=TARGET/2 && full) {
            if(++l->good>=3) {
                l->desired=smaller(ceiling[i],r+larger(r/12,i==DOWN ? 1000 : 200));
                l->action=l->desired>r ? RAISE : HOLD;
                l->good=0;
            }
        } else l->good=0;
    }
}
