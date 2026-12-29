/* One epoch per second. Decimal kbit/s and monotonic milliseconds. */
#pragma once
#include <stdint.h>
#include <stdlib.h>
enum { DOWN, UP, DIRS };
enum { LEARN, IDLE, HOLD, LOWER, RAISE, MISSING, FALLBACK, ERROR,
       RESTORE, RELIEF, EMERGENCY, PROTECTED, ALIGN, BISECT, LIMIT };
enum { TARGET=25, PEERS=3 };
static const int fallback[] = {1000000,300000};
static const int floor_rate[] = {4000,1000};
struct link_stat { uint64_t bytes; unsigned drops,backlog,packets; int rate; };
struct lane {
    int speed,avg_size,good,wait,action,desired;
    int clean,learned,age,score,pressure,prior,cooldown;
    int ttl,bad,restored,uncapped,strong;
};
struct control {
    struct lane lane[DIRS];
    int base[PEERS],samples[PEERS],rtt,baseline,extra,votes,missing,high,idle;
    int last_dir,extreme,cap[DIRS],source;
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
        uint64_t bytes=now[i].bytes-old[i].bytes;
        unsigned count=now[i].packets-old[i].packets;
        l->prior=l->speed;
        l->speed=(int)(bytes*8/elapsed);
        l->avg_size=count ? (int)(bytes/count) : 0;
        if(l->cooldown) l->cooldown--;
        l->desired=now[i].rate;
        if(l->wait) l->wait--;
        if(l->speed>=(i==DOWN ? 600 : 200) || now[i].backlog) busy=1;
    }
    c->idle=busy ? 0 : smaller(c->idle+1,1000000);
    return busy;
}
/* Per-direction capacity evidence. Keep a conservative low endpoint only
 * after two clean busy intervals. A small ACK stream is not a second bulk
 * flow just because the cellular RTT is shared. */
static void evidence(struct control *c,int i,const struct link_stat now[],
                     const struct link_stat old[],int fresh)
{
    struct lane *l=&c->lane[i];
    int r=now[i].rate, other=c->lane[1-i].speed;
    int queued=now[i].backlog>2 || now[i].drops>old[i].drops;
    int use=smaller(100,(int)((int64_t)l->speed*100/r));
    int small=l->avg_size>0 && l->avg_size<240 && (int64_t)l->speed*3<other;
    int bulk=!small && (l->speed>=(i==DOWN ? 1800 : 500) ||
                        (use>=70 && l->speed>=100));
    l->pressure=bulk && (use>=82 || (queued && use>=68));
    l->strong=(fresh && bulk && use>=90 && c->extra<=10) ? smaller(2,l->strong+1) : 0;
    l->score=bulk ? 1+use+20*queued+10*l->pressure : 0;
    if(l->age && !--l->age) l->learned=0;
    if(l->ttl && !--l->ttl) l->bad=0;
    if(!fresh || !bulk || c->extra>20) { l->clean=0;return; }
    int observed=smaller(r,l->speed);
    if(l->clean) {
        int stable=smaller(observed,l->clean);
        if(stable>=l->learned) {
            l->learned=stable;
            l->age=90;
        }
    }
    l->clean=observed;
}

/* Adjust one likely bottleneck at a time. Re-evaluate after each cut.
 * For genuinely high RTT in BOTH saturated directions allow joint relief.
 * Very large caps (e.g. AMBR=1 Gbit on a 200 Mbit bearer) are *search*
 * limits. Pull an unbound shaper near sustained delivery on congestion
 * instead of spending tens of seconds shaving a non-binding limit. */
static int reduce(struct control *c,int i,int r)
{
    struct lane *l=&c->lane[i];
    int floor=smaller(floor_rate[i],c->cap[i]);
    int hard=c->extra>=75, panic=c->extreme>=3;
    int next=r*(panic ? 85 : hard ? 92 : 97)/100;
    int observed=larger(l->prior,l->speed);
    l->action=panic ? EMERGENCY : hard ? RELIEF : LOWER;
    if(!l->pressure && observed>0 && observed<r*80/100) {
        /* Never infer capacity from a lone tiny transfer or the final
         * second of a download. Compare two adjacent busy samples. */
        if(!l->prior || smaller(l->prior,l->speed)<observed/2 ||
           (!hard && c->high<3) ||
           (!hard && observed<(i==DOWN ? 8000 : 2000))) {
            l->action=HOLD;
            return r;
        }
        next=smaller(next,observed*(hard ? 97 : 102)/100);
        l->action=ALIGN;
    }
    if(!hard && l->learned)
        next=larger(next,l->learned*85/100);
    /* If a proven low and a failed high bracket the current capacity,
     * split the band, but limit ordinary retreat to a few percent. */
    if(l->learned && l->learned<r && l->pressure && !panic)
        next=larger(next,(l->learned+r)/2);
    next=larger(floor,next);
    if(next>=r) { l->action=PROTECTED;return r; }
    l->bad=smaller(r,larger(next+1,observed*110/100));
    l->ttl=12;
    if(hard && next<l->learned) {
        l->learned=0;
        l->age=0;
    }
    l->wait=panic ? 1 : 2;
    l->cooldown=hard ? 4 : 2;
    c->last_dir=i;
    return next;
}
static int explore(struct control *c,int i,int r)
{
    struct lane *l=&c->lane[i];
    int cap=c->cap[i];
    if(r>=cap) return r;
    int goal=larger(r,l->learned);
    if(c->idle>=6) {
        /* Idle never establishes a new measured capacity. Undo an old
         * restrictive cap, without repeatedly jumping to nominal AMBR. */
        if(l->restored) return r;
        l->restored=1;
        goal=larger(goal,r+r/3);
        l->action=RESTORE;
    } else if(l->pressure && !l->cooldown) {
        if(r<l->learned && c->extra<=16) {
            goal=smaller(l->learned,r+r/3);
            l->action=RESTORE;
        } else if(++l->good>=2) {
            l->good=0;
            if(l->bad>r) {
                if(l->bad-r<larger(r/50,2)) return r;
                goal=(l->bad+r)/2;
                l->action=BISECT;
            } else {
                /* Recover faster far below AMBR, only on two consecutive
                 * clean, saturated samples with no recent failed probe. */
                int fast=!l->ttl && l->strong==2 && r<cap/3;
                goal=r+larger(1,fast ? r*60/100 : r/4);
                l->action=RAISE;
            }
        } else return r;
    } else {
        l->good=0;
        return r;
    }
    return smaller(goal,cap);
}
static void decide(struct control *c,const struct link_stat now[],
                   const struct link_stat old[],int busy,const int ms[],int probed)
{
    if(probed) {
        latency(c,ms,!busy);
        c->missing=c->votes>=2 ? 0 : smaller(c->missing+1,1000);
    }
    int fresh=probed && c->votes>=2;
    c->high=busy && fresh && c->extra>=TARGET ? smaller(1000,c->high+1) : 0;
    c->extreme=busy && fresh && c->extra>=140 ? smaller(1000,c->extreme+1) : 0;
    for(int i=0;i<DIRS;i++) evidence(c,i,now,old,fresh);
    int a=c->lane[DOWN].score,b=c->lane[UP].score;
    int pick=a>b ? DOWN : UP;
    if(a && b && abs(a-b)<14) pick=1-c->last_dir;
    for(int i=0;i<DIRS;i++) {
        struct lane *l=&c->lane[i];
        int r=now[i].rate,cap=c->cap[i];
        if(l->score) l->restored=0;
        l->desired=r;
        l->action=busy ? HOLD : IDLE;
        if(r>cap || l->uncapped) {
            l->desired=cap;
            l->uncapped=0;
            l->action=LIMIT;
            l->good=0;
        } else if(c->votes<2) {
            l->action=c->missing<4 ? LEARN : MISSING;
            /* No delay feedback is not evidence of congestion. */
            if(c->missing>=20) {
                l->desired=smaller(cap,larger(r,l->learned));
                l->action=FALLBACK;
            }
            l->good=0;
        } else if(!fresh || l->wait) {
            l->good=0;
        } else if(c->high>=2 && l->score && (pick==i ||
                  (c->extra>=75 && l->pressure && c->lane[1-i].pressure))) {
            l->good=0;
            l->desired=reduce(c,i,r);
        } else if(c->extra<=20) {
            l->desired=explore(c,i,r);
        } else l->good=0;
    }
}
